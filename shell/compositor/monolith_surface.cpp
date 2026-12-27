#include "monolith_surface.h"

#include "g2_squircle.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QQuickWindow>
#include <QSGFlatColorMaterial>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

Q_LOGGING_CATEGORY(lcSolarisShaders, "naomi.shell.v2.shaders")

namespace naomi::compositor {

namespace {

std::atomic<int> g_activeInScene{0};
constexpr int kSceneInstanceWarnThreshold = 16;

const QSGGeometry::AttributeSet &monolithAttributes()
{
    static const QSGGeometry::Attribute attrs[] = {
        QSGGeometry::Attribute::createWithAttributeType(0, 2, QSGGeometry::FloatType, QSGGeometry::PositionAttribute),
        QSGGeometry::Attribute::createWithAttributeType(1, 4, QSGGeometry::UnsignedByteType, QSGGeometry::ColorAttribute),
    };
    static const QSGGeometry::AttributeSet set = {2, sizeof(MonolithVertex), attrs};
    return set;
}

class MonolithRimShader : public QSGMaterialShader {
public:
    MonolithRimShader()
    {
        const QString dir = MonolithSurface::shaderDir();
        setShaderFileName(VertexStage, dir + QStringLiteral("/monolith_rim.vert.qsb"));
        setShaderFileName(FragmentStage, dir + QStringLiteral("/monolith_rim.frag.qsb"));
    }

    bool updateUniformData(RenderState &state, QSGMaterial *, QSGMaterial *) override
    {
        QByteArray *buf = state.uniformData();
        bool changed = false;
        if (state.isMatrixDirty()) {
            const QMatrix4x4 m = state.combinedMatrix();
            std::memcpy(buf->data(), m.constData(), 64);
            changed = true;
        }
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            std::memcpy(buf->data() + 64, &opacity, 4);
            changed = true;
        }
        return changed;
    }
};

class MonolithMaterial : public QSGMaterial {
public:
    enum class Kind {
        OpaqueCore = 0,
        BlendedCore = 1,
        BlendedRim = 2,
    };

    explicit MonolithMaterial(Kind k)
        : m_kind(k)
    {
        if (k != Kind::OpaqueCore)
            setFlag(Blending);
    }

    QSGMaterialType *type() const override
    {
        static QSGMaterialType types[3];
        return &types[int(m_kind)];
    }

    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override
    {
        return new MonolithRimShader();
    }

    int compare(const QSGMaterial *) const override
    {
        // All colors are stored per-vertex so every MonolithSurface of the same material kind
        // batches into a single draw call inside QSGBatchRenderer.
        return 0;
    }

private:
    Kind m_kind;
};

struct MonolithRimNode : QSGGeometryNode {
    MonolithRimNode()
        : geometry(monolithAttributes(), 0)
        , material(MonolithMaterial::Kind::BlendedRim)
    {
        geometry.setDrawingMode(QSGGeometry::DrawTriangles);
        setGeometry(&geometry);
        setMaterial(&material);
        setFlag(OwnedByParent);
    }

    QSGGeometry geometry;
    MonolithMaterial material;
};

struct MonolithCoreNode : QSGGeometryNode {
    MonolithCoreNode()
        : geometry(monolithAttributes(), 0)
        , fallbackGeometry(QSGGeometry::defaultAttributes_Point2D(), 0)
        , blendedCore(MonolithMaterial::Kind::BlendedCore)
        , opaqueCore(MonolithMaterial::Kind::OpaqueCore)
    {
        geometry.setDrawingMode(QSGGeometry::DrawTriangles);
        fallbackGeometry.setDrawingMode(QSGGeometry::DrawTriangles);
        setGeometry(&geometry);
        setMaterial(&blendedCore);
        setOpaqueMaterial(&opaqueCore);
    }

    QSGGeometry geometry;
    QSGGeometry fallbackGeometry;
    MonolithMaterial blendedCore;
    MonolithMaterial opaqueCore;
    QSGFlatColorMaterial fallbackMaterial;
    MonolithRimNode *rimNode = nullptr;
    MonolithSurface::CacheKey cacheKey;
    bool hasCache = false;
};

inline uint8_t toByte(qreal v) noexcept
{
    return uint8_t(std::clamp<int>(int(std::lround(v)), 0, 255));
}

inline void lerpRimRgba(const QColor &rim, const QColor &highlight, qreal weight,
                        uint8_t &r, uint8_t &g, uint8_t &b, uint8_t &a) noexcept
{
    const qreal t = std::clamp<qreal>(weight, 0.0, 1.0);
    r = toByte(rim.red() * (1.0 - t) + highlight.red() * t);
    g = toByte(rim.green() * (1.0 - t) + highlight.green() * t);
    b = toByte(rim.blue() * (1.0 - t) + highlight.blue() * t);
    a = toByte(rim.alpha() * (1.0 - t) + highlight.alpha() * t);
}

inline bool isReadableShaderFile(const QString &path)
{
    const QFileInfo fi(path);
    if (!fi.isFile() || !fi.isReadable() || fi.size() < 32)
        return false;
    QFile f(path);
    return f.open(QIODevice::ReadOnly);
}

} // namespace

bool MonolithSurface::CacheKey::operator==(const CacheKey &other) const noexcept
{
    return qFuzzyCompare(1.0 + width, 1.0 + other.width)
        && qFuzzyCompare(1.0 + height, 1.0 + other.height)
        && qFuzzyCompare(1.0 + cornerRadius, 1.0 + other.cornerRadius)
        && qFuzzyCompare(1.0 + dpr, 1.0 + other.dpr)
        && qFuzzyCompare(1.0 + hairlineWidth, 1.0 + other.hairlineWidth)
        && fillRgba == other.fillRgba
        && rimRgba == other.rimRgba
        && rimHighlightRgba == other.rimHighlightRgba
        && fallbackMode == other.fallbackMode;
}

MonolithSurface::MonolithSurface(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setClip(true);
}

MonolithSurface::~MonolithSurface()
{
    if (m_inScene) {
        m_inScene = false;
        g_activeInScene.fetch_sub(1, std::memory_order_relaxed);
    }
}

void MonolithSurface::setFillColor(const QColor &color)
{
    QColor enforced = color;
    if (enforced.alpha() != 255) {
        qCWarning(lcSolarisShaders,
                  "MonolithSurface fillColor alpha=%d violates opaque-core invariant; forcing alpha=255",
                  enforced.alpha());
        enforced.setAlpha(255);
    }
    if (enforced == m_fillColor)
        return;
    m_fillColor = enforced;
    emit fillColorChanged();
    update();
}

void MonolithSurface::setRimColor(const QColor &color)
{
    if (color == m_rimColor)
        return;
    m_rimColor = color;
    emit rimColorChanged();
    update();
}

void MonolithSurface::setRimHighlightColor(const QColor &color)
{
    if (color == m_rimHighlightColor)
        return;
    m_rimHighlightColor = color;
    emit rimHighlightColorChanged();
    update();
}

void MonolithSurface::setCornerRadius(qreal radius)
{
    const qreal clamped = std::max<qreal>(0.0, radius);
    if (qFuzzyCompare(1.0 + clamped, 1.0 + m_cornerRadius))
        return;
    m_cornerRadius = clamped;
    emit cornerRadiusChanged();
    update();
}

void MonolithSurface::setHairlineWidth(qreal width)
{
    const qreal clamped = std::max<qreal>(0.0, width);
    if (qFuzzyCompare(1.0 + clamped, 1.0 + m_hairlineWidth))
        return;
    m_hairlineWidth = clamped;
    emit hairlineWidthChanged();
    update();
}

QString MonolithSurface::shaderDir()
{
    const QString env = qEnvironmentVariable("NAOMI_SHADER_DIR").trimmed();
    if (!env.isEmpty())
        return env;
    return QCoreApplication::applicationDirPath() + QStringLiteral("/shaders");
}

bool MonolithSurface::rimShadersAvailable()
{
    const QString dir = shaderDir();
    static std::mutex cacheMu;
    static QString cachedOkDir;
    {
        std::lock_guard<std::mutex> lock(cacheMu);
        if (cachedOkDir == dir)
            return true;
    }
    const bool ok = isReadableShaderFile(dir + QStringLiteral("/monolith_rim.vert.qsb"))
        && isReadableShaderFile(dir + QStringLiteral("/monolith_rim.frag.qsb"));
    if (ok) {
        std::lock_guard<std::mutex> lock(cacheMu);
        cachedOkDir = dir;
    }
    return ok;
}

int MonolithSurface::activeSceneInstanceCount() noexcept
{
    return g_activeInScene.load(std::memory_order_relaxed);
}

MonolithSurface::BuiltGeometry MonolithSurface::buildGeometry(
    qreal width, qreal height, qreal cornerRadius,
    qreal dpr, qreal hairlineWidth,
    const QColor &fillColor, const QColor &rimColor,
    const QColor &rimHighlightColor)
{
    BuiltGeometry out;
    if (width <= 0.0 || height <= 0.0)
        return out;

    const qreal safeDpr = std::max<qreal>(1.0, dpr);
    const qreal pixelDp = 1.0 / safeDpr;
    const qreal aaHalf = 0.5 * pixelDp;
    const qreal clampedR = std::clamp<qreal>(cornerRadius, 0.0, std::min(width, height) * 0.5);
    const qreal clampedHairline = std::clamp<qreal>(hairlineWidth, 0.0, std::min(width, height) * 0.25);

    const QList<QPointF> contour = buildG2RoundedRect(QRectF(0.0, 0.0, width, height), clampedR, 17);
    const int n = int(contour.size());
    if (n < 3)
        return out;

    const QList<QPointF> coreRing = offsetConvexPolygon(contour, -aaHalf);
    const QList<QPointF> outerAaRing = offsetConvexPolygon(contour, +aaHalf);
    const std::vector<int> triIndices = triangulateConvexPolygon(n);

    QColor opaqueFill = fillColor;
    opaqueFill.setAlpha(255);
    const uint8_t fr = uint8_t(opaqueFill.red());
    const uint8_t fg = uint8_t(opaqueFill.green());
    const uint8_t fb = uint8_t(opaqueFill.blue());

    out.coreVertices.reserve(int(triIndices.size()));
    out.fallbackCorePoints.reserve(int(triIndices.size()));
    for (int idx : triIndices) {
        const QPointF &p = coreRing[idx];
        out.coreVertices.append(MonolithVertex{float(p.x()), float(p.y()), fr, fg, fb, 255});
        out.fallbackCorePoints.append(p);
    }

    const bool hasRimStroke = clampedHairline > 1e-4 && (rimColor.alpha() > 0 || rimHighlightColor.alpha() > 0);
    const QList<QPointF> innerRimRing = hasRimStroke
        ? offsetConvexPolygon(contour, -(aaHalf + clampedHairline))
        : QList<QPointF>{};

    const qreal topBand = std::max<qreal>(clampedR > 0.0 ? clampedR : std::min<qreal>(height * 0.2, 16.0), 1.0);
    auto topHighlightWeight = [topBand](const QPointF &p) -> qreal {
        return std::clamp<qreal>(1.0 - (p.y() / topBand), 0.0, 1.0);
    };

    // Strip count: optional hairline rim (inset over opaque core) + 1 physical-px AA skirt around contour.
    out.rimVertices.reserve(n * (hasRimStroke ? 12 : 6));

    if (hasRimStroke) {
        for (int k = 0; k < n; ++k) {
            const int m = (k + 1) % n;
            uint8_t r0 = 0, g0 = 0, b0 = 0, a0 = 0;
            uint8_t r1 = 0, g1 = 0, b1 = 0, a1 = 0;
            lerpRimRgba(rimColor, rimHighlightColor, topHighlightWeight(contour[k]), r0, g0, b0, a0);
            lerpRimRgba(rimColor, rimHighlightColor, topHighlightWeight(contour[m]), r1, g1, b1, a1);

            const MonolithVertex i0{float(innerRimRing[k].x()), float(innerRimRing[k].y()), r0, g0, b0, a0};
            const MonolithVertex c0{float(coreRing[k].x()), float(coreRing[k].y()), r0, g0, b0, a0};
            const MonolithVertex c1{float(coreRing[m].x()), float(coreRing[m].y()), r1, g1, b1, a1};
            const MonolithVertex i1{float(innerRimRing[m].x()), float(innerRimRing[m].y()), r1, g1, b1, a1};
            out.rimVertices.append(i0);
            out.rimVertices.append(c0);
            out.rimVertices.append(c1);
            out.rimVertices.append(i0);
            out.rimVertices.append(c1);
            out.rimVertices.append(i1);
        }
    }

    // 1 physical-px AA skirt transitioning smoothly from composited rim-over-fill (a=255) to transparent (a=0).
    for (int k = 0; k < n; ++k) {
        const int m = (k + 1) % n;
        auto edgeColor = [&](const QPointF &pt, uint8_t &er, uint8_t &eg, uint8_t &eb) {
            if (!hasRimStroke) {
                er = fr;
                eg = fg;
                eb = fb;
                return;
            }
            uint8_t rr = 0, rg = 0, rb = 0, ra = 0;
            lerpRimRgba(rimColor, rimHighlightColor, topHighlightWeight(pt), rr, rg, rb, ra);
            const qreal a = ra / 255.0;
            er = toByte(fr * (1.0 - a) + rr * a);
            eg = toByte(fg * (1.0 - a) + rg * a);
            eb = toByte(fb * (1.0 - a) + rb * a);
        };

        uint8_t er0 = fr, eg0 = fg, eb0 = fb;
        uint8_t er1 = fr, eg1 = fg, eb1 = fb;
        edgeColor(contour[k], er0, eg0, eb0);
        edgeColor(contour[m], er1, eg1, eb1);

        const MonolithVertex c0{float(coreRing[k].x()), float(coreRing[k].y()), er0, eg0, eb0, 255};
        const MonolithVertex o0{float(outerAaRing[k].x()), float(outerAaRing[k].y()), er0, eg0, eb0, 0};
        const MonolithVertex o1{float(outerAaRing[m].x()), float(outerAaRing[m].y()), er1, eg1, eb1, 0};
        const MonolithVertex c1{float(coreRing[m].x()), float(coreRing[m].y()), er1, eg1, eb1, 255};
        out.rimVertices.append(c0);
        out.rimVertices.append(o0);
        out.rimVertices.append(o1);
        out.rimVertices.append(c0);
        out.rimVertices.append(o1);
        out.rimVertices.append(c1);
    }

    return out;
}

void MonolithSurface::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        const bool nowInScene = (value.window != nullptr);
        if (nowInScene != m_inScene) {
            m_inScene = nowInScene;
            if (nowInScene) {
                const int active = g_activeInScene.fetch_add(1, std::memory_order_relaxed) + 1;
                if (active > kSceneInstanceWarnThreshold) {
                    qCWarning(lcSolarisShaders,
                              "MonolithSurface active instance count=%d exceeds recommended budget (%d)",
                              active, kSceneInstanceWarnThreshold);
                }
            } else {
                g_activeInScene.fetch_sub(1, std::memory_order_relaxed);
            }
        }
    }
    QQuickItem::itemChange(change, value);
}

void MonolithSurface::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

QSGNode *MonolithSurface::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    const qreal w = width();
    const qreal h = height();
    if (w <= 0.0 || h <= 0.0) {
        delete oldNode;
        return nullptr;
    }

    auto *node = static_cast<MonolithCoreNode *>(oldNode);
    if (!node)
        node = new MonolithCoreNode();

    const bool shadersOk = rimShadersAvailable();
    const bool fallback = !shadersOk;
    if (fallback && !m_fallbackWarned) {
        m_fallbackWarned = true;
        qCWarning(lcSolarisShaders,
                  "MonolithSurface failed to locate monolith_rim.{vert,frag}.qsb in '%s'; using flat fallback",
                  qPrintable(shaderDir()));
    }

    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    const CacheKey key{
        w,
        h,
        m_cornerRadius,
        dpr,
        m_hairlineWidth,
        m_fillColor.rgba(),
        m_rimColor.rgba(),
        m_rimHighlightColor.rgba(),
        fallback,
    };

    if (node->hasCache && node->cacheKey == key)
        return node;

    const BuiltGeometry built = buildGeometry(w, h, m_cornerRadius, dpr, m_hairlineWidth,
                                              m_fillColor, m_rimColor, m_rimHighlightColor);

    if (fallback) {
        if (node->rimNode) {
            node->removeChildNode(node->rimNode);
            delete node->rimNode;
            node->rimNode = nullptr;
        }
        node->fallbackGeometry.allocate(built.fallbackCorePoints.size());
        auto *pts = node->fallbackGeometry.vertexDataAsPoint2D();
        for (int i = 0; i < built.fallbackCorePoints.size(); ++i)
            pts[i].set(float(built.fallbackCorePoints[i].x()), float(built.fallbackCorePoints[i].y()));

        node->fallbackMaterial.setColor(m_fillColor);
        node->setGeometry(&node->fallbackGeometry);
        node->setMaterial(&node->fallbackMaterial);
        node->setOpaqueMaterial(nullptr);
        node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
    } else {
        node->geometry.allocate(built.coreVertices.size());
        if (!built.coreVertices.isEmpty()) {
            std::memcpy(node->geometry.vertexData(), built.coreVertices.constData(),
                        size_t(built.coreVertices.size()) * sizeof(MonolithVertex));
        }
        node->setGeometry(&node->geometry);
        node->setMaterial(&node->blendedCore);
        node->setOpaqueMaterial(&node->opaqueCore);
        node->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);

        if (!built.rimVertices.isEmpty()) {
            if (!node->rimNode) {
                node->rimNode = new MonolithRimNode();
                node->appendChildNode(node->rimNode);
            }
            node->rimNode->geometry.allocate(built.rimVertices.size());
            std::memcpy(node->rimNode->geometry.vertexData(), built.rimVertices.constData(),
                        size_t(built.rimVertices.size()) * sizeof(MonolithVertex));
            node->rimNode->markDirty(QSGNode::DirtyGeometry | QSGNode::DirtyMaterial);
        } else if (node->rimNode) {
            node->removeChildNode(node->rimNode);
            delete node->rimNode;
            node->rimNode = nullptr;
        }
    }

    node->cacheKey = key;
    node->hasCache = true;
    return node;
}

} // namespace naomi::compositor
