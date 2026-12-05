#pragma once

#include "touch_types.h"

#include <array>
#include <cstdint>

namespace naomi::touch {

// Palm, accidental bezel-grip, and stylus-priority wrist rejection.
//
// Rules (tuned for Xiaomi Pad 6 NVTCapacitiveTouchScreen):
// 1. Hardware palm sensor (/sys/class/touch/touch_dev/palm_sensor) -> reject all fingers.
// 2. Contact area filter: ABS_MT_TOUCH_MAJOR > maxTouchMajor (default 42) or rapid
//    >2.5x area expansion within 25 ms -> mark slot rejected.
// 3. Thumb Grip Zone: stationary touches within 14 dp of the long bezel edges that do
//    not move beyond 6 dp for > 180 ms are suppressed as grip without blocking multi-touch
//    from the other hand.
// 4. Stylus Priority: while NVTCapacitivePen reports hover or tip contact, new finger
//    contacts are rejected so resting wrist never causes spurious input.
class PalmRejector {
public:
    struct Config {
        // Calibrated for Xiaomi Pad 6 NVTCapacitiveTouchScreen (ABS_MT_TOUCH_MAJOR 0..255):
        // normal thumbs/fingers stay well below 120; real palm contact exceeds 120 or spikes >= 80.
        float maxTouchMajor = 120.0f;
        float growthRatioThreshold = 3.0f;
        float growthMinMajor = 80.0f;
        int64_t growthWindowNs = 25'000'000;     // 25 ms
        float gripEdgeDp = 10.0f;
        float gripMoveSlopDp = 6.0f;
        int64_t gripHoldNs = 260'000'000;        // 260 ms (only when another finger is active)
        int64_t palmPollIntervalNs = 100'000'000; // 100 ms sysfs check cadence via cached fd
        bool readSysfsPalmSensor = true;
    };

    PalmRejector();
    explicit PalmRejector(const Config &cfg);
    ~PalmRejector();

    PalmRejector(const PalmRejector &) = delete;
    PalmRejector &operator=(const PalmRejector &) = delete;

    void setLogicalSize(float widthDp, float heightDp) noexcept;
    void setConfig(const Config &cfg) noexcept { m_cfg = cfg; }
    void reset() noexcept;

    // Filters `frame` in place, setting `slot.rejected = true` for suppressed slots and
    // returning true if any previously active slot became newly rejected on this frame
    // (signaling the router to cancel that touch if already forwarded).
    bool filter(TouchFrame &frame) noexcept;

    bool palmSensorActive() const noexcept { return m_palmSensorActive; }

private:
    struct SlotHistory {
        int32_t trackingId = -1;
        int64_t downTimeNs = 0;
        int64_t prevTimeNs = 0;
        float downX = 0.0f;
        float downY = 0.0f;
        float baselineMajor = 0.0f;
        bool inGripZone = false;
        bool movedOutOfGrip = false;
        bool rejected = false;
    };

    void pollPalmSensor(int64_t nowNs) noexcept;
    bool isInLongEdgeGripZone(float x, float y) const noexcept;

    Config m_cfg {};
    float m_widthDp = 1440.0f;
    float m_heightDp = 900.0f;
    int64_t m_lastPalmPollNs = 0;
    int m_palmSensorFd = -1;
    bool m_palmSensorActive = false;
    bool m_palmSensorMissing = false;
    std::array<SlotHistory, kMaxTouchSlots> m_hist {};
};

} // namespace naomi::touch
