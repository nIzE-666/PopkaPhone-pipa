#include "rotation_animator.h"

#include <algorithm>
#include <cmath>

#if defined(__linux__)
#include <time.h>
#else
#include <chrono>
#endif

namespace naomi::compositor {

namespace {
int64_t rotNowNs() noexcept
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
} // namespace

class RotationAnimator::Ticker final : public QAbstractAnimation {
public:
    explicit Ticker(RotationAnimator *owner) : QAbstractAnimation(owner), m_owner(owner) {}
    int duration() const override { return -1; }
protected:
    void updateCurrentTime(int) override
    {
        if (m_owner)
            m_owner->step();
    }
private:
    RotationAnimator *m_owner;
};

RotationAnimator::RotationAnimator(QObject *parent)
    : QObject(parent)
    , m_spring(SpringSpec{0.28, 0.94, 0.08, 0.4})
    , m_ticker(new Ticker(this))
{
    m_spring.snapTo(90.0);

    m_suggestTimer.setSingleShot(true);
    m_suggestTimer.setInterval(4000);
    connect(&m_suggestTimer, &QTimer::timeout, this, &RotationAnimator::dismissSuggestion);
}

RotationAnimator::~RotationAnimator()
{
    if (m_ticker)
        m_ticker->stop();
}

int RotationAnimator::normalizeDeg(int deg) noexcept
{
    const int r = ((deg % 360) + 360) % 360;
    return (r % 90 == 0) ? r : 0;
}

double RotationAnimator::shortestDelta(double fromDeg, double toDeg) noexcept
{
    double d = std::fmod(toDeg - fromDeg + 540.0, 360.0) - 180.0;
    if (d < -180.0)
        d += 360.0;
    return d;
}

void RotationAnimator::snapToRotation(int degrees)
{
    const int norm = normalizeDeg(degrees);
    m_targetRotation = norm;
    m_startAngle = double(norm);
    m_endAngle = double(norm);
    m_spring.snapTo(double(norm));
    m_visualRotation = qreal(norm);
    m_transitionScale = 1.0;
    m_crossfadeOpacity = 1.0;
    if (m_ticker)
        m_ticker->stop();
    if (m_animating) {
        m_animating = false;
        emit animatingChanged();
    }
    dismissSuggestion();
    emit targetRotationChanged();
    emit visualChanged();
}

void RotationAnimator::setTargetRotation(int degrees)
{
    const int norm = normalizeDeg(degrees);
    if (norm == m_targetRotation)
        return;

    m_targetRotation = norm;
    dismissSuggestion();

    const double cur = m_spring.position();
    const double delta = shortestDelta(cur, double(norm));
    m_startAngle = cur;
    m_endAngle = cur + delta;
    m_spring.setTarget(m_endAngle, true);
    m_lastNs = rotNowNs();

    if (!m_spring.active()) {
        m_spring.snapTo(double(norm));
        m_startAngle = double(norm);
        m_endAngle = double(norm);
        m_visualRotation = qreal(norm);
        m_transitionScale = 1.0;
        m_crossfadeOpacity = 1.0;
        if (m_ticker)
            m_ticker->stop();
        if (m_animating) {
            m_animating = false;
            emit animatingChanged();
        }
        emit visualChanged();
        emit targetRotationChanged();
        return;
    }

    if (!m_animating) {
        m_animating = true;
        emit animatingChanged();
    }
    if (m_ticker && m_ticker->state() != QAbstractAnimation::Running)
        m_ticker->start();

    emit targetRotationChanged();
}

void RotationAnimator::suggestOrientation(int degrees)
{
    const int norm = normalizeDeg(degrees);
    if (norm == m_targetRotation) {
        dismissSuggestion();
        return;
    }
    m_suggestedRotation = norm;
    m_suggestVisible = true;
    m_suggestTimer.start();
    emit suggestionChanged();
}

void RotationAnimator::dismissSuggestion()
{
    m_suggestTimer.stop();
    if (!m_suggestVisible && m_suggestedRotation < 0)
        return;
    m_suggestVisible = false;
    m_suggestedRotation = -1;
    emit suggestionChanged();
}

void RotationAnimator::step()
{
    if (!m_spring.active()) {
        if (m_ticker)
            m_ticker->stop();
        m_visualRotation = qreal(m_targetRotation);
        m_transitionScale = 1.0;
        m_crossfadeOpacity = 1.0;
        if (m_animating) {
            m_animating = false;
            emit animatingChanged();
        }
        emit visualChanged();
        return;
    }

    const int64_t nowNs = rotNowNs();
    const double dtSec = (m_lastNs > 0 && nowNs > m_lastNs)
                             ? double(nowNs - m_lastNs) * 1e-9
                             : (1.0 / 120.0);
    m_lastNs = nowNs;

    const bool running = m_spring.advance(dtSec);
    const double span = std::fabs(m_endAngle - m_startAngle);
    const double progress = span > 1.0
                                ? std::clamp(std::fabs(m_spring.position() - m_startAngle) / span, 0.0, 1.0)
                                : 1.0;

    // Gentle symmetric scale dip (1.0 -> 0.94 -> 1.0) & subtle crossfade avoids jarring corner clipping.
    const double bell = std::sin(progress * 3.14159265358979323846);
    m_visualRotation = running ? qreal(m_spring.position()) : qreal(m_targetRotation);
    m_transitionScale = running ? qreal(1.0 - 0.06 * bell) : 1.0;
    m_crossfadeOpacity = running ? qreal(1.0 - 0.14 * bell) : 1.0;
    emit visualChanged();

    if (!running) {
        m_spring.snapTo(double(m_targetRotation));
        m_startAngle = double(m_targetRotation);
        m_endAngle = double(m_targetRotation);
        if (m_ticker)
            m_ticker->stop();
        if (m_animating) {
            m_animating = false;
            emit animatingChanged();
        }
    }
}

} // namespace naomi::compositor
