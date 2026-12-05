#include "cursor_overlay.h"

#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>

#include <algorithm>
#include <cmath>

namespace popkalink {

CursorOverlayItem::CursorOverlayItem(QQuickItem *parent)
    : QQuickItem(parent)
    , m_fallbackArrow(makeDefaultArrow())
{
    setFlag(ItemHasContents, true);
}

QImage CursorOverlayItem::makeDefaultArrow() const
{
    QImage img(32, 32, QImage::Format_ARGB32_Premultiplied);
    img.fill(Qt::transparent);
    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    QPainterPath path;
    path.moveTo(2, 2);
    path.lineTo(2, 24);
    path.lineTo(8, 19);
    path.lineTo(13, 28);
    path.lineTo(16.5, 26);
    path.lineTo(11.5, 17.5);
    path.lineTo(19, 17.5);
    path.closeSubpath();
    p.fillPath(path, QColor(245, 248, 255));
    p.setPen(QPen(QColor(12, 20, 38), 1.8));
    p.drawPath(path);
    return img;
}

bool CursorOverlayItem::hasShape(uint64_t shapeId) const
{
    return shapeId == 0 || m_shapes.contains(shapeId);
}

void CursorOverlayItem::setShape(uint64_t shapeId, int w, int h, int hotX, int hotY,
                                 const uint8_t *pixels, bool isRgba)
{
    if (w <= 0 || h <= 0 || w > 256 || h > 256 || !pixels)
        return;
    // Ограничиваем кэш 128 формами
    if (m_shapes.size() >= 128)
        m_shapes.clear();

    QImage img(w, h, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < h; ++y) {
        auto *dst = reinterpret_cast<QRgb *>(img.scanLine(y));
        const uint8_t *src = pixels + size_t(y) * size_t(w) * 4;
        for (int x = 0; x < w; ++x) {
            const uint8_t c0 = src[x * 4 + 0];
            const uint8_t c1 = src[x * 4 + 1];
            const uint8_t c2 = src[x * 4 + 2];
            const uint8_t a  = src[x * 4 + 3];
            const uint8_t r = isRgba ? c0 : c2;
            const uint8_t g = c1;
            const uint8_t b = isRgba ? c2 : c0;
            dst[x] = qPremultiply(qRgba(r, g, b, a));
        }
    }
    m_shapes.insert(shapeId, CursorShapeEntry{std::move(img), hotX, hotY});
    if (m_currentShapeId == shapeId) {
        m_shapeDirty = true;
        update();
    }
}

void CursorOverlayItem::snapNow()
{
    m_smoothX = m_targetX;
    m_smoothY = m_targetY;
    update();
}

void CursorOverlayItem::setCursorScale(qreal scale)
{
    const qreal clamped = std::clamp<qreal>(scale, 0.25, 2.0);
    if (std::abs(clamped - m_cursorScale) < 1e-4)
        return;
    m_cursorScale = clamped;
    emit cursorChanged();
    update();
}

void CursorOverlayItem::updatePosition(float normX, float normY, uint64_t shapeId,
                                       bool visible, bool localOwner, uint64_t nowNs)
{
    const double nx = std::clamp<double>(normX, 0.0, 1.0);
    const double ny = std::clamp<double>(normY, 0.0, 1.0);

    const double dtMs = m_lastUpdateNs > 0 && nowNs > m_lastUpdateNs
                            ? std::clamp<double>(double(nowNs - m_lastUpdateNs) / 1e6, 0.2, 50.0)
                            : 8.0;
    m_lastUpdateNs = nowNs;

    // Алгоритм адаптивного сглаживания из PopkaDisplay (pi/rx/pointer.h):
    // при высокой скорости движения или локальном владении — нулевой лаг; при медленном наведении — мягкая фильтрация дрожи.
    const double dxPx = (nx - m_targetX) * std::max<double>(1.0, width());
    const double dyPx = (ny - m_targetY) * std::max<double>(1.0, height());
    const double instVel = std::hypot(dxPx, dyPx) / dtMs; // px/ms
    m_velPxPerMs = m_velPxPerMs * 0.7 + instVel * 0.3;

    m_targetX = nx;
    m_targetY = ny;

    if (localOwner || !m_visible || dtMs >= 45.0) {
        m_smoothX = nx;
        m_smoothY = ny;
    } else {
        // tau = 24 ms * (1 - v / 0.5), затухает к 0 при быстром движении (> 0.5 px/ms)
        const double tauMs = std::max(0.0, 24.0 * (1.0 - std::min(1.0, m_velPxPerMs / 0.5)));
        const double alpha = tauMs < 0.5 ? 1.0 : (1.0 - std::exp(-dtMs / tauMs));
        m_smoothX += (m_targetX - m_smoothX) * alpha;
        m_smoothY += (m_targetY - m_smoothY) * alpha;
    }

    m_visible = visible;
    if (m_currentShapeId != shapeId) {
        m_currentShapeId = shapeId;
        m_shapeDirty = true;
        if (shapeId != 0 && !m_shapes.contains(shapeId))
            emit shapeMissing(quint64(shapeId));
    }

    emit cursorChanged();
    update();
}

QSGNode *CursorOverlayItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (!m_visible || !window()) {
        delete node;
        return nullptr;
    }

    const CursorShapeEntry *entry = m_currentShapeId != 0 && m_shapes.contains(m_currentShapeId)
                                        ? &m_shapes[m_currentShapeId]
                                        : nullptr;
    const QImage &img = entry ? entry->image : m_fallbackArrow;
    const int hotX = entry ? entry->hotX : 2;
    const int hotY = entry ? entry->hotY : 2;

    if (!node) {
        node = new QSGSimpleTextureNode();
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
        m_shapeDirty = true;
    }
    if (m_shapeDirty || !node->texture()) {
        node->setTexture(window()->createTextureFromImage(img));
        m_shapeDirty = false;
    }

    // Масштабируем растр курсора Windows пропорционально вписанному видео (fitScale)
    const qreal scale = entry ? m_cursorScale : 1.0;
    const qreal px = m_smoothX * width() - hotX * scale;
    const qreal py = m_smoothY * height() - hotY * scale;
    node->setRect(QRectF(px, py, img.width() * scale, img.height() * scale));
    return node;
}

} // namespace popkalink
