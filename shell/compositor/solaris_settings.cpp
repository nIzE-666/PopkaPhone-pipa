#include "solaris_settings.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

Q_DECLARE_LOGGING_CATEGORY(lcSolarisControllers)

namespace naomi::compositor {

namespace {

constexpr int kSettingsSchemaVersion = 1;

QString defaultSolarisDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/solaris");
}

bool parseValidSettings(const QString &path, QJsonObject &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonObject obj = doc.object();
    if (obj.value(QStringLiteral("schemaVersion")).toInt() != kSettingsSchemaVersion)
        return false;
    out = obj;
    return true;
}

} // namespace

SolarisSettings::SolarisSettings(QObject *parent)
    : QObject(parent)
    , m_storageDir(defaultSolarisDir())
{
    load();
}

void SolarisSettings::setStorageDir(const QString &path)
{
    const QString norm = path.trimmed();
    if (norm.isEmpty() || norm == m_storageDir)
        return;
    m_storageDir = norm;
    const QString prevPolarity = m_themePolarity;
    const bool prevBottom = m_bottomCornerPanels;
    const bool prevLock = m_lockScreenEnabled;
    const bool prevReduced = m_reducedMotion;
    const bool prev24h = m_clock24h;
    const bool prevHud = m_diagnosticHud;

    m_themePolarity = QStringLiteral("dark");
    m_bottomCornerPanels = true;
    m_lockScreenEnabled = false;
    m_reducedMotion = false;
    m_clock24h = true;
    m_diagnosticHud = false;
    load();

    if (m_themePolarity != prevPolarity) {
        emit themePolarityChanged();
        emit isDayChanged();
    }
    if (m_bottomCornerPanels != prevBottom)
        emit bottomCornerPanelsChanged();
    if (m_lockScreenEnabled != prevLock)
        emit lockScreenEnabledChanged();
    if (m_reducedMotion != prevReduced)
        emit reducedMotionChanged();
    if (m_clock24h != prev24h)
        emit clock24hChanged();
    if (m_diagnosticHud != prevHud)
        emit diagnosticHudChanged();
}

QString SolarisSettings::configPath() const
{
    return m_storageDir + QStringLiteral("/shell.conf");
}

void SolarisSettings::setThemePolarity(const QString &polarity)
{
    const QString norm = (polarity.trimmed().toLower() == QLatin1String("light"))
        ? QStringLiteral("light")
        : QStringLiteral("dark");
    if (norm == m_themePolarity)
        return;
    m_themePolarity = norm;
    save();
    emit themePolarityChanged();
    emit isDayChanged();
}

void SolarisSettings::setBottomCornerPanels(bool enabled)
{
    if (enabled == m_bottomCornerPanels)
        return;
    m_bottomCornerPanels = enabled;
    save();
    emit bottomCornerPanelsChanged();
}

void SolarisSettings::setLockScreenEnabled(bool enabled)
{
    if (enabled == m_lockScreenEnabled)
        return;
    m_lockScreenEnabled = enabled;
    save();
    emit lockScreenEnabledChanged();
}

void SolarisSettings::setReducedMotion(bool enabled)
{
    if (enabled == m_reducedMotion)
        return;
    m_reducedMotion = enabled;
    save();
    emit reducedMotionChanged();
}

void SolarisSettings::setClock24h(bool enabled)
{
    if (enabled == m_clock24h)
        return;
    m_clock24h = enabled;
    save();
    emit clock24hChanged();
}

bool SolarisSettings::diagnosticHud() const
{
    if (qEnvironmentVariable("NAOMI_HUD").trimmed() == QLatin1String("1"))
        return true;
    return m_diagnosticHud;
}

void SolarisSettings::setDiagnosticHud(bool enabled)
{
    if (enabled == m_diagnosticHud)
        return;
    m_diagnosticHud = enabled;
    save();
    emit diagnosticHudChanged();
}

void SolarisSettings::setActiveShellMode(const QString &mode)
{
    const QString norm = mode.trimmed().toLower();
    if (norm.isEmpty() || norm == m_activeShellMode)
        return;
    m_activeShellMode = norm;
    emit activeShellModeChanged();
}

void SolarisSettings::load()
{
    const QString path = configPath();
    QJsonObject obj;
    bool loaded = false;

    if (QFile::exists(path)) {
        if (parseValidSettings(path, obj)) {
            loaded = true;
        } else {
            const QString bakPath = path + QStringLiteral(".bak");
            if (QFile::exists(bakPath) && parseValidSettings(bakPath, obj)) {
                qCWarning(lcSolarisControllers, "recovered SolarisSettings from %s", qPrintable(bakPath));
                loaded = true;
            } else {
                const QString corruptPath = path + QStringLiteral(".corrupt");
                if (QFile::exists(corruptPath))
                    QFile::remove(corruptPath);
                QFile::rename(path, corruptPath);
                qCWarning(lcSolarisControllers, "quarantined corrupt %s -> %s",
                          qPrintable(path), qPrintable(corruptPath));
            }
        }
    } else {
        const QString bakPath = path + QStringLiteral(".bak");
        if (QFile::exists(bakPath) && parseValidSettings(bakPath, obj)) {
            qCWarning(lcSolarisControllers, "restored missing SolarisSettings from %s", qPrintable(bakPath));
            loaded = true;
        }
    }

    if (!loaded)
        return;

    const QString pol = obj.value(QStringLiteral("themePolarity")).toString().trimmed().toLower();
    m_themePolarity = (pol == QLatin1String("light")) ? QStringLiteral("light") : QStringLiteral("dark");
    m_bottomCornerPanels = obj.value(QStringLiteral("bottomCornerPanels")).toBool(true);
    m_lockScreenEnabled = obj.value(QStringLiteral("lockScreenEnabled")).toBool(false);
    m_reducedMotion = obj.value(QStringLiteral("reducedMotion")).toBool(false);
    m_clock24h = obj.value(QStringLiteral("clock24h")).toBool(true);
    m_diagnosticHud = obj.value(QStringLiteral("diagnosticHud")).toBool(false);
}

void SolarisSettings::save() const
{
    const QString path = configPath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return;

    if (QFile::exists(path)) {
        QFile prev(path);
        if (prev.open(QIODevice::ReadOnly)) {
            const QByteArray prevData = prev.readAll();
            prev.close();
            const QString bakPath = path + QStringLiteral(".bak");
            QSaveFile bak(bakPath);
            if (bak.open(QIODevice::WriteOnly)) {
                bak.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
                bak.write(prevData);
                if (bak.commit())
                    QFile::setPermissions(bakPath, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
            }
        }
    }

    const QJsonObject root{
        {QStringLiteral("schemaVersion"), kSettingsSchemaVersion},
        {QStringLiteral("themePolarity"), m_themePolarity},
        {QStringLiteral("bottomCornerPanels"), m_bottomCornerPanels},
        {QStringLiteral("lockScreenEnabled"), m_lockScreenEnabled},
        {QStringLiteral("reducedMotion"), m_reducedMotion},
        {QStringLiteral("clock24h"), m_clock24h},
        {QStringLiteral("diagnosticHud"), m_diagnosticHud},
    };

    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        if (f.commit())
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

} // namespace naomi::compositor
