#pragma once

#include <QColor>
#include <QObject>
#include <QString>

namespace naomi::compositor {

// Thin Solaris shell settings holder (6 persisted JSON keys in ~/.config/naomi/solaris/shell.conf
// with atomic QSaveFile + 0600 + .bak recovery, plus reactive activeShellMode).
// Zero shell/app/ dependencies; never modifies legacy ~/.config/naomi/desktop/*.conf.
class SolarisSettings : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString themePolarity READ themePolarity WRITE setThemePolarity NOTIFY themePolarityChanged)
    Q_PROPERTY(bool isDay READ isDay NOTIFY themePolarityChanged)
    Q_PROPERTY(QColor rootBackdropColor READ rootBackdropColor NOTIFY themePolarityChanged)
    Q_PROPERTY(bool bottomCornerPanels READ bottomCornerPanels WRITE setBottomCornerPanels NOTIFY bottomCornerPanelsChanged)
    Q_PROPERTY(bool lockScreenEnabled READ lockScreenEnabled WRITE setLockScreenEnabled NOTIFY lockScreenEnabledChanged)
    Q_PROPERTY(bool reducedMotion READ reducedMotion WRITE setReducedMotion NOTIFY reducedMotionChanged)
    Q_PROPERTY(bool clock24h READ clock24h WRITE setClock24h NOTIFY clock24hChanged)
    Q_PROPERTY(bool diagnosticHud READ diagnosticHud WRITE setDiagnosticHud NOTIFY diagnosticHudChanged)
    Q_PROPERTY(QString activeShellMode READ activeShellMode WRITE setActiveShellMode NOTIFY activeShellModeChanged)

public:
    explicit SolarisSettings(QObject *parent = nullptr);

    QString storageDir() const { return m_storageDir; }
    void setStorageDir(const QString &path);

    QString themePolarity() const { return m_themePolarity; }
    void setThemePolarity(const QString &polarity);
    bool isDay() const noexcept { return m_themePolarity == QLatin1String("light"); }
    QColor rootBackdropColor() const noexcept
    {
        return isDay() ? QColor(0xEF, 0xEA, 0xE2) : QColor(0x0E, 0x10, 0x14);
    }

    bool bottomCornerPanels() const noexcept { return m_bottomCornerPanels; }
    void setBottomCornerPanels(bool enabled);

    bool lockScreenEnabled() const noexcept { return m_lockScreenEnabled; }
    void setLockScreenEnabled(bool enabled);

    bool reducedMotion() const noexcept { return m_reducedMotion; }
    void setReducedMotion(bool enabled);

    bool clock24h() const noexcept { return m_clock24h; }
    void setClock24h(bool enabled);

    bool diagnosticHud() const;
    void setDiagnosticHud(bool enabled);

    QString activeShellMode() const { return m_activeShellMode; }
    void setActiveShellMode(const QString &mode);

signals:
    void themePolarityChanged();
    void isDayChanged();
    void bottomCornerPanelsChanged();
    void lockScreenEnabledChanged();
    void reducedMotionChanged();
    void clock24hChanged();
    void diagnosticHudChanged();
    void activeShellModeChanged();

private:
    QString configPath() const;
    void load();
    void save() const;

    QString m_storageDir;
    QString m_themePolarity = QStringLiteral("dark");
    bool m_bottomCornerPanels = true;
    bool m_lockScreenEnabled = false;
    bool m_reducedMotion = false;
    bool m_clock24h = true;
    bool m_diagnosticHud = false;
    QString m_activeShellMode = QStringLiteral("solaris");
};

} // namespace naomi::compositor
