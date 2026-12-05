// Захват системного звука Windows через WASAPI Loopback (48 кГц стерео S16LE, 10 мс чанки с детектором тишины)
// для отправки на 4 динамика Xiaomi Pad 6.
#pragma once

#include <atomic>
#include <cstdint>
#include <functional>
#include <thread>

namespace popkalink {

class WasapiLoopback {
public:
    using AudioCallback = std::function<void(const int16_t *pcm, size_t frames, uint32_t rate, uint8_t channels)>;

    WasapiLoopback() = default;
    ~WasapiLoopback();

    bool start(AudioCallback cb);
    void stop();
    bool running() const { return m_running.load(std::memory_order_relaxed); }

private:
    void loop();

    std::atomic<bool> m_running{false};
    AudioCallback m_cb;
    std::thread m_thread;
};

} // namespace popkalink
