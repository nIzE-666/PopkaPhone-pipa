#include "display_decoder.h"

#include <gst/gst.h>

#include <QLoggingCategory>
#include <QMetaObject>
#include <QQuickWindow>
#include <QRunnable>
#include <QSGTexture>
#include <QSGTextureProvider>
#include <rhi/qrhi.h>

#include <cstring>

Q_LOGGING_CATEGORY(lcDisplayRx, "naomi.display_rx")

namespace popkalink {

namespace {

// Зеркало GstVideoMeta (как в preview_video.cpp — в devroot нет gst-plugins-base dev headers)
struct VideoMetaMirror
{
    GstMeta meta;
    GstBuffer *buffer;
    int flags;
    int format;
    guint id;
    guint width, height, n_planes;
    gsize offset[4];
    gint stride[4];
};

struct CallbackCtx
{
    DisplayDecoder *self;
    int generation;
};

void freeCtx(gpointer data, GClosure *) { delete static_cast<CallbackCtx *>(data); }

GstFlowReturn onNewSample(GstElement *sink, gpointer data)
{
    auto *ctx = static_cast<CallbackCtx *>(data);
    GstSample *sample = nullptr;
    g_signal_emit_by_name(sink, "pull-sample", &sample);
    if (!sample)
        return GST_FLOW_OK;
    ctx->self->onSample(sample, ctx->generation);
    return GST_FLOW_OK;
}

GstFlowReturn onNewPreroll(GstElement *sink, gpointer data)
{
    auto *ctx = static_cast<CallbackCtx *>(data);
    GstSample *sample = nullptr;
    g_signal_emit_by_name(sink, "pull-preroll", &sample);
    if (!sample)
        return GST_FLOW_OK;
    ctx->self->onSample(sample, ctx->generation);
    return GST_FLOW_OK;
}

void onElementAdded(GstBin *, GstBin *, GstElement *element, gpointer)
{
    GstElementFactory *f = gst_element_get_factory(element);
    const char *klass = f ? gst_element_factory_get_metadata(f, GST_ELEMENT_METADATA_KLASS) : nullptr;
    if (klass && std::strstr(klass, "Decoder/Video"))
        qCInfo(lcDisplayRx, "выбран видеодекодер: %s", GST_OBJECT_NAME(f));
}

} // namespace

struct DecodedNv12Frame::MapHold
{
    GstBuffer *buf = nullptr;
    GstMapInfo map{};
    bool mapped = false;
    ~MapHold()
    {
        if (mapped && buf)
            gst_buffer_unmap(buf, &map);
    }
};

DecodedNv12Frame::~DecodedNv12Frame()
{
    hold.reset();
    if (sample)
        gst_sample_unref(sample);
}

QMatrix4x4 DisplayDecoder::computeYuvMatrix(bool fullRange, int height)
{
    // BT.709 для HD+, BT.601 для SD
    const double kr = height >= 720 ? 0.2126 : 0.299;
    const double kb = height >= 720 ? 0.0722 : 0.114;
    const double kg = 1.0 - kr - kb;

    const double yScale = fullRange ? 1.0 : (255.0 / 219.0);
    const double yOff = fullRange ? 0.0 : (-16.0 / 219.0);
    const double cScale = fullRange ? 1.0 : (255.0 / 224.0);

    const double crR = 2.0 * (1.0 - kr) * cScale;
    const double cbB = 2.0 * (1.0 - kb) * cScale;
    const double crG = -2.0 * kr * (1.0 - kr) / kg * cScale;
    const double cbG = -2.0 * kb * (1.0 - kb) / kg * cScale;

    QMatrix4x4 m;
    m.setToIdentity();
    // Столбцы (Y, U, V, 1) -> (R, G, B, 1)
    m(0, 0) = float(yScale); m(0, 1) = 0.0f;        m(0, 2) = float(crR);  m(0, 3) = float(yOff - 0.5 * crR);
    m(1, 0) = float(yScale); m(1, 1) = float(cbG);  m(1, 2) = float(crG);  m(1, 3) = float(yOff - 0.5 * (cbG + crG));
    m(2, 0) = float(yScale); m(2, 1) = float(cbB);  m(2, 2) = 0.0f;        m(2, 3) = float(yOff - 0.5 * cbB);
    return m;
}

DisplayDecoder::DisplayDecoder(QObject *parent)
    : QObject(parent)
    , m_colorMatrix(computeYuvMatrix(false, 1080))
    , m_slot(std::make_shared<FrameSlot>())
{
    static bool gstReady = false;
    if (!gstReady) {
        gst_init(nullptr, nullptr);
        gstReady = true;
    }
    m_busTimer.setInterval(50);
    connect(&m_busTimer, &QTimer::timeout, this, &DisplayDecoder::pollBus);
}

DisplayDecoder::~DisplayDecoder()
{
    stop();
}

void DisplayDecoder::pollBus()
{
    if (!m_pipeline)
        return;
    GstBus *bus = gst_element_get_bus(m_pipeline);
    if (!bus)
        return;
    while (GstMessage *msg = gst_bus_pop(bus)) {
        switch (GST_MESSAGE_TYPE(msg)) {
        case GST_MESSAGE_ERROR: {
            GError *err = nullptr;
            gchar *dbg = nullptr;
            gst_message_parse_error(msg, &err, &dbg);
            const QString text = err ? QString::fromUtf8(err->message) : QStringLiteral("GStreamer error");
            qCWarning(lcDisplayRx, "ошибка GStreamer: %s (%s)", qPrintable(text), dbg ? dbg : "");
            if (err) g_error_free(err);
            if (dbg) g_free(dbg);
            emit decoderError(text);
            if (m_isMovie)
                emit movieStateChanged(6, 0, text);
            break;
        }
        case GST_MESSAGE_EOS:
            if (m_isMovie)
                emit movieStateChanged(4, 0, QStringLiteral("ended"));
            break;
        case GST_MESSAGE_ASYNC_DONE:
            if (m_isMovie && m_pendingSeekUs > 0) {
                const qint64 seekUs = m_pendingSeekUs;
                m_pendingSeekUs = 0;
                gst_element_seek_simple(m_pipeline, GST_FORMAT_TIME,
                                        GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT),
                                        gint64(seekUs) * 1000LL);
            }
            break;
        default:
            break;
        }
        gst_message_unref(msg);
    }
    gst_object_unref(bus);
}

void DisplayDecoder::stop()
{
    m_busTimer.stop();
    // Под m_slot->mutex одновременно инкрементируем поколение и освобождаем GstSample ДО GST_STATE_NULL,
    // чтобы параллельный onSample() не мог повторно записать устаревший кадр (избегаем дедлока MediaCodec).
    {
        std::lock_guard<std::mutex> g(m_slot->mutex);
        m_generation.fetch_add(1, std::memory_order_acq_rel);
        m_slot->frame.reset();
        m_hasFrame.store(false, std::memory_order_release);
    }
    m_pendingSeekUs = 0;

    if (m_appsrc) {
        g_signal_emit_by_name(m_appsrc, "end-of-stream", nullptr);
        gst_object_unref(m_appsrc);
        m_appsrc = nullptr;
    }
    if (m_appsink) {
        gst_object_unref(m_appsink);
        m_appsink = nullptr;
    }
    if (m_pipeline) {
        if (GstBus *bus = gst_element_get_bus(m_pipeline)) {
            gst_bus_set_flushing(bus, TRUE);
            gst_object_unref(bus);
        }
        gst_element_set_state(m_pipeline, GST_STATE_NULL);
        gst_object_unref(m_pipeline);
        m_pipeline = nullptr;
    }
    m_isMovie = false;
    emit frameChanged();
}

bool DisplayDecoder::startStream(bool hevc, bool fullRange)
{
    stop();
    const int gen = m_generation.fetch_add(1, std::memory_order_acq_rel) + 1;
    m_fullRange.store(fullRange, std::memory_order_release);
    m_codecName = hevc ? QStringLiteral("HEVC") : QStringLiteral("H.264");
    m_colorMatrix = computeYuvMatrix(fullRange, 1080);

    // Конвейер малой задержки: Annex B -> парсер -> аппаратный декодер (libgsthybris/MediaCodec) -> NV12 appsink
    // Ограничение очереди appsrc (leaky-type=downstream max-buffers=4 max-bytes=16777216):
    // явный max-bytes=16 МиБ исключает тихий сброс >200 КБ 2880x1800 IDR-кадров дефолтным лимитом 200 КБ.
    const char *desc = hevc
        ? "appsrc name=src is-live=true format=time block=false do-timestamp=false leaky-type=downstream max-buffers=4 max-bytes=16777216 "
          "caps=video/x-h265,stream-format=byte-stream,alignment=au "
          "! h265parse config-interval=-1 "
          "! decodebin name=dec "
          "! videoconvert "
          "! video/x-raw,format=NV12 "
          "! appsink name=sink emit-signals=true sync=false max-buffers=1 drop=true qos=false"
        : "appsrc name=src is-live=true format=time block=false do-timestamp=false leaky-type=downstream max-buffers=4 max-bytes=16777216 "
          "caps=video/x-h264,stream-format=byte-stream,alignment=au "
          "! h264parse config-interval=-1 "
          "! decodebin name=dec "
          "! videoconvert "
          "! video/x-raw,format=NV12 "
          "! appsink name=sink emit-signals=true sync=false max-buffers=1 drop=true qos=false";

    GError *err = nullptr;
    m_pipeline = gst_parse_launch(desc, &err);
    if (!m_pipeline || err) {
        const QString msg = err ? QString::fromUtf8(err->message) : QStringLiteral("gst_parse_launch failed");
        if (err) g_error_free(err);
        qCWarning(lcDisplayRx, "не удалось собрать конвейер %s: %s", qPrintable(m_codecName), qPrintable(msg));
        if (m_pipeline) {
            gst_object_unref(m_pipeline);
            m_pipeline = nullptr;
        }
        emit decoderError(msg);
        return false;
    }

    m_appsrc = gst_bin_get_by_name(GST_BIN(m_pipeline), "src");
    m_appsink = gst_bin_get_by_name(GST_BIN(m_pipeline), "sink");
    if (!m_appsrc || !m_appsink) {
        stop();
        emit decoderError(QStringLiteral("appsrc/appsink missing"));
        return false;
    }

    g_signal_connect(m_pipeline, "deep-element-added", G_CALLBACK(onElementAdded), nullptr);
    g_signal_connect_data(m_appsink, "new-sample", G_CALLBACK(onNewSample),
                          new CallbackCtx{this, gen}, freeCtx, GConnectFlags(0));
    g_signal_connect_data(m_appsink, "new-preroll", G_CALLBACK(onNewPreroll),
                          new CallbackCtx{this, gen}, freeCtx, GConnectFlags(0));

    gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
    m_busTimer.start();
    emit formatChanged();
    return true;
}

bool DisplayDecoder::startMovieUrl(const QString &url, bool playAudioLocally, qint64 seekUs)
{
    stop();
    const int gen = m_generation.fetch_add(1, std::memory_order_acq_rel) + 1;
    m_isMovie = true;
    m_fullRange.store(false, std::memory_order_release);
    m_pendingSeekUs = seekUs > 0 ? seekUs : 0;
    m_codecName = QStringLiteral("PopkaTV");

    m_pipeline = gst_element_factory_make("playbin", "movie");
    GstElement *sink = gst_element_factory_make("appsink", "sink");
    if (!m_pipeline || !sink) {
        if (sink) gst_object_unref(sink);
        stop();
        emit movieStateChanged(6, 0, QStringLiteral("playbin unavailable"));
        return false;
    }

    GstCaps *caps = gst_caps_from_string("video/x-raw,format=NV12");
    g_object_set(sink, "caps", caps, "emit-signals", TRUE, "sync", TRUE, "max-buffers", 2, "drop", TRUE, nullptr);
    gst_caps_unref(caps);

    m_appsink = GST_ELEMENT(gst_object_ref(sink));
    g_object_set(m_pipeline, "uri", url.toUtf8().constData(), "video-sink", sink, nullptr);
    if (!playAudioLocally) {
        GstElement *fakeAudio = gst_element_factory_make("fakesink", "noaudio");
        if (fakeAudio)
            g_object_set(m_pipeline, "audio-sink", fakeAudio, nullptr);
    }

    g_signal_connect(m_pipeline, "deep-element-added", G_CALLBACK(onElementAdded), nullptr);
    g_signal_connect_data(m_appsink, "new-sample", G_CALLBACK(onNewSample),
                          new CallbackCtx{this, gen}, freeCtx, GConnectFlags(0));
    g_signal_connect_data(m_appsink, "new-preroll", G_CALLBACK(onNewPreroll),
                          new CallbackCtx{this, gen}, freeCtx, GConnectFlags(0));

    gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
    m_busTimer.start();
    emit formatChanged();
    emit movieStateChanged(5, seekUs, QStringLiteral("buffering"));
    return true;
}

void DisplayDecoder::setMovieTimeline(qint64 mediaUs, int rateMilli)
{
    if (!m_pipeline || !m_isMovie)
        return;
    gst_element_set_state(m_pipeline, rateMilli == 0 ? GST_STATE_PAUSED : GST_STATE_PLAYING);
    gint64 curNs = 0;
    if (gst_element_query_position(m_pipeline, GST_FORMAT_TIME, &curNs)) {
        const qint64 curUs = curNs / 1000;
        if (std::abs(curUs - mediaUs) > 250000) {
            gst_element_seek_simple(m_pipeline, GST_FORMAT_TIME,
                                    GstSeekFlags(GST_SEEK_FLAG_FLUSH | GST_SEEK_FLAG_KEY_UNIT),
                                    gint64(mediaUs) * 1000LL);
        }
    }
}

bool DisplayDecoder::pushAccessUnit(const uint8_t *data, size_t size, uint64_t ptsUs, bool keyFrame)
{
    if (!m_appsrc || !data || size == 0)
        return false;
    GstBuffer *buf = gst_buffer_new_allocate(nullptr, size, nullptr);
    if (!buf)
        return false;
    GstMapInfo map;
    if (!gst_buffer_map(buf, &map, GST_MAP_WRITE)) {
        gst_buffer_unref(buf);
        return false;
    }
    std::memcpy(map.data, data, size);
    gst_buffer_unmap(buf, &map);

    GST_BUFFER_PTS(buf) = ptsUs * 1000ULL;
    GST_BUFFER_DTS(buf) = ptsUs * 1000ULL;
    if (!keyFrame)
        GST_BUFFER_FLAG_SET(buf, GST_BUFFER_FLAG_DELTA_UNIT);

    GstFlowReturn ret = GST_FLOW_OK;
    g_signal_emit_by_name(m_appsrc, "push-buffer", buf, &ret);
    gst_buffer_unref(buf);
    return ret == GST_FLOW_OK;
}

void DisplayDecoder::onSample(GstSample *sample, int generation)
{
    if (generation != m_generation.load(std::memory_order_acquire)) {
        gst_sample_unref(sample);
        return;
    }
    GstCaps *caps = gst_sample_get_caps(sample);
    GstBuffer *buf = gst_sample_get_buffer(sample);
    if (!caps || !buf) {
        gst_sample_unref(sample);
        return;
    }
    GstStructure *st = gst_caps_get_structure(caps, 0);
    int w = 0, h = 0;
    if (!gst_structure_get_int(st, "width", &w) || !gst_structure_get_int(st, "height", &h) || w <= 0 || h <= 0) {
        gst_sample_unref(sample);
        return;
    }

    auto hold = std::make_shared<DecodedNv12Frame::MapHold>();
    hold->buf = buf;
    if (!gst_buffer_map(buf, &hold->map, GST_MAP_READ)) {
        gst_sample_unref(sample);
        return;
    }
    hold->mapped = true;

    // По правилам GstVideoInfo (NV12) при отсутствии GstVideoMeta строки выровнены по 4 байта,
    // а плоскость UV начинается с strideY * GST_ROUND_UP_2(h) (исключает сдвиг на некратных 4 ширинах).
    const int alignedW = (w + 3) & ~3;
    const int alignedH = (h + 1) & ~1;
    int strideY = alignedW;
    int strideUV = alignedW;
    gsize offY = 0;
    gsize offUV = gsize(strideY) * gsize(alignedH);

    static const GType videoMetaApi = g_type_from_name("GstVideoMetaAPI");
    if (videoMetaApi != 0) {
        auto *vm = reinterpret_cast<VideoMetaMirror *>(gst_buffer_get_meta(buf, videoMetaApi));
        if (vm && vm->n_planes >= 2 && vm->stride[0] >= w && vm->stride[1] >= w) {
            strideY = vm->stride[0];
            strideUV = vm->stride[1];
            offY = vm->offset[0];
            offUV = vm->offset[1];
        }
    }

    const size_t needY = size_t(offY) + size_t(strideY) * size_t(h);
    const size_t needUV = size_t(offUV) + size_t(strideUV) * size_t((h + 1) / 2);
    if (strideY < w || strideUV < w || hold->map.size < needY || hold->map.size < needUV) {
        // Fallback для плотно упакованного буфера без 4-байтового выравнивания
        if (hold->map.size >= size_t(w) * size_t(h) + size_t(w) * size_t((h + 1) / 2)) {
            strideY = w;
            strideUV = w;
            offY = 0;
            offUV = gsize(w) * gsize(h);
        } else {
            hold.reset(); // unmap GstBuffer BEFORE freeing owning GstSample
            gst_sample_unref(sample);
            return;
        }
    }

    auto f = std::make_shared<DecodedNv12Frame>();
    f->width = w;
    f->height = h;
    f->strideY = strideY;
    f->strideUV = strideUV;
    f->y = hold->map.data + offY;
    f->uv = hold->map.data + offUV;
    f->serial = m_serial.fetch_add(1, std::memory_order_relaxed) + 1;
    f->fullRange = m_fullRange.load(std::memory_order_acquire);
    f->sample = sample; // передаём владение в DecodedNv12Frame
    f->buffer = buf;
    f->hold = std::move(hold);

    bool accepted = false;
    {
        std::lock_guard<std::mutex> g(m_slot->mutex);
        if (generation == m_generation.load(std::memory_order_acquire)) {
            m_slot->frame = std::move(f);
            m_hasFrame.store(true, std::memory_order_release);
            accepted = true;
        }
    }
    if (!accepted)
        return;

    const bool dimChanged = (w != m_width.load(std::memory_order_relaxed)
                             || h != m_height.load(std::memory_order_relaxed));
    if (dimChanged) {
        m_width.store(w, std::memory_order_release);
        m_height.store(h, std::memory_order_release);
        QMetaObject::invokeMethod(this, [this, h] {
            m_colorMatrix = computeYuvMatrix(m_fullRange.load(std::memory_order_acquire), h);
            emit formatChanged();
            emit frameChanged();
        }, Qt::QueuedConnection);
    } else {
        QMetaObject::invokeMethod(this, &DisplayDecoder::frameChanged, Qt::QueuedConnection);
    }
}

std::shared_ptr<const DecodedNv12Frame> DisplayDecoder::currentFrame() const
{
    std::lock_guard<std::mutex> g(m_slot->mutex);
    return m_slot->frame;
}

// ============================================================================
// DisplayVideoPlane (zero-copy QRhiTexture R8/RG8, SceneGraph thread-safe)
// ============================================================================

namespace {

class RxPlaneTexture : public QSGTexture
{
public:
    RxPlaneTexture(std::shared_ptr<DisplayDecoder::FrameSlot> slot, int plane)
        : m_slot(std::move(slot))
        , m_plane(plane)
    {
        setFiltering(QSGTexture::Linear);
        setHorizontalWrapMode(QSGTexture::ClampToEdge);
        setVerticalWrapMode(QSGTexture::ClampToEdge);
    }
    ~RxPlaneTexture() override
    {
        delete m_texture;
        m_texture = nullptr;
    }
    void setSlot(std::shared_ptr<DisplayDecoder::FrameSlot> slot)
    {
        std::lock_guard<std::mutex> g(m_slotMutex);
        m_slot = std::move(slot);
    }

    qint64 comparisonKey() const override { return qint64(reinterpret_cast<quintptr>(this)); }
    QRhiTexture *rhiTexture() const override { return m_texture; }
    QSize textureSize() const override { return m_size; }
    bool hasAlphaChannel() const override { return false; }
    bool hasMipmaps() const override { return false; }

    void commitTextureOperations(QRhi *rhi, QRhiResourceUpdateBatch *updates) override
    {
        std::shared_ptr<DisplayDecoder::FrameSlot> slot;
        {
            std::lock_guard<std::mutex> g(m_slotMutex);
            slot = m_slot;
        }
        std::shared_ptr<const DecodedNv12Frame> frame;
        if (slot) {
            std::lock_guard<std::mutex> g(slot->mutex);
            frame = slot->frame;
        }
        const QSize size = !frame ? QSize(2, 2)
                         : m_plane == 0 ? QSize(frame->width, frame->height)
                                        : QSize((frame->width + 1) / 2, (frame->height + 1) / 2);
        const QRhiTexture::Format fmt = m_plane == 0 ? QRhiTexture::R8 : QRhiTexture::RG8;
        if (!m_texture || m_size != size) {
            delete m_texture;
            m_texture = rhi->newTexture(fmt, size);
            if (!m_texture || !m_texture->create()) {
                qCWarning(lcDisplayRx, "текстура %dx%d не создана", size.width(), size.height());
                delete m_texture;
                m_texture = nullptr;
                m_size = {};
                return;
            }
            m_size = size;
            m_serial = 0;
            m_blank = false;
        }
        if (!frame) {
            if (!m_blank) {
                const QByteArray black(m_plane == 0 ? 4 : 8, m_plane == 0 ? char(0) : char(128));
                updates->uploadTexture(m_texture, QRhiTextureUploadEntry(0, 0, QRhiTextureSubresourceUploadDescription(black)));
                m_blank = true;
            }
            return;
        }
        if (frame->serial == m_serial)
            return;

        const int stride = m_plane == 0 ? frame->strideY : frame->strideUV;
        const uint8_t *data = m_plane == 0 ? frame->y : frame->uv;
        const qsizetype bytes = qsizetype(stride) * qsizetype(size.height());
        // Zero-alloc triple NV12 ring buffer: avoids QByteArray heap churn at 120 Hz even when
        // QRhiResourceUpdateBatch keeps a reference across 2 frames in flight.
        m_ringIdx = (m_ringIdx + 1) % 3;
        QByteArray &staging = m_staging[m_ringIdx];
        if (!staging.isDetached() || staging.size() != bytes)
            staging = QByteArray(bytes, Qt::Uninitialized);
        std::memcpy(staging.data(), data, size_t(bytes));
        QRhiTextureSubresourceUploadDescription desc(staging);
        desc.setDataStride(quint32(stride));
        desc.setSourceSize(size);
        updates->uploadTexture(m_texture, QRhiTextureUploadEntry(0, 0, desc));
        m_serial = frame->serial;
        m_blank = false;
    }

private:
    std::mutex m_slotMutex;
    std::shared_ptr<DisplayDecoder::FrameSlot> m_slot;
    int m_plane = 0;
    QRhiTexture *m_texture = nullptr;
    QSize m_size;
    quint64 m_serial = 0;
    bool m_blank = false;
    QByteArray m_staging[3];
    int m_ringIdx = 0;
};

class CleanupProviderJob : public QRunnable
{
public:
    explicit CleanupProviderJob(QSGTextureProvider *p) : m_p(p) {}
    void run() override { delete m_p; }
private:
    QSGTextureProvider *m_p;
};

} // namespace

class DisplayVideoPlane::Provider : public QSGTextureProvider
{
public:
    Provider(std::shared_ptr<DisplayDecoder::FrameSlot> slot, int plane)
        : m_tex(std::move(slot), plane)
    {
    }
    QSGTexture *texture() const override { return const_cast<RxPlaneTexture *>(&m_tex); }
    void notifyChanged() { emit textureChanged(); }
    void setSlot(std::shared_ptr<DisplayDecoder::FrameSlot> slot) { m_tex.setSlot(std::move(slot)); }

private:
    RxPlaneTexture m_tex;
};

DisplayVideoPlane::DisplayVideoPlane(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

DisplayVideoPlane::~DisplayVideoPlane()
{
    if (m_provider) {
        if (QQuickWindow *w = window())
            w->scheduleRenderJob(new CleanupProviderJob(m_provider), QQuickWindow::BeforeSynchronizingStage);
        else
            delete m_provider;
        m_provider = nullptr;
    }
}

void DisplayVideoPlane::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        if (m_sgInvalidatedConn)
            disconnect(m_sgInvalidatedConn);
        if (value.window) {
            m_sgInvalidatedConn = connect(value.window, &QQuickWindow::sceneGraphInvalidated,
                                          this, &DisplayVideoPlane::invalidateSceneGraph, Qt::DirectConnection);
        }
    }
    QQuickItem::itemChange(change, value);
}

void DisplayVideoPlane::releaseResources()
{
    if (m_provider) {
        if (QQuickWindow *w = window())
            w->scheduleRenderJob(new CleanupProviderJob(m_provider), QQuickWindow::BeforeSynchronizingStage);
        else
            delete m_provider;
        m_provider = nullptr;
    }
}

void DisplayVideoPlane::invalidateSceneGraph()
{
    delete m_provider;
    m_provider = nullptr;
}

void DisplayVideoPlane::setDecoder(QObject *dec)
{
    auto *typed = qobject_cast<DisplayDecoder *>(dec);
    if (m_decoder == typed)
        return;
    if (m_decoder)
        disconnect(m_decoder, nullptr, this, nullptr);
    m_decoder = typed;
    m_slot = m_decoder ? m_decoder->frameSlot() : nullptr;
    if (m_provider)
        m_provider->setSlot(m_slot);
    if (m_decoder)
        connect(m_decoder, &DisplayDecoder::frameChanged, this, &QQuickItem::update);
    update();
    emit decoderChanged();
}

void DisplayVideoPlane::setPlane(int p)
{
    if (m_plane == p || m_provider)
        return;
    m_plane = p;
    emit planeChanged();
}

QSGNode *DisplayVideoPlane::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    if (m_provider) {
        m_provider->setSlot(m_slot);
        m_provider->notifyChanged();
    }
    return oldNode;
}

QSGTextureProvider *DisplayVideoPlane::textureProvider() const
{
    if (!m_provider)
        m_provider = new Provider(m_slot, m_plane);
    return m_provider;
}

} // namespace popkalink
