#include "drop_shelf_model.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMimeData>
#include <QPointer>
#include <QSaveFile>
#include <QSet>
#include <QStandardPaths>
#include <QThreadPool>
#include <QUrl>

#include <sys/stat.h>

namespace naomi::compositor {

namespace {
bool isImageExt(const QString &ext)
{
    const QString e = ext.toLower();
    return e == QLatin1String("png") || e == QLatin1String("jpg") || e == QLatin1String("jpeg")
        || e == QLatin1String("webp") || e == QLatin1String("bmp");
}

bool looksLikeUrl(const QString &s)
{
    return s.startsWith(QLatin1String("http://"), Qt::CaseInsensitive)
        || s.startsWith(QLatin1String("https://"), Qt::CaseInsensitive)
        || s.startsWith(QLatin1String("tg://"), Qt::CaseInsensitive);
}
} // namespace

DropShelfModel::DropShelfModel(QObject *parent)
    : QObject(parent)
{
    load();
    if (QClipboard *cb = QGuiApplication::clipboard()) {
        connect(cb, &QClipboard::dataChanged, this, &DropShelfModel::onClipboardChanged);
    }
}

QString DropShelfModel::storagePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/drop_shelf.json");
}

QString DropShelfModel::thumbDir()
{
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::CacheLocation)
        + QStringLiteral("/drop-shelf");
    QDir().mkpath(dir);
    ::chmod(dir.toUtf8().constData(), 0700);
    return dir;
}

void DropShelfModel::removeOwnedThumb(const QVariantMap &item)
{
    const QString fp = item.value(QStringLiteral("filePath")).toString();
    if (fp.isEmpty())
        return;
    const QString dir = thumbDir();
    const QFileInfo fi(fp);
    if (fi.absolutePath() == dir && fi.fileName().startsWith(QLatin1String("clip_")))
        QFile::remove(fp);
}

void DropShelfModel::enforceCacheQuota(const QVariantList &activeItems)
{
    QSet<QString> keep;
    for (const QVariant &v : activeItems) {
        const QString fp = v.toMap().value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty())
            keep.insert(fp);
    }
    const QDir dir(thumbDir());
    QFileInfoList entries = dir.entryInfoList({QStringLiteral("clip_*.png")}, QDir::Files, QDir::Time | QDir::Reversed);
    qint64 total = 0;
    for (const QFileInfo &fi : entries)
        total += fi.size();
    for (const QFileInfo &fi : entries) {
        const QString abs = fi.absoluteFilePath();
        if (!keep.contains(abs) || total > kMaxCacheBytes) {
            if (!keep.contains(abs)) {
                total -= fi.size();
                QFile::remove(abs);
            }
        }
    }
}

void DropShelfModel::onClipboardChanged()
{
    if (m_ignoreClipboard)
        return;
    const QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return;
    const QMimeData *mime = cb->mimeData();
    if (!mime)
        return;

    if (mime->hasUrls()) {
        bool addedAny = false;
        for (const QUrl &u : mime->urls()) {
            if (u.isLocalFile()) {
                addFile(u.toLocalFile(), QStringLiteral("Буфер"));
                addedAny = true;
            }
        }
        if (addedAny)
            return;
    }
    if (mime->hasImage()) {
        const QImage img = qvariant_cast<QImage>(mime->imageData());
        if (!img.isNull()) {
            // Масштабирование, SHA-256 дедупликация и сжатие PNG выполняются в QThreadPool —
            // 0 мс блокировки GUI-потока композитора!
            const QString dir = thumbDir();
            const int seq = ++m_seq;
            const qint64 ts = QDateTime::currentMSecsSinceEpoch();
            QPointer<DropShelfModel> guard(this);
            QThreadPool::globalInstance()->start([guard, img, dir, seq, ts] {
                const QImage scaled = (img.width() > 960 || img.height() > 960)
                    ? img.scaled(960, 960, Qt::KeepAspectRatio, Qt::SmoothTransformation)
                    : img;
                QCryptographicHash h(QCryptographicHash::Sha256);
                const QSize sz = scaled.size();
                h.addData(QByteArrayView(reinterpret_cast<const char *>(&sz), sizeof(sz)));
                const qsizetype bytes = std::min<qsizetype>(scaled.sizeInBytes(), 1024 * 1024);
                if (bytes > 0)
                    h.addData(QByteArrayView(reinterpret_cast<const char *>(scaled.constBits()), bytes));
                const QString digest = QString::fromLatin1(h.result().toHex());
                const QString file = dir + QStringLiteral("/clip_%1_%2.png").arg(ts).arg(seq);
                if (!scaled.save(file, "PNG"))
                    return;
                if (!guard || !QCoreApplication::instance()) {
                    QFile::remove(file);
                    return;
                }
                QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, file, digest] {
                    if (!guard) {
                        QFile::remove(file);
                        return;
                    }
                    if (!digest.isEmpty() && digest == guard->m_lastImageHash) {
                        QFile::remove(file);
                        return;
                    }
                    guard->m_lastImageHash = digest;
                    guard->addImageFile(file, QStringLiteral("Снимок"));
                    enforceCacheQuota(guard->m_items);
                }, Qt::QueuedConnection);
            });
            return;
        }
    }
    if (mime->hasText()) {
        const QString text = mime->text().trimmed();
        if (!text.isEmpty())
            addText(text, QStringLiteral("Буфер"));
    }
}

void DropShelfModel::addText(const QString &text, const QString &source)
{
    const QString cleaned = text.left(4096).trimmed();
    if (cleaned.isEmpty())
        return;
    const bool isUrl = looksLikeUrl(cleaned);
    const QString title = cleaned.section(u'\n', 0, 0).left(72);
    insertOrBump(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("s_%1_%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(++m_seq)},
        {QStringLiteral("type"), isUrl ? QStringLiteral("url") : QStringLiteral("text")},
        {QStringLiteral("title"), title},
        {QStringLiteral("preview"), cleaned.left(180)},
        {QStringLiteral("payload"), cleaned},
        {QStringLiteral("filePath"), QString()},
        {QStringLiteral("thumb"), QString()},
        {QStringLiteral("source"), source.isEmpty() ? QStringLiteral("Текст") : source},
        {QStringLiteral("pinned"), false},
        {QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch()},
    });
}

void DropShelfModel::addFile(const QString &filePath, const QString &source)
{
    const QFileInfo fi(filePath);
    if (!fi.exists())
        return;
    if (fi.isFile() && isImageExt(fi.suffix())) {
        addImageFile(fi.absoluteFilePath(), source);
        return;
    }
    insertOrBump(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("f_%1_%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(++m_seq)},
        {QStringLiteral("type"), QStringLiteral("file")},
        {QStringLiteral("title"), fi.fileName()},
        {QStringLiteral("preview"), fi.absoluteFilePath()},
        {QStringLiteral("payload"), fi.absoluteFilePath()},
        {QStringLiteral("filePath"), fi.absoluteFilePath()},
        {QStringLiteral("thumb"), QString()},
        {QStringLiteral("source"), source.isEmpty() ? (fi.isDir() ? QStringLiteral("Папка") : QStringLiteral("Файл")) : source},
        {QStringLiteral("pinned"), false},
        {QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch()},
    });
}

void DropShelfModel::addImageFile(const QString &filePath, const QString &source)
{
    const QFileInfo fi(filePath);
    if (!fi.exists() || !fi.isFile())
        return;
    insertOrBump(QVariantMap{
        {QStringLiteral("id"), QStringLiteral("i_%1_%2").arg(QDateTime::currentMSecsSinceEpoch()).arg(++m_seq)},
        {QStringLiteral("type"), QStringLiteral("image")},
        {QStringLiteral("title"), fi.fileName()},
        {QStringLiteral("preview"), fi.absoluteFilePath()},
        {QStringLiteral("payload"), fi.absoluteFilePath()},
        {QStringLiteral("filePath"), fi.absoluteFilePath()},
        {QStringLiteral("thumb"), QUrl::fromLocalFile(fi.absoluteFilePath()).toString()},
        {QStringLiteral("source"), source.isEmpty() ? QStringLiteral("Изображение") : source},
        {QStringLiteral("pinned"), false},
        {QStringLiteral("ts"), QDateTime::currentMSecsSinceEpoch()},
    });
}

void DropShelfModel::insertOrBump(const QVariantMap &entry)
{
    const QString payload = entry.value(QStringLiteral("payload")).toString();
    const QString type = entry.value(QStringLiteral("type")).toString();
    bool wasPinned = false;
    for (int i = 0; i < m_items.size(); ++i) {
        const QVariantMap cur = m_items[i].toMap();
        if (cur.value(QStringLiteral("type")).toString() == type
            && cur.value(QStringLiteral("payload")).toString() == payload) {
            wasPinned = cur.value(QStringLiteral("pinned")).toBool();
            m_items.removeAt(i);
            break;
        }
    }
    QVariantMap next = entry;
    if (wasPinned)
        next.insert(QStringLiteral("pinned"), true);
    m_items.prepend(next);
    trimToCapacity();
    save();
    emit itemsChanged();
}

void DropShelfModel::trimToCapacity()
{
    while (m_items.size() > kMaxItems) {
        int removeIdx = -1;
        for (int i = m_items.size() - 1; i >= 0; --i) {
            if (!m_items[i].toMap().value(QStringLiteral("pinned")).toBool()) {
                removeIdx = i;
                break;
            }
        }
        if (removeIdx < 0)
            removeIdx = m_items.size() - 1;
        removeOwnedThumb(m_items[removeIdx].toMap());
        m_items.removeAt(removeIdx);
    }
}

void DropShelfModel::copyToClipboard(const QString &itemId)
{
    QClipboard *cb = QGuiApplication::clipboard();
    if (!cb)
        return;
    for (const QVariant &v : std::as_const(m_items)) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != itemId)
            continue;
        const QString type = m.value(QStringLiteral("type")).toString();
        const QString payload = m.value(QStringLiteral("payload")).toString();
        m_ignoreClipboard = true;
        if (type == QLatin1String("image") && QFile::exists(payload)) {
            QImage img(payload);
            if (!img.isNull())
                cb->setImage(img);
            else
                cb->setText(payload);
        } else if (type == QLatin1String("file") && QFile::exists(payload)) {
            auto *md = new QMimeData;
            md->setUrls({QUrl::fromLocalFile(payload)});
            md->setText(payload);
            cb->setMimeData(md);
        } else {
            cb->setText(payload);
        }
        m_ignoreClipboard = false;
        return;
    }
}

void DropShelfModel::togglePin(const QString &itemId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        QVariantMap m = m_items[i].toMap();
        if (m.value(QStringLiteral("id")).toString() == itemId) {
            m.insert(QStringLiteral("pinned"), !m.value(QStringLiteral("pinned")).toBool());
            m_items[i] = m;
            save();
            emit itemsChanged();
            return;
        }
    }
}

void DropShelfModel::removeItem(const QString &itemId)
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].toMap().value(QStringLiteral("id")).toString() == itemId) {
            removeOwnedThumb(m_items[i].toMap());
            m_items.removeAt(i);
            save();
            emit itemsChanged();
            return;
        }
    }
}

void DropShelfModel::clearUnpinned()
{
    QVariantList kept;
    for (const QVariant &v : std::as_const(m_items)) {
        if (v.toMap().value(QStringLiteral("pinned")).toBool())
            kept.append(v);
        else
            removeOwnedThumb(v.toMap());
    }
    if (kept.size() == m_items.size())
        return;
    m_items = kept;
    save();
    emit itemsChanged();
}

void DropShelfModel::load()
{
    m_items.clear();
    QFile f(storagePath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray())
        return;
    for (const QJsonValue &v : doc.array()) {
        if (!v.isObject())
            continue;
        const QVariantMap m = v.toObject().toVariantMap();
        const QString fp = m.value(QStringLiteral("filePath")).toString();
        if (!fp.isEmpty() && !QFile::exists(fp))
            continue;
        if (!m.value(QStringLiteral("payload")).toString().isEmpty()) {
            m_items.append(m);
            if (m_items.size() >= kMaxItems)
                break;
        }
    }
}

void DropShelfModel::save() const
{
    const QString path = storagePath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray arr;
    for (const QVariant &v : m_items)
        arr.append(QJsonObject::fromVariantMap(v.toMap()));
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

} // namespace naomi::compositor
