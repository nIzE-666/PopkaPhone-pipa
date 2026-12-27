#pragma once

#include "evdev_touch_reader.h"
#include "gesture_recognizer.h"
#include "palm_rejector.h"
#include "touch_resampler.h"
#include "touch_types.h"

#include <QAbstractAnimation>
#include <QObject>
#include <QPointer>
#include <QSocketNotifier>
#include <QString>
#include <QVector>

class QPointingDevice;
class QQuickWindow;
class QTouchEvent;

namespace naomi::touch {

// Top-level coordinator binding:
//   EvdevTouchReader (SCHED_FIFO 15) -> PalmRejector -> TouchResampler (VSync - 2.5 ms)
//   -> SystemGestureRecognizer -> Qt Quick window injection.
//
// Also installs a lightweight eventFilter on QQuickWindow so that:
// - When NAOMI_EVDEV_TOUCH=0 or evdev device cannot be grabbed (safe fallback to Qt libinput),
// - Or when remote touch events arrive from win-mirror (StreamInput),
// all Android system gestures still work identically through SystemGestureRecognizer!
class TouchPipeline : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool evdevActive READ evdevActive NOTIFY statusChanged)
    Q_PROPERTY(bool stylusActive READ stylusActive NOTIFY statusChanged)
    Q_PROPERTY(QString touchDevice READ touchDevice NOTIFY statusChanged)
    Q_PROPERTY(QObject *gesture READ gestureObject CONSTANT)

public:
    explicit TouchPipeline(QObject *parent = nullptr);
    ~TouchPipeline() override;

    // Attach to the main native QQuickWindow (must be called on GUI thread).
    void attach(QQuickWindow *window, int panelWidth, int panelHeight, double dpr,
                int sceneRotation, double refreshHz, bool enableEvdevGrab);
    void detach();

    void setSceneRotation(int degrees);
    void setRefreshHz(double hz);
    void setDisplayOn(bool on);

    bool evdevActive() const noexcept { return m_reader.isRunning(); }
    bool stylusActive() const noexcept { return m_stylusActive; }
    QString touchDevice() const { return QString::fromStdString(m_reader.touchDeviceName()); }

    SystemGestureRecognizer *gestureRecognizer() noexcept { return &m_gesture; }
    QObject *gestureObject() noexcept { return &m_gesture; }

    // Lightweight hook for ClientTouchRouter fling ticks to keep interaction & VRR boost alive.
    static void notifyInteraction();
    // Exact nanosecond timestamp (CLOCK_MONOTONIC) of the latest evdev frame injected synchronously.
    static int64_t lastInjectedTimestampNs() noexcept;

signals:
    void statusChanged();
    void touchActivity();
    void interactionActivity();
    void hapticPulse(int ms);
    void wakeRequested();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    class VsyncTicker;

    void onEvdevWake();
    void onVsyncTick();
    void drainEvdevRing(bool fromVsync);
    void processEvdevFrame(const TouchFrame &frame, bool isResampled);
    void flushEdgeDefer();
    void clearEdgeDefer();
    void injectFrameToQt(const TouchFrame &frame);
    void cancelQtTouches();
    void startTicker();
    void stopTicker();
    bool handleExternalQtTouch(QTouchEvent *ev);

    QPointer<QQuickWindow> m_window;
    QPointingDevice *m_evdevDevice = nullptr;
    int m_panelW = 1800;
    int m_panelH = 2880;
    double m_dpr = 2.0;
    int m_sceneRotation = 90;
    bool m_displayOn = true;
    bool m_stylusActive = false;

    int m_notifyFd = -1;
    QSocketNotifier *m_notifyWatcher = nullptr;
    VsyncTicker *m_ticker = nullptr;
    BoostFromTouchFn m_boostFn = nullptr;

    EvdevTouchReader m_reader;
    PalmRejector m_palm;
    TouchResampler m_resampler;
    SystemGestureRecognizer m_gesture;

    bool m_qtTouchesActive = false;
    bool m_hasPendingMove = false;
    bool m_suppressingExternal = false;
    bool m_suppressUntilAllUp = false;
    bool m_sendingCancel = false;
    int64_t m_lastDeliveredNs = 0;
    int64_t m_lastInjectedNs = 0;
    ulong m_lastInjectedTsMs = 0;
    TouchFrame m_pendingMoveFrame {};
    static constexpr int kEdgeDeferCap = 4;
    static constexpr int64_t kEdgeDeferMaxNs = 32'000'000LL; // <= 32 ms (~4 frames @ 120 Hz)
    std::array<TouchFrame, kEdgeDeferCap> m_edgeDeferRing {};
    int m_edgeDeferCount = 0;
    int64_t m_edgeDeferStartNs = 0;
    bool m_edgeDeferBypassed = false;
    std::array<bool, kMaxTouchSlots> m_qtSlotActive {};
    std::array<float, kMaxTouchSlots> m_qtSlotPanelX {};
    std::array<float, kMaxTouchSlots> m_qtSlotPanelY {};
    std::array<int, kMaxTouchSlots> m_qtSlotIds {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1};
};

} // namespace naomi::touch
