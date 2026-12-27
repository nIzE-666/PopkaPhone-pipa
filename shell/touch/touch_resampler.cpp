#include "touch_resampler.h"

#include <algorithm>
#include <cmath>

namespace naomi::touch {

void TouchResampler::setFallbackRefreshHz(double hz) noexcept
{
    if (hz >= 15.0 && hz <= 240.0)
        m_fallbackPeriodNs = int64_t(1'000'000'000.0 / hz);
}

void TouchResampler::reset() noexcept
{
    m_hasLatest = false;
    m_latest = {};
    m_tracks = {};
}

void TouchResampler::addFrame(const TouchFrame &frame) noexcept
{
    m_latest = frame;
    m_hasLatest = true;

    for (int i = 0; i < kMaxTouchSlots; ++i) {
        const auto &slot = frame.points[size_t(i)];
        auto &tr = m_tracks[size_t(i)];

        if (!slot.active || slot.rejected) {
            tr.trackingId = -1;
            tr.count = 0;
            continue;
        }

        if (slot.down || tr.trackingId != slot.trackingId) {
            tr.trackingId = slot.trackingId;
            tr.count = 0;
        }

        const PointSample sample {
            frame.timestampNs,
            slot.x,
            slot.y,
            slot.panelX,
            slot.panelY,
            slot.pressure
        };

        if (tr.count > 0 && tr.samples[size_t(tr.count - 1)].timestampNs == frame.timestampNs) {
            tr.samples[size_t(tr.count - 1)] = sample;
            continue;
        }

        if (tr.count < kSlotHistory) {
            tr.samples[size_t(tr.count++)] = sample;
        } else {
            for (int k = 1; k < kSlotHistory; ++k)
                tr.samples[size_t(k - 1)] = tr.samples[size_t(k)];
            tr.samples[kSlotHistory - 1] = sample;
        }
    }
}

int64_t TouchResampler::computeSampleTimeNs() const noexcept
{
    const int64_t nowNs = monotonicNowNs();
    int64_t lastVsyncNs = 0;
    int64_t periodNs = 0;

    if (m_vsyncFn)
        m_vsyncFn(&lastVsyncNs, &periodNs);

    if (periodNs <= 1'000'000 || periodNs > 100'000'000)
        periodNs = m_fallbackPeriodNs;

    if (lastVsyncNs <= 0 || std::llabs(nowNs - lastVsyncNs) > 500'000'000LL) {
        // Fallback when HWC2 VSync timestamp is unavailable or stale: align just behind now
        // so 240 Hz touch history brackets the target timestamp cleanly.
        return nowNs - m_resampleOffsetNs;
    }

    // Align to the VSync anchor with m_resampleOffsetNs lead-time:
    // consecutive frames step cleanly by 1.0 * periodNs while staying strictly inside the
    // 8-slot (~29 ms @ 240 Hz) history window across 30/60/90/120/144 Hz VRR transitions.
    int64_t frameVsyncNs = lastVsyncNs;
    if (frameVsyncNs <= nowNs) {
        frameVsyncNs += ((nowNs - frameVsyncNs) / periodNs) * periodNs;
    } else {
        const int64_t backSteps = (frameVsyncNs - nowNs + periodNs - 1) / periodNs;
        frameVsyncNs -= backSteps * periodNs;
    }

    const int64_t nextTargetNs = frameVsyncNs + periodNs - m_resampleOffsetNs;
    const int64_t currTargetNs = frameVsyncNs - m_resampleOffsetNs;
    int64_t targetNs = (nextTargetNs <= nowNs) ? nextTargetNs : currTargetNs;
    const int64_t minFreshNs = nowNs - std::max<int64_t>(m_resampleOffsetNs, 16'000'000LL);
    if (targetNs < minFreshNs)
        targetNs = nowNs - m_resampleOffsetNs;
    return targetNs;
}

void TouchResampler::interpolateSlot(const SlotTrack &tr, int64_t sampleTimeNs, TouchSlot &slot) noexcept
{
    if (tr.count < 2)
        return;

    const auto &newest = tr.samples[size_t(tr.count - 1)];

    // Case 1: sampleTimeNs falls inside history -> exact linear interpolation.
    if (sampleTimeNs <= newest.timestampNs) {
        for (int i = tr.count - 1; i > 0; --i) {
            const auto &s1 = tr.samples[size_t(i)];
            const auto &s0 = tr.samples[size_t(i - 1)];
            if (sampleTimeNs >= s0.timestampNs && sampleTimeNs <= s1.timestampNs) {
                const int64_t dt = s1.timestampNs - s0.timestampNs;
                if (dt > 0) {
                    const float alpha = float(double(sampleTimeNs - s0.timestampNs) / double(dt));
                    slot.x = s0.x + alpha * (s1.x - s0.x);
                    slot.y = s0.y + alpha * (s1.y - s0.y);
                    slot.panelX = s0.panelX + alpha * (s1.panelX - s0.panelX);
                    slot.panelY = s0.panelY + alpha * (s1.panelY - s0.panelY);
                    slot.pressure = s0.pressure + alpha * (s1.pressure - s0.pressure);
                }
                return;
            }
        }
        // Older than oldest sample: keep oldest.
        const auto &oldest = tr.samples[0];
        slot.x = oldest.x;
        slot.y = oldest.y;
        slot.panelX = oldest.panelX;
        slot.panelY = oldest.panelY;
        slot.pressure = oldest.pressure;
        return;
    }

    // Case 2: sampleTimeNs is ahead of newest -> bounded linear extrapolation
    // (clamped to kMaxExtrapolationNs = 4 ms and <= 0.5x of previous sample interval;
    // bail out only if the finger sample is stale by > 3x kMaxExtrapolationNs = 12 ms).
    const int64_t aheadNs = sampleTimeNs - newest.timestampNs;
    if (aheadNs <= 0 || aheadNs > kMaxExtrapolationNs * 3)
        return;

    const int64_t clampedAheadNs = std::min(aheadNs, kMaxExtrapolationNs);

    const auto &prev = tr.samples[size_t(tr.count - 2)];
    const int64_t prevDt = newest.timestampNs - prev.timestampNs;
    if (prevDt <= 500'000 || prevDt > 25'000'000) // require valid 0.5..25 ms interval
        return;

    const float alpha = std::min(0.5f, float(double(clampedAheadNs) / double(prevDt)));
    const float dx = std::clamp(alpha * (newest.x - prev.x), -24.0f, 24.0f);
    const float dy = std::clamp(alpha * (newest.y - prev.y), -24.0f, 24.0f);
    const float dpx = std::clamp(alpha * (newest.panelX - prev.panelX), -48.0f, 48.0f);
    const float dpy = std::clamp(alpha * (newest.panelY - prev.panelY), -48.0f, 48.0f);
    slot.x = newest.x + dx;
    slot.y = newest.y + dy;
    slot.panelX = std::max(0.0f, newest.panelX + dpx);
    slot.panelY = std::max(0.0f, newest.panelY + dpy);
}

bool TouchResampler::sampleAt(int64_t sampleTimeNs, TouchFrame &out) const noexcept
{
    if (!m_hasLatest)
        return false;

    out = m_latest;
    const int64_t aheadNs = sampleTimeNs - m_latest.timestampNs;
    if (aheadNs > 0 && aheadNs <= kMaxExtrapolationNs)
        out.timestampNs = sampleTimeNs;
    else if (aheadNs > kMaxExtrapolationNs && aheadNs <= kMaxExtrapolationNs * 3)
        out.timestampNs = m_latest.timestampNs + kMaxExtrapolationNs;
    else if (sampleTimeNs <= m_latest.timestampNs && sampleTimeNs > m_latest.timestampNs - 25'000'000LL)
        out.timestampNs = sampleTimeNs;
    else
        out.timestampNs = m_latest.timestampNs;

    for (int i = 0; i < kMaxTouchSlots; ++i) {
        auto &slot = out.points[size_t(i)];
        const auto &tr = m_tracks[size_t(i)];
        // Resampled frames represent continuous motion only — never synthesize down/up edges!
        slot.down = false;
        slot.up = false;
        if (slot.active && !slot.rejected && tr.trackingId == slot.trackingId && tr.count >= 2)
            interpolateSlot(tr, sampleTimeNs, slot);
    }
    return true;
}

} // namespace naomi::touch
