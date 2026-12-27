#pragma once

#include <QObject>
#include <QSettings>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

// System bridge for the tablet UI:
// 1. MPRIS media session controller (async D-Bus queries to org.mpris.MediaPlayer2.*).
// 2. Security mode adapter for `/usr/local/bin/pipa-mode` (home / away / auto).
// 3. Telegram SOCKS5 proxy adapter for `pipa-tg-proxy.service`.
// 4. Desktop Notifications service (`org.freedesktop.Notifications`) + local system events
//    with history, grouping, unread counter, DND mode, and transient toast banners.
class TabletStatusBridge : public QObject {
    Q_OBJECT
    // MPRIS media player
    Q_PROPERTY(bool hasMedia READ hasMedia NOTIFY mediaChanged)
    Q_PROPERTY(bool mediaPlaying READ mediaPlaying NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaTitle READ mediaTitle NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtist READ mediaArtist NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaPlayerName READ mediaPlayerName NOTIFY mediaChanged)
    Q_PROPERTY(QString mediaArtUrl READ mediaArtUrl NOTIFY mediaChanged)
    Q_PROPERTY(qint64 mediaLengthUs READ mediaLengthUs NOTIFY mediaChanged)
    Q_PROPERTY(qint64 mediaPositionUs READ mediaPositionUs NOTIFY mediaChanged)

    // pipa-mode security mode
    Q_PROPERTY(bool modeAvailable READ modeAvailable NOTIFY modeChanged)
    Q_PROPERTY(QString modeSelected READ modeSelected NOTIFY modeChanged)   // home | away | auto
    Q_PROPERTY(QString modeEffective READ modeEffective NOTIFY modeChanged) // home | away
    Q_PROPERTY(QString modeLabel READ modeLabel NOTIFY modeChanged)
    Q_PROPERTY(bool modeBusy READ modeBusy NOTIFY modeChanged)
    Q_PROPERTY(QString modeError READ modeError NOTIFY modeChanged)

    // pipa-tg-proxy.service
    Q_PROPERTY(bool tgProxyAvailable READ tgProxyAvailable NOTIFY tgProxyChanged)
    Q_PROPERTY(bool tgProxyActive READ tgProxyActive NOTIFY tgProxyChanged)
    Q_PROPERTY(bool tgProxyBusy READ tgProxyBusy NOTIFY tgProxyChanged)
    Q_PROPERTY(QString tgProxyError READ tgProxyError NOTIFY tgProxyChanged)

    // Notifications + DND
    Q_PROPERTY(QVariantList notifications READ notifications NOTIFY notificationsChanged)
    Q_PROPERTY(int unreadCount READ unreadCount NOTIFY notificationsChanged)
    Q_PROPERTY(bool dnd READ dnd WRITE setDnd NOTIFY dndChanged)
    Q_PROPERTY(bool bannerVisible READ bannerVisible NOTIFY bannerChanged)
    Q_PROPERTY(QVariantMap bannerNotification READ bannerNotification NOTIFY bannerChanged)

public:
    explicit TabletStatusBridge(QObject *parent = nullptr);
    ~TabletStatusBridge() override;

    void setActive(bool on);

    // Media getters & controls
    bool hasMedia() const { return !m_mediaService.isEmpty(); }
    bool mediaPlaying() const { return m_mediaPlaying; }
    QString mediaTitle() const { return m_mediaTitle; }
    QString mediaArtist() const { return m_mediaArtist; }
    QString mediaPlayerName() const { return m_mediaPlayerName; }
    QString mediaArtUrl() const { return m_mediaArtUrl; }
    qint64 mediaLengthUs() const noexcept { return m_mediaLengthUs; }
    qint64 mediaPositionUs() const noexcept { return m_mediaPositionUs; }

    Q_INVOKABLE void refreshMedia();
    Q_INVOKABLE void mediaPlayPause();
    Q_INVOKABLE void mediaNext();
    Q_INVOKABLE void mediaPrevious();

    // pipa-mode getters & controls
    bool modeAvailable() const { return m_modeAvailable; }
    QString modeSelected() const { return m_modeSelected; }
    QString modeEffective() const { return m_modeEffective; }
    QString modeLabel() const;
    bool modeBusy() const { return m_modeBusy; }
    QString modeError() const { return m_modeError; }

    Q_INVOKABLE void refreshMode();
    Q_INVOKABLE void setSecurityMode(const QString &mode);
    Q_INVOKABLE void cycleSecurityMode();

    // pipa-tg-proxy getters & controls
    bool tgProxyAvailable() const { return m_tgProxyAvailable; }
    bool tgProxyActive() const { return m_tgProxyActive; }
    bool tgProxyBusy() const { return m_tgProxyBusy; }
    QString tgProxyError() const { return m_tgProxyError; }

    Q_INVOKABLE void refreshTgProxy();
    Q_INVOKABLE void toggleTgProxy();

    // Notifications getters & controls
    QVariantList notifications() const { return m_notifications; }
    int unreadCount() const { return m_unreadCount; }
    bool dnd() const { return m_dnd; }
    void setDnd(bool on);
    bool bannerVisible() const { return m_bannerVisible; }
    QVariantMap bannerNotification() const { return m_banner; }

    Q_INVOKABLE quint32 pushNotification(const QString &appName, const QString &title,
                                         const QString &body, int urgency = 1, quint32 replacesId = 0,
                                         const QString &appIcon = QString());
    Q_INVOKABLE void dismissNotification(quint32 id);
    Q_INVOKABLE void dismissApp(const QString &appName);
    Q_INVOKABLE void clearNotifications();
    Q_INVOKABLE void markAllRead();
    Q_INVOKABLE void dismissBanner();

    // Entry point for org.freedesktop.Notifications D-Bus adaptor.
    quint32 handleDbusNotify(const QString &appName, quint32 replacesId,
                             const QString &summary, const QString &body, int urgency,
                             const QString &appIcon = QString());
    void handleDbusClose(quint32 id);

signals:
    void mediaChanged();
    void modeChanged();
    void tgProxyChanged();
    void notificationsChanged();
    void dndChanged();
    void bannerChanged();

private:
    void queryMprisPlayer(const QString &service);
    void sendMprisMethod(const QString &method);
    void parsePipaModeOutput(const QString &text);
    void registerNotificationsDbus();

    bool m_active = true;
    QSettings m_settings;

    // MPRIS state
    QString m_mediaService;
    QString m_lastMediaService;
    bool m_mediaPlaying = false;
    QString m_mediaTitle;
    QString m_mediaArtist;
    QString m_mediaPlayerName;
    QString m_mediaArtUrl;
    qint64 m_mediaLengthUs = 0;
    qint64 m_mediaPositionUs = 0;
    QTimer m_mediaPoll;

    // pipa-mode state
    bool m_modeAvailable = false;
    QString m_modeSelected;
    QString m_modeEffective;
    bool m_modeBusy = false;
    QString m_modeError;

    // pipa-tg-proxy state
    bool m_tgProxyAvailable = false;
    bool m_tgProxyActive = false;
    bool m_tgProxyBusy = false;
    QString m_tgProxyError;

    // Notifications state
    QVariantList m_notifications;
    quint32 m_nextNotifId = 1;
    int m_unreadCount = 0;
    bool m_dnd = false;
    bool m_bannerVisible = false;
    QVariantMap m_banner;
    QTimer m_bannerTimer;
};

} // namespace naomi::compositor
