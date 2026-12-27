#include "velocity_tracker.h"

#include <algorithm>
#include <cmath>

namespace naomi::touch {

void Lsq2VelocityTracker::clear() noexcept
{
    for (auto &tr : m_tracks) {
        tr.id = -1;
        tr.count = 0;
        tr.index = 0;
    }
}

void Lsq2VelocityTracker::clearPointer(int32_t pointerId) noexcept
{
    for (auto &tr : m_tracks) {
        if (tr.id == pointerId) {
            tr.id = -1;
            tr.count = 0;
            tr.index = 0;
            return;
        }
    }
}

const Lsq2VelocityTracker::PointerTrack *Lsq2VelocityTracker::findTrack(int32_t pointerId) const noexcept
{
    for (const auto &tr : m_tracks) {
        if (tr.id == pointerId)
            return &tr;
    }
    return nullptr;
}

Lsq2VelocityTracker::PointerTrack *Lsq2VelocityTracker::findOrCreateTrack(int32_t pointerId) noexcept
{
    PointerTrack *empty = nullptr;
    for (auto &tr : m_tracks) {
        if (tr.id == pointerId)
            return &tr;
        if (tr.id < 0 && !empty)
            empty = &tr;
    }
    if (!empty)
        empty = &m_tracks[0];
    empty->id = pointerId;
    empty->count = 0;
    empty->index = 0;
    return empty;
}

void Lsq2VelocityTracker::addMovement(int32_t pointerId, int64_t timestampNs, float x, float y) noexcept
{
    if (pointerId < 0)
        return;
    PointerTrack *tr = findOrCreateTrack(pointerId);

    // If timestamp didn't advance (duplicate SYN_REPORT), overwrite newest sample cleanly.
    if (tr->count > 0) {
        const int lastIdx = (tr->index + kHistorySize - 1) % kHistorySize;
        if (tr->samples[size_t(lastIdx)].timeNs == timestampNs) {
            tr->samples[size_t(lastIdx)].x = x;
            tr->samples[size_t(lastIdx)].y = y;
            return;
        }
        if (timestampNs < tr->samples[size_t(lastIdx)].timeNs) {
            tr->count = 0;
            tr->index = 0;
        }
    }

    tr->samples[size_t(tr->index)] = Sample{timestampNs, x, y};
    tr->index = (tr->index + 1) % kHistorySize;
    if (tr->count < kHistorySize)
        ++tr->count;
}

// Weighted least-squares polynomial fit:
// Degree 2: y(t) = c0 + c1*t + c2*t^2  -> velocity at t=0 is c1.
// Degree 1 (fallback when n == 2 or degenerate): y(t) = c0 + c1*t -> velocity is c1.
float Lsq2VelocityTracker::solveAxisVelocity(const float *t, const float *y, const float *w, int n) noexcept
{
    if (n < 2)
        return 0.0f;

    if (n == 2) {
        const float dt = t[0] - t[1]; // t[0] == 0, t[1] < 0
        if (std::fabs(dt) < 1e-6f)
            return 0.0f;
        return (y[0] - y[1]) / dt;
    }

    // Build symmetric 3x3 normal matrix A = X^T W X and vector b = X^T W y
    // for basis [1, t, t^2].
    double s0 = 0, s1 = 0, s2 = 0, s3 = 0, s4 = 0;
    double b0 = 0, b1 = 0, b2 = 0;

    for (int i = 0; i < n; ++i) {
        const double ti = double(t[i]);
        const double yi = double(y[i]);
        const double wi = double(w[i]);
        const double t2 = ti * ti;
        s0 += wi;
        s1 += wi * ti;
        s2 += wi * t2;
        s3 += wi * t2 * ti;
        s4 += wi * t2 * t2;

        b0 += wi * yi;
        b1 += wi * ti * yi;
        b2 += wi * t2 * yi;
    }

    // Solve 3x3 system via Gaussian elimination with partial pivoting.
    double m[3][4] = {
        {s0, s1, s2, b0},
        {s1, s2, s3, b1},
        {s2, s3, s4, b2},
    };

    bool singular = false;
    for (int col = 0; col < 3; ++col) {
        int pivot = col;
        double maxVal = std::fabs(m[col][col]);
        for (int r = col + 1; r < 3; ++r) {
            const double v = std::fabs(m[r][col]);
            if (v > maxVal) {
                maxVal = v;
                pivot = r;
            }
        }
        if (maxVal < 1e-12) {
            singular = true;
            break;
        }
        if (pivot != col) {
            for (int c = col; c < 4; ++c)
                std::swap(m[col][c], m[pivot][c]);
        }
        const double invDiag = 1.0 / m[col][col];
        for (int r = col + 1; r < 3; ++r) {
            const double factor = m[r][col] * invDiag;
            for (int c = col + 1; c < 4; ++c)
                m[r][c] -= factor * m[col][c];
        }
    }

    if (!singular) {
        const double c2 = m[2][3] / m[2][2];
        const double c1 = (m[1][3] - m[1][2] * c2) / m[1][1];
        if (std::isfinite(c1))
            return float(c1);
    }

    // Fallback to weighted linear regression (degree 1).
    const double det = s0 * s2 - s1 * s1;
    if (std::fabs(det) < 1e-12)
        return 0.0f;
    const double c1 = (s0 * b1 - s1 * b0) / det;
    return std::isfinite(c1) ? float(c1) : 0.0f;
}

Lsq2VelocityTracker::Velocity Lsq2VelocityTracker::computeVelocity(int32_t pointerId, int64_t nowNs, float maxVelocity) const noexcept
{
    const PointerTrack *tr = findTrack(pointerId);
    if (!tr || tr->count < 2)
        return {};

    std::array<float, kHistorySize> t {};
    std::array<float, kHistorySize> xs {};
    std::array<float, kHistorySize> ys {};
    std::array<float, kHistorySize> ws {};

    const int newestIdx = (tr->index + kHistorySize - 1) % kHistorySize;
    const Sample &newest = tr->samples[size_t(newestIdx)];

    // Enforce pause cutoff against the release/query timestamp: evdev omits frames during
    // stationary holds, so lifting after pausing >= kAssumeStoppedNs must yield zero velocity.
    if (nowNs > 0 && (nowNs - newest.timeNs) > kAssumeStoppedNs)
        return {};

    int n = 0;
    int64_t prevTimeNs = newest.timeNs;

    for (int i = 0; i < tr->count; ++i) {
        const int idx = (newestIdx - i + kHistorySize) % kHistorySize;
        const Sample &s = tr->samples[size_t(idx)];
        const int64_t ageNs = newest.timeNs - s.timeNs;
        const int64_t deltaNs = prevTimeNs - s.timeNs;
        if (ageNs > kHorizonNs || deltaNs > kAssumeStoppedNs)
            break;

        const float ageSec = float(ageNs) * 1e-9f;
        t[size_t(n)] = -ageSec; // tau <= 0
        xs[size_t(n)] = s.x;
        ys[size_t(n)] = s.y;
        // Exponential recency weight favoring recent samples while suppressing single-sample lift noise.
        ws[size_t(n)] = std::exp(-ageSec * 10.0f);
        ++n;
        prevTimeNs = s.timeNs;
    }

    if (n < 2)
        return {};

    float vx = solveAxisVelocity(t.data(), xs.data(), ws.data(), n);
    float vy = solveAxisVelocity(t.data(), ys.data(), ws.data(), n);

    const float cap = std::max(1.0f, maxVelocity);
    vx = std::clamp(vx, -cap, cap);
    vy = std::clamp(vy, -cap, cap);
    return {vx, vy};
}

} // namespace naomi::touch
