#include "tablet_status_bridge.h"

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusVariant>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QProcess>
#include <QRegularExpression>
#include <QTimer>

#include <memory>

Q_LOGGING_CATEGORY(lcTabletBridge, "naomi.tablet.bridge")

namespace {

class FreedesktopNotificationsAdaptor : public QDBusAbstractAdaptor {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Notifications")
public:
    explicit FreedesktopNotificationsAdaptor(naomi::compositor::TabletStatusBridge *owner)
        : QDBusAbstractAdaptor(owner)
        , m_owner(owner)
    {
    }

public slots:
    QStringList GetCapabilities() const
    {
        return {QStringLiteral("body"), QStringLiteral("persistence")};
    }

    QString GetServerInformation(QString &vendor, QString &version, QString &specVersion) const
    {
        vendor = QStringLiteral("PopkaPhone");
        version = QStringLiteral("1.0");
        specVersion = QStringLiteral("1.2");
        return QStringLiteral("Priliv Shell");
    }

    uint Notify(const QString &appName, uint replacesId, const QString &appIcon,
                const QString &summary, const QString &body, const QStringList &actions,
                const QVariantMap &hints, int expireTimeout)
    {
        Q_UNUSED(appIcon);
        Q_UNUSED(actions);
        Q_UNUSED(expireTimeout);
        int urgency = 1;
        if (hints.contains(QStringLiteral("urgency")))
            urgency = hints.value(QStringLiteral("urgency")).toInt();
        return m_owner->handleDbusNotify(appName, replacesId, summary, body, urgency);
    }

    void CloseNotification(uint id)
    {
        m_owner->handleDbusClose(id);
    }

signals:
    void NotificationClosed(uint id, uint reason);
    void ActionInvoked(uint id, const QString &actionKey);

private:
    naomi::compositor::TabletStatusBridge *m_owner;
};

} // namespace

namespace naomi::compositor {

namespace {

const QString kMprisPath = QStringLiteral("/org/mpris/MediaPlayer2");
const QString kMprisPlayerIface = QStringLiteral("org.mpris.MediaPlayer2.Player");
const QString kDbusPropsIface = QStringLiteral("org.freedesktop.DBus.Properties");
const QString kPipaModeBin = QStringLiteral("/usr/local/bin/pipa-mode");
const QString kPipaModeConfig = QStringLiteral("/userdata/pipa-mode/config.json");
const QString kTgProxyUnit = QStringLiteral("pipa-tg-proxy.service");
constexpr int kMaxNotificationHistory = 40;

bool isExecutableFile(const QString &path)
{
    const QFileInfo fi(path);
    return fi.isFile() && fi.isExecutable();
}

QVariantMap unwrapDbusMap(const QVariant &v)
{
    if (v.canConvert<QVariantMap>())
        return v.toMap();
    if (v.userType() == qMetaTypeId<QDBusArgument>()) {
        QVariantMap map;
        const auto arg = v.value<QDBusArgument>();
        arg.beginMap();
        while (!arg.atEnd()) {
            QString key;
            QVariant val;
            arg.beginMapEntry();
            arg >> key >> val;
            arg.endMapEntry();
            if (val.userType() == qMetaTypeId<QDBusVariant>())
                val = val.value<QDBusVariant>().variant();
            map.insert(key, val);
        }
        arg.endMap();
        return map;
    }
    return {};
}

} // namespace

TabletStatusBridge::TabletStatusBridge(QObject *parent)
    : QObject(parent)
    , m_settings(QStringLiteral("naomi"), QStringLiteral("shell"))
{
    m_dnd = m_settings.value(QStringLiteral("tablet/dnd"), false).toBool();
    m_modeAvailable = isExecutableFile(kPipaModeBin);

    m_bannerTimer.setSingleShot(true);
    m_bannerTimer.setInterval(4500);
    connect(&m_bannerTimer, &QTimer::timeout, this, &TabletStatusBridge::dismissBanner);

    m_mediaPoll.setInterval(3000);
    connect(&m_mediaPoll, &QTimer::timeout, this, &TabletStatusBridge::refreshMedia);
    m_mediaPoll.start();

    registerNotificationsDbus();
    refreshMedia();
    refreshMode();
    refreshTgProxy();
}

TabletStatusBridge::~TabletStatusBridge() = default;

void TabletStatusBridge::registerNotificationsDbus()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;
    new FreedesktopNotificationsAdaptor(this);
    if (bus.registerService(QStringLiteral("org.freedesktop.Notifications"))) {
        bus.registerObject(QStringLiteral("/org/freedesktop/Notifications"), this);
        qCInfo(lcTabletBridge, "registered org.freedesktop.Notifications on session bus");
    } else {
        qCInfo(lcTabletBridge, "org.freedesktop.Notifications already owned; running local notification center");
    }
}

void TabletStatusBridge::setActive(bool on)
{
    if (m_active == on)
        return;
    m_active = on;
    if (on) {
        m_mediaPoll.start();
        refreshMedia();
        refreshMode();
        refreshTgProxy();
    } else {
        m_mediaPoll.stop();
    }
}

// ---------- MPRIS Media Controller (100% async D-Bus) ----------

void TabletStatusBridge::refreshMedia()
{
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected())
        return;

    QDBusMessage msg = QDBusMessage::createMethodCall(
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("/org/freedesktop/DBus"),
        QStringLiteral("org.freedesktop.DBus"),
        QStringLiteral("ListNames"));

    auto *watcher = new QDBusPendingCallWatcher(bus.asyncCall(msg, 500), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
            return;

        const QStringList allNames = reply.arguments().constFirst().toStringList();
        QStringList players;
        for (const QString &name : allNames) {
            if (name.startsWith(QLatin1String("org.mpris.MediaPlayer2.")))
                players.append(name);
        }

        if (players.isEmpty()) {
            if (!m_mediaService.isEmpty()) {
                m_mediaService.clear();
                m_mediaPlaying = false;
                m_mediaTitle.clear();
                m_mediaArtist.clear();
                m_mediaPlayerName.clear();
                emit mediaChanged();
            }
            return;
        }

        if (!m_mediaService.isEmpty() && !players.contains(m_mediaService)) {
            m_mediaService.clear();
            m_mediaPlaying = false;
            m_mediaTitle.clear();
            m_mediaArtist.clear();
            m_mediaPlayerName.clear();
            emit mediaChanged();
        }

        // Prefer previously active player or first available player; query all to prefer Playing one.
        const QString target = players.contains(m_lastMediaService) ? m_lastMediaService : players.constFirst();
        queryMprisPlayer(target);
        for (const QString &p : players) {
            if (p != target)
                queryMprisPlayer(p);
        }
    });
}

void TabletStatusBridge::queryMprisPlayer(const QString &service)
{
    QDBusMessage msg = QDBusMessage::createMethodCall(service, kMprisPath, kDbusPropsIface, QStringLiteral("GetAll"));
    msg << kMprisPlayerIface;
    auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(msg, 400), this);
    connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, service] {
        watcher->deleteLater();
        const QDBusMessage reply = watcher->reply();
        if (reply.type() != QDBusMessage::ReplyMessage || reply.arguments().isEmpty())
            return;

        const QVariantMap props = unwrapDbusMap(reply.arguments().constFirst());
        const bool playing = props.value(QStringLiteral("PlaybackStatus")).toString() == QLatin1String("Playing");

        // Keep currently playing player prioritized over idle players.
        if (!playing && m_mediaPlaying && !m_mediaService.isEmpty() && m_mediaService != service)
            return;

        const QVariantMap meta = unwrapDbusMap(props.value(QStringLiteral("Metadata")));
        QString title = meta.value(QStringLiteral("xesam:title")).toString().trimmed();
        QString artist;
        const QVariant artistVar = meta.value(QStringLiteral("xesam:artist"));
        if (artistVar.canConvert<QStringList>())
            artist = artistVar.toStringList().join(QStringLiteral(", "));
        else
            artist = artistVar.toString();

        QString playerName = service.mid(QStringLiteral("org.mpris.MediaPlayer2.").size());
        const int dot = playerName.indexOf(u'.');
        if (dot > 0)
            playerName = playerName.left(dot);
        if (!playerName.isEmpty())
            playerName[0] = playerName[0].toUpper();

        if (title.isEmpty())
            title = playerName.isEmpty() ? QStringLiteral("Медиаплеер") : playerName;

        const bool changed = (m_mediaService != service || m_mediaPlaying != playing
                              || m_mediaTitle != title || m_mediaArtist != artist
                              || m_mediaPlayerName != playerName);
        m_mediaService = service;
        m_lastMediaService = service;
        m_mediaPlaying = playing;
        m_mediaTitle = title;
        m_mediaArtist = artist;
        m_mediaPlayerName = playerName;
        if (changed)
            emit mediaChanged();
    });
}

void TabletStatusBridge::sendMprisMethod(const QString &method)
{
    const QString target = !m_mediaService.isEmpty() ? m_mediaService : m_lastMediaService;
    if (target.isEmpty())
        return;
    QDBusMessage msg = QDBusMessage::createMethodCall(target, kMprisPath, kMprisPlayerIface, method);
    QDBusConnection::sessionBus().asyncCall(msg, 400);
    QTimer::singleShot(250, this, &TabletStatusBridge::refreshMedia);
}

void TabletStatusBridge::mediaPlayPause()
{
    sendMprisMethod(m_mediaPlaying ? QStringLiteral("Pause") : QStringLiteral("Play"));
}

void TabletStatusBridge::mediaNext()
{
    sendMprisMethod(QStringLiteral("Next"));
}

void TabletStatusBridge::mediaPrevious()
{
    sendMprisMethod(QStringLiteral("Previous"));
}

// ---------- pipa-mode Security Mode Adapter ----------

QString TabletStatusBridge::modeLabel() const
{
    if (!m_modeAvailable)
        return QStringLiteral("Недоступно");
    if (m_modeBusy)
        return QStringLiteral("Переключаю…");
    auto ru = [](const QString &m) {
        if (m == QLatin1String("home")) return QStringLiteral("Дома");
        if (m == QLatin1String("away")) return QStringLiteral("Вне дома");
        if (m == QLatin1String("auto")) return QStringLiteral("Авто");
        return QStringLiteral("Нет данных");
    };
    if (m_modeSelected == QLatin1String("auto") && !m_modeEffective.isEmpty())
        return QStringLiteral("Авто · %1").arg(ru(m_modeEffective));
    if (!m_modeSelected.isEmpty())
        return ru(m_modeSelected);
    if (!m_modeEffective.isEmpty())
        return ru(m_modeEffective);
    return QStringLiteral("Нет данных");
}

void TabletStatusBridge::parsePipaModeOutput(const QString &text)
{
    // Строгий разбор формата `Active: home (configured: auto) | SSID: ...` без ложных срабатываний на имя SSID.
    static const QRegularExpression activeCfgRe(
        QStringLiteral(R"(active\s*:\s*(home|away|auto)(?:\s*\(\s*configured\s*:\s*(home|away|auto)\s*\))?)"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression cfgOnlyRe(
        QStringLiteral(R"((?:configured|mode)\s*:\s*(home|away|auto))"),
        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression effOnlyRe(
        QStringLiteral(R"(effective\s*:\s*(home|away))"),
        QRegularExpression::CaseInsensitiveOption);

    const auto m = activeCfgRe.match(text);
    if (m.hasMatch()) {
        const QString act = m.captured(1).toLower();
        const QString cfg = m.captured(2).toLower();
        if (!cfg.isEmpty())
            m_modeSelected = cfg;
        else if (act == QLatin1String("auto") || act == QLatin1String("home") || act == QLatin1String("away"))
            m_modeSelected = act;
        if (act == QLatin1String("home") || act == QLatin1String("away"))
            m_modeEffective = act;
        return;
    }

    const auto mc = cfgOnlyRe.match(text);
    if (mc.hasMatch())
        m_modeSelected = mc.captured(1).toLower();
    const auto me = effOnlyRe.match(text);
    if (me.hasMatch())
        m_modeEffective = me.captured(1).toLower();
    else if (m_modeSelected == QLatin1String("home") || m_modeSelected == QLatin1String("away"))
        m_modeEffective = m_modeSelected;
}

void TabletStatusBridge::refreshMode()
{
    m_modeAvailable = isExecutableFile(kPipaModeBin);
    if (!m_modeAvailable) {
        emit modeChanged();
        return;
    }

    // Read local config JSON if readable for instant initial state.
    QFile cfg(kPipaModeConfig);
    if (cfg.open(QIODevice::ReadOnly)) {
        const QJsonObject obj = QJsonDocument::fromJson(cfg.readAll()).object();
        const QString sel = obj.value(QStringLiteral("mode")).toString().toLower();
        if (sel == QLatin1String("home") || sel == QLatin1String("away") || sel == QLatin1String("auto"))
            m_modeSelected = sel;
        const QString eff = obj.value(QStringLiteral("effective")).toString().toLower();
        if (eff == QLatin1String("home") || eff == QLatin1String("away"))
            m_modeEffective = eff;
    }

    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, timer, done](bool ok) {
        if (*done)
            return;
        *done = true;
        timer->stop();
        if (ok) {
            parsePipaModeOutput(QString::fromUtf8(proc->readAllStandardOutput()));
            m_modeError.clear();
        }
        proc->deleteLater();
        emit modeChanged();
    };
    connect(timer, &QTimer::timeout, this, [proc, finish] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
        finish(false);
    });
    connect(proc, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus st) {
        finish(st == QProcess::NormalExit && code == 0);
    });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            finish(false);
    });
    timer->start(10000);
    proc->start(kPipaModeBin, {QStringLiteral("status")});
}

void TabletStatusBridge::setSecurityMode(const QString &mode)
{
    if (!m_modeAvailable || m_modeBusy)
        return;
    const QString norm = mode.trimmed().toLower();
    if (norm != QLatin1String("home") && norm != QLatin1String("away") && norm != QLatin1String("auto"))
        return;

    m_modeBusy = true;
    m_modeError.clear();
    emit modeChanged();

    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, timer, done, norm](bool ok, const QString &errMsg) {
        if (*done)
            return;
        *done = true;
        timer->stop();
        const QString out = ok ? QString::fromUtf8(proc->readAllStandardOutput()) : QString();
        proc->deleteLater();
        m_modeBusy = false;
        if (ok) {
            m_modeSelected = norm;
            parsePipaModeOutput(out);
            refreshMode();
        } else {
            m_modeError = errMsg;
            emit modeChanged();
        }
    };
    connect(timer, &QTimer::timeout, this, [proc, finish] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
        finish(false, QStringLiteral("Таймаут pipa-mode"));
    });
    connect(proc, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus st) {
        finish(st == QProcess::NormalExit && code == 0, QStringLiteral("Нет прав для pipa-mode"));
    });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            finish(false, QStringLiteral("Не удалось запустить pipa-mode"));
    });
    timer->start(15000);
    proc->start(QStringLiteral("/usr/bin/sudo"), {QStringLiteral("-n"), kPipaModeBin, norm});
}

void TabletStatusBridge::cycleSecurityMode()
{
    if (m_modeSelected == QLatin1String("auto"))
        setSecurityMode(QStringLiteral("home"));
    else if (m_modeSelected == QLatin1String("home"))
        setSecurityMode(QStringLiteral("away"));
    else
        setSecurityMode(QStringLiteral("auto"));
}

// ---------- pipa-tg-proxy.service Adapter ----------

void TabletStatusBridge::refreshTgProxy()
{
    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, timer, done](bool ok) {
        if (*done)
            return;
        *done = true;
        timer->stop();
        if (ok) {
            const QStringList lines = QString::fromUtf8(proc->readAllStandardOutput()).trimmed().split(u'\n');
            QString loadState;
            QString activeState;
            for (const QString &line : lines) {
                if (line.startsWith(QLatin1String("LoadState=")))
                    loadState = line.mid(10).trimmed();
                else if (line.startsWith(QLatin1String("ActiveState=")))
                    activeState = line.mid(12).trimmed();
            }
            const bool avail = !loadState.isEmpty() && loadState != QLatin1String("not-found");
            const bool active = avail && (activeState == QLatin1String("active"));
            if (avail != m_tgProxyAvailable || active != m_tgProxyActive) {
                m_tgProxyAvailable = avail;
                m_tgProxyActive = active;
                emit tgProxyChanged();
            }
        }
        proc->deleteLater();
    };
    connect(timer, &QTimer::timeout, this, [proc, finish] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
        finish(false);
    });
    connect(proc, &QProcess::finished, this, [finish](int, QProcess::ExitStatus) { finish(true); });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            finish(false);
    });
    timer->start(10000);
    proc->start(QStringLiteral("systemctl"),
                {QStringLiteral("show"), QStringLiteral("-p"), QStringLiteral("LoadState"),
                 QStringLiteral("-p"), QStringLiteral("ActiveState"), kTgProxyUnit});
}

void TabletStatusBridge::toggleTgProxy()
{
    if (m_tgProxyBusy)
        return;
    m_tgProxyBusy = true;
    m_tgProxyError.clear();
    emit tgProxyChanged();

    const QString action = m_tgProxyActive ? QStringLiteral("stop") : QStringLiteral("start");
    auto *proc = new QProcess(this);
    proc->setStandardInputFile(QProcess::nullDevice());
    auto *timer = new QTimer(proc);
    timer->setSingleShot(true);
    auto done = std::make_shared<bool>(false);
    auto finish = [this, proc, timer, done](bool ok, const QString &errMsg, bool refresh) {
        if (*done)
            return;
        *done = true;
        timer->stop();
        proc->deleteLater();
        m_tgProxyBusy = false;
        if (!ok)
            m_tgProxyError = errMsg;
        if (refresh)
            refreshTgProxy();
        emit tgProxyChanged();
    };
    connect(timer, &QTimer::timeout, this, [proc, finish] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
        finish(false, QStringLiteral("Таймаут управления pipa-tg-proxy"), true);
    });
    connect(proc, &QProcess::finished, this, [finish](int code, QProcess::ExitStatus st) {
        finish(st == QProcess::NormalExit && code == 0, QStringLiteral("Нет прав sudo для pipa-tg-proxy"), true);
    });
    connect(proc, &QProcess::errorOccurred, this, [finish](QProcess::ProcessError err) {
        if (err == QProcess::FailedToStart)
            finish(false, QStringLiteral("systemctl недоступен"), false);
    });
    timer->start(15000);
    proc->start(QStringLiteral("/usr/bin/sudo"),
                {QStringLiteral("-n"), QStringLiteral("systemctl"), action, kTgProxyUnit});
}

// ---------- Notifications Service + Local System Events ----------

void TabletStatusBridge::setDnd(bool on)
{
    if (m_dnd == on)
        return;
    m_dnd = on;
    m_settings.setValue(QStringLiteral("tablet/dnd"), on);
    if (on)
        dismissBanner();
    emit dndChanged();
}

quint32 TabletStatusBridge::handleDbusNotify(const QString &appName, quint32 replacesId,
                                             const QString &summary, const QString &body, int urgency)
{
    return pushNotification(appName.isEmpty() ? QStringLiteral("Система") : appName,
                            summary, body, urgency, replacesId);
}

void TabletStatusBridge::handleDbusClose(quint32 id)
{
    dismissNotification(id);
}

quint32 TabletStatusBridge::pushNotification(const QString &appName, const QString &title,
                                             const QString &body, int urgency, quint32 replacesId)
{
    const quint32 id = (replacesId > 0) ? replacesId : m_nextNotifId++;
    const QDateTime now = QDateTime::currentDateTime();

    const QVariantMap item {
        {QStringLiteral("id"), id},
        {QStringLiteral("app"), appName.isEmpty() ? QStringLiteral("Система") : appName},
        {QStringLiteral("title"), title},
        {QStringLiteral("body"), body},
        {QStringLiteral("urgency"), urgency},
        {QStringLiteral("timestamp"), now.toMSecsSinceEpoch()},
        {QStringLiteral("timeText"), now.toString(QStringLiteral("HH:mm"))},
    };

    bool replaced = false;
    for (int i = 0; i < m_notifications.size(); ++i) {
        if (m_notifications[i].toMap().value(QStringLiteral("id")).toUInt() == id) {
            m_notifications[i] = item;
            replaced = true;
            break;
        }
    }
    if (!replaced) {
        m_notifications.prepend(item);
        while (m_notifications.size() > kMaxNotificationHistory)
            m_notifications.removeLast();
        ++m_unreadCount;
    }

    emit notificationsChanged();

    // Respect Do Not Disturb for pop-up banners while preserving notification history.
    if (!m_dnd || urgency >= 2) {
        m_banner = item;
        m_bannerVisible = true;
        m_bannerTimer.start();
        emit bannerChanged();
    }
    return id;
}

void TabletStatusBridge::dismissNotification(quint32 id)
{
    for (int i = 0; i < m_notifications.size(); ++i) {
        if (m_notifications[i].toMap().value(QStringLiteral("id")).toUInt() == id) {
            m_notifications.removeAt(i);
            m_unreadCount = std::max(0, std::min(m_unreadCount, int(m_notifications.size())));
            emit notificationsChanged();
            break;
        }
    }
    if (m_bannerVisible && m_banner.value(QStringLiteral("id")).toUInt() == id)
        dismissBanner();
}

void TabletStatusBridge::dismissApp(const QString &appName)
{
    bool removed = false;
    for (int i = m_notifications.size() - 1; i >= 0; --i) {
        if (m_notifications[i].toMap().value(QStringLiteral("app")).toString() == appName) {
            m_notifications.removeAt(i);
            removed = true;
        }
    }
    if (removed) {
        m_unreadCount = std::max(0, std::min(m_unreadCount, int(m_notifications.size())));
        emit notificationsChanged();
    }
}

void TabletStatusBridge::clearNotifications()
{
    if (m_notifications.isEmpty() && m_unreadCount == 0)
        return;
    m_notifications.clear();
    m_unreadCount = 0;
    dismissBanner();
    emit notificationsChanged();
}

void TabletStatusBridge::markAllRead()
{
    if (m_unreadCount == 0)
        return;
    m_unreadCount = 0;
    emit notificationsChanged();
}

void TabletStatusBridge::dismissBanner()
{
    m_bannerTimer.stop();
    if (!m_bannerVisible)
        return;
    m_bannerVisible = false;
    emit bannerChanged();
}

} // namespace naomi::compositor

#include "tablet_status_bridge.moc"
