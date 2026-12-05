#pragma once

#include <QAbstractAnimation>
#include <QHash>
#include <QObject>
#include <QString>

#include <cmath>
#include <cstdint>

namespace naomi::compositor {

// Calibrated spring presets matching Android 14/15 / Priliv motion spec:
//   Home / Recents / Launch: response = 0.30 s, zeta = 0.86 (< 1.5% overshoot)
//   Shades / Split / Rotate: response = 0.28 s, zeta = 0.94 (near-critical)
//   IME keyboard:            response = 0.24 s (omega ~ 26 rad/s), zeta = 0.88
struct SpringSpec {
    double response = 0.30;      // seconds (omega0 = 2*pi / response)
    double dampingRatio = 0.86;  // zeta
    double epsilonPos = 0.002;
    double epsilonVel = 0.01;
};

// Interruptible 1D damped harmonic oscillator integrated via sub-stepped RK4.
// Guarantees zero-snap velocity preservation when gestures catch/retarget mid-flight.
class Spring1D {
public:
    Spring1D() = default;
    explicit Spring1D(const SpringSpec &spec) noexcept : m_spec(spec) {}

    void setSpec(const SpringSpec &spec) noexcept { m_spec = spec; }
    const SpringSpec &spec() const noexcept { return m_spec; }

    void snapTo(double value) noexcept
    {
        if (!std::isfinite(value))
            return;
        m_pos = value;
        m_target = value;
        m_vel = 0.0;
        m_active = false;
    }

    // Zero-Snap Interrupt: freezes autonomous settle at exact current position while
    // optionally keeping velocity for manual finger handover.
    void interrupt(bool zeroVelocity = true) noexcept
    {
        m_target = m_pos;
        if (zeroVelocity)
            m_vel = 0.0;
        m_active = false;
    }

    void setTarget(double target, bool preserveVelocity = true) noexcept
    {
        if (!std::isfinite(target))
            return;
        m_target = target;
        if (!preserveVelocity || !std::isfinite(m_vel))
            m_vel = 0.0;
        if (!std::isfinite(m_pos))
            m_pos = target;
        if (std::fabs(m_pos - m_target) <= m_spec.epsilonPos && std::fabs(m_vel) <= m_spec.epsilonVel) {
            m_pos = m_target;
            m_vel = 0.0;
            m_active = false;
        } else {
            m_active = true;
        }
    }

    void setVelocity(double velocity) noexcept
    {
        if (!std::isfinite(velocity))
            return;
        m_vel = velocity;
        if (std::fabs(m_vel) > m_spec.epsilonVel || std::fabs(m_pos - m_target) > m_spec.epsilonPos)
            m_active = true;
    }

    void releaseTo(double target, double initialVelocity) noexcept
    {
        if (!std::isfinite(target))
            return;
        m_target = target;
        m_vel = std::isfinite(initialVelocity) ? initialVelocity : 0.0;
        m_active = true;
    }

    // Advance by dtSec using sub-stepped RK4 (max sub-step 1/240 s).
    // Returns true while still moving.
    bool advance(double dtSec) noexcept;

    double position() const noexcept { return m_pos; }
    double velocity() const noexcept { return m_vel; }
    double target() const noexcept { return m_target; }
    bool active() const noexcept { return m_active; }

private:
    SpringSpec m_spec {};
    double m_pos = 0.0;
    double m_vel = 0.0;
    double m_target = 0.0;
    bool m_active = false;
};

class Spring2D {
public:
    Spring2D() = default;
    explicit Spring2D(const SpringSpec &spec) noexcept : m_x(spec), m_y(spec) {}

    void setSpec(const SpringSpec &spec) noexcept
    {
        m_x.setSpec(spec);
        m_y.setSpec(spec);
    }

    void snapTo(double x, double y) noexcept
    {
        m_x.snapTo(x);
        m_y.snapTo(y);
    }

    void interrupt(bool zeroVelocity = true) noexcept
    {
        m_x.interrupt(zeroVelocity);
        m_y.interrupt(zeroVelocity);
    }

    void setTarget(double tx, double ty, bool preserveVelocity = true) noexcept
    {
        m_x.setTarget(tx, preserveVelocity);
        m_y.setTarget(ty, preserveVelocity);
    }

    void releaseTo(double tx, double ty, double vx, double vy) noexcept
    {
        m_x.releaseTo(tx, vx);
        m_y.releaseTo(ty, vy);
    }

    bool advance(double dtSec) noexcept
    {
        const bool ax = m_x.advance(dtSec);
        const bool ay = m_y.advance(dtSec);
        return ax || ay;
    }

    double x() const noexcept { return m_x.position(); }
    double y() const noexcept { return m_y.position(); }
    double vx() const noexcept { return m_x.velocity(); }
    double vy() const noexcept { return m_y.velocity(); }
    bool active() const noexcept { return m_x.active() || m_y.active(); }

private:
    Spring1D m_x;
    Spring1D m_y;
};

// QML-creatable interruptible spring value (`import Naomi.Tablet; SpringValue { ... }`).
// Driven by QAbstractAnimation on the GUI thread in lockstep with Qt Quick VSync (0% idle CPU).
class SpringValue : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal value READ value NOTIFY valueChanged)
    Q_PROPERTY(qreal target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(qreal velocity READ velocity WRITE setVelocity NOTIFY valueChanged)
    Q_PROPERTY(qreal response READ response WRITE setResponse NOTIFY configChanged)
    Q_PROPERTY(qreal dampingRatio READ dampingRatio WRITE setDampingRatio NOTIFY configChanged)
    Q_PROPERTY(qreal epsilon READ epsilon WRITE setEpsilon NOTIFY configChanged)
    Q_PROPERTY(bool running READ running NOTIFY runningChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY configChanged)

public:
    explicit SpringValue(QObject *parent = nullptr);
    ~SpringValue() override;

    qreal value() const noexcept { return qreal(m_spring.position()); }
    qreal target() const noexcept { return qreal(m_spring.target()); }
    qreal velocity() const noexcept { return qreal(m_spring.velocity()); }
    qreal response() const noexcept { return qreal(m_spring.spec().response); }
    qreal dampingRatio() const noexcept { return qreal(m_spring.spec().dampingRatio); }
    qreal epsilon() const noexcept { return qreal(m_spring.spec().epsilonPos); }
    bool running() const noexcept { return m_spring.active(); }
    bool reducedMotion() const noexcept { return m_reducedMotion; }

    void setTarget(qreal target);
    void setVelocity(qreal velocity);
    void setResponse(qreal seconds);
    void setDampingRatio(qreal zeta);
    void setEpsilon(qreal eps);
    void setReducedMotion(bool on);

    // Immediate jump without animation.
    Q_INVOKABLE void jumpTo(qreal value);
    // Finger-tracking 1:1 handover: interrupts settle with zero snap!
    Q_INVOKABLE void dragTo(qreal value);
    // Release from finger with LSQ2 velocity preserved into spring physics.
    Q_INVOKABLE void releaseTo(qreal target, qreal initialVelocity);
    Q_INVOKABLE void interrupt();

signals:
    void valueChanged();
    void targetChanged();
    void configChanged();
    void runningChanged();
    void settled(qreal finalValue);

private:
    class Ticker;
    void step();
    void syncTicker();

    Spring1D m_spring;
    Ticker *m_ticker = nullptr;
    int64_t m_lastNs = 0;
    bool m_reducedMotion = false;
};

// Centralized named spring registry for C++ and QML coordination (`naomiSprings`).
class SpringEngine : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)

public:
    explicit SpringEngine(QObject *parent = nullptr);
    ~SpringEngine() override;

    bool active() const noexcept { return m_active; }
    bool reducedMotion() const noexcept { return m_reducedMotion; }
    void setReducedMotion(bool on);

    Q_INVOKABLE void configure(const QString &name, qreal response, qreal dampingRatio, qreal epsilon = 0.002);
    Q_INVOKABLE void setTarget(const QString &name, qreal target);
    Q_INVOKABLE void jumpTo(const QString &name, qreal value);
    Q_INVOKABLE void releaseTo(const QString &name, qreal target, qreal velocity);
    Q_INVOKABLE void interrupt(const QString &name);
    Q_INVOKABLE qreal value(const QString &name) const;
    Q_INVOKABLE qreal velocity(const QString &name) const;
    Q_INVOKABLE bool isRunning(const QString &name) const;

signals:
    void activeChanged();
    void reducedMotionChanged();
    void stepped(const QString &name, qreal value, qreal velocity);
    void settled(const QString &name, qreal finalValue);

private:
    class Ticker;
    void advanceAll();
    void syncTicker();

    QHash<QString, Spring1D> m_springs;
    Ticker *m_ticker = nullptr;
    int64_t m_lastNs = 0;
    bool m_active = false;
    bool m_reducedMotion = false;
};

} // namespace naomi::compositor
