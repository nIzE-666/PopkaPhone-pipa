#include "touch_pipeline.h"

#include <cmath>

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPointingDevice>
#include <QQuickWindow>
#include <QScreen>
#include <QTouchEvent>
#include <qpa/qplatformscreen.h>
#include <qpa/qwindowsysteminterface.h>

#if defined(__linux__)
#include <sys/eventfd.h>
#include <unistd.h>
#endif

Q_LOGGING_CATEGORY(lcTouchPipe, "naomi.touch.pipeline")

namespace naomi::touch {

namespace {
QPointer<TouchPipeline> g_activePipeline;
std::atomic<int64_t> g_lastInjectedNs{0};
int64_t g_lastNotifyBoostNs = 0;
} // namespace

void TouchPipeline::notifyInteraction()
{
    if (!g_activePipeline)
        return;
    const int64_t nowNs = monotonicNowNs();
    if (g_activePipeline->m_boostFn && (nowNs - g_lastNotifyBoostNs >= 200'000'000LL)) {
        g_lastNotifyBoostNs = nowNs;
        g_activePipeline->m_boostFn();
    }
    emit g_activePipeline->interactionActivity();
}

int64_t TouchPipeline::lastInjectedTimestampNs() noexcept
{
    return g_lastInjectedNs.load(std::memory_order_acquire);
}

class TouchPipeline::VsyncTicker final : public QAbstractAnimation {
public:
    explicit VsyncTicker(TouchPipeline *pipe)
        : QAbstractAnimation(pipe)
        , m_pipe(pipe)
    {
    }
    int duration() const override { return -1; }
protected:
    void updateCurrentTime(int) override
    {
        if (m_pipe)
            m_pipe->onVsyncTick();
    }
private:
    TouchPipeline *m_pipe;
};

TouchPipeline::TouchPipeline(QObject *parent)
    : QObject(parent)
    , m_gesture(this)
{
    g_activePipeline = this;
    m_ticker = new VsyncTicker(this);
    connect(&m_gesture, &SystemGestureRecognizer::hapticRequested, this, &TouchPipeline::hapticPulse);
}

TouchPipeline::~TouchPipeline()
{
    detach();
    if (g_activePipeline == this)
        g_activePipeline = nullptr;
}

void TouchPipeline::attach(QQuickWindow *window, int panelWidth, int panelHeight, double dpr,
                           int sceneRotation, double refreshHz, bool enableEvdevGrab)
{
    detach();
    m_window = window;
    m_panelW = panelWidth > 0 ? panelWidth : 1800;
    m_panelH = panelHeight > 0 ? panelHeight : 2880;
    m_dpr = dpr > 0.1 ? dpr : 2.0;
    m_sceneRotation = sceneRotation;

    float logW = 1440.0f;
    float logH = 900.0f;
    logicalSizeForRotation(float(m_panelW), float(m_panelH), m_sceneRotation, float(m_dpr), logW, logH);
    m_palm.setLogicalSize(logW, logH);
    m_gesture.setScreenSize(logW, logH);

    // Dynamically query platform functions exported by shell/display/naomi_hwc.cpp (safe nullptr fallback).
    auto boostFn = reinterpret_cast<BoostFromTouchFn>(QGuiApplication::platformFunction(kBoostFromTouchFnName));
    auto vsyncFn = reinterpret_cast<LastVsyncNsFn>(QGuiApplication::platformFunction(kLastVsyncNsFnName));
    m_boostFn = boostFn;
    m_reader.setBoostCallback(boostFn);
    m_resampler.setVsyncCallback(vsyncFn);
    m_resampler.setFallbackRefreshHz(refreshHz > 15.0 ? refreshHz : 120.0);

    if (!m_evdevDevice) {
        m_evdevDevice = new QPointingDevice(
            QStringLiteral("naomi-evdev-touch"),
            0x6e740001,
            QInputDevice::DeviceType::TouchScreen,
            QPointingDevice::PointerType::Finger,
            QInputDevice::Capability::Position | QInputDevice::Capability::Area
                | QInputDevice::Capability::Pressure | QInputDevice::Capability::NormalizedPosition,
            kMaxTouchSlots,
            0,
            QString(),
            QPointingDeviceUniqueId(),
            this);
        QWindowSystemInterface::registerInputDevice(m_evdevDevice);
    }

    if (m_window)
        m_window->installEventFilter(this);

    if (enableEvdevGrab) {
#if defined(__linux__)
        m_notifyFd = ::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC);
        if (m_notifyFd >= 0) {
            m_notifyWatcher = new QSocketNotifier(m_notifyFd, QSocketNotifier::Read, this);
            connect(m_notifyWatcher, &QSocketNotifier::activated, this, &TouchPipeline::onEvdevWake);
            const int fd = m_notifyFd;
            m_reader.setWakeCallback([fd] {
                const uint64_t one = 1;
                (void)!::write(fd, &one, sizeof(one));
            });

            EvdevTouchReader::Config cfg;
            cfg.panelWidth = float(m_panelW);
            cfg.panelHeight = float(m_panelH);
            cfg.dpr = float(m_dpr);
            cfg.sceneRotation = m_sceneRotation;
            cfg.grabDevice = true;
            cfg.enableStylus = true;

            if (!m_reader.start(cfg)) {
                m_notifyWatcher->setEnabled(false);
                delete m_notifyWatcher;
                m_notifyWatcher = nullptr;
                ::close(m_notifyFd);
                m_notifyFd = -1;
                m_reader.setWakeCallback(nullptr);
            }
        }
#endif
    }

    qCInfo(lcTouchPipe, "attached: panel=%dx%d dpr=%.2f rot=%d evdev=%d boostFn=%d vsyncFn=%d",
           m_panelW, m_panelH, m_dpr, m_sceneRotation, int(m_reader.isRunning()),
           int(boostFn != nullptr), int(vsyncFn != nullptr));
    emit statusChanged();
}

void TouchPipeline::detach()
{
    stopTicker();
    m_reader.stop();
    m_reader.setWakeCallback(nullptr);

#if defined(__linux__)
    if (m_notifyWatcher) {
        m_notifyWatcher->setEnabled(false);
        delete m_notifyWatcher;
        m_notifyWatcher = nullptr;
    }
    if (m_notifyFd >= 0) {
        ::close(m_notifyFd);
        m_notifyFd = -1;
    }
#endif

    if (m_window) {
        m_window->removeEventFilter(this);
        m_window = nullptr;
    }
    m_qtTouchesActive = false;
    m_hasPendingMove = false;
    m_suppressUntilAllUp = false;
    m_lastDeliveredNs = 0;
    m_lastInjectedNs = 0;
    clearEdgeDefer();
    m_qtSlotActive.fill(false);
    m_qtSlotPanelX.fill(0.0f);
    m_qtSlotPanelY.fill(0.0f);
    m_qtSlotIds.fill(-1);
    m_palm.reset();
    m_resampler.reset();
    m_gesture.reset(false);
}

void TouchPipeline::setSceneRotation(int degrees)
{
    if (degrees == m_sceneRotation)
        return;
    m_sceneRotation = degrees;
    m_reader.setSceneRotation(degrees);

    float logW = 1440.0f;
    float logH = 900.0f;
    logicalSizeForRotation(float(m_panelW), float(m_panelH), m_sceneRotation, float(m_dpr), logW, logH);
    m_palm.setLogicalSize(logW, logH);
    m_gesture.setScreenSize(logW, logH);
}

void TouchPipeline::setRefreshHz(double hz)
{
    m_resampler.setFallbackRefreshHz(hz);
}

void TouchPipeline::setDisplayOn(bool on)
{
    m_displayOn = on;
    m_reader.setEnabled(on);
    if (!on) {
        stopTicker();
        cancelQtTouches();
        m_reader.clearRing();
        m_hasPendingMove = false;
        m_suppressUntilAllUp = false;
        m_lastDeliveredNs = 0;
        m_lastInjectedNs = 0;
        clearEdgeDefer();
        m_qtSlotIds.fill(-1);
        m_palm.reset();
        m_resampler.reset();
        m_gesture.reset(true);
    } else if (m_suppressUntilAllUp && !m_reader.hasActiveContacts()) {
        // User lifted finger during synchronous HWC2_POWER_MODE_ON; do not swallow the next gesture.
        m_suppressUntilAllUp = false;
    }
}

void TouchPipeline::startTicker()
{
    if (m_ticker && m_ticker->state() != QAbstractAnimation::Running)
        m_ticker->start();
}

void TouchPipeline::stopTicker()
{
    if (m_ticker && m_ticker->state() == QAbstractAnimation::Running)
        m_ticker->stop();
}

void TouchPipeline::onEvdevWake()
{
#if defined(__linux__)
    if (m_notifyFd >= 0) {
        uint64_t val = 0;
        (void)!::read(m_notifyFd, &val, sizeof(val));
    }
#endif
    if (!m_displayOn) {
        if (m_reader.consumeWakeTouch()) {
            m_suppressUntilAllUp = true;
            emit wakeRequested();
        }
        return;
    }

    drainEvdevRing(false);
}

void TouchPipeline::onVsyncTick()
{
    if (!m_displayOn) {
        stopTicker();
        return;
    }

    drainEvdevRing(true);
}

void TouchPipeline::drainEvdevRing(bool fromVsync)
{
    TouchFrame raw {};
    bool drainedAny = false;
    bool deliveredTransition = false;
    int lastActiveCount = -1;

    while (m_reader.popFrame(raw)) {
        drainedAny = true;
        if (m_suppressUntilAllUp) {
            lastActiveCount = raw.activeCount;
            if (raw.activeCount == 0)
                m_suppressUntilAllUp = false;
            continue;
        }
        const bool newlyRejected = m_palm.filter(raw);
        if (newlyRejected) {
            if (raw.activeCount == 0) {
                // Entire touch sequence rejected (hardware palm sensor or expanding edge palm):
                // cancel active Qt touches, drop any deferred edge frames, and cancel any pending/active
                // system gesture instead of replaying a synthetic click or committing the gesture.
                cancelQtTouches();
                clearEdgeDefer();
                m_hasPendingMove = false;
                m_gesture.reset(true);
                m_resampler.addFrame(raw);
                lastActiveCount = 0;
                deliveredTransition = true;
                continue;
            }
            // Per-slot rejection while other valid finger(s)/stylus remain active:
            // never cancel surviving Qt contacts! Strip newly rejected slots from any buffered
            // edge-defer/pending-move frames; injectFrameToQt(raw) will emit Released only for
            // the rejected slot(s) while surviving fingers/stylus stay uninterrupted.
            for (int k = 0; k < m_edgeDeferCount; ++k) {
                int remActive = 0;
                for (int s = 0; s < kMaxTouchSlots; ++s) {
                    if (raw.points[size_t(s)].rejected) {
                        m_edgeDeferRing[size_t(k)].points[size_t(s)].rejected = true;
                        m_edgeDeferRing[size_t(k)].points[size_t(s)].active = false;
                    } else if (m_edgeDeferRing[size_t(k)].points[size_t(s)].active) {
                        ++remActive;
                    }
                }
                m_edgeDeferRing[size_t(k)].activeCount = remActive;
            }
            if (m_hasPendingMove) {
                int remActive = 0;
                for (int s = 0; s < kMaxTouchSlots; ++s) {
                    if (raw.points[size_t(s)].rejected) {
                        m_pendingMoveFrame.points[size_t(s)].rejected = true;
                        m_pendingMoveFrame.points[size_t(s)].active = false;
                    } else if (m_pendingMoveFrame.points[size_t(s)].active) {
                        ++remActive;
                    }
                }
                m_pendingMoveFrame.activeCount = remActive;
            }
        }

        const bool stylusNow = raw.stylusHover || raw.stylusDown;
        if (stylusNow != m_stylusActive) {
            m_stylusActive = stylusNow;
            emit statusChanged();
        }

        // Identify EVERY down/up or per-slot palm-reject transition so no Pressed/Released
        // edge is ever overwritten by a subsequent 240 Hz move or release packet.
        bool isTransition = newlyRejected
                            || (raw.activeCount == 0 && m_gesture.state() != SystemGestureRecognizer::State::Idle);
        if (!isTransition) {
            for (int i = 0; i < kMaxTouchSlots; ++i) {
                const auto &s = raw.points[size_t(i)];
                if ((s.down || s.up) && !s.rejected) {
                    isTransition = true;
                    break;
                }
                if (s.rejected && m_qtSlotActive[size_t(i)]) {
                    isTransition = true;
                    break;
                }
            }
        }

        m_resampler.addFrame(raw);
        m_gesture.recordVelocity(raw);
        lastActiveCount = raw.activeCount;

        if (isTransition) {
            // If continuous move samples arrived just before this release or second-finger down,
            // flush the latest move step first so fast flicks keep their exact pre-release velocity!
            if (m_hasPendingMove) {
                m_hasPendingMove = false;
                processEvdevFrame(m_pendingMoveFrame, false);
            }
            processEvdevFrame(raw, false);
            m_lastDeliveredNs = monotonicNowNs();
            deliveredTransition = true;
        } else if (raw.activeCount > 0) {
            m_pendingMoveFrame = raw;
            m_hasPendingMove = true;
        }
    }

    if (drainedAny) {
        if (m_boostFn)
            m_boostFn(); // GUI thread: updates idle/vsync timers & kicks frame without blocking RT thread
        emit touchActivity();
    }

    const int64_t nowNs = monotonicNowNs();
    // Deliver VSync-resampled continuous motion on every VSync tick, plus a 12 ms fallback
    // on evdev wake so dragging can never stall even if animation ticking is briefly delayed.
    const bool dueForMove = m_hasPendingMove
                            && (fromVsync || (m_lastDeliveredNs == 0) || (nowNs - m_lastDeliveredNs >= 12'000'000LL));
    if (dueForMove) {
        m_hasPendingMove = false;
        TouchFrame sampled {};
        if (m_resampler.sampleForNextVsync(sampled) && sampled.activeCount > 0) {
            processEvdevFrame(sampled, true);
            m_lastDeliveredNs = nowNs;
        }
    } else if (fromVsync && !deliveredTransition) {
        // Finger held stationary (or external libinput/StreamInput touch):
        // tick recognizer for Recents hold (>180 ms) & EdgePending timeout.
        if (m_gesture.isActive() || m_gesture.state() == SystemGestureRecognizer::State::EdgePending) {
            const auto dec = m_gesture.tick(nowNs);
            if (dec == SystemGestureRecognizer::Decision::Consumed) {
                clearEdgeDefer();
                if (m_qtTouchesActive)
                    cancelQtTouches();
            } else if (dec == SystemGestureRecognizer::Decision::PassToClient
                       || (m_edgeDeferCount > 0 && (nowNs - m_edgeDeferStartNs) >= kEdgeDeferMaxNs)) {
                flushEdgeDefer();
            }
        }
    }

    const bool keepTicking = m_hasPendingMove || m_qtTouchesActive || (lastActiveCount > 0)
                             || m_gesture.isActive()
                             || m_gesture.state() == SystemGestureRecognizer::State::EdgePending;
    if (keepTicking)
        startTicker();
    else
        stopTicker();
}

void TouchPipeline::clearEdgeDefer()
{
    m_edgeDeferCount = 0;
    m_edgeDeferStartNs = 0;
    m_edgeDeferBypassed = false;
}

void TouchPipeline::flushEdgeDefer()
{
    if (m_edgeDeferCount <= 0)
        return;
    const int n = m_edgeDeferCount;
    m_edgeDeferCount = 0;
    m_edgeDeferStartNs = 0;
    m_edgeDeferBypassed = true;
    for (int i = 0; i < n; ++i)
        injectFrameToQt(m_edgeDeferRing[size_t(i)]);
}

void TouchPipeline::processEvdevFrame(const TouchFrame &frame, bool isResampled)
{
    // Raw 240 Hz monotonic samples are already recorded in drainEvdevRing() via m_gesture.recordVelocity(raw);
    // never overwrite Lsq2VelocityTracker with resampled/extrapolated future timestamps!
    (void)isResampled;
    const auto decision = m_gesture.processFrame(frame, false);

    if (decision == SystemGestureRecognizer::Decision::Consumed) {
        // Edge gesture locked in before defer timeout -> drop buffered edge touches so the client
        // never receives a spurious click/hover at the bezel!
        clearEdgeDefer();
        if (m_qtTouchesActive)
            cancelQtTouches();
        return;
    }

    if (decision == SystemGestureRecognizer::Decision::DeferPending) {
        // Hold up to 4 frames (<= 32 ms) ONCE per touch sequence while edge gesture disambiguates.
        // Once flushed (m_edgeDeferBypassed), never re-arm mid-touch (avoids sawtooth 32 ms freezes).
        if (!m_edgeDeferBypassed) {
            if (m_edgeDeferCount == 0)
                m_edgeDeferStartNs = frame.timestampNs;
            const bool withinWindow = (m_edgeDeferCount < kEdgeDeferCap)
                                      && ((frame.timestampNs - m_edgeDeferStartNs) <= kEdgeDeferMaxNs);
            if (withinWindow) {
                m_edgeDeferRing[size_t(m_edgeDeferCount++)] = frame;
                return;
            }
            flushEdgeDefer();
        }
        injectFrameToQt(frame);
        if (frame.activeCount == 0)
            m_edgeDeferBypassed = false;
        return;
    }

    // PassToClient: replay any buffered edge frames in FIFO order, then deliver current frame.
    flushEdgeDefer();
    injectFrameToQt(frame);
    if (frame.activeCount == 0)
        m_edgeDeferBypassed = false;
}

void TouchPipeline::injectFrameToQt(const TouchFrame &frame)
{
    if (!m_window || !m_evdevDevice)
        return;

    QList<QWindowSystemInterface::TouchPoint> pts;
    pts.reserve(kMaxTouchSlots);

    const float denomW = m_panelW > 0 ? float(m_panelW) : 1800.0f;
    const float denomH = m_panelH > 0 ? float(m_panelH) : 2880.0f;
    const QRect screenGeom = (m_window->screen() && m_window->screen()->handle())
                                 ? m_window->screen()->handle()->geometry()
                                 : QRect(0, 0, int(denomW), int(denomH));
    const qreal maxX = qMax<qreal>(1.0, qreal(screenGeom.width() - 1));
    const qreal maxY = qMax<qreal>(1.0, qreal(screenGeom.height() - 1));

    int activeSent = 0;
    for (int i = 0; i < kMaxTouchSlots; ++i) {
        const auto &s = frame.points[size_t(i)];
        const bool wasQtActive = m_qtSlotActive[size_t(i)];
        const bool shouldBeActive = s.active && !s.rejected;

        if (!shouldBeActive && !wasQtActive)
            continue;

        QWindowSystemInterface::TouchPoint tp;
        tp.id = i;

        qreal normX = 0.0;
        qreal normY = 0.0;
        if (!shouldBeActive) {
            tp.state = QEventPoint::State::Released;
            const float px = (s.up || s.panelX > 0.0f || s.panelY > 0.0f) ? s.panelX : m_qtSlotPanelX[size_t(i)];
            const float py = (s.up || s.panelX > 0.0f || s.panelY > 0.0f) ? s.panelY : m_qtSlotPanelY[size_t(i)];
            normX = qBound<qreal>(0.0, qreal(px / denomW), 1.0);
            normY = qBound<qreal>(0.0, qreal(py / denomH), 1.0);
            tp.pressure = 0.0;
            m_qtSlotActive[size_t(i)] = false;
        } else {
            normX = qBound<qreal>(0.0, qreal(s.panelX / denomW), 1.0);
            normY = qBound<qreal>(0.0, qreal(s.panelY / denomH), 1.0);
            if (!wasQtActive) {
                tp.state = QEventPoint::State::Pressed;
            } else if (std::fabs(s.panelX - m_qtSlotPanelX[size_t(i)]) < 0.15f
                       && std::fabs(s.panelY - m_qtSlotPanelY[size_t(i)]) < 0.15f) {
                tp.state = QEventPoint::State::Stationary;
            } else {
                tp.state = QEventPoint::State::Updated;
            }
            tp.pressure = qBound<qreal>(0.05, qreal(s.pressure > 0.0f ? s.pressure : 1.0f), 1.0);
            m_qtSlotActive[size_t(i)] = true;
            m_qtSlotPanelX[size_t(i)] = s.panelX;
            m_qtSlotPanelY[size_t(i)] = s.panelY;
            ++activeSent;
        }

        const qreal diam = qBound<qreal>(8.0, qreal(s.touchMajor > 0.0f ? s.touchMajor : 8.0f), 48.0);
        tp.area = QRectF(0, 0, diam, diam);
        tp.area.moveCenter(QPointF(screenGeom.x() + normX * maxX,
                                   screenGeom.y() + normY * maxY));
        tp.normalPosition = QPointF(normX, normY);
        pts.append(tp);
    }

    if (pts.isEmpty())
        return;

    const int64_t tsNs = (frame.timestampNs >= m_lastInjectedNs) ? frame.timestampNs : m_lastInjectedNs;
    m_lastInjectedNs = tsNs;
    const ulong rawMs = ulong(tsNs / 1'000'000LL);
    const ulong tsMs = (rawMs >= m_lastInjectedTsMs) ? rawMs : m_lastInjectedTsMs;
    m_lastInjectedTsMs = tsMs;
    g_lastInjectedNs.store(tsNs, std::memory_order_release);

    QWindowSystemInterface::handleTouchEvent<QWindowSystemInterface::SynchronousDelivery>(
        m_window, tsMs, m_evdevDevice, pts);
    m_qtTouchesActive = (activeSent > 0);
}

void TouchPipeline::cancelQtTouches()
{
    m_hasPendingMove = false;
    clearEdgeDefer();
    m_qtSlotActive.fill(false);
    m_qtSlotIds.fill(-1);
    if (!m_qtTouchesActive || !m_window || !m_evdevDevice) {
        m_qtTouchesActive = false;
        return;
    }
    QWindowSystemInterface::handleTouchCancelEvent<QWindowSystemInterface::SynchronousDelivery>(
        m_window, m_evdevDevice);
    m_qtTouchesActive = false;
}

bool TouchPipeline::eventFilter(QObject *watched, QEvent *event)
{
    if (m_sendingCancel || watched != m_window || !event)
        return false;

    const auto type = event->type();
    if (type != QEvent::TouchBegin && type != QEvent::TouchUpdate
        && type != QEvent::TouchEnd && type != QEvent::TouchCancel) {
        return false;
    }

    auto *touchEv = static_cast<QTouchEvent *>(event);
    // Events injected by our own EvdevTouchReader already passed through SystemGestureRecognizer.
    if (touchEv->pointingDevice() == m_evdevDevice)
        return false;

    return handleExternalQtTouch(touchEv);
}

bool TouchPipeline::handleExternalQtTouch(QTouchEvent *ev)
{
    if (!m_displayOn || !m_window)
        return false;

    if (ev->type() == QEvent::TouchCancel) {
        m_gesture.reset();
        m_suppressingExternal = false;
        m_qtSlotIds.fill(-1);
        return false;
    }

    TouchFrame frame {};
    frame.timestampNs = monotonicNowNs();
    int activeCount = 0;

    const auto &pts = ev->points();
    const int n = std::min(int(pts.size()), kMaxTouchSlots);
    // Сохраняем стабильный номер слота за каждым pt.id(), чтобы отпускание пальца 0 не сдвигало слот пальца 1.
    auto slotForId = [&](int id) -> int {
        for (int s = 0; s < kMaxTouchSlots; ++s)
            if (m_qtSlotIds[size_t(s)] == id) return s;
        for (int s = 0; s < kMaxTouchSlots; ++s) {
            if (m_qtSlotIds[size_t(s)] < 0) {
                m_qtSlotIds[size_t(s)] = id;
                return s;
            }
        }
        return 0;
    };
    for (int i = 0; i < n; ++i) {
        const auto &pt = pts.at(i);
        const int sIdx = slotForId(pt.id());
        auto &slot = frame.points[size_t(sIdx)];
        slot.slot = sIdx;
        slot.trackingId = pt.id();
        const auto st = pt.state();
        slot.down = (st == QEventPoint::State::Pressed);
        slot.up = (st == QEventPoint::State::Released);
        slot.active = !slot.up;
        if (slot.up)
            m_qtSlotIds[size_t(sIdx)] = -1;

        // Qt scene position in window logical coords -> physical panel px -> rotated logical dp.
        const QPointF p = pt.position();
        slot.panelX = float(p.x() * m_dpr);
        slot.panelY = float(p.y() * m_dpr);
        panelToLogicalDp(slot.panelX, slot.panelY, float(m_panelW), float(m_panelH),
                         m_sceneRotation, float(m_dpr), slot.x, slot.y);
        slot.pressure = float(pt.pressure());
        if (slot.active)
            ++activeCount;
    }
    if (activeCount == 0)
        m_qtSlotIds.fill(-1);
    frame.activeCount = activeCount;

    emit touchActivity();

    const auto decision = m_gesture.processFrame(frame);
    if (decision == SystemGestureRecognizer::Decision::Consumed) {
        if (!m_suppressingExternal && ev->type() != QEvent::TouchBegin && ev->pointingDevice()) {
            // Cancel any partial touch already delivered to QML/Wayland before the edge gesture triggered.
            m_sendingCancel = true;
            QTouchEvent cancelEv(QEvent::TouchCancel, ev->pointingDevice());
            QCoreApplication::sendEvent(m_window, &cancelEv);
            m_sendingCancel = false;
        }
        m_suppressingExternal = (activeCount > 0);
        if (activeCount > 0)
            startTicker();
        else
            stopTicker();
        ev->accept();
        return true;
    }

    if (decision == SystemGestureRecognizer::Decision::DeferPending && activeCount > 0)
        startTicker();
    else if (activeCount == 0) {
        m_suppressingExternal = false;
        stopTicker();
    }

    return false;
}

} // namespace naomi::touch
