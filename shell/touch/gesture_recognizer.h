#pragma once

#include "touch_types.h"
#include "velocity_tracker.h"

#include <QObject>
#include <QString>
#include <QTimer>

namespace naomi::touch {

// C++ finite-state machine for Android-grade tablet system gestures.
// Operates in rotated logical dp coordinates (e.g. 1440x900 landscape, 900x1440 portrait)
// BEFORE events reach Wayland clients.
class SystemGestureRecognizer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString stateName READ stateName NOTIFY stateChanged)
    Q_PROPERTY(bool active READ isActive NOTIFY stateChanged)
    Q_PROPERTY(bool backActive READ backActive NOTIFY backChanged)
    Q_PROPERTY(int backSide READ backSide NOTIFY backChanged)           // -1 left, +1 right, 0 none
    Q_PROPERTY(qreal backY READ backY NOTIFY backChanged)
    Q_PROPERTY(qreal backProgress READ backProgress NOTIFY backChanged) // 0..1
    Q_PROPERTY(bool backTriggered READ backTriggered NOTIFY backChanged)
    Q_PROPERTY(bool immersiveMode READ immersiveMode WRITE setImmersiveMode NOTIFY immersiveChanged)
    Q_PROPERTY(bool immersiveHintVisible READ immersiveHintVisible NOTIFY immersiveChanged)
    Q_PROPERTY(QString immersiveHintEdge READ immersiveHintEdge NOTIFY immersiveChanged)
    Q_PROPERTY(bool hasActiveWindow READ hasActiveWindow WRITE setHasActiveWindow NOTIFY contextChanged)
    Q_PROPERTY(bool overlayOpen READ overlayOpen WRITE setOverlayOpen NOTIFY contextChanged)
    Q_PROPERTY(bool keyboardVisible READ keyboardVisible WRITE setKeyboardVisible NOTIFY contextChanged)
    Q_PROPERTY(bool recentsOpen READ recentsOpen WRITE setRecentsOpen NOTIFY contextChanged)
    Q_PROPERTY(bool bottomCornersEnabled READ bottomCornersEnabled WRITE setBottomCornersEnabled NOTIFY contextChanged)
    Q_PROPERTY(bool suppressThreeFinger READ suppressThreeFinger WRITE setSuppressThreeFinger NOTIFY contextChanged)
    Q_PROPERTY(bool lockScreenActive READ lockScreenActive WRITE setLockScreenActive NOTIFY contextChanged)

public:
    enum class State {
        Idle,
        EdgePending,
        HomeDrag,
        RecentsHold,
        QuickSwitchArc,
        BackDrag,
        ShadeLeft,
        ControlCenterRight,
        ThreeFingerShot,
        PassToClient,
        SpringSettle,
    };
    Q_ENUM(State)

    enum class Decision {
        PassToClient,     // Forward directly to Qt Quick / Wayland client
        DeferPending,     // Hold events briefly while edge gesture resolves
        Consumed,         // System gesture owns this stream (cancel client touch if active)
    };

    enum class EdgeZone {
        None,
        Bottom,
        BottomLeft,
        BottomRight,
        Left,
        Right,
        TopLeft,
        TopRight,
    };

    explicit SystemGestureRecognizer(QObject *parent = nullptr);

    void setScreenSize(float widthDp, float heightDp);
    float screenWidth() const noexcept { return m_widthDp; }
    float screenHeight() const noexcept { return m_heightDp; }

    State state() const noexcept { return m_state; }
    QString stateName() const;
    bool isActive() const noexcept;

    bool backActive() const noexcept { return m_state == State::BackDrag; }
    int backSide() const noexcept { return m_backSide; }
    qreal backY() const noexcept { return qreal(m_backY); }
    qreal backProgress() const noexcept { return qreal(m_backProgress); }
    bool backTriggered() const noexcept { return m_backTriggered; }

    bool immersiveMode() const noexcept { return m_immersiveMode; }
    void setImmersiveMode(bool on);
    bool immersiveHintVisible() const noexcept { return m_immersiveHintVisible; }
    QString immersiveHintEdge() const noexcept { return m_immersiveHintEdge; }

    bool hasActiveWindow() const noexcept { return m_hasActiveWindow; }
    void setHasActiveWindow(bool on);
    bool overlayOpen() const noexcept { return m_overlayOpen; }
    void setOverlayOpen(bool on);
    bool keyboardVisible() const noexcept { return m_keyboardVisible; }
    void setKeyboardVisible(bool on);
    bool recentsOpen() const noexcept { return m_recentsOpen; }
    void setRecentsOpen(bool on);
    bool bottomCornersEnabled() const noexcept { return m_bottomCornersEnabled; }
    void setBottomCornersEnabled(bool on);
    bool suppressThreeFinger() const noexcept { return m_suppressThreeFinger; }
    void setSuppressThreeFinger(bool on);
    bool lockScreenActive() const noexcept { return m_lockScreenActive; }
    void setLockScreenActive(bool on);

    // Exclude a vertical band on the left (-1) or right (+1) edge from Edge Back (e.g. docked
    // floating spine). side == 0 clears both edges; yMinDp >= yMaxDp clears the specified side.
    Q_INVOKABLE void setEdgeExclusionBand(int side, float yMinDp, float yMaxDp);

    // Called by SpringEngine / QML when a gesture settle animation begins or ends
    // so mid-flight re-touch triggers Zero-Snap Interrupt.
    Q_INVOKABLE void notifySettling(bool settling);
    Q_INVOKABLE void reset(bool emitCancel = true);

    // Feed a resampled, palm-filtered frame in logical rotated dp coordinates.
    // Pass recordVelocity=false for VSync-extrapolated frames when raw evdev frames are fed via recordVelocity().
    Decision processFrame(const TouchFrame &frame, bool recordVelocity = true);
    void recordVelocity(const TouchFrame &rawFrame);

    // Periodic tick while a finger is stationary (drives Recents hold >180 ms and EdgePending timeout).
    Decision tick(int64_t nowNs);

    // SmartBackDispatcher: invokes ordered Back resolution (IME -> overlay -> window -> home).
    Q_INVOKABLE void triggerSmartBack();

signals:
    void stateChanged();
    void backChanged();
    void immersiveChanged();
    void contextChanged();
    void hapticRequested(int ms);

    // Zero-Snap Interrupt when user catches an ongoing spring settle animation.
    void gestureInterrupted();

    // Bottom Home gesture (1:1 finger tracking).
    void homeDragStarted();
    void homeDragUpdated(qreal dx, qreal dy, qreal progress, qreal cornerRadius, qreal scale);
    void recentsHoldTriggered();
    void homeGestureFinished(bool toHome, bool toRecents, qreal vx, qreal vy);

    // Bottom Quick-Switch horizontal swipe.
    void quickSwitchUpdated(qreal dx, qreal progress);
    void quickSwitchFinished(int direction, qreal vx); // -1 prev, +1 next, 0 cancel

    // Edge Back (Predictive Back 2.0) -> SmartBackDispatcher.
    void backDragUpdated(int side, qreal progress, qreal y, bool triggered);
    void backDragCanceled();
    void edgeBackCompleted();
    void smartBackHideKeyboard();
    void smartBackCloseOverlay();
    void smartBackWindow();
    void smartBackGoHome();

    // Top shades: side = "left" (Notifications) or "right" (Quick Settings).
    void shadeStarted(const QString &side);
    void shadeUpdated(const QString &side, qreal progress, qreal dy);
    void shadeFinished(const QString &side, bool open, qreal vy);

    // 3-finger gestures: swipe down = screenshot, swipe left/right = quick workspace switch.
    void threeFingerScreenshot();
    void threeFingerWorkspaceSwipe(int delta); // -1 prev workspace, +1 next workspace

private:
    void setState(State next);
    EdgeZone classifyEdge(float x, float y) const noexcept;
    bool checkImmersiveGuard(EdgeZone zone, int64_t nowNs);
    void clearBackVisual();
    void finishActiveGesture(const TouchSlot &primary, int64_t nowNs);

    enum class ShadeOrigin {
        Top,
        Bottom,
    };

    struct EdgeExclusionBand {
        bool active = false;
        float yMin = 0.0f;
        float yMax = 0.0f;
    };

    static constexpr float kEdgeBackZoneDp = 18.0f;
    static constexpr float kBottomZoneAppDp = 24.0f;
    static constexpr float kBottomCornerOuterDp = 48.0f;
    static constexpr float kBottomCornerBezelDp = 24.0f;
    static constexpr float kTopShadeZoneDp = 20.0f;
    static constexpr float kTopCornerFraction = 0.32f;
    static constexpr float kSlopDp = 14.0f;
    static constexpr float kQuickSwitchSlopDp = 16.0f;
    static constexpr float kBackTriggerDp = 40.0f;
    static constexpr float kBackVelocityTrigger = 520.0f;  // dp/s
    static constexpr float kRecentsLiftDp = 120.0f;
    static constexpr float kRecentsLowSpeed = 110.0f;      // dp/s
    static constexpr int64_t kRecentsHoldNs = 180'000'000; // 180 ms
    static constexpr int64_t kEdgePendingTimeoutNs = 180'000'000; // 180 ms
    static constexpr float kThreeFingerSwipeDp = 56.0f;
    static constexpr float kThreeFingerHorizDp = 76.0f;
    static constexpr int64_t kImmersiveGuardNs = 2'000'000'000;   // 2.0 s

    State m_state = State::Idle;
    EdgeZone m_pendingZone = EdgeZone::None;
    ShadeOrigin m_shadeOrigin = ShadeOrigin::Top;
    float m_widthDp = 1440.0f;
    float m_heightDp = 900.0f;

    bool m_immersiveMode = false;
    bool m_immersiveArmed = false;
    bool m_immersiveHintVisible = false;
    QString m_immersiveHintEdge;
    int64_t m_immersiveArmUntilNs = 0;
    QTimer m_immersiveTimer;

    bool m_hasActiveWindow = false;
    bool m_overlayOpen = false;
    bool m_keyboardVisible = false;
    bool m_recentsOpen = false;
    bool m_bottomCornersEnabled = false;
    bool m_suppressThreeFinger = false;
    bool m_lockScreenActive = false;
    EdgeExclusionBand m_leftExclusion;
    EdgeExclusionBand m_rightExclusion;

    int32_t m_primaryId = -1;
    int64_t m_downTimeNs = 0;
    int64_t m_lastMoveNs = 0;
    int64_t m_recentsLowSpeedSinceNs = 0;
    float m_startX = 0.0f;
    float m_startY = 0.0f;
    float m_lastX = 0.0f;
    float m_lastY = 0.0f;

    int m_backSide = 0;
    float m_backY = 0.0f;
    float m_backProgress = 0.0f;
    bool m_backTriggered = false;
    bool m_backHapticSent = false;

    bool m_threeFingerTracking = false;
    float m_threeFingerStartY = 0.0f;
    float m_threeFingerStartX = 0.0f;

    Lsq2VelocityTracker m_velocity;
};

} // namespace naomi::touch
