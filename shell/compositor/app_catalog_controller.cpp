#include "app_catalog_controller.h"

#include "omni_search_model.h"
#include "tablet_window_manager.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>

Q_LOGGING_CATEGORY(lcSolarisControllers, "naomi.shell.v2.controllers")

namespace naomi::compositor {

namespace {

constexpr int kPinnedSchemaVersion = 1;
constexpr int kMaxPinnedAndRecentApps = 4;
constexpr int kMaxRecentStored = 12;

QString defaultSolarisDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/solaris");
}

bool isInProcessBuiltin(const QString &appId)
{
    return appId == QLatin1String("files")
        || appId == QLatin1String("term")
        || appId == QLatin1String("settings")
        || appId == QLatin1String("popkalink");
}

QList<AppCatalogListModel::Entry> makeCanonicalBuiltins()
{
    struct Def {
        const char *appId;
        const char *title;
        const char *subtitle;
        const char *icon;
        const char *tint;
        bool canSplit;
    };
    static const Def kBuiltins[] = {
        {"files", "Файлы", "Проводник", "folder", "#9CDBFF", true},
        {"web", "Браузер", "Naomi Web", "public", "#7DE0B7", true},
        {"term", "Терминал", "Оболочка", "terminal", "#B7A7FF", true},
        {"camera", "Камера", "Фото и видео", "photo_camera", "#FFD28B", false},
        {"telegram", "Telegram", "Мессенджер", "send", "#7BCBFF", true},
        {"streamtube", "Stream Tube", "Видео", "smart_display", "#FF9CAB", true},
        {"deepseek", "DeepSeek", "ИИ-помощник", "auto_awesome", "#9CDBFF", true},
        {"claude", "Claude", "Рабочий стол", "smart_toy", "#D4B8FF", true},
        {"popkalink", "PopkaLink", "2-й экран ПК", "desktop_windows", "#9CDBFF", true},
        {"settings", "Настройки", "Система", "tune", "#AFBDD8", true},
    };

    QList<AppCatalogListModel::Entry> list;
    list.reserve(10);
    for (const Def &d : kBuiltins) {
        AppCatalogListModel::Entry e;
        e.appId = QString::fromLatin1(d.appId);
        e.key = QStringLiteral("builtin:") + e.appId;
        e.type = QStringLiteral("builtin");
        e.category = QStringLiteral("builtin");
        e.title = QString::fromUtf8(d.title);
        e.subtitle = QString::fromUtf8(d.subtitle);
        e.icon = QString::fromLatin1(d.icon);
        e.tint = QString::fromLatin1(d.tint);
        e.canSplit = d.canSplit;
        e.haystackLower = (e.title + QLatin1Char(' ') + e.subtitle + QLatin1Char(' ') + e.appId).toLower();
        list.append(std::move(e));
    }
    return list;
}

} // namespace

// ---------- AppCatalogListModel ----------

AppCatalogListModel::AppCatalogListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int AppCatalogListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_entries.size());
}

QVariant AppCatalogListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_entries.size())
        return {};
    const Entry &e = m_entries[index.row()];
    switch (role) {
    case KeyRole: return e.key;
    case TypeRole: return e.type;
    case AppIdRole: return e.appId;
    case PkgRole: return e.pkg;
    case CategoryRole: return e.category;
    case TitleRole: return e.title;
    case SubtitleRole: return e.subtitle;
    case IconRole: return e.icon;
    case ImageRole: return e.image;
    case TintRole: return e.tint;
    case PinnedRole: return e.pinned;
    case CanSplitRole: return e.canSplit;
    case HaystackRole: return e.haystackLower;
    default: return {};
    }
}

QHash<int, QByteArray> AppCatalogListModel::roleNames() const
{
    return {
        {KeyRole, "key"},
        {TypeRole, "type"},
        {AppIdRole, "appId"},
        {PkgRole, "pkg"},
        {CategoryRole, "category"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {IconRole, "icon"},
        {ImageRole, "image"},
        {TintRole, "tint"},
        {PinnedRole, "pinned"},
        {CanSplitRole, "canSplit"},
    };
}

void AppCatalogListModel::setEntries(QList<Entry> entries)
{
    beginResetModel();
    m_entries = std::move(entries);
    endResetModel();
}

void AppCatalogListModel::setPinnedIds(const QStringList &pinnedIds)
{
    QSet<QString> pinnedLower;
    for (const QString &p : pinnedIds)
        pinnedLower.insert(p.toLower());

    for (int i = 0; i < m_entries.size(); ++i) {
        const bool next = pinnedLower.contains(m_entries[i].appId.toLower());
        if (m_entries[i].pinned != next) {
            m_entries[i].pinned = next;
            const QModelIndex idx = index(i);
            emit dataChanged(idx, idx, {PinnedRole});
        }
    }
}

// ---------- AppCatalogFilterModel ----------

AppCatalogFilterModel::AppCatalogFilterModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
}

void AppCatalogFilterModel::setCategory(const QString &category)
{
    const QString norm = category.trimmed().toLower();
    const QString eff = norm.isEmpty() ? QStringLiteral("all") : norm;
    if (eff == m_category)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_category = eff;
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_category = eff;
    invalidateFilter();
#endif
    emit categoryChanged();
}

void AppCatalogFilterModel::setSearchQuery(const QString &query)
{
    if (query == m_searchQuery)
        return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
    beginFilterChange();
    m_searchQuery = query;
    m_queryLower = query.trimmed().toLower();
    endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
    m_searchQuery = query;
    m_queryLower = query.trimmed().toLower();
    invalidateFilter();
#endif
    emit searchQueryChanged();
}

void AppCatalogFilterModel::setRecentAndPinnedIds(const QStringList &ids)
{
    QStringList lower;
    lower.reserve(ids.size());
    for (const QString &id : ids)
        lower.append(id.toLower());
    if (lower == m_recentAndPinnedLower)
        return;
    if (m_category == QLatin1String("recent")) {
#if QT_VERSION >= QT_VERSION_CHECK(6, 10, 0)
        beginFilterChange();
        m_recentAndPinnedLower = std::move(lower);
        endFilterChange(QSortFilterProxyModel::Direction::Rows);
#else
        m_recentAndPinnedLower = std::move(lower);
        invalidateFilter();
#endif
    } else {
        m_recentAndPinnedLower = std::move(lower);
    }
}

bool AppCatalogFilterModel::filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const
{
    const QModelIndex idx = sourceModel()->index(sourceRow, 0, sourceParent);
    const QString pkg = idx.data(AppCatalogListModel::PkgRole).toString();
    const QString category = idx.data(AppCatalogListModel::CategoryRole).toString();
    const QString appIdLower = idx.data(AppCatalogListModel::AppIdRole).toString().toLower();

    // Hide Android Telegram duplicate in "all" view when not searching.
    if (m_category == QLatin1String("all") && m_queryLower.isEmpty()
        && pkg.startsWith(QLatin1String("org.telegram.messenger"), Qt::CaseInsensitive)) {
        return false;
    }

    if (m_category == QLatin1String("recent")) {
        if (!m_recentAndPinnedLower.isEmpty()) {
            if (!m_recentAndPinnedLower.contains(appIdLower))
                return false;
        } else if (category != QLatin1String("builtin")) {
            return false;
        }
    } else if (m_category != QLatin1String("all")) {
        if (category != m_category)
            return false;
    }

    if (!m_queryLower.isEmpty()) {
        const QString haystack = idx.data(AppCatalogListModel::HaystackRole).toString();
        if (!haystack.contains(m_queryLower))
            return false;
    }
    return true;
}

// ---------- AppCatalogController ----------

AppCatalogController::AppCatalogController(OmniSearchModel *omniSearch,
                                           TabletWindowManager *wm,
                                           QObject *parent)
    : QObject(parent)
    , m_omniSearch(omniSearch)
    , m_wm(wm)
    , m_storageDir(defaultSolarisDir())
{
    m_filter.setSourceModel(&m_model);
    connect(&m_filter, &AppCatalogFilterModel::categoryChanged, this, &AppCatalogController::categoryChanged);
    connect(&m_filter, &AppCatalogFilterModel::searchQueryChanged, this, &AppCatalogController::searchQueryChanged);
    if (m_wm)
        connect(m_wm, &TabletWindowManager::appPairsChanged, this, &AppCatalogController::pinnedChanged);

    loadPinned();
    rebuildCatalog();
}

void AppCatalogController::setStorageDir(const QString &path)
{
    const QString norm = path.trimmed();
    if (norm.isEmpty() || norm == m_storageDir)
        return;
    m_storageDir = norm;
    loadPinned();
    m_model.setPinnedIds(m_pinnedIds);
    syncFilterRecentIds();
    emit pinnedChanged();
}

QString AppCatalogController::pinnedFilePath() const
{
    return m_storageDir + QStringLiteral("/pinned.json");
}

void AppCatalogController::loadPinned()
{
    m_pinnedIds.clear();
    m_recentIds.clear();
    QFile f(pinnedFilePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return;
    const QJsonObject obj = doc.object();
    for (const QJsonValue &v : obj.value(QStringLiteral("pinned")).toArray()) {
        const QString id = v.toString().trimmed();
        if (!id.isEmpty() && !m_pinnedIds.contains(id, Qt::CaseInsensitive))
            m_pinnedIds.append(id);
    }
    for (const QJsonValue &v : obj.value(QStringLiteral("recent")).toArray()) {
        const QString id = v.toString().trimmed();
        if (!id.isEmpty() && !m_recentIds.contains(id, Qt::CaseInsensitive)) {
            m_recentIds.append(id);
            if (m_recentIds.size() >= kMaxRecentStored)
                break;
        }
    }
}

void AppCatalogController::savePinned() const
{
    const QString path = pinnedFilePath();
    if (!QDir().mkpath(QFileInfo(path).absolutePath()))
        return;

    QJsonArray pinnedArr;
    for (const QString &id : m_pinnedIds)
        pinnedArr.append(id);
    QJsonArray recentArr;
    for (const QString &id : m_recentIds)
        recentArr.append(id);

    const QJsonObject root{
        {QStringLiteral("schemaVersion"), kPinnedSchemaVersion},
        {QStringLiteral("pinned"), pinnedArr},
        {QStringLiteral("recent"), recentArr},
    };
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
        if (f.commit())
            QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }
}

void AppCatalogController::setLinuxApps(const QVariantList &apps)
{
    if (apps == m_linuxApps)
        return;
    m_linuxApps = apps;
    rebuildCatalog();
}

void AppCatalogController::setAndroidApps(bool installed, const QVariantList &apps)
{
    if (installed == m_androidInstalled && apps == m_androidApps)
        return;
    m_androidInstalled = installed;
    m_androidApps = apps;
    rebuildCatalog();
}

void AppCatalogController::setGames(const QVariantList &games)
{
    if (games == m_games)
        return;
    m_games = games;
    rebuildCatalog();
}

void AppCatalogController::rebuildCatalog()
{
    QList<AppCatalogListModel::Entry> entries;
    QSet<QString> seenAppIds;
    QSet<QString> pinnedLower;
    for (const QString &p : std::as_const(m_pinnedIds))
        pinnedLower.insert(p.toLower());

    QVariantList omniCatalog;

    // 1. Canonical 10 flagship/builtin entries (highest dedup priority).
    for (AppCatalogListModel::Entry e : makeCanonicalBuiltins()) {
        const QString lower = e.appId.toLower();
        seenAppIds.insert(lower);
        e.pinned = pinnedLower.contains(lower);
        omniCatalog.append(QVariantMap{
            {QStringLiteral("appType"), QStringLiteral("builtin")},
            {QStringLiteral("appId"), e.appId},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("icon"), e.icon},
            {QStringLiteral("accent"), e.tint},
            {QStringLiteral("canSplit"), e.canSplit},
        });
        entries.append(std::move(e));
    }

    // 2. Linux .desktop apps.
    for (const QVariant &v : std::as_const(m_linuxApps)) {
        const QVariantMap a = v.toMap();
        const QString id = a.value(QStringLiteral("id")).toString().trimmed();
        const QString name = a.value(QStringLiteral("name")).toString().trimmed();
        const QString appId = !id.isEmpty() ? id : name;
        if (appId.isEmpty())
            continue;
        const QString lower = appId.toLower();
        if (seenAppIds.contains(lower))
            continue;
        seenAppIds.insert(lower);

        const bool isCli = a.value(QStringLiteral("terminal")).toBool();
        AppCatalogListModel::Entry e;
        e.key = QStringLiteral("linux:") + appId;
        e.type = QStringLiteral("linux");
        e.appId = appId;
        e.category = QStringLiteral("linux");
        e.title = name.isEmpty() ? appId : name;
        e.subtitle = isCli ? QStringLiteral("CLI · Linux") : QStringLiteral("Приложение Linux");
        e.icon = isCli ? QStringLiteral("terminal") : QStringLiteral("apps");
        e.image = a.value(QStringLiteral("icon")).toString();
        e.tint = QStringLiteral("#9CDBFF");
        e.pinned = pinnedLower.contains(lower);
        e.canSplit = true;
        e.rawApp = a;
        e.haystackLower = (e.title + QLatin1Char(' ') + e.subtitle + QLatin1Char(' ') + e.appId).toLower();

        omniCatalog.append(QVariantMap{
            {QStringLiteral("appType"), QStringLiteral("linux")},
            {QStringLiteral("appId"), e.appId},
            {QStringLiteral("app"), a},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("icon"), e.icon},
            {QStringLiteral("accent"), e.tint},
            {QStringLiteral("canSplit"), true},
        });
        entries.append(std::move(e));
    }

    // 3. Android (Waydroid) apps + Google Play / Android Settings when Waydroid is installed.
    if (m_androidInstalled) {
        auto addAndroid = [&](const QString &pkg, const QString &name, const QString &icon,
                              const QString &image, const QString &tint) {
            const QString cleanPkg = pkg.trimmed();
            if (cleanPkg.isEmpty())
                return;
            const QString lower = cleanPkg.toLower();
            if (seenAppIds.contains(lower))
                return;
            seenAppIds.insert(lower);

            AppCatalogListModel::Entry e;
            e.key = QStringLiteral("android:") + cleanPkg;
            e.type = QStringLiteral("android");
            e.appId = cleanPkg;
            e.pkg = cleanPkg;
            e.category = QStringLiteral("android");
            e.title = name.isEmpty() ? cleanPkg : name;
            e.subtitle = QStringLiteral("Android (Waydroid)");
            e.icon = icon;
            e.image = image;
            e.tint = tint;
            e.pinned = pinnedLower.contains(lower);
            e.canSplit = true;
            e.haystackLower = (e.title + QLatin1Char(' ') + e.subtitle + QLatin1Char(' ') + cleanPkg).toLower();

            omniCatalog.append(QVariantMap{
                {QStringLiteral("appType"), QStringLiteral("android")},
                {QStringLiteral("appId"), cleanPkg},
                {QStringLiteral("pkg"), cleanPkg},
                {QStringLiteral("title"), e.title},
                {QStringLiteral("subtitle"), e.subtitle},
                {QStringLiteral("icon"), e.icon},
                {QStringLiteral("accent"), e.tint},
                {QStringLiteral("canSplit"), true},
            });
            entries.append(std::move(e));
        };

        for (const QVariant &v : std::as_const(m_androidApps)) {
            const QVariantMap a = v.toMap();
            addAndroid(a.value(QStringLiteral("pkg")).toString(),
                       a.value(QStringLiteral("name")).toString(),
                       QStringLiteral("android"),
                       a.value(QStringLiteral("icon")).toString(),
                       QStringLiteral("#7DE0B7"));
        }
        addAndroid(QStringLiteral("com.android.vending"), QStringLiteral("Google Play"),
                   QStringLiteral("shop"), QString(), QStringLiteral("#7DE0B7"));
        addAndroid(QStringLiteral("com.android.settings"), QStringLiteral("Настройки Android"),
                   QStringLiteral("settings_applications"), QString(), QStringLiteral("#AFBDD8"));
    }

    // 4. Games.
    for (const QVariant &v : std::as_const(m_games)) {
        const QVariantMap g = v.toMap();
        const QString path = g.value(QStringLiteral("path")).toString().trimmed();
        const QString name = g.value(QStringLiteral("name")).toString().trimmed();
        if (path.isEmpty() && name.isEmpty())
            continue;
        const QString appId = QStringLiteral("game:") + (!path.isEmpty() ? path : name);
        const QString lower = appId.toLower();
        if (seenAppIds.contains(lower))
            continue;
        seenAppIds.insert(lower);

        const QString sysLabel = g.value(QStringLiteral("label")).toString();
        const QString sys = g.value(QStringLiteral("system")).toString();
        AppCatalogListModel::Entry e;
        e.key = appId;
        e.type = QStringLiteral("game");
        e.appId = appId;
        e.category = QStringLiteral("games");
        e.title = name.isEmpty() ? path : name;
        e.subtitle = QStringLiteral("Игра · ") + (!sysLabel.isEmpty() ? sysLabel : sys);
        e.icon = QStringLiteral("sports_esports");
        e.tint = QStringLiteral("#FFD28B");
        e.pinned = pinnedLower.contains(lower);
        e.canSplit = false;
        e.rawGame = g;
        e.haystackLower = (e.title + QLatin1Char(' ') + e.subtitle + QLatin1Char(' ') + e.appId).toLower();

        omniCatalog.append(QVariantMap{
            {QStringLiteral("appType"), QStringLiteral("game")},
            {QStringLiteral("appId"), e.appId},
            {QStringLiteral("game"), g},
            {QStringLiteral("title"), e.title},
            {QStringLiteral("subtitle"), e.subtitle},
            {QStringLiteral("icon"), e.icon},
            {QStringLiteral("accent"), e.tint},
            {QStringLiteral("canSplit"), false},
        });
        entries.append(std::move(e));
    }

    m_model.setEntries(std::move(entries));
    syncFilterRecentIds();
    if (m_omniSearch)
        m_omniSearch->setAppsCatalog(omniCatalog);

    emit catalogChanged();
    emit pinnedChanged();
}

void AppCatalogController::syncFilterRecentIds()
{
    QStringList combined = m_pinnedIds;
    for (const QString &id : std::as_const(m_recentIds)) {
        if (!combined.contains(id, Qt::CaseInsensitive))
            combined.append(id);
    }
    m_filter.setRecentAndPinnedIds(combined);
}

const AppCatalogListModel::Entry *AppCatalogController::findEntry(const QString &appId) const
{
    const QString norm = appId.trimmed().toLower();
    if (norm.isEmpty())
        return nullptr;
    for (const auto &e : m_model.entries()) {
        if (e.appId.toLower() == norm || e.key.toLower() == norm
            || (!e.pkg.isEmpty() && e.pkg.toLower() == norm)) {
            return &e;
        }
    }
    return nullptr;
}

QVariantMap AppCatalogController::entryToLaunchMap(const AppCatalogListModel::Entry &entry)
{
    return QVariantMap{
        {QStringLiteral("key"), entry.key},
        {QStringLiteral("type"), entry.type},
        {QStringLiteral("appId"), entry.appId},
        {QStringLiteral("pkg"), entry.pkg},
        {QStringLiteral("category"), entry.category},
        {QStringLiteral("title"), entry.title},
        {QStringLiteral("subtitle"), entry.subtitle},
        {QStringLiteral("icon"), entry.icon},
        {QStringLiteral("image"), entry.image},
        {QStringLiteral("tint"), entry.tint},
        {QStringLiteral("canSplit"), entry.canSplit},
        {QStringLiteral("app"), entry.rawApp},
        {QStringLiteral("game"), entry.rawGame},
    };
}

QVariantList AppCatalogController::pinnedAndRecent() const
{
    QVariantList out;
    QSet<QString> included;

    auto appendApp = [&](const QString &id) {
        if (out.size() >= kMaxPinnedAndRecentApps)
            return;
        const auto *e = findEntry(id);
        if (!e)
            return;
        const QString lower = e->appId.toLower();
        if (included.contains(lower))
            return;
        included.insert(lower);
        out.append(QVariantMap{
            {QStringLiteral("entryKind"), QStringLiteral("app")},
            {QStringLiteral("appId"), e->appId},
            {QStringLiteral("primaryId"), QString()},
            {QStringLiteral("secondaryId"), QString()},
            {QStringLiteral("title"), e->title},
            {QStringLiteral("icon"), e->icon},
            {QStringLiteral("image"), e->image},
        });
    };

    for (const QString &id : std::as_const(m_pinnedIds))
        appendApp(id);
    for (const QString &id : std::as_const(m_recentIds))
        appendApp(id);

    if (m_wm) {
        const QVariantList pairs = m_wm->appPairs();
        if (!pairs.isEmpty()) {
            const QVariantMap p = pairs.constFirst().toMap();
            const QString pId = p.value(QStringLiteral("primaryAppId")).toString();
            const QString sId = p.value(QStringLiteral("secondaryAppId")).toString();
            if (!pId.isEmpty() && !sId.isEmpty()) {
                const QString pTitle = p.value(QStringLiteral("primaryTitle"), pId).toString();
                const QString sTitle = p.value(QStringLiteral("secondaryTitle"), sId).toString();
                out.append(QVariantMap{
                    {QStringLiteral("entryKind"), QStringLiteral("pair")},
                    {QStringLiteral("appId"), p.value(QStringLiteral("id")).toString()},
                    {QStringLiteral("primaryId"), pId},
                    {QStringLiteral("secondaryId"), sId},
                    {QStringLiteral("title"), pTitle + QStringLiteral(" + ") + sTitle},
                    {QStringLiteral("icon"), p.value(QStringLiteral("primaryIcon"), QStringLiteral("view_column")).toString()},
                    {QStringLiteral("image"), QString()},
                });
            }
        }
    }
    return out;
}

void AppCatalogController::togglePin(const QString &appId)
{
    const auto *entry = findEntry(appId);
    const QString canonical = entry ? entry->appId : appId.trimmed();
    if (canonical.isEmpty())
        return;

    int existing = -1;
    for (int i = 0; i < m_pinnedIds.size(); ++i) {
        if (m_pinnedIds[i].compare(canonical, Qt::CaseInsensitive) == 0) {
            existing = i;
            break;
        }
    }
    if (existing >= 0)
        m_pinnedIds.removeAt(existing);
    else
        m_pinnedIds.append(canonical);

    savePinned();
    m_model.setPinnedIds(m_pinnedIds);
    syncFilterRecentIds();
    emit pinnedChanged();
}

void AppCatalogController::recordRecent(const QString &appId)
{
    if (appId.isEmpty())
        return;
    for (int i = m_recentIds.size() - 1; i >= 0; --i) {
        if (m_recentIds[i].compare(appId, Qt::CaseInsensitive) == 0)
            m_recentIds.removeAt(i);
    }
    m_recentIds.prepend(appId);
    while (m_recentIds.size() > kMaxRecentStored)
        m_recentIds.removeLast();
    savePinned();
    syncFilterRecentIds();
    emit pinnedChanged();
}

QString AppCatalogController::resolveAppId(const QString &appName) const
{
    const QString q = appName.trimmed().toLower();
    if (q.isEmpty())
        return {};

    // 1. Exact appId / pkg / title match.
    for (const auto &e : m_model.entries()) {
        if (e.appId.toLower() == q || (!e.pkg.isEmpty() && e.pkg.toLower() == q) || e.title.toLower() == q)
            return e.appId;
    }

    // 2. Canonical desktop notification aliases.
    if (q.contains(QLatin1String("telegram")))
        return QStringLiteral("telegram");
    if (q.contains(QLatin1String("naomi-web")) || q.contains(QLatin1String("browser"))
        || q.contains(QStringLiteral("браузер")))
        return QStringLiteral("web");
    if (q.contains(QLatin1String("stream")) && q.contains(QLatin1String("tube")))
        return QStringLiteral("streamtube");
    if (q.contains(QLatin1String("deepseek")))
        return QStringLiteral("deepseek");
    if (q.contains(QLatin1String("claude")))
        return QStringLiteral("claude");
    if (q.contains(QLatin1String("popkalink")) || q.contains(QLatin1String("displayrx")))
        return QStringLiteral("popkalink");
    if (q.contains(QLatin1String("files")) || q.contains(QStringLiteral("файлы")))
        return QStringLiteral("files");
    if (q.contains(QLatin1String("term")) || q.contains(QStringLiteral("терминал")))
        return QStringLiteral("term");
    if (q.contains(QLatin1String("camera")) || q.contains(QStringLiteral("камера")))
        return QStringLiteral("camera");
    if (q.contains(QLatin1String("settings")) || q.contains(QStringLiteral("настройки")))
        return QStringLiteral("settings");

    // 3. Substring fallback against catalog entries.
    for (const auto &e : m_model.entries()) {
        const QString tl = e.title.toLower();
        if (tl.size() >= 3 && (tl.contains(q) || q.contains(tl)))
            return e.appId;
        const QString al = e.appId.toLower();
        if (al.size() >= 3 && (al.contains(q) || q.contains(al)))
            return e.appId;
    }
    return {};
}

void AppCatalogController::launchApp(const QString &appId, const QString &targetSlot)
{
    const QString normSlot = targetSlot.trimmed().isEmpty() ? QStringLiteral("fullscreen") : targetSlot.trimmed().toLower();
    const auto *entry = findEntry(appId);
    const QString canonicalId = entry ? entry->appId : appId.trimmed();
    if (canonicalId.isEmpty())
        return;

    recordRecent(canonicalId);

    // If task is already open in TabletWindowManager, focus/route it directly without respawning.
    if (m_wm) {
        const QVariantList tasks = m_wm->tasks();
        QString existingTaskId;
        for (const QVariant &v : tasks) {
            const QVariantMap t = v.toMap();
            const QString tid = t.value(QStringLiteral("id")).toString();
            const QString taid = t.value(QStringLiteral("appId")).toString();
            if (taid.compare(canonicalId, Qt::CaseInsensitive) == 0
                || tid.compare(canonicalId, Qt::CaseInsensitive) == 0) {
                existingTaskId = tid;
                break;
            }
        }
        if (!existingTaskId.isEmpty()) {
            if (normSlot == QLatin1String("split_secondary") || normSlot == QLatin1String("secondary")
                || normSlot == QLatin1String("right")) {
                m_wm->assignSplit(existingTaskId, QStringLiteral("secondary"));
            } else if (normSlot == QLatin1String("split_primary") || normSlot == QLatin1String("primary")
                       || normSlot == QLatin1String("left")) {
                m_wm->assignSplit(existingTaskId, QStringLiteral("primary"));
            } else if (normSlot == QLatin1String("freeform") || normSlot == QLatin1String("floating")) {
                m_wm->openFloating(existingTaskId, QStringLiteral("freeform"));
            } else if (normSlot == QLatin1String("pip")) {
                m_wm->openFloating(existingTaskId, QStringLiteral("pip"));
            } else {
                m_wm->activateTask(existingTaskId);
            }
            return;
        }
        m_wm->registerPendingLaunch(canonicalId, normSlot);
    }

    if (isInProcessBuiltin(canonicalId)) {
        emit builtinLaunchRequested(canonicalId, normSlot);
        return;
    }

    if (!entry) {
        qCWarning(lcSolarisControllers, "launchApp: unknown appId '%s'", qPrintable(appId));
        return;
    }
    emit externalLaunchRequested(entryToLaunchMap(*entry), normSlot);
}

} // namespace naomi::compositor
