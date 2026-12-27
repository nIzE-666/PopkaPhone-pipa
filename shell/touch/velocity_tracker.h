#pragma once

#include <array>
#include <cstdint>

namespace naomi::touch {

// Android LeastSquaresVelocityTrackerStrategy (degree 2 weighted polynomial fit).
// Fits x(tau) = a*tau^2 + b*tau + c over the last 90 ms window (with 40 ms pause cutoff),
// returning instantaneous release velocity v = b (in dp/s) without last-frame lift spikes.
class Lsq2VelocityTracker {
public:
    static constexpr int kHistorySize = 20;
    static constexpr int kMaxPointers = 10;
    static constexpr int64_t kHorizonNs = 90'000'000;      // 90 ms window
    static constexpr int64_t kAssumeStoppedNs = 40'000'000; // 40 ms gap cutoff
    static constexpr float kMaxVelocity = 8000.0f;         // dp/s safety clamp

    struct Velocity {
        float vx = 0.0f;
        float vy = 0.0f;
    };

    Lsq2VelocityTracker() = default;

    void clear() noexcept;
    void clearPointer(int32_t pointerId) noexcept;
    void addMovement(int32_t pointerId, int64_t timestampNs, float x, float y) noexcept;
    Velocity computeVelocity(int32_t pointerId, int64_t nowNs = 0, float maxVelocity = kMaxVelocity) const noexcept;

private:
    struct Sample {
        int64_t timeNs = 0;
        float x = 0.0f;
        float y = 0.0f;
    };

    struct PointerTrack {
        int32_t id = -1;
        int count = 0;
        int index = 0; // next write slot in ring
        std::array<Sample, kHistorySize> samples {};
    };

    const PointerTrack *findTrack(int32_t pointerId) const noexcept;
    PointerTrack *findOrCreateTrack(int32_t pointerId) noexcept;
    static float solveAxisVelocity(const float *t, const float *v, const float *w, int n) noexcept;

    std::array<PointerTrack, kMaxPointers> m_tracks {};
};

} // namespace naomi::touch
