// Низколатентный вывод звука Windows (48 кГц стерео PCM) на 4 динамика Xiaomi Pad 6 через PulseAudio.
// Использует libpulse-simple.so.0 напрямую (без dev-заголовков, аналогично shell/stream/audio_capture.h),
// джиттер-буфер ~40 мс и мягкую PI-компенсацию дрейфа часов (±200 ppm).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace popkalink {

class AudioPlayer
{
public:
    AudioPlayer();
    ~AudioPlayer();

    void start(uint32_t sampleRate = 48000, uint8_t channels = 2);
    void stop();
    void pushPcmS16Bytes(const uint8_t *bytes, size_t byteCount, uint32_t sampleRate, uint8_t channels);

    uint16_t bufferedMs() const { return m_bufferedMs.load(std::memory_order_relaxed); }
    int16_t driftPpm() const { return m_driftPpm.load(std::memory_order_relaxed); }

private:
    struct AudioChunk {
        uint32_t sampleRate = 48000;
        std::vector<int16_t> samples; // всегда стерео S16LE (2 канала)
    };

    void workerLoop(uint32_t initialRate);

    std::atomic<bool> m_running{false};
    std::atomic<uint16_t> m_bufferedMs{0};
    std::atomic<int16_t> m_driftPpm{0};

    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<AudioChunk> m_queue;
    size_t m_queuedFrames = 0;
    std::thread m_thread;
};

} // namespace popkalink
