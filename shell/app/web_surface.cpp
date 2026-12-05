#include "web_surface.h"

#include "client_touch_router.h"
#include "outline_cut.h"

#include <QHoverEvent>
#include <QImage>
#include <QInputDevice>
#include <QInputEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QTouchEvent>
#include <QWaylandBufferRef>
#include <QWaylandClient>
#include <QWaylandCompositor>
#include <QWaylandPointer>
#include <QWaylandSeat>
#include <QWaylandSurface>
#include <QWaylandView>
#include <QWheelEvent>
#include <QtWaylandCompositor/private/qwaylandpointer_p.h>
#include <wayland-server-protocol.h>

#include <algorithm>

WebSurface::WebSurface(QQuickItem *parent)
    : QWaylandQuickShellSurfaceItem(parent)
    , m_touchRouter(std::make_unique<naomi::touch::ClientTouchRouter>(this))
{
    setAcceptTouchEvents(true);
    connect(m_touchRouter.get(), &naomi::touch::ClientTouchRouter::pointerPressed,
            this, &WebSurface::pointerPressed);
    connect(m_touchRouter.get(), &naomi::touch::ClientTouchRouter::hapticRequested,
            this, &WebSurface::hapticRequested);
    syncRouterMode();

    // новый кадр поверхности — текстуру своего узла грузить заново (solidNode)
    connect(this, &QWaylandQuickItem::surfaceChanged, this, [this] {
        disconnect(m_redrawConn);
        m_fresh = true;
        resetTouch();
        if (QWaylandSurface *s = surface())
            m_redrawConn = connect(s, &QWaylandSurface::redraw, this, [this] { m_fresh = true; });
    });
    connect(this, &QQuickItem::visibleChanged, this, [this] {
        if (!isVisible())
            resetTouch();
    });
    connect(this, &QWaylandQuickItem::inputEventsEnabledChanged, this, [this] {
        if (!inputEventsEnabled())
            resetTouch();
    });
}

WebSurface::~WebSurface() = default;

void WebSurface::setOutline(const QRectF &outline)
{
    if (outline == m_outline)
        return;
    m_outline = outline;
    update();
    emit outlineChanged();
}

void WebSurface::setCorner(qreal corner)
{
    if (qFuzzyCompare(1 + corner, 1 + m_corner))
        return;
    m_corner = corner;
    update();
    emit outlineChanged();
}

void WebSurface::setPixel(qreal pixel)
{
    if (qFuzzyCompare(1 + pixel, 1 + m_pixel))
        return;
    m_pixel = pixel;
    update();
    emit outlineChanged();
}

// Кадр wl_shm элемента — своим узлом; рисует его cutToOutline(…, solid): старший байт пикселя за прозрачность не
// считается (у Wine в нём ноль — окно выходило чёрным). Байты кадра уходят в текстуру как есть, без копии: перевод
// каждого кадра в формат с прозрачностью стоил потоку оболочки половину большого ядра на игре 1560×721 (21 ноября 2026).
// Нет такого кадра — nullptr. oldNode — прошлый узел элемента: свой — обновляется, чужой — удаляется.
// fresh — с прошлой загрузки пришёл новый кадр (QWaylandSurface::redraw). Без него текстура остаётся прежней: узел
// перерисовывают и без нового кадра (контур окна, размер, сглаживание), и каждый раз кадр заново шёл в текстуру —
// у окна 1560×721 это 4,5 МБ через шину за раз; так же поступает и сам Qt Wayland (newTexture в updatePaintNode)
static QSGSimpleTextureNode *solidNode(QWaylandQuickItem *item, QSGNode *oldNode, bool &fresh)
{
    if (!item->view() || !item->window())
        return nullptr;
    const QWaylandBufferRef buffer = item->view()->currentBuffer();
    if (!buffer.hasBuffer() || !buffer.isSharedMemory())
        return nullptr;
    const QImage image = buffer.image();
    if (image.isNull())
        return nullptr;
    auto *own = dynamic_cast<QSGSimpleTextureNode *>(oldNode);
    if (!own || !own->ownsTexture()) {   // узел остался от Qt Wayland — свой
        delete oldNode;
        own = new QSGSimpleTextureNode;
        own->setOwnsTexture(true);
        fresh = true;
    }
    if (fresh || !own->texture()) {
        own->setTexture(item->window()->createTextureFromImage(image));
        fresh = false;
    }
    own->setFiltering(item->smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    own->setRect(QRectF(0, 0, item->width(), item->height()));
    // видимая часть кадра (wp_viewport: буфер у Wine больше окна)
    const QRectF source = item->surface() ? item->surface()->sourceGeometry() : QRectF();
    own->setSourceRect(source.isValid() ? source : QRectF(0, 0, image.width(), image.height()));
    return own;
}

SolidSubsurface::SolidSubsurface(QWaylandSurface *surface, QQuickItem *parent)
{
    setSubsurfaceHandler(this);
    setSurface(surface);
    setParentItem(parent);
    setParent(parent);
    // место слоя в родителе ведёт сам Qt Wayland (его закрытый слот)
    connect(surface, SIGNAL(subsurfacePositionChanged(QPoint)), this, SLOT(handleSubsurfacePosition(QPoint)));
    connect(surface, &QObject::destroyed, this, &QObject::deleteLater);
    connect(surface, &QWaylandSurface::redraw, this, [this] { m_fresh = true; });
}

void SolidSubsurface::handleSubsurfaceAdded(QWaylandSurface *child)
{
    new SolidSubsurface(child, this);
}

// Касание приходит нажатием мыши без движения перед ним: указатель Wayland остался там, где было прошлое касание,
// и нажатие попадало туда. Перед нажатием — указатель в точку нажатия
static void movePointerToPress(QWaylandQuickItem *item, QMouseEvent *event)
{
    if (!item->inputEventsEnabled() || !item->surface() || !item->view() || !item->compositor()
        || !item->inputRegionContains(event->position()))
        return;
    if (QWaylandSeat *seat = item->compositor()->seatFor(event))
        seat->sendMouseMoveEvent(item->view(), item->mapToSurface(event->position()), event->globalPosition());
}

void SolidSubsurface::mousePressEvent(QMouseEvent *event)
{
    movePointerToPress(this, event);
    QWaylandQuickItem::mousePressEvent(event);
}

QSGNode *SolidSubsurface::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    if (QSGSimpleTextureNode *node = solidNode(this, oldNode, m_fresh)) {
        cutToOutline(node, QRectF(), 0, QRectF(0, 0, width(), height()), 0, true);
        return node;
    }
    if (auto *own = dynamic_cast<QSGSimpleTextureNode *>(oldNode); own && own->ownsTexture()) {
        delete oldNode;
        oldNode = nullptr;
    }
    return QWaylandQuickItem::updatePaintNode(oldNode, data);
}

void WebSurface::syncRouterMode()
{
    if (!m_touchRouter)
        return;
    using Mode = naomi::touch::ClientTouchRouter::Mode;
    if (m_touchMode == QLatin1String("native"))
        m_touchRouter->setMode(Mode::NativeWaylandTouch);
    else if (m_touchMode == QLatin1String("pointer"))
        m_touchRouter->setMode(Mode::KineticPointerShim);
    else if (m_touchMode == QLatin1String("auto"))
        m_touchRouter->setMode(Mode::Auto);
    else if (m_touchToPointer)
        m_touchRouter->setMode(Mode::KineticPointerShim);
    else
        m_touchRouter->setMode(Mode::Auto);
    m_touchRouter->setPointerFrames(m_pointerFrames || m_touchToPointer || m_touchMode == QLatin1String("pointer"));
    m_touchRouter->setScrollSpeedPercent(m_touchScrollSpeed);
}

void WebSurface::setTouchToPointer(bool enabled)
{
    if (m_touchToPointer == enabled)
        return;
    m_touchToPointer = enabled;
    setAcceptTouchEvents(true);
    syncRouterMode();
    if (!m_touchToPointer && m_touchMode != QLatin1String("pointer"))
        resetTouch();
    emit touchToPointerChanged();
}

void WebSurface::setTouchMode(const QString &mode)
{
    const QString norm = (mode == QLatin1String("native") || mode == QLatin1String("pointer"))
                             ? mode
                             : QStringLiteral("auto");
    if (m_touchMode == norm)
        return;
    m_touchMode = norm;
    syncRouterMode();
    emit touchModeChanged();
}

void WebSurface::setTouchScrollSpeed(int speed)
{
    const int clamped = qBound(10, speed, 200);
    if (m_touchScrollSpeed == clamped)
        return;
    m_touchScrollSpeed = clamped;
    if (m_touchRouter)
        m_touchRouter->setScrollSpeedPercent(clamped);
    emit touchScrollSpeedChanged();
}

void WebSurface::sendPointerFrameForSeat(QWaylandSeat *seat)
{
    if (!m_pointerFrames || !surface() || !surface()->client() || !seat || !seat->pointer())
        return;
    auto *pointer = static_cast<QWaylandPointerPrivate *>(QObjectPrivate::get(seat->pointer()));
    const auto resources = pointer->resourceMap().values(surface()->client()->client());
    for (QtWaylandServer::wl_pointer::Resource *resource : resources) {
        if (wl_resource_get_version(resource->handle) >= WL_POINTER_FRAME_SINCE_VERSION)
            pointer->send_frame(resource->handle);
    }
}

void WebSurface::sendPointerFrame(QInputEvent *event)
{
    if (!m_pointerFrames || !event->isAccepted() || !compositor())
        return;
    sendPointerFrameForSeat(compositor()->seatFor(event));
}

void WebSurface::mousePressEvent(QMouseEvent *event)
{
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || m_touchToPointer || m_touchMode == QLatin1String("pointer"))) {
        event->accept();
        return;
    }
    if (m_touchRouter)
        m_touchRouter->stopFling(true);
    emit pointerPressed();
    movePointerToPress(this, event);
    QWaylandQuickShellSurfaceItem::mousePressEvent(event);
    sendPointerFrame(event);
}

void WebSurface::mouseMoveEvent(QMouseEvent *event)
{
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || m_touchToPointer || m_touchMode == QLatin1String("pointer"))) {
        event->accept();
        return;
    }
    QWaylandQuickShellSurfaceItem::mouseMoveEvent(event);
    sendPointerFrame(event);
}

void WebSurface::mouseReleaseEvent(QMouseEvent *event)
{
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || m_touchToPointer || m_touchMode == QLatin1String("pointer"))) {
        event->accept();
        return;
    }
    QWaylandQuickShellSurfaceItem::mouseReleaseEvent(event);
    sendPointerFrame(event);
}

void WebSurface::hoverMoveEvent(QHoverEvent *event)
{
    // Suppress Qt's touch-synthesized hover moves so scrolling apps (Stream Tube, Telegram, Chromium)
    // do not receive spurious wl_pointer.motion hover spam on every single 120 Hz touch frame.
    const bool fromTouch = (event->pointingDevice()
                            && event->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen);
    if (fromTouch || (m_touchRouter && m_touchRouter->isTouchActive())) {
        event->accept();
        return;
    }
    QWaylandQuickShellSurfaceItem::hoverMoveEvent(event);
}

void WebSurface::touchEvent(QTouchEvent *event)
{
    if (m_touchRouter) {
        syncRouterMode();
        if (m_touchRouter->handleTouchEvent(event))
            return;
    }
    // Native 10-finger wl_touch delivery for touch-native Wayland clients.
    if (event->type() == QEvent::TouchBegin)
        emit pointerPressed();
    QWaylandQuickShellSurfaceItem::touchEvent(event);
}

void WebSurface::resetTouch()
{
    if (m_touchRouter)
        m_touchRouter->reset();
}

void WebSurface::touchUngrabEvent()
{
    if (m_touchRouter)
        m_touchRouter->cancelActiveTouch();
    QWaylandQuickShellSurfaceItem::touchUngrabEvent();
}

void WebSurface::wheelEvent(QWheelEvent *event)
{
    QWaylandQuickShellSurfaceItem::wheelEvent(event);   // wl_pointer.axis — Qt
    sendPointerFrame(event);
}

void WebSurface::setOpaque(bool opaque)
{
    if (opaque == m_opaque)
        return;
    m_opaque = opaque;
    // вложенные слои окна — тоже без прозрачности; задаётся до того, как у элемента появится поверхность
    setSubsurfaceHandler(opaque ? new SolidSubsurfaces(this) : nullptr);
    update();
    emit outlineChanged();
}

QSGNode *WebSurface::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    if (m_opaque) {
        if (QSGSimpleTextureNode *own = solidNode(this, oldNode, m_fresh)) {
            cutToOutline(own, m_outline, m_corner, QRectF(0, 0, width(), height()), m_pixel, true);
            return own;
        }
    }
    if (auto *own = dynamic_cast<QSGSimpleTextureNode *>(oldNode); own && own->ownsTexture()) {
        delete oldNode;   // был свой узел — Qt Wayland пусть заведёт свой
        oldNode = nullptr;
    }
    QSGNode *node = QWaylandQuickShellSurfaceItem::updatePaintNode(oldNode, data);
    cutToOutline(dynamic_cast<QSGSimpleTextureNode *>(node), m_outline, m_corner, QRectF(0, 0, width(), height()),
                 m_pixel);
    return node;
}
