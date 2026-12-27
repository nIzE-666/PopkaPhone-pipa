#include "widget_layout_controller.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

#include <algorithm>
#include <functional>

Q_LOGGING_CATEGORY(lcSolarisWidgets, "naomi.shell.v2.widgets")

namespace naomi::compositor {

namespace {

constexpr int kSchemaVersion = 1;
constexpr int kNotesSaveDebounceMs = 400;

QString defaultStorageDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/solaris");
}

bool writeFileAtomic0600(const QString &path, const QByteArray &data)
{
    const QString dir = QFileInfo(path).absolutePath();
    if (!QDir().mkpath(dir))
        return false;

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

    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        qCWarning(lcSolarisWidgets, "failed to open %s for atomic write", qPrintable(path));
        return false;
    }
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    if (f.write(data) != data.size() || !f.commit()) {
        qCWarning(lcSolarisWidgets, "failed to commit %s", qPrintable(path));
        return false;
    }
    QFile::setPermissions(path, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    return true;
}

bool parseValidJson(const QString &path, const std::function<bool(const QJsonObject &)> &validator, QJsonObject &out)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return false;
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll(), &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return false;
    const QJsonObject obj = doc.object();
    if (!validator(obj))
        return false;
    out = obj;
    return true;
}

bool loadJsonWithRecovery(const QString &path,
                          const std::function<bool(const QJsonObject &)> &validator,
                          QJsonObject &out)
{
    if (QFile::exists(path)) {
        if (parseValidJson(path, validator, out))
            return true;

        const QString bakPath = path + QStringLiteral(".bak");
        if (QFile::exists(bakPath) && parseValidJson(bakPath, validator, out)) {
            qCWarning(lcSolarisWidgets, "recovered corrupt %s from .bak", qPrintable(path));
            return true;
        }

        const QString corruptPath = path + QStringLiteral(".corrupt");
        if (QFile::exists(corruptPath))
            QFile::remove(corruptPath);
        if (!QFile::rename(path, corruptPath))
            qCWarning(lcSolarisWidgets, "failed to quarantine corrupt %s", qPrintable(path));
        else
            qCWarning(lcSolarisWidgets, "quarantined corrupt %s -> %s", qPrintable(path), qPrintable(corruptPath));
        return false;
    }

    const QString bakPath = path + QStringLiteral(".bak");
    if (QFile::exists(bakPath) && parseValidJson(bakPath, validator, out)) {
        qCWarning(lcSolarisWidgets, "restored missing %s from .bak", qPrintable(path));
        return true;
    }
    return false;
}

} // namespace

const WidgetLayoutController::WidgetSpec *WidgetLayoutController::specForType(const QString &type)
{
    static const WidgetSpec kSpecs[] = {
        {"clock", 4, 2, 3, 2},
        {"media", 4, 2, 3, 2},
        {"popkalink", 4, 2, 3, 2},
        {"battery", 2, 2, 2, 2},
        {"notes", 4, 3, 3, 2},
        {"app_pair", 4, 2, 3, 1},
    };
    for (const WidgetSpec &s : kSpecs) {
        if (type == QLatin1String(s.type))
            return &s;
    }
    return nullptr;
}

bool WidgetLayoutController::isAllowedWidgetType(const QString &type)
{
    return specForType(type) != nullptr;
}

WidgetLayoutController::WidgetLayoutController(QObject *parent)
    : QObject(parent)
    , m_storageDir(defaultStorageDir())
{
    m_notesSaveTimer.setSingleShot(true);
    m_notesSaveTimer.setInterval(kNotesSaveDebounceMs);
    connect(&m_notesSaveTimer, &QTimer::timeout, this, &WidgetLayoutController::flushNotes);
    loadAll();
}

WidgetLayoutController::~WidgetLayoutController()
{
    flushNotes();
}

void WidgetLayoutController::setStorageDir(const QString &path)
{
    const QString norm = path.trimmed();
    if (norm.isEmpty() || norm == m_storageDir)
        return;
    flushNotes();
    m_storageDir = norm;
    loadAll();
    emit layoutChanged();
}

QString WidgetLayoutController::widgetsFilePath() const
{
    return m_storageDir + QStringLiteral("/widgets.json");
}

QString WidgetLayoutController::notesFilePath() const
{
    return m_storageDir + QStringLiteral("/notes.json");
}

QVariantList WidgetLayoutController::items() const
{
    QVariantList out;
    out.reserve(m_widgets.size());
    for (const WidgetEntry &w : m_widgets) {
        const GridRect &r = rectFor(w, m_portrait);
        out.append(QVariantMap{
            {QStringLiteral("id"), w.id},
            {QStringLiteral("type"), w.type},
            {QStringLiteral("col"), r.col},
            {QStringLiteral("row"), r.row},
            {QStringLiteral("colSpan"), r.colSpan},
            {QStringLiteral("rowSpan"), r.rowSpan},
            {QStringLiteral("placed"), r.placed},
            {QStringLiteral("config"), w.config},
        });
    }
    return out;
}

void WidgetLayoutController::setOrientation(const QString &orientation)
{
    const bool nextPortrait = (orientation.trimmed().toLower() == QLatin1String("portrait"));
    if (nextPortrait == m_portrait)
        return;
    m_portrait = nextPortrait;
    if (ensureOrientationPacked(m_portrait))
        saveWidgets();
    emit orientationChanged();
    emit layoutChanged();
}

void WidgetLayoutController::setSuspended(bool suspended)
{
    if (suspended == m_suspended)
        return;
    m_suspended = suspended;
    emit suspendedChanged();
}

int WidgetLayoutController::indexOfWidget(const QString &id) const
{
    for (int i = 0; i < m_widgets.size(); ++i) {
        if (m_widgets[i].id == id)
            return i;
    }
    return -1;
}

bool WidgetLayoutController::collides(bool portrait, int col, int row, int colSpan, int rowSpan,
                                      const QString &ignoreId) const
{
    const int maxCols = portrait ? kPortraitCols : kLandscapeCols;
    const int maxRows = portrait ? kPortraitRows : kLandscapeRows;
    if (col < 0 || row < 0 || colSpan <= 0 || rowSpan <= 0)
        return true;
    if (col + colSpan > maxCols || row + rowSpan > maxRows)
        return true;

    for (const WidgetEntry &other : m_widgets) {
        if (other.id == ignoreId)
            continue;
        const GridRect &r = rectFor(other, portrait);
        if (!r.initialized || !r.placed)
            continue;
        const bool overlapX = (col < r.col + r.colSpan) && (col + colSpan > r.col);
        const bool overlapY = (row < r.row + r.rowSpan) && (row + rowSpan > r.row);
        if (overlapX && overlapY)
            return true;
    }
    return false;
}

bool WidgetLayoutController::findFreeSlot(bool portrait, int colSpan, int rowSpan,
                                          int &outCol, int &outRow, const QString &ignoreId) const
{
    const int maxCols = portrait ? kPortraitCols : kLandscapeCols;
    const int maxRows = portrait ? kPortraitRows : kLandscapeRows;
    if (colSpan <= 0 || rowSpan <= 0 || colSpan > maxCols || rowSpan > maxRows)
        return false;

    for (int row = 0; row <= maxRows - rowSpan; ++row) {
        for (int col = 0; col <= maxCols - colSpan; ++col) {
            if (!collides(portrait, col, row, colSpan, rowSpan, ignoreId)) {
                outCol = col;
                outRow = row;
                return true;
            }
        }
    }
    return false;
}

bool WidgetLayoutController::ensureOrientationPacked(bool portrait)
{
    const int maxCols = portrait ? kPortraitCols : kLandscapeCols;
    const int maxRows = portrait ? kPortraitRows : kLandscapeRows;
    bool changed = false;

    for (WidgetEntry &w : m_widgets) {
        GridRect &target = rectFor(w, portrait);
        if (target.initialized)
            continue;
        const WidgetSpec *spec = specForType(w.type);
        const GridRect &source = rectFor(w, !portrait);
        const int baseCols = source.initialized ? source.colSpan : (spec ? spec->defaultColSpan : 2);
        const int baseRows = source.initialized ? source.rowSpan : (spec ? spec->defaultRowSpan : 2);
        const int minCols = spec ? spec->minColSpan : 1;
        const int minRows = spec ? spec->minRowSpan : 1;

        const int clampedCols = std::clamp(baseCols, minCols, maxCols);
        const int clampedRows = std::clamp(baseRows, minRows, maxRows);

        int foundCol = 0;
        int foundRow = 0;
        target.colSpan = clampedCols;
        target.rowSpan = clampedRows;
        target.initialized = true;
        if (findFreeSlot(portrait, clampedCols, clampedRows, foundCol, foundRow, w.id)) {
            target.col = foundCol;
            target.row = foundRow;
            target.placed = true;
        } else {
            target.col = -1;
            target.row = -1;
            target.placed = false;
        }
        changed = true;
    }
    return changed;
}

QString WidgetLayoutController::addWidget(const QString &type)
{
    const QString normType = type.trimmed().toLower();
    const WidgetSpec *spec = specForType(normType);
    if (!spec) {
        qCWarning(lcSolarisWidgets, "rejected unknown widget type '%s'", qPrintable(type));
        return {};
    }
    if (m_widgets.size() >= kMaxWidgets)
        return {};

    const int maxCols = m_portrait ? kPortraitCols : kLandscapeCols;
    const int maxRows = m_portrait ? kPortraitRows : kLandscapeRows;
    const int colSpan = std::clamp(spec->defaultColSpan, spec->minColSpan, maxCols);
    const int rowSpan = std::clamp(spec->defaultRowSpan, spec->minRowSpan, maxRows);

    int col = 0;
    int row = 0;
    if (!findFreeSlot(m_portrait, colSpan, rowSpan, col, row))
        return {};

    QString id;
    do {
        id = QStringLiteral("w_%1").arg(m_nextSeq++);
    } while (indexOfWidget(id) >= 0);

    WidgetEntry entry;
    entry.id = id;
    entry.type = normType;
    GridRect &cur = rectFor(entry, m_portrait);
    cur.col = col;
    cur.row = row;
    cur.colSpan = colSpan;
    cur.rowSpan = rowSpan;
    cur.placed = true;
    cur.initialized = true;

    m_widgets.append(entry);
    saveWidgets();
    emit layoutChanged();
    return id;
}

bool WidgetLayoutController::removeWidget(const QString &id)
{
    const int idx = indexOfWidget(id);
    if (idx < 0)
        return false;
    m_widgets.removeAt(idx);
    saveWidgets();
    if (m_notes.remove(id) > 0) {
        m_notesDirty = true;
        flushNotes();
        emit noteChanged(id);
    }
    emit layoutChanged();
    return true;
}

bool WidgetLayoutController::moveWidget(const QString &id, int col, int row)
{
    const int idx = indexOfWidget(id);
    if (idx < 0)
        return false;
    WidgetEntry &w = m_widgets[idx];
    GridRect &r = rectFor(w, m_portrait);
    if (collides(m_portrait, col, row, r.colSpan, r.rowSpan, id))
        return false;
    r.col = col;
    r.row = row;
    r.placed = true;
    r.initialized = true;
    saveWidgets();
    emit layoutChanged();
    return true;
}

bool WidgetLayoutController::resizeWidget(const QString &id, int colSpan, int rowSpan)
{
    const int idx = indexOfWidget(id);
    if (idx < 0)
        return false;
    WidgetEntry &w = m_widgets[idx];
    const WidgetSpec *spec = specForType(w.type);
    const int minCols = spec ? spec->minColSpan : 1;
    const int minRows = spec ? spec->minRowSpan : 1;
    if (colSpan < minCols || rowSpan < minRows)
        return false;

    GridRect &r = rectFor(w, m_portrait);
    if (!r.placed)
        return false;
    if (collides(m_portrait, r.col, r.row, colSpan, rowSpan, id))
        return false;

    r.colSpan = colSpan;
    r.rowSpan = rowSpan;
    saveWidgets();
    emit layoutChanged();
    return true;
}

bool WidgetLayoutController::setWidgetConfig(const QString &id, const QVariantMap &config)
{
    const int idx = indexOfWidget(id);
    if (idx < 0)
        return false;
    if (m_widgets[idx].config == config)
        return true;
    m_widgets[idx].config = config;
    saveWidgets();
    emit layoutChanged();
    return true;
}

QString WidgetLayoutController::noteText(const QString &id) const
{
    return m_notes.value(id);
}

void WidgetLayoutController::setNoteText(const QString &id, const QString &text)
{
    if (id.isEmpty())
        return;
    const QString clipped = (text.size() > kMaxNoteChars) ? text.left(kMaxNoteChars) : text;
    if (m_notes.value(id) == clipped && m_notes.contains(id))
        return;
    m_notes.insert(id, clipped);
    m_notesDirty = true;
    m_notesSaveTimer.start();
    emit noteChanged(id);
}

void WidgetLayoutController::flushNotes()
{
    m_notesSaveTimer.stop();
    if (!m_notesDirty)
        return;
    m_notesDirty = false;
    saveNotes();
}

void WidgetLayoutController::loadAll()
{
    m_widgets.clear();
    m_notes.clear();
    m_notesDirty = false;
    m_notesSaveTimer.stop();
    m_nextSeq = 1;
    loadWidgets();
    loadNotes();
    ensureOrientationPacked(m_portrait);
}

void WidgetLayoutController::loadWidgets()
{
    QJsonObject root;
    const auto validator = [](const QJsonObject &obj) {
        return obj.value(QStringLiteral("schemaVersion")).toInt() == kSchemaVersion
            && obj.value(QStringLiteral("items")).isArray();
    };
    if (!loadJsonWithRecovery(widgetsFilePath(), validator, root))
        return;

    const QJsonArray arr = root.value(QStringLiteral("items")).toArray();
    auto parseGrid = [](const QJsonObject &o, const WidgetSpec *spec, int maxCols, int maxRows, GridRect &dst) {
        if (o.isEmpty())
            return;
        dst.initialized = true;
        dst.colSpan = std::clamp(o.value(QStringLiteral("colSpan")).toInt(spec->defaultColSpan), spec->minColSpan, maxCols);
        dst.rowSpan = std::clamp(o.value(QStringLiteral("rowSpan")).toInt(spec->defaultRowSpan), spec->minRowSpan, maxRows);
        dst.col = o.value(QStringLiteral("col")).toInt(-1);
        dst.row = o.value(QStringLiteral("row")).toInt(-1);
        const bool explicitPlaced = o.value(QStringLiteral("placed")).toBool(true);
        dst.placed = explicitPlaced && dst.col >= 0 && dst.row >= 0
            && dst.col + dst.colSpan <= maxCols && dst.row + dst.rowSpan <= maxRows;
    };

    for (const QJsonValue &v : arr) {
        if (m_widgets.size() >= kMaxWidgets)
            break;
        if (!v.isObject())
            continue;
        const QJsonObject item = v.toObject();
        const QString id = item.value(QStringLiteral("id")).toString().trimmed();
        const QString type = item.value(QStringLiteral("type")).toString().trimmed().toLower();
        const WidgetSpec *spec = specForType(type);
        if (id.isEmpty() || !spec || indexOfWidget(id) >= 0)
            continue;

        WidgetEntry entry;
        entry.id = id;
        entry.type = type;
        entry.config = item.value(QStringLiteral("config")).toObject().toVariantMap();
        parseGrid(item.value(QStringLiteral("landscape")).toObject(), spec, kLandscapeCols, kLandscapeRows, entry.landscape);
        parseGrid(item.value(QStringLiteral("portrait")).toObject(), spec, kPortraitCols, kPortraitRows, entry.portrait);

        // Drop colliding loaded placements gracefully so state never becomes corrupted.
        if (entry.landscape.initialized && entry.landscape.placed
            && collides(false, entry.landscape.col, entry.landscape.row, entry.landscape.colSpan, entry.landscape.rowSpan)) {
            entry.landscape.initialized = false;
            entry.landscape.placed = false;
        }
        if (entry.portrait.initialized && entry.portrait.placed
            && collides(true, entry.portrait.col, entry.portrait.row, entry.portrait.colSpan, entry.portrait.rowSpan)) {
            entry.portrait.initialized = false;
            entry.portrait.placed = false;
        }

        if (id.startsWith(QLatin1String("w_"))) {
            bool ok = false;
            const int num = id.mid(2).toInt(&ok);
            if (ok && num >= m_nextSeq)
                m_nextSeq = num + 1;
        }
        m_widgets.append(entry);
    }
}

void WidgetLayoutController::loadNotes()
{
    QJsonObject root;
    const auto validator = [](const QJsonObject &obj) {
        return obj.value(QStringLiteral("schemaVersion")).toInt() == kSchemaVersion
            && obj.value(QStringLiteral("notes")).isObject();
    };
    if (!loadJsonWithRecovery(notesFilePath(), validator, root))
        return;

    const QJsonObject notes = root.value(QStringLiteral("notes")).toObject();
    for (auto it = notes.constBegin(); it != notes.constEnd(); ++it) {
        if (!it.value().isString())
            continue;
        QString text = it.value().toString();
        if (text.size() > kMaxNoteChars)
            text.truncate(kMaxNoteChars);
        m_notes.insert(it.key(), text);
    }
}

void WidgetLayoutController::saveWidgets() const
{
    auto encodeGrid = [](const GridRect &r) -> QJsonObject {
        QJsonObject o{
            {QStringLiteral("col"), r.col},
            {QStringLiteral("row"), r.row},
            {QStringLiteral("colSpan"), r.colSpan},
            {QStringLiteral("rowSpan"), r.rowSpan},
        };
        if (!r.placed)
            o.insert(QStringLiteral("placed"), false);
        return o;
    };

    QJsonArray arr;
    for (const WidgetEntry &w : m_widgets) {
        QJsonObject obj{
            {QStringLiteral("id"), w.id},
            {QStringLiteral("type"), w.type},
            {QStringLiteral("config"), QJsonObject::fromVariantMap(w.config)},
        };
        if (w.landscape.initialized)
            obj.insert(QStringLiteral("landscape"), encodeGrid(w.landscape));
        if (w.portrait.initialized)
            obj.insert(QStringLiteral("portrait"), encodeGrid(w.portrait));
        arr.append(obj);
    }

    const QJsonObject root{
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("items"), arr},
    };
    writeFileAtomic0600(widgetsFilePath(), QJsonDocument(root).toJson(QJsonDocument::Compact));
}

void WidgetLayoutController::saveNotes() const
{
    QJsonObject notesObj;
    for (auto it = m_notes.cbegin(); it != m_notes.cend(); ++it)
        notesObj.insert(it.key(), it.value());

    const QJsonObject root{
        {QStringLiteral("schemaVersion"), kSchemaVersion},
        {QStringLiteral("notes"), notesObj},
    };
    writeFileAtomic0600(notesFilePath(), QJsonDocument(root).toJson(QJsonDocument::Compact));
}

} // namespace naomi::compositor
