#pragma once

#include <QAbstractListModel>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

class OmniResultsListModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        KindRole = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        IconRole,
        AccentRole,
        CanSplitRole,
        PayloadRole,
        AppTypeRole,
        AppIdRole,
        AppRole,
        PkgRole,
        GameRole,
    };

    explicit OmniResultsListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    void syncItems(const QVariantList &next);

private:
    QList<QVariantMap> m_items;
};

// Priliv 2.0 / Solaris Omni-Spotlight search engine (< 5 ms query, zero resident daemons):
// Unifies instant math calculator, terminal command runner (`> cmd`), open tasks,
// system settings toggles, apps (builtin/Linux/Android/Games), and async-indexed user files.
class OmniSearchModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString query READ query WRITE setQuery NOTIFY queryChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(QAbstractListModel *resultsModel READ resultsModel CONSTANT)
    Q_PROPERTY(int fileCount READ fileCount NOTIFY indexChanged)

public:
    explicit OmniSearchModel(QObject *parent = nullptr);

    QString query() const { return m_query; }
    void setQuery(const QString &q);

    QVariantList results() const { return m_results; }
    QAbstractListModel *resultsModel() { return &m_resultsModel; }
    int fileCount() const { return m_fileIndex.size(); }

    Q_INVOKABLE void setAppsCatalog(const QVariantList &apps);
    Q_INVOKABLE void setOpenTasks(const QVariantList &tasks);
    Q_INVOKABLE void refreshFileIndex();

    // Pure C++ safe arithmetic evaluator (supports +, -, *, /, %, parentheses, decimals).
    static bool evaluateMath(const QString &expr, double &outValue);

signals:
    void queryChanged();
    void resultsChanged();
    void indexChanged();

private:
    struct FileEntry {
        QString name;
        QString nameLower;
        QString path;
        QString folder;
        bool isImage = false;
    };

    void rebuildResults();
    static int matchScore(const QString &needle, const QString &haystack);

    QString m_query;
    QVariantList m_apps;
    QVariantList m_tasks;
    QList<FileEntry> m_fileIndex;
    QVariantList m_results;
    OmniResultsListModel m_resultsModel;
    bool m_indexing = false;
};

} // namespace naomi::compositor
