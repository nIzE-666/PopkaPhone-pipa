// Отдельный аппаратный слой курсора PopkaLink:
//   - кэш растровых форм ARGB8888 по FNV-1a shape_id (из DXGI GetFramePointerShape),
//   - адаптивное сглаживание по скорости из PopkaDisplay (pi/rx/pointer.h: tau = 24 ms * (1 - v/0.5),
//     мгновенный snap по клику и при высокой скорости),
//   - рендеринг отдельным QSGSimpleTextureNode поверх видео (0 кадров задержки!).
#pragma once

#include <QHash>
#include <QImage>
#include <QQuickItem>

#include <cstdint>

namespace popkalink {

struct CursorShapeEntry
{
    QImage image;
    int hotX = 0;
    int hotY = 0;
};

class CursorOverlayItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(bool cursorVisible READ cursorVisible NOTIFY cursorChanged)
    Q_PROPERTY(qreal cursorX READ cursorX NOTIFY cursorChanged)
    Q_PROPERTY(qreal cursorY READ cursorY NOTIFY cursorChanged)
    Q_PROPERTY(qreal cursorScale READ cursorScale WRITE setCursorScale NOTIFY cursorChanged)

public:
    explicit CursorOverlayItem(QQuickItem *parent = nullptr);

    void updatePosition(float normX, float normY, uint64_t shapeId, bool visible, bool localOwner, uint64_t nowNs);
    void setShape(uint64_t shapeId, int w, int h, int hotX, int hotY, const uint8_t *bgraOrRgba, bool isRgba);
    bool hasShape(uint64_t shapeId) const;
    void snapNow();

    bool cursorVisible() const { return m_visible; }
    qreal cursorX() const { return m_smoothX; }
    qreal cursorY() const { return m_smoothY; }
    qreal cursorScale() const { return m_cursorScale; }
    void setCursorScale(qreal scale);

signals:
    void cursorChanged();
    void shapeMissing(quint64 shapeId);

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override;

private:
    QImage makeDefaultArrow() const;

    QHash<uint64_t, CursorShapeEntry> m_shapes;
    uint64_t m_currentShapeId = 0;
    bool m_shapeDirty = true;
    bool m_visible = false;

    double m_targetX = 0.5;
    double m_targetY = 0.5;
    double m_smoothX = 0.5;
    double m_smoothY = 0.5;
    double m_velPxPerMs = 0.0;
    qreal m_cursorScale = 1.0;
    uint64_t m_lastUpdateNs = 0;
    QImage m_fallbackArrow;
};

} // namespace popkalink
