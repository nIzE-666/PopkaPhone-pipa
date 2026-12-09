// Аппаратный видеодекодер PopkaLink (HEVC / H.264 через GStreamer + libgsthybris / MediaCodec)
// и zero-copy RHI текстуры плоскостей NV12 (Y=R8, UV=RG8) для ShaderEffect nv12.frag.qsb.
#pragma once

#include <QMatrix4x4>
#include <QObject>
#include <QPointer>
#include <QQuickItem>
#include <QTimer>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>

typedef struct _GstElement GstElement;
typedef struct _GstSample GstSample;
typedef struct _GstBuffer GstBuffer;

namespace popkalink {

struct DecodedNv12Frame
{
    int width = 0;
    int height = 0;
    int strideY = 0;
    int strideUV = 0;
    const uint8_t *y = nullptr;
    const uint8_t *uv = nullptr;
    quint64 serial = 0;
    bool fullRange = false;

    // Удерживает GstSample и GstMapInfo до завершения загрузки в GPU-текстуру (zero-copy!)
    GstSample *sample = nullptr;
    GstBuffer *buffer = nullptr;
    struct MapHold;
    std::shared_ptr<MapHold> hold;

    ~DecodedNv12Frame();
};

class DisplayDecoder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY formatChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY formatChanged)
    Q_PROPERTY(QMatrix4x4 colorMatrix READ colorMatrix NOTIFY formatChanged)
    Q_PROPERTY(QString codecName READ codecName NOTIFY formatChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY frameChanged)

public:
    explicit DisplayDecoder(QObject *parent = nullptr);
    ~DisplayDecoder() override;

    // Запускает конвейер для потока Annex B (hevc = true -> H.265, false -> H.264)
    bool startStream(bool hevc, bool fullRange);
    // Запускает прямой каст HTTP/файлового видео (PopkaTV / MovieOpen) через playbin -> NV12
    bool startMovieUrl(const QString &url, bool playAudioLocally, qint64 seekUs = 0);
    void setMovieTimeline(qint64 mediaUs, int rateMilli);
    void stop();

    // Подаёт целый сжатый Annex B кадр (IDR или P-кадр)
    bool pushAccessUnit(const uint8_t *data, size_t size, uint64_t ptsUs, bool keyFrame);

    struct FrameSlot
    {
        mutable std::mutex mutex;
        std::shared_ptr<const DecodedNv12Frame> frame;
    };

    std::shared_ptr<const DecodedNv12Frame> currentFrame() const;
    std::shared_ptr<FrameSlot> frameSlot() const { return m_slot; }
    int videoWidth() const { return m_width.load(std::memory_order_relaxed); }
    int videoHeight() const { return m_height.load(std::memory_order_relaxed); }
    QMatrix4x4 colorMatrix() const { return m_colorMatrix; }
    QString codecName() const { return m_codecName; }
    bool hasFrame() const { return m_hasFrame.load(std::memory_order_relaxed); }

    // Вызывается из callback GStreamer (фоновый поток)
    void onSample(GstSample *sample, int generation);

signals:
    void frameChanged();
    void formatChanged();
    void decoderError(const QString &reason);
    void movieStateChanged(int state, qint64 mediaUs, const QString &text);

private:
    static QMatrix4x4 computeYuvMatrix(bool fullRange, int height);
    void pollBus();

    GstElement *m_pipeline = nullptr;
    GstElement *m_appsrc = nullptr;
    GstElement *m_appsink = nullptr;
    bool m_isMovie = false;
    qint64 m_pendingSeekUs = 0;
    std::atomic<bool> m_fullRange{false};
    std::atomic<int> m_width{0};
    std::atomic<int> m_height{0};
    QString m_codecName;
    QMatrix4x4 m_colorMatrix;
    QTimer m_busTimer;

    std::shared_ptr<FrameSlot> m_slot;
    std::atomic<quint64> m_serial{0};
    std::atomic<int> m_generation{0};
    std::atomic<bool> m_hasFrame{false};
};

// QQuickItem-источник текстуры плоскости NV12 (plane=0 -> Y/R8, plane=1 -> UV/RG8) для ShaderEffect.
class DisplayVideoPlane : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QObject *decoder READ decoder WRITE setDecoder NOTIFY decoderChanged)
    Q_PROPERTY(int plane READ plane WRITE setPlane NOTIFY planeChanged)

public:
    explicit DisplayVideoPlane(QQuickItem *parent = nullptr);
    ~DisplayVideoPlane() override;

    QObject *decoder() const { return m_decoder; }
    void setDecoder(QObject *dec);
    int plane() const { return m_plane; }
    void setPlane(int p);

    bool isTextureProvider() const override { return true; }
    QSGTextureProvider *textureProvider() const override;

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;
    void releaseResources() override;

signals:
    void decoderChanged();
    void planeChanged();

private slots:
    void invalidateSceneGraph();

private:
    QPointer<DisplayDecoder> m_decoder;
    std::shared_ptr<DisplayDecoder::FrameSlot> m_slot;
    int m_plane = 0;
    class Provider;
    mutable Provider *m_provider = nullptr;
    QMetaObject::Connection m_sgInvalidatedConn;
};

} // namespace popkalink
