#pragma once

#include "touch_types.h"

#include <array>
#include <cstdint>

namespace naomi::touch {

// VSync-aligned touch resampler eliminating 240 Hz touch <-> 120/144 Hz display phase beat.
//
// Queries the HWC2 VSync anchor via dynamic platformFunction `"naomi_last_vsync_ns"`
// (with safe fallback to CLOCK_MONOTONIC and 1e9 / refreshHz when unavailable).
// Computes target sample time t_s = t_next_vsync - 2.5 ms:
// - Linear interpolation when t0 <= t_s <= t1.
// - Bounded linear extrapolation (max 4.0 ms, max 0.5x previous interval) when t0 < t_s.
class TouchResampler {
public:
    static constexpr int kSlotHistory = 8;

    TouchResampler() = default;

    void setVsyncCallback(LastVsyncNsFn fn) noexcept { m_vsyncFn = fn; }
    void setFallbackRefreshHz(double hz) noexcept;
    void setResampleOffsetNs(int64_t offsetNs) noexcept { m_resampleOffsetNs = offsetNs; }

    void reset() noexcept;

    // Feed raw (post-PalmRejector) frames drained from the SPSC ring buffer.
    void addFrame(const TouchFrame &frame) noexcept;

    // Compute the ideal sample timestamp for the upcoming display frame.
    int64_t computeSampleTimeNs() const noexcept;

    // Produce a resampled TouchFrame evaluated at `sampleTimeNs` (defaults to computeSampleTimeNs()).
    bool sampleAt(int64_t sampleTimeNs, TouchFrame &out) const noexcept;
    bool sampleForNextVsync(TouchFrame &out) const noexcept { return sampleAt(computeSampleTimeNs(), out); }

    bool hasFrames() const noexcept { return m_hasLatest; }

private:
    struct PointSample {
        int64_t timestampNs = 0;
        float x = 0.0f;
        float y = 0.0f;
        float panelX = 0.0f;
        float panelY = 0.0f;
        float pressure = 0.0f;
    };

    struct SlotTrack {
        int32_t trackingId = -1;
        int count = 0;
        std::array<PointSample, kSlotHistory> samples {}; // chronological: [count-1] is newest
    };

    static void interpolateSlot(const SlotTrack &tr, int64_t sampleTimeNs, TouchSlot &slot) noexcept;

    LastVsyncNsFn m_vsyncFn = nullptr;
    int64_t m_fallbackPeriodNs = 8'333'333; // 120 Hz default
    int64_t m_resampleOffsetNs = kDefaultResampleOffsetNs;
    bool m_hasLatest = false;
    TouchFrame m_latest {};
    std::array<SlotTrack, kMaxTouchSlots> m_tracks {};
};

} // namespace naomi::touch
