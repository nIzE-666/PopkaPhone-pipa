// НаомиФон — драйвер экрана для Qt (eglfs device integration): Qt Quick рисует прямо в HWC2
// через libhybris, без Mir и Lomiri. Включает режим панели по профилю устройства и считает реально
// выведенные кадры. Подробности — docs/DISPLAY.md.
#pragma once

#include "naomi_display.h"
#include "present_timer.h"
#include "device_profile.h"

#include <QtCore/QList>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtEglFSDeviceIntegration/private/qeglfsdeviceintegration_p.h>

#include <atomic>
#include <mutex>

class QTimer;
class QWindow;

struct ANativeWindow;
struct ANativeWindowBuffer;
struct hwc2_compat_device;
struct hwc2_compat_display;
struct hwc2_compat_layer;

class NaomiHwcIntegration : public QEglFSDeviceIntegration
{
public:
    NaomiHwcIntegration();
    ~NaomiHwcIntegration() override;

    void platformInit() override;
    EGLDisplay createDisplay(EGLNativeDisplayType nativeDisplay) override;
    QSize screenSize() const override { return m_size; }
    QSizeF physicalScreenSize() const override { return m_physicalMm; }
    QDpi logicalDpi() const override;
    QDpi logicalBaseDpi() const override { return {160, 160}; }
    qreal refreshRate() const override { return m_refreshHz; }
    int screenDepth() const override { return 32; }
    QImage::Format screenFormat() const override { return QImage::Format_RGBA8888; }
    QSurfaceFormat surfaceFormatFor(const QSurfaceFormat &input) const override;
    EGLNativeWindowType createNativeWindow(QPlatformWindow *window, const QSize &size,
                                           const QSurfaceFormat &format) override;
    void destroyNativeWindow(EGLNativeWindowType window) override;
    QFunctionPointer platformFunction(const QByteArray &function) const override;
    QEglFSWindow *createWindow(QWindow *window) const override;
    void presentBuffer(QPlatformSurface *surface) override;

    // Новый кадр Qt Quick — только когда прошлый выведен (поток интерфейса, из requestUpdate окна).
    void scheduleUpdate(QWindow *window);

    // Заявка на частоту панели (из любого потока); выполняет поток отрисовки в present().
    bool requestRefresh(int hz);
    // Режим панели — NaomiDisplayMode (из потока интерфейса); вызовы composer — под m_hwcMutex вместе с present().
    bool setDisplayMode(int mode);
    bool setColorWarmth(double warmth);
    void setIdleHold(bool hold);
    // Потокобезопасно (в том числе из RT-потока ввода): мгновенный выход из 30 Гц покоя и активация VSync.
    void boostFromTouch();
    // Потокобезопасно (lock-free): последняя метка аппаратного HWC2 VSync (CLOCK_MONOTONIC, нс) и период кадра в нс.
    void lastVsyncNs(int64_t *lastVsyncNs, int64_t *periodNs) const;
    NaomiFrameSnapshot snapshot() const { return m_timer.snapshot(); }
    NaomiDisplaySizes sizes() const
    {
        return {m_size.width(), m_size.height(), m_panel.width(), m_panel.height(), m_sceneRotation};
    }
    int refreshRates(int *out, int capacity) const;
    static NaomiHwcIntegration *instance() { return s_instance; }

private:
    struct Listener;
    // смена частоты: ждём и меряем → (не та) толчок другим режимом → снова нужный, ждём и меряем
    enum class Switch { Idle, Settling, Kicking, Resettling };

    static void presentCallback(void *self, ANativeWindow *window, ANativeWindowBuffer *buffer);
    void present(ANativeWindowBuffer *buffer);
    void frameSwapped();   // поток интерфейса: обмен буферов кадра кончился
    void flushUpdates();   // поток интерфейса: отдать окнам отложенные кадры
    void requestFullFrame();
    void readActiveConfig();
    int configForHz(int hz) const;
    int kickHz(int hz) const;
    void setMeasuredHz(double hz);
    void applyConfigLockedPrePresent(int64_t nowNs);
    bool applyConfig(int hz);
    void driveRefresh();
    void onVsync(int64_t timestampNs);
    void setVsyncEnabledLocked(bool enabled);
    void scheduleVsyncIdleOff();
    void applyTouchBoostOnGui();

    static NaomiHwcIntegration *s_instance;
    Listener *m_listener = nullptr;
    hwc2_compat_device *m_device = nullptr;
    hwc2_compat_display *m_display = nullptr;
    hwc2_compat_layer *m_layer = nullptr;
    ANativeWindow *m_window = nullptr;
    ANativeWindowBuffer *m_shown = nullptr;   // буфер прошлого кадра: свободен, когда панель покажет следующий
    void *m_setConfigSym = nullptr;   // HWC2::impl::Display::setActiveConfigWithConstraints
    void *m_vsyncPeriodSym = nullptr;
    void *m_setColorTransformSym = nullptr; // HWC2::impl::Display::setColorTransform
    QSize m_size;                     // кадр Qt в ориентации интерфейса
    QSize m_panel;                    // панель в координатах HWC
    bool m_deviceLayer = false;       // слой DEVICE для растяжения на телефоне
    int m_sceneRotation = 0;          // корневой Item Qt Quick, сам кадр совпадает с панелью
    int m_activeConfigId = -1;
    QList<DeviceProfile::DisplayMode> m_modes;
    ANativeWindowBuffer *m_blank = nullptr;   // чёрный кадр во всю панель — клиентский кадр при отказе (blankFrame)
    ANativeWindowBuffer *blankFrame();
    bool m_refusing = false;              // composer сейчас не берёт слой с растяжением (под m_hwcMutex)
    int m_refusedSec = 0;                 // отказов за секунду
    int64_t m_refusedFrom = 0;
    QSizeF m_physicalMm;
    qreal m_density = 2.75;
    PresentTimer m_timer;

    std::mutex m_hwcMutex;                // present() (поток отрисовки), setDisplayMode() и управление VSync (интерфейс)
    int m_mode = NaomiDisplayOn;          // под m_hwcMutex
    bool m_vsyncEnabled = false;          // под m_hwcMutex
    EGLDisplay m_eglDisplay = EGL_NO_DISPLAY;
    bool m_eglPriorityChecked = false;
    bool m_eglContextPrioritySupported = false;
    std::atomic<int> m_modeAtomic{NaomiDisplayOn};
    std::atomic<bool> m_vsyncEnabledAtomic{false};
    std::atomic<int64_t> m_lastVsyncNs{0};
    std::atomic<int64_t> m_vsyncPeriodNs{16666666};
    std::atomic<int64_t> m_lastActivityNs{0};
    std::atomic<int64_t> m_touchBoostNs{0};
    std::atomic<int64_t> m_lastBoostPostNs{0};
    std::atomic<bool> m_touchBoostPosted{false};
    std::atomic<double> m_refreshHz{60};  // читает поток GUI, пишет поток отрисовки
    std::atomic<int> m_requestHz{0};      // заявка, ещё не взятая потоком отрисовки
    std::atomic<int> m_activeHz{0};       // текущая целевая частота панели (для lock-free чтения из RT-потока)
    // ниже — только поток интерфейса
    QObject m_gui;                        // живёт в потоке интерфейса: туда поток отрисовки шлёт «вывел»
    QTimer *m_watchdog = nullptr;         // отданный кадр так и не дошёл до вывода
    QTimer *m_idleTimer = nullptr;        // сбрасывает частоту в m_idleHz после паузы без кадров
    QTimer *m_vsyncIdleTimer = nullptr;   // выключает HWC2 VSync через 500 мс полной тишины
    QList<QPointer<QWindow>> m_waiting;   // окна, ждущие своего кадра
    bool m_inFlight = false;              // кадр отдан Qt Quick, его обмен буферов ещё не кончился
    bool m_flushPosted = false;
    // ниже — только под m_hwcMutex
    uint64_t m_presented = 0;
    Switch m_switch = Switch::Idle;
    int m_targetHz = 0;
    int m_framesSinceSwitch = 0;
    int m_rechecks = 0;                   // «не включилась» — проверить заново (замер сразу после старта врёт)
    int64_t m_recheckAt = 0;              // когда, нс CLOCK_MONOTONIC
    bool m_renderWhileOff = false;        // NAOMI_RENDER_WHILE_OFF=1 — аварийный возврат рендера при выкл. экране
    bool m_sessionVerified = false;       // целевая частота уже подтверждена в текущей сессии экрана (под m_hwcMutex)
    int m_verifiedHz = 0;                 // подтверждённая частота (под m_hwcMutex)
    uint64_t m_quickVerifyAtFrame = 0;    // одиночная проверка getDisplayVsyncPeriod после штатного выхода из 30 Гц

    // Частота в покое (pipa): 2 с без частых кадров — панель на m_idleHz, касание (boostFromTouch) или частый кадр —
    // мгновенно назад к выбранной. Кадры проверки частоты (driveRefresh) работой не считаются.
    void driveIdle(int64_t nowNs);
    std::atomic<int> m_userHz{0};         // выбранная частота (requestRefresh из настроек), 0 — режим панели при старте
    std::atomic<bool> m_idleHold{false};  // запрет сброса в m_idleHz (например, пока идёт трансляция экрана)
    std::atomic<int> m_defaultHz{0};      // режим панели при старте (пишется до первого кадра)
    int m_idleHz = 0;                     // 0 — выключено (NAOMI_IDLE_HZ)
    int64_t m_lastPresentNs = 0;          // под m_hwcMutex
    int64_t m_lastBusyNs = 0;             // последний частый кадр / касание (под m_hwcMutex)
    int64_t m_graceUntilNs = 0;           // до этого времени кадры не судим (хвост смены частоты)
    int m_busyStreak = 0;                 // подряд частых кадров
};
