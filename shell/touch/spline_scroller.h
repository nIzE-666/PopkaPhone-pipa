#pragma once

#include <array>
#include <cstdint>

namespace naomi::touch {

// Android SplineOverScroller physical deceleration curve (1D axis + 2D wrapper).
// Produces natural inertia on finger release and instant catch-to-stop on re-touch.
class SplineScroller1D {
public:
    static constexpr float kDefaultFriction = 0.015f;
    static constexpr float kDefaultDpi = 309.0f; // Xiaomi Pad 6 11" 2880x1800

    explicit SplineScroller1D(float dpi = kDefaultDpi, float friction = kDefaultFriction) noexcept;

    void setFriction(float friction) noexcept;
    void setDpi(float dpi) noexcept;

    // Launch a fling starting at `startPos` with velocity `velocityDpPerSec` (dp/s).
    void fling(float startPos, float velocityDpPerSec, int64_t nowNs) noexcept;

    // Advance simulation to `nowNs`. Returns delta since previous tick and updates position.
    float advance(int64_t nowNs) noexcept;

    // Instant catch-to-stop (e.g. user touches screen during fling).
    void stop() noexcept;

    bool isFinished() const noexcept { return m_finished; }
    float position() const noexcept { return m_currentPos; }
    float velocity() const noexcept { return m_currentVel; }
    float finalPosition() const noexcept { return m_finalPos; }
    int64_t durationNs() const noexcept { return m_durationNs; }

private:
    static constexpr int kNbSamples = 100;
    static const std::array<float, kNbSamples + 1> &splinePositionTable() noexcept;

    void recomputePhysicalCoeff() noexcept;
    double getSplineDeceleration(float velocity) const noexcept;
    double getSplineFlingDistance(float velocity) const noexcept;
    int64_t getSplineFlingDurationNs(float velocity) const noexcept;

    float m_dpi = kDefaultDpi;
    float m_friction = kDefaultFriction;
    float m_physicalCoeff = 1.0f;

    bool m_finished = true;
    int64_t m_startTimeNs = 0;
    int64_t m_durationNs = 0;
    float m_startPos = 0.0f;
    float m_currentPos = 0.0f;
    float m_finalPos = 0.0f;
    float m_startVel = 0.0f;
    float m_currentVel = 0.0f;
    float m_distance = 0.0f;
};

class SplineScroller2D {
public:
    explicit SplineScroller2D(float dpi = SplineScroller1D::kDefaultDpi,
                              float friction = SplineScroller1D::kDefaultFriction) noexcept
        : m_x(dpi, friction), m_y(dpi, friction)
    {
    }

    struct Delta {
        float dx = 0.0f;
        float dy = 0.0f;
    };

    void setFriction(float friction) noexcept
    {
        m_x.setFriction(friction);
        m_y.setFriction(friction);
    }

    void fling(float vx, float vy, int64_t nowNs) noexcept
    {
        m_x.fling(0.0f, vx, nowNs);
        m_y.fling(0.0f, vy, nowNs);
    }

    Delta advance(int64_t nowNs) noexcept
    {
        return {m_x.advance(nowNs), m_y.advance(nowNs)};
    }

    void stop() noexcept
    {
        m_x.stop();
        m_y.stop();
    }

    bool isFinished() const noexcept
    {
        return m_x.isFinished() && m_y.isFinished();
    }

    float velocityX() const noexcept { return m_x.velocity(); }
    float velocityY() const noexcept { return m_y.velocity(); }

private:
    SplineScroller1D m_x;
    SplineScroller1D m_y;
};

} // namespace naomi::touch
