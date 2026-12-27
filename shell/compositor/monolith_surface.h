#pragma once

#include <QColor>
#include <QQuickItem>
#include <QVector>

#include <cstdint>

namespace naomi::compositor {

// Compact 12-byte per-vertex layout shared by all MonolithSurface instances so
// QSGBatchRenderer collapses all opaque cores into 1 draw call and all 1-2 px AA/highlight
// rims into 1 blended draw call (zero offscreen FBOs, zero wide shadow strip).
struct MonolithVertex {
    float x;
    float y;
    uint8_t r;
    uint8_t g;
    uint8_t b;
    uint8_t a;
};
static_assert(sizeof(MonolithVertex) == 12, "MonolithVertex must be tightly packed (12 bytes)");

// High-performance G2 superellipse card/sheet surface using public Qt6::Quick Scene Graph API.
class MonolithSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QColor fillColor READ fillColor WRITE setFillColor NOTIFY fillColorChanged)
    Q_PROPERTY(QColor rimColor READ rimColor WRITE setRimColor NOTIFY rimColorChanged)
    Q_PROPERTY(QColor rimHighlightColor READ rimHighlightColor WRITE setRimHighlightColor NOTIFY rimHighlightColorChanged)
    Q_PROPERTY(qreal cornerRadius READ cornerRadius WRITE setCornerRadius NOTIFY cornerRadiusChanged)
    Q_PROPERTY(qreal hairlineWidth READ hairlineWidth WRITE setHairlineWidth NOTIFY hairlineWidthChanged)

public:
    struct CacheKey {
        qreal width = 0.0;
        qreal height = 0.0;
        qreal cornerRadius = 0.0;
        qreal dpr = 1.0;
        qreal hairlineWidth = 1.0;
        QRgb fillRgba = 0;
        QRgb rimRgba = 0;
        QRgb rimHighlightRgba = 0;
        bool fallbackMode = false;

        bool operator==(const CacheKey &other) const noexcept;
        bool operator!=(const CacheKey &other) const noexcept { return !(*this == other); }
    };

    struct BuiltGeometry {
        QVector<MonolithVertex> coreVertices;
        QVector<MonolithVertex> rimVertices;
        QVector<QPointF> fallbackCorePoints;
    };

    explicit MonolithSurface(QQuickItem *parent = nullptr);
    ~MonolithSurface() override;

    QColor fillColor() const noexcept { return m_fillColor; }
    void setFillColor(const QColor &color);

    QColor rimColor() const noexcept { return m_rimColor; }
    void setRimColor(const QColor &color);

    QColor rimHighlightColor() const noexcept { return m_rimHighlightColor; }
    void setRimHighlightColor(const QColor &color);

    qreal cornerRadius() const noexcept { return m_cornerRadius; }
    void setCornerRadius(qreal radius);

    qreal hairlineWidth() const noexcept { return m_hairlineWidth; }
    void setHairlineWidth(qreal width);

    // Pure CPU geometry builder and shader probe (also unit-tested headlessly in naomi-solaris-tests).
    static BuiltGeometry buildGeometry(qreal width, qreal height, qreal cornerRadius,
                                       qreal dpr, qreal hairlineWidth,
                                       const QColor &fillColor, const QColor &rimColor,
                                       const QColor &rimHighlightColor);
    static QString shaderDir();
    static bool rimShadersAvailable();
    static int activeSceneInstanceCount() noexcept;

signals:
    void fillColorChanged();
    void rimColorChanged();
    void rimHighlightColorChanged();
    void cornerRadiusChanged();
    void hairlineWidthChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QColor m_fillColor{0x18, 0x1B, 0x21, 0xFF};
    QColor m_rimColor{0xFF, 0xFF, 0xFF, 0x26};
    QColor m_rimHighlightColor{0xFF, 0xFF, 0xFF, 0x47};
    qreal m_cornerRadius = 18.0;
    qreal m_hairlineWidth = 1.0;
    bool m_inScene = false;
    bool m_fallbackWarned = false;
};

} // namespace naomi::compositor
