#include "client_touch_router.h"
#include "touch_pipeline.h"

#include <QTouchEvent>
#include <QWaylandClient>
#include <QWaylandCompositor>
#include <QWaylandKeyboard>
#include <QWaylandPointer>
#include <QWaylandQuickShellSurfaceItem>
#include <QWaylandSeat>
#include <QWaylandSurface>
#include <QWaylandView>
#include <QtWaylandCompositor/private/qwaylandkeyboard_p.h>
#include <QtWaylandCompositor/private/qwaylandpointer_p.h>
#if __has_include(<QtWaylandCompositor/private/qwaylandtouch_p.h>)
#include <QtWaylandCompositor/private/qwaylandtouch_p.h>
#define NAOMI_HAS_WAYLAND_TOUCH_PRIVATE 1
#endif
#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

#include <algorithm>
#include <cmath>

namespace naomi::touch {

namespace {
constexpr qreal kTapSlopDp = 10.0;
constexpr qreal kDoubleTapSlopDp = 24.0;
constexpr int64_t kDoubleTapWindowNs = 300'000'000; // 300 ms
constexpr int kLongPressMs = 450;
constexpr uint32_t kXkbLeftCtrl = 37;
constexpr int kSubpixelStepsPerUnit = 16; // 1/16 axis unit = 16 wl_fixed_t (qRound(1/16*12)=1 for Qt clients)
constexpr qreal kPinchStepDp = 6.0;
} // namespace

// VSync-locked fling animation driver: advances SplineScroller2D strictly once per display frame
// (120 Hz / 144 Hz / 60 Hz) via Qt's unified animation driver, eliminating 125 Hz vs 120/144 Hz beat.
class ClientTouchRouter::FlingTicker final : public QAbstractAnimation {
public:
    explicit FlingTicker(ClientTouchRouter *router)
        : QAbstractAnimation(router)
        , m_router(router)
    {
    }
    int duration() const override { return -1; }
protected:
    void updateCurrentTime(int) override
    {
        if (m_router)
            m_router->stepFling();
    }
private:
    ClientTouchRouter *m_router;
};

ClientTouchRouter::ClientTouchRouter(QWaylandQuickShellSurfaceItem *item, QObject *parent)
    : QObject(parent ? parent : item)
    , m_item(item)
{
    m_longPressTimer.setSingleShot(true);
    m_longPressTimer.setInterval(kLongPressMs);
    connect(&m_longPressTimer, &QTimer::timeout, this, &ClientTouchRouter::onLongPressTimeout);

    m_flingTicker = new FlingTicker(this);
}

ClientTouchRouter::~ClientTouchRouter()
{
    reset();
}

void ClientTouchRouter::setMode(Mode mode)
{
    if (m_mode == mode)
        return;
    reset();
    m_mode = mode;
}

void ClientTouchRouter::setScrollSpeedPercent(int percent) noexcept
{
    m_scrollSpeedPercent = std::clamp(percent, 10, 200);
}

bool ClientTouchRouter::clientSupportsWlTouch(QWaylandSeat *seat) const
{
#if defined(NAOMI_HAS_WAYLAND_TOUCH_PRIVATE)
    if (!seat || !seat->touch() || !m_item || !m_item->surface() || !m_item->surface()->client())
        return false;
    auto *touchPriv = static_cast<QWaylandTouchPrivate *>(QObjectPrivate::get(seat->touch()));
    if (!touchPriv)
        return false;
    return !touchPriv->resourceMap().values(m_item->surface()->client()->client()).isEmpty();
#else
    return seat && seat->isTouchSupported();
#endif
}

ClientTouchRouter::Mode ClientTouchRouter::resolveEffectiveMode(QWaylandSeat *seat) const
{
    if (m_mode != Mode::Auto)
        return m_mode;

    // Auto heuristic: clients that bind wl_touch receive native 10-finger touch,
    // except known pointer-oriented desktop apps (handled via KineticPointerShim).
    return clientSupportsWlTouch(seat) ? Mode::NativeWaylandTouch : Mode::KineticPointerShim;
}

void ClientTouchRouter::sendPointerFrameForSeat(QWaylandSeat *seat) const
{
    if (!m_pointerFrames || !m_item || !m_item->surface() || !m_item->surface()->client()
        || !seat || !seat->pointer())
        return;
    auto *pointer = static_cast<QWaylandPointerPrivate *>(QObjectPrivate::get(seat->pointer()));
    const auto resources = pointer->resourceMap().values(m_item->surface()->client()->client());
    for (QtWaylandServer::wl_pointer::Resource *resource : resources) {
        if (wl_resource_get_version(resource->handle) >= WL_POINTER_FRAME_SINCE_VERSION)
            pointer->send_frame(resource->handle);
    }
}

void ClientTouchRouter::flushWaylandDisplay() const
{
    if (m_item && m_item->compositor() && m_item->compositor()->display())
        wl_display_flush_clients(m_item->compositor()->display());
}

void ClientTouchRouter::sendAxisSourceFinger(QWaylandSeat *seat) const
{
    if (!m_item || !m_item->surface() || !m_item->surface()->client() || !seat || !seat->pointer())
        return;
    auto *pointer = static_cast<QWaylandPointerPrivate *>(QObjectPrivate::get(seat->pointer()));
    const auto resources = pointer->resourceMap().values(m_item->surface()->client()->client());
    for (QtWaylandServer::wl_pointer::Resource *resource : resources) {
        if (wl_resource_get_version(resource->handle) >= WL_POINTER_AXIS_SOURCE_SINCE_VERSION)
            wl_pointer_send_axis_source(resource->handle, WL_POINTER_AXIS_SOURCE_FINGER);
    }
}

void ClientTouchRouter::sendAxisStop(QWaylandSeat *seat, uint32_t timestampMs) const
{
    if (!m_item || !m_item->surface() || !m_item->surface()->client() || !seat || !seat->pointer())
        return;
    auto *pointer = static_cast<QWaylandPointerPrivate *>(QObjectPrivate::get(seat->pointer()));
    const auto resources = pointer->resourceMap().values(m_item->surface()->client()->client());
    for (QtWaylandServer::wl_pointer::Resource *resource : resources) {
        if (wl_resource_get_version(resource->handle) >= WL_POINTER_AXIS_STOP_SINCE_VERSION) {
            wl_pointer_send_axis_stop(resource->handle, timestampMs, WL_POINTER_AXIS_VERTICAL_SCROLL);
            wl_pointer_send_axis_stop(resource->handle, timestampMs, WL_POINTER_AXIS_HORIZONTAL_SCROLL);
        }
        if (wl_resource_get_version(resource->handle) >= WL_POINTER_FRAME_SINCE_VERSION)
            pointer->send_frame(resource->handle);
    }
    flushWaylandDisplay();
}

void ClientTouchRouter::setCtrlModifier(QWaylandSeat *seat, bool pressed)
{
    if (m_ctrlHeld == pressed)
        return;
    if (!seat || !seat->keyboard()) {
        m_ctrlHeld = false;
        return;
    }
    auto *kb = QWaylandKeyboardPrivate::get(seat->keyboard());
    if (kb) {
        kb->updateModifierState(kXkbLeftCtrl,
                                pressed ? WL_KEYBOARD_KEY_STATE_PRESSED : WL_KEYBOARD_KEY_STATE_RELEASED);
    }
    m_ctrlHeld = pressed;
}

void ClientTouchRouter::sendScrollDelta(QWaylandSeat *seat, const QPointF &delta, bool fromFling)
{
    if (!m_item || !m_item->view() || !m_item->surface() || !m_item->surface()->client() || !seat || !seat->pointer())
        return;
    // Qt's QWaylandPointer::sendMouseWheelEvent uses integer wl_fixed_from_int(-delta / 12), which
    // truncates sub-1.0 deltas to 0 and turns slow drags / flings into 20-30 FPS jumps.
    // Emit true 24.8 fixed-point wl_pointer_send_axis directly in 1/16th-unit steps (16 wl_fixed_t).
    const qreal speed = qreal(m_scrollSpeedPercent) / 100.0;
    const QPointF deltaSteps = delta * speed * qreal(kSubpixelStepsPerUnit);
    if ((deltaSteps.x() > 0.0 && m_scrollRemainder.x() < 0.0) || (deltaSteps.x() < 0.0 && m_scrollRemainder.x() > 0.0))
        m_scrollRemainder.setX(0.0);
    if ((deltaSteps.y() > 0.0 && m_scrollRemainder.y() < 0.0) || (deltaSteps.y() < 0.0 && m_scrollRemainder.y() > 0.0))
        m_scrollRemainder.setY(0.0);
    const QPointF scaled = deltaSteps + m_scrollRemainder;
    const QPoint steps(int(std::trunc(scaled.x())), int(std::trunc(scaled.y())));
    m_scrollRemainder = scaled - QPointF(steps);
    if (steps.isNull())
        return;

    if (seat->mouseFocus() != m_item->view()) {
        if (fromFling) {
            // Do not steal pointer focus from another Split-Screen pane during inertia fling.
            stopFling(false);
            return;
        }
        seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(m_startLocal), m_startScene);
    }

    auto *pointer = static_cast<QWaylandPointerPrivate *>(QObjectPrivate::get(seat->pointer()));
    const auto resources = pointer->resourceMap().values(m_item->surface()->client()->client());
    if (resources.isEmpty())
        return;

    const uint32_t tsMs = uint32_t(monotonicNowNs() / 1'000'000LL);
    const wl_fixed_t fixedX = wl_fixed_from_double(-qreal(steps.x()) / qreal(kSubpixelStepsPerUnit));
    const wl_fixed_t fixedY = wl_fixed_from_double(-qreal(steps.y()) / qreal(kSubpixelStepsPerUnit));

    for (QtWaylandServer::wl_pointer::Resource *resource : resources) {
        const int ver = wl_resource_get_version(resource->handle);
        if (!fromFling && ver >= WL_POINTER_AXIS_SOURCE_SINCE_VERSION)
            wl_pointer_send_axis_source(resource->handle, WL_POINTER_AXIS_SOURCE_FINGER);
        if (fixedX != 0)
            wl_pointer_send_axis(resource->handle, tsMs, WL_POINTER_AXIS_HORIZONTAL_SCROLL, fixedX);
        if (fixedY != 0)
            wl_pointer_send_axis(resource->handle, tsMs, WL_POINTER_AXIS_VERTICAL_SCROLL, fixedY);
        if (m_pointerFrames && ver >= WL_POINTER_FRAME_SINCE_VERSION)
            pointer->send_frame(resource->handle);
    }
    flushWaylandDisplay();
    TouchPipeline::notifyInteraction();
}

void ClientTouchRouter::startFlingTicker()
{
    if (m_flingTicker && m_flingTicker->state() != QAbstractAnimation::Running)
        m_flingTicker->start();
}

void ClientTouchRouter::stopFlingTicker()
{
    if (m_flingTicker && m_flingTicker->state() == QAbstractAnimation::Running)
        m_flingTicker->stop();
}

void ClientTouchRouter::stopFling(bool sendStop)
{
    const bool wasRunning = !m_scroller.isFinished();
    m_scroller.stop();
    stopFlingTicker();
    if (wasRunning && sendStop && m_activeSeat)
        sendAxisStop(m_activeSeat, uint32_t(monotonicNowNs() / 1'000'000LL));
}

void ClientTouchRouter::stepFling()
{
    if (m_scroller.isFinished() || !m_item || !m_item->isVisible() || !m_item->inputEventsEnabled()
        || !m_item->surface() || !m_item->view() || !m_activeSeat) {
        stopFling(false);
        return;
    }

    const int64_t nowNs = monotonicNowNs();
    const auto delta = m_scroller.advance(nowNs);
    if (std::fabs(delta.dx) > 0.001f || std::fabs(delta.dy) > 0.001f) {
        TouchPipeline::notifyInteraction();
        sendScrollDelta(m_activeSeat, QPointF(qreal(delta.dx), qreal(delta.dy)), true);
    }

    if (m_scroller.isFinished()) {
        stopFlingTicker();
        sendAxisStop(m_activeSeat, uint32_t(nowNs / 1'000'000LL));
    }
}

void ClientTouchRouter::onLongPressTimeout()
{
    if (m_primaryId < 0 || m_scrolling || m_pinching || !m_item || !m_item->view() || !m_activeSeat)
        return;

    // Arm long-press: defer LeftButton press until pointer moves past drag slop,
    // so stationary release fires a pure RightButton context menu without an unwanted Left click.
    m_longPressActive = true;
    m_longPressMoved = false;
    emit hapticRequested(16);
    emit pointerPressed();
    if (m_item->focusOnClick())
        m_item->takeFocus(m_activeSeat);
    m_activeSeat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(m_startLocal), m_startScene);
    sendPointerFrameForSeat(m_activeSeat);
}

void ClientTouchRouter::cancelActiveTouch()
{
    // Called on Qt touchUngrabEvent (which Qt 6 also fires right after normal TouchEnd!).
    // Release any in-progress finger/drag/pinch state, but preserve a post-release kinetic fling.
    m_longPressTimer.stop();
    if (m_longPressActive && m_longPressMoved && m_activeSeat) {
        m_activeSeat->sendMouseReleaseEvent(Qt::LeftButton);
        sendPointerFrameForSeat(m_activeSeat);
        flushWaylandDisplay();
    }
    if (m_ctrlHeld && m_activeSeat)
        setCtrlModifier(m_activeSeat, false);

    m_primaryId = -1;
    m_scrolling = false;
    m_caughtFling = false;
    m_longPressActive = false;
    m_longPressMoved = false;
    m_pinching = false;
    m_pinchIdA = -1;
    m_pinchIdB = -1;
    m_pinchLastDist = 0.0;
    m_pinchAccum = 0.0;
    m_velocity.clear();
}

void ClientTouchRouter::reset()
{
    stopFling(false);
    cancelActiveTouch();
    m_scrollRemainder = {};
}

bool ClientTouchRouter::handleTouchEvent(QTouchEvent *event)
{
    if (!m_item || !event)
        return false;

    if (!m_item->inputEventsEnabled() || !m_item->surface() || !m_item->view() || !m_item->compositor()) {
        reset();
        return false;
    }

    QWaylandSeat *seat = m_item->compositor()->seatFor(event);
    if (!seat) {
        reset();
        return false;
    }

    const Mode effectiveMode = resolveEffectiveMode(seat);
    if (effectiveMode == Mode::NativeWaylandTouch) {
        // Direct 10-finger native wl_touch via QWaylandQuickShellSurfaceItem.
        if (m_primaryId >= 0 || isFlinging())
            reset();
        return false;
    }

    m_activeSeat = seat;
    const auto type = event->type();
    if (type == QEvent::TouchCancel) {
        reset();
        event->accept();
        return true;
    }

    const auto &points = event->points();
    const int64_t nowNs = monotonicNowNs();
    const int64_t pipeNs = TouchPipeline::lastInjectedTimestampNs();
    // Prefer exact nanosecond CLOCK_MONOTONIC timestamp from TouchPipeline when synchronous delivery
    // matches this event's millisecond bucket, eliminating ±12–25% velocity quantization at 120/144 Hz.
    const int64_t sampleNs = (event->timestamp() > 0)
        ? ((pipeNs > 0 && std::llabs(pipeNs / 1'000'000LL - int64_t(event->timestamp())) <= 1)
               ? pipeNs
               : int64_t(event->timestamp()) * 1'000'000LL)
        : nowNs;

    // 2-finger pinch zoom -> Ctrl + vertical axis scroll.
    int activePointsCount = 0;
    const QEventPoint *ptA = nullptr;
    const QEventPoint *ptB = nullptr;
    for (const auto &pt : points) {
        if (pt.state() != QEventPoint::State::Released) {
            if (!ptA) ptA = &pt;
            else if (!ptB) ptB = &pt;
            ++activePointsCount;
        }
    }

    if (activePointsCount >= 2 && ptA && ptB) {
        m_longPressTimer.stop();
        stopFling(true);
        if (m_longPressActive) {
            if (m_longPressMoved) {
                seat->sendMouseReleaseEvent(Qt::LeftButton);
                sendPointerFrameForSeat(seat);
            }
            m_longPressActive = false;
            m_longPressMoved = false;
        }

        const QPointF pA = m_item->mapToScene(ptA->position());
        const QPointF pB = m_item->mapToScene(ptB->position());
        const qreal dist = std::hypot(pA.x() - pB.x(), pA.y() - pB.y());
        const QPointF midLocal = (ptA->position() + ptB->position()) * 0.5;
        const QPointF midScene = (pA + pB) * 0.5;

        if (!m_pinching) {
            m_pinching = true;
            m_scrolling = true;
            m_pinchIdA = ptA->id();
            m_pinchIdB = ptB->id();
            m_pinchLastDist = dist;
            m_pinchAccum = 0.0;
            seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(midLocal), midScene);
            sendPointerFrameForSeat(seat);
            setCtrlModifier(seat, true);
        } else {
            const qreal dDist = dist - m_pinchLastDist;
            m_pinchLastDist = dist;
            m_pinchAccum += dDist;
            if (std::fabs(m_pinchAccum) >= kPinchStepDp) {
                const int step = int(m_pinchAccum / kPinchStepDp);
                m_pinchAccum -= qreal(step) * kPinchStepDp;
                setCtrlModifier(seat, true);
                seat->sendMouseWheelEvent(Qt::Vertical, step * 60);
                sendPointerFrameForSeat(seat);
                flushWaylandDisplay();
            }
        }
        event->accept();
        return true;
    }

    if (m_pinching) {
        setCtrlModifier(seat, false);
        if (type == QEvent::TouchEnd || activePointsCount == 0)
            reset();
        event->accept();
        return true;
    }

    // Single-finger TouchBegin.
    if (type == QEvent::TouchBegin) {
        const bool wasFlinging = isFlinging();
        stopFling(true); // Instant catch-to-stop!
        m_longPressTimer.stop();
        m_velocity.clear();
        m_scrollRemainder = {};
        m_scrolling = false;
        m_longPressActive = false;
        m_longPressMoved = false;
        m_caughtFling = wasFlinging;

        if (points.isEmpty() || !m_item->inputRegionContains(points.constFirst().position())) {
            m_primaryId = -1;
            event->ignore();
            return true;
        }

        const auto &primary = points.constFirst();
        m_primaryId = primary.id();
        m_startLocal = m_lastLocal = primary.position();
        m_startScene = m_lastScene = m_item->mapToScene(m_startLocal);

        m_velocity.addMovement(m_primaryId, sampleNs, float(m_startLocal.x()), float(m_startLocal.y()));
        seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(m_startLocal), m_startScene);
        sendPointerFrameForSeat(seat);

        if (!m_caughtFling)
            m_longPressTimer.start();

        event->accept();
        return true;
    }

    if (m_primaryId < 0) {
        event->ignore();
        return true;
    }

    event->accept();
    const auto primaryIt = std::find_if(points.cbegin(), points.cend(), [this](const QEventPoint &pt) {
        return pt.id() == m_primaryId;
    });
    if (primaryIt == points.cend()) {
        if (type == QEvent::TouchEnd)
            reset();
        return true;
    }

    const QPointF posLocal = primaryIt->position();
    const QPointF posScene = m_item->mapToScene(posLocal);
    const QPointF fromStart = posScene - m_startScene;
    const qreal distSq = QPointF::dotProduct(fromStart, fromStart);

    const bool isRelease = (type == QEvent::TouchEnd || primaryIt->state() == QEventPoint::State::Released);
    if (!isRelease)
        m_velocity.addMovement(m_primaryId, sampleNs, float(posLocal.x()), float(posLocal.y()));

    // Long-press: drag after moving past slop presses LMB; stationary release fires pure Right Click.
    if (m_longPressActive) {
        if (!m_longPressMoved && distSq > kTapSlopDp * kTapSlopDp) {
            m_longPressMoved = true;
            seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(m_startLocal), m_startScene);
            seat->sendMousePressEvent(Qt::LeftButton);
            sendPointerFrameForSeat(seat);
        }

        if (m_longPressMoved) {
            seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(posLocal), posScene);
            sendPointerFrameForSeat(seat);
        }

        if (type == QEvent::TouchEnd || primaryIt->state() == QEventPoint::State::Released) {
            if (m_longPressMoved) {
                seat->sendMouseReleaseEvent(Qt::LeftButton);
                sendPointerFrameForSeat(seat);
            } else {
                // Stationary long-press + release without moving -> context menu (Right Click) only.
                seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(m_startLocal), m_startScene);
                seat->sendMousePressEvent(Qt::RightButton);
                sendPointerFrameForSeat(seat);
                seat->sendMouseReleaseEvent(Qt::RightButton);
                sendPointerFrameForSeat(seat);
            }
            m_longPressActive = false;
            m_longPressMoved = false;
            m_primaryId = -1;
            m_velocity.clear();
        }
        return true;
    }

    if (!m_scrolling && distSq > kTapSlopDp * kTapSlopDp) {
        m_scrolling = true;
        m_longPressTimer.stop();
    }

    if (type == QEvent::TouchEnd || primaryIt->state() == QEventPoint::State::Released) {
        m_longPressTimer.stop();

        if (!m_scrolling && !m_caughtFling) {
            // Stabilize double-tap position to the first tap point when within 300 ms and 24 dp.
            QPointF clickLocal = m_startLocal;
            QPointF clickScene = m_startScene;
            const QPointF tapDelta = m_startScene - m_lastTapScene;
            if ((nowNs - m_lastTapTimeNs) <= kDoubleTapWindowNs
                && QPointF::dotProduct(tapDelta, tapDelta) <= kDoubleTapSlopDp * kDoubleTapSlopDp) {
                clickLocal = m_lastTapLocal;
                clickScene = m_lastTapScene;
                m_lastTapTimeNs = 0; // third tap starts fresh
            } else {
                m_lastTapTimeNs = nowNs;
                m_lastTapLocal = m_startLocal;
                m_lastTapScene = m_startScene;
            }

            emit pointerPressed();
            if (m_item->focusOnClick())
                m_item->takeFocus(seat);
            seat->sendMouseMoveEvent(m_item->view(), m_item->mapToSurface(clickLocal), clickScene);
            seat->sendMousePressEvent(Qt::LeftButton);
            sendPointerFrameForSeat(seat);
            seat->sendMouseReleaseEvent(Qt::LeftButton);
            sendPointerFrameForSeat(seat);
            flushWaylandDisplay();
        } else if (m_scrolling) {
            if (effectiveMode == Mode::PointerShimNoFling) {
                // Client owns its own kinetic inertia (e.g. StreamTube GPUI with STREAMTUBE_TOUCH_INERTIA=1):
                // emit clean axis_stop without launching a duplicate compositor fling.
                sendAxisStop(seat, uint32_t(nowNs / 1'000'000LL));
            } else {
                // Launch Android SplineOverScroller inertia from item-local LSQ2 velocity
                // (rotation-invariant across 0/90/180/270 deg and matching stepLocal coordinates).
                const auto vel = m_velocity.computeVelocity(m_primaryId, sampleNs);
                const QPointF origin = m_item->mapToScene(QPointF(0.0, 0.0));
                const QPointF ux = m_item->mapToScene(QPointF(1.0, 0.0)) - origin;
                const QPointF uy = m_item->mapToScene(QPointF(0.0, 1.0)) - origin;
                const float sx = std::max(0.05f, float(std::hypot(ux.x(), ux.y())));
                const float sy = std::max(0.05f, float(std::hypot(uy.x(), uy.y())));
                const float sceneSpeed = std::hypot(vel.vx * sx, vel.vy * sy);
                if (sceneSpeed >= 65.0f) {
                    m_scroller.fling(vel.vx, vel.vy, nowNs);
                    if (!m_scroller.isFinished())
                        startFlingTicker();
                    else
                        sendAxisStop(seat, uint32_t(nowNs / 1'000'000LL));
                } else {
                    sendAxisStop(seat, uint32_t(nowNs / 1'000'000LL));
                }
            }
        }

        m_primaryId = -1;
        m_scrolling = false;
        m_caughtFling = false;
        m_velocity.clear();
        return true;
    }

    const QPointF stepLocal = posLocal - m_lastLocal;
    m_lastLocal = posLocal;
    m_lastScene = posScene;

    if (m_scrolling && !stepLocal.isNull())
        sendScrollDelta(seat, stepLocal, false);

    return true;
}

} // namespace naomi::touch
