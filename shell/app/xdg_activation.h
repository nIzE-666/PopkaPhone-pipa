#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QString>

class QWaylandCompositor;
class QWaylandSurface;
struct wl_client;
struct wl_global;
struct wl_resource;

// Native Wayland xdg-activation-v1 (staging v1) server implementation for naomi-shell.
// Enables cross-app focus & link handoff (e.g., clicking a link in Telegram Desktop
// activates naomi-web cleanly on Priliv stage without requiring a Qt6 wrapper class).
class XdgActivationV1 : public QObject
{
    Q_OBJECT
public:
    explicit XdgActivationV1(QWaylandCompositor *compositor, QObject *parent = nullptr);
    ~XdgActivationV1() override;

    bool isInitialized() const noexcept { return m_global != nullptr; }
    QString issueToken(const QString &appId);

signals:
    void activationRequested(qint64 pid, const QString &appId, QWaylandSurface *surface);

private:
    struct TokenEntry {
        QString appId;
        qint64 createdMs = 0;
    };

    static void bindGlobal(wl_client *client, void *data, uint32_t version, uint32_t id);
    static void unbindResource(wl_resource *resource);
    static void handleDestroy(wl_client *client, wl_resource *resource);
    static void handleGetToken(wl_client *client, wl_resource *resource, uint32_t id);
    static void handleActivate(wl_client *client, wl_resource *resource, const char *token, wl_resource *surfaceRes);

    void teardownGlobal();
    void pruneTokens();

    QPointer<QWaylandCompositor> m_compositor;
    wl_global *m_global = nullptr;
    QList<wl_resource *> m_bindings;
    QHash<QString, TokenEntry> m_tokens;
};
