#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

// Sole owner of Solaris HomeCanvas dual-grid widget layouts (12x7 landscape / 7x12 portrait)
// and Notes widget text. Zero shell/app/ dependencies; atomic QSaveFile persistence (0600 + .bak).
class WidgetLayoutController : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY layoutChanged)
    Q_PROPERTY(int count READ count NOTIFY layoutChanged)
    Q_PROPERTY(QString orientation READ orientation WRITE setOrientation NOTIFY orientationChanged)
    Q_PROPERTY(bool suspended READ suspended WRITE setSuspended NOTIFY suspendedChanged)
    Q_PROPERTY(int gridColumns READ gridColumns NOTIFY orientationChanged)
    Q_PROPERTY(int gridRows READ gridRows NOTIFY orientationChanged)

public:
    static constexpr int kLandscapeCols = 12;
    static constexpr int kLandscapeRows = 7;
    static constexpr int kPortraitCols = 7;
    static constexpr int kPortraitRows = 12;
    static constexpr int kMaxWidgets = 16;
    static constexpr int kMaxNoteChars = 32768;

    explicit WidgetLayoutController(QObject *parent = nullptr);
    ~WidgetLayoutController() override;

    QString storageDir() const { return m_storageDir; }
    void setStorageDir(const QString &path);

    QVariantList items() const;
    int count() const { return m_widgets.size(); }

    QString orientation() const { return m_portrait ? QStringLiteral("portrait") : QStringLiteral("landscape"); }
    void setOrientation(const QString &orientation);

    bool suspended() const noexcept { return m_suspended; }
    void setSuspended(bool suspended);

    int gridColumns() const noexcept { return m_portrait ? kPortraitCols : kLandscapeCols; }
    int gridRows() const noexcept { return m_portrait ? kPortraitRows : kLandscapeRows; }

    Q_INVOKABLE QString addWidget(const QString &type);
    Q_INVOKABLE bool removeWidget(const QString &id);
    Q_INVOKABLE bool moveWidget(const QString &id, int col, int row);
    Q_INVOKABLE bool resizeWidget(const QString &id, int colSpan, int rowSpan);
    Q_INVOKABLE bool setWidgetConfig(const QString &id, const QVariantMap &config);

    Q_INVOKABLE QString noteText(const QString &id) const;
    Q_INVOKABLE void setNoteText(const QString &id, const QString &text);
    Q_INVOKABLE void flushNotes();

    static bool isAllowedWidgetType(const QString &type);

signals:
    void layoutChanged();
    void orientationChanged();
    void suspendedChanged();
    void noteChanged(const QString &id);

private:
    struct GridRect {
        int col = 0;
        int row = 0;
        int colSpan = 2;
        int rowSpan = 2;
        bool placed = false;
        bool initialized = false;
    };

    struct WidgetEntry {
        QString id;
        QString type;
        GridRect landscape;
        GridRect portrait;
        QVariantMap config;
    };

    struct WidgetSpec {
        const char *type;
        int defaultColSpan;
        int defaultRowSpan;
        int minColSpan;
        int minRowSpan;
    };

    static const WidgetSpec *specForType(const QString &type);
    static GridRect &rectFor(WidgetEntry &entry, bool portrait) noexcept
    {
        return portrait ? entry.portrait : entry.landscape;
    }
    static const GridRect &rectFor(const WidgetEntry &entry, bool portrait) noexcept
    {
        return portrait ? entry.portrait : entry.landscape;
    }

    int indexOfWidget(const QString &id) const;
    bool collides(bool portrait, int col, int row, int colSpan, int rowSpan, const QString &ignoreId = QString()) const;
    bool findFreeSlot(bool portrait, int colSpan, int rowSpan, int &outCol, int &outRow,
                      const QString &ignoreId = QString()) const;
    bool ensureOrientationPacked(bool portrait);

    QString widgetsFilePath() const;
    QString notesFilePath() const;
    void loadAll();
    void loadWidgets();
    void loadNotes();
    void saveWidgets() const;
    void saveNotes() const;

    QString m_storageDir;
    bool m_portrait = false;
    bool m_suspended = false;
    int m_nextSeq = 1;
    QList<WidgetEntry> m_widgets;
    QHash<QString, QString> m_notes;
    bool m_notesDirty = false;
    QTimer m_notesSaveTimer;
};

} // namespace naomi::compositor
