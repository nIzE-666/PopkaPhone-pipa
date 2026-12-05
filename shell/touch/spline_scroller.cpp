#include "spline_scroller.h"

#include <algorithm>
#include <cmath>

namespace naomi::touch {

namespace {
constexpr float kInflexion = 0.35f;
constexpr float kStartTension = 0.5f;
constexpr float kEndTension = 1.0f;
constexpr float kP1 = kStartTension * kInflexion;
constexpr float kP2 = 1.0f - kEndTension * (1.0f - kInflexion);
constexpr float kGravityEarth = 9.80665f;
constexpr float kMinFlingVelocity = 45.0f; // dp/s

// ln(0.78) / ln(0.9) ≈ 2.3582018
inline double decelerationRate() noexcept
{
    static const double kRate = std::log(0.78) / std::log(0.9);
    return kRate;
}
} // namespace

const std::array<float, SplineScroller1D::kNbSamples + 1> &SplineScroller1D::splinePositionTable() noexcept
{
    static const std::array<float, kNbSamples + 1> table = [] {
        std::array<float, kNbSamples + 1> pos {};
        float xMin = 0.0f;
        for (int i = 0; i < kNbSamples; ++i) {
            const float alpha = float(i) / float(kNbSamples);
            float xMax = 1.0f;
            float x = 0.0f;
            float tx = 0.0f;
            float coef = 0.0f;
            for (int iter = 0; iter < 32; ++iter) {
                x = xMin + (xMax - xMin) * 0.5f;
                coef = 3.0f * x * (1.0f - x);
                tx = coef * ((1.0f - x) * kP1 + x * kP2) + x * x * x;
                if (std::fabs(tx - alpha) < 1e-5f)
                    break;
                if (tx > alpha)
                    xMax = x;
                else
                    xMin = x;
            }
            pos[size_t(i)] = coef * ((1.0f - x) * kStartTension + x) + x * x * x;
        }
        pos[kNbSamples] = 1.0f;
        return pos;
    }();
    return table;
}

SplineScroller1D::SplineScroller1D(float dpi, float friction) noexcept
    : m_dpi(dpi)
    , m_friction(friction)
{
    recomputePhysicalCoeff();
}

void SplineScroller1D::setFriction(float friction) noexcept
{
    if (friction > 0.001f)
        m_friction = friction;
}

void SplineScroller1D::setDpi(float dpi) noexcept
{
    if (dpi > 40.0f) {
        m_dpi = dpi;
        recomputePhysicalCoeff();
    }
}

void SplineScroller1D::recomputePhysicalCoeff() noexcept
{
    // Android formula: g (m/s^2) * 39.37 (in/m) * ppi * 0.84 (look & feel tuning),
    // converted to logical dp by scaling against baseline 160 dpi (or panel density ~2.0).
    // At 309 PPI and DPR 2.0, 1 dp ≈ 154.5 px/in.
    const float logicalPpi = m_dpi * 0.5f;
    m_physicalCoeff = kGravityEarth * 39.37f * logicalPpi * 0.84f;
}

double SplineScroller1D::getSplineDeceleration(float velocity) const noexcept
{
    return std::log(double(kInflexion) * double(std::fabs(velocity)) / double(m_friction * m_physicalCoeff));
}

double SplineScroller1D::getSplineFlingDistance(float velocity) const noexcept
{
    const double l = getSplineDeceleration(velocity);
    const double decelRate = decelerationRate();
    const double decelMinusOne = decelRate - 1.0;
    return double(m_friction * m_physicalCoeff) * std::exp(decelRate / decelMinusOne * l);
}

int64_t SplineScroller1D::getSplineFlingDurationNs(float velocity) const noexcept
{
    const double l = getSplineDeceleration(velocity);
    const double decelMinusOne = decelerationRate() - 1.0;
    const double seconds = std::exp(l / decelMinusOne);
    return std::clamp<int64_t>(int64_t(seconds * 1'000'000'000.0), 50'000'000LL, 4'500'000'000LL);
}

void SplineScroller1D::fling(float startPos, float velocityDpPerSec, int64_t nowNs) noexcept
{
    if (std::fabs(velocityDpPerSec) < kMinFlingVelocity) {
        stop();
        m_currentPos = startPos;
        m_finalPos = startPos;
        return;
    }

    m_startPos = startPos;
    m_currentPos = startPos;
    m_startVel = velocityDpPerSec;
    m_currentVel = velocityDpPerSec;
    m_startTimeNs = nowNs;

    const double dist = getSplineFlingDistance(velocityDpPerSec);
    m_distance = float(velocityDpPerSec >= 0.0f ? dist : -dist);
    m_finalPos = m_startPos + m_distance;
    m_durationNs = getSplineFlingDurationNs(velocityDpPerSec);
    m_finished = (m_durationNs <= 0 || std::fabs(m_distance) < 0.5f);
}

float SplineScroller1D::advance(int64_t nowNs) noexcept
{
    if (m_finished)
        return 0.0f;

    const int64_t elapsedNs = nowNs - m_startTimeNs;
    if (elapsedNs <= 0)
        return 0.0f;

    const float prevPos = m_currentPos;
    if (elapsedNs >= m_durationNs) {
        m_currentPos = m_finalPos;
        m_currentVel = 0.0f;
        m_finished = true;
        return m_currentPos - prevPos;
    }

    const float t = float(double(elapsedNs) / double(m_durationNs));
    const auto &table = splinePositionTable();
    const int index = std::clamp(int(kNbSamples * t), 0, kNbSamples - 1);

    const float tInf = float(index) / float(kNbSamples);
    const float tSup = float(index + 1) / float(kNbSamples);
    const float dInf = table[size_t(index)];
    const float dSup = table[size_t(index + 1)];
    const float velocityCoef = (dSup - dInf) / (tSup - tInf);
    const float distanceCoef = dInf + (t - tInf) * velocityCoef;

    m_currentPos = m_startPos + m_distance * distanceCoef;
    m_currentVel = velocityCoef * m_distance / (float(m_durationNs) * 1e-9f);

    if (std::fabs(m_currentVel) < 8.0f && t > 0.85f) {
        m_currentPos = m_finalPos;
        m_currentVel = 0.0f;
        m_finished = true;
    }
    return m_currentPos - prevPos;
}

void SplineScroller1D::stop() noexcept
{
    m_finished = true;
    m_currentVel = 0.0f;
    m_finalPos = m_currentPos;
}

} // namespace naomi::touch
