#include "app_scene_profile.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>

Q_LOGGING_CATEGORY(lcProfiles, "naomi.tablet.profiles")

namespace naomi::compositor {

namespace {

QVariantMap makeProfile(const QString &appId, const QString &title, const QString &kind,
                        const QString &icon, const QString &accent,
                        const QString &touchMode, double scrollMultiplier,
                        const QString &backStrategy, const QString &imeStrategy,
                        int targetVrrHz, bool keepAwake, bool supportsSplit,
                        int floatW, int floatH)
{
    return QVariantMap{
        {QStringLiteral("appId"), appId},
        {QStringLiteral("title"), title},
        {QStringLiteral("kind"), kind},
        {QStringLiteral("icon"), icon},
        {QStringLiteral("accent"), accent},
        {QStringLiteral("surfaceTint"), accent},
        {QStringLiteral("touchMode"), touchMode},
        {QStringLiteral("nativeTouch"), touchMode == QLatin1String("native")},
        {QStringLiteral("scrollMultiplier"), scrollMultiplier},
        {QStringLiteral("backStrategy"), backStrategy},
        {QStringLiteral("imeStrategy"), imeStrategy},
        {QStringLiteral("targetVrrHz"), targetVrrHz},
        {QStringLiteral("keepAwake"), keepAwake},
        {QStringLiteral("supportsSplit"), supportsSplit},
        {QStringLiteral("preferredFloatWidth"), floatW},
        {QStringLiteral("preferredFloatHeight"), floatH},
        {QStringLiteral("isCustom"), false},
    };
}

} // namespace

AppSceneProfileRegistry::AppSceneProfileRegistry(QObject *parent)
    : QObject(parent)
{
    registerDefaults();
    loadOverrides();
}

QString AppSceneProfileRegistry::normalizeKey(const QString &appId)
{
    QString k = appId.trimmed().toLower();
    if (k.startsWith(QLatin1String("android:")))
        return QStringLiteral("android");
    if (k.startsWith(QLatin1String("linux-")))
        k = k.mid(6);
    if (k.contains(QLatin1String("streamtube")) || k.contains(QLatin1String("stream-tube")) || k.contains(QLatin1String("stream_tube")))
        return QStringLiteral("streamtube");
    if (k.contains(QLatin1String("telegram")))
        return QStringLiteral("telegram");
    if (k.contains(QLatin1String("deepseek")))
        return QStringLiteral("deepseek");
    if (k.contains(QLatin1String("claude")))
        return QStringLiteral("claude");
    if (k.contains(QLatin1String("naomi-camera")) || k == QLatin1String("camera"))
        return QStringLiteral("camera");
    if (k == QLatin1String("naomi-web") || k == QLatin1String("web"))
        return QStringLiteral("web");
    return k;
}

QString AppSceneProfileRegistry::storagePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/app_profiles.json");
}

void AppSceneProfileRegistry::registerDefaults()
{
    m_defaults.clear();
    m_defaultOrder.clear();

    const QList<QVariantMap> defs = {
        makeProfile(QStringLiteral("files"), QStringLiteral("Файлы"), QStringLiteral("builtin"),
                    QStringLiteral("folder"), QStringLiteral("#9CDBFF"),
                    QStringLiteral("native"), 1.0, QStringLiteral("qml_pop"), QStringLiteral("resize"),
                    0, true, true, 480, 580),
        makeProfile(QStringLiteral("web"), QStringLiteral("Браузер"), QStringLiteral("web"),
                    QStringLiteral("public"), QStringLiteral("#7DE0B7"),
                    QStringLiteral("native"), 1.0, QStringLiteral("web_history"), QStringLiteral("resize"),
                    0, false, true, 520, 620),
        makeProfile(QStringLiteral("term"), QStringLiteral("Терминал"), QStringLiteral("term"),
                    QStringLiteral("terminal"), QStringLiteral("#B7A7FF"),
                    QStringLiteral("native"), 1.0, QStringLiteral("key_escape"), QStringLiteral("resize"),
                    0, true, true, 540, 440),
        makeProfile(QStringLiteral("settings"), QStringLiteral("Настройки"), QStringLiteral("builtin"),
                    QStringLiteral("tune"), QStringLiteral("#AFBDD8"),
                    QStringLiteral("native"), 1.0, QStringLiteral("qml_pop"), QStringLiteral("resize"),
                    0, true, true, 520, 620),
        makeProfile(QStringLiteral("popkalink"), QStringLiteral("PopkaLink"), QStringLiteral("popkalink"),
                    QStringLiteral("desktop_windows"), QStringLiteral("#9CDBFF"),
                    QStringLiteral("native"), 1.0, QStringLiteral("home"), QStringLiteral("floating"),
                    120, true, true, 560, 350),
        makeProfile(QStringLiteral("telegram"), QStringLiteral("Telegram"), QStringLiteral("linux"),
                    QStringLiteral("send"), QStringLiteral("#7BCBFF"),
                    QStringLiteral("pointer"), 1.0, QStringLiteral("key_escape"), QStringLiteral("resize"),
                    0, true, true, 420, 620),
        makeProfile(QStringLiteral("streamtube"), QStringLiteral("Stream Tube"), QStringLiteral("linux"),
                    QStringLiteral("smart_display"), QStringLiteral("#FF9CAB"),
                    QStringLiteral("pointer-no-fling"), 0.30, QStringLiteral("key_escape"), QStringLiteral("pan"),
                    0, true, true, 560, 340),
        makeProfile(QStringLiteral("camera"), QStringLiteral("Камера"), QStringLiteral("linux"),
                    QStringLiteral("photo_camera"), QStringLiteral("#FFD28B"),
                    QStringLiteral("native"), 1.0, QStringLiteral("home"), QStringLiteral("floating"),
                    60, true, false, 440, 560),
        makeProfile(QStringLiteral("deepseek"), QStringLiteral("DeepSeek"), QStringLiteral("linux"),
                    QStringLiteral("auto_awesome"), QStringLiteral("#9CDBFF"),
                    QStringLiteral("native"), 1.0, QStringLiteral("key_alt_left"), QStringLiteral("resize"),
                    0, false, true, 460, 620),
        makeProfile(QStringLiteral("claude"), QStringLiteral("Claude"), QStringLiteral("linux"),
                    QStringLiteral("smart_toy"), QStringLiteral("#D4B8FF"),
                    QStringLiteral("pointer"), 1.0, QStringLiteral("key_alt_left"), QStringLiteral("resize"),
                    0, true, true, 480, 620),
        makeProfile(QStringLiteral("game"), QStringLiteral("Игра"), QStringLiteral("game"),
                    QStringLiteral("sports_esports"), QStringLiteral("#FFD28B"),
                    QStringLiteral("native"), 1.0, QStringLiteral("home"), QStringLiteral("floating"),
                    0, true, false, 520, 390),
        makeProfile(QStringLiteral("win"), QStringLiteral("Windows"), QStringLiteral("game"),
                    QStringLiteral("desktop_windows"), QStringLiteral("#FFD28B"),
                    QStringLiteral("auto"), 1.0, QStringLiteral("key_escape"), QStringLiteral("floating"),
                    0, false, true, 560, 420),
        makeProfile(QStringLiteral("android"), QStringLiteral("Android"), QStringLiteral("android"),
                    QStringLiteral("android"), QStringLiteral("#7DE0B7"),
                    QStringLiteral("native"), 1.0, QStringLiteral("android_back"), QStringLiteral("resize"),
                    0, false, true, 420, 620),
    };

    for (const QVariantMap &p : defs) {
        const QString key = p.value(QStringLiteral("appId")).toString();
        m_defaults.insert(key, p);
        m_defaultOrder.append(key);
    }
}

QVariantMap AppSceneProfileRegistry::sanitizeProfile(const QVariantMap &base, const QVariantMap &patch)
{
    QVariantMap out = base;
    if (patch.contains(QStringLiteral("touchMode"))) {
        const QString tm = patch.value(QStringLiteral("touchMode")).toString().trimmed().toLower();
        if (tm == QLatin1String("auto") || tm == QLatin1String("native")
            || tm == QLatin1String("pointer") || tm == QLatin1String("pointer-no-fling")) {
            out.insert(QStringLiteral("touchMode"), tm);
            out.insert(QStringLiteral("nativeTouch"), tm == QLatin1String("native"));
        }
    }
    if (patch.contains(QStringLiteral("scrollMultiplier"))) {
        const double mult = std::clamp(patch.value(QStringLiteral("scrollMultiplier")).toDouble(), 0.10, 3.00);
        out.insert(QStringLiteral("scrollMultiplier"), mult);
    }
    if (patch.contains(QStringLiteral("backStrategy"))) {
        const QString bs = patch.value(QStringLiteral("backStrategy")).toString().trimmed().toLower();
        static const QStringList allowed = {
            QStringLiteral("qml_pop"), QStringLiteral("web_history"), QStringLiteral("key_alt_left"),
            QStringLiteral("key_escape"), QStringLiteral("android_back"), QStringLiteral("home")
        };
        if (allowed.contains(bs))
            out.insert(QStringLiteral("backStrategy"), bs);
    }
    if (patch.contains(QStringLiteral("imeStrategy"))) {
        const QString im = patch.value(QStringLiteral("imeStrategy")).toString().trimmed().toLower();
        if (im == QLatin1String("resize") || im == QLatin1String("pan") || im == QLatin1String("floating"))
            out.insert(QStringLiteral("imeStrategy"), im);
    }
    if (patch.contains(QStringLiteral("targetVrrHz"))) {
        const int hz = patch.value(QStringLiteral("targetVrrHz")).toInt();
        if (hz == 0 || hz == 30 || hz == 48 || hz == 50 || hz == 60 || hz == 90 || hz == 120 || hz == 144)
            out.insert(QStringLiteral("targetVrrHz"), hz);
    }
    if (patch.contains(QStringLiteral("keepAwake")))
        out.insert(QStringLiteral("keepAwake"), patch.value(QStringLiteral("keepAwake")).toBool());
    if (patch.contains(QStringLiteral("supportsSplit")))
        out.insert(QStringLiteral("supportsSplit"), patch.value(QStringLiteral("supportsSplit")).toBool());
    if (patch.contains(QStringLiteral("preferredFloatWidth")))
        out.insert(QStringLiteral("preferredFloatWidth"),
                   std::clamp(patch.value(QStringLiteral("preferredFloatWidth")).toInt(), 300, 960));
    if (patch.contains(QStringLiteral("preferredFloatHeight")))
        out.insert(QStringLiteral("preferredFloatHeight"),
                   std::clamp(patch.value(QStringLiteral("preferredFloatHeight")).toInt(), 240, 820));
    return out;
}

void AppSceneProfileRegistry::loadOverrides()
{
    m_overrides.clear();
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject root = doc.object();
    for (auto it = root.constBegin(); it != root.constEnd(); ++it) {
        if (!it.value().isObject())
            continue;
        const QString key = normalizeKey(it.key());
        if (!key.isEmpty())
            m_overrides.insert(key, it.value().toObject().toVariantMap());
    }
}

void AppSceneProfileRegistry::saveOverrides() const
{
    const QString path = storagePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonObject root;
    for (auto it = m_overrides.constBegin(); it != m_overrides.constEnd(); ++it)
        root.insert(it.key(), QJsonObject::fromVariantMap(it.value()));
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
        f.commit();
    } else {
        qCWarning(lcProfiles, "cannot save %s", qPrintable(path));
    }
}

QVariantMap AppSceneProfileRegistry::profileFor(const QString &appId, const QString &fallbackTitle) const
{
    const QString key = normalizeKey(appId);
    QVariantMap base;
    if (m_defaults.contains(key)) {
        base = m_defaults.value(key);
    } else {
        const bool isNative = key.contains(QLatin1String("camera"))
                              || key.contains(QLatin1String("firefox"))
                              || key.contains(QLatin1String("chromium"))
                              || key.contains(QLatin1String("rnote"))
                              || key.contains(QLatin1String("koreader"))
                              || key.contains(QLatin1String("mpv"))
                              || key.contains(QLatin1String("naomi-web"));
        const bool keepAwake = key.contains(QLatin1String("mpv"))
                               || key.contains(QLatin1String("localsend"));
        const int hz = (key.contains(QLatin1String("koreader")) || key.contains(QLatin1String("mpv"))) ? 60 : 0;
        base = makeProfile(key.isEmpty() ? QStringLiteral("linux") : key,
                           !fallbackTitle.isEmpty() ? fallbackTitle : (appId.isEmpty() ? QStringLiteral("Linux") : appId),
                           QStringLiteral("linux"), QStringLiteral("apps"), QStringLiteral("#9CDBFF"),
                           isNative ? QStringLiteral("native") : QStringLiteral("auto"),
                           1.0, QStringLiteral("key_escape"), QStringLiteral("resize"),
                           hz, keepAwake, true, 460, 580);
    }

    if (!fallbackTitle.isEmpty() && !m_defaults.contains(key))
        base.insert(QStringLiteral("title"), fallbackTitle);

    if (m_overrides.contains(key)) {
        base = sanitizeProfile(base, m_overrides.value(key));
        base.insert(QStringLiteral("isCustom"), true);
    }
    return base;
}

QVariantList AppSceneProfileRegistry::allProfiles() const
{
    QVariantList out;
    out.reserve(m_defaultOrder.size() + m_overrides.size());
    for (const QString &key : m_defaultOrder)
        out.append(profileFor(key));
    for (auto it = m_overrides.constBegin(); it != m_overrides.constEnd(); ++it) {
        if (!m_defaults.contains(it.key()))
            out.append(profileFor(it.key()));
    }
    return out;
}

bool AppSceneProfileRegistry::hasOverride(const QString &appId) const
{
    return m_overrides.contains(normalizeKey(appId));
}

void AppSceneProfileRegistry::setOverride(const QString &appId, const QVariantMap &patch)
{
    const QString key = normalizeKey(appId);
    if (key.isEmpty() || patch.isEmpty())
        return;
    static const QStringList kAllowedKeys = {
        QStringLiteral("touchMode"),
        QStringLiteral("scrollMultiplier"),
        QStringLiteral("targetVrrHz"),
        QStringLiteral("imeStrategy"),
        QStringLiteral("backStrategy"),
        QStringLiteral("keepAwake"),
        QStringLiteral("supportsSplit"),
        QStringLiteral("supportsPip"),
        QStringLiteral("preferredFloatW"),
        QStringLiteral("preferredFloatH"),
    };
    QVariantMap merged = m_overrides.value(key);
    bool addedAny = false;
    for (auto it = patch.constBegin(); it != patch.constEnd(); ++it) {
        if (kAllowedKeys.contains(it.key())) {
            merged.insert(it.key(), it.value());
            addedAny = true;
        }
    }
    if (!addedAny)
        return;
    m_overrides.insert(key, merged);
    saveOverrides();
    ++m_version;
    emit profilesChanged();
}

void AppSceneProfileRegistry::resetOverride(const QString &appId)
{
    const QString key = normalizeKey(appId);
    if (!m_overrides.remove(key))
        return;
    saveOverrides();
    ++m_version;
    emit profilesChanged();
}

void AppSceneProfileRegistry::reload()
{
    loadOverrides();
    ++m_version;
    emit profilesChanged();
}

} // namespace naomi::compositor
