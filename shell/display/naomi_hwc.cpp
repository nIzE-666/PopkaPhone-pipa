#include "naomi_hwc.h"
#include "naomi_display.h"

#include <QtCore/QDateTime>
#include <QtCore/QLoggingCategory>
#include <QtCore/QThread>
#include <QtCore/QTimer>
#include <QtCore/qplugin.h>
#include <QtEglFSDeviceIntegration/private/qeglfswindow_p.h>
#include <QtGui/QGuiApplication>
#include <QtGui/QWindow>

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <cstdlib>
#include <dlfcn.h>
#include <fcntl.h>
#include <thread>
#include <unistd.h>
#include <utility>

#include <hardware/gralloc.h>
#include <hybris/gralloc/gralloc.h>
#include <hybris/hwc2/hwc2_compatibility_layer.h>
#include <hybris/hwcomposerwindow/hwcomposer.h>
#include <hybris/hwcomposerwindow/hwcomposer_window.h>

// загрузчик Android-библиотек libhybris (libhybris-common); в hybris/common/binding.h объявлены без
// extern "C", а сами функции — сишные
extern "C" void *android_dlopen(const char *filename, int flag);
extern "C" void *android_dlsym(void *handle, const char *symbol);

Q_LOGGING_CATEGORY(lcNaomiHwc, "naomi.hwc")

NaomiHwcIntegration *NaomiHwcIntegration::s_instance = nullptr;

namespace {

// Сколько кадров ждать после смены режима, прежде чем мерить, и сколько интервалов мерить.
constexpr int kSettleFrames = 12;
constexpr int kKickFrames = 6;
constexpr int kMeasureIntervals = 8;

// V2_4::IComposerClient::VsyncPeriodChangeConstraints и V2_4::VsyncPeriodChangeTimeline
struct VsyncConstraints { int64_t desiredTimeNanos; bool seamlessRequired; };
struct VsyncTimeline { int64_t newVsyncAppliedTimeNanos; bool refreshRequired; int64_t refreshTimeNanos; };
using SetActiveConfigFn = int32_t (*)(void *display, uint32_t config, const VsyncConstraints *,
                                      VsyncTimeline *);
using GetVsyncPeriodFn = int32_t (*)(const void *display, int64_t *period);
using GetAttributeFn = int32_t (*)(void *display, uint32_t config, int32_t attribute);
using SetColorTransformFn = int32_t (*)(void *display, const float *matrix16);

const char kSetConfigSymbol[] =
    "_ZN7android4HWC24impl7Display30setActiveConfigWithConstraintsEjRKNS_8hardware8graphics8"
    "composer4V2_415IComposerClient28VsyncPeriodChangeConstraintsEPNS6_25VsyncPeriodChangeTimelineE";
const char kVsyncPeriodSymbol[] = "_ZNK7android4HWC24impl7Display21getDisplayVsyncPeriodEPl";
const char kGetAttributeSymbol[] =
    "_ZN7android4HWC24impl7Display12getAttributeEjNS_8hardware8graphics8composer4V2_415IComposerClient9AttributeE";
const char kSetColorTransformSymbol[] =
    "_ZN7android4HWC24impl7Display17setColorTransformERKNS_7details6TMat44IfEE";

int64_t monotonicNs()
{
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1000000000LL + ts.tv_nsec;
}

void *androidDisplay(hwc2_compat_display *display)
{
    return *reinterpret_cast<void **>(display);   // hwc2_compat_display { HWC2::Display *self; }
}

int refreshRates(int *out, int capacity)
{
    auto *self = NaomiHwcIntegration::instance();
    return self ? self->refreshRates(out, capacity) : 0;
}

void frameSnapshot(NaomiFrameSnapshot *out)
{
    if (auto *self = NaomiHwcIntegration::instance())
        *out = self->snapshot();
    else
        *out = {};
}

void displaySizes(NaomiDisplaySizes *out)
{
    if (auto *self = NaomiHwcIntegration::instance())
        *out = self->sizes();
    else
        *out = {};
}

bool requestRefresh(int hz)
{
    auto *self = NaomiHwcIntegration::instance();
    return self && self->requestRefresh(hz);
}

bool setDisplayMode(int mode)
{
    auto *self = NaomiHwcIntegration::instance();
    return self && self->setDisplayMode(mode);
}

bool setColorWarmth(double warmth)
{
    auto *self = NaomiHwcIntegration::instance();
    return self && self->setColorWarmth(warmth);
}

void setIdleHold(bool hold)
{
    if (auto *self = NaomiHwcIntegration::instance())
        self->setIdleHold(hold);
}

void boostFromTouch()
{
    if (auto *self = NaomiHwcIntegration::instance())
        self->boostFromTouch();
}

void lastVsyncNs(int64_t *lastVsyncNs, int64_t *periodNs)
{
    if (auto *self = NaomiHwcIntegration::instance()) {
        self->lastVsyncNs(lastVsyncNs, periodNs);
    } else {
        if (lastVsyncNs)
            *lastVsyncNs = 0;
        if (periodNs)
            *periodNs = 0;
    }
}

const char *modeName(int mode)
{
    return mode == NaomiDisplayOn ? "включён" : mode == NaomiDisplayDoze ? "в малом питании" : "выключен";
}

// Окно Qt на экране: кадр по выводу прошлого (NaomiHwcIntegration::scheduleUpdate).
class NaomiHwcWindow : public QEglFSWindow
{
public:
    using QEglFSWindow::QEglFSWindow;
    void requestUpdate() override
    {
        if (auto *self = NaomiHwcIntegration::instance())
            self->scheduleUpdate(window());
        else
            QEglFSWindow::requestUpdate();
    }
};

class PipaNativeWindow : public HWComposerNativeWindow
{
public:
    PipaNativeWindow(QSize panel, HWCPresentCallback callback, void *data)
        : HWComposerNativeWindow(panel.width(), panel.height(), HAL_PIXEL_FORMAT_RGBA_8888)
        , m_callback(callback), m_data(data)
    {
        setUsage(0);
        setBufferCount(3);
    }

protected:
    int setUsage(uint64_t usage) override
    {
        // UBWC-сжатие фреймбуфера (экономит 35–55% трафика LPDDR5 на 2880×1800@120Гц).
        // NAOMI_PIPA_UBWC=0 откатывает на линейный буфер (GRALLOC_USAGE_SW_READ_RARELY).
        const auto &profile = DeviceProfile::current();
        const bool ubwc = profile.displayUbwc && qgetenv("NAOMI_PIPA_UBWC") != "0";
        uint64_t flags = usage | GRALLOC_USAGE_HW_COMPOSER | GRALLOC_USAGE_HW_RENDER;
        if (!ubwc)
            flags |= GRALLOC_USAGE_SW_READ_RARELY;
        return HWComposerNativeWindow::setUsage(flags);
    }

    int setBufferCount(int count) override { return HWComposerNativeWindow::setBufferCount(std::max(3, count)); }

    void present(HWComposerNativeWindowBuffer *buffer) override { m_callback(m_data, this, buffer); }

private:
    HWCPresentCallback m_callback;
    void *m_data;
};

} // namespace

struct NaomiHwcIntegration::Listener : HWC2EventListener
{
    std::atomic<NaomiHwcIntegration *> self{nullptr};
    std::atomic<int> inFlight{0};
    std::atomic<hwc2_display_t> primaryId{0};
    std::atomic<bool> hasPrimary{false};
};

NaomiHwcIntegration::NaomiHwcIntegration()
{
    s_instance = this;
}

NaomiHwcIntegration::~NaomiHwcIntegration()
{
    s_instance = nullptr;
    Listener *listener = m_listener;
    if (listener) {
        // Обезвреживаем коллбеки HWC2 Binder до разрушения объекта; сам listener не удаляем
        // без снятия регистрации в HAL, чтобы асинхронный Binder-поток не словил UAF.
        listener->self.store(nullptr, std::memory_order_seq_cst);
    }
    {
        std::lock_guard<std::mutex> lock(m_hwcMutex);
        setVsyncEnabledLocked(false);
    }
    if (listener) {
        // Дожидаемся выхода уже вошедших HWC2 Binder-коллбеков до разрушения полей объекта (F0319).
        for (int i = 0; i < 1000 && listener->inFlight.load(std::memory_order_seq_cst) > 0; ++i)
            QThread::usleep(200);
    }
    m_listener = nullptr;
}

EGLDisplay NaomiHwcIntegration::createDisplay(EGLNativeDisplayType nativeDisplay)
{
    m_eglDisplay = QEglFSDeviceIntegration::createDisplay(nativeDisplay);
    return m_eglDisplay;
}

void NaomiHwcIntegration::platformInit()
{
    const auto &profile = DeviceProfile::current();
    setenv("EGL_PLATFORM", "hwcomposer", 0);
    if (!qEnvironmentVariableIsSet("QT_QPA_EGLFS_HIDECURSOR"))
        qputenv("QT_QPA_EGLFS_HIDECURSOR", profile.tablet ? "0" : "1");

    m_device = hwc2_compat_device_new(false);
    if (!m_device)
        qFatal("naomi.hwc: нет устройства HWC2 — экраном уже владеет другой композитор?");

    struct ListenerScope {
        Listener *l;
        explicit ListenerScope(Listener *listener) : l(listener) {
            l->inFlight.fetch_add(1, std::memory_order_seq_cst);
        }
        ~ListenerScope() {
            l->inFlight.fetch_sub(1, std::memory_order_release);
        }
    };

    m_listener = new Listener;
    m_listener->on_vsync_received = [](HWC2EventListener *l, int32_t, hwc2_display_t display, int64_t timestamp) {
        auto *listener = static_cast<Listener *>(l);
        ListenerScope guard(listener);
        auto *self = listener->self.load(std::memory_order_seq_cst);
        if (!self)
            return;
        if (listener->hasPrimary.load(std::memory_order_acquire)
            && display != listener->primaryId.load(std::memory_order_acquire))
            return;
        self->onVsync(timestamp);
    };
    m_listener->on_hotplug_received = [](HWC2EventListener *l, int32_t, hwc2_display_t display,
                                         bool connected, bool primary) {
        auto *listener = static_cast<Listener *>(l);
        ListenerScope guard(listener);
        auto *self = listener->self.load(std::memory_order_seq_cst);
        if (!self)
            return;
        hwc2_compat_device_on_hotplug(self->m_device, display, connected);
        if (primary && connected) {
            listener->primaryId.store(display, std::memory_order_release);
            listener->hasPrimary.store(true, std::memory_order_release);
        }
    };
    m_listener->on_refresh_received = [](HWC2EventListener *l, int32_t, hwc2_display_t id) {
        auto *listener = static_cast<Listener *>(l);
        ListenerScope guard(listener);
        auto *self = listener->self.load(std::memory_order_seq_cst);
        if (!self)
            return;
        if (DeviceProfile::current().tablet && id == listener->primaryId.load(std::memory_order_acquire)
            && self->m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOn)
            self->requestFullFrame();
    };
    m_renderWhileOff = qEnvironmentVariable("NAOMI_RENDER_WHILE_OFF") == QLatin1String("1");
    m_listener->self.store(this, std::memory_order_seq_cst);
    hwc2_compat_device_register_callback(m_device, m_listener, 0);

    for (int i = 0; i < 50 && !m_display; ++i) {
        const auto id = profile.tablet ? m_listener->primaryId.load(std::memory_order_acquire) : 0;
        m_display = hwc2_compat_device_get_display_by_id(m_device, id);
        if (!m_display)
            QThread::msleep(100);
    }
    if (!m_display)
        qFatal("naomi.hwc: основной дисплей не появился");

    hwc2_compat_display_set_power_mode(m_display, HWC2_POWER_MODE_ON);
    hwc2_compat_display_set_vsync_enabled(m_display, HWC2_VSYNC_DISABLE);

    void *lib = android_dlopen("libhwc2_compat_layer.so", RTLD_NOW);
    m_setConfigSym = lib ? android_dlsym(lib, kSetConfigSymbol) : nullptr;
    m_vsyncPeriodSym = lib && profile.tablet ? android_dlsym(lib, kVsyncPeriodSymbol) : nullptr;
    m_setColorTransformSym = lib ? android_dlsym(lib, kSetColorTransformSymbol) : nullptr;
    if (!m_setConfigSym)
        qCWarning(lcNaomiHwc, "нет setActiveConfigWithConstraints — частота останется как есть");

    readActiveConfig();
    if (profile.tablet && m_panel.width() < m_panel.height()) {
        m_sceneRotation = profile.landscapeRotation;
        bool ok = false;
        const int rotation = qEnvironmentVariableIntValue("NAOMI_ROTATION", &ok);
        if (ok && (rotation == 0 || rotation == 90 || rotation == 180 || rotation == 270))
            m_sceneRotation = rotation;
    }

    m_modes = profile.displayModes;
    if (profile.tablet) {
        QList<DeviceProfile::DisplayMode> probed;
        auto hasHz = [](const QList<DeviceProfile::DisplayMode> &list, int hz) {
            return std::any_of(list.cbegin(), list.cend(), [hz](const auto &m) { return m.hz == hz; });
        };
        if (m_activeConfigId >= 0) {
            const int activeHz = qRound(m_refreshHz.load());
            if (activeHz >= 24 && activeHz <= 240)
                probed.append({activeHz, m_activeConfigId});
        }
        const auto attribute = reinterpret_cast<GetAttributeFn>(lib ? android_dlsym(lib, kGetAttributeSymbol) : nullptr);
        if (attribute) {
            // У C API libhybris есть только активный режим. Читаем атрибуты без смены режима.
            // Этот HAL использует малые ID с нуля. Пустые ID между режимами допустимы.
            constexpr uint32_t probeLimit = 32;
            void *display = androidDisplay(m_display);
            for (uint32_t id = 0; id < probeLimit; ++id) {
                if (int(id) == m_activeConfigId)
                    continue;
                const int32_t period = attribute(display, id, HWC2_ATTRIBUTE_VSYNC_PERIOD);
                if (period <= 0 || attribute(display, id, HWC2_ATTRIBUTE_WIDTH) != m_panel.width()
                    || attribute(display, id, HWC2_ATTRIBUTE_HEIGHT) != m_panel.height())
                    continue;
                const int hz = qRound(1e9 / period);
                if (hz >= 24 && hz <= 240 && !hasHz(probed, hz))
                    probed.append({hz, int(id)});
            }
        } else {
            qCWarning(lcNaomiHwc, "нет getAttribute — использую таблицу режимов профиля %s", profile.name);
        }
        if (probed.size() > 1) {
            m_modes = probed;
        } else if (m_modes.isEmpty()) {
            m_modes = probed;
        } else if (m_activeConfigId >= 0) {
            const int activeHz = qRound(m_refreshHz.load());
            if (activeHz >= 24 && activeHz <= 240 && !hasHz(m_modes, activeHz))
                m_modes.append({activeHz, m_activeConfigId});
        }
        std::sort(m_modes.begin(), m_modes.end(), [](const auto &a, const auto &b) { return a.hz < b.hz; });
        for (const auto &mode : m_modes)
            qCInfo(lcNaomiHwc, "режим HWC2 %d: %d Гц", mode.configId, mode.hz);
    }
    // Частоту включает поток отрисовки, когда кадры уже идут (driveRefresh): режим, заданный до
    // первого кадра, composer запоминает, а панель остаётся на старом. Qt сразу знает целевую.
    const int requestedHz = qEnvironmentVariableIntValue("NAOMI_REFRESH");
    const int initialHz = configForHz(requestedHz) >= 0 ? requestedHz
                        : configForHz(profile.defaultHz) >= 0 ? profile.defaultHz : 0;
    if (requestedHz && requestedHz != initialHz)
        qCWarning(lcNaomiHwc, "частота %d Гц недоступна", requestedHz);
    if (initialHz > 0 && requestRefresh(initialHz))
        setMeasuredHz(initialHz);  // оценка интервала для Qt до первых кадров, счётчик использует текущую частоту
    int defaultHz = qRound(m_refreshHz.load());
    // частота покоя: берём из профиля устройства (на pipa — 30 Гц с откатом на 48/60 Гц; NAOMI_IDLE_HZ=0 — выкл.)
    int idleHz = qEnvironmentVariableIsSet("NAOMI_IDLE_HZ") ? qEnvironmentVariableIntValue("NAOMI_IDLE_HZ")
               : profile.idleRefreshHz;
    if (idleHz > 0 && configForHz(idleHz) < 0) {
        for (int fallback : {30, 48, 50, 60}) {
            if (configForHz(fallback) >= 0) {
                idleHz = fallback;
                break;
            }
        }
    }
    m_idleHz = idleHz > 0 && configForHz(idleHz) >= 0 && m_setConfigSym ? idleHz : 0;
    // панель при старте — на частоте покоя: прошлая оболочка ушла в покое (режим composer помнит). Рабочая тогда —
    // высшая до 120 Гц (144 — только выбором в настройках)
    if (m_idleHz && defaultHz <= m_idleHz) {
        for (const auto &mode : m_modes)
            if (mode.hz <= 120 && mode.hz > defaultHz)
                defaultHz = mode.hz;
        m_requestHz = defaultHz;
    }
    m_defaultHz.store(defaultHz, std::memory_order_release);
    m_activeHz.store(defaultHz, std::memory_order_release);
    if (m_idleHz)
        qCInfo(lcNaomiHwc, "частота в покое: %d Гц (2 с без частых кадров), рабочая — %d Гц", m_idleHz, defaultHz);

    // Кадр меньше панели (NAOMI_RENDER — ширина, например 720): Qt рисует 720 × 1560, а на панель его растягивает
    // дисплей (MDP) — слой DEVICE с обрезкой по кадру и местом во всю панель. Видеочипу работы меньше, растяжение
    // бесплатно (docs/DISPLAY.md, «Кадр меньше панели»). Плотность — в той же доле: экран в dp тот же.
    m_size = m_panel;
    if (const int w = qEnvironmentVariableIntValue("NAOMI_RENDER"); !profile.tablet && w >= 360 && w < m_panel.width()) {
        const int h = qRound(double(m_panel.height()) * w / m_panel.width() / 2) * 2;
        m_size = QSize(w, h);
    }
    m_deviceLayer = m_size != m_panel;
    const double density = qgetenv("NAOMI_DENSITY").toDouble();
    m_density = (std::isfinite(density) && density > 0 ? density : profile.density)
                * m_size.width() / m_panel.width();

    m_layer = hwc2_compat_display_create_layer(m_display);
    if (!m_layer)
        qFatal("naomi.hwc: composer не создал слой");
    hwc2_compat_layer_set_composition_type(m_layer, m_deviceLayer ? HWC2_COMPOSITION_DEVICE : HWC2_COMPOSITION_CLIENT);
    hwc2_compat_layer_set_blend_mode(m_layer, HWC2_BLEND_MODE_NONE);
    hwc2_compat_layer_set_source_crop(m_layer, 0, 0, m_size.width(), m_size.height());
    hwc2_compat_layer_set_display_frame(m_layer, 0, 0, m_panel.width(), m_panel.height());
    hwc2_compat_layer_set_visible_region(m_layer, 0, 0, m_panel.width(), m_panel.height());
    qCInfo(lcNaomiHwc, "%s: панель %dx%d, кадр %dx%d, поворот сцены %d°, %.1f мм × %.1f мм, плотность %.4g, цель %.2f Гц",
           profile.name, m_panel.width(), m_panel.height(), m_size.width(), m_size.height(), m_sceneRotation,
           m_physicalMm.width(), m_physicalMm.height(), m_density, m_refreshHz.load());
}

void NaomiHwcIntegration::readActiveConfig()
{
    HWC2DisplayConfig *c = hwc2_compat_display_get_active_config(m_display);
    if (!c || c->width <= 0 || c->height <= 0)
        qFatal("naomi.hwc: нет активного режима дисплея");
    m_panel = QSize(c->width, c->height);
    m_activeConfigId = c->vsyncPeriod > 0 ? int(c->id) : -1;
    const int dpi = DeviceProfile::current().panelDpi;
    const qreal dpiX = c->dpiX > 1 ? c->dpiX : dpi, dpiY = c->dpiY > 1 ? c->dpiY : dpi;
    m_physicalMm = QSizeF(c->width / dpiX * 25.4, c->height / dpiY * 25.4);
    setMeasuredHz(c->vsyncPeriod > 0 ? 1e9 / c->vsyncPeriod : 60);
    free(c);
}

int NaomiHwcIntegration::configForHz(int hz) const
{
    for (const auto &mode : m_modes)
        if (mode.hz == hz)
            return mode.configId;
    return -1;
}

int NaomiHwcIntegration::refreshRates(int *out, int capacity) const
{
    if (out)
        for (int i = 0; i < qMin<int>(capacity, m_modes.size()); ++i)
            out[i] = m_modes[i].hz;
    return int(m_modes.size());
}

int NaomiHwcIntegration::kickHz(int hz) const
{
    const int other = hz == 60 ? 90 : 60;
    if (configForHz(other) >= 0)
        return other;
    for (const auto &mode : m_modes)
        if (mode.hz != hz)
            return mode.hz;
    return 0;
}

void NaomiHwcIntegration::setMeasuredHz(double hz)
{
    m_refreshHz = hz;
    const int64_t periodNs = hz >= 1.0 ? int64_t(std::llround(1e9 / hz)) : 16666666LL;
    m_vsyncPeriodNs.store(periodNs, std::memory_order_release);
    m_timer.setPeriodNs(periodNs);
}

void NaomiHwcIntegration::onVsync(int64_t timestampNs)
{
    if (timestampNs <= 0)
        return;
    const int64_t prev = m_lastVsyncNs.exchange(timestampNs, std::memory_order_acq_rel);
    if (prev > 0 && timestampNs > prev) {
        const int64_t delta = timestampNs - prev;
        const double hz = m_refreshHz.load(std::memory_order_relaxed);
        const int64_t nominalNs = hz >= 1.0 ? int64_t(std::llround(1e9 / hz)) : 16666666LL;
        // Принимаем только одиночный аппаратный интервал VSync (±25% от текущей частоты),
        // чтобы пропуск тика или пауза после HWC2_VSYNC_DISABLE не искажали m_vsyncPeriodNs.
        if (delta >= 3500000LL && delta <= 40000000LL && std::llabs(delta - nominalNs) <= nominalNs / 4)
            m_vsyncPeriodNs.store(delta, std::memory_order_release);
    }
}

void NaomiHwcIntegration::lastVsyncNs(int64_t *lastVsyncNs, int64_t *periodNs) const
{
    if (lastVsyncNs)
        *lastVsyncNs = m_lastVsyncNs.load(std::memory_order_acquire);
    if (periodNs)
        *periodNs = m_vsyncPeriodNs.load(std::memory_order_acquire);
}

void NaomiHwcIntegration::setVsyncEnabledLocked(bool enabled)
{
    if (!m_display)
        return;
    if (enabled && m_mode != NaomiDisplayOn)
        return;
    if (m_vsyncEnabled == enabled)
        return;
    const hwc2_error_t err = hwc2_compat_display_set_vsync_enabled(
        m_display, enabled ? HWC2_VSYNC_ENABLE : HWC2_VSYNC_DISABLE);
    if (err == HWC2_ERROR_NONE) {
        m_vsyncEnabled = enabled;
        m_vsyncEnabledAtomic.store(enabled, std::memory_order_release);
    } else {
        qCWarning(lcNaomiHwc, "setVsyncEnabled(%d): ошибка %d", int(enabled), err);
    }
}

void NaomiHwcIntegration::scheduleVsyncIdleOff()
{
    static constexpr int kVsyncIdleMs = 500;
    if (!m_vsyncIdleTimer) {
        m_vsyncIdleTimer = new QTimer(&m_gui);
        m_vsyncIdleTimer->setSingleShot(true);
        QObject::connect(m_vsyncIdleTimer, &QTimer::timeout, &m_gui, [this] {
            const int64_t nowNs = monotonicNs();
            const int64_t lastAct = std::max(m_lastActivityNs.load(std::memory_order_acquire),
                                             m_touchBoostNs.load(std::memory_order_acquire));
            if (m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOn
                && lastAct > 0 && nowNs - lastAct < 500000000LL) {
                const int remainMs = int((500000000LL - (nowNs - lastAct) + 999999LL) / 1000000LL);
                m_vsyncIdleTimer->start(std::clamp(remainMs, 10, kVsyncIdleMs));
                return;
            }
            std::unique_lock<std::mutex> lock(m_hwcMutex, std::try_to_lock);
            if (!lock.owns_lock()) {
                // Поток отрисовки занят в present() — не блокируем GUI на Binder IPC, повторим через 25 мс.
                m_vsyncIdleTimer->start(25);
                return;
            }
            setVsyncEnabledLocked(false);
        });
    }
    m_vsyncIdleTimer->start(kVsyncIdleMs);
}

void NaomiHwcIntegration::boostFromTouch()
{
    if (m_modeAtomic.load(std::memory_order_acquire) != NaomiDisplayOn)
        return;
    const int64_t nowNs = monotonicNs();
    m_touchBoostNs.store(nowNs, std::memory_order_release);
    m_lastActivityNs.store(nowNs, std::memory_order_release);

    const int user = m_userHz.load(std::memory_order_relaxed);
    const int defHz = m_defaultHz.load(std::memory_order_relaxed);
    const int fast = user ? user : defHz;
    const int active = m_activeHz.load(std::memory_order_acquire);
    const bool needWakeHz = m_idleHz > 0 && fast > m_idleHz && active > 0 && active <= m_idleHz;
    if (needWakeHz)
        m_requestHz.store(fast, std::memory_order_release);

    // Из RT-потока SCHED_FIFO — только lock-free атомики (без malloc/QMetaObject::invokeMethod).
    // GUI-поток просыпается через lock-free eventfd и сам вызывает boostFromTouch() уже на своём потоке.
    if (QThread::currentThread() != m_gui.thread())
        return;

    applyTouchBoostOnGui();
}

void NaomiHwcIntegration::applyTouchBoostOnGui()
{
    m_touchBoostPosted.store(false, std::memory_order_release);
    if (m_modeAtomic.load(std::memory_order_acquire) != NaomiDisplayOn)
        return;
    // Никаких m_hwcMutex и Binder IPC на GUI-потоке: выставляем только таймеры и запрашиваем кадр,
    // а поток отрисовки сам включит VSync и применит m_requestHz в present().
    const bool needKick = (m_requestHz.load(std::memory_order_acquire) > 0)
                          || !m_vsyncEnabledAtomic.load(std::memory_order_acquire);
    scheduleVsyncIdleOff();
    if (m_idleHz > 0 && !m_idleHold.load(std::memory_order_relaxed) && m_idleTimer)
        m_idleTimer->start(2200);
    if (needKick)
        requestFullFrame();
}

bool NaomiHwcIntegration::requestRefresh(int hz)
{
    if (!m_setConfigSym || configForHz(hz) < 0)
        return false;
    {
        std::lock_guard<std::mutex> lock(m_hwcMutex);
        if (m_verifiedHz != hz) {
            m_sessionVerified = false;
            m_quickVerifyAtFrame = 0;
        }
    }
    m_userHz = hz;   // выбор пользователя (настройки, NAOMI_REFRESH) — к нему возвращается покой
    m_requestHz = hz;
    return true;
}

void NaomiHwcIntegration::setIdleHold(bool hold)
{
    const bool prev = m_idleHold.exchange(hold, std::memory_order_acq_rel);
    if (hold == prev)
        return;
    if (hold) {
        if (m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOff) {
            QMetaObject::invokeMethod(&m_gui, [this] { flushUpdates(); }, Qt::QueuedConnection);
        } else if (m_idleHz > 0) {
            const int user = m_userHz.load(std::memory_order_relaxed);
            const int fast = user ? user : m_defaultHz.load(std::memory_order_relaxed);
            if (fast > m_idleHz && m_activeHz.load(std::memory_order_acquire) == m_idleHz) {
                m_requestHz = fast;
                requestFullFrame();
            }
        }
    } else if (m_idleHz > 0 && m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOn) {
        requestFullFrame();
    }
}

// Под m_hwcMutex, в present() до driveRefresh. Покой определяем по промежуткам между кадрами: на столе в покое
// рисуют только часы (кадр в секунду), а касание, прокрутка, видео, игра — кадры чаще 10 в секунду.
void NaomiHwcIntegration::driveIdle(int64_t nowNs)
{
    constexpr int64_t kBusyGapNs = 100000000;    // кадры ближе 100 мс — работа
    constexpr int64_t kRestAfterNs = 2000000000; // 2 с без работы — покой
    const int64_t gap = m_lastPresentNs ? nowNs - m_lastPresentNs : INT64_MAX;
    m_lastPresentNs = nowNs;
    constexpr int64_t kGraceNs = 300000000;      // после смены частоты — ещё 300 мс не судить
    if (!m_idleHz)
        return;
    const int64_t touchNs = m_touchBoostNs.load(std::memory_order_acquire);
    if (touchNs > m_lastBusyNs)
        m_lastBusyNs = touchNs;
    if (m_switch != Switch::Idle || m_requestHz.load(std::memory_order_acquire)) {
        // идёт смена частоты: её проверочные кадры — не работа. И хвост после неё тоже: последний проверочный кадр
        // уже в очереди, когда замер сошёлся, — без запаса он через 15 мс возвращал 120 Гц (журнал 23 ноября 2026)
        m_graceUntilNs = nowNs + kGraceNs;
        m_busyStreak = 0;
        return;
    }
    const int user = m_userHz.load(std::memory_order_relaxed);
    const int defHz = m_defaultHz.load(std::memory_order_relaxed);
    const int fast = user ? user : defHz;
    if (fast <= m_idleHz)
        return;   // выбрана частота не выше покоя — менять нечего
    const int current = m_targetHz ? m_targetHz : defHz;
    if (touchNs > 0 && nowNs - touchNs < kRestAfterNs && current == m_idleHz) {
        qCDebug(lcNaomiHwc, "касание в покое: мгновенный выход на %d Гц", fast);
        m_requestHz = fast;
        return;
    }
    if (nowNs < m_graceUntilNs)
        return;
    if (m_idleHold.load(std::memory_order_relaxed)) {
        m_lastBusyNs = nowNs;
        if (current == m_idleHz) {
            qCDebug(lcNaomiHwc, "удержание рабочей частоты: %d Гц", fast);
            m_requestHz = fast;
        }
        return;
    }
    if (gap < kBusyGapNs) {
        m_lastBusyNs = nowNs;
        if (++m_busyStreak >= 1 && current == m_idleHz) {
            qCDebug(lcNaomiHwc, "покой кончился: %d Гц", fast);
            m_requestHz = fast;
        }
    } else {
        m_busyStreak = 0;
        if (current != m_idleHz && nowNs - m_lastBusyNs > kRestAfterNs) {
            qCDebug(lcNaomiHwc, "покой: %d Гц", m_idleHz);
            m_requestHz = m_idleHz;
        }
    }
}

// Поток отрисовки. Внутренний setActiveConfigWithConstraints (в C API libhybris его нет).
bool NaomiHwcIntegration::applyConfig(int hz)
{
    const int config = configForHz(hz);
    if (!m_setConfigSym || config < 0)
        return false;
    VsyncConstraints constraints{0, false};
    VsyncTimeline timeline{};
    const int32_t err = reinterpret_cast<SetActiveConfigFn>(m_setConfigSym)(
        androidDisplay(m_display), uint32_t(config), &constraints, &timeline);
    if (err != 0)
        qCWarning(lcNaomiHwc, "режим %d Гц: composer отказал (ошибка %d)", hz, err);
    return err == 0;
}

// Поток отрисовки, ДО validate/present: мгновенный выход из 30 Гц покоя до показа первого кадра,
// чтобы первый кадр после касания уже ушёл на панель на рабочей частоте (минус ~25 мс задержки).
void NaomiHwcIntegration::applyConfigLockedPrePresent(int64_t nowNs)
{
    if (m_mode != NaomiDisplayOn || m_presented < 2 || m_switch != Switch::Idle || m_idleHz <= 0)
        return;
    const int user = m_userHz.load(std::memory_order_relaxed);
    const int defHz = m_defaultHz.load(std::memory_order_relaxed);
    const int fast = user ? user : defHz;
    if (fast <= m_idleHz)
        return;

    int req = m_requestHz.load(std::memory_order_acquire);
    int hz = req;
    const int current = m_targetHz ? m_targetHz : defHz;
    const int64_t touchNs = m_touchBoostNs.load(std::memory_order_acquire);
    if (hz <= m_idleHz && current == m_idleHz && touchNs > 0 && nowNs - touchNs < 2000000000LL)
        hz = fast;
    if (hz <= m_idleHz)
        return;
    if (req > m_idleHz)
        m_requestHz.compare_exchange_strong(req, 0, std::memory_order_acq_rel);

    if (hz != m_targetHz)
        m_rechecks = 0;
    m_targetHz = hz;
    m_recheckAt = 0;
    m_lastBusyNs = nowNs;
    m_graceUntilNs = nowNs + 300000000LL;
    m_framesSinceSwitch = 0;

    if (applyConfig(hz)) {
        const bool routineWake = DeviceProfile::current().tablet && m_sessionVerified && m_verifiedHz == hz;
        m_switch = routineWake ? Switch::Idle : Switch::Settling;
        m_quickVerifyAtFrame = routineWake ? (m_presented + 3) : 0;
        setMeasuredHz(hz);
        m_activeHz.store(hz, std::memory_order_release);
    } else {
        m_switch = Switch::Idle;
        m_quickVerifyAtFrame = 0;
        if (HWC2DisplayConfig *active = hwc2_compat_display_get_active_config(m_display)) {
            if (active->vsyncPeriod > 0) {
                const double actualHz = 1e9 / active->vsyncPeriod;
                setMeasuredHz(actualHz);
                m_targetHz = qRound(actualHz);
                m_activeHz.store(m_targetHz, std::memory_order_release);
            }
            free(active);
        }
    }
}

// Поток отрисовки, после каждого present(). Частоту подтверждают реальные интервалы вывода, а не
// ответ composer: он может считать режим включённым, когда панель на старом (бывает, если режим
// задали до первого кадра). Тогда «толчок»: на несколько кадров другой режим и снова нужный.
void NaomiHwcIntegration::driveRefresh()
{
    const int64_t nowNs = monotonicNs();
    if (m_switch == Switch::Idle && m_quickVerifyAtFrame && m_presented >= m_quickVerifyAtFrame) {
        m_quickVerifyAtFrame = 0;
        if (m_vsyncPeriodSym && m_targetHz > 0) {
            int64_t period = 0;
            if (reinterpret_cast<GetVsyncPeriodFn>(m_vsyncPeriodSym)(androidDisplay(m_display), &period) == 0 && period > 0) {
                const double panelMs = period / 1e6;
                const double wantedMs = 1000.0 / m_targetHz;
                if (std::fabs(panelMs - wantedMs) >= 0.4) {
                    qCInfo(lcNaomiHwc, "быстрая проверка %d Гц: панель на %.2f мс — запускаю полную калибровку",
                           m_targetHz, panelMs);
                    m_sessionVerified = false;
                    m_switch = Switch::Settling;
                    m_framesSinceSwitch = 0;
                    return;
                }
            }
        }
    }
    if (m_switch == Switch::Idle && m_recheckAt && nowNs >= m_recheckAt) {   // проверка заново: режим и замер
        m_recheckAt = 0;
        int pending = 0;
        m_requestHz.compare_exchange_strong(pending, m_targetHz);
    }
    if (const int hz = m_requestHz.exchange(0)) {
        if (hz != m_targetHz)   // новая частота (не повтор проверки) — повторов снова три
            m_rechecks = 0;
        m_targetHz = hz;
        m_recheckAt = 0;
        if (applyConfig(hz)) {
            // При снижении в частоту покоя (30 Гц на pipa) и при штатном возврате на уже подтверждённую
            // в текущей сессии частоту не сжигаем 12–20 холостых кадров GPU ради замера.
            const bool enteringIdle = DeviceProfile::current().tablet && m_idleHz > 0 && hz == m_idleHz;
            const bool routineWake = DeviceProfile::current().tablet && m_sessionVerified && m_verifiedHz == hz && !enteringIdle;
            m_switch = (enteringIdle || routineWake) ? Switch::Idle : Switch::Settling;
            m_quickVerifyAtFrame = routineWake ? (m_presented + 2) : 0;
            setMeasuredHz(hz);
            m_activeHz.store(hz, std::memory_order_release);
        } else {
            m_switch = Switch::Idle;
            m_quickVerifyAtFrame = 0;
            if (HWC2DisplayConfig *active = hwc2_compat_display_get_active_config(m_display)) {
                if (active->vsyncPeriod > 0) {
                    const double actualHz = 1e9 / active->vsyncPeriod;
                    setMeasuredHz(actualHz);
                    m_targetHz = qRound(actualHz);
                    m_activeHz.store(m_targetHz, std::memory_order_release);
                }
                free(active);
            }
        }
        m_framesSinceSwitch = 0;
        return;
    }
    if (m_switch == Switch::Idle)
        return;
    ++m_framesSinceSwitch;
    if (m_switch == Switch::Kicking) {
        if (m_framesSinceSwitch >= kKickFrames) {
            m_switch = applyConfig(m_targetHz) ? Switch::Resettling : Switch::Idle;
            m_framesSinceSwitch = 0;
        }
        return;
    }
    if (m_framesSinceSwitch < kSettleFrames)
        return;

    const double measuredMs = m_timer.recentMedianMs(kMeasureIntervals);
    double panelMs = measuredMs;
    if (m_vsyncPeriodSym) {
        int64_t period = 0;
        if (reinterpret_cast<GetVsyncPeriodFn>(m_vsyncPeriodSym)(androidDisplay(m_display), &period) == 0 && period > 0)
            panelMs = period / 1e6;
    }
    if (panelMs <= 0)
        return;  // метки ещё не накопились (fence приходят с задержкой)
    // Интервалы длиннее 25 мс — не частота панели (её режимы — 90 и 60 Гц, 11,1 и 16,7 мс), а паузы в рисовании:
    // экран ничем не занят или оболочка только стартует. По ним не судить — ждать сплошных кадров (любая анимация);
    // иначе после перезагрузки выходило «не включилась: 33 мс» при панели на 90 Гц
    const bool tablet = DeviceProfile::current().tablet;
    if (panelMs > (tablet ? 38 : 25)) {
        // Не залипать навечно в Switch::Settling, если кадры редкие или VSync-период временно просел.
        if (m_framesSinceSwitch >= kSettleFrames + kMeasureIntervals)
            m_switch = Switch::Idle;
        return;
    }
    const double wantedMs = 1000.0 / m_targetHz;
    if (std::fabs(panelMs - wantedMs) < (tablet ? 0.4 : 1.0)) {
        qCInfo(lcNaomiHwc, "частота %d Гц: период %.2f мс, кадр %.2f мс%s", m_targetHz, panelMs, measuredMs,
               m_switch == Switch::Resettling ? " (после толчка)" : "");
        m_switch = Switch::Idle;
        m_rechecks = 0;
        if (tablet && m_targetHz != m_idleHz) {
            m_sessionVerified = true;
            m_verifiedHz = m_targetHz;
        }
    } else if (m_switch == Switch::Settling) {
        qCInfo(lcNaomiHwc, "частота %d Гц: панель даёт %.2f мс — толчок через %d Гц", m_targetHz,
               panelMs, kickHz(m_targetHz));
        m_switch = applyConfig(kickHz(m_targetHz)) ? Switch::Kicking : Switch::Resettling;
        m_framesSinceSwitch = 0;
    } else {
        // Не включилась — или замер соврал: сразу после старта оболочка сама рисует реже панели (кадр 33 мс при
        // панели на 90 Гц — после перезагрузки телефона, 16 ноября 2026). Ещё до трёх проверок через 2 с
        qCWarning(lcNaomiHwc, "частота %d Гц не включилась: период %.2f мс%s", m_targetHz, panelMs,
                  m_rechecks < 3 ? " — проверю снова через 2 с" : "");
        setMeasuredHz(1000.0 / panelMs);
        m_activeHz.store(qRound(1000.0 / panelMs), std::memory_order_release);
        m_switch = Switch::Idle;
        if (m_rechecks < 3) {
            ++m_rechecks;
            m_recheckAt = nowNs + 2000000000LL;
        }
    }
}

QDpi NaomiHwcIntegration::logicalDpi() const
{
    // логический пиксель Qt = 1 dp Android: 160 × плотность (Pixel 5 — 2,75, как xxhdpi)
    return {160 * m_density, 160 * m_density};
}

QSurfaceFormat NaomiHwcIntegration::surfaceFormatFor(const QSurfaceFormat &input) const
{
    QSurfaceFormat f = input;
    // Qt 6 в Ubuntu собран под настольный OpenGL, а драйвер Adreno (Android EGL) умеет только
    // OpenGL ES — без этого EGL не найдёт ни одной конфигурации. Qt Quick (RHI) работает и с ES.
    f.setRenderableType(QSurfaceFormat::OpenGLES);
    f.setVersion(3, 0);
    f.setRedBufferSize(8);
    f.setGreenBufferSize(8);
    f.setBlueBufferSize(8);
    f.setAlphaBufferSize(8);
    return f;
}

EGLNativeWindowType NaomiHwcIntegration::createNativeWindow(QPlatformWindow *, const QSize &,
                                                            const QSurfaceFormat &)
{
    if (m_eglDisplay != EGL_NO_DISPLAY && !m_eglPriorityChecked) {
        m_eglPriorityChecked = true;
        const char *exts = eglQueryString(m_eglDisplay, EGL_EXTENSIONS);
        m_eglContextPrioritySupported = exts && std::strstr(exts, "EGL_IMG_context_priority") != nullptr;
        qCInfo(lcNaomiHwc, "EGL_IMG_context_priority: %s",
               m_eglContextPrioritySupported ? "поддерживается (доступен EGL_CONTEXT_PRIORITY_HIGH_IMG)"
                                             : "не поддерживается");
    }
    if (DeviceProfile::current().tablet)
        m_window = new PipaNativeWindow(m_size, &NaomiHwcIntegration::presentCallback, this);
    else
        m_window = HWCNativeWindowCreate(m_size.width(), m_size.height(), HAL_PIXEL_FORMAT_RGBA_8888,
                                         &NaomiHwcIntegration::presentCallback, this);
    if (m_deviceLayer && !m_blank) {
        std::lock_guard<std::mutex> lock(m_hwcMutex);
        m_blank = blankFrame();
    }
    return (EGLNativeWindowType)m_window;
}

// Чёрный кадр размером с панель — клиентский кадр, когда composer не берёт слой с растяжением (present). Буфер — из
// второго окна libhybris размером с панель: его только берём (dequeue) и не возвращаем, окно живёт до выхода (как и
// главное — HWCNativeWindowDestroy падает). Заливка нулями — через gralloc; не вышло — память ION и так нулевая.
ANativeWindowBuffer *NaomiHwcIntegration::blankFrame()
{
    ANativeWindow *win = HWCNativeWindowCreate(m_panel.width(), m_panel.height(), HAL_PIXEL_FORMAT_RGBA_8888,
                                               [](void *, ANativeWindow *, ANativeWindowBuffer *) {}, nullptr);
    if (!win) {
        qCWarning(lcNaomiHwc, "чёрного кадра нет: окно %dx%d не создалось", m_panel.width(), m_panel.height());
        return nullptr;
    }
    native_window_set_buffer_count(win, 1);
    native_window_set_usage(win, GRALLOC_USAGE_HW_COMPOSER | GRALLOC_USAGE_HW_RENDER | GRALLOC_USAGE_SW_WRITE_RARELY);
    ANativeWindowBuffer *b = nullptr;
    int fence = -1;
    if (win->dequeueBuffer(win, &b, &fence) != 0 || !b) {
        qCWarning(lcNaomiHwc, "чёрного кадра нет: буфер %dx%d не выдан", m_panel.width(), m_panel.height());
        return nullptr;
    }
    if (fence >= 0)
        close(fence);   // новый буфер: его никто не рисует
    void *pixels = nullptr;
    const bool filled = hybris_gralloc_lock(b->handle, GRALLOC_USAGE_SW_WRITE_RARELY, 0, 0, b->width, b->height,
                                            &pixels) == 0 && pixels;
    if (filled) {
        memset(pixels, 0, size_t(b->stride) * size_t(b->height) * 4);
        hybris_gralloc_unlock(b->handle);
    }
    qCInfo(lcNaomiHwc, "чёрный кадр %dx%d на случай отказа composer%s", b->width, b->height,
           filled ? "" : " (не залит: gralloc не дал записать)");
    return b;
}

// HWCNativeWindowDestroy в libhybris делает `delete` через указатель на сишную ANativeWindow, а не на
// настоящий класс окна — адрес не тот, процесс падает при выходе («free(): invalid pointer», SIGABRT,
// systemd считает это падением). Окно одно на всё время работы оболочки: при выходе его освобождает
// система, поэтому не удаляем.
void NaomiHwcIntegration::destroyNativeWindow(EGLNativeWindowType)
{
    std::lock_guard<std::mutex> lock(m_hwcMutex);
    m_window = nullptr;
    m_shown = nullptr;
}

void NaomiHwcIntegration::presentCallback(void *self, ANativeWindow *, ANativeWindowBuffer *buffer)
{
    static_cast<NaomiHwcIntegration *>(self)->present(buffer);
}

// Поток отрисовки, после eglSwapBuffers: кадр отдан, и следующий буфер уже получен — после present() окно
// libhybris ещё ждёт, пока панель отпустит буфер (до vsync), и поток отрисовки до того занят.
void NaomiHwcIntegration::presentBuffer(QPlatformSurface *)
{
    QMetaObject::invokeMethod(&m_gui, [this] {
        frameSwapped();
        const int mode = m_modeAtomic.load(std::memory_order_acquire);
        if (mode == NaomiDisplayOn)
            scheduleVsyncIdleOff();
        if (m_idleHz > 0 && mode == NaomiDisplayOn && !m_idleHold.load(std::memory_order_relaxed)) {
            if (!m_idleTimer) {
                m_idleTimer = new QTimer(&m_gui);
                m_idleTimer->setSingleShot(true);
                QObject::connect(m_idleTimer, &QTimer::timeout, &m_gui, [this] {
                    if (m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOn
                        && m_idleHz > 0 && !m_idleHold.load(std::memory_order_relaxed)
                        && m_activeHz.load(std::memory_order_acquire) != m_idleHz)
                        requestFullFrame();
                });
            }
            m_idleTimer->start(2200);
        }
    }, Qt::QueuedConnection);
}

void NaomiHwcIntegration::requestFullFrame()
{
    QMetaObject::invokeMethod(&m_gui, [] {
        for (QWindow *window : QGuiApplication::topLevelWindows())
            QMetaObject::invokeMethod(window, "update");
    }, Qt::QueuedConnection);
}

QEglFSWindow *NaomiHwcIntegration::createWindow(QWindow *window) const
{
    return new NaomiHwcWindow(window);
}

// Когда начинать кадр (docs/SHELL.md, «Касания» и «Окна программ»). Поток отрисовки Qt Quick занят кадром до
// конца eglSwapBuffers, а тот ждёт vsync (≈ 10 мс из 11). Попросит поток интерфейса новый кадр раньше — он
// встаёт в синхронизацию и стоит до vsync. Стоя, он не читает Wayland: кадр программы и её «рисуй дальше»
// (frame callback) проходили только через кадр — пока палец на экране, программы рисовали 45 кадров в
// секунду. Поэтому кадров в пути не больше одного: новый Qt Quick получает, когда обмен буферов прошлого
// кончился (как vsync у Android и Wayland), а если в пути ничего — сразу. Каждый отданный кадр Qt 6 доводит
// до обмена буферов (кадров «без изменений» не бывает); сторож — на случай, если окно не готово рисовать.
void NaomiHwcIntegration::scheduleUpdate(QWindow *window)
{
    if (!m_waiting.contains(window))
        m_waiting.append(window);
    if (!m_renderWhileOff && !m_idleHold.load(std::memory_order_acquire)
        && m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOff)
        return;   // при выключенном экране без зрителя не крутим QSGRenderThread и GPU впустую (отдадим при включении)
    if (m_inFlight || m_flushPosted)
        return;
    m_flushPosted = true;   // не изнутри requestUpdate — из цикла событий
    QMetaObject::invokeMethod(&m_gui, [this] {
        m_flushPosted = false;
        flushUpdates();
    }, Qt::QueuedConnection);
}

void NaomiHwcIntegration::frameSwapped()
{
    m_inFlight = false;
    if (m_watchdog)
        m_watchdog->stop();
    flushUpdates();
}

void NaomiHwcIntegration::flushUpdates()
{
    if (!m_renderWhileOff && !m_idleHold.load(std::memory_order_acquire)
        && m_modeAtomic.load(std::memory_order_acquire) == NaomiDisplayOff)
        return;
    if (m_inFlight || m_waiting.isEmpty())
        return;
    if (!m_watchdog) {
        m_watchdog = new QTimer(&m_gui);
        m_watchdog->setSingleShot(true);
        QObject::connect(m_watchdog, &QTimer::timeout, &m_gui, [this] {
            qCWarning(lcNaomiHwc, "кадр не дошёл до вывода за 100 мс — следующий без ожидания");
            frameSwapped();
        });
    }
    const QList<QPointer<QWindow>> waiting = std::exchange(m_waiting, {});
    for (const QPointer<QWindow> &w : waiting) {
        if (!w || !w->handle() || !w->handle()->hasPendingUpdateRequest())
            continue;
        m_inFlight = true;          // до deliver: внутри него Qt Quick уже просит следующий кадр
        m_watchdog->start(100);
        w->handle()->deliverUpdateRequest();
    }
}

// Малое питание: частоту в нём не трогаем (она — панели); после него, как и после выключения, — заново.
bool NaomiHwcIntegration::setDisplayMode(int mode)
{
    if (mode == NaomiDisplayDoze && !DeviceProfile::current().pixel)
        return false;
    std::lock_guard<std::mutex> lock(m_hwcMutex);
    if (mode == m_mode)
        return true;
    // Гарантированно выключаем HWC2 VSync до перевода панели в OFF/DOZE (иначе возможны зависания или пробуждения HAL).
    const bool wasVsync = m_vsyncEnabled;
    if (mode != NaomiDisplayOn)
        setVsyncEnabledLocked(false);
    const hwc2_power_mode_t hwcMode = mode == NaomiDisplayOn ? HWC2_POWER_MODE_ON
                                    : mode == NaomiDisplayDoze ? HWC2_POWER_MODE_DOZE : HWC2_POWER_MODE_OFF;
    const hwc2_error_t err = hwc2_compat_display_set_power_mode(m_display, hwcMode);
    if (err != HWC2_ERROR_NONE) {
        qCWarning(lcNaomiHwc, "дисплей %s: ошибка %d", modeName(mode), err);
        if (m_mode == NaomiDisplayOn && wasVsync)
            setVsyncEnabledLocked(true);
        return false;
    }
    m_mode = mode;
    m_modeAtomic.store(mode, std::memory_order_release);
    qCInfo(lcNaomiHwc, "дисплей %s", modeName(mode));
    if (mode != NaomiDisplayOn) {
        if (mode == NaomiDisplayOff)
            m_shown = nullptr;
        QMetaObject::invokeMethod(&m_gui, [this] {
            if (m_idleTimer)
                m_idleTimer->stop();
            if (m_vsyncIdleTimer)
                m_vsyncIdleTimer->stop();
        }, Qt::QueuedConnection);
    } else {  // панель может вернуться на 60 Гц — заново, с проверкой замером
        // выбранная частота, а не текущая: экран гас в покое — m_targetHz там частота покоя
        const int user = m_userHz.load(std::memory_order_relaxed);
        const int defHz = m_defaultHz.load(std::memory_order_relaxed);
        m_requestHz = user ? user : defHz ? defHz : m_targetHz ? m_targetHz : int(m_refreshHz.load());
        m_sessionVerified = false;
        m_quickVerifyAtFrame = 0;
        const int64_t nowNs = monotonicNs();
        m_lastActivityNs.store(nowNs, std::memory_order_release);
        m_lastBusyNs = nowNs;
        setVsyncEnabledLocked(true);
        QMetaObject::invokeMethod(&m_gui, [this] {
            scheduleVsyncIdleOff();
            flushUpdates();
            requestFullFrame();
        }, Qt::QueuedConnection);
    }
    return true;
}

bool NaomiHwcIntegration::setColorWarmth(double warmth)
{
    if (!m_setColorTransformSym || !m_display)
        return false;
    const float w = float(std::clamp(warmth, 0.0, 1.0));
    // Аппаратная 4×4 матрица SDM (0% нагрузки GPU вместо полноэкранного QML-оверлея)
    const float g = 1.0f - 0.28f * w;
    const float b = 1.0f - 0.62f * w;
    const float mat[16] = {
        1.0f, 0.0f, 0.0f, 0.0f,
        0.0f,    g, 0.0f, 0.0f,
        0.0f, 0.0f,    b, 0.0f,
        0.0f, 0.0f, 0.0f, 1.0f,
    };
    std::lock_guard<std::mutex> lock(m_hwcMutex);
    const int32_t err = reinterpret_cast<SetColorTransformFn>(m_setColorTransformSym)(
        androidDisplay(m_display), mat);
    if (err != 0) {
        qCWarning(lcNaomiHwc, "setColorTransform(%.2f): ошибка %d", warmth, err);
        return false;
    }
    return true;
}

// Вызывается из eglSwapBuffers (поток отрисовки Qt Quick): отдать буфер панели.
void NaomiHwcIntegration::present(ANativeWindowBuffer *buffer)
{
    bool offThrottled = false;
    {
        std::lock_guard<std::mutex> lock(m_hwcMutex);
        const int acquire = HWCNativeBufferGetFence(buffer);  // готовность отрисовки (GPU)
        if (m_mode == NaomiDisplayOff) {  // буфер вернётся EGL со своим acquire fence
            m_shown = nullptr;
            offThrottled = !m_renderWhileOff;
        } else {
        applyConfigLockedPrePresent(monotonicNs());
        const bool tablet = DeviceProfile::current().tablet;
    if (tablet && (!buffer->handle || buffer->width != m_panel.width() || buffer->height != m_panel.height()
                   || buffer->stride < buffer->width || buffer->format != HAL_PIXEL_FORMAT_RGBA_8888))
        qFatal("naomi.hwc: неверный client target pipa: %dx%d, stride %d, format 0x%x",
               buffer->width, buffer->height, buffer->stride, buffer->format);
    if (tablet && buffer == m_shown) {
        qCWarning(lcNaomiHwc, "pipa повторно выдала буфер, который composer ещё не освободил — сбрасываем m_shown");
        m_shown = nullptr;
    }
    if (tablet && !m_presented)
        qCInfo(lcNaomiHwc, "client target pipa %dx%d, stride %d, RGBA8888, usage 0x%llx",
               buffer->width, buffer->height, buffer->stride, static_cast<unsigned long long>(buffer->usage));
    // libhybris передаёт владение копией fence в Android. Если кадр отброшен, оригинал остаётся у EGL.
    auto submit = [&](auto setter) {
        const int fd = acquire < 0 ? -1 : fcntl(acquire, F_DUPFD_CLOEXEC, 0);
        if (acquire >= 0 && fd < 0) {
            qCWarning(lcNaomiHwc, "не скопировать acquire fence: %s", strerror(errno));
            return false;
        }
        const auto err = setter(fd);
        if (err != HWC2_ERROR_NONE)
            qCWarning(lcNaomiHwc, "буфер HWC2: ошибка %d", err);
        return err == HWC2_ERROR_NONE;
    };
    // Кадр меньше панели — слой DEVICE: буфер и его готовность — слою (до validate: composer выбирает по нему). Вид
    // слоя — заново каждый кадр: сразу после перезагрузки телефона composer на первый кадр просит «составлю сам»
    // (CLIENT), и accept_changes делал слой клиентским навсегда — экран оставался чёрным
    if (m_deviceLayer) {
        hwc2_compat_layer_set_composition_type(m_layer, HWC2_COMPOSITION_DEVICE);
        if (!submit([&](int fd) { return hwc2_compat_layer_set_buffer(m_layer, 0, buffer, fd); }))
            return;
    }
    uint32_t types = 0, requests = 0;
    hwc2_error_t err = hwc2_compat_display_validate(m_display, &types, &requests);
    if (err != HWC2_ERROR_NONE && err != HWC2_ERROR_HAS_CHANGES) {
        qCWarning(lcNaomiHwc, "validate: ошибка %d", err);
        m_shown = nullptr;
        return;
    }
    // Отказ (хочет составлять сам): после перезагрузки телефона composer так отвечает, пока не покажет хоть один
    // кадр, составленный им самим (замер: кадры без показа — 570 отказов в секунду, экран чёрный). Показываем ему
    // чёрный кадр во всю панель клиентским кадром (blankFrame), а кадр Qt рисуем снова — он уже слоем DEVICE. Свой
    // кадр клиентским отдавать нельзя: composer (SDM Qualcomm) подгоняет размер кадра дисплея под клиентский буфер —
    // после буфера 720 × 1560 смеситель дисплея становился 720 × 1560, место слоя (вся панель) обрезалось по нему, и
    // на экране был левый верхний угол картинки в 1,5 раза крупнее — до конца работы composer (16 ноября 2026, журнал
    // драйвера: смеситель 2 × 360 × 1560, из кадра — 480 × 1040; docs/DISPLAY.md, «Кадр меньше панели»)
    const bool refused = m_deviceLayer && types;
    if (refused) {
        ++m_refusedSec;
        if (!std::exchange(m_refusing, true))
            qCWarning(lcNaomiHwc, "composer не берёт слой с растяжением (хочет составлять сам) — чёрный кадр во всю "
                                  "панель, кадр — снова");
    }
    if (const int64_t now = QDateTime::currentMSecsSinceEpoch(); now - m_refusedFrom >= 1000) {
        if (m_refusedSec)
            qCWarning(lcNaomiHwc, "composer отказал в растяжении: %d кадров за секунду", m_refusedSec);
        m_refusedSec = 0;
        m_refusedFrom = now;
    }
    if (refused && !m_blank)
        return;
    if (err == HWC2_ERROR_HAS_CHANGES || types || requests) {
        err = hwc2_compat_display_accept_changes(m_display);
        if (err != HWC2_ERROR_NONE) {
            qCWarning(lcNaomiHwc, "acceptChanges: ошибка %d", err);
            m_shown = nullptr;
            return;
        }
    }
    if (!m_deviceLayer && !submit([&](int fd) {
            return hwc2_compat_display_set_client_target(m_display, 0, buffer, fd, HAL_DATASPACE_UNKNOWN);
        })) {
        m_shown = nullptr;
        return;
    }
    if (refused && hwc2_compat_display_set_client_target(m_display, 0, m_blank, -1, HAL_DATASPACE_UNKNOWN)
                       != HWC2_ERROR_NONE) {
        m_shown = nullptr;
        return;
    }
    if (m_deviceLayer && !refused && std::exchange(m_refusing, false))
        qCInfo(lcNaomiHwc, "composer снова берёт слой с растяжением");
    int32_t presentFence = -1;
    err = hwc2_compat_display_present(m_display, &presentFence);
    if (err != HWC2_ERROR_NONE) {
        qCWarning(lcNaomiHwc, "present: ошибка %d", err);
        if (presentFence >= 0)
            close(presentFence);
        m_shown = nullptr;
        return;
    }
    if (refused) {
        // Кадр Qt вернётся с acquire. Прошлый показанный — когда панель покажет чёрный.
        if (m_shown && m_shown != buffer) {
            HWCNativeBufferSetFence(m_shown, presentFence);
            presentFence = -1;
        }
        m_shown = nullptr;
        if (presentFence >= 0)
            close(presentFence);
        requestFullFrame();
        return;
    }

    // Когда буфер свободен. Клиентский слой (client target): getReleaseFences отдаёт метки только слоям, которые
    // составляет сам дисплей, — для него всегда −1 (замер). С этой −1 окно libhybris (два буфера по кругу) отдавало
    // буфер под новый кадр сразу — видеочип рисовал в буфер, который панель ещё показывала: при прокрутке —
    // горизонтальные полосы и белые точки у краёв (docs/DISPLAY.md, «Буферы»). Как в Android (FramebufferSurface):
    // буфер прошлого кадра панель отпускает, когда показала этот, — его метка — present fence этого кадра (копия:
    // сам fence забирает таймер). У этого буфера метка появится со следующим кадром; готовность (acquire) ушла в
    // composer вместе с ним. Слой DEVICE (кадр меньше панели) получает свою метку — она и есть «прошлый буфер
    // отпущен» (по HWC2 метка present относится к буферу, который этот кадр сменил); нет её — та же present fence.
    int32_t release = -1;
    if (m_deviceLayer) {
        hwc2_compat_out_fences_t *fences = nullptr;
        if (hwc2_compat_display_get_release_fences(m_display, &fences) == HWC2_ERROR_NONE && fences) {
            release = hwc2_compat_out_fences_get_fence(fences, m_layer);
            hwc2_compat_out_fences_destroy(fences);
        }
    }
    if (m_shown && m_shown != buffer) {
        if (release < 0 && presentFence >= 0) {
            release = fcntl(presentFence, F_DUPFD_CLOEXEC, 0);
            if (release < 0)
                release = std::exchange(presentFence, -1);   // повторное использование буфера важнее счётчика
        }
        HWCNativeBufferSetFence(m_shown, release);
    } else if (release >= 0) {
        close(release);
    }
    if (acquire >= 0)
        close(acquire);
    HWCNativeBufferSetFence(buffer, -1);
    m_shown = buffer;
    if (presentFence >= 0)
        m_timer.add(presentFence);
    else if (tablet && !m_presented)
        qCWarning(lcNaomiHwc, "первый кадр pipa: HAL вернул present без fence");
    ++m_presented;
    if (m_mode != NaomiDisplayOn)
        return;  // в малом питании частота — панели
    const int64_t nowNs = monotonicNs();
    m_lastActivityNs.store(nowNs, std::memory_order_release);
    setVsyncEnabledLocked(true);
    if (m_presented >= 2) {
        driveIdle(nowNs);
        driveRefresh();
        if (tablet && m_switch != Switch::Idle && m_targetHz != m_idleHz
            && m_framesSinceSwitch < kSettleFrames + kMeasureIntervals)
            requestFullFrame();
    } else if (m_requestHz.load(std::memory_order_acquire)) {
        requestFullFrame();
    }
    return;
        }
    }
    if (offThrottled)
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
}

QFunctionPointer NaomiHwcIntegration::platformFunction(const QByteArray &function) const
{
    if (function == kNaomiFrameSnapshot)
        return QFunctionPointer(&frameSnapshot);
    if (function == kNaomiDisplaySizes)
        return QFunctionPointer(&displaySizes);
    if (function == kNaomiSetRefresh && m_setConfigSym && !m_modes.isEmpty())
        return QFunctionPointer(&::requestRefresh);
    if (function == kNaomiRefreshRates && m_setConfigSym)
        return QFunctionPointer(&::refreshRates);
    if (function == kNaomiSetDisplayMode)
        return QFunctionPointer(&::setDisplayMode);
    if (function == kNaomiSetColorWarmth && m_setColorTransformSym)
        return QFunctionPointer(&::setColorWarmth);
    if (function == kNaomiSetIdleHold)
        return QFunctionPointer(&::setIdleHold);
    if (function == kNaomiBoostFromTouch)
        return QFunctionPointer(&::boostFromTouch);
    if (function == kNaomiLastVsyncNs)
        return QFunctionPointer(&::lastVsyncNs);
    return nullptr;
}

class NaomiHwcPlugin : public QEglFSDeviceIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QEglFSDeviceIntegrationFactoryInterface_iid FILE "eglfs_naomi.json")
public:
    QEglFSDeviceIntegration *create() override { return new NaomiHwcIntegration; }
};

#include "naomi_hwc.moc"
