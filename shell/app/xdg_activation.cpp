#include "xdg_activation.h"

#include <QDateTime>
#include <QLoggingCategory>
#include <QPointer>
#include <QRandomGenerator>
#include <QWaylandCompositor>
#include <QWaylandSurface>

#include <wayland-server-core.h>
#include <wayland-server-protocol.h>

Q_LOGGING_CATEGORY(lcXdgActivation, "naomi.wayland.activation")

namespace {

constexpr qint64 kTokenTtlMs = 30000;
constexpr int kMaxTokens = 64;
constexpr uint32_t kTokenErrorAlreadyConstructed = 0;

struct TokenState {
    QPointer<XdgActivationV1> owner;
    QString appId;
    bool committed = false;
};

const wl_interface *kTokenTypes[] = {nullptr, &wl_seat_interface};
const wl_interface *kSurfaceOnlyTypes[] = {&wl_surface_interface};
const wl_interface *kStringOnlyTypes[] = {nullptr};
const wl_interface *kActivateTypes[] = {nullptr, &wl_surface_interface};

void tokenSetSerial(wl_client *, wl_resource *resource, uint32_t, wl_resource *)
{
    auto *st = static_cast<TokenState *>(wl_resource_get_user_data(resource));
    if (st && st->committed) {
        wl_resource_post_error(resource, kTokenErrorAlreadyConstructed, "token already committed");
    }
}

void tokenSetAppId(wl_client *, wl_resource *resource, const char *appId)
{
    auto *st = static_cast<TokenState *>(wl_resource_get_user_data(resource));
    if (!st)
        return;
    if (st->committed) {
        wl_resource_post_error(resource, kTokenErrorAlreadyConstructed, "token already committed");
        return;
    }
    if (appId)
        st->appId = QString::fromUtf8(appId).left(128);
}

void tokenSetSurface(wl_client *, wl_resource *resource, wl_resource *)
{
    auto *st = static_cast<TokenState *>(wl_resource_get_user_data(resource));
    if (st && st->committed) {
        wl_resource_post_error(resource, kTokenErrorAlreadyConstructed, "token already committed");
    }
}

void tokenCommit(wl_client *, wl_resource *resource);

void tokenDestroy(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

void tokenResourceDestroy(wl_resource *resource)
{
    delete static_cast<TokenState *>(wl_resource_get_user_data(resource));
}

struct XdgActivationTokenInterfaceImpl {
    void (*set_serial)(wl_client *client, wl_resource *resource, uint32_t serial, wl_resource *seat);
    void (*set_app_id)(wl_client *client, wl_resource *resource, const char *app_id);
    void (*set_surface)(wl_client *client, wl_resource *resource, wl_resource *surface);
    void (*commit)(wl_client *client, wl_resource *resource);
    void (*destroy)(wl_client *client, wl_resource *resource);
};

const XdgActivationTokenInterfaceImpl kTokenImpl = {
    &tokenSetSerial,
    &tokenSetAppId,
    &tokenSetSurface,
    &tokenCommit,
    &tokenDestroy,
};

const wl_message kTokenRequests[] = {
    {"set_serial", "uo", kTokenTypes},
    {"set_app_id", "s", kStringOnlyTypes},
    {"set_surface", "o", kSurfaceOnlyTypes},
    {"commit", "", kStringOnlyTypes},
    {"destroy", "", kStringOnlyTypes},
};

const wl_message kTokenEvents[] = {
    {"done", "s", kStringOnlyTypes},
};

const wl_interface kXdgActivationTokenV1Interface = {
    "xdg_activation_token_v1",
    1,
    5,
    kTokenRequests,
    1,
    kTokenEvents,
};

const wl_interface *kGetTokenTypes[] = {&kXdgActivationTokenV1Interface};

const wl_message kActivationRequests[] = {
    {"destroy", "", kStringOnlyTypes},
    {"get_activation_token", "n", kGetTokenTypes},
    {"activate", "so", kActivateTypes},
};

const wl_interface kXdgActivationV1Interface = {
    "xdg_activation_v1",
    1,
    3,
    kActivationRequests,
    0,
    nullptr,
};

struct XdgActivationInterfaceImpl {
    void (*destroy)(wl_client *client, wl_resource *resource);
    void (*get_activation_token)(wl_client *client, wl_resource *resource, uint32_t id);
    void (*activate)(wl_client *client, wl_resource *resource, const char *token, wl_resource *surface);
};

} // namespace

static QString generateHexToken()
{
    const quint64 a = QRandomGenerator::global()->generate64();
    const quint64 b = QRandomGenerator::global()->generate64();
    return QStringLiteral("%1%2")
        .arg(a, 16, 16, QLatin1Char('0'))
        .arg(b, 16, 16, QLatin1Char('0'));
}

namespace {

void tokenCommit(wl_client *, wl_resource *resource)
{
    auto *st = static_cast<TokenState *>(wl_resource_get_user_data(resource));
    if (!st)
        return;
    if (st->committed) {
        wl_resource_post_error(resource, kTokenErrorAlreadyConstructed, "token already committed");
        return;
    }
    if (!st->owner)
        return;
    st->committed = true;
    const QString token = st->owner->issueToken(st->appId);
    const QByteArray utf8 = token.toUtf8();
    wl_resource_post_event(resource, 0 /* done */, utf8.constData());
}

} // namespace

XdgActivationV1::XdgActivationV1(QWaylandCompositor *compositor, QObject *parent)
    : QObject(parent)
    , m_compositor(compositor)
{
    if (!m_compositor || !m_compositor->display())
        return;
    // Уничтожаем wl_global строго ДО wl_display_destroy() в ~QWaylandCompositor, исключая UAF/double-free.
    connect(m_compositor, &QObject::destroyed, this, [this] { teardownGlobal(); });
    m_global = wl_global_create(m_compositor->display(), &kXdgActivationV1Interface, 1, this, &XdgActivationV1::bindGlobal);
    if (m_global)
        qCInfo(lcXdgActivation, "xdg_activation_v1 registered on Wayland compositor");
}

XdgActivationV1::~XdgActivationV1()
{
    teardownGlobal();
}

void XdgActivationV1::teardownGlobal()
{
    for (wl_resource *r : std::as_const(m_bindings)) {
        if (r)
            wl_resource_set_user_data(r, nullptr);
    }
    m_bindings.clear();
    m_tokens.clear();
    if (m_global) {
        if (m_compositor && m_compositor->display())
            wl_global_destroy(m_global);
        m_global = nullptr;
    }
}

void XdgActivationV1::unbindResource(wl_resource *resource)
{
    auto *self = static_cast<XdgActivationV1 *>(wl_resource_get_user_data(resource));
    if (self)
        self->m_bindings.removeAll(resource);
}

void XdgActivationV1::bindGlobal(wl_client *client, void *data, uint32_t version, uint32_t id)
{
    auto *self = static_cast<XdgActivationV1 *>(data);
    static const XdgActivationInterfaceImpl impl = {
        &XdgActivationV1::handleDestroy,
        &XdgActivationV1::handleGetToken,
        &XdgActivationV1::handleActivate,
    };
    wl_resource *res = wl_resource_create(client, &kXdgActivationV1Interface, int(std::min<uint32_t>(version, 1)), id);
    if (!res) {
        wl_client_post_no_memory(client);
        return;
    }
    if (self)
        self->m_bindings.append(res);
    wl_resource_set_implementation(res, &impl, self, &XdgActivationV1::unbindResource);
}

void XdgActivationV1::handleDestroy(wl_client *, wl_resource *resource)
{
    wl_resource_destroy(resource);
}

void XdgActivationV1::handleGetToken(wl_client *client, wl_resource *resource, uint32_t id)
{
    auto *self = static_cast<XdgActivationV1 *>(wl_resource_get_user_data(resource));
    wl_resource *tokRes = wl_resource_create(client, &kXdgActivationTokenV1Interface, 1, id);
    if (!tokRes) {
        wl_client_post_no_memory(client);
        return;
    }
    auto *st = new TokenState{self, {}, false};
    wl_resource_set_implementation(tokRes, &kTokenImpl, st, &tokenResourceDestroy);
}

QString XdgActivationV1::issueToken(const QString &appId)
{
    pruneTokens();
    const QString tok = generateHexToken();
    m_tokens.insert(tok, TokenEntry{appId, QDateTime::currentMSecsSinceEpoch()});
    return tok;
}

void XdgActivationV1::pruneTokens()
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (auto it = m_tokens.begin(); it != m_tokens.end();) {
        if (now - it.value().createdMs > kTokenTtlMs)
            it = m_tokens.erase(it);
        else
            ++it;
    }
    while (m_tokens.size() > kMaxTokens)
        m_tokens.erase(m_tokens.begin());
}

void XdgActivationV1::handleActivate(wl_client *, wl_resource *resource, const char *token, wl_resource *surfaceRes)
{
    auto *self = static_cast<XdgActivationV1 *>(wl_resource_get_user_data(resource));
    if (!self || !surfaceRes)
        return;
    self->pruneTokens();

    const QString tokStr = token ? QString::fromUtf8(token) : QString();
    if (tokStr.isEmpty() || !self->m_tokens.contains(tokStr)) {
        qCDebug(lcXdgActivation, "activate rejected: missing, unknown, or expired token");
        return;
    }
    const TokenEntry entry = self->m_tokens.take(tokStr);
    if (QDateTime::currentMSecsSinceEpoch() - entry.createdMs > kTokenTtlMs) {
        qCDebug(lcXdgActivation, "activate rejected: token TTL expired");
        return;
    }
    const QString appId = entry.appId;

    pid_t pid = 0;
    if (wl_client *surfClient = wl_resource_get_client(surfaceRes))
        wl_client_get_credentials(surfClient, &pid, nullptr, nullptr);

    QWaylandSurface *surface = QWaylandSurface::fromResource(surfaceRes);
    qCInfo(lcXdgActivation, "activate requested: pid=%lld appId=%s surface=%p",
           qlonglong(pid), qPrintable(appId), static_cast<void *>(surface));
    emit self->activationRequested(qint64(pid), appId, surface);
}
