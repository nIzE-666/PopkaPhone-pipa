#include "audio_player.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

// Минимальные объявления libpulse-simple (ABI стабилен с PulseAudio 0.9, заголовки не требуются)
extern "C" {
struct pa_simple;
struct pa_sample_spec {
    int format;     // PA_SAMPLE_S16LE = 3
    uint32_t rate;
    uint8_t channels;
};
struct pa_buffer_attr {
    uint32_t maxlength;
    uint32_t tlength;
    uint32_t prebuf;
    uint32_t minreq;
    uint32_t fragsize;
};
pa_simple *pa_simple_new(const char *server, const char *name, int dir, const char *dev,
                         const char *stream_name, const pa_sample_spec *ss,
                         const void *map, const pa_buffer_attr *attr, int *error);
void pa_simple_free(pa_simple *s);
int pa_simple_write(pa_simple *s, const void *data, size_t bytes, int *error);
int pa_simple_drain(pa_simple *s, int *error);
}

namespace popkalink {

AudioPlayer::AudioPlayer() = default;

AudioPlayer::~AudioPlayer()
{
    stop();
}

void AudioPlayer::start(uint32_t sampleRate, uint8_t)
{
    if (m_running.exchange(true))
        return;
    const uint32_t rate = (sampleRate >= 8000 && sampleRate <= 96000) ? sampleRate : 48000;
    m_thread = std::thread([this, rate] { workerLoop(rate); });
}

void AudioPlayer::stop()
{
    if (!m_running.exchange(false))
        return;
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
    std::lock_guard<std::mutex> g(m_mutex);
    m_queue.clear();
    m_queuedFrames = 0;
    m_bufferedMs.store(0, std::memory_order_relaxed);
}

void AudioPlayer::pushPcmS16Bytes(const uint8_t *bytes, size_t byteCount, uint32_t sampleRate, uint8_t channels)
{
    if (!m_running.load(std::memory_order_relaxed) || !bytes || byteCount < 2
        || channels < 1 || channels > 2 || sampleRate < 8000 || sampleRate > 96000) {
        return;
    }
    const size_t frameBytes = size_t(channels) * sizeof(int16_t);
    const size_t frameCount = byteCount / frameBytes;
    if (frameCount == 0)
        return;

    // Копируем через memcpy (устраняет UB невыровненного int16_t* на нечётных смещениях)
    // и нормализуем к стерео (2 канала), чтобы m_queuedFrames всегда был согласован.
    AudioChunk chunk;
    chunk.sampleRate = sampleRate;
    chunk.samples.resize(frameCount * 2);
    if (channels == 2) {
        std::memcpy(chunk.samples.data(), bytes, frameCount * 4);
    } else {
        for (size_t i = 0; i < frameCount; ++i) {
            int16_t s = 0;
            std::memcpy(&s, bytes + i * 2, sizeof(int16_t));
            chunk.samples[i * 2 + 0] = s;
            chunk.samples[i * 2 + 1] = s;
        }
    }

    {
        std::lock_guard<std::mutex> g(m_mutex);
        const size_t maxFrames = size_t(sampleRate) * 120 / 1000;
        while (m_queuedFrames + frameCount > maxFrames && !m_queue.empty()) {
            const size_t dropFrames = m_queue.front().samples.size() / 2;
            m_queuedFrames = (m_queuedFrames > dropFrames) ? (m_queuedFrames - dropFrames) : 0;
            m_queue.pop_front();
        }
        m_queuedFrames += frameCount;
        m_queue.push_back(std::move(chunk));
        m_bufferedMs.store(uint16_t(m_queuedFrames * 1000 / sampleRate), std::memory_order_relaxed);
    }
    m_cv.notify_one();
}

void AudioPlayer::workerLoop(uint32_t initialRate)
{
    constexpr uint8_t kChannels = 2;
    uint32_t activeRate = initialRate;
    pa_simple *pa = nullptr;

    auto openPa = [&](uint32_t rate) -> bool {
        if (pa) {
            pa_simple_free(pa);
            pa = nullptr;
        }
        pa_sample_spec spec{3 /* PA_SAMPLE_S16LE */, rate, kChannels};
        const uint32_t frameBytes = uint32_t(kChannels) * sizeof(int16_t);
        const uint32_t targetBytes = (rate * 30 / 1000) * frameBytes;
        pa_buffer_attr attr{
            targetBytes * 4, // maxlength
            targetBytes,     // tlength (~30 мс)
            uint32_t(-1),    // prebuf
            targetBytes / 3, // minreq (~10 мс)
            uint32_t(-1),
        };
        int err = 0;
        pa = pa_simple_new(nullptr, "PopkaLink", 1 /* PA_STREAM_PLAYBACK */, nullptr,
                           "Windows Audio", &spec, nullptr, &attr, &err);
        if (!pa) {
            fprintf(stderr, "popkalink audio: pa_simple_new(%u Hz) failed (%d)\n", rate, err);
            return false;
        }
        activeRate = rate;
        return true;
    };

    bool primed = false;
    double driftAccum = 0.0;

    while (m_running.load(std::memory_order_relaxed)) {
        AudioChunk chunk;
        size_t qFrames = 0;
        {
            std::unique_lock<std::mutex> lk(m_mutex);
            if (m_queue.empty()) {
                // Если поток молчит >120 мс (WASAPI silence gate), сбрасываем primed для чистого старта без щелчка.
                const bool got = m_cv.wait_for(lk, std::chrono::milliseconds(120),
                                               [this] { return !m_running.load() || !m_queue.empty(); });
                if (!m_running.load())
                    break;
                if (!got) {
                    primed = false;
                    driftAccum = 0.0;
                    continue;
                }
            }
            const uint32_t nextRate = m_queue.front().sampleRate;
            const size_t targetFrames = size_t(nextRate) * 40 / 1000;
            if (!primed && m_queuedFrames < targetFrames * 3 / 4) {
                const size_t before = m_queuedFrames;
                m_cv.wait_for(lk, std::chrono::milliseconds(20),
                              [this, targetFrames] {
                                  return !m_running.load() || m_queuedFrames >= targetFrames * 3 / 4;
                              });
                if (!m_running.load())
                    break;
                if (m_queuedFrames < targetFrames * 3 / 4) {
                    if (m_queuedFrames == before && m_queuedFrames > 0) {
                        // За 20 мс новых данных не пришло — проигрываем хвост, не зацикливаясь
                        primed = true;
                    } else {
                        continue;
                    }
                }
            }
            primed = true;
            chunk = std::move(m_queue.front());
            m_queue.pop_front();
            const size_t frames = chunk.samples.size() / kChannels;
            m_queuedFrames = (m_queuedFrames > frames) ? (m_queuedFrames - frames) : 0;
            qFrames = m_queuedFrames;
            m_bufferedMs.store(uint16_t(qFrames * 1000 / std::max<uint32_t>(1, chunk.sampleRate)),
                               std::memory_order_relaxed);
        }

        if (!pa || chunk.sampleRate != activeRate) {
            if (!openPa(chunk.sampleRate)) {
                std::unique_lock<std::mutex> lk(m_mutex);
                m_cv.wait_for(lk, std::chrono::milliseconds(500), [this] { return !m_running.load(); });
                primed = false;
                continue;
            }
        }

        const size_t targetFrames = size_t(activeRate) * 40 / 1000;
        const double errMs = double(int64_t(qFrames) - int64_t(targetFrames)) * 1000.0 / activeRate;
        const int ppm = std::clamp(int(errMs * 8.0), -200, 200);
        m_driftPpm.store(int16_t(ppm), std::memory_order_relaxed);
        driftAccum += double(chunk.samples.size() / kChannels) * double(ppm) / 1e6;

        if (driftAccum >= 1.0 && chunk.samples.size() > size_t(kChannels) * 2) {
            driftAccum -= 1.0;
            chunk.samples.resize(chunk.samples.size() - kChannels);
        } else if (driftAccum <= -1.0 && chunk.samples.size() >= size_t(kChannels)) {
            driftAccum += 1.0;
            const int16_t l = chunk.samples[chunk.samples.size() - 2];
            const int16_t r = chunk.samples[chunk.samples.size() - 1];
            chunk.samples.push_back(l);
            chunk.samples.push_back(r);
        }

        int err = 0;
        if (pa_simple_write(pa, chunk.samples.data(), chunk.samples.size() * sizeof(int16_t), &err) < 0) {
            fprintf(stderr, "popkalink audio: pa_simple_write failed (%d), reopening\n", err);
            pa_simple_free(pa);
            pa = nullptr;
            primed = false;
            std::unique_lock<std::mutex> lk(m_mutex);
            m_cv.wait_for(lk, std::chrono::milliseconds(500), [this] { return !m_running.load(); });
        }
    }

    if (pa)
        pa_simple_free(pa);
}

} // namespace popkalink
