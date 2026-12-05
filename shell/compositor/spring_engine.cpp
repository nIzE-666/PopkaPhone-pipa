#include "spring_engine.h"

#include <algorithm>
#include <cmath>

#if defined(__linux__)
#include <time.h>
#else
#include <chrono>
#endif

namespace naomi::compositor {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;
constexpr double kMaxSubStep = 1.0 / 240.0; // 240 Hz RK4 sub-steps -> unconditionally stable

int64_t steadyNowNs() noexcept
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

bool Spring1D::advance(double dtSec) noexcept
{
    if (!m_active)
        return false;
    if (!std::isfinite(dtSec) || !std::isfinite(m_pos) || !std::isfinite(m_vel) || !std::isfinite(m_target)) {
        m_pos = std::isfinite(m_target) ? m_target : 0.0;
        m_target = m_pos;
        m_vel = 0.0;
        m_active = false;
        return false;
    }

    const double clampedDt = std::clamp(dtSec, 0.0005, 0.05);
    const double resp = std::max(0.04, m_spec.response);
    const double zeta = std::max(0.1, m_spec.dampingRatio);
    const double omega = kTwoPi / resp;
    const double stiffness = omega * omega;
    const double damping = 2.0 * zeta * omega;

    auto accel = [stiffness, damping, target = m_target](double x, double v) noexcept {
        return -stiffness * (x - target) - damping * v;
    };

    double remaining = clampedDt;
    while (remaining > 1e-9) {
        const double h = std::min(remaining, kMaxSubStep);
        const double x0 = m_pos;
        const double v0 = m_vel;

        const double k1x = v0;
        const double k1v = accel(x0, v0);

        const double k2x = v0 + 0.5 * h * k1v;
        const double k2v = accel(x0 + 0.5 * h * k1x, k2x);

        const double k3x = v0 + 0.5 * h * k2v;
        const double k3v = accel(x0 + 0.5 * h * k2x, k3x);

        const double k4x = v0 + h * k3v;
        const double k4v = accel(x0 + h * k3x, k4x);

        m_pos = x0 + (h / 6.0) * (k1x + 2.0 * k2x + 2.0 * k3x + k4x);
        m_vel = v0 + (h / 6.0) * (k1v + 2.0 * k2v + 2.0 * k3v + k4v);
        remaining -= h;
    }

    if (!std::isfinite(m_pos) || !std::isfinite(m_vel)
        || (std::fabs(m_pos - m_target) <= m_spec.epsilonPos
            && std::fabs(m_vel) <= m_spec.epsilonVel)) {
        m_pos = std::isfinite(m_target) ? m_target : 0.0;
        m_vel = 0.0;
        m_active = false;
        return false;
    }

    return true;
}

class SpringValue::Ticker final : public QAbstractAnimation {
public:
    explicit Ticker(SpringValue *owner) : QAbstractAnimation(owner), m_owner(owner) {}
    int duration() const override { return -1; }
protected:
    void updateCurrentTime(int) override
    {
        if (m_owner)
            m_owner->step();
    }
private:
    SpringValue *m_owner;
};

SpringValue::SpringValue(QObject *parent)
    : QObject(parent)
    , m_ticker(new Ticker(this))
{
}

SpringValue::~SpringValue()
{
    if (m_ticker)
        m_ticker->stop();
}

void SpringValue::setTarget(qreal target)
{
    const double t = double(target);
    if (!std::isfinite(t))
        return;
    if (std::fabs(t - m_spring.target()) <= 1e-9 && !m_spring.active())
        return;

    if (m_reducedMotion) {
        jumpTo(target);
        emit settled(target);
        return;
    }

    const bool wasRunning = m_spring.active();
    m_spring.setTarget(t, true);
    emit targetChanged();
    if (!m_spring.active()) {
        emit valueChanged();
        if (wasRunning) {
            syncTicker();
            emit runningChanged();
        }
        emit settled(qreal(m_spring.position()));
        return;
    }
    if (!wasRunning) {
        m_lastNs = steadyNowNs();
        syncTicker();
        emit runningChanged();
    }
}

void SpringValue::setVelocity(qreal velocity)
{
    const bool wasRunning = m_spring.active();
    m_spring.setVelocity(double(velocity));
    if (m_spring.active() && !wasRunning) {
        m_lastNs = steadyNowNs();
        syncTicker();
        emit runningChanged();
    }
    emit valueChanged();
}

void SpringValue::setResponse(qreal seconds)
{
    SpringSpec s = m_spring.spec();
    const double clamped = std::max(0.05, double(seconds));
    if (std::fabs(s.response - clamped) < 1e-6)
        return;
    s.response = clamped;
    m_spring.setSpec(s);
    emit configChanged();
}

void SpringValue::setDampingRatio(qreal zeta)
{
    SpringSpec s = m_spring.spec();
    const double clamped = std::max(0.1, double(zeta));
    if (std::fabs(s.dampingRatio - clamped) < 1e-6)
        return;
    s.dampingRatio = clamped;
    m_spring.setSpec(s);
    emit configChanged();
}

void SpringValue::setEpsilon(qreal eps)
{
    SpringSpec s = m_spring.spec();
    const double clamped = std::max(1e-5, double(eps));
    if (std::fabs(s.epsilonPos - clamped) < 1e-9)
        return;
    s.epsilonPos = clamped;
    s.epsilonVel = clamped * 5.0;
    m_spring.setSpec(s);
    emit configChanged();
}

void SpringValue::setReducedMotion(bool on)
{
    if (m_reducedMotion == on)
        return;
    m_reducedMotion = on;
    if (on && m_spring.active()) {
        jumpTo(qreal(m_spring.target()));
        emit settled(qreal(m_spring.position()));
    }
    emit configChanged();
}

void SpringValue::jumpTo(qreal value)
{
    const bool wasRunning = m_spring.active();
    m_spring.snapTo(double(value));
    syncTicker();
    emit targetChanged();
    emit valueChanged();
    if (wasRunning)
        emit runningChanged();
}

void SpringValue::dragTo(qreal value)
{
    const bool wasRunning = m_spring.active();
    m_spring.snapTo(double(value));
    if (wasRunning) {
        syncTicker();
        emit runningChanged();
    }
    emit targetChanged();
    emit valueChanged();
}

void SpringValue::releaseTo(qreal target, qreal initialVelocity)
{
    if (m_reducedMotion) {
        jumpTo(target);
        emit settled(target);
        return;
    }
    const bool wasRunning = m_spring.active();
    m_spring.releaseTo(double(target), double(initialVelocity));
    m_lastNs = steadyNowNs();
    syncTicker();
    emit targetChanged();
    if (!wasRunning)
        emit runningChanged();
}

void SpringValue::interrupt()
{
    if (!m_spring.active())
        return;
    m_spring.interrupt(true);
    syncTicker();
    emit targetChanged();
    emit runningChanged();
}

void SpringValue::syncTicker()
{
    if (!m_ticker)
        return;
    if (m_spring.active()) {
        if (m_ticker->state() != QAbstractAnimation::Running)
            m_ticker->start();
    } else {
        if (m_ticker->state() == QAbstractAnimation::Running)
            m_ticker->stop();
    }
}

void SpringValue::step()
{
    if (!m_spring.active()) {
        syncTicker();
        return;
    }
    const int64_t nowNs = steadyNowNs();
    const double dtSec = (m_lastNs > 0 && nowNs > m_lastNs)
                             ? double(nowNs - m_lastNs) * 1e-9
                             : (1.0 / 120.0);
    m_lastNs = nowNs;

    const bool stillRunning = m_spring.advance(dtSec);
    emit valueChanged();
    if (!stillRunning) {
        syncTicker();
        emit runningChanged();
        emit settled(qreal(m_spring.position()));
    }
}

class SpringEngine::Ticker final : public QAbstractAnimation {
public:
    explicit Ticker(SpringEngine *owner) : QAbstractAnimation(owner), m_owner(owner) {}
    int duration() const override { return -1; }
protected:
    void updateCurrentTime(int) override
    {
        if (m_owner)
            m_owner->advanceAll();
    }
private:
    SpringEngine *m_owner;
};

SpringEngine::SpringEngine(QObject *parent)
    : QObject(parent)
    , m_ticker(new Ticker(this))
{
}

SpringEngine::~SpringEngine()
{
    if (m_ticker)
        m_ticker->stop();
}

void SpringEngine::setReducedMotion(bool on)
{
    if (m_reducedMotion == on)
        return;
    m_reducedMotion = on;
    if (on) {
        struct SnapEvt {
            QString name;
            qreal target;
        };
        QVector<SnapEvt> events;
        events.reserve(m_springs.size());
        for (auto it = m_springs.begin(); it != m_springs.end(); ++it) {
            if (it.value().active()) {
                const double t = it.value().target();
                it.value().snapTo(t);
                events.push_back({it.key(), qreal(t)});
            }
        }
        syncTicker();
        for (const auto &ev : events) {
            emit stepped(ev.name, ev.target, 0.0);
            emit settled(ev.name, ev.target);
        }
    }
    emit reducedMotionChanged();
}

void SpringEngine::configure(const QString &name, qreal response, qreal dampingRatio, qreal epsilon)
{
    SpringSpec s;
    s.response = std::max(0.05, double(response));
    s.dampingRatio = std::max(0.1, double(dampingRatio));
    s.epsilonPos = std::max(1e-5, double(epsilon));
    s.epsilonVel = s.epsilonPos * 5.0;
    m_springs[name].setSpec(s);
}

void SpringEngine::setTarget(const QString &name, qreal target)
{
    auto &sp = m_springs[name];
    if (m_reducedMotion) {
        sp.snapTo(double(target));
        emit stepped(name, target, 0.0);
        emit settled(name, target);
        syncTicker();
        return;
    }
    sp.setTarget(double(target), true);
    if (!m_active && sp.active())
        m_lastNs = steadyNowNs();
    syncTicker();
}

void SpringEngine::jumpTo(const QString &name, qreal value)
{
    m_springs[name].snapTo(double(value));
    emit stepped(name, value, 0.0);
    syncTicker();
}

void SpringEngine::releaseTo(const QString &name, qreal target, qreal velocity)
{
    auto &sp = m_springs[name];
    if (m_reducedMotion) {
        sp.snapTo(double(target));
        emit stepped(name, target, 0.0);
        emit settled(name, target);
        syncTicker();
        return;
    }
    sp.releaseTo(double(target), double(velocity));
    if (!m_active)
        m_lastNs = steadyNowNs();
    syncTicker();
}

void SpringEngine::interrupt(const QString &name)
{
    auto it = m_springs.find(name);
    if (it != m_springs.end()) {
        it.value().interrupt(true);
        syncTicker();
    }
}

qreal SpringEngine::value(const QString &name) const
{
    const auto it = m_springs.constFind(name);
    return it == m_springs.constEnd() ? 0.0 : qreal(it.value().position());
}

qreal SpringEngine::velocity(const QString &name) const
{
    const auto it = m_springs.constFind(name);
    return it == m_springs.constEnd() ? 0.0 : qreal(it.value().velocity());
}

bool SpringEngine::isRunning(const QString &name) const
{
    const auto it = m_springs.constFind(name);
    return it != m_springs.constEnd() && it.value().active();
}

void SpringEngine::syncTicker()
{
    bool anyActive = false;
    for (auto it = m_springs.constBegin(); it != m_springs.constEnd(); ++it) {
        if (it.value().active()) {
            anyActive = true;
            break;
        }
    }

    if (anyActive != m_active) {
        m_active = anyActive;
        if (m_active) {
            m_lastNs = steadyNowNs();
            if (m_ticker && m_ticker->state() != QAbstractAnimation::Running)
                m_ticker->start();
        } else {
            if (m_ticker && m_ticker->state() == QAbstractAnimation::Running)
                m_ticker->stop();
        }
        emit activeChanged();
    }
}

void SpringEngine::advanceAll()
{
    const int64_t nowNs = steadyNowNs();
    const double dtSec = (m_lastNs > 0 && nowNs > m_lastNs)
                             ? double(nowNs - m_lastNs) * 1e-9
                             : (1.0 / 120.0);
    m_lastNs = nowNs;

    struct StepEvt {
        QString name;
        qreal pos;
        qreal vel;
        bool settled;
    };
    QVector<StepEvt> events;
    events.reserve(m_springs.size());
    for (auto it = m_springs.begin(); it != m_springs.end(); ++it) {
        if (!it.value().active())
            continue;
        const bool stillActive = it.value().advance(dtSec);
        events.push_back({it.key(), qreal(it.value().position()), qreal(it.value().velocity()), !stillActive});
    }
    for (const auto &ev : events) {
        emit stepped(ev.name, ev.pos, ev.vel);
        if (ev.settled)
            emit settled(ev.name, ev.pos);
    }
    syncTicker();
}

} // namespace naomi::compositor
