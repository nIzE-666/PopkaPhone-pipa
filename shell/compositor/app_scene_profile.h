#pragma once

#include <QHash>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

// Unified per-app scene profile registry for Priliv 2.0:
// Governs touch routing, scroll multiplier, predictive Back strategy, IME behavior,
// per-app VRR Hz override, background freeze protection, split support, and float geometry.
// Built-in defaults can be customized per appId and persisted atomically to
// ~/.config/naomi/app_profiles.json.
class AppSceneProfileRegistry : public QObject {
    Q_OBJECT
    Q_PROPERTY(int version READ version NOTIFY profilesChanged)
    Q_PROPERTY(QVariantList profiles READ allProfiles NOTIFY profilesChanged)

public:
    explicit AppSceneProfileRegistry(QObject *parent = nullptr);

    int version() const noexcept { return m_version; }

    Q_INVOKABLE QVariantMap profileFor(const QString &appId, const QString &fallbackTitle = QString()) const;
    Q_INVOKABLE QVariantList allProfiles() const;
    Q_INVOKABLE bool hasOverride(const QString &appId) const;
    Q_INVOKABLE void setOverride(const QString &appId, const QVariantMap &patch);
    Q_INVOKABLE void resetOverride(const QString &appId);
    Q_INVOKABLE void reload();

signals:
    void profilesChanged();

private:
    static QString normalizeKey(const QString &appId);
    static QString storagePath();
    void registerDefaults();
    void loadOverrides();
    void saveOverrides() const;
    static QVariantMap sanitizeProfile(const QVariantMap &base, const QVariantMap &patch);

    QHash<QString, QVariantMap> m_defaults;
    QStringList m_defaultOrder;
    QHash<QString, QVariantMap> m_overrides;
    int m_version = 1;
};

} // namespace naomi::compositor
