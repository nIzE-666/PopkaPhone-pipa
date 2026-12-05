#include "gpu.h"
#include "device_profile.h"

#include <QFile>
#include <QLoggingCategory>

#include <algorithm>

Q_LOGGING_CATEGORY(lcGpu, "naomid.gpu")

namespace {

const char kDir[] = "/sys/class/kgsl/kgsl-3d0/";
// уровни kgsl на SM7250: 0 — 625 МГц, 1 — 500, 2 — 400, 3 — 275 (gpu_available_frequencies)
constexpr int kFastLevel = 1;

int readInt(const char *name)
{
    QFile f(QString::fromLatin1(kDir) + QLatin1String(name));
    if (!f.open(QIODevice::ReadOnly))
        return -1;
    bool ok = false;
    const int v = f.readAll().trimmed().toInt(&ok);
    return ok ? v : -1;
}

} // namespace

Gpu::Gpu(QObject *parent)
    : BusObject("/org/naomi/Phone/Gpu", "org.naomi.Phone.Gpu", parent)
{
    set("Fast", false);
    const auto &prof = DeviceProfile::current();
    if (!prof.pixel && !prof.tablet)
        return;
    // «свой» уровень — не то, что стоит сейчас (служба могла упасть, держа границу), а самый низкий.
    // SM7250 (Pixel): 1 = 500 МГц; SM8250 (pipa, Adreno 650): 2 = 525 МГц (уровни 0..7 = 683..150 МГц)
    const int levels = readInt("num_pwrlevels");
    m_lowest = levels > 0 ? levels - 1 : -1;
    m_fastLevel = prof.tablet ? std::min(2, std::max(0, m_lowest)) : kFastLevel;
    m_watch.setConnection(bus());
    m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
    connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &who) {
        m_watch.removeWatchedService(who);
        if (m_holders.remove(who)) {
            qCInfo(lcGpu, "видеочип: %s ушёл с шины — отпускаю", qPrintable(who));
            apply();
        }
    });
    apply();
}

void Gpu::HoldFast(bool on)
{
    const QString who = calledFromDBus() ? message().service() : QStringLiteral("naomid");
    if (on) {
        m_holders.insert(who);
        if (calledFromDBus() && !m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
    } else {
        m_holders.remove(who);
        m_watch.removeWatchedService(who);
    }
    apply();
}

void Gpu::holdTop(bool on)
{
    if (on == m_top)
        return;
    m_top = on;
    apply();
}

void Gpu::apply()
{
    const bool fast = m_top || !m_holders.isEmpty();
    if (m_lowest < 0)
        return;
    const int desired = m_top ? 0 : fast ? m_fastLevel : m_lowest;
    // Не нарушаем термопотолок max_pwrlevel (в kgsl меньшее число = более высокая частота)
    const int ceiling = readInt("max_pwrlevel");
    const int minBound = (ceiling >= 0 && ceiling <= m_lowest) ? ceiling : 0;
    const int level = std::clamp(desired, minBound, m_lowest);
    QFile f(QString::fromLatin1(kDir) + QLatin1String("min_pwrlevel"));
    if (!f.open(QIODevice::WriteOnly) || f.write(QByteArray::number(level)) < 0) {
        qCWarning(lcGpu, "видеочип: min_pwrlevel %d не записан: %s", level, qPrintable(f.errorString()));
        return;
    }
    if (fast != prop("Fast").toBool() || m_top != m_topSet) {
        const bool tablet = DeviceProfile::current().tablet;
        qCInfo(lcGpu, "видеочип: не ниже %s",
               m_top ? (tablet ? "683 МГц" : "625 МГц")
                     : fast ? (tablet ? "525 МГц" : "500 МГц")
                            : (tablet ? "своего (150 МГц)" : "своего (275 МГц)"));
    }
    m_topSet = m_top;
    set("Fast", fast);
}
