#include "camera_viewfinder.h"

#include <QByteArray>
#include <QQuickWindow>
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGImageNode>
#include <QSGOpaqueTextureMaterial>
#include <QSGRectangleNode>
#include <QSGRendererInterface>
#include <QSGTexture>
#include <QTransform>
#include <rhi/qrhi.h>

#include <algorithm>
#include <array>
#include <cstring>

namespace {

// Постоянная RHI-текстура видоискателя: обновляет существующую QRhiTexture через uploadTexture()
// без ежекадрового пересоздания GPU-текстур (минус 25-40% трафика памяти/GPU на Adreno 650).
class CameraRhiTexture : public QSGTexture
{
public:
    ~CameraRhiTexture() override
    {
        delete m_rhiTex;
        m_rhiTex = nullptr;
    }

    qint64 comparisonKey() const override { return qint64(reinterpret_cast<quintptr>(this)); }
    QRhiTexture *rhiTexture() const override { return m_rhiTex; }
    QSize textureSize() const override { return m_desiredSize; }
    bool hasAlphaChannel() const override { return false; }
    bool hasMipmaps() const override { return false; }

    void stageFrame(const QImage &frame)
    {
        if (frame.isNull())
            return;
        const QImage src = (frame.format() == QImage::Format_RGBA8888)
                               ? frame
                               : frame.convertToFormat(QImage::Format_RGBA8888);
        m_desiredSize = src.size();
        m_stride = quint32(src.bytesPerLine());
        const qsizetype bytes = src.sizeInBytes();
        if (!m_pixels.isDetached() || m_pixels.size() != bytes)
            m_pixels = QByteArray(bytes, Qt::Uninitialized);
        std::memcpy(m_pixels.data(), src.constBits(), size_t(bytes));
        m_dirty = true;
    }

    void commitTextureOperations(QRhi *rhi, QRhiResourceUpdateBatch *updates) override
    {
        if (!rhi || !updates || m_desiredSize.isEmpty())
            return;
        if (!m_rhiTex || m_texSize != m_desiredSize) {
            delete m_rhiTex;
            m_rhiTex = rhi->newTexture(QRhiTexture::RGBA8, m_desiredSize);
            if (!m_rhiTex || !m_rhiTex->create()) {
                delete m_rhiTex;
                m_rhiTex = nullptr;
                m_texSize = {};
                return;
            }
            m_texSize = m_desiredSize;
        }
        if (!m_dirty || m_pixels.isEmpty())
            return;
        QRhiTextureSubresourceUploadDescription desc(m_pixels);
        desc.setDataStride(m_stride);
        desc.setSourceSize(m_desiredSize);
        updates->uploadTexture(m_rhiTex, QRhiTextureUploadEntry(0, 0, desc));
        m_dirty = false;
    }

private:
    QRhiTexture *m_rhiTex = nullptr;
    QSize m_texSize;
    QSize m_desiredSize;
    QByteArray m_pixels;
    quint32 m_stride = 0;
    bool m_dirty = false;
};

class ViewfinderNode : public QSGNode
{
public:
    QSGRectangleNode *bg = nullptr;
    QSGGeometryNode *quad = nullptr;
    QSGOpaqueTextureMaterial *mat = nullptr;
    CameraRhiTexture *tex = nullptr;
    QSGImageNode *swImage = nullptr;
    QSGTexture *swTex = nullptr;
    quint64 uploadedSerial = 0;
    int swUploadedRot = -1;
    bool swUploadedMirrored = false;

    ~ViewfinderNode() override
    {
        delete tex;
        delete swTex;
    }
};

// Returns (u, v) for the 4 quad corners (TL, BL, TR, BR) after applying
// clockwise rotationDegrees and optional horizontal mirror — zero CPU pixel copy!
std::array<QPointF, 4> uvForTransform(int rotationDegrees, bool mirrored)
{
    // Quad vertices: 0=TL(-1,-1), 1=BL(-1,+1), 2=TR(+1,-1), 3=BR(+1,+1)
    // Map screen corner (sx, sy) in [0,1]x[0,1] back to source texture (u, v).
    auto mapCorner = [&](qreal sx, qreal sy) -> QPointF {
        if (mirrored)
            sx = 1.0 - sx;
        switch (rotationDegrees) {
        case 90:  return QPointF(sy, 1.0 - sx);
        case 180: return QPointF(1.0 - sx, 1.0 - sy);
        case 270: return QPointF(1.0 - sy, sx);
        default:  return QPointF(sx, sy);
        }
    };
    return {
        mapCorner(0.0, 0.0), // TL
        mapCorner(0.0, 1.0), // BL
        mapCorner(1.0, 0.0), // TR
        mapCorner(1.0, 1.0), // BR
    };
}

} // namespace

CameraViewfinder::CameraViewfinder(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
    setClip(true);
}

void CameraViewfinder::setEngine(CameraEngine *engine)
{
    if (m_engine == engine)
        return;
    if (m_engine)
        disconnect(m_engine, nullptr, this, nullptr);
    m_engine = engine;
    if (m_engine) {
        connect(m_engine, &CameraEngine::frameReady, this, &CameraViewfinder::onFrameReady, Qt::QueuedConnection);
        QMutexLocker lk(&m_frameMutex);
        m_frame = m_engine->latestFrame();
        ++m_frameSerial;
    }
    emit engineChanged();
    update();
}

void CameraViewfinder::setRotationDegrees(int degrees)
{
    const int norm = ((degrees % 360) + 360) % 360;
    if (m_rotationDegrees == norm)
        return;
    m_rotationDegrees = norm;
    emit rotationDegreesChanged();
    update();
}

void CameraViewfinder::setMirrored(bool mirrored)
{
    if (m_mirrored == mirrored)
        return;
    m_mirrored = mirrored;
    emit mirroredChanged();
    update();
}

void CameraViewfinder::setFillCover(bool fillCover)
{
    if (m_fillCover == fillCover)
        return;
    m_fillCover = fillCover;
    emit fillCoverChanged();
    update();
}

void CameraViewfinder::onFrameReady()
{
    if (!m_engine)
        return;
    {
        QMutexLocker lk(&m_frameMutex);
        m_frame = m_engine->latestFrame();
        ++m_frameSerial;
    }
    if (!m_updateQueued.exchange(true))
        update();
}

QRectF CameraViewfinder::computeDrawRect(const QSize &frameSize) const
{
    const QRectF bounds = boundingRect();
    if (frameSize.isEmpty() || bounds.width() <= 1.0 || bounds.height() <= 1.0)
        return {};
    const bool quarterTurn = (m_rotationDegrees == 90 || m_rotationDegrees == 270);
    const qreal effW = quarterTurn ? qreal(frameSize.height()) : qreal(frameSize.width());
    const qreal effH = quarterTurn ? qreal(frameSize.width()) : qreal(frameSize.height());
    if (effW <= 0.0 || effH <= 0.0)
        return {};
    const qreal scaleX = bounds.width() / effW;
    const qreal scaleY = bounds.height() / effH;
    const qreal scale = m_fillCover ? std::max(scaleX, scaleY) : std::min(scaleX, scaleY);
    const qreal drawW = effW * scale;
    const qreal drawH = effH * scale;
    return QRectF((bounds.width() - drawW) * 0.5, (bounds.height() - drawH) * 0.5, drawW, drawH);
}

QSGNode *CameraViewfinder::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    m_updateQueued.store(false);
    QQuickWindow *win = window();
    if (!win)
        return oldNode;

    auto *root = static_cast<ViewfinderNode *>(oldNode);
    if (!root) {
        root = new ViewfinderNode;
        root->bg = win->createRectangleNode();
        root->bg->setColor(QColor(0x0C, 0x14, 0x26)); // Priliv bgNight
        root->appendChildNode(root->bg);
    }

    const QRectF bounds = boundingRect();
    root->bg->setRect(bounds);

    QImage frame;
    quint64 serial = 0;
    {
        QMutexLocker lk(&m_frameMutex);
        frame = m_frame;
        serial = m_frameSerial;
    }

    if (frame.isNull() || bounds.width() <= 1.0 || bounds.height() <= 1.0) {
        if (root->quad) {
            root->removeChildNode(root->quad);
            delete root->quad;
            root->quad = nullptr;
            root->mat = nullptr;
        }
        if (root->swImage) {
            root->removeChildNode(root->swImage);
            delete root->swImage;
            root->swImage = nullptr;
        }
        delete root->swTex;
        root->swTex = nullptr;
        return root;
    }

    const QRectF drawRect = computeDrawRect(frame.size());
    m_lastDrawRect = drawRect;

    // Fallback for Qt Quick Software backend (used when QT_WAYLAND_CLIENT_BUFFER_INTEGRATION=none
    // so GUI does not contend with CameraEngine's offscreen Android EGL context — F0275).
    const bool softwareBackend = !win->rendererInterface()
        || win->rendererInterface()->graphicsApi() == QSGRendererInterface::Software;
    if (softwareBackend) {
        if (root->quad) {
            root->removeChildNode(root->quad);
            delete root->quad;
            root->quad = nullptr;
            root->mat = nullptr;
        }
        if (!root->swImage) {
            root->swImage = win->createImageNode();
            root->swImage->setFiltering(QSGTexture::Linear);
            root->swImage->setOwnsTexture(false);
            root->appendChildNode(root->swImage);
        }
        if (root->uploadedSerial != serial || root->swUploadedRot != m_rotationDegrees
            || root->swUploadedMirrored != m_mirrored || !root->swTex) {
            QImage img = frame;
            if (m_rotationDegrees != 0) {
                QTransform xf;
                xf.rotate(m_rotationDegrees);
                img = img.transformed(xf, Qt::FastTransformation);
            }
            if (m_mirrored)
                img = img.mirrored(true, false);
            QSGTexture *newTex = win->createTextureFromImage(img, QQuickWindow::TextureIsOpaque);
            if (newTex) {
                root->swImage->setTexture(newTex);
                delete root->swTex;
                root->swTex = newTex;
                root->uploadedSerial = serial;
                root->swUploadedRot = m_rotationDegrees;
                root->swUploadedMirrored = m_mirrored;
                root->swImage->markDirty(QSGNode::DirtyMaterial);
            }
        }
        root->swImage->setRect(drawRect);
        root->swImage->markDirty(QSGNode::DirtyGeometry);
        return root;
    }

    if (root->swImage) {
        root->removeChildNode(root->swImage);
        delete root->swImage;
        root->swImage = nullptr;
    }
    delete root->swTex;
    root->swTex = nullptr;

    if (!root->quad) {
        root->quad = new QSGGeometryNode;
        auto *geom = new QSGGeometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        geom->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        root->quad->setGeometry(geom);
        root->quad->setFlag(QSGNode::OwnsGeometry);

        root->mat = new QSGOpaqueTextureMaterial;
        root->mat->setFiltering(QSGTexture::Linear);
        root->mat->setHorizontalWrapMode(QSGTexture::ClampToEdge);
        root->mat->setVerticalWrapMode(QSGTexture::ClampToEdge);
        if (!root->tex)
            root->tex = new CameraRhiTexture;
        root->mat->setTexture(root->tex);
        root->quad->setMaterial(root->mat);
        root->quad->setFlag(QSGNode::OwnsMaterial);
        root->appendChildNode(root->quad);
    }

    if (!root->tex) {
        root->tex = new CameraRhiTexture;
        root->mat->setTexture(root->tex);
    }
    if (root->uploadedSerial != serial) {
        root->tex->stageFrame(frame);
        root->uploadedSerial = serial;
        root->quad->markDirty(QSGNode::DirtyMaterial);
    }

    if (!root->tex)
        return root;

    const auto uv = uvForTransform(m_rotationDegrees, m_mirrored);
    auto *v = root->quad->geometry()->vertexDataAsTexturedPoint2D();
    const float x0 = float(drawRect.left());
    const float x1 = float(drawRect.right());
    const float y0 = float(drawRect.top());
    const float y1 = float(drawRect.bottom());
    v[0].set(x0, y0, float(uv[0].x()), float(uv[0].y()));
    v[1].set(x0, y1, float(uv[1].x()), float(uv[1].y()));
    v[2].set(x1, y0, float(uv[2].x()), float(uv[2].y()));
    v[3].set(x1, y1, float(uv[3].x()), float(uv[3].y()));
    root->quad->markDirty(QSGNode::DirtyGeometry);

    return root;
}

QPointF CameraViewfinder::mapPointToSensor(qreal x, qreal y) const
{
    const QRectF ref = m_lastDrawRect.isValid() && m_lastDrawRect.width() > 1.0 ? m_lastDrawRect : boundingRect();
    if (ref.width() <= 1.0 || ref.height() <= 1.0)
        return QPointF(0.5, 0.5);

    qreal nx = std::clamp((x - ref.left()) / ref.width(), 0.0, 1.0);
    qreal ny = std::clamp((y - ref.top()) / ref.height(), 0.0, 1.0);

    if (m_mirrored)
        nx = 1.0 - nx;

    switch (m_rotationDegrees) {
    case 90:
        return QPointF(ny, 1.0 - nx);
    case 180:
        return QPointF(1.0 - nx, 1.0 - ny);
    case 270:
        return QPointF(1.0 - ny, nx);
    default:
        return QPointF(nx, ny);
    }
}
