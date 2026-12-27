#include "system_tools.h"
#include "device_profile.h"
#include "naomi_display.h"

#include <algorithm>
#include <memory>
#include <QClipboard>
#include <QCollator>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDBusConnection>
#include <QDBusError>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QMessageAuthenticationCode>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QSysInfo>
#include <QThreadPool>
#include <QTimeZone>
#include <QUrl>

namespace {

const QString kVpn = QStringLiteral("/usr/local/bin/vpn");
constexpr int kTimeoutMs = 30000;
constexpr qsizetype kDialogDetailLimit = 320;
constexpr int kMaxClipboardItems = 15;
constexpr qsizetype kMaxClipboardChars = 4096;
Q_LOGGING_CATEGORY(lcSystemTools, "naomi.system.tools")

QString clipboardStorePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/desktop/clipboard.json");
}

void signPcAgentRequest(QNetworkRequest &req, const QString &method, const QString &path,
                        const QByteArray &body, const QString &token)
{
    const QString ts = QString::number(QDateTime::currentSecsSinceEpoch());
    const QString nonce = QString::number(QRandomGenerator::global()->generate64(), 16)
        + QString::number(QRandomGenerator::global()->generate64(), 16);
    QByteArray msg = (method.toUpper() + u'\n' + path + u'\n' + ts + u'\n' + nonce + u'\n').toUtf8();
    msg.append(body);
    const QByteArray sig = QMessageAuthenticationCode::hash(msg, token.toUtf8(), QCryptographicHash::Sha256).toHex();
    req.setRawHeader("X-Pipa-Timestamp", ts.toUtf8());
    req.setRawHeader("X-Pipa-Nonce", nonce.toUtf8());
    req.setRawHeader("X-Pipa-Signature", sig);
}

bool isVpnStatusActive(const QString &status)
{
    const QString s = status.trimmed().toLower();
    if (s.isEmpty())
        return false;
    return !s.contains(QLatin1String("off")) && !s.contains(QLatin1String("inactive"))
        && !s.contains(QLatin1String("not running")) && !s.contains(QStringLiteral("выкл"));
}

bool isBuiltinNonKeyboard(const QString &name)
{
    static const QStringList ignored = {
        QStringLiteral("qpnp_pon"),
        QStringLiteral("gpio-keys"),
        QStringLiteral("xiaomi keyboard WakeUp"),
        QStringLiteral("xiaomi-touch"),
        QStringLiteral("qti-haptics"),
        QStringLiteral("NVTCapacitive"),
        QStringLiteral("kona-mtp"),
        QStringLiteral("naomi-virtual"),
    };
    for (const QString &prefix : ignored) {
        if (name.contains(prefix, Qt::CaseInsensitive))
            return true;
    }
    return false;
}

bool detectExternalKeyboard()
{
    QFile f(QStringLiteral("/proc/bus/input/devices"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return false;
    const QString text = QString::fromUtf8(f.readAll());
    for (const QString &block : text.split(QStringLiteral("\n\n"), Qt::SkipEmptyParts)) {
        QString name, handlers, bus;
        quint64 evBits = 0;
        for (const QString &line : block.split(u'\n')) {
            if (line.startsWith(QLatin1String("I:"))) {
                const int idx = line.indexOf(QLatin1String("Bus="));
                if (idx >= 0)
                    bus = line.mid(idx + 4, 4);
            } else if (line.startsWith(QLatin1String("N: Name="))) {
                name = line.mid(8).trimmed();
                if (name.startsWith(u'"') && name.endsWith(u'"') && name.size() >= 2)
                    name = name.mid(1, name.size() - 2);
            } else if (line.startsWith(QLatin1String("H: Handlers="))) {
                handlers = line.mid(12);
            } else if (line.startsWith(QLatin1String("B: EV="))) {
                evBits = line.mid(6).trimmed().toULongLong(nullptr, 16);
            }
        }
        if (name.isEmpty() || isBuiltinNonKeyboard(name))
            continue;
        const bool hasKbd = handlers.split(u' ', Qt::SkipEmptyParts).contains(QStringLiteral("kbd"));
        if (!hasKbd)
            continue;
        // Real USB/Bluetooth/pogo keyboards set EV_KEY (0x2) + EV_REP (0x100000) or come over USB (0003) / BT (0005).
        const bool hasRep = (evBits & 0x100000ULL) != 0;
        if (hasRep || bus == QLatin1String("0003") || bus == QLatin1String("0005"))
            return true;
    }
    return false;
}

bool detectExternalDisplay()
{
    const QDir drm(QStringLiteral("/sys/class/drm"));
    for (const QString &entry : drm.entryList({QStringLiteral("card*-DP-*"), QStringLiteral("card*-HDMI-*")}, QDir::Dirs)) {
        QFile f(drm.filePath(entry + QStringLiteral("/status")));
        if (f.open(QIODevice::ReadOnly | QIODevice::Text) && f.readAll().trimmed() == "connected")
            return true;
    }
    return false;
}

bool executable(const QString &path)
{
    const QFileInfo file(path);
    return file.isFile() && file.isExecutable();
}

QString resolveDesktopIcon(const QString &icon)
{
    if (icon.isEmpty())
        return {};
    if (icon.startsWith(u'/'))
        return QFile::exists(icon) ? QUrl::fromLocalFile(icon).toString() : QString();
    static const QStringList dirs = {
        QDir::homePath() + QStringLiteral("/.local/share/icons/hicolor/128x128/apps"),
        QDir::homePath() + QStringLiteral("/.local/share/icons/hicolor/64x64/apps"),
        QDir::homePath() + QStringLiteral("/.local/share/icons/hicolor/scalable/apps"),
        QStringLiteral("/usr/share/icons/hicolor/128x128/apps"),
        QStringLiteral("/usr/share/icons/hicolor/64x64/apps"),
        QStringLiteral("/usr/share/icons/hicolor/48x48/apps"),
        QStringLiteral("/usr/share/icons/hicolor/256x256/apps"),
        QStringLiteral("/usr/share/icons/hicolor/scalable/apps"),
        QStringLiteral("/usr/share/icons/Adwaita/scalable/apps"),
        QStringLiteral("/usr/share/icons/Adwaita/scalable/devices"),
        QStringLiteral("/usr/share/icons/suru/apps/scalable"),
        QStringLiteral("/usr/share/pixmaps"),
    };
    for (const QString &dir : dirs) {
        for (const char *ext : {".png", ".svg", ""}) {
            const QString cand = dir + u'/' + icon + QLatin1String(ext);
            if (QFile::exists(cand))
                return QUrl::fromLocalFile(cand).toString();
        }
    }
    return {};
}

QStringList parseExecCommand(const QString &execLine)
{
    const QStringList raw = QProcess::splitCommand(execLine);
    QStringList out;
    for (const QString &tok : raw) {
        if (tok.startsWith(u'%') && tok.size() == 2)
            continue;
        out.append(tok);
    }
    return out;
}

} // namespace

SystemTools::SystemTools(bool tablet)
    : m_vpnAvailable(tablet && executable(kVpn))
    , m_androidAvailable(tablet)
{
    if (tablet) {
        m_localSendBin = QStandardPaths::findExecutable(QStringLiteral("localsend_app"));
        if (m_localSendBin.isEmpty())
            m_localSendBin = QStandardPaths::findExecutable(QStringLiteral("localsend"));
        m_localSendAvailable = !m_localSendBin.isEmpty();
    }
    m_timeout.setSingleShot(true);
    connect(&m_timeout, &QTimer::timeout, this, &SystemTools::onVpnTimeout);
    m_clipboardSaveTimer.setSingleShot(true);
    m_clipboardSaveTimer.setInterval(500);
    connect(&m_clipboardSaveTimer, &QTimer::timeout, this, [this] {
        const QString path = clipboardStorePath();
        const QStringList snapshot = m_clipboardHistory;
        QThreadPool::globalInstance()->start([path, snapshot] {
            writeClipboardHistory(path, snapshot);
        });
    });
    if (tablet) {
        refreshLinuxApps();
        loadClipboardHistory();
        if (auto *cb = QGuiApplication::clipboard()) {
            connect(cb, &QClipboard::dataChanged, this, [this, cb] {
                if (m_ignoreClipboard)
                    return;
                recordClipboard(cb->text());
            });
            const QString cur = cb->text();
            if (!cur.isEmpty())
                recordClipboard(cur);
        }
        refreshHardwareState();
        m_hwTimer.setInterval(8000);
        connect(&m_hwTimer, &QTimer::timeout, this, &SystemTools::refreshHardwareState);
        m_hwTimer.start();
    }
}

SystemTools::~SystemTools()
{
    m_timeout.stop();
    if (m_activeProcess && m_activeProcess->state() != QProcess::NotRunning) {
        m_activeProcess->kill();
        m_activeProcess->setParent(nullptr);
    }
    if (m_clipboardSaveTimer.isActive()) {
        m_clipboardSaveTimer.stop();
        writeClipboardHistory(clipboardStorePath(), m_clipboardHistory);
    }
}

bool SystemTools::vpnActive() const
{
    return !m_activeProfile.isEmpty() || isVpnStatusActive(m_status);
}

QString SystemTools::vpnSummary() const
{
    if (!m_vpnError.isEmpty())
        return m_vpnError;
    if (!m_activeProfile.isEmpty())
        return QStringLiteral("Профиль: %1 · активен").arg(m_activeProfile);
    if (isVpnStatusActive(m_status))
        return QStringLiteral("VPN активен");
    if (m_status.isEmpty())
        return QStringLiteral("Управление защищёнными туннелями и pipa-mode");
    return QStringLiteral("VPN выключен");
}

void SystemTools::setActive(bool on)
{
    if (!m_androidAvailable)
        return;
    if (on) {
        refreshHardwareState();
        if (!m_hwTimer.isActive())
            m_hwTimer.start();
    } else {
        m_hwTimer.stop();
    }
}

void SystemTools::recordClipboard(const QString &text)
{
    const QString cleaned = text.left(kMaxClipboardChars);
    if (cleaned.trimmed().isEmpty())
        return;
    if (!m_clipboardHistory.isEmpty() && m_clipboardHistory.constFirst() == cleaned)
        return;
    m_clipboardHistory.removeAll(cleaned);
    m_clipboardHistory.prepend(cleaned);
    while (m_clipboardHistory.size() > kMaxClipboardItems)
        m_clipboardHistory.removeLast();
    scheduleSaveClipboard();
    emit clipboardChanged();
}

void SystemTools::loadClipboardHistory()
{
    QFile f(clipboardStorePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray())
        return;
    QStringList items;
    for (const QJsonValue &v : doc.array()) {
        const QString s = v.toString().left(kMaxClipboardChars);
        if (!s.trimmed().isEmpty() && !items.contains(s))
            items.append(s);
        if (items.size() >= kMaxClipboardItems)
            break;
    }
    m_clipboardHistory = items;
}

void SystemTools::scheduleSaveClipboard()
{
    m_clipboardSaveTimer.start();
}

void SystemTools::writeClipboardHistory(const QString &path, const QStringList &items)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray arr;
    for (const QString &s : items)
        arr.append(s);
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void SystemTools::copyClipboard(const QString &text)
{
    if (text.isEmpty())
        return;
    if (auto *cb = QGuiApplication::clipboard()) {
        m_ignoreClipboard = true;
        cb->setText(text);
        m_ignoreClipboard = false;
    }
    recordClipboard(text);
}

void SystemTools::removeClipboardAt(int index)
{
    if (index < 0 || index >= m_clipboardHistory.size())
        return;
    m_clipboardHistory.removeAt(index);
    scheduleSaveClipboard();
    emit clipboardChanged();
}

void SystemTools::clearClipboardHistory()
{
    if (m_clipboardHistory.isEmpty())
        return;
    m_clipboardHistory.clear();
    scheduleSaveClipboard();
    emit clipboardChanged();
}

bool SystemTools::readPcAgentConfig(QString &baseUrl, QString &token) const
{
    const QString cfgDir = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/pipa-bot");
    QString host;
    int port = 18765;
    QFile cfgFile(cfgDir + QStringLiteral("/config.json"));
    if (cfgFile.open(QIODevice::ReadOnly)) {
        const QJsonObject root = QJsonDocument::fromJson(cfgFile.readAll()).object();
        const QJsonArray pcs = root.value(QStringLiteral("pcs")).toArray();
        if (!pcs.isEmpty()) {
            const QJsonObject pc = pcs.at(0).toObject();
            if (!pc.value(QStringLiteral("host")).toString().isEmpty())
                host = pc.value(QStringLiteral("host")).toString();
            if (pc.value(QStringLiteral("port")).toInt() > 0)
                port = pc.value(QStringLiteral("port")).toInt();
            if (!pc.value(QStringLiteral("token")).toString().isEmpty())
                token = pc.value(QStringLiteral("token")).toString();
        }
    }
    if (token.isEmpty() || host.isEmpty()) {
        QFile envFile(cfgDir + QStringLiteral("/bot.env"));
        if (envFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QByteArray &raw : envFile.readAll().split('\n')) {
                const QString line = QString::fromUtf8(raw).trimmed();
                if (token.isEmpty() && line.startsWith(QLatin1String("PC_AGENT_TOKEN=")))
                    token = line.mid(15).trimmed();
                else if (host.isEmpty() && line.startsWith(QLatin1String("PC_AGENT_HOST=")))
                    host = line.mid(14).trimmed();
            }
        }
    }
    if (host.isEmpty() || token.isEmpty())
        return false;
    baseUrl = QStringLiteral("http://%1:%2").arg(host).arg(port);
    return true;
}

void SystemTools::pullPcClipboard()
{
    if (m_pcClipboardBusy)
        return;
    QString baseUrl, token;
    if (!readPcAgentConfig(baseUrl, token)) {
        m_pcClipboardStatus = QStringLiteral("Нет настроек ПК-агента");
        emit clipboardChanged();
        return;
    }
    m_pcClipboardBusy = true;
    m_pcClipboardStatus = QStringLiteral("Забираю с ПК…");
    emit clipboardChanged();

    const QString path = QStringLiteral("/clipboard");
    QNetworkRequest req(QUrl(baseUrl + path));
    signPcAgentRequest(req, QStringLiteral("GET"), path, QByteArray(), token);
    req.setTransferTimeout(4000);
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_pcClipboardBusy = false;
        if (reply->error() != QNetworkReply::NoError) {
            m_pcClipboardStatus = QStringLiteral("ПК недоступен");
            emit clipboardChanged();
            return;
        }
        const QJsonObject obj = QJsonDocument::fromJson(reply->readAll()).object();
        const QString text = obj.value(QStringLiteral("text")).toString();
        if (text.trimmed().isEmpty()) {
            m_pcClipboardStatus = QStringLiteral("Буфер ПК пуст");
        } else {
            copyClipboard(text);
            m_pcClipboardStatus = QStringLiteral("Скопировано с ПК");
        }
        emit clipboardChanged();
    });
}

void SystemTools::pushPcClipboard(const QString &text)
{
    if (m_pcClipboardBusy)
        return;
    QString payload = text;
    if (payload.isEmpty()) {
        if (auto *cb = QGuiApplication::clipboard())
            payload = cb->text();
        if (payload.isEmpty() && !m_clipboardHistory.isEmpty())
            payload = m_clipboardHistory.constFirst();
    }
    if (payload.isEmpty()) {
        m_pcClipboardStatus = QStringLiteral("Буфер планшета пуст");
        emit clipboardChanged();
        return;
    }
    QString baseUrl, token;
    if (!readPcAgentConfig(baseUrl, token)) {
        m_pcClipboardStatus = QStringLiteral("Нет настроек ПК-агента");
        emit clipboardChanged();
        return;
    }
    m_pcClipboardBusy = true;
    m_pcClipboardStatus = QStringLiteral("Отправляю на ПК…");
    emit clipboardChanged();

    const QString path = QStringLiteral("/clipboard");
    const QByteArray body = QJsonDocument(QJsonObject{{QStringLiteral("text"), payload}}).toJson(QJsonDocument::Compact);
    QNetworkRequest req(QUrl(baseUrl + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    signPcAgentRequest(req, QStringLiteral("POST"), path, body, token);
    req.setTransferTimeout(4000);
    QNetworkReply *reply = m_net.post(req, body);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        m_pcClipboardBusy = false;
        m_pcClipboardStatus = reply->error() == QNetworkReply::NoError
            ? QStringLiteral("Отправлено на ПК")
            : QStringLiteral("ПК недоступен");
        emit clipboardChanged();
    });
}

void SystemTools::refreshHardwareState()
{
    if (m_hwRefreshing)
        return;
    m_hwRefreshing = true;
    QPointer<SystemTools> guard(this);
    QThreadPool::globalInstance()->start([guard] {
        const bool kb = detectExternalKeyboard();
        const bool dp = detectExternalDisplay();
        if (!guard || !QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, kb, dp] {
            if (!guard)
                return;
            guard->m_hwRefreshing = false;
            if (kb == guard->m_hardwareKeyboard && dp == guard->m_externalDisplay)
                return;
            guard->m_hardwareKeyboard = kb;
            guard->m_externalDisplay = dp;
            emit guard->hardwareChanged();
        }, Qt::QueuedConnection);
    });
}

namespace {

QString readTrimmedFile(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly | QIODevice::Text) ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

bool queryServiceActive(const QString &unit, bool userUnit)
{
    QProcess p;
    QStringList args;
    if (userUnit)
        args << QStringLiteral("--user");
    args << QStringLiteral("is-active") << unit;
    p.start(QStringLiteral("systemctl"), args);
    if (!p.waitForFinished(1200))
        return false;
    return QString::fromUtf8(p.readAllStandardOutput()).trimmed() == QLatin1String("active");
}

QString readLocalIp()
{
    QProcess p;
    p.start(QStringLiteral("hostname"), {QStringLiteral("-I")});
    if (!p.waitForFinished(1000))
        return {};
    const QStringList ips = QString::fromUtf8(p.readAllStandardOutput()).trimmed().split(u' ', Qt::SkipEmptyParts);
    for (const QString &ip : ips) {
        if (ip.startsWith(QLatin1String("192.168.")) || ip.startsWith(QLatin1String("10.")))
            return ip;
    }
    return ips.isEmpty() ? QString() : ips.constFirst();
}

} // namespace

void SystemTools::refreshSystemInfo()
{
    if (m_sysRefreshing) {
        m_sysRefreshQueued = true;
        return;
    }
    m_sysRefreshing = true;

    // 1) Асинхронный запрос профиля питания через D-Bus (без блокировки GUI-потока).
    QDBusMessage profCall = QDBusMessage::createMethodCall(
        QStringLiteral("org.naomi.Phone"),
        QStringLiteral("/org/naomi/Phone/Perf"),
        QStringLiteral("org.freedesktop.DBus.Properties"),
        QStringLiteral("Get"));
    profCall << QStringLiteral("org.naomi.Phone.Perf") << QStringLiteral("Profile");
    auto *profWatcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(profCall, 600), this);
    connect(profWatcher, &QDBusPendingCallWatcher::finished, this, [this, profWatcher] {
        profWatcher->deleteLater();
        const QDBusMessage profReply = profWatcher->reply();
        QString nextProfile;
        if (profReply.type() == QDBusMessage::ReplyMessage && !profReply.arguments().isEmpty())
            nextProfile = profReply.arguments().first().value<QDBusVariant>().variant().toString();
        if (nextProfile.isEmpty())
            nextProfile = QStringLiteral("balanced");
        if (nextProfile != m_powerProfile) {
            m_powerProfile = nextProfile;
            emit systemChanged();
        }
    });

    // 2) Тяжёлые чтения sysfs, QStorageInfo, hostname -I и 5x systemctl is-active — в фоновом пуле потоков.
    QPointer<SystemTools> guard(this);
    QThreadPool::globalInstance()->start([guard] {
        double cpuC = 0.0, batC = 0.0, skinC = 0.0;
        const QDir thermal(QStringLiteral("/sys/class/thermal"));
        for (const QString &z : thermal.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs)) {
            const QString type = readTrimmedFile(thermal.filePath(z + QStringLiteral("/type")));
            if (type == QLatin1String("cpu-1-7-usr") || type == QLatin1String("cpu-1-3-usr")) {
                const double t = readTrimmedFile(thermal.filePath(z + QStringLiteral("/temp"))).toDouble() / 1000.0;
                if (t > cpuC)
                    cpuC = t;
            } else if (type == QLatin1String("battery")) {
                batC = readTrimmedFile(thermal.filePath(z + QStringLiteral("/temp"))).toDouble() / 1000.0;
            } else if (type == QLatin1String("quiet_therm") || (type == QLatin1String("skin-therm") && skinC == 0.0)) {
                skinC = readTrimmedFile(thermal.filePath(z + QStringLiteral("/temp"))).toDouble() / 1000.0;
            }
        }

        qint64 zramUsedMb = 0, zramTotalMb = 0;
        const QString mmStat = readTrimmedFile(QStringLiteral("/sys/block/zram0/mm_stat"));
        if (!mmStat.isEmpty()) {
            const QStringList parts = mmStat.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
            if (!parts.isEmpty())
                zramUsedMb = parts.at(0).toLongLong() / (1024 * 1024);
        }
        const qint64 diskSz = readTrimmedFile(QStringLiteral("/sys/block/zram0/disksize")).toLongLong();
        if (diskSz > 0)
            zramTotalMb = diskSz / (1024 * 1024);

        const QStorageInfo dataStore(QStringLiteral("/userdata"));
        const QStorageInfo rootStore(QStringLiteral("/"));
        const QStorageInfo &store = dataStore.isValid() && dataStore.bytesTotal() > 0 ? dataStore : rootStore;
        const double freeGb = store.bytesAvailable() / (1024.0 * 1024.0 * 1024.0);
        const double totalGb = store.bytesTotal() / (1024.0 * 1024.0 * 1024.0);

        QString tz = readTrimmedFile(QStringLiteral("/etc/timezone"));
        if (tz.isEmpty())
            tz = QString::fromUtf8(QTimeZone::systemTimeZoneId());

        QVariantMap sysInfo{
            {QStringLiteral("cpuTemp"), QString::number(cpuC, 'f', 1)},
            {QStringLiteral("batTemp"), QString::number(batC, 'f', 1)},
            {QStringLiteral("skinTemp"), QString::number(skinC, 'f', 1)},
            {QStringLiteral("zramUsedMb"), zramUsedMb},
            {QStringLiteral("zramTotalMb"), zramTotalMb},
            {QStringLiteral("diskFreeGb"), QString::number(freeGb, 'f', 1)},
            {QStringLiteral("diskTotalGb"), QString::number(totalGb, 'f', 1)},
            {QStringLiteral("timezone"), tz},
            {QStringLiteral("ip"), readLocalIp()},
            {QStringLiteral("kernel"), QSysInfo::kernelVersion()},
        };

        QVariantList services{
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("tg-bot")},
                {QStringLiteral("name"), QStringLiteral("Telegram-бот")},
                {QStringLiteral("desc"), QStringLiteral("Удалённое управление планшетом, ПК и ТВ")},
                {QStringLiteral("active"), queryServiceActive(QStringLiteral("pipa-tg-bot.service"), true)},
                {QStringLiteral("controllable"), true},
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("camera")},
                {QStringLiteral("name"), QStringLiteral("Служба камер")},
                {QStringLiteral("desc"), QStringLiteral("Доступ к задней (13 МП) и фронтальной (8 МП) камерам")},
                {QStringLiteral("active"), queryServiceActive(QStringLiteral("cameraservice-trust-stored.service"), true)},
                {QStringLiteral("controllable"), true},
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("waydroid")},
                {QStringLiteral("name"), QStringLiteral("Waydroid (Android)")},
                {QStringLiteral("desc"), QStringLiteral("Контейнер Android-приложений (автостоп через 10 мин простоя)")},
                {QStringLiteral("active"), queryServiceActive(QStringLiteral("waydroid-container.service"), false)},
                {QStringLiteral("controllable"), true},
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("desktop-commander")},
                {QStringLiteral("name"), QStringLiteral("Desktop Commander")},
                {QStringLiteral("desc"), QStringLiteral("Внешний удалённый доступ (выключен по умолчанию)")},
                {QStringLiteral("active"), queryServiceActive(QStringLiteral("desktop-commander.service"), true)},
                {QStringLiteral("controllable"), true},
            },
            QVariantMap{
                {QStringLiteral("id"), QStringLiteral("ssh")},
                {QStringLiteral("name"), QStringLiteral("SSH-сервер")},
                {QStringLiteral("desc"), QStringLiteral("Удалённый вход с ПК по Wi-Fi")},
                {QStringLiteral("active"), queryServiceActive(QStringLiteral("ssh.service"), false)},
                {QStringLiteral("controllable"), false},
            },
        };

        if (!guard || !QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, sysInfo = std::move(sysInfo), services = std::move(services)]() mutable {
            if (!guard)
                return;
            if (guard->m_powerProfile.isEmpty())
                guard->m_powerProfile = QStringLiteral("balanced");
            guard->m_sysInfo = std::move(sysInfo);
            guard->m_services = std::move(services);
            guard->m_sysRefreshing = false;
            emit guard->systemChanged();
            if (guard->m_sysRefreshQueued) {
                guard->m_sysRefreshQueued = false;
                guard->refreshSystemInfo();
            }
        }, Qt::QueuedConnection);
    });
}

void SystemTools::runSystemCommand(const QString &program, const QStringList &arguments,
                                   const QString &okMsg, const QString &errMsg)
{
    if (m_sysBusy)
        return;
    m_sysBusy = true;
    m_systemStatus = QStringLiteral("Выполняю…");
    emit systemChanged();

    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    proc->setStandardOutputFile(QProcess::nullDevice());
    proc->setStandardErrorFile(QProcess::nullDevice());
    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    QPointer<SystemTools> self(this);
    auto finish = [self, timer, done](const QString &msg, bool refresh) {
        if (*done)
            return;
        *done = true;
        timer->stop();
        if (!self)
            return;
        self->m_sysBusy = false;
        self->m_systemStatus = msg;
        if (refresh)
            self->refreshSystemInfo();
        else
            emit self->systemChanged();
    };
    // Never deleteLater() while QProcess is still running (setuid-root sudo returns EPERM on kill(),
    // which would make ~QProcess() freeze the Wayland compositor for 30 s in waitForFinished).
    connect(timer, &QTimer::timeout, proc, [proc, finish] {
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->setParent(nullptr);
        } else {
            proc->deleteLater();
        }
        finish(QStringLiteral("Превышено время ожидания команды"), true);
    });
    connect(proc, &QProcess::finished, proc, [proc, okMsg, errMsg, finish](int code, QProcess::ExitStatus st) {
        proc->deleteLater();
        finish((st == QProcess::NormalExit && code == 0) ? okMsg : errMsg, true);
    });
    connect(proc, &QProcess::errorOccurred, proc, [proc, errMsg, finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart) {
            proc->deleteLater();
            finish(errMsg, false);
        }
    });
    timer->start(20000);
    proc->start(program, arguments);
}

void SystemTools::setPowerProfile(const QString &profile)
{
    QString norm = profile.trimmed().toLower();
    if (norm == QLatin1String("powersave"))
        norm = QStringLiteral("eco");
    else if (norm == QLatin1String("schedutil"))
        norm = QStringLiteral("balanced");
    static const QStringList allowed = {
        QStringLiteral("eco"),
        QStringLiteral("balanced"),
        QStringLiteral("performance"),
    };
    if (!allowed.contains(norm))
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                      QStringLiteral("/org/naomi/Phone/Perf"),
                                                      QStringLiteral("org.naomi.Phone.Perf"),
                                                      QStringLiteral("SetProfile"));
    msg << norm;
    QDBusConnection::systemBus().asyncCall(msg);

    // Заодно переключаем целевую частоту экрана через DisplayStats, чтобы m_baseRefreshHz был синхронизирован:
    // Эконом 60 Гц, Баланс 120 Гц, Максимум 144 Гц
    const int targetHz = norm == QLatin1String("eco") ? 60
                       : norm == QLatin1String("performance") ? 144 : 120;
    if (m_refreshHandler)
        m_refreshHandler(targetHz);
    else if (auto fn = reinterpret_cast<NaomiSetRefreshFn>(QGuiApplication::platformFunction(kNaomiSetRefresh)))
        fn(targetHz);

    m_powerProfile = norm;
    m_systemStatus = norm == QLatin1String("eco")
        ? QStringLiteral("Профиль: Эконом (60 Гц, CPU/GPU бережно)")
        : norm == QLatin1String("performance")
            ? QStringLiteral("Профиль: Максимум (144 Гц, 3.19 ГГц)")
            : QStringLiteral("Профиль: Баланс (120→30 Гц, холодный простой)");
    emit systemChanged();
}

void SystemTools::setStayAwake(bool on)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                      QStringLiteral("/org/naomi/Phone/Perf"),
                                                      QStringLiteral("org.naomi.Phone.Perf"),
                                                      QStringLiteral("SetStayAwake"));
    msg << on;
    QDBusConnection::systemBus().asyncCall(msg);
    m_systemStatus = on ? QStringLiteral("Режим сервера: сеть и бот не засыпают")
                        : QStringLiteral("Обычный режим: энергосбережение при выключенном экране");
    emit systemChanged();
}

void SystemTools::setDeepSuspend(bool on)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(QStringLiteral("org.naomi.Phone"),
                                                      QStringLiteral("/org/naomi/Phone/Perf"),
                                                      QStringLiteral("org.naomi.Phone.Perf"),
                                                      QStringLiteral("SetDeepSuspend"));
    msg << on;
    QDBusConnection::systemBus().asyncCall(msg);
    m_systemStatus = on ? QStringLiteral("Глубокий сон (deep): включён от батареи")
                        : QStringLiteral("Глубокий сон (deep): выключен");
    emit systemChanged();
}

void SystemTools::toggleService(const QString &id, bool enable)
{
    struct SvcDef { const char *id; const char *unit; bool user; const char *label; };
    static const SvcDef table[] = {
        {"tg-bot", "pipa-tg-bot.service", true, "Telegram-бот"},
        {"camera", "cameraservice-trust-stored.service", true, "Служба камер"},
        {"waydroid", "waydroid-container.service", false, "Waydroid"},
        {"desktop-commander", "desktop-commander.service", true, "Desktop Commander"},
    };
    for (const auto &s : table) {
        if (id != QLatin1String(s.id))
            continue;
        const QString action = enable ? QStringLiteral("start") : QStringLiteral("stop");
        const QString okMsg = QStringLiteral("%1: %2").arg(QString::fromUtf8(s.label),
                                                           enable ? QStringLiteral("запущено") : QStringLiteral("остановлено"));
        const QString errMsg = QStringLiteral("Ошибка управления: %1").arg(QString::fromUtf8(s.label));
        if (s.user) {
            runSystemCommand(QStringLiteral("systemctl"), {QStringLiteral("--user"), action, QLatin1String(s.unit)}, okMsg, errMsg);
        } else {
            runSystemCommand(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), QStringLiteral("systemctl"), action, QLatin1String(s.unit)}, okMsg, errMsg);
        }
        return;
    }
}

void SystemTools::cleanJournal()
{
    runSystemCommand(QStringLiteral("/usr/bin/sudo"),
                     {QStringLiteral("-n"), QStringLiteral("journalctl"), QStringLiteral("--vacuum-size=20M")},
                     QStringLiteral("Журнал системы очищен (лимит 20 МБ)"),
                     QStringLiteral("Не удалось очистить журнал"));
}

void SystemTools::setTimezone(const QString &tz)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_/+.-]{2,64}$"));
    if (!re.match(tz).hasMatch() || tz.contains(QLatin1String("..")))
        return;
    runSystemCommand(QStringLiteral("/usr/bin/sudo"),
                     {QStringLiteral("-n"), QStringLiteral("timedatectl"), QStringLiteral("set-timezone"), tz},
                     QStringLiteral("Часовой пояс: %1").arg(tz),
                     QStringLiteral("Не удалось сменить часовой пояс"));
}

void SystemTools::syncTime()
{
    runSystemCommand(QStringLiteral("/usr/bin/sudo"),
                     {QStringLiteral("-n"), QStringLiteral("systemctl"), QStringLiteral("restart"), QStringLiteral("systemd-timesyncd.service")},
                     QStringLiteral("Время синхронизировано по NTP"),
                     QStringLiteral("Не удалось синхронизировать время"));
}

void SystemTools::refreshLinuxApps(bool force)
{
    if (m_linuxAppsRefreshing) {
        if (force)
            m_linuxAppsQueued = true;
        return;
    }
    const QStringList dirs = {
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications"),
        QStringLiteral("/usr/local/share/applications"),
        QStringLiteral("/usr/share/applications"),
    };
    // Lightweight directory mtime stamp check (zero disk parse when nothing changed)
    QString stamp;
    for (const QString &d : dirs) {
        const QFileInfo fi(d);
        stamp += fi.exists() ? QString::number(fi.lastModified().toMSecsSinceEpoch()) : QStringLiteral("0");
        stamp += u':';
    }
    if (!force && !m_linuxApps.isEmpty() && stamp == m_linuxAppsStamp)
        return;

    m_linuxAppsRefreshing = true;
    QPointer<SystemTools> guard(this);
    QThreadPool::globalInstance()->start([guard, dirs, stamp] {
        QSet<QString> seenIds;
        QVariantList apps;
        for (const QString &dirPath : dirs) {
            const QDir dir(dirPath);
            if (!dir.exists())
                continue;
            for (const QString &file : dir.entryList({QStringLiteral("*.desktop")}, QDir::Files)) {
                if (file.startsWith(QLatin1String("waydroid.")) || file.contains(QLatin1String(".ubports_"))
                    || file.startsWith(QLatin1String("org.popkaphone.")) || file.startsWith(QLatin1String("userapp-Telegram"))
                    || file == QLatin1String("Waydroid.desktop")
                    || file == QLatin1String("naomi-camera.desktop")
                    || file == QLatin1String("naomi-telegram.desktop")
                    || file == QLatin1String("streamtube.desktop")
                    || file == QLatin1String("morph-browser.desktop")
                    || file.startsWith(QLatin1String("lomiri"))
                    || file.startsWith(QLatin1String("qtmir-"))
                    || file.endsWith(QLatin1String(".qtmir.desktop"))
                    || file == QLatin1String("trust-prompt.desktop")
                    || file == QLatin1String("ciborium.desktop")
                    || file.startsWith(QLatin1String("gcr-"))
                    || file.startsWith(QLatin1String("ktelnetservice"))
                    || file.startsWith(QLatin1String("snap-"))
                    || file.startsWith(QLatin1String("io.snapcraft."))
                    || file == QLatin1String("org.freedesktop.Xwayland.desktop")
                    || file.startsWith(QLatin1String("org.gnome."))
                    || file.startsWith(QLatin1String("org.kde."))
                    || file.startsWith(QLatin1String("python3."))
                    || file == QLatin1String("lstopo.desktop"))
                    continue;
                const QString id = file.left(file.size() - 8);
                if (seenIds.contains(id))
                    continue;
                QFile f(dir.filePath(file));
                if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
                    continue;
                QString type, name, nameRu, execLine, tryExec, icon;
                bool noDisplay = false, hidden = false, terminal = false, inEntry = false;
                for (const QByteArray &raw : f.readAll().split('\n')) {
                    const QString line = QString::fromUtf8(raw).trimmed();
                    if (line.startsWith(u'[')) {
                        inEntry = line == QLatin1String("[Desktop Entry]");
                        continue;
                    }
                    if (!inEntry || line.isEmpty() || line.startsWith(u'#'))
                        continue;
                    if (line.startsWith(QLatin1String("Type=")))
                        type = line.mid(5);
                    else if (line.startsWith(QLatin1String("Name[ru]=")))
                        nameRu = line.mid(9);
                    else if (line.startsWith(QLatin1String("Name=")))
                        name = line.mid(5);
                    else if (line.startsWith(QLatin1String("Exec=")))
                        execLine = line.mid(5);
                    else if (line.startsWith(QLatin1String("TryExec=")))
                        tryExec = line.mid(8);
                    else if (line.startsWith(QLatin1String("Icon=")))
                        icon = line.mid(5);
                    else if (line == QLatin1String("NoDisplay=true"))
                        noDisplay = true;
                    else if (line == QLatin1String("Hidden=true"))
                        hidden = true;
                    else if (line == QLatin1String("Terminal=true"))
                        terminal = true;
                }
                if (type != QLatin1String("Application") || noDisplay || hidden || execLine.isEmpty())
                    continue;
                if (!tryExec.isEmpty()) {
                    const QString resolvedTry = tryExec.startsWith(u'/') ? tryExec : QStandardPaths::findExecutable(tryExec);
                    if (resolvedTry.isEmpty() || !executable(resolvedTry))
                        continue;
                }
                const QStringList parts = parseExecCommand(execLine);
                if (parts.isEmpty())
                    continue;
                const QString prog = parts.constFirst();
                const QString resolvedProg = prog.startsWith(u'/') ? prog : QStandardPaths::findExecutable(prog);
                if (resolvedProg.isEmpty() || !executable(resolvedProg))
                    continue;
                const QString displayName = !nameRu.isEmpty() ? nameRu : name;
                if (displayName.isEmpty())
                    continue;
                QString resolvedIcon = resolveDesktopIcon(icon);
                if (terminal && !resolvedIcon.endsWith(QLatin1String(".svg"), Qt::CaseInsensitive))
                    resolvedIcon.clear();
                seenIds.insert(id);
                apps.append(QVariantMap{
                    {QStringLiteral("id"), id},
                    {QStringLiteral("name"), displayName},
                    {QStringLiteral("program"), resolvedProg},
                    {QStringLiteral("args"), parts.mid(1)},
                    {QStringLiteral("icon"), resolvedIcon},
                    {QStringLiteral("terminal"), terminal},
                    {QStringLiteral("label"), terminal ? QStringLiteral("CLI") : QStringLiteral("LINUX")},
                });
            }
        }
        QCollator collator(QLocale(QStringLiteral("ru_RU")));
        collator.setCaseSensitivity(Qt::CaseInsensitive);
        std::sort(apps.begin(), apps.end(), [&collator](const QVariant &a, const QVariant &b) {
            return collator.compare(a.toMap().value(QStringLiteral("name")).toString(),
                                    b.toMap().value(QStringLiteral("name")).toString()) < 0;
        });
        if (!guard || !QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, apps = std::move(apps), stamp]() mutable {
            if (!guard)
                return;
            guard->m_linuxAppsRefreshing = false;
            guard->m_linuxAppsStamp = stamp;
            if (apps != guard->m_linuxApps) {
                guard->m_linuxApps = std::move(apps);
                emit guard->linuxAppsChanged();
            }
            if (guard->m_linuxAppsQueued) {
                guard->m_linuxAppsQueued = false;
                guard->refreshLinuxApps(true);
            }
        }, Qt::QueuedConnection);
    });
}

QString SystemTools::resolveStreamTubeBin() const
{
    const QStringList candidates = {
        QDir::homePath() + QStringLiteral("/.local/bin/streamtube"),
        QStringLiteral("/usr/local/bin/streamtube"),
        QStringLiteral("/usr/local/lib/naomi/naomi-streamtube"),
    };
    for (const QString &path : candidates) {
        if (executable(path))
            return path;
    }
    return QStandardPaths::findExecutable(QStringLiteral("streamtube"));
}

void SystemTools::clearOcrResult()
{
    if (m_ocrResult.isEmpty() && m_ocrError.isEmpty())
        return;
    m_ocrResult.clear();
    m_ocrError.clear();
    emit ocrChanged();
}

void SystemTools::runScreenOcr(const QString &imagePath)
{
    if (m_ocrBusy || imagePath.isEmpty() || !QFile::exists(imagePath))
        return;
    m_ocrBusy = true;
    m_ocrResult.clear();
    m_ocrError.clear();
    emit ocrChanged();

    // On-demand offline OCR (0 resident RAM): prefers /usr/local/bin/pipa-ocr (RapidOCR ONNX),
    // falls back to tesseract (rus+eng) if installed.
    QPointer<SystemTools> guard(this);
    QThreadPool::globalInstance()->start([guard, imagePath] {
        QString text;
        QString err;
        const QString rapidBin = QStringLiteral("/usr/local/bin/pipa-ocr");
        const QString tessBin = QStandardPaths::findExecutable(QStringLiteral("tesseract"));
        if (executable(rapidBin)) {
            QProcess p;
            p.start(rapidBin, {imagePath});
            if (p.waitForFinished(15000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
                text = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            else
                err = QStringLiteral("Ошибка OCR (pipa-ocr)");
        } else if (!tessBin.isEmpty()) {
            QProcess p;
            p.start(tessBin, {imagePath, QStringLiteral("stdout"), QStringLiteral("-l"), QStringLiteral("rus+eng")});
            if (p.waitForFinished(15000) && p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0)
                text = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
            else
                err = QStringLiteral("Ошибка OCR (tesseract)");
        } else {
            err = QStringLiteral("Установите pipa-ocr или tesseract-ocr (0 МБ в фоне)");
        }
        if (err.isEmpty() && text.isEmpty())
            err = QStringLiteral("Текст на выбранной области не найден");
        // Удаляем временный файл захвата OCR после распознавания, не засоряя /tmp и галерею
        if (imagePath.startsWith(QStringLiteral("/tmp/naomi-ocr")))
            QFile::remove(imagePath);
        if (!guard || !QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, text, err] {
            if (!guard)
                return;
            guard->m_ocrBusy = false;
            guard->m_ocrResult = text;
            guard->m_ocrError = err;
            if (!text.isEmpty())
                guard->copyClipboard(text);
            emit guard->ocrChanged();
        }, Qt::QueuedConnection);
    });
}

void SystemTools::launchLocalSend()
{
    if (m_localSendBin.isEmpty())
        return;
    // Чистим композиторные переменные EGL_PLATFORM=hwcomposer/eglfs и выставляем Wayland-окружение
    // (fallback на случай прямого вызова; из QML предпочтителен запуск через AppLauncher).
    QProcess p;
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    env.remove(QStringLiteral("EGL_PLATFORM"));
    env.remove(QStringLiteral("QT_QPA_EGLFS_INTEGRATION"));
    env.remove(QStringLiteral("QT_QPA_EGLFS_WIDTH"));
    env.remove(QStringLiteral("QT_QPA_EGLFS_HEIGHT"));
    env.insert(QStringLiteral("WAYLAND_DISPLAY"), QStringLiteral("wayland-naomi"));
    env.insert(QStringLiteral("QT_QPA_PLATFORM"), QStringLiteral("wayland"));
    env.insert(QStringLiteral("GDK_BACKEND"), QStringLiteral("wayland"));
    p.setProcessEnvironment(env);
    p.setProgram(m_localSendBin);
    p.setArguments({});
    p.startDetached();
}

void SystemTools::refreshVpn()
{
    if (!m_vpnAvailable || busy())
        return;
    m_vpnError.clear();
    run(Operation::List, kVpn, {QStringLiteral("list")});
}

void SystemTools::setVpn(const QString &profile)
{
    if (!m_vpnAvailable || busy() || (!profile.isEmpty() && !m_profiles.contains(profile)))
        return;
    m_vpnError.clear();
    const QStringList args = profile.isEmpty() ? QStringList{"-n", kVpn, "off"} : QStringList{"-n", kVpn, "on", profile};
    run(Operation::VpnChange, QStringLiteral("/usr/bin/sudo"), args);
}

void SystemTools::bootAndroid()
{
    if (!m_androidAvailable || busy())
        return;
    m_androidError.clear();
    m_operation = Operation::Reboot;
    emit changed();
    const auto call = QDBusMessage::createMethodCall("org.naomi.Phone", "/org/naomi/Phone/System",
                                                      "org.naomi.Phone.System", "RebootOneUi");
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::systemBus().asyncCall(call, 60000), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusError error = watcher->error();
        if (!error.isValid())
            return;   // перезагрузка принята, подтверждение остаётся закрытым для повторного ввода

        m_androidError = error.type() == QDBusError::NoReply
            ? QStringLiteral("Служба перезагрузки не ответила. Смена слота ещё может выполняться.")
            : QStringLiteral("Не удалось перезагрузиться в One UI.");
        const QString detail = error.message().simplified();
        if (!detail.isEmpty()) {
            m_androidError += u'\n' + detail.left(kDialogDetailLimit);
            if (detail.size() > kDialogDetailLimit)
                m_androidError += u'…';
        }
        qCWarning(lcSystemTools, "переход в One UI: %s", qPrintable(detail.left(4096)));
        m_operation = Operation::Idle;
        emit changed();
    });
}

void SystemTools::run(Operation op, const QString &program, const QStringList &arguments)
{
    m_operation = op;
    const quint64 gen = ++m_opGen;
    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    proc->setStandardErrorFile(QProcess::nullDevice());
    m_activeProcess = proc;
    QPointer<SystemTools> self(this);
    connect(proc, &QProcess::finished, proc, [self, proc, gen](int code, QProcess::ExitStatus status) {
        proc->deleteLater();
        if (self)
            self->complete(proc, gen, status == QProcess::NormalExit && code == 0);
    });
    connect(proc, &QProcess::errorOccurred, proc, [self, proc, gen](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            proc->deleteLater();
            if (self)
                self->complete(proc, gen, false);
        }
    });
    emit changed();
    m_timeout.start(kTimeoutMs);
    proc->start(program, arguments);
}

void SystemTools::onVpnTimeout()
{
    if (m_operation == Operation::Idle || m_operation == Operation::Reboot)
        return;
    ++m_opGen;
    if (QProcess *proc = m_activeProcess.data()) {
        m_activeProcess = nullptr;
        if (proc->state() != QProcess::NotRunning) {
            proc->kill();
            proc->setParent(nullptr);
        } else {
            proc->deleteLater();
        }
    }
    m_vpnError = QStringLiteral("Превышено время ожидания VPN");
    m_operation = Operation::Idle;
    emit changed();
}

void SystemTools::complete(QProcess *proc, quint64 gen, bool ok)
{
    if (gen != m_opGen)
        return;
    m_timeout.stop();
    if (m_activeProcess == proc)
        m_activeProcess = nullptr;
    const QString output = proc ? QString::fromUtf8(proc->readAllStandardOutput()).trimmed() : QString();
    if (m_operation == Operation::List) {
        // vpn list: одно имя в строке, допускаем отступ и маркер списка.
        static const QRegularExpression name(QStringLiteral(R"(^\s*(?:[-*]\s+)?([a-zA-Z0-9][a-zA-Z0-9_.-]{0,63})\s*$)"));
        m_profiles.clear();
        if (ok) {
            for (const QString &line : output.split(u'\n')) {
                const auto match = name.match(line);
                if (match.hasMatch())
                    m_profiles.append(match.captured(1));
            }
            m_profiles.removeDuplicates();
        } else {
            m_vpnError = QStringLiteral("Не удалось получить список VPN");
        }
        run(Operation::Status, kVpn, {QStringLiteral("status")});
        return;
    }
    if (m_operation == Operation::VpnChange) {
        if (!ok)
            m_vpnError = QStringLiteral("Не удалось переключить VPN. Проверьте права sudo и выбранный профиль.");
        run(Operation::Status, kVpn, {QStringLiteral("status")});
        return;
    }
    if (m_operation == Operation::Status) {
        m_status = output.left(2048);
        m_activeProfile.clear();
        if (isVpnStatusActive(m_status)) {
            static const QRegularExpression profRe(
                QStringLiteral(R"((?:Profile|Профиль)\s*:\s*([A-Za-z0-9_.-]+))"),
                QRegularExpression::CaseInsensitiveOption);
            const auto m = profRe.match(m_status);
            if (m.hasMatch()) {
                m_activeProfile = m.captured(1);
            } else {
                for (const QString &p : std::as_const(m_profiles)) {
                    const QRegularExpression wordRe(
                        QStringLiteral(R"((?:^|[^A-Za-z0-9_.-])%1(?:$|[^A-Za-z0-9_.-]))")
                            .arg(QRegularExpression::escape(p)));
                    if (wordRe.match(m_status).hasMatch()) {
                        m_activeProfile = p;
                        break;
                    }
                }
            }
        }
        if (m_status.isEmpty() && !ok && m_vpnError.isEmpty())
            m_vpnError = QStringLiteral("Не удалось проверить состояние VPN");
    }
    m_operation = Operation::Idle;
    emit changed();
}
