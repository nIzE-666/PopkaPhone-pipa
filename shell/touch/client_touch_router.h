#pragma once

#include "spline_scroller.h"
#include "touch_types.h"
#include "velocity_tracker.h"

#include <QAbstractAnimation>
#include <QObject>
#include <QPointF>
#include <QPointer>
#include <QTimer>

class QTouchEvent;
class QWaylandQuickShellSurfaceItem;
class QWaylandSeat;

namespace naomi::touch {

// Dual-mode touch router for Wayland client surfaces (replaces the old zero-inertia
// touchToPointer stub in WebSurface).
//
// Mode 1 — NativeWaylandTouch:
//   Direct 10-finger wl_touch delivery (Chromium / naomi-web, Stream Tube, QtQuick, GTK4, Waydroid).
//
// Mode 2 — KineticPointerShim:
//   Android-grade pointer/touchpad translation for pointer-first Linux desktop apps (Telegram, Wine, etc.):
//   - Tap (< 8 dp) -> left click at touch-down point
//   - Double-tap (< 300 ms, < 24 dp) -> stabilized double-click at first tap point
//   - Single-finger drag (> 8 dp) -> smooth fractional wl_pointer.axis(FINGER) + wl_pointer.frame
//   - Finger lift -> Android SplineOverScroller inertia at display refresh rate (120/144 Hz)
//   - Touch during fling -> immediate catch-to-stop (wl_pointer.axis_stop) without spurious click
//   - Long-press (320 ms stationary) -> haptic pulse + LMB Pointer Drag (text selection / DnD),
//     or RMB context menu if released without dragging
//   - 2-finger pinch -> Ctrl + vertical axis smooth zoom
class ClientTouchRouter : public QObject {
    Q_OBJECT
public:
    enum class Mode {
        Auto,
        NativeWaylandTouch,
        KineticPointerShim,
        PointerShimNoFling,
    };

    explicit ClientTouchRouter(QWaylandQuickShellSurfaceItem *item, QObject *parent = nullptr);
    ~ClientTouchRouter() override;

    void setMode(Mode mode);
    Mode mode() const noexcept { return m_mode; }

    void setPointerFrames(bool enabled) noexcept { m_pointerFrames = enabled; }
    bool pointerFrames() const noexcept { return m_pointerFrames; }

    void setScrollSpeedPercent(int percent) noexcept;
    int scrollSpeedPercent() const noexcept { return m_scrollSpeedPercent; }

    // Returns true if the router handled the event (KineticPointerShim);
    // returns false when QWaylandQuickShellSurfaceItem should deliver native wl_touch directly.
    bool handleTouchEvent(QTouchEvent *event);

    void reset();
    void cancelActiveTouch();
    void stopFling(bool sendAxisStop = false);
    bool isFlinging() const noexcept { return !m_scroller.isFinished(); }
    bool isTouchActive() const noexcept { return m_primaryId >= 0 || m_pinching; }

    void sendPointerFrameForSeat(QWaylandSeat *seat) const;
    void flushWaylandDisplay() const;

signals:
    void pointerPressed();
    void hapticRequested(int ms);

private:
    Mode resolveEffectiveMode(QWaylandSeat *seat) const;
    bool clientSupportsWlTouch(QWaylandSeat *seat) const;
    void sendAxisSourceFinger(QWaylandSeat *seat) const;
    void sendAxisStop(QWaylandSeat *seat, uint32_t timestampMs) const;
    void sendScrollDelta(QWaylandSeat *seat, const QPointF &delta, bool fromFling);
    void setCtrlModifier(QWaylandSeat *seat, bool pressed);
    void onLongPressTimeout();
    void stepFling();
    void startFlingTicker();
    void stopFlingTicker();

    QPointer<QWaylandQuickShellSurfaceItem> m_item;
    QPointer<QWaylandSeat> m_activeSeat;

    Mode m_mode = Mode::Auto;
    bool m_pointerFrames = true;
    int m_scrollSpeedPercent = 100;

    // Active finger tracking
    int m_primaryId = -1;
    QPointF m_startLocal;
    QPointF m_startScene;
    QPointF m_lastLocal;
    QPointF m_lastScene;
    QPointF m_scrollRemainder;
    bool m_scrolling = false;
    bool m_caughtFling = false;

    // Long-press drag / right-click
    QTimer m_longPressTimer;
    bool m_longPressActive = false;
    bool m_longPressMoved = false;

    // Double-tap stabilization
    int64_t m_lastTapTimeNs = 0;
    QPointF m_lastTapLocal;
    QPointF m_lastTapScene;

    // 2-finger pinch zoom
    bool m_pinching = false;
    int m_pinchIdA = -1;
    int m_pinchIdB = -1;
    qreal m_pinchLastDist = 0.0;
    qreal m_pinchAccum = 0.0;
    bool m_ctrlHeld = false;

    class FlingTicker;

    Lsq2VelocityTracker m_velocity;
    SplineScroller2D m_scroller;
    FlingTicker *m_flingTicker = nullptr;
};

} // namespace naomi::touch
