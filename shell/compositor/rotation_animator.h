#pragma once

#include "spring_engine.h"

#include <QAbstractAnimation>
#include <QObject>
#include <QTimer>

namespace naomi::compositor {

// Smooth 280 ms spring-driven screen rotation animator (zero flashes / black jumps).
// Also manages the Android 14-style contextual 4-second rotate button when auto-rotate is off.
class RotationAnimator : public QObject {
    Q_OBJECT
    Q_PROPERTY(int targetRotation READ targetRotation WRITE setTargetRotation NOTIFY targetRotationChanged)
    Q_PROPERTY(qreal visualRotation READ visualRotation NOTIFY visualChanged)
    Q_PROPERTY(qreal transitionScale READ transitionScale NOTIFY visualChanged)
    Q_PROPERTY(qreal crossfadeOpacity READ crossfadeOpacity NOTIFY visualChanged)
    Q_PROPERTY(bool animating READ animating NOTIFY animatingChanged)
    Q_PROPERTY(int suggestedRotation READ suggestedRotation NOTIFY suggestionChanged)
    Q_PROPERTY(bool suggestVisible READ suggestVisible NOTIFY suggestionChanged)

public:
    explicit RotationAnimator(QObject *parent = nullptr);
    ~RotationAnimator() override;

    int targetRotation() const noexcept { return m_targetRotation; }
    void setTargetRotation(int degrees);
    Q_INVOKABLE void snapToRotation(int degrees);

    qreal visualRotation() const noexcept { return m_visualRotation; }
    qreal transitionScale() const noexcept { return m_transitionScale; }
    qreal crossfadeOpacity() const noexcept { return m_crossfadeOpacity; }
    bool animating() const noexcept { return m_animating; }

    int suggestedRotation() const noexcept { return m_suggestedRotation; }
    bool suggestVisible() const noexcept { return m_suggestVisible; }

    // Called when orientation sensor changes while autoRotate == false.
    Q_INVOKABLE void suggestOrientation(int degrees);
    Q_INVOKABLE void dismissSuggestion();

signals:
    void targetRotationChanged();
    void visualChanged();
    void animatingChanged();
    void suggestionChanged();

private:
    class Ticker;
    void step();
    static int normalizeDeg(int deg) noexcept;
    static double shortestDelta(double fromDeg, double toDeg) noexcept;

    int m_targetRotation = 90;
    qreal m_visualRotation = 90.0;
    qreal m_transitionScale = 1.0;
    qreal m_crossfadeOpacity = 1.0;
    bool m_animating = false;

    double m_startAngle = 90.0;
    double m_endAngle = 90.0;
    Spring1D m_spring;
    Ticker *m_ticker = nullptr;
    int64_t m_lastNs = 0;

    int m_suggestedRotation = -1;
    bool m_suggestVisible = false;
    QTimer m_suggestTimer;
};

} // namespace naomi::compositor
