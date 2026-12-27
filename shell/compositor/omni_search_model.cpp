#include "omni_search_model.h"

#include <QCoreApplication>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QPointer>
#include <QStandardPaths>
#include <QThreadPool>

#include <algorithm>
#include <cmath>

namespace naomi::compositor {

namespace {

// Minimal recursive-descent arithmetic parser: zero shell/JS eval risk.
class MathParser {
public:
    explicit MathParser(const QString &src) : m_s(src) {}

    bool parse(double &out)
    {
        skipWs();
        if (m_pos >= m_s.size())
            return false;
        out = parseExpr();
        skipWs();
        return m_ok && m_hasOp && m_pos == m_s.size() && std::isfinite(out);
    }

private:
    void skipWs()
    {
        while (m_pos < m_s.size() && m_s[m_pos].isSpace())
            ++m_pos;
    }

    double parseExpr()
    {
        double lhs = parseTerm();
        while (m_ok) {
            skipWs();
            if (m_pos >= m_s.size())
                break;
            const QChar c = m_s[m_pos];
            if (c == u'+' || c == u'-') {
                ++m_pos;
                m_hasOp = true;
                const double rhs = parseTerm();
                lhs = (c == u'+') ? (lhs + rhs) : (lhs - rhs);
            } else {
                break;
            }
        }
        return lhs;
    }

    double parseTerm()
    {
        double lhs = parseFactor();
        while (m_ok) {
            skipWs();
            if (m_pos >= m_s.size())
                break;
            const QChar c = m_s[m_pos];
            if (c == u'*' || c == u'/' || c == u'%' || c == u'x' || c == u'X' || c == QChar(0x00D7)) {
                ++m_pos;
                m_hasOp = true;
                const double rhs = parseFactor();
                if (c == u'/') {
                    if (std::fabs(rhs) < 1e-12) {
                        m_ok = false;
                        return 0.0;
                    }
                    lhs /= rhs;
                } else if (c == u'%') {
                    if (std::fabs(rhs) < 1e-12) {
                        m_ok = false;
                        return 0.0;
                    }
                    lhs = std::fmod(lhs, rhs);
                } else {
                    lhs *= rhs;
                }
            } else {
                break;
            }
        }
        return lhs;
    }

    double parseFactor()
    {
        if (++m_depth > 64) {
            m_ok = false;
            return 0.0;
        }
        struct DepthGuard { int &d; ~DepthGuard() { --d; } } dg{m_depth};
        skipWs();
        if (m_pos >= m_s.size()) {
            m_ok = false;
            return 0.0;
        }
        double val = 0.0;
        if (m_s[m_pos] == u'+') {
            ++m_pos;
            val = parseFactor();
        } else if (m_s[m_pos] == u'-') {
            ++m_pos;
            val = -parseFactor();
        } else if (m_s[m_pos] == u'(') {
            ++m_pos;
            val = parseExpr();
            skipWs();
            if (m_pos < m_s.size() && m_s[m_pos] == u')') {
                ++m_pos;
            } else {
                m_ok = false;
                return 0.0;
            }
        } else {
            const qsizetype start = m_pos;
            bool dot = false;
            while (m_pos < m_s.size()) {
                const QChar c = m_s[m_pos];
                if (c.isDigit()) {
                    ++m_pos;
                } else if ((c == u'.' || c == u',') && !dot) {
                    dot = true;
                    ++m_pos;
                } else {
                    break;
                }
            }
            if (m_pos == start) {
                m_ok = false;
                return 0.0;
            }
            QString num = m_s.mid(start, m_pos - start);
            num.replace(u',', u'.');
            bool ok = false;
            val = num.toDouble(&ok);
            if (!ok) {
                m_ok = false;
                return 0.0;
            }
        }
        // Постфиксный унарный процент (напр. `50%` = 0.5, `200 * 15%` = 30), не конфликтует с бинарным `a % b`
        skipWs();
        while (m_ok && m_pos < m_s.size() && m_s[m_pos] == u'%') {
            qsizetype next = m_pos + 1;
            while (next < m_s.size() && m_s[next].isSpace())
                ++next;
            const bool startsRhs = (next < m_s.size())
                && (m_s[next].isDigit() || m_s[next] == u'(' || m_s[next] == u'.' || m_s[next] == u',');
            if (startsRhs)
                break; // это бинарный остаток от деления a % b
            ++m_pos;
            m_hasOp = true;
            val *= 0.01;
            skipWs();
        }
        return val;
    }

    QString m_s;
    qsizetype m_pos = 0;
    int m_depth = 0;
    bool m_ok = true;
    bool m_hasOp = false;
};

struct SystemActionDef {
    const char *id;
    const char *title;
    const char *sub;
    const char *icon;
    const char *accent;
    const char *keywords;
};

const SystemActionDef kSystemActions[] = {
    {"hz:144", "Экран 144 Гц", "Максимальная плавность HWC2 VRR", "speed", "#FFD28B", "144 гц hz частота экран refresh"},
    {"hz:120", "Экран 120 Гц", "Сбалансированная частота VRR 120→30 Гц", "display_settings", "#B7A7FF", "120 гц hz частота экран refresh"},
    {"hz:60", "Экран 60 Гц", "Экономия батареи", "eco", "#7DE0B7", "60 гц hz частота эконом"},
    {"profile:eco", "Профиль: Эконом", "60 Гц, бережный CPU/GPU", "eco", "#7DE0B7", "эконом eco батарея питание профиль"},
    {"profile:balanced", "Профиль: Баланс", "120 Гц, адаптивный буст", "balance", "#B7A7FF", "баланс balanced питание профиль"},
    {"profile:performance", "Профиль: Максимум", "144 Гц, 3.19 ГГц SM8250", "rocket_launch", "#FFD28B", "максимум performance игры профиль"},
    {"night:toggle", "Ночной фильтр", "Тёплый аппаратный CTM-фильтр экрана", "nightlight", "#FFD28B", "ночь ночной night теплый фильтр глаза"},
    {"popkalink:open", "PopkaLink (2-й монитор)", "Открыть экран Windows / PopkaTV", "desktop_windows", "#9CDBFF", "popkalink монитор windows pc экран зеркало"},
    {"settings:network", "Настройки: Сеть и VPN", "Wi-Fi, Bluetooth, NaiveProxy VPN", "wifi", "#7DE0B7", "сеть wifi wi-fi vpn bluetooth впн"},
    {"settings:screen", "Настройки: Экран и звук", "Яркость, VRR, 4 динамика", "display_settings", "#B7A7FF", "экран звук яркость громкость динамики"},
    {"settings:battery", "Настройки: Батарея", "Лимит заряда, здоровье аккумулятора", "battery_full", "#7DE0B7", "батарея заряд аккумулятор"},
    {"settings:input", "Настройки: Ввод и геймпад", "Мышь, трекпад, тач, клавиатура", "mouse", "#9CDBFF", "мышь клавиатура тач геймпад ввод"},
    {"settings:system", "Настройки: Система", "SM8250, службы, профили приложений", "tune", "#AFBDD8", "система службы профили перезагрузка"},
    {"action:screenshot", "Скриншот экрана", "Сделать снимок всего экрана", "screenshot_monitor", "#9CDBFF", "скриншот снимок screenshot фото экрана"},
    {"action:area_shot", "Скриншот области", "Выбрать прямоугольную область экрана", "crop", "#9CDBFF", "область рамка вырезать скриншот area crop"},
    {"action:ocr", "Screen Lens OCR", "Распознать текст с области экрана (офлайн)", "document_scanner", "#7DE0B7", "ocr текст распознать скан lens сфотографировать скопировать текст"},
    {"action:keyboard", "Экранная клавиатура", "Показать / скрыть клавиатуру Прилив", "keyboard", "#B7A7FF", "клавиатура keyboard печать"},
    {"action:rotate", "Повернуть экран", "Переключить альбомную / портретную ориентацию", "screen_rotation", "#9CDBFF", "поворот ориентация rotate портрет"},
    {"action:recents", "Недавние окна", "Открыть обзор открытых приложений", "view_carousel", "#B7A7FF", "недавние окна recents задачи"},
};

} // namespace

OmniResultsListModel::OmniResultsListModel(QObject *parent)
    : QAbstractListModel(parent)
{
}

int OmniResultsListModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : int(m_items.size());
}

QVariant OmniResultsListModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() < 0 || index.row() >= m_items.size())
        return {};
    const QVariantMap &item = m_items[index.row()];
    switch (role) {
    case KindRole: return item.value(QStringLiteral("kind"));
    case TitleRole: return item.value(QStringLiteral("title"));
    case SubtitleRole: return item.value(QStringLiteral("subtitle"));
    case IconRole: return item.value(QStringLiteral("icon"));
    case AccentRole: return item.value(QStringLiteral("accent"));
    case CanSplitRole: return item.value(QStringLiteral("canSplit"));
    case PayloadRole: return item.value(QStringLiteral("payload"));
    case AppTypeRole: return item.value(QStringLiteral("appType"));
    case AppIdRole: return item.value(QStringLiteral("appId"));
    case AppRole: return item.value(QStringLiteral("app"));
    case PkgRole: return item.value(QStringLiteral("pkg"));
    case GameRole: return item.value(QStringLiteral("game"));
    default: return {};
    }
}

QHash<int, QByteArray> OmniResultsListModel::roleNames() const
{
    return {
        {KindRole, "kind"},
        {TitleRole, "title"},
        {SubtitleRole, "subtitle"},
        {IconRole, "icon"},
        {AccentRole, "accent"},
        {CanSplitRole, "canSplit"},
        {PayloadRole, "payload"},
        {AppTypeRole, "appType"},
        {AppIdRole, "appId"},
        {AppRole, "app"},
        {PkgRole, "pkg"},
        {GameRole, "game"},
    };
}

void OmniResultsListModel::syncItems(const QVariantList &next)
{
    QList<QVariantMap> nextMaps;
    nextMaps.reserve(next.size());
    for (const QVariant &v : next)
        nextMaps.append(v.toMap());

    const int oldCount = int(m_items.size());
    const int newCount = int(nextMaps.size());
    const int common = std::min(oldCount, newCount);

    int firstChanged = -1;
    int lastChanged = -1;
    for (int i = 0; i < common; ++i) {
        if (m_items[i] != nextMaps[i]) {
            m_items[i] = nextMaps[i];
            if (firstChanged < 0)
                firstChanged = i;
            lastChanged = i;
        }
    }
    if (firstChanged >= 0)
        emit dataChanged(index(firstChanged), index(lastChanged));

    if (newCount > oldCount) {
        beginInsertRows(QModelIndex(), oldCount, newCount - 1);
        for (int i = oldCount; i < newCount; ++i)
            m_items.append(nextMaps[i]);
        endInsertRows();
    } else if (newCount < oldCount) {
        beginRemoveRows(QModelIndex(), newCount, oldCount - 1);
        m_items.resize(newCount);
        endRemoveRows();
    }
}

OmniSearchModel::OmniSearchModel(QObject *parent)
    : QObject(parent)
    , m_resultsModel(this)
{
}

bool OmniSearchModel::evaluateMath(const QString &expr, double &outValue)
{
    QString s = expr.trimmed();
    if (s.startsWith(u'='))
        s = s.mid(1).trimmed();
    if (s.size() < 3 || s.size() > 96)
        return false;
    MathParser p(s);
    return p.parse(outValue);
}

void OmniSearchModel::setQuery(const QString &q)
{
    if (q == m_query)
        return;
    m_query = q;
    emit queryChanged();
    rebuildResults();
}

void OmniSearchModel::setAppsCatalog(const QVariantList &apps)
{
    m_apps = apps;
    rebuildResults();
}

void OmniSearchModel::setOpenTasks(const QVariantList &tasks)
{
    m_tasks = tasks;
    if (!m_query.isEmpty())
        rebuildResults();
}

void OmniSearchModel::refreshFileIndex()
{
    if (m_indexing)
        return;
    m_indexing = true;
    QPointer<OmniSearchModel> guard(this);
    QThreadPool::globalInstance()->start([guard] {
        const QString home = QDir::homePath();
        const QStringList roots = {
            home + QStringLiteral("/Downloads"),
            home + QStringLiteral("/Documents"),
            home + QStringLiteral("/Pictures"),
            home + QStringLiteral("/Screenshots"),
            home + QStringLiteral("/Desktop"),
        };
        QList<FileEntry> out;
        out.reserve(256);
        constexpr int kMaxFiles = 400;
        for (const QString &root : roots) {
            if (!QDir(root).exists())
                continue;
            const QString folderLabel = QFileInfo(root).fileName();
            QDirIterator it(root, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
            while (it.hasNext() && out.size() < kMaxFiles) {
                const QString path = it.next();
                const QFileInfo fi(path);
                const QString name = fi.fileName();
                if (name.startsWith(u'.'))
                    continue;
                const QString ext = fi.suffix().toLower();
                const bool img = (ext == QLatin1String("png") || ext == QLatin1String("jpg")
                                  || ext == QLatin1String("jpeg") || ext == QLatin1String("webp"));
                out.append(FileEntry{name, name.toLower(), path, folderLabel, img});
            }
        }
        if (!guard || !QCoreApplication::instance())
            return;
        QMetaObject::invokeMethod(QCoreApplication::instance(), [guard, out = std::move(out)]() mutable {
            if (!guard)
                return;
            guard->m_indexing = false;
            guard->m_fileIndex = std::move(out);
            emit guard->indexChanged();
            if (!guard->m_query.trimmed().isEmpty())
                guard->rebuildResults();
        }, Qt::QueuedConnection);
    });
}

int OmniSearchModel::matchScore(const QString &needle, const QString &haystack)
{
    if (needle.isEmpty())
        return 10;
    const QString h = haystack.toLower();
    if (h == needle)
        return 100;
    if (h.startsWith(needle))
        return 85;
    const qsizetype idx = h.indexOf(needle);
    if (idx >= 0)
        return idx == 0 ? 85 : (65 - std::min<int>(25, int(idx)));
    // Word-initials / subsequence match
    qsizetype p = 0;
    for (const QChar c : needle) {
        p = h.indexOf(c, p);
        if (p < 0)
            return 0;
        ++p;
    }
    return 25;
}

void OmniSearchModel::rebuildResults()
{
    struct Scored {
        int score = 0;
        QVariantMap item;
    };
    QList<Scored> list;
    const QString raw = m_query.trimmed();
    const QString q = raw.toLower();

    // 1. Terminal command runner (`> cmd`)
    if (raw.startsWith(u'>')) {
        const QString cmd = raw.mid(1).trimmed();
        list.append({200, QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("cmd")},
            {QStringLiteral("title"), cmd.isEmpty() ? QStringLiteral("Выполнить в Терминале…") : cmd},
            {QStringLiteral("subtitle"), QStringLiteral("Запустить команду в новой вкладке Терминала")},
            {QStringLiteral("icon"), QStringLiteral("terminal")},
            {QStringLiteral("accent"), QStringLiteral("#B7A7FF")},
            {QStringLiteral("payload"), cmd},
            {QStringLiteral("canSplit"), false},
        }});
    }

    // 2. Instant Math Calculator
    double mathVal = 0.0;
    if (evaluateMath(raw, mathVal)) {
        const QString formatted = (std::fabs(mathVal - std::round(mathVal)) < 1e-9 && std::fabs(mathVal) < 1e12)
                                      ? QString::number(qint64(std::llround(mathVal)))
                                      : QString::number(mathVal, 'g', 10);
        list.append({190, QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("calc")},
            {QStringLiteral("title"), QStringLiteral("= ") + formatted},
            {QStringLiteral("subtitle"), QStringLiteral("Нажмите, чтобы скопировать результат в буфер")},
            {QStringLiteral("icon"), QStringLiteral("calculate")},
            {QStringLiteral("accent"), QStringLiteral("#7DE0B7")},
            {QStringLiteral("payload"), formatted},
            {QStringLiteral("canSplit"), false},
        }});
    }

    // 3. Open tasks (quick switch / jump)
    for (const QVariant &v : std::as_const(m_tasks)) {
        const QVariantMap t = v.toMap();
        const QString title = t.value(QStringLiteral("title")).toString();
        const QString appId = t.value(QStringLiteral("appId")).toString();
        const int s = q.isEmpty() ? 70 : std::max(matchScore(q, title), matchScore(q, appId));
        if (s <= 0)
            continue;
        list.append({s + 30, QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("task")},
            {QStringLiteral("title"), title},
            {QStringLiteral("subtitle"), QStringLiteral("Открытое окно · переключиться")},
            {QStringLiteral("icon"), t.value(QStringLiteral("icon")).toString()},
            {QStringLiteral("accent"), t.value(QStringLiteral("accent")).toString()},
            {QStringLiteral("payload"), t.value(QStringLiteral("id")).toString()},
            {QStringLiteral("canSplit"), t.value(QStringLiteral("canSplit")).toBool()},
        }});
    }

    // 4. Apps catalog (Builtin / Linux / Android / Games)
    for (const QVariant &v : std::as_const(m_apps)) {
        const QVariantMap a = v.toMap();
        const QString title = a.value(QStringLiteral("title")).toString();
        const QString sub = a.value(QStringLiteral("subtitle")).toString();
        const int s = q.isEmpty() ? 40 : std::max(matchScore(q, title), matchScore(q, sub) - 10);
        if (s <= 0)
            continue;
        QVariantMap item = a;
        item.insert(QStringLiteral("kind"), QStringLiteral("app"));
        if (!item.contains(QStringLiteral("canSplit")))
            item.insert(QStringLiteral("canSplit"), true);
        list.append({s + 20, item});
    }

    // 5. System quick actions & settings toggles
    for (const auto &act : kSystemActions) {
        const QString title = QString::fromUtf8(act.title);
        const QString sub = QString::fromUtf8(act.sub);
        const QString kw = QString::fromUtf8(act.keywords);
        const int s = q.isEmpty() ? 15 : std::max({matchScore(q, title), matchScore(q, kw) - 5, matchScore(q, sub) - 15});
        if (s <= 0)
            continue;
        list.append({s + 10, QVariantMap{
            {QStringLiteral("kind"), QStringLiteral("action")},
            {QStringLiteral("title"), title},
            {QStringLiteral("subtitle"), sub},
            {QStringLiteral("icon"), QString::fromUtf8(act.icon)},
            {QStringLiteral("accent"), QString::fromUtf8(act.accent)},
            {QStringLiteral("payload"), QString::fromUtf8(act.id)},
            {QStringLiteral("canSplit"), false},
        }});
    }

    // 6. Indexed local files (only when query >= 2 chars)
    if (q.size() >= 2) {
        int fileMatches = 0;
        for (const FileEntry &fe : std::as_const(m_fileIndex)) {
            const int s = matchScore(q, fe.nameLower);
            if (s <= 0)
                continue;
            list.append({s, QVariantMap{
                {QStringLiteral("kind"), QStringLiteral("file")},
                {QStringLiteral("title"), fe.name},
                {QStringLiteral("subtitle"), fe.folder + QStringLiteral(" · ") + fe.path},
                {QStringLiteral("icon"), fe.isImage ? QStringLiteral("image") : QStringLiteral("description")},
                {QStringLiteral("accent"), QStringLiteral("#9CDBFF")},
                {QStringLiteral("payload"), fe.path},
                {QStringLiteral("canSplit"), false},
            }});
            if (++fileMatches >= 8)
                break;
        }
    }

    std::stable_sort(list.begin(), list.end(), [](const Scored &a, const Scored &b) {
        return a.score > b.score;
    });

    QVariantList out;
    const int limit = q.isEmpty() ? 8 : 14;
    out.reserve(std::min<int>(limit, int(list.size())));
    for (int i = 0; i < list.size() && out.size() < limit; ++i)
        out.append(list[i].item);

    m_results = std::move(out);
    m_resultsModel.syncItems(m_results);
    emit resultsChanged();
}

} // namespace naomi::compositor
