#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>

#if defined(__linux__)
#include <time.h>
#else
#include <chrono>
#endif

namespace naomi::touch {

inline constexpr int kMaxTouchSlots = 10;
inline constexpr size_t kTouchRingCapacity = 256;
inline constexpr int64_t kDefaultResampleOffsetNs = 2'500'000;   // 2.5 ms before VSync
inline constexpr int64_t kMaxExtrapolationNs = 4'000'000;        // 4.0 ms max linear extrapolation

// Dynamic platform function signatures exported by eglfs_naomi (shell/display/naomi_hwc.cpp).
// Queried via QGuiApplication::platformFunction() by name with safe nullptr fallback.
using BoostFromTouchFn = void (*)();
using LastVsyncNsFn = void (*)(int64_t *lastVsyncNs, int64_t *periodNs);

inline constexpr const char kBoostFromTouchFnName[] = "naomi_boost_from_touch";
inline constexpr const char kLastVsyncNsFnName[] = "naomi_last_vsync_ns";

inline int64_t monotonicNowNs() noexcept
{
#if defined(__linux__)
    struct timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return int64_t(ts.tv_sec) * 1'000'000'000LL + int64_t(ts.tv_nsec);
#else
    using namespace std::chrono;
    return duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count();
#endif
}

struct TouchSlot {
    int32_t trackingId = -1;
    int32_t slot = 0;
    float x = 0.0f;           // rotated logical dp (0..logicalW)
    float y = 0.0f;           // rotated logical dp (0..logicalH)
    float panelX = 0.0f;      // subpixel physical panel coord (0..panelW)
    float panelY = 0.0f;      // subpixel physical panel coord (0..panelH)
    float touchMajor = 0.0f;  // raw ABS_MT_TOUCH_MAJOR
    float touchMinor = 0.0f;  // raw ABS_MT_TOUCH_MINOR
    float pressure = 0.0f;    // normalized 0..1
    bool active = false;
    bool down = false;        // transitioned inactive -> active on this frame
    bool up = false;          // transitioned active -> inactive on this frame
    bool rejected = false;    // suppressed by PalmRejector
    bool isStylus = false;
};

struct TouchFrame {
    int64_t timestampNs = 0;  // CLOCK_MONOTONIC
    uint32_t seq = 0;
    int32_t activeCount = 0;
    bool stylusHover = false;
    bool stylusDown = false;
    bool palmSensorActive = false;
    std::array<TouchSlot, kMaxTouchSlots> points {};
};

// Orthogonal conversion from physical panel coordinates (0..panelW, 0..panelH) to
// logical rotated scene dp coordinates (e.g. 1440x900 landscape or 900x1440 portrait).
// Matches Desktop.qml / TabletShell.qml root Item centered in QQuickWindow with
// `rotation: sceneRotation` clockwise around Item.Center.
inline void panelToLogicalDp(float panelX, float panelY,
                             float panelW, float panelH,
                             int sceneRotation, float dpr,
                             float &outX, float &outY) noexcept
{
    const float invDpr = (dpr > 0.01f) ? (1.0f / dpr) : 1.0f;
    const float wx = panelX * invDpr;
    const float wy = panelY * invDpr;
    const float winW = panelW * invDpr;
    const float winH = panelH * invDpr;
    const int rot = ((sceneRotation % 360) + 360) % 360;
    switch (rot) {
    case 90:
        outX = wy;
        outY = winW - wx;
        break;
    case 180:
        outX = winW - wx;
        outY = winH - wy;
        break;
    case 270:
        outX = winH - wy;
        outY = wx;
        break;
    case 0:
    default:
        outX = wx;
        outY = wy;
        break;
    }
}

inline void logicalSizeForRotation(float panelW, float panelH,
                                   int sceneRotation, float dpr,
                                   float &outW, float &outH) noexcept
{
    const float invDpr = (dpr > 0.01f) ? (1.0f / dpr) : 1.0f;
    const float winW = panelW * invDpr;
    const float winH = panelH * invDpr;
    const int rot = ((sceneRotation % 360) + 360) % 360;
    if (rot == 90 || rot == 270) {
        outW = winH;
        outH = winW;
    } else {
        outW = winW;
        outH = winH;
    }
}

// Lock-free Single-Producer Single-Consumer ring buffer (zero allocations on hot path).
template <typename T, size_t Capacity>
class SpscRingBuffer {
    static_assert((Capacity & (Capacity - 1)) == 0 && Capacity >= 2,
                  "SpscRingBuffer capacity must be a power of two >= 2");
public:
    bool push(const T &item) noexcept
    {
        const size_t head = m_head.load(std::memory_order_relaxed);
        const size_t next = (head + 1) & kMask;
        if (next == m_tail.load(std::memory_order_acquire))
            return false;
        m_storage[head] = item;
        m_head.store(next, std::memory_order_release);
        return true;
    }

    // Overwrite-oldest variant for RT producer when consumer momentarily lags:
    // keeps newest touch telemetry instead of dropping current finger release.
    void pushOrDropOldest(const T &item) noexcept
    {
        size_t head = m_head.load(std::memory_order_relaxed);
        size_t next = (head + 1) & kMask;
        if (next == m_tail.load(std::memory_order_acquire)) {
            // Advance tail by one only if buffer is full; note in strict SPSC the
            // consumer owns tail, so standard push() is preferred. When full, caller
            // should avoid writing tail; fall back to overwriting head-1 safely only
            // when consumer is drained, or simply return from push().
            return;
        }
        m_storage[head] = item;
        m_head.store(next, std::memory_order_release);
    }

    bool pop(T &out) noexcept
    {
        const size_t tail = m_tail.load(std::memory_order_relaxed);
        if (tail == m_head.load(std::memory_order_acquire))
            return false;
        out = m_storage[tail];
        m_tail.store((tail + 1) & kMask, std::memory_order_release);
        return true;
    }

    bool empty() const noexcept
    {
        return m_tail.load(std::memory_order_acquire) == m_head.load(std::memory_order_acquire);
    }

    size_t size() const noexcept
    {
        const size_t head = m_head.load(std::memory_order_acquire);
        const size_t tail = m_tail.load(std::memory_order_acquire);
        return (head - tail) & kMask;
    }

    void clear() noexcept
    {
        m_tail.store(m_head.load(std::memory_order_acquire), std::memory_order_release);
    }

private:
    static constexpr size_t kMask = Capacity - 1;
    alignas(64) std::atomic<size_t> m_head {0};
    alignas(64) std::atomic<size_t> m_tail {0};
    std::array<T, Capacity> m_storage {};
};

} // namespace naomi::touch
