#include "web_surface.h"

#include "client_touch_router.h"
#include "outline_cut.h"

#include <QHoverEvent>
#include <QImage>
#include <QInputDevice>
#include <QInputEvent>
#include <QMouseEvent>
#include <QQuickWindow>
#include <QRegion>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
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
#include <rhi/qrhi.h>
#include <wayland-server-protocol.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

// Постоянная QRhiTexture для wl_shm-поверхностей (Telegram, Wine): вместо пересоздания 20 МБ текстуры
// через createTextureFromImage() на каждый кадр, переиспользуем один QRhiTexture и заливаем
// только изменённые прямоугольники wl_surface.damage (glTexSubImage2D под капотом QRhi).
class ShmRhiTexture final : public QSGTexture
{
public:
    ~ShmRhiTexture() override
    {
        delete m_rhiTex;
        m_rhiTex = nullptr;
    }

    qint64 comparisonKey() const override { return qint64(reinterpret_cast<quintptr>(this)); }
    QRhiTexture *rhiTexture() const override { return m_rhiTex; }
    QSize textureSize() const override { return m_desiredSize; }
    bool hasAlphaChannel() const override { return false; }
    bool hasMipmaps() const override { return false; }

    void stageImage(const QImage &image, const QRegion &surfaceDamage, bool fullDamage,
                    const QSize &destSize, const QRectF &sourceRect)
    {
        if (image.isNull())
            return;
        const QSize imgSize = image.size();
        const QImage::Format fmt = image.format();
        const bool isBgra = (fmt == QImage::Format_RGB32
                             || fmt == QImage::Format_ARGB32
                             || fmt == QImage::Format_ARGB32_Premultiplied);
        const bool isRgba = (fmt == QImage::Format_RGBA8888
                             || fmt == QImage::Format_RGBA8888_Premultiplied
                             || fmt == QImage::Format_RGBX8888);

        // Сравниваем именно с закоммиченным GPU-состоянием (m_texSize/m_texBgra):
        // если предыдущий кадр пропустил commitTextureOperations(), незалитый resize/format не потеряется.
        const bool needFull = m_forceFull || fullDamage || !m_rhiTex
                              || imgSize != m_texSize || imgSize != m_desiredSize
                              || (isBgra != m_texBgra) || surfaceDamage.isEmpty();
        m_desiredSize = imgSize;

        if (needFull) {
            m_forceFull = true;
            m_dirtyAccum = QRegion(image.rect());
        } else {
            const double srcX = sourceRect.isValid() ? sourceRect.x() : 0.0;
            const double srcY = sourceRect.isValid() ? sourceRect.y() : 0.0;
            const double srcW = (sourceRect.isValid() && sourceRect.width() > 0.0) ? sourceRect.width() : double(imgSize.width());
            const double srcH = (sourceRect.isValid() && sourceRect.height() > 0.0) ? sourceRect.height() : double(imgSize.height());
            const double sx = (destSize.width() > 0) ? (srcW / double(destSize.width())) : 1.0;
            const double sy = (destSize.height() > 0) ? (srcH / double(destSize.height())) : 1.0;
            auto addScaled = [&](const QRect &sr) {
                const int x1 = std::max(0, int(std::floor(srcX + sr.left() * sx)) - 1);
                const int y1 = std::max(0, int(std::floor(srcY + sr.top() * sy)) - 1);
                const int x2 = std::min(imgSize.width(), int(std::ceil(srcX + (sr.right() + 1) * sx)) + 1);
                const int y2 = std::min(imgSize.height(), int(std::ceil(srcY + (sr.bottom() + 1) * sy)) + 1);
                if (x2 > x1 && y2 > y1)
                    m_dirtyAccum += QRect(x1, y1, x2 - x1, y2 - y1);
            };
            if (surfaceDamage.rectCount() > 8) {
                addScaled(surfaceDamage.boundingRect());
            } else {
                for (const QRect &sr : surfaceDamage)
                    addScaled(sr);
            }
            m_dirtyAccum &= image.rect();
            if (m_dirtyAccum.isEmpty()) {
                m_forceFull = true;
                m_dirtyAccum = QRegion(image.rect());
            } else {
                if (m_dirtyAccum.rectCount() > 12)
                    m_dirtyAccum = QRegion(m_dirtyAccum.boundingRect());
                qint64 dirtyArea = 0;
                for (const QRect &r : m_dirtyAccum)
                    dirtyArea += qint64(r.width()) * qint64(r.height());
                const qint64 fullArea = qint64(imgSize.width()) * qint64(imgSize.height());
                if (dirtyArea * 10 >= fullArea * 6) {
                    m_forceFull = true;
                    m_dirtyAccum = QRegion(image.rect());
                }
            }
        }

        m_pendingUploads.clear();
        m_pendingUploads.reserve(size_t(std::max(1, m_dirtyAccum.rectCount())));
        m_pendingBgra = isBgra;

        // Fast path for single-rect wl_shm updates (typical full-frame / scroll commits):
        // reuse alternating persistent slabs so glibc never runs mmap(20 MB) + 5000 page faults + munmap() per frame.
        const bool singleRect = (m_dirtyAccum.rectCount() == 1);
        for (const QRect &r : m_dirtyAccum) {
            PendingRect pr;
            pr.rect = r;
            if (isBgra || isRgba) {
                const int rowBytes = r.width() * 4;
                const qsizetype totalBytes = qsizetype(rowBytes) * qsizetype(r.height());
                pr.stride = quint32(rowBytes);
                char *dst = nullptr;
                if (singleRect) {
                    m_slabIdx ^= 1;
                    QByteArray &slab = m_slabs[m_slabIdx];
                    if (slab.capacity() < totalBytes || slab.size() != totalBytes)
                        slab.resize(totalBytes);
                    dst = slab.data();
                } else {
                    pr.pixels.resize(totalBytes);
                    dst = pr.pixels.data();
                }
                if (r.x() == 0 && r.width() == image.width() && image.bytesPerLine() == rowBytes) {
                    std::memcpy(dst, image.constScanLine(r.y()), size_t(totalBytes));
                } else {
                    for (int y = 0; y < r.height(); ++y) {
                        const uchar *src = image.constScanLine(r.y() + y) + r.x() * 4;
                        std::memcpy(dst + size_t(y) * size_t(rowBytes), src, size_t(rowBytes));
                    }
                }
                if (singleRect)
                    pr.pixels = m_slabs[m_slabIdx]; // shallow CoW share with persistent slab
                pr.isBgra = isBgra;
            } else {
                const QImage sub = image.copy(r).convertToFormat(QImage::Format_RGBA8888);
                pr.stride = quint32(sub.bytesPerLine());
                pr.pixels = QByteArray(reinterpret_cast<const char *>(sub.constBits()), sub.sizeInBytes());
                pr.isBgra = false;
            }
            m_pendingUploads.push_back(std::move(pr));
        }
        m_hasPending = true;
    }

    void commitTextureOperations(QRhi *rhi, QRhiResourceUpdateBatch *updates) override
    {
        if (!rhi || !updates || m_desiredSize.isEmpty())
            return;

        const bool useBgra = m_pendingBgra && rhi->isTextureFormatSupported(QRhiTexture::BGRA8);
        const QRhiTexture::Format targetFmt = useBgra ? QRhiTexture::BGRA8 : QRhiTexture::RGBA8;

        if (!m_rhiTex || m_texSize != m_desiredSize || m_texFmt != targetFmt) {
            delete m_rhiTex;
            m_rhiTex = rhi->newTexture(targetFmt, m_desiredSize);
            if (!m_rhiTex || !m_rhiTex->create()) {
                delete m_rhiTex;
                m_rhiTex = nullptr;
                m_texSize = {};
                m_texFmt = QRhiTexture::UnknownFormat;
                m_forceFull = true;
                return;
            }
            m_texSize = m_desiredSize;
            m_texFmt = targetFmt;
        }

        if (!m_hasPending || m_pendingUploads.empty())
            return;

        for (auto &pr : m_pendingUploads) {
            // Если драйвер не поддержал BGRA8, разворачиваем B↔R только внутри грязного прямоугольника.
            if (pr.isBgra && !useBgra) {
                uchar *p = reinterpret_cast<uchar *>(pr.pixels.data());
                const qsizetype count = pr.pixels.size() / 4;
                for (qsizetype i = 0; i < count; ++i)
                    std::swap(p[i * 4 + 0], p[i * 4 + 2]);
            }
            QRhiTextureSubresourceUploadDescription desc(pr.pixels);
            desc.setDataStride(pr.stride);
            desc.setSourceSize(pr.rect.size());
            desc.setDestinationTopLeft(pr.rect.topLeft());
            updates->uploadTexture(m_rhiTex, QRhiTextureUploadEntry(0, 0, desc));
        }
        m_texBgra = m_pendingBgra;
        m_pendingUploads.clear();
        m_dirtyAccum = QRegion();
        m_forceFull = false;
        m_hasPending = false;
    }

private:
    struct PendingRect {
        QRect rect;
        QByteArray pixels;
        quint32 stride = 0;
        bool isBgra = false;
    };

    QRhiTexture *m_rhiTex = nullptr;
    QSize m_texSize;
    QSize m_desiredSize;
    QRhiTexture::Format m_texFmt = QRhiTexture::UnknownFormat;
    QRegion m_dirtyAccum;
    std::vector<PendingRect> m_pendingUploads;
    QByteArray m_slabs[2];
    int m_slabIdx = 0;
    bool m_texBgra = false;
    bool m_pendingBgra = false;
    bool m_forceFull = true;
    bool m_hasPending = false;
};

} // namespace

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

    // новый кадр поверхности — текстуру своего узла обновлять по wl_surface.damage (solidNode),
    // но не будить композитор (QQuickItem::update), пока окно скрыто в фоне (hiddenPool / !isVisible / !paintEnabled).
    connect(this, &QWaylandQuickItem::surfaceChanged, this, [this] {
        disconnect(m_redrawConn);
        disconnect(m_damageConn);
        m_fresh = true;
        m_missed = false;
        m_damage = QRegion();
        m_fullDamage = true;
        resetTouch();
        const bool activeVis = isVisible() && isPaintEnabled();
        setBufferLocked(!activeVis);
        if (QWaylandSurface *s = surface()) {
            disconnect(s, &QWaylandSurface::redraw, this, &QQuickItem::update);
            m_redrawConn = connect(s, &QWaylandSurface::redraw, this, [this] {
                m_fresh = true;
                if (isVisible() && isPaintEnabled()) {
                    update();
                } else {
                    m_missed = true;
                    m_fullDamage = true;
                }
            });
            m_damageConn = connect(s, &QWaylandSurface::damaged, this, [this](const QRegion &rect) {
                if (!m_fullDamage) {
                    if (m_damage.rectCount() > 8)
                        m_damage = QRegion(m_damage.boundingRect() | rect.boundingRect());
                    else
                        m_damage += rect;
                }
                m_fresh = true;
            });
        }
    });
    connect(this, &QWaylandQuickItem::paintEnabledChanged, this, [this] {
        const bool activeVis = isVisible() && isPaintEnabled();
        setBufferLocked(!activeVis);
        if (!activeVis) {
            resetTouch();
        } else {
            m_fresh = true;
            m_fullDamage = true;
            m_missed = false;
            update();
        }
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
static QSGSimpleTextureNode *solidNode(QWaylandQuickItem *item, QSGNode *oldNode, bool &fresh,
                                       QRegion &damage, bool &fullDamage)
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
    auto *shmTex = own ? dynamic_cast<ShmRhiTexture *>(own->texture()) : nullptr;
    if (!own || !own->ownsTexture() || !shmTex) {   // узел остался от Qt Wayland — свой с постоянной QRhiTexture
        delete oldNode;
        own = new QSGSimpleTextureNode;
        shmTex = new ShmRhiTexture;
        own->setTexture(shmTex);
        own->setOwnsTexture(true);
        fresh = true;
        fullDamage = true;
    }
    const QRectF source = item->surface() ? item->surface()->sourceGeometry() : QRectF();
    if (fresh) {
        const QSize destSize = item->surface() ? item->surface()->destinationSize() : QSize();
        shmTex->stageImage(image, damage, fullDamage, destSize, source);
        fresh = false;
        fullDamage = false;
        damage = QRegion();
    }
    own->setFiltering(item->smooth() ? QSGTexture::Linear : QSGTexture::Nearest);
    own->setRect(QRectF(0, 0, item->width(), item->height()));
    // видимая часть кадра (wp_viewport: буфер у Wine больше окна)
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
    disconnect(surface, &QWaylandSurface::redraw, this, &QQuickItem::update);
    setBufferLocked(!isVisible());
    connect(surface, &QWaylandSurface::redraw, this, [this] {
        m_fresh = true;
        if (isVisible()) {
            update();
        } else {
            m_missed = true;
            m_fullDamage = true;
        }
    });
    connect(surface, &QWaylandSurface::damaged, this, [this](const QRegion &rect) {
        if (!m_fullDamage) {
            if (m_damage.rectCount() > 8)
                m_damage = QRegion(m_damage.boundingRect() | rect.boundingRect());
            else
                m_damage += rect;
        }
        m_fresh = true;
    });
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

void SolidSubsurface::itemChange(ItemChange change, const ItemChangeData &data)
{
    QWaylandQuickItem::itemChange(change, data);
    if (change != ItemVisibleHasChanged)
        return;
    setBufferLocked(!data.boolValue);
    if (data.boolValue && m_missed) {
        m_fresh = true;
        m_fullDamage = true;
        m_missed = false;
        update();
    }
}

QSGNode *SolidSubsurface::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    if (QSGSimpleTextureNode *node = solidNode(this, oldNode, m_fresh, m_damage, m_fullDamage)) {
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
    else if (m_touchMode == QLatin1String("pointer-no-fling"))
        m_touchRouter->setMode(Mode::PointerShimNoFling);
    else if (m_touchMode == QLatin1String("pointer"))
        m_touchRouter->setMode(Mode::KineticPointerShim);
    else if (m_touchModeExplicit)
        m_touchRouter->setMode(Mode::Auto);
    else if (m_touchToPointer)
        m_touchRouter->setMode(Mode::KineticPointerShim);
    else
        m_touchRouter->setMode(Mode::Auto);
    m_touchRouter->setPointerFrames(m_pointerFrames || m_touchToPointer
                                    || m_touchMode == QLatin1String("pointer")
                                    || m_touchMode == QLatin1String("pointer-no-fling"));
    m_touchRouter->setScrollSpeedPercent(m_touchScrollSpeed);
}

void WebSurface::setTouchToPointer(bool enabled)
{
    if (m_touchToPointer == enabled)
        return;
    m_touchToPointer = enabled;
    setAcceptTouchEvents(true);
    syncRouterMode();
    if (!m_touchToPointer && m_touchMode != QLatin1String("pointer") && m_touchMode != QLatin1String("pointer-no-fling"))
        resetTouch();
    emit touchToPointerChanged();
}

void WebSurface::setTouchMode(const QString &mode)
{
    const QString norm = (mode == QLatin1String("native")
                          || mode == QLatin1String("pointer")
                          || mode == QLatin1String("pointer-no-fling"))
                             ? mode
                             : QStringLiteral("auto");
    const bool wasExplicit = m_touchModeExplicit;
    m_touchModeExplicit = true;
    if (m_touchMode == norm && wasExplicit)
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
    const bool pointerRouted = m_touchToPointer
                               || m_touchMode == QLatin1String("pointer")
                               || m_touchMode == QLatin1String("pointer-no-fling");
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || pointerRouted)) {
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
    const bool pointerRouted = m_touchToPointer
                               || m_touchMode == QLatin1String("pointer")
                               || m_touchMode == QLatin1String("pointer-no-fling");
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || pointerRouted)) {
        event->accept();
        return;
    }
    QWaylandQuickShellSurfaceItem::mouseMoveEvent(event);
    sendPointerFrame(event);
}

void WebSurface::mouseReleaseEvent(QMouseEvent *event)
{
    const bool pointerRouted = m_touchToPointer
                               || m_touchMode == QLatin1String("pointer")
                               || m_touchMode == QLatin1String("pointer-no-fling");
    if (event->source() != Qt::MouseEventNotSynthesized
        && m_touchRouter && (m_touchRouter->isTouchActive() || pointerRouted)) {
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

void WebSurface::itemChange(ItemChange change, const ItemChangeData &data)
{
    QWaylandQuickShellSurfaceItem::itemChange(change, data);
    if (change != ItemVisibleHasChanged)
        return;
    const bool activeVis = data.boolValue && isPaintEnabled();
    setBufferLocked(!activeVis);
    if (!activeVis) {
        resetTouch();
    } else {
        m_fresh = true;
        m_fullDamage = true;
        m_missed = false;
        update();
    }
}

QSGNode *WebSurface::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data)
{
    if (m_opaque) {
        if (QSGSimpleTextureNode *own = solidNode(this, oldNode, m_fresh, m_damage, m_fullDamage)) {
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
