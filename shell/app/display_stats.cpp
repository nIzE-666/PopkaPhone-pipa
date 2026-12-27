#include "display_stats.h"
#include "device_profile.h"
#include "scene_rotation.h"

#include <QGuiApplication>
#include <QQuickWindow>
#include <QSettings>

#include <algorithm>
#include <vector>

namespace {

NaomiDisplaySizes sizes()
{
    NaomiDisplaySizes s{};
    if (auto fn = reinterpret_cast<NaomiDisplaySizesFn>(QGuiApplication::platformFunction(kNaomiDisplaySizes)))
        fn(&s);
    return s;
}

} // namespace

DisplayStats::DisplayStats(QObject *parent)
    : QObject(parent)
    , m_snapshot(reinterpret_cast<NaomiFrameSnapshotFn>(
          QGuiApplication::platformFunction(kNaomiFrameSnapshot)))
    , m_setRefresh(reinterpret_cast<NaomiSetRefreshFn>(
          QGuiApplication::platformFunction(kNaomiSetRefresh)))
    , m_refreshRates(reinterpret_cast<NaomiRefreshRatesFn>(
          QGuiApplication::platformFunction(kNaomiRefreshRates)))
    , m_setColorWarmth(reinterpret_cast<NaomiSetColorWarmthFn>(
          QGuiApplication::platformFunction(kNaomiSetColorWarmth)))
{
    QSettings settings(QStringLiteral("naomi"), QStringLiteral("shell"));
    m_nightWarmth = std::clamp<qreal>(settings.value(QStringLiteral("display/nightWarmth"), 0.0).toDouble(), 0.0, 1.0);
    m_savedNightWarmth = m_nightWarmth;

    const auto &profile = DeviceProfile::current();
    if (profile.tablet) {
        const NaomiDisplaySizes display = sizes();
        const int fallback = display.panelWidth > 0 ? display.sceneRotation : profile.landscapeRotation;
        bool ok = false;
        const int saved = settings.value("display/sceneRotation").toInt(&ok);
        m_sceneRotation = ok && SceneRotation::isValid(saved) ? saved : fallback;
        m_autoRotate = settings.value("display/autoRotate", false).toBool();
    }
    if (m_nightWarmth > 0.0)
        applyHardwareNightWarmth(m_nightWarmth);
    if (!m_snapshot)
        return;  // не eglfs_naomi (например, запуск на Mac) — цифр нет
    m_snapshot(&m_s);
    if (m_s.refreshHz > 0) {
        m_targetRefreshHz = qRound(m_s.refreshHz);
        m_baseRefreshHz = m_targetRefreshHz;
    }
    if (profile.tablet && m_setRefresh) {
        const int savedHz = settings.value("display/refreshHz", 0).toInt();
        if (savedHz >= 48 && savedHz <= 144) {
            m_baseRefreshHz = savedHz;
            if (m_setRefresh(savedHz)) {
                m_targetRefreshHz = savedHz;
                m_s.refreshHz = double(savedHz);
            }
        }
    }
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_snapshot(&m_s);
        if (m_targetRefreshHz <= 0 && m_s.refreshHz > 0)
            m_targetRefreshHz = qRound(m_s.refreshHz);
        emit changed();
    });
    m_timer.start(profile.tablet ? 1000 : 250);
}

QSize DisplayStats::renderSize() const
{
    const NaomiDisplaySizes s = sizes();
    return {s.renderWidth, s.renderHeight};
}

QSize DisplayStats::panelSize() const
{
    const NaomiDisplaySizes s = sizes();
    return {s.panelWidth, s.panelHeight};
}

void DisplayStats::setSceneRotation(int rotation)
{
    if (!DeviceProfile::current().tablet || !SceneRotation::isValid(rotation) || rotation == m_sceneRotation)
        return;
    m_sceneRotation = rotation;
    QSettings("naomi", "shell").setValue("display/sceneRotation", rotation);
    emit sceneRotationChanged();
}

void DisplayStats::setAutoRotate(bool enabled)
{
    if (!DeviceProfile::current().tablet || enabled == m_autoRotate)
        return;
    m_autoRotate = enabled;
    QSettings("naomi", "shell").setValue("display/autoRotate", enabled);
    emit autoRotateChanged();
}

void DisplayStats::chooseOrientation(int rotation)
{
    if (!SceneRotation::isValid(rotation))
        return;
    setAutoRotate(false);
    setSceneRotation(rotation);
}

void DisplayStats::toggleOrientation()
{
    chooseOrientation(SceneRotation::toggle(m_sceneRotation));
}

int DisplayStats::savedRenderWidth()
{
    const auto &profile = DeviceProfile::current();
    if (profile.tablet)
        return 0;  // планшет всегда подаёт кадр размером с панель
    return QSettings("naomi", "shell").value("display/render", 1080).toInt();
}

QVariantList DisplayStats::refreshRates() const
{
    QVariantList rates;
    NaomiRefreshRatesFn fn = m_refreshRates;
    if (!fn)
        fn = reinterpret_cast<NaomiRefreshRatesFn>(QGuiApplication::platformFunction(kNaomiRefreshRates));
    if (fn) {
        const int count = fn(nullptr, 0);
        if (count > 0) {
            std::vector<int> hz(static_cast<size_t>(count));
            fn(hz.data(), int(hz.size()));
            for (int rate : hz)
                rates.append(rate);
        }
    }
    return rates;
}

QVariantList DisplayStats::selectableRefreshRates() const
{
    QVariantList out;
    const QVariantList all = refreshRates();
    for (const QVariant &v : all) {
        const int hz = v.toInt();
        if (hz >= 48)
            out.append(hz);
    }
    return out;
}

void DisplayStats::setRenderWidth(int width)
{
    if (width != 720 && width != 1080)
        return;
    QSettings("naomi", "shell").setValue("display/render", width);
    if (width != renderSize().width())
        emit restartRequested();
}

void DisplayStats::setActive(bool on)
{
    if (!m_snapshot)
        return;
    if (on)
        m_timer.start(DeviceProfile::current().tablet ? 1000 : 250);
    else
        m_timer.stop();
}

int DisplayStats::computeDesiredRefreshHz() const noexcept
{
    // Unified VRR arbitration: PopkaLink PiP > thermalCap > appProfileHz > baseRefreshHz.
    if (m_pipOverrideHz > 0)
        return m_pipOverrideHz;

    const int base = m_baseRefreshHz > 0
        ? m_baseRefreshHz
        : (m_targetRefreshHz > 0 ? m_targetRefreshHz : qRound(m_s.refreshHz));
    int desired = (m_appOverrideHz > 0) ? m_appOverrideHz : base;
    if (m_thermalCapHz > 0)
        desired = (desired > 0) ? std::min(desired, m_thermalCapHz) : m_thermalCapHz;
    return desired;
}

bool DisplayStats::recomputeEffectiveRefresh()
{
    if (!m_setRefresh)
        return false;
    const int desired = computeDesiredRefreshHz();
    if (desired <= 0)
        return false;
    if (!m_setRefresh(desired))
        return false;
    m_targetRefreshHz = desired;
    m_s.refreshHz = double(desired);
    emit changed();
    for (QWindow *w : QGuiApplication::topLevelWindows()) {
        if (w)
            w->requestUpdate();
    }
    return true;
}

bool DisplayStats::setRefresh(int hz)
{
    if (!m_setRefresh || hz <= 0)
        return false;
    const int prevBase = m_baseRefreshHz;
    const int prevApp = m_appOverrideHz;
    m_baseRefreshHz = hz;
    m_appOverrideHz = 0;
    if (!recomputeEffectiveRefresh()) {
        m_baseRefreshHz = prevBase;
        m_appOverrideHz = prevApp;
        return false;
    }
    if (!m_skipSettingsPersist && DeviceProfile::current().tablet && hz >= 48)
        QSettings(QStringLiteral("naomi"), QStringLiteral("shell")).setValue(QStringLiteral("display/refreshHz"), hz);
    return true;
}

bool DisplayStats::setAppRefreshOverride(int hz)
{
    if (!m_setRefresh)
        return false;
    const int next = hz > 0 ? hz : 0;
    if (m_appOverrideHz == next)
        return true;
    if (m_baseRefreshHz <= 0)
        m_baseRefreshHz = m_targetRefreshHz > 0 ? m_targetRefreshHz : qRound(m_s.refreshHz);
    const int prev = m_appOverrideHz;
    m_appOverrideHz = next;
    if (!recomputeEffectiveRefresh()) {
        m_appOverrideHz = prev;
        return false;
    }
    return true;
}

void DisplayStats::setPipRefreshOverride(int hz)
{
    const int next = hz > 0 ? hz : 0;
    if (m_pipOverrideHz == next)
        return;
    if (m_baseRefreshHz <= 0)
        m_baseRefreshHz = m_targetRefreshHz > 0 ? m_targetRefreshHz : qRound(m_s.refreshHz);
    m_pipOverrideHz = next;
    recomputeEffectiveRefresh();
}

void DisplayStats::setThermalCapHz(int hz)
{
    const int next = hz > 0 ? hz : 0;
    if (m_thermalCapHz == next)
        return;
    if (m_baseRefreshHz <= 0)
        m_baseRefreshHz = m_targetRefreshHz > 0 ? m_targetRefreshHz : qRound(m_s.refreshHz);
    m_thermalCapHz = next;
    recomputeEffectiveRefresh();
}

bool DisplayStats::applyHardwareNightWarmth(qreal warmth)
{
    const bool ok = m_setColorWarmth && m_setColorWarmth(double(warmth));
    if (ok != m_hardwareNightFilter) {
        m_hardwareNightFilter = ok;
        emit hardwareNightFilterChanged();
    }
    if (ok) {
        if (auto *window = qobject_cast<QQuickWindow *>(QGuiApplication::focusWindow()))
            window->update();
    }
    return ok;
}

bool DisplayStats::setNightWarmth(qreal warmth)
{
    const qreal clamped = std::clamp<qreal>(warmth, 0.0, 1.0);
    m_nightWarmth = clamped;
    if (m_daylightClamped)
        m_savedNightWarmth = clamped;
    if (!m_skipSettingsPersist)
        QSettings(QStringLiteral("naomi"), QStringLiteral("shell")).setValue(QStringLiteral("display/nightWarmth"), clamped);
    const bool ok = applyHardwareNightWarmth(effectiveNightWarmth());
    emit changed();
    return ok;
}

void DisplayStats::setDaylightClamp(bool on)
{
    if (m_daylightClamped == on)
        return;
    m_daylightClamped = on;
    if (on) {
        m_savedNightWarmth = m_nightWarmth;
        applyHardwareNightWarmth(0.0);
    } else {
        m_nightWarmth = m_savedNightWarmth;
        applyHardwareNightWarmth(m_nightWarmth);
    }
    emit changed();
}

void DisplayStats::setPlatformCallbacksForTest(NaomiSetRefreshFn setRefresh, NaomiRefreshRatesFn rates,
                                               NaomiSetColorWarmthFn warmth, int initialHz)
{
    m_skipSettingsPersist = true;
    m_setRefresh = setRefresh;
    m_refreshRates = rates;
    m_setColorWarmth = warmth;
    m_baseRefreshHz = initialHz;
    m_targetRefreshHz = initialHz;
    m_appOverrideHz = 0;
    m_pipOverrideHz = 0;
    m_thermalCapHz = 0;
    m_s.refreshHz = double(initialHz);
    m_nightWarmth = 0.0;
    m_savedNightWarmth = 0.0;
    m_daylightClamped = false;
}
