#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace naomi::compositor {

// Priliv 2.0 DropShelf & Multimedia Clipboard Pocket (up to 12 items):
// Carries text, URLs, file paths, and image thumbnails seamlessly between
// QML, QtWebEngine, Wayland (Telegram/DeepSeek/StreamTube), and PopkaLink Windows PC.
class DropShelfModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    Q_PROPERTY(int count READ count NOTIFY itemsChanged)
    Q_PROPERTY(bool hasItems READ hasItems NOTIFY itemsChanged)

public:
    explicit DropShelfModel(QObject *parent = nullptr);

    QVariantList items() const { return m_items; }
    int count() const { return m_items.size(); }
    bool hasItems() const { return !m_items.isEmpty(); }

    Q_INVOKABLE void addText(const QString &text, const QString &source = QString());
    Q_INVOKABLE void addFile(const QString &filePath, const QString &source = QString());
    Q_INVOKABLE void addImageFile(const QString &filePath, const QString &source = QString());
    Q_INVOKABLE void copyToClipboard(const QString &itemId);
    Q_INVOKABLE void togglePin(const QString &itemId);
    Q_INVOKABLE void removeItem(const QString &itemId);
    Q_INVOKABLE void clearUnpinned();

signals:
    void itemsChanged();

private:
    static constexpr int kMaxItems = 12;
    static constexpr qint64 kMaxCacheBytes = 64LL * 1024 * 1024;
    static QString storagePath();
    static QString thumbDir();
    static void removeOwnedThumb(const QVariantMap &item);
    static void enforceCacheQuota(const QVariantList &activeItems);
    void onClipboardChanged();
    void insertOrBump(const QVariantMap &entry);
    void trimToCapacity();
    void load();
    void save() const;

    QVariantList m_items;
    bool m_ignoreClipboard = false;
    int m_seq = 0;
    QString m_lastImageHash;
};

} // namespace naomi::compositor
