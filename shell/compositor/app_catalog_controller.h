#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QPointer>
#include <QSortFilterProxyModel>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

class OmniSearchModel;
class TabletWindowManager;

class AppCatalogListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        KeyRole = Qt::UserRole + 1,
        TypeRole,
        AppIdRole,
        PkgRole,
        CategoryRole,
        TitleRole,
        SubtitleRole,
        IconRole,
        ImageRole,
        TintRole,
        PinnedRole,
        CanSplitRole,
        HaystackRole,
    };

    struct Entry {
        QString key;
        QString type;      // builtin | linux | android | game
        QString appId;
        QString pkg;
        QString category;  // builtin | linux | android | games
        QString title;
        QString subtitle;
        QString icon;
        QString image;
        QString tint;
        bool pinned = false;
        bool canSplit = true;
        QString haystackLower;
        QVariantMap rawApp;
        QVariantMap rawGame;
    };

    explicit AppCatalogListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void setEntries(QList<Entry> entries);
    void setPinnedIds(const QStringList &pinnedIds);
    const QList<Entry> &entries() const noexcept { return m_entries; }

private:
    QList<Entry> m_entries;
};

class AppCatalogFilterModel : public QSortFilterProxyModel {
    Q_OBJECT
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)

public:
    explicit AppCatalogFilterModel(QObject *parent = nullptr);

    QString category() const { return m_category; }
    void setCategory(const QString &category);

    QString searchQuery() const { return m_searchQuery; }
    void setSearchQuery(const QString &query);

    void setRecentAndPinnedIds(const QStringList &ids);

signals:
    void categoryChanged();
    void searchQueryChanged();

protected:
    bool filterAcceptsRow(int sourceRow, const QModelIndex &sourceParent) const override;

private:
    QString m_category = QStringLiteral("all");
    QString m_searchQuery;
    QString m_queryLower;
    QStringList m_recentAndPinnedLower;
};

// Aggregates the 10 canonical flagship/builtin entries plus Linux, Waydroid Android, and Games
// into a single deduplicated model, feeds OmniSearchModel, persists pinned/recent apps (0600),
// and coordinates launches with TabletWindowManager pending slots. Zero shell/app/ includes.
class AppCatalogController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QAbstractListModel *catalogModel READ catalogModel CONSTANT)
    Q_PROPERTY(QSortFilterProxyModel *filteredModel READ filteredModel CONSTANT)
    Q_PROPERTY(QString category READ category WRITE setCategory NOTIFY categoryChanged)
    Q_PROPERTY(QString searchQuery READ searchQuery WRITE setSearchQuery NOTIFY searchQueryChanged)
    Q_PROPERTY(QVariantList pinnedAndRecent READ pinnedAndRecent NOTIFY pinnedChanged)
    Q_PROPERTY(bool androidInstalled READ androidInstalled NOTIFY catalogChanged)

public:
    explicit AppCatalogController(OmniSearchModel *omniSearch = nullptr,
                                  TabletWindowManager *wm = nullptr,
                                  QObject *parent = nullptr);

    QString storageDir() const { return m_storageDir; }
    void setStorageDir(const QString &path);

    QAbstractListModel *catalogModel() { return &m_model; }
    QSortFilterProxyModel *filteredModel() { return &m_filter; }

    QString category() const { return m_filter.category(); }
    void setCategory(const QString &category) { m_filter.setCategory(category); }

    QString searchQuery() const { return m_filter.searchQuery(); }
    void setSearchQuery(const QString &query) { m_filter.setSearchQuery(query); }

    QVariantList pinnedAndRecent() const;
    bool androidInstalled() const noexcept { return m_androidInstalled; }

    void setLinuxApps(const QVariantList &apps);
    void setAndroidApps(bool installed, const QVariantList &apps);
    void setGames(const QVariantList &games);

    Q_INVOKABLE void togglePin(const QString &appId);
    Q_INVOKABLE QString resolveAppId(const QString &appName) const;
    Q_INVOKABLE void launchApp(const QString &appId, const QString &targetSlot = QStringLiteral("fullscreen"));

signals:
    void catalogChanged();
    void categoryChanged();
    void searchQueryChanged();
    void pinnedChanged();
    void builtinLaunchRequested(const QString &appId, const QString &targetSlot);
    void externalLaunchRequested(const QVariantMap &entry, const QString &targetSlot);

private:
    QString pinnedFilePath() const;
    void loadPinned();
    void savePinned() const;
    void rebuildCatalog();
    void syncFilterRecentIds();
    void recordRecent(const QString &appId);
    const AppCatalogListModel::Entry *findEntry(const QString &appId) const;
    static QVariantMap entryToLaunchMap(const AppCatalogListModel::Entry &entry);

    QPointer<OmniSearchModel> m_omniSearch;
    QPointer<TabletWindowManager> m_wm;
    QString m_storageDir;

    QVariantList m_linuxApps;
    bool m_androidInstalled = false;
    QVariantList m_androidApps;
    QVariantList m_games;

    QStringList m_pinnedIds;
    QStringList m_recentIds;

    AppCatalogListModel m_model;
    AppCatalogFilterModel m_filter;
};

} // namespace naomi::compositor
