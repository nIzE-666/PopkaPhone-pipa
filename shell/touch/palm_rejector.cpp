#include "palm_rejector.h"

#include <cmath>

#if defined(__linux__)
#include <fcntl.h>
#include <unistd.h>
#endif

namespace naomi::touch {

namespace {
constexpr const char kPalmSensorPath[] = "/sys/class/touch/touch_dev/palm_sensor";
}

PalmRejector::PalmRejector() = default;

PalmRejector::PalmRejector(const Config &cfg)
    : m_cfg(cfg)
{
}

PalmRejector::~PalmRejector()
{
#if defined(__linux__)
    if (m_palmSensorFd >= 0) {
        ::close(m_palmSensorFd);
        m_palmSensorFd = -1;
    }
#endif
}

void PalmRejector::setLogicalSize(float widthDp, float heightDp) noexcept
{
    if (widthDp > 0.0f)
        m_widthDp = widthDp;
    if (heightDp > 0.0f)
        m_heightDp = heightDp;
}

void PalmRejector::reset() noexcept
{
    m_hist = {};
    m_palmSensorActive = false;
}

void PalmRejector::pollPalmSensor(int64_t nowNs) noexcept
{
#if !defined(__linux__)
    (void)nowNs;
    m_palmSensorActive = false;
#else
    if (!m_cfg.readSysfsPalmSensor || m_palmSensorMissing)
        return;
    if (m_lastPalmPollNs != 0 && (nowNs - m_lastPalmPollNs) < m_cfg.palmPollIntervalNs)
        return;
    m_lastPalmPollNs = nowNs;

    if (m_palmSensorFd < 0) {
        m_palmSensorFd = ::open(kPalmSensorPath, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (m_palmSensorFd < 0) {
            m_palmSensorMissing = true;
            m_palmSensorActive = false;
            return;
        }
    }
    char buf[16] = {};
    const ssize_t n = ::pread(m_palmSensorFd, buf, sizeof(buf) - 1, 0);
    if (n < 0) {
        ::close(m_palmSensorFd);
        m_palmSensorFd = -1;
        m_palmSensorActive = false;
        return;
    }
    m_palmSensorActive = (n > 0 && buf[0] == '1');
#endif
}

bool PalmRejector::isInLongEdgeGripZone(float x, float y) const noexcept
{
    const float edge = m_cfg.gripEdgeDp;
    // Exclude the top/bottom gesture strips so edge-grip suppression never eats top shade or bottom home drags.
    if (y < 48.0f || y > (m_heightDp - 48.0f))
        return false;
    return x <= edge || x >= (m_widthDp - edge);
}

bool PalmRejector::filter(TouchFrame &frame) noexcept
{
    pollPalmSensor(frame.timestampNs);
    if (m_palmSensorActive)
        frame.palmSensorActive = true;

    const bool stylusPriority = frame.stylusHover || frame.stylusDown;
    bool newlyRejected = false;
    int validActiveCount = 0;

    int rawActiveFingers = 0;
    for (const auto &s : frame.points) {
        if (s.active && !s.isStylus)
            ++rawActiveFingers;
    }

    for (int i = 0; i < kMaxTouchSlots; ++i) {
        auto &slot = frame.points[size_t(i)];
        auto &h = m_hist[size_t(i)];

        if (!slot.active) {
            if (slot.up && h.rejected)
                slot.rejected = true;
            h = {};
            continue;
        }

        // Stylus itself is never rejected as a palm.
        if (slot.isStylus) {
            slot.rejected = false;
            ++validActiveCount;
            continue;
        }

        const bool isNew = slot.down || (h.trackingId != slot.trackingId);
        if (isNew) {
            h = {};
            h.trackingId = slot.trackingId;
            h.downTimeNs = frame.timestampNs;
            h.prevTimeNs = frame.timestampNs;
            h.downX = slot.x;
            h.downY = slot.y;
            h.baselineMajor = slot.touchMajor;
            h.inGripZone = isInLongEdgeGripZone(slot.x, slot.y);
            h.movedOutOfGrip = false;
            h.rejected = false;

            if (stylusPriority || frame.palmSensorActive || slot.touchMajor > m_cfg.maxTouchMajor)
                h.rejected = true;
        }

        const bool wasRejected = h.rejected;

        // 1. Hardware palm sensor or stylus active.
        if (frame.palmSensorActive || (stylusPriority && isNew))
            h.rejected = true;

        // 2. Contact major diameter or rapid area spike (tuned for NVT 0..255 scale).
        if (!h.rejected && slot.touchMajor > m_cfg.maxTouchMajor)
            h.rejected = true;

        if (!h.rejected && !isNew && h.baselineMajor > 8.0f
            && (frame.timestampNs - h.downTimeNs) <= m_cfg.growthWindowNs
            && slot.touchMajor >= h.baselineMajor * m_cfg.growthRatioThreshold
            && slot.touchMajor >= m_cfg.growthMinMajor) {
            h.rejected = true;
        }

        // 3. Thumb Grip Zone: only suppress a resting bezel thumb when another finger is
        //    actively interacting elsewhere on the display (never cancel a lone finger!).
        if (!h.rejected && h.inGripZone && !h.movedOutOfGrip) {
            const float dx = slot.x - h.downX;
            const float dy = slot.y - h.downY;
            if ((dx * dx + dy * dy) > (m_cfg.gripMoveSlopDp * m_cfg.gripMoveSlopDp)) {
                h.movedOutOfGrip = true;
            } else if (rawActiveFingers >= 2 && (frame.timestampNs - h.downTimeNs) >= m_cfg.gripHoldNs) {
                h.rejected = true;
            }
        }

        h.prevTimeNs = frame.timestampNs;
        slot.rejected = h.rejected;
        if (h.rejected && !wasRejected)
            newlyRejected = true;
        if (!slot.rejected)
            ++validActiveCount;
    }

    frame.activeCount = validActiveCount;
    return newlyRejected;
}

} // namespace naomi::touch
