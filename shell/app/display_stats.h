// НаомиФон — цифры экрана для QML: реально выведенные кадры и частота панели (от eglfs_naomi), ширина кадра.
#pragma once

#include "naomi_display.h"

#include <QObject>
#include <QSize>
#include <QTimer>
#include <QVariantList>

// служба naomi-shell перезапускает оболочку с этим кодом выхода (RestartForceExitStatus)
inline constexpr int kRestartExitCode = 75;

class DisplayStats : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double refreshHz READ refreshHz NOTIFY changed)
    Q_PROPERTY(int targetRefreshHz READ targetRefreshHz NOTIFY changed)
    Q_PROPERTY(int baseRefreshHz READ baseRefreshHz NOTIFY changed)
    Q_PROPERTY(int appOverrideHz READ appOverrideHz NOTIFY changed)
    Q_PROPERTY(double fps READ fps NOTIFY changed)
    Q_PROPERTY(double medianMs READ medianMs NOTIFY changed)
    Q_PROPERTY(double p95Ms READ p95Ms NOTIFY changed)
    Q_PROPERTY(double maxMs READ maxMs NOTIFY changed)
    Q_PROPERTY(qulonglong frames READ frames NOTIFY changed)
    Q_PROPERTY(qulonglong drops READ drops NOTIFY changed)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QVariantList refreshRates READ refreshRates CONSTANT)
    Q_PROPERTY(QVariantList selectableRefreshRates READ selectableRefreshRates CONSTANT)
    // кадр, который рисует Qt, в пикселях: меньше панели — его растягивает дисплей (docs/DISPLAY.md)
    Q_PROPERTY(QSize renderSize READ renderSize CONSTANT)
    Q_PROPERTY(QSize panelSize READ panelSize CONSTANT)
    Q_PROPERTY(int sceneRotation READ sceneRotation WRITE setSceneRotation NOTIFY sceneRotationChanged)
    Q_PROPERTY(bool autoRotate READ autoRotate WRITE setAutoRotate NOTIFY autoRotateChanged)
    Q_PROPERTY(bool hardwareNightFilter READ hardwareNightFilter NOTIFY hardwareNightFilterChanged)
    Q_PROPERTY(qreal nightWarmth READ nightWarmth NOTIFY changed)
    Q_PROPERTY(qreal effectiveNightWarmth READ effectiveNightWarmth NOTIFY changed)

public:
    explicit DisplayStats(QObject *parent = nullptr);

    double refreshHz() const { return m_s.refreshHz; }
    int targetRefreshHz() const { return m_targetRefreshHz > 0 ? m_targetRefreshHz : qRound(m_s.refreshHz); }
    int baseRefreshHz() const { return m_baseRefreshHz > 0 ? m_baseRefreshHz : targetRefreshHz(); }
    int appOverrideHz() const noexcept { return m_appOverrideHz; }
    double fps() const { return m_s.fps; }
    double medianMs() const { return m_s.medianMs; }
    double p95Ms() const { return m_s.p95Ms; }
    double maxMs() const { return m_s.maxMs; }
    qulonglong frames() const { return m_s.frames; }
    qulonglong drops() const { return m_s.drops; }
    bool available() const { return m_snapshot != nullptr; }
    QSize renderSize() const;
    QSize panelSize() const;
    int sceneRotation() const { return m_sceneRotation; }
    bool autoRotate() const { return m_autoRotate; }
    bool hardwareNightFilter() const { return m_hardwareNightFilter; }
    qreal nightWarmth() const noexcept { return m_nightWarmth; }
    qreal effectiveNightWarmth() const noexcept { return m_daylightClamped ? 0.0 : m_nightWarmth; }
    QVariantList refreshRates() const;
    QVariantList selectableRefreshRates() const;

    void setSceneRotation(int rotation);
    void setAutoRotate(bool enabled);
    Q_INVOKABLE void chooseOrientation(int rotation);
    Q_INVOKABLE void toggleOrientation();
    Q_INVOKABLE bool setRefresh(int hz);
    Q_INVOKABLE bool setAppRefreshOverride(int hz);
    Q_INVOKABLE void setPipRefreshOverride(int hz);
    void setThermalCapHz(int hz);
    Q_INVOKABLE bool setNightWarmth(qreal warmth);
    void setDaylightClamp(bool on);
    // Deterministic unit-test helper (disables QSettings writes and injects mock platform hooks)
    void setPlatformCallbacksForTest(NaomiSetRefreshFn setRefresh, NaomiRefreshRatesFn rates,
                                     NaomiSetColorWarmthFn warmth, int initialHz = 120);
    // ширина кадра (1080 — во всю панель, 720 — 720 × 1560): запомнить и перезапустить оболочку
    Q_INVOKABLE void setRenderWidth(int width);
    void setActive(bool on);   // экран выключен — не опрашивать (иначе интерфейс перерисовывается)

    // выбор из «Настроек» (display/render в shell.conf); до QGuiApplication — его читает main()
    static int savedRenderWidth();

signals:
    void changed();
    void sceneRotationChanged();
    void autoRotateChanged();
    void hardwareNightFilterChanged();
    void restartRequested();

private:
    int computeDesiredRefreshHz() const noexcept;
    bool recomputeEffectiveRefresh();
    bool applyHardwareNightWarmth(qreal warmth);

    int m_sceneRotation = 0;
    int m_targetRefreshHz = 0;
    int m_baseRefreshHz = 0;
    int m_appOverrideHz = 0;
    int m_pipOverrideHz = 0;
    int m_thermalCapHz = 0;
    bool m_autoRotate = false;
    bool m_hardwareNightFilter = false;
    qreal m_nightWarmth = 0.0;
    qreal m_savedNightWarmth = 0.0;
    bool m_daylightClamped = false;
    bool m_skipSettingsPersist = false;
    NaomiFrameSnapshotFn m_snapshot = nullptr;
    NaomiSetRefreshFn m_setRefresh = nullptr;
    NaomiRefreshRatesFn m_refreshRates = nullptr;
    NaomiSetColorWarmthFn m_setColorWarmth = nullptr;
    NaomiFrameSnapshot m_s{};
    QTimer m_timer;
};
