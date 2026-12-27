#include "gesture_recognizer.h"

#include <algorithm>
#include <cmath>

namespace naomi::touch {

SystemGestureRecognizer::SystemGestureRecognizer(QObject *parent)
    : QObject(parent)
{
    m_immersiveTimer.setSingleShot(true);
    connect(&m_immersiveTimer, &QTimer::timeout, this, [this] {
        m_immersiveArmed = false;
        if (m_immersiveHintVisible) {
            m_immersiveHintVisible = false;
            m_immersiveHintEdge.clear();
            emit immersiveChanged();
        }
    });
}

void SystemGestureRecognizer::setScreenSize(float widthDp, float heightDp)
{
    if (widthDp > 100.0f && heightDp > 100.0f) {
        m_widthDp = widthDp;
        m_heightDp = heightDp;
    }
}

QString SystemGestureRecognizer::stateName() const
{
    switch (m_state) {
    case State::Idle: return QStringLiteral("idle");
    case State::EdgePending: return QStringLiteral("edgePending");
    case State::HomeDrag: return QStringLiteral("homeDrag");
    case State::RecentsHold: return QStringLiteral("recentsHold");
    case State::QuickSwitchArc: return QStringLiteral("quickSwitch");
    case State::BackDrag: return QStringLiteral("backDrag");
    case State::ShadeLeft: return QStringLiteral("shadeLeft");
    case State::ControlCenterRight: return QStringLiteral("controlCenterRight");
    case State::ThreeFingerShot: return QStringLiteral("threeFingerShot");
    case State::PassToClient: return QStringLiteral("passToClient");
    case State::SpringSettle: return QStringLiteral("springSettle");
    }
    return QStringLiteral("idle");
}

bool SystemGestureRecognizer::isActive() const noexcept
{
    switch (m_state) {
    case State::HomeDrag:
    case State::RecentsHold:
    case State::QuickSwitchArc:
    case State::BackDrag:
    case State::ShadeLeft:
    case State::ControlCenterRight:
    case State::ThreeFingerShot:
        return true;
    default:
        return false;
    }
}

void SystemGestureRecognizer::setImmersiveMode(bool on)
{
    if (m_immersiveMode == on)
        return;
    m_immersiveMode = on;
    if (!on) {
        m_immersiveArmed = false;
        m_immersiveHintVisible = false;
        m_immersiveHintEdge.clear();
        m_immersiveTimer.stop();
    }
    emit immersiveChanged();
}

void SystemGestureRecognizer::setHasActiveWindow(bool on)
{
    if (m_hasActiveWindow == on)
        return;
    m_hasActiveWindow = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setOverlayOpen(bool on)
{
    if (m_overlayOpen == on)
        return;
    m_overlayOpen = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setKeyboardVisible(bool on)
{
    if (m_keyboardVisible == on)
        return;
    m_keyboardVisible = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setRecentsOpen(bool on)
{
    if (m_recentsOpen == on)
        return;
    m_recentsOpen = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setBottomCornersEnabled(bool on)
{
    if (m_bottomCornersEnabled == on)
        return;
    m_bottomCornersEnabled = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setSuppressThreeFinger(bool on)
{
    if (m_suppressThreeFinger == on)
        return;
    m_suppressThreeFinger = on;
    emit contextChanged();
}

void SystemGestureRecognizer::setLockScreenActive(bool on)
{
    if (m_lockScreenActive == on)
        return;
    m_lockScreenActive = on;
    if (on && m_state != State::Idle)
        reset(true);
    emit contextChanged();
}

void SystemGestureRecognizer::setEdgeExclusionBand(int side, float yMinDp, float yMaxDp)
{
    if (side == 0) {
        m_leftExclusion = {};
        m_rightExclusion = {};
        return;
    }
    const EdgeExclusionBand band = (yMinDp < yMaxDp) ? EdgeExclusionBand{true, yMinDp, yMaxDp} : EdgeExclusionBand{};
    if (side < 0)
        m_leftExclusion = band;
    else
        m_rightExclusion = band;
}

void SystemGestureRecognizer::notifySettling(bool settling)
{
    if (settling) {
        if (m_state == State::Idle)
            setState(State::SpringSettle);
    } else if (m_state == State::SpringSettle) {
        setState(State::Idle);
    }
}

void SystemGestureRecognizer::reset(bool emitCancel)
{
    const State prevState = m_state;
    m_primaryId = -1;
    m_pendingZone = EdgeZone::None;
    m_shadeOrigin = ShadeOrigin::Top;
    m_recentsLowSpeedSinceNs = 0;
    m_threeFingerTracking = false;
    m_velocity.clear();
    clearBackVisual();
    setState(State::Idle);
    if (!emitCancel)
        return;
    if (prevState == State::BackDrag)
        emit backDragCanceled();
    else if (prevState == State::HomeDrag || prevState == State::RecentsHold)
        emit homeGestureFinished(false, false, 0.0, 0.0);
    else if (prevState == State::QuickSwitchArc)
        emit quickSwitchFinished(0, 0.0);
    else if (prevState == State::ShadeLeft || prevState == State::ControlCenterRight)
        emit shadeFinished(prevState == State::ControlCenterRight ? QStringLiteral("right") : QStringLiteral("left"),
                           false, 0.0);
}

void SystemGestureRecognizer::setState(State next)
{
    if (m_state == next)
        return;
    const bool wasBack = (m_state == State::BackDrag);
    m_state = next;
    if (wasBack && next != State::BackDrag)
        clearBackVisual();
    emit stateChanged();
}

void SystemGestureRecognizer::clearBackVisual()
{
    if (m_backSide != 0 || m_backProgress > 0.0f || m_backTriggered) {
        m_backSide = 0;
        m_backY = 0.0f;
        m_backProgress = 0.0f;
        m_backTriggered = false;
        m_backHapticSent = false;
        emit backChanged();
    }
}

SystemGestureRecognizer::EdgeZone SystemGestureRecognizer::classifyEdge(float x, float y) const noexcept
{
    if (m_lockScreenActive)
        return EdgeZone::None;

    const bool bottomCornersActive = m_bottomCornersEnabled && !m_keyboardVisible && !m_overlayOpen;
    if (bottomCornersActive && y >= (m_heightDp - kBottomCornerOuterDp)) {
        const bool inBottomStrip = y >= (m_heightDp - kBottomCornerBezelDp);
        if (x <= kBottomCornerOuterDp && (x <= kBottomCornerBezelDp || inBottomStrip))
            return EdgeZone::BottomLeft;
        if (x >= (m_widthDp - kBottomCornerOuterDp)
            && (x >= (m_widthDp - kBottomCornerBezelDp) || inBottomStrip)) {
            return EdgeZone::BottomRight;
        }
    }

    // Bottom Home/Quick-Switch strip: active ONLY when an app, overlay, or recents is open
    // so the Home screen FloatingDock / BottomGestureBar never get intercepted.
    if ((m_hasActiveWindow || m_overlayOpen || m_recentsOpen) && y >= (m_heightDp - kBottomZoneAppDp)) {
        if (!bottomCornersActive || (x > kBottomCornerOuterDp && x < (m_widthDp - kBottomCornerOuterDp)))
            return EdgeZone::Bottom;
    }

    // Narrow top corner strips (20 dp tall, 32% each side): frees central 36% of the top edge
    // (browser tabs / status strip) from EdgePending interception.
    if (y <= kTopShadeZoneDp && !m_overlayOpen) {
        if (x <= m_widthDp * kTopCornerFraction)
            return EdgeZone::TopLeft;
        if (x >= m_widthDp * (1.0f - kTopCornerFraction))
            return EdgeZone::TopRight;
    }

    // Left / right edge back zone (18 dp), excluding any docked floating spine band.
    const bool canBack = m_hasActiveWindow || m_overlayOpen || m_keyboardVisible || m_recentsOpen;
    if (canBack && y > 64.0f && y < (m_heightDp - 56.0f)) {
        if (x <= kEdgeBackZoneDp
            && !(m_leftExclusion.active && y >= m_leftExclusion.yMin && y <= m_leftExclusion.yMax)) {
            return EdgeZone::Left;
        }
        if (x >= (m_widthDp - kEdgeBackZoneDp)
            && !(m_rightExclusion.active && y >= m_rightExclusion.yMin && y <= m_rightExclusion.yMax)) {
            return EdgeZone::Right;
        }
    }

    return EdgeZone::None;
}

bool SystemGestureRecognizer::checkImmersiveGuard(EdgeZone zone, int64_t nowNs)
{
    if (!m_immersiveMode || zone == EdgeZone::None)
        return true;

    if (m_immersiveArmed && nowNs <= m_immersiveArmUntilNs) {
        m_immersiveArmed = false;
        m_immersiveHintVisible = false;
        m_immersiveHintEdge.clear();
        m_immersiveTimer.stop();
        emit immersiveChanged();
        return true;
    }

    // First swipe in fullscreen immersive mode shows translucent guard pill for 2.0 s.
    m_immersiveArmed = true;
    m_immersiveArmUntilNs = nowNs + kImmersiveGuardNs;
    m_immersiveHintVisible = true;
    switch (zone) {
    case EdgeZone::Bottom: m_immersiveHintEdge = QStringLiteral("bottom"); break;
    case EdgeZone::BottomLeft: m_immersiveHintEdge = QStringLiteral("bottom-left"); break;
    case EdgeZone::BottomRight: m_immersiveHintEdge = QStringLiteral("bottom-right"); break;
    case EdgeZone::Left: m_immersiveHintEdge = QStringLiteral("left"); break;
    case EdgeZone::Right: m_immersiveHintEdge = QStringLiteral("right"); break;
    case EdgeZone::TopLeft:
    case EdgeZone::TopRight: m_immersiveHintEdge = QStringLiteral("top"); break;
    default: m_immersiveHintEdge.clear(); break;
    }
    m_immersiveTimer.start(2000);
    emit immersiveChanged();
    emit hapticRequested(8);
    return false;
}

void SystemGestureRecognizer::triggerSmartBack()
{
    // Ordered Android-grade SmartBackDispatcher:
    // 1) Dismiss on-screen keyboard
    // 2) Close active shade / drawer / overlay / recents
    // 3) Forward semantic Back to active window (web history / Waydroid KEY_BACK / Escape)
    // 4) Fall back to Home
    if (m_keyboardVisible) {
        emit smartBackHideKeyboard();
        return;
    }
    if (m_overlayOpen || m_recentsOpen) {
        emit smartBackCloseOverlay();
        return;
    }
    if (m_hasActiveWindow) {
        emit smartBackWindow();
        return;
    }
    emit smartBackGoHome();
}

void SystemGestureRecognizer::recordVelocity(const TouchFrame &rawFrame)
{
    for (const auto &s : rawFrame.points) {
        if (s.active && !s.rejected)
            m_velocity.addMovement(s.trackingId, rawFrame.timestampNs, s.x, s.y);
        else if (s.up && s.trackingId >= 0 && s.trackingId != m_primaryId)
            m_velocity.clearPointer(s.trackingId);
    }
}

SystemGestureRecognizer::Decision SystemGestureRecognizer::processFrame(const TouchFrame &frame, bool recordVelocity)
{
    // Count valid (non-rejected) active touches and find primary slot.
    int validCount = 0;
    const TouchSlot *primary = nullptr;
    const TouchSlot *firstValid = nullptr;
    float sumX = 0.0f;
    float sumY = 0.0f;

    for (const auto &s : frame.points) {
        if (s.active && !s.rejected) {
            ++validCount;
            sumX += s.x;
            sumY += s.y;
            if (!firstValid)
                firstValid = &s;
            if (s.trackingId == m_primaryId)
                primary = &s;
        }
        if (recordVelocity && s.active && !s.rejected)
            m_velocity.addMovement(s.trackingId, frame.timestampNs, s.x, s.y);
        else if (recordVelocity && s.up && s.trackingId >= 0 && s.trackingId != m_primaryId)
            m_velocity.clearPointer(s.trackingId);
    }

    // 3-finger gestures: swipe down = screenshot; swipe left/right = switch Quick Workspace
    // (disabled when immersiveMode or stylus is active so games/drawing never misfire).
    const bool anyStylus = std::any_of(frame.points.cbegin(), frame.points.cend(),
                                       [](const TouchSlot &s) { return s.active && s.isStylus; });
    if (validCount == 3 && !isActive() && !anyStylus) {
        const float cx = sumX / 3.0f;
        const float cy = sumY / 3.0f;
        if (!m_threeFingerTracking) {
            m_threeFingerTracking = true;
            m_threeFingerStartX = cx;
            m_threeFingerStartY = cy;
        } else {
            const float dy = cy - m_threeFingerStartY;
            const float dx = cx - m_threeFingerStartX;
            const float absDx = std::fabs(dx);
            const float absDy = std::fabs(dy);
            if (!m_immersiveMode && !m_suppressThreeFinger && !m_lockScreenActive
                && dy > kThreeFingerSwipeDp && dy > absDx * 1.3f) {
                m_threeFingerTracking = false;
                setState(State::ThreeFingerShot);
                emit hapticRequested(18);
                emit threeFingerScreenshot();
                return Decision::Consumed;
            }
            if (!m_immersiveMode && !m_suppressThreeFinger && !m_lockScreenActive
                && absDx > kThreeFingerHorizDp && absDx > absDy * 1.35f) {
                m_threeFingerTracking = false;
                setState(State::ThreeFingerShot); // consume remainder until release
                emit hapticRequested(12);
                emit threeFingerWorkspaceSwipe(dx < 0.0f ? +1 : -1);
                return Decision::Consumed;
            }
        }
    } else if (validCount < 3) {
        m_threeFingerTracking = false;
    }

    // All fingers released.
    if (validCount == 0) {
        const State prevState = m_state;
        TouchSlot releasedSlot {};
        for (const auto &s : frame.points) {
            if (s.up && (s.trackingId == m_primaryId || releasedSlot.trackingId < 0))
                releasedSlot = s;
        }
        releasedSlot.x = m_lastX;
        releasedSlot.y = m_lastY;
        releasedSlot.trackingId = m_primaryId;

        if (isActive()) {
            finishActiveGesture(releasedSlot, frame.timestampNs);
            m_primaryId = -1;
            m_pendingZone = EdgeZone::None;
            m_velocity.clear();
            return Decision::Consumed;
        }

        m_primaryId = -1;
        m_pendingZone = EdgeZone::None;
        m_velocity.clear();
        if (prevState == State::EdgePending) {
            setState(State::Idle);
            return Decision::PassToClient; // quick tap inside edge zone -> let client/UI handle tap
        }
        if (prevState != State::SpringSettle)
            setState(State::Idle);
        return Decision::PassToClient;
    }

    // Zero-Snap Interrupt: finger touches screen while spring is still settling!
    if (m_state == State::SpringSettle && firstValid && firstValid->down) {
        emit gestureInterrupted();
        setState(State::Idle);
    }

    // New gesture starting from Idle.
    if (m_state == State::Idle) {
        if (!firstValid)
            return Decision::PassToClient;

        m_primaryId = firstValid->trackingId;
        m_startX = m_lastX = firstValid->x;
        m_startY = m_lastY = firstValid->y;
        m_downTimeNs = m_lastMoveNs = frame.timestampNs;
        m_recentsLowSpeedSinceNs = 0;

        // Stylus bypasses finger edge gestures so drawing near edges works cleanly.
        if (firstValid->isStylus) {
            setState(State::PassToClient);
            return Decision::PassToClient;
        }

        const EdgeZone zone = classifyEdge(firstValid->x, firstValid->y);
        if (zone != EdgeZone::None && validCount == 1) {
            m_pendingZone = zone;
            setState(State::EdgePending);
            return Decision::DeferPending;
        }

        setState(State::PassToClient);
        return Decision::PassToClient;
    }

    if (m_state == State::ThreeFingerShot)
        return Decision::Consumed;

    if (m_state == State::PassToClient)
        return Decision::PassToClient;

    if (!primary) {
        // Ведущий палец оторвался при наличии второго пальца — завершаем/отменяем активный жест,
        // а не телепортируем координаты к второму пальцу (исключает ложные скачки dx/dy).
        if (isActive()) {
            TouchSlot releasedSlot {};
            releasedSlot.x = m_lastX;
            releasedSlot.y = m_lastY;
            releasedSlot.trackingId = m_primaryId;
            finishActiveGesture(releasedSlot, frame.timestampNs);
            m_primaryId = -1;
            m_pendingZone = EdgeZone::None;
            m_velocity.clear();
            return Decision::Consumed;
        }
        m_primaryId = -1;
        m_pendingZone = EdgeZone::None;
        setState(State::PassToClient);
        return Decision::PassToClient;
    }

    const float dx = primary->x - m_startX;
    const float dy = primary->y - m_startY;
    m_lastX = primary->x;
    m_lastY = primary->y;
    m_lastMoveNs = frame.timestampNs;

    // Resolve EdgePending into concrete system gesture or release to client.
    if (m_state == State::EdgePending) {
        if (validCount > 1) {
            m_pendingZone = EdgeZone::None;
            setState(State::PassToClient);
            return Decision::PassToClient;
        }

        const float absDx = std::fabs(dx);
        const float absDy = std::fabs(dy);

        if (m_pendingZone == EdgeZone::Bottom) {
            if (dy < -kSlopDp && absDy >= absDx * 1.0f) {
                if (!checkImmersiveGuard(EdgeZone::Bottom, frame.timestampNs)) {
                    setState(State::ThreeFingerShot); // consume remainder of guarded swipe
                    return Decision::Consumed;
                }
                setState(State::HomeDrag);
                emit homeDragStarted();
            } else if (m_hasActiveWindow && absDx > kQuickSwitchSlopDp && absDx > absDy * 1.3f) {
                if (!checkImmersiveGuard(EdgeZone::Bottom, frame.timestampNs)) {
                    setState(State::ThreeFingerShot);
                    return Decision::Consumed;
                }
                setState(State::QuickSwitchArc);
            } else if ((frame.timestampNs - m_downTimeNs) > kEdgePendingTimeoutNs || dy > kSlopDp) {
                m_pendingZone = EdgeZone::None;
                setState(State::PassToClient);
                return Decision::PassToClient;
            } else {
                return Decision::DeferPending;
            }
        } else if (m_pendingZone == EdgeZone::Left || m_pendingZone == EdgeZone::Right) {
            const float inward = (m_pendingZone == EdgeZone::Left) ? dx : -dx;
            if (inward > kSlopDp && absDy < 0.75f * inward) {
                if (!checkImmersiveGuard(m_pendingZone, frame.timestampNs)) {
                    setState(State::ThreeFingerShot);
                    return Decision::Consumed;
                }
                m_backSide = (m_pendingZone == EdgeZone::Left) ? -1 : +1;
                m_backY = primary->y;
                m_backProgress = 0.0f;
                m_backTriggered = false;
                m_backHapticSent = false;
                setState(State::BackDrag);
            } else if (absDy > kSlopDp * 1.15f || inward < -kSlopDp
                       || (frame.timestampNs - m_downTimeNs) > kEdgePendingTimeoutNs) {
                m_pendingZone = EdgeZone::None;
                setState(State::PassToClient);
                return Decision::PassToClient;
            } else {
                return Decision::DeferPending;
            }
        } else if (m_pendingZone == EdgeZone::TopLeft || m_pendingZone == EdgeZone::TopRight) {
            if (dy > kSlopDp && absDy >= absDx * 1.15f) {
                if (!checkImmersiveGuard(m_pendingZone, frame.timestampNs)) {
                    setState(State::ThreeFingerShot);
                    return Decision::Consumed;
                }
                m_shadeOrigin = ShadeOrigin::Top;
                const bool rightSide = (m_pendingZone == EdgeZone::TopRight);
                setState(rightSide ? State::ControlCenterRight : State::ShadeLeft);
                emit shadeStarted(rightSide ? QStringLiteral("right") : QStringLiteral("left"));
            } else if (absDx > kSlopDp * 1.25f || dy < -kSlopDp
                       || (frame.timestampNs - m_downTimeNs) > kEdgePendingTimeoutNs) {
                m_pendingZone = EdgeZone::None;
                setState(State::PassToClient);
                return Decision::PassToClient;
            } else {
                return Decision::DeferPending;
            }
        } else if (m_pendingZone == EdgeZone::BottomLeft || m_pendingZone == EdgeZone::BottomRight) {
            const float inward = (m_pendingZone == EdgeZone::BottomLeft) ? dx : -dx;
            const float up = -dy;
            const float dist = std::hypot(dx, dy);
            const bool insideCone = (inward > 0.0f && up > 0.0f
                                     && (inward / up) >= 0.45f && (inward / up) <= 2.2f);
            if (inward > kSlopDp && up > kSlopDp && insideCone) {
                if (!checkImmersiveGuard(m_pendingZone, frame.timestampNs)) {
                    setState(State::ThreeFingerShot);
                    return Decision::Consumed;
                }
                m_shadeOrigin = ShadeOrigin::Bottom;
                const bool rightSide = (m_pendingZone == EdgeZone::BottomRight);
                setState(rightSide ? State::ControlCenterRight : State::ShadeLeft);
                emit shadeStarted(rightSide ? QStringLiteral("right") : QStringLiteral("left"));
            } else if ((dist > kSlopDp && !insideCone)
                       || (frame.timestampNs - m_downTimeNs) > kEdgePendingTimeoutNs) {
                m_pendingZone = EdgeZone::None;
                setState(State::PassToClient);
                return Decision::PassToClient;
            } else {
                return Decision::DeferPending;
            }
        }
    }

    // Active continuous gesture tracking (1:1 with finger).
    switch (m_state) {
    case State::HomeDrag:
    case State::RecentsHold: {
        const float lift = std::max(0.0f, -dy);
        const float progress = std::clamp(lift / std::max(240.0f, m_heightDp * 0.42f), 0.0f, 1.0f);
        const float scale = 1.0f - 0.42f * progress;
        const float corner = 28.0f * std::min(1.0f, progress * 2.5f);

        const auto vel = m_velocity.computeVelocity(m_primaryId, frame.timestampNs);
        const float speed = std::hypot(vel.vx, vel.vy);

        if (m_state == State::HomeDrag) {
            if (lift >= kRecentsLiftDp && speed < kRecentsLowSpeed) {
                if (m_recentsLowSpeedSinceNs == 0) {
                    m_recentsLowSpeedSinceNs = frame.timestampNs;
                } else if ((frame.timestampNs - m_recentsLowSpeedSinceNs) >= kRecentsHoldNs) {
                    setState(State::RecentsHold);
                    emit hapticRequested(16);
                    emit recentsHoldTriggered();
                }
            } else {
                m_recentsLowSpeedSinceNs = 0;
            }
        }

        emit homeDragUpdated(qreal(dx), qreal(dy), qreal(progress), qreal(corner), qreal(scale));
        return Decision::Consumed;
    }

    case State::QuickSwitchArc: {
        const float progress = std::clamp(dx / std::max(180.0f, m_widthDp * 0.25f), -1.0f, 1.0f);
        emit quickSwitchUpdated(qreal(dx), qreal(progress));
        return Decision::Consumed;
    }

    case State::BackDrag: {
        const float inward = std::max(0.0f, m_backSide < 0 ? dx : -dx);
        m_backY = primary->y;
        m_backProgress = std::clamp(inward / 96.0f, 0.0f, 1.0f);
        const bool nowTriggered = inward >= kBackTriggerDp;
        if (nowTriggered && !m_backHapticSent) {
            m_backHapticSent = true;
            emit hapticRequested(12);
        } else if (!nowTriggered && m_backHapticSent && inward < kBackTriggerDp * 0.65f) {
            m_backHapticSent = false;
        }
        m_backTriggered = nowTriggered;
        emit backChanged();
        emit backDragUpdated(m_backSide, qreal(m_backProgress), qreal(m_backY), m_backTriggered);
        return Decision::Consumed;
    }

    case State::ShadeLeft:
    case State::ControlCenterRight: {
        const bool rightSide = (m_state == State::ControlCenterRight);
        const QString side = rightSide ? QStringLiteral("right") : QStringLiteral("left");
        float pull = 0.0f;
        if (m_shadeOrigin == ShadeOrigin::Bottom) {
            const float inward = rightSide ? -dx : dx;
            pull = std::hypot(std::max(0.0f, inward), std::max(0.0f, -dy));
        } else {
            pull = std::max(0.0f, dy);
        }
        const float progress = std::clamp(pull / 260.0f, 0.0f, 1.0f);
        emit shadeUpdated(side, qreal(progress), qreal(pull));
        return Decision::Consumed;
    }

    default:
        break;
    }

    return Decision::PassToClient;
}

SystemGestureRecognizer::Decision SystemGestureRecognizer::tick(int64_t nowNs)
{
    if (m_state == State::EdgePending) {
        if ((nowNs - m_downTimeNs) >= kEdgePendingTimeoutNs) {
            m_pendingZone = EdgeZone::None;
            setState(State::PassToClient);
            return Decision::PassToClient;
        }
        return Decision::DeferPending;
    }

    if (m_state == State::HomeDrag) {
        const float lift = std::max(0.0f, -(m_lastY - m_startY));
        if (lift >= kRecentsLiftDp && (nowNs - m_lastMoveNs) >= kRecentsHoldNs) {
            setState(State::RecentsHold);
            emit hapticRequested(16);
            emit recentsHoldTriggered();
            return Decision::Consumed;
        }
    }

    return isActive() ? Decision::Consumed : Decision::PassToClient;
}

void SystemGestureRecognizer::finishActiveGesture(const TouchSlot &primary, int64_t nowNs)
{
    const auto vel = m_velocity.computeVelocity(primary.trackingId, nowNs);
    const float dx = primary.x - m_startX;
    const float dy = primary.y - m_startY;

    switch (m_state) {
    case State::HomeDrag: {
        const float lift = std::max(0.0f, -dy);
        const bool fastUp = vel.vy < -550.0f;
        const bool fastDown = vel.vy > 450.0f;
        const bool toRecents = !fastUp && !fastDown && lift > kRecentsLiftDp && std::fabs(vel.vy) < kRecentsLowSpeed;
        const bool toHome = !toRecents && !fastDown && (fastUp || lift > 110.0f);
        setState(State::SpringSettle);
        emit homeGestureFinished(toHome, toRecents, qreal(vel.vx), qreal(vel.vy));
        break;
    }
    case State::RecentsHold:
        setState(State::SpringSettle);
        emit homeGestureFinished(false, true, qreal(vel.vx), qreal(vel.vy));
        break;

    case State::QuickSwitchArc: {
        int dir = 0;
        if (dx > 72.0f || vel.vx > 450.0f)
            dir = -1; // swipe right -> previous MRU app
        else if (dx < -72.0f || vel.vx < -450.0f)
            dir = +1; // swipe left -> next MRU app
        setState(State::SpringSettle);
        emit quickSwitchFinished(dir, qreal(vel.vx));
        break;
    }

    case State::BackDrag: {
        const float inward = m_backSide < 0 ? dx : -dx;
        const float inwardVel = m_backSide < 0 ? vel.vx : -vel.vx;
        const bool commit = (inward >= kBackTriggerDp && inwardVel > -200.0f)
                            || (inward >= 18.0f && inwardVel >= kBackVelocityTrigger);
        setState(State::Idle);
        if (commit) {
            emit edgeBackCompleted();
            triggerSmartBack();
        } else {
            emit backDragCanceled();
        }
        break;
    }

    case State::ShadeLeft:
    case State::ControlCenterRight: {
        const bool rightSide = (m_state == State::ControlCenterRight);
        const QString side = rightSide ? QStringLiteral("right") : QStringLiteral("left");
        bool open = false;
        float finishVel = vel.vy;
        if (m_shadeOrigin == ShadeOrigin::Bottom) {
            const float inward = rightSide ? -dx : dx;
            const float inwardVel = rightSide ? -vel.vx : vel.vx;
            const float pull = std::hypot(std::max(0.0f, inward), std::max(0.0f, -dy));
            const float diagVel = (inwardVel - vel.vy) * 0.7071f;
            open = (diagVel > 420.0f) || (diagVel > -300.0f && pull >= 90.0f);
            finishVel = diagVel;
        } else {
            const float pull = std::max(0.0f, dy);
            open = (vel.vy > 420.0f) || (vel.vy > -300.0f && pull >= 90.0f);
        }
        m_shadeOrigin = ShadeOrigin::Top;
        setState(State::SpringSettle);
        emit shadeFinished(side, open, qreal(finishVel));
        break;
    }

    case State::ThreeFingerShot:
        setState(State::Idle);
        break;

    default:
        setState(State::Idle);
        break;
    }
}

} // namespace naomi::touch
