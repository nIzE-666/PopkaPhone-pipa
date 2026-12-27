#include "perf.h"

#include "device_profile.h"
#include "gpu.h"

#include <QDBusConnectionInterface>
#include <QDir>
#include <QFile>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QSettings>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <sys/resource.h>

Q_LOGGING_CATEGORY(lcPerf, "naomid.perf")

namespace {

const char kCpufreq[] = "/sys/devices/system/cpu/cpufreq/";
const char kCpuBoost[] = "/sys/devices/system/cpu/cpu_boost/";
const char kKgsl[] = "/sys/class/kgsl/kgsl-3d0/";
const char kStune[] = "/dev/stune";
const char kShellGroup[] = "/dev/stune/shell";
const char kShellBoost[] = "20";
const char kShellBoostTablet[] = "15";
const char kShellBoostInteraction[] = "20";
const int kShellNice = -5;
const char kAppGroup[] = "/dev/stune/top-app";
const char kAppBoost[] = "10";
const char kBackgroundGroup[] = "/dev/stune/background";
const char kSkinCpuOffset[] = "/sys/devices/virtual/thermal/tz-by-name/skin-therm-cpu/offset";
const char kSkinCpuShift[] = "-4000";
const char kCpuLatency[] = "/dev/cpu_dma_latency";
const qint32 kCpuLatencyUs = 100;
const qint32 kInteractionLatencyUs = 80;
const char kStore[] = "/userdata/naomi/state/perf.conf";
const char kWakeLockName[] = "naomi-pipa";
const char kScreenState[] = "/sys/class/thermal/thermal_message/screen_state";

bool writeFile(const QString &path, const QByteArray &value, bool quiet = false)
{
    QFile f(path);
    if (f.open(QIODevice::WriteOnly) && f.write(value) == value.size())
        return true;
    if (!quiet)
        qCWarning(lcPerf, "%s <- %s: %s", qPrintable(path), value.constData(), qPrintable(f.errorString()));
    return false;
}

QByteArray readFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll().trimmed() : QByteArray();
}

bool usbPlugged()
{
    return readFile(DeviceProfile::usbSupply() + QStringLiteral("present")) == "1";
}

bool hasActiveSshSession()
{
    // Не уводим планшет в mem-сон, пока открыт интерактивный SSH/терминальный сеанс разработки.
    const QDir proc(QStringLiteral("/proc"));
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (pid.isEmpty() || !pid.at(0).isDigit())
            continue;
        const QByteArray comm = readFile(proc.filePath(pid + QStringLiteral("/comm")));
        if (comm != "sshd" && comm != "sshd-session")
            continue;
        const QByteArray cmd = readFile(proc.filePath(pid + QStringLiteral("/cmdline")));
        if (cmd.contains("@pts/"))
            return true;
    }
    return false;
}

uint findProcessByComm(const QByteArray &targetComm)
{
    const QDir proc(QStringLiteral("/proc"));
    for (const QString &pid : proc.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (pid.isEmpty() || !pid.at(0).isDigit())
            continue;
        if (readFile(proc.filePath(pid + QStringLiteral("/comm"))) == targetComm)
            return pid.toUInt();
    }
    return 0;
}

bool isProcessComm(uint pid, const QByteArray &targetComm)
{
    if (!pid)
        return false;
    return readFile(QStringLiteral("/proc/%1/comm").arg(pid)) == targetComm;
}

void writeFileIfChanged(const QString &path, const QByteArray &value, bool quiet = true)
{
    if (readFile(path) != value)
        writeFile(path, value, quiet);
}

QString normalizeProfile(const QString &raw)
{
    const QString s = raw.trimmed().toLower();
    if (s == QLatin1String("eco") || s == QLatin1String("powersave"))
        return QStringLiteral("eco");
    if (s == QLatin1String("performance") || s == QLatin1String("max"))
        return QStringLiteral("performance");
    return QStringLiteral("balanced");
}

} // namespace

Perf::Perf(Gpu *gpu, QObject *parent)
    : BusObject("/org/naomi/Phone/Perf", "org.naomi.Phone.Perf", parent)
    , m_gpu(gpu)
{
    set("Desk", false);
    set("Profile", QStringLiteral("balanced"));
    set("StayAwake", false);
    set("DeepSuspend", false);
    set("ThermalLevel", 0);
    set("SkinTempC", 0.0);

    const auto &prof = DeviceProfile::current();
    if (prof.pixel) {
        m_watch.setConnection(bus());
        m_watch.setWatchMode(QDBusServiceWatcher::WatchForUnregistration);
        connect(&m_watch, &QDBusServiceWatcher::serviceUnregistered, this, [this](const QString &who) {
            m_watch.removeWatchedService(who);
            if (m_holders.remove(who)) {
                qCInfo(lcPerf, "стол на полную: %s ушёл с шины — отпускаю", qPrintable(who));
                apply();
            }
        });
        floors(false);
        skin(false);
        boostApps(false);
        if (QFile::exists(QLatin1String(kShellGroup)))
            boostShell(false);
        return;
    }

    if (!prof.tablet)
        return;

    discoverTopology();
    QSettings s(QLatin1String(kStore), QSettings::IniFormat);
    set("Profile", normalizeProfile(s.value(QStringLiteral("profile"), QStringLiteral("balanced")).toString()));
    set("StayAwake", s.value(QStringLiteral("stayAwake"), false).toBool());
    set("DeepSuspend", s.value(QStringLiteral("deepSuspend"), false).toBool());

    m_thermalTimer.setInterval(5000);
    connect(&m_thermalTimer, &QTimer::timeout, this, &Perf::pollThermal);

    m_suspendTimer.setSingleShot(true);
    m_suspendTimer.setInterval(15000);
    connect(&m_suspendTimer, &QTimer::timeout, this, &Perf::tryDeepSuspend);

    m_interactionTimer.setSingleShot(true);
    connect(&m_interactionTimer, &QTimer::timeout, this, &Perf::endInteractionBoost);

    applyTabletProfile();
    updateMemLatPolling(m_displayOn);
    updateWakeLock();
    pollThermal();
    m_thermalTimer.start();
}

Perf::~Perf()
{
    endInteractionBoost();
    awake(false);
    if (m_wakeLockHeld)
        writeFile(QStringLiteral("/sys/power/wake_unlock"), kWakeLockName, true);
}

void Perf::discoverTopology()
{
    m_policies.clear();
    const QDir dir(QString::fromLatin1(kCpufreq));
    static const QRegularExpression re(QStringLiteral("^policy(\\d+)$"));
    for (const QString &entry : dir.entryList({QStringLiteral("policy*")}, QDir::Dirs)) {
        const auto m = re.match(entry);
        if (!m.hasMatch())
            continue;
        PolicyInfo info;
        info.firstCpu = m.captured(1).toInt();
        info.dir = dir.filePath(entry);
        info.minKHz = readFile(info.dir + QStringLiteral("/cpuinfo_min_freq")).toInt();
        info.maxKHz = readFile(info.dir + QStringLiteral("/cpuinfo_max_freq")).toInt();
        for (const QByteArray &tok : readFile(info.dir + QStringLiteral("/scaling_available_frequencies")).split(' ')) {
            const int f = tok.trimmed().toInt();
            if (f > 0)
                info.freqs.append(f);
        }
        std::sort(info.freqs.begin(), info.freqs.end());
        if (info.maxKHz > 0)
            m_policies.append(info);
    }
    std::sort(m_policies.begin(), m_policies.end(),
              [](const PolicyInfo &a, const PolicyInfo &b) { return a.firstCpu < b.firstCpu; });

    m_skinThermalPath = DeviceProfile::current().thermalPaths().skin;
    if (!m_skinThermalPath.isEmpty()) {
        QString typePath = m_skinThermalPath;
        typePath.replace(QStringLiteral("/temp"), QStringLiteral("/type"));
        m_isQuietTherm = (readFile(typePath) == "quiet_therm");
    }
    m_gpuLevels = readFile(QLatin1String(kKgsl) + QStringLiteral("num_pwrlevels")).toInt();
    qCInfo(lcPerf, "tablet topology: %d CPU clusters, %d GPU levels, skin=%s (quiet_therm=%d)",
           int(m_policies.size()), m_gpuLevels, qPrintable(m_skinThermalPath), int(m_isQuietTherm));
}

int Perf::pickCeilingKHz(const PolicyInfo &p, double ratio) const
{
    if (ratio >= 0.99 || p.freqs.isEmpty())
        return p.maxKHz;
    const int target = int(p.maxKHz * ratio);
    int best = p.freqs.first();
    for (int f : p.freqs) {
        if (f <= target)
            best = f;
        else
            break;
    }
    return std::max(p.minKHz, best);
}

int Perf::pickFloorKHz(const PolicyInfo &p, int targetKHz, int ceilingKHz) const
{
    const int cap = ceilingKHz > 0 ? std::min(p.maxKHz, ceilingKHz) : p.maxKHz;
    if (targetKHz <= p.minKHz || p.freqs.isEmpty())
        return std::min(std::max(p.minKHz, targetKHz), cap);
    int chosen = cap;
    for (int f : p.freqs) {
        if (f >= targetKHz) {
            chosen = f;
            break;
        }
    }
    return std::clamp(chosen, p.minKHz, cap);
}

void Perf::saveTabletState() const
{
    QDir().mkpath(QStringLiteral("/userdata/naomi/state"));
    QSettings s(QLatin1String(kStore), QSettings::IniFormat);
    s.setValue(QStringLiteral("profile"), profile());
    s.setValue(QStringLiteral("stayAwake"), stayAwake());
    s.setValue(QStringLiteral("deepSuspend"), deepSuspend());
}

void Perf::applyTabletProfile()
{
    if (m_policies.isEmpty())
        return;

    const QString prof = profile();
    const int therm = thermalLevel();

    // Потолки по кластерам (доля от cpuinfo_max_freq: [Little, Big, Prime]):
    // На SM8250 3.19 ГГц у Prime потребляет вдвое больше Вт чем 2.65 ГГц — в Балансе держим 85%.
    double ratios[3] = {1.0, 0.90, 0.85};
    int sampleUs = m_displayOn ? 10000 : 40000;
    int upThresh = 70;
    int ioBusy = 1;
    int downFactor = 2;
    QByteArray boostFreq = "0:1324800 4:1478400 7:0";
    int boostMs = 100;
    int gpuMaxLvl = 0;   // 0 = max freq in kgsl

    if (prof == QLatin1String("eco")) {
        ratios[0] = 0.75; ratios[1] = 0.65; ratios[2] = 0.55;
        sampleUs = 30000; upThresh = 85; ioBusy = 0; downFactor = 1;
        boostFreq = "0:1036800 4:0 7:0"; boostMs = 40;
        gpuMaxLvl = m_gpuLevels > 4 ? 4 : 0;   // ~441 MHz cap on Adreno 650
    } else if (prof == QLatin1String("performance")) {
        ratios[0] = 1.0; ratios[1] = 1.0; ratios[2] = 1.0;
        sampleUs = 10000; upThresh = 50; ioBusy = 1; downFactor = 4;
        boostFreq = "0:1516800 4:1862400 7:1977600"; boostMs = 200;
        gpuMaxLvl = 0;
    }

    // Ступенчатая термозащита по датчику корпуса (quiet_therm / skin-therm) поверх профиля
    if (therm >= 3) {
        ratios[0] = std::min(ratios[0], 0.80);
        ratios[1] = std::min(ratios[1], 0.65);
        ratios[2] = std::min(ratios[2], 0.55);
        gpuMaxLvl = std::max(gpuMaxLvl, m_gpuLevels > 3 ? 3 : 0);
        boostFreq = "0:0 4:0 7:0";
        boostMs = 0;
    } else if (therm == 2) {
        ratios[0] = std::min(ratios[0], 0.92);
        ratios[1] = std::min(ratios[1], 0.78);
        ratios[2] = std::min(ratios[2], 0.68);
        gpuMaxLvl = std::max(gpuMaxLvl, m_gpuLevels > 2 ? 2 : 0);
        boostMs = std::min(boostMs, 40);
    } else if (therm == 1) {
        ratios[1] = std::min(ratios[1], 0.88);
        ratios[2] = std::min(ratios[2], 0.80);
        gpuMaxLvl = std::max(gpuMaxLvl, m_gpuLevels > 1 ? 1 : 0);
    }

    // По умолчанию на ядре Halium 4.19 используем проверенный ondemand (в простое спадает до 300/710.4/844.8 МГц,
    // а касание мгновенно поднимает пол частот через BoostInteraction). Экспериментальный schedutil (строго pl=0)
    // доступен только через явный opt-in NAOMI_CPU_GOV=schedutil.
    const bool optInSchedutil = qEnvironmentVariable("NAOMI_CPU_GOV").trimmed().toLower() == QLatin1String("schedutil");
    for (int i = 0; i < m_policies.size(); ++i) {
        const auto &p = m_policies.at(i);
        const double ratio = ratios[std::min(i, 2)];
        const QByteArray avail = readFile(p.dir + QStringLiteral("/scaling_available_governors"));
        const QByteArray gov = (optInSchedutil && avail.contains("schedutil"))
                                   ? QByteArrayLiteral("schedutil")
                                   : (avail.contains("ondemand") ? QByteArrayLiteral("ondemand")
                                                                 : QByteArrayLiteral("schedutil"));
        if (readFile(p.dir + QStringLiteral("/scaling_governor")) != gov)
            writeFile(p.dir + QStringLiteral("/scaling_governor"), gov, true);
        if (p.minKHz > 0)
            writeFile(p.dir + QStringLiteral("/scaling_min_freq"), QByteArray::number(p.minKHz), true);
        writeFile(p.dir + QStringLiteral("/scaling_max_freq"), QByteArray::number(pickCeilingKHz(p, ratio)), true);
        if (gov == "ondemand") {
            const QString od = p.dir + QStringLiteral("/ondemand/");
            writeFile(od + QStringLiteral("sampling_rate"), QByteArray::number(sampleUs), true);
            writeFile(od + QStringLiteral("up_threshold"), QByteArray::number(upThresh), true);
            writeFile(od + QStringLiteral("io_is_busy"), QByteArray::number(ioBusy), true);
            writeFile(od + QStringLiteral("sampling_down_factor"), QByteArray::number(downFactor), true);
        } else if (gov == "schedutil") {
            const QString su = p.dir + QStringLiteral("/schedutil/");
            writeFile(su + QStringLiteral("up_rate_limit_us"), "500", true);
            writeFile(su + QStringLiteral("down_rate_limit_us"), QByteArray::number(i == 0 ? 20000 : 10000), true);
            writeFile(su + QStringLiteral("hispeed_load"), "90", true);
            writeFile(su + QStringLiteral("pl"), "0", true);
        }
    }

    writeFile(QLatin1String(kCpuBoost) + QStringLiteral("input_boost_freq"), boostFreq, true);
    writeFile(QLatin1String(kCpuBoost) + QStringLiteral("input_boost_ms"), QByteArray::number(boostMs), true);

    if (m_gpuLevels > 0) {
        writeFile(QLatin1String(kKgsl) + QStringLiteral("force_no_nap"), "0", true);
        writeFile(QLatin1String(kKgsl) + QStringLiteral("max_pwrlevel"),
                  QByteArray::number(std::clamp(gpuMaxLvl, 0, m_gpuLevels - 1)), true);
        if (m_gpu)
            m_gpu->reapply();
        else
            writeFile(QLatin1String(kKgsl) + QStringLiteral("min_pwrlevel"),
                      QByteArray::number(m_gpuLevels - 1), true);
    }

    if (therm >= 3 && m_interactionActive) {
        endInteractionBoost();
    } else {
        if (m_interactionActive)
            applyInteractionFloors(true);
        applyTabletSchedtune();
    }
}

void Perf::applyInteractionFloors(bool on)
{
    if (!DeviceProfile::current().tablet)
        return;

    const QString prof = profile();
    const int therm = thermalLevel();
    const bool boost = on && m_displayOn && therm < 3 && prof != QLatin1String("eco");

    if (m_gpuLevels > 0) {
        if (boost) {
            writeFileIfChanged(QLatin1String(kKgsl) + QStringLiteral("force_no_nap"), "1");
            int desired = (prof == QLatin1String("performance")) ? 0 : 2; // 683 MHz (perf) / 525 MHz (balanced)
            if (therm == 1)
                desired = std::max(desired, 3); // 490 MHz
            else if (therm >= 2)
                desired = std::max(desired, 4); // 441 MHz
            const int ceiling = readFile(QLatin1String(kKgsl) + QStringLiteral("max_pwrlevel")).toInt();
            const int lvl = std::clamp(desired, std::max(0, ceiling), m_gpuLevels - 1);
            writeFileIfChanged(QLatin1String(kKgsl) + QStringLiteral("min_pwrlevel"), QByteArray::number(lvl));
        } else {
            writeFileIfChanged(QLatin1String(kKgsl) + QStringLiteral("force_no_nap"), "0");
            if (m_gpu)
                m_gpu->reapply();
            else
                writeFileIfChanged(QLatin1String(kKgsl) + QStringLiteral("min_pwrlevel"),
                                   QByteArray::number(m_gpuLevels - 1));
        }
    }

    // На ядре Halium 4.19 pipa нет schedtune — во время касания/прокрутки поднимаем пол частот
    // кластеров CPU, а через ~750 мс после окончания жеста возвращаем минимальные частоты покоя.
    static constexpr int kBalFloors[3] = {1075200, 1478400, 1632000};
    static constexpr int kPerfFloors[3] = {1344000, 1766400, 1977600};
    static constexpr int kWarmFloors[3] = {883200, 1171200, 1190400};
    const int *floorsKHz = (therm >= 2) ? kWarmFloors
                         : (prof == QLatin1String("performance")) ? kPerfFloors
                                                                  : kBalFloors;
    for (int i = 0; i < m_policies.size(); ++i) {
        const auto &p = m_policies.at(i);
        if (p.minKHz <= 0)
            continue;
        int freq = p.minKHz;
        if (boost) {
            const int curMax = readFile(p.dir + QStringLiteral("/scaling_max_freq")).toInt();
            freq = pickFloorKHz(p, floorsKHz[std::min(i, 2)], curMax);
        }
        writeFileIfChanged(p.dir + QStringLiteral("/scaling_min_freq"), QByteArray::number(freq));
    }
}

void Perf::updateShellPid()
{
    static const QByteArray kShellComm = QByteArrayLiteral("naomi-shell");
    if (m_shellPid != 0 && isProcessComm(m_shellPid, kShellComm)) {
        if (!calledFromDBus() || message().service() == m_shellBusName)
            return;
    }
    if (calledFromDBus()) {
        const QString svc = message().service();
        const uint callerPid = bus().interface()->servicePid(svc).value();
        if (isProcessComm(callerPid, kShellComm)) {
            m_shellPid = callerPid;
            m_shellBusName = svc;
            return;
        }
    }
    if (!isProcessComm(m_shellPid, kShellComm)) {
        m_shellBusName.clear();
        m_shellPid = findProcessByComm(kShellComm);
    }
}

void Perf::applyTabletSchedtune()
{
    if (!DeviceProfile::current().tablet)
        return;

    // На ядре Halium 4.19 pipa schedtune может отсутствовать, но смонтирован /dev/cpuset:
    // закрепляем naomi-shell в /dev/cpuset/top-app (0-7), чтобы фон в system-background (0-3)
    // не конкурировал с рендером за Gold/Prime ядра.
    const QString topAppProcs = QStringLiteral("/dev/cpuset/top-app/cgroup.procs");
    if (QFile::exists(topAppProcs)) {
        updateShellPid();
        if (m_shellPid) {
            const QByteArray cg = readFile(QStringLiteral("/proc/%1/cgroup").arg(m_shellPid));
            if (!cg.contains(":cpuset:/top-app"))
                writeFile(topAppProcs, QByteArray::number(m_shellPid), true);
        }
    }

    if (!QFile::exists(QLatin1String(kStune) + QStringLiteral("/schedtune.boost")))
        return;

    const bool active = m_displayOn;
    const bool allowBoost = active && thermalLevel() < 3;
    const QString shellDir = QLatin1String(kShellGroup);
    if (QDir().mkpath(shellDir)) {
        updateShellPid();
        if (m_shellPid) {
            const QByteArray cg = readFile(QStringLiteral("/proc/%1/cgroup").arg(m_shellPid));
            if (!cg.contains(":schedtune:/shell") && !cg.contains("schedtune:/shell"))
                writeFile(shellDir + QStringLiteral("/cgroup.procs"), QByteArray::number(m_shellPid), true);
        }
        writeFileIfChanged(shellDir + QStringLiteral("/schedtune.prefer_idle"), active ? "1" : "0");
        if (QFile::exists(shellDir + QStringLiteral("/schedtune.prefer_high_cap")))
            writeFileIfChanged(shellDir + QStringLiteral("/schedtune.prefer_high_cap"),
                               (allowBoost && m_interactionActive) ? "1" : "0");
        const QByteArray shellBoost = !allowBoost ? QByteArrayLiteral("0")
                                    : m_interactionActive ? QByteArray(kShellBoostInteraction)
                                                          : QByteArray(kShellBoostTablet);
        writeFileIfChanged(shellDir + QStringLiteral("/schedtune.boost"), shellBoost);
    }

    const QString appDir = QLatin1String(kAppGroup);
    if (QDir().mkpath(appDir)) {
        writeFileIfChanged(appDir + QStringLiteral("/schedtune.prefer_idle"), active ? "1" : "0");
        if (QFile::exists(appDir + QStringLiteral("/schedtune.prefer_high_cap")))
            writeFileIfChanged(appDir + QStringLiteral("/schedtune.prefer_high_cap"), "0");
        writeFileIfChanged(appDir + QStringLiteral("/schedtune.boost"), allowBoost ? QByteArray(kAppBoost) : QByteArrayLiteral("0"));
    }

    const QString bgDir = QLatin1String(kBackgroundGroup);
    if (QDir(bgDir).exists()) {
        writeFileIfChanged(bgDir + QStringLiteral("/schedtune.prefer_idle"), "0");
        writeFileIfChanged(bgDir + QStringLiteral("/schedtune.boost"), "0");
    }
}

void Perf::updateMemLatPolling(bool displayOn)
{
    if (!DeviceProfile::current().tablet)
        return;
    const QByteArray interval = displayOn ? QByteArrayLiteral("8") : QByteArrayLiteral("40");
    const QDir dir(QStringLiteral("/sys/class/devfreq"));
    for (const QString &entry : dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        const QString base = dir.filePath(entry);
        if (readFile(base + QStringLiteral("/governor")) != "mem_latency")
            continue;
        writeFileIfChanged(base + QStringLiteral("/polling_interval"), interval);
    }
}

void Perf::endInteractionBoost()
{
    m_interactionTimer.stop();
    const bool wasActive = m_interactionActive;
    m_interactionActive = false;
    awake(false);
    if (wasActive) {
        applyInteractionFloors(false);
        applyTabletSchedtune();
    }
}

void Perf::pollThermal()
{
    if (m_skinThermalPath.isEmpty())
        return;
    const double tempC = readFile(m_skinThermalPath).toDouble() / 1000.0;
    if (tempC <= 0.0 || tempC > 120.0)
        return;
    set("SkinTempC", qRound(tempC * 10.0) / 10.0);

    const int cur = thermalLevel();
    int next = cur;
    // quiet_therm на SM8250 (pipa) — термистор на плате рядом с контроллером зарядки/SoC:
    // на быстрой зарядке показывает ~40 °C в покое и ~51 °C при обычном 1080p60-видео
    // (при температуре батареи 38–41 °C и CPU 61–65 °C). Поэтому для quiet_therm пороги
    // 50 / 56 / 62 °C (гистерезис 3 °C), а для наружного skin-therm — 39 / 42 / 45 °C (2 °C).
    const double t1 = m_isQuietTherm ? 50.0 : 39.0;
    const double t2 = m_isQuietTherm ? 56.0 : 42.0;
    const double t3 = m_isQuietTherm ? 62.0 : 45.0;
    const double hyst = m_isQuietTherm ? 3.0 : 2.0;

    if (tempC >= t3)
        next = 3;
    else if (tempC >= t2)
        next = (cur == 3 && tempC > t3 - hyst) ? 3 : 2;
    else if (tempC >= t1)
        next = (cur >= 2 && tempC > t2 - hyst) ? 2 : 1;
    else if (tempC < t1 - hyst)
        next = 0;
    else if (cur >= 2 && tempC <= t2 - hyst)
        next = 1;

    if (next != cur) {
        set("ThermalLevel", next);
        qCInfo(lcPerf, "термозащита корпуса: %.1f °C -> уровень %d", tempC, next);
        applyTabletProfile();
    }
}

void Perf::updateWakeLock()
{
    if (!DeviceProfile::current().tablet)
        return;
    const bool plugged = usbPlugged();
    const bool needLock = m_displayOn || stayAwake() || plugged;
    if (needLock) {
        m_suspendTimer.stop();
        if (!m_wakeLockHeld) {
            if (writeFile(QStringLiteral("/sys/power/wake_lock"), kWakeLockName, true))
                m_wakeLockHeld = true;
        }
        return;
    }
    if (deepSuspend()) {
        if (!m_suspendTimer.isActive())
            m_suspendTimer.start(15000);
    } else if (!m_wakeLockHeld) {
        if (writeFile(QStringLiteral("/sys/power/wake_lock"), kWakeLockName, true))
            m_wakeLockHeld = true;
    }
}

void Perf::tryDeepSuspend()
{
    if (!DeviceProfile::current().tablet || !deepSuspend())
        return;
    if (m_displayOn || stayAwake() || usbPlugged()) {
        updateWakeLock();
        return;
    }
    if (hasActiveSshSession()) {
        qCInfo(lcPerf, "deep-сон отложен: активна SSH-сессия");
        m_suspendTimer.start(30000);
        return;
    }
    if (m_wakeLockHeld) {
        writeFile(QStringLiteral("/sys/power/wake_unlock"), kWakeLockName, true);
        m_wakeLockHeld = false;
    }
    qCInfo(lcPerf, "экран выключен от батареи — уходим в deep-сон (mem)");
    const bool ok = writeFile(QStringLiteral("/sys/power/state"), "mem", false);
    // Сюда возвращаемся после пробуждения!
    qCInfo(lcPerf, "выход из deep-сна (%s)", ok ? "ok" : "ошибка");
    if (writeFile(QStringLiteral("/sys/power/wake_lock"), kWakeLockName, true))
        m_wakeLockHeld = true;
    applyTabletProfile();
    updateMemLatPolling(m_displayOn);
    updateWakeLock();
}

void Perf::SetProfile(const QString &raw)
{
    if (!DeviceProfile::current().tablet)
        return;
    const QString p = normalizeProfile(raw);
    if (p == profile())
        return;
    set("Profile", p);
    saveTabletState();
    applyTabletProfile();
    qCInfo(lcPerf, "профиль питания: %s", qPrintable(p));
}

void Perf::SetStayAwake(bool on)
{
    if (!DeviceProfile::current().tablet || on == stayAwake())
        return;
    set("StayAwake", on);
    saveTabletState();
    updateWakeLock();
    qCInfo(lcPerf, "режим сервера (не усыплять сеть): %s", on ? "вкл." : "выкл.");
}

void Perf::SetDeepSuspend(bool on)
{
    if (!DeviceProfile::current().tablet || on == deepSuspend())
        return;
    set("DeepSuspend", on);
    saveTabletState();
    updateWakeLock();
    qCInfo(lcPerf, "глубокий сон (mem): %s", on ? "вкл." : "выкл.");
}

void Perf::SetDisplayOn(bool on)
{
    if (!DeviceProfile::current().tablet)
        return;
    updateShellPid();
    m_displayOn = on;
    writeFile(QLatin1String(kScreenState), on ? "1" : "0", true);
    if (!on)
        endInteractionBoost();
    // Динамический sampling_rate ondemand: 10 мс при включённом экране, 40 мс при погашенном (в профиле eco — 30 мс).
    if (profile() != QLatin1String("eco")) {
        const QByteArray sr = on ? QByteArrayLiteral("10000") : QByteArrayLiteral("40000");
        for (const auto &p : m_policies) {
            if (readFile(p.dir + QStringLiteral("/scaling_governor")) == "ondemand")
                writeFileIfChanged(p.dir + QStringLiteral("/ondemand/sampling_rate"), sr);
        }
    }
    applyTabletSchedtune();
    updateMemLatPolling(on);
    if (on) {
        if (!m_thermalTimer.isActive())
            m_thermalTimer.start();
        pollThermal();
    } else if (!usbPlugged()) {
        m_thermalTimer.stop();
    }
    updateWakeLock();
}

void Perf::setPlugged(bool plugged)
{
    if (!DeviceProfile::current().tablet)
        return;
    if (!m_displayOn) {
        if (plugged) {
            if (!m_thermalTimer.isActive())
                m_thermalTimer.start();
        } else {
            m_thermalTimer.stop();
        }
    }
    updateWakeLock();
}

void Perf::BoostInteraction(int ms)
{
    if (!DeviceProfile::current().tablet)
        return;
    if (ms <= 0 || !m_displayOn || thermalLevel() >= 3) {
        endInteractionBoost();
        return;
    }
    const int clampedMs = std::clamp(ms, 50, 2000);
    updateShellPid();
    const bool wasActive = m_interactionActive;
    m_interactionActive = true;
    awake(true, kInteractionLatencyUs);
    if (!wasActive) {
        applyInteractionFloors(true);
        applyTabletSchedtune();
    }
    m_interactionTimer.start(clampedMs);
}

void Perf::HoldDesk(bool on)
{
    if (!DeviceProfile::current().pixel || !calledFromDBus())
        return;
    const QString who = message().service();
    if (on) {
        m_holders.insert(who);
        if (!m_watch.watchedServices().contains(who))
            m_watch.addWatchedService(who);
        m_shellPid = bus().interface()->servicePid(who).value();
    } else {
        m_holders.remove(who);
        m_watch.removeWatchedService(who);
    }
    apply();
}

void Perf::apply()
{
    const bool on = !m_holders.isEmpty();
    if (on == desk())
        return;
    floors(on);
    awake(on, kCpuLatencyUs);
    boostShell(on);
    boostApps(on);
    m_gpu->holdTop(on);
    skin(on);
    set("Desk", on);
    qCInfo(lcPerf, "стол на полную: %s", on ? "да — пол частот ядер, ядра без глубокого сна, оболочка и Android "
                                                 "подняты, видеочип 625 МГц, пороги корпуса +4 °C"
                                            : "нет — частоты, сон ядер, видеочип и пороги корпуса свои");
}

void Perf::floors(bool on)
{
    for (const auto &cluster : DeviceProfile::current().clusters) {
        const QString dir = QLatin1String(kCpufreq) + QStringLiteral("policy%1").arg(cluster.firstCpu);
        if (!QDir(dir).exists())
            continue;
        const QByteArray value = on ? QByteArray::number(cluster.deskFloorKHz) : readFile(dir + "/cpuinfo_min_freq");
        if (!value.isEmpty())
            writeFile(dir + "/scaling_min_freq", value);
    }
}

void Perf::awake(bool on, qint32 latencyUs)
{
    if (!on) {
        m_cpuLatency.close();
        m_cpuLatencyUs = 0;
        return;
    }
    if (m_cpuLatency.isOpen() && m_cpuLatencyUs == latencyUs)
        return;
    if (m_cpuLatency.isOpen())
        m_cpuLatency.close();
    m_cpuLatency.setFileName(QLatin1String(kCpuLatency));
    if (!m_cpuLatency.open(QIODevice::WriteOnly | QIODevice::Unbuffered)
        || m_cpuLatency.write(reinterpret_cast<const char *>(&latencyUs), sizeof latencyUs) != sizeof latencyUs) {
        qCWarning(lcPerf, "%s: %s — ядра спят как обычно", kCpuLatency, qPrintable(m_cpuLatency.errorString()));
        m_cpuLatency.close();
        m_cpuLatencyUs = 0;
        return;
    }
    m_cpuLatencyUs = latencyUs;
}

void Perf::boostShell(bool on)
{
    const QString group = QLatin1String(kShellGroup);
    if (on) {
        if (!QFile::exists(QLatin1String(kStune) + "/schedtune.boost")) {
            qCWarning(lcPerf, "schedtune не подключён (%s) — оболочка без подъёма", kStune);
            return;
        }
        QDir().mkpath(group);
        if (m_shellPid)
            writeFile(group + "/cgroup.procs", QByteArray::number(m_shellPid));
    } else if (!QFile::exists(group)) {
        return;
    }
    writeFile(group + "/schedtune.prefer_idle", on ? "1" : "0");
    writeFile(group + "/schedtune.prefer_high_cap", on ? "1" : "0");
    writeFile(group + "/schedtune.boost", on ? kShellBoost : "0");
    if (m_shellPid && setpriority(PRIO_PROCESS, id_t(m_shellPid), on ? kShellNice : 0) != 0)
        qCWarning(lcPerf, "приоритет потока интерфейса оболочки (%u): %s", m_shellPid, strerror(errno));
}

void Perf::boostApps(bool on)
{
    const QString group = QLatin1String(kAppGroup);
    if (!QFile::exists(QLatin1String(kStune) + "/schedtune.boost"))
        return;
    if (on)
        QDir().mkpath(group);
    else if (!QFile::exists(group))
        return;
    writeFile(group + "/schedtune.prefer_idle", on ? "1" : "0");
    writeFile(group + "/schedtune.prefer_high_cap", on ? "1" : "0");
    writeFile(group + "/schedtune.boost", on ? kAppBoost : "0");
}

void Perf::skin(bool on)
{
    if (QFile::exists(QLatin1String(kSkinCpuOffset)))
        writeFile(QLatin1String(kSkinCpuOffset), on ? kSkinCpuShift : "0");
}
