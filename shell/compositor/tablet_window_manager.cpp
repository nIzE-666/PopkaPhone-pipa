#include "tablet_window_manager.h"

#include <QDateTime>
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

#include <algorithm>
#include <chrono>
#include <cmath>

Q_LOGGING_CATEGORY(lcTabletWM, "naomi.tablet.wm")

namespace {
qint64 monotonicNowMs()
{
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    return ms > 0 ? ms : 1;
}
} // namespace

namespace naomi::compositor {

TabletWindowManager::TabletWindowManager(QObject *parent)
    : QObject(parent)
{
    m_dwellTimer.setSingleShot(true);
    m_dwellTimer.setInterval(kRibbonDwellMs);
    connect(&m_dwellTimer, &QTimer::timeout, this, [this] {
        if (!m_dwellCandidateId.isEmpty() && m_dwellCandidateId == m_primaryTaskId)
            promoteRibbonTask(m_dwellCandidateId);
        m_dwellCandidateId.clear();
    });

    m_lifecycleTimer.setInterval(3000);
    connect(&m_lifecycleTimer, &QTimer::timeout, this, [this] {
        if (!m_displayOn)
            return;
        evaluateBackgroundFreeze();
        checkMemoryPressure();
    });
    m_lifecycleTimer.start();

    loadAppPairs();
}

TabletWindowManager::~TabletWindowManager()
{
    m_dwellTimer.stop();
    m_lifecycleTimer.stop();
    if (m_hooks.freezePid) {
        for (auto &t : m_tasks) {
            if (t.pid > 0)
                m_hooks.freezePid(t.pid, false);
            t.frozen = false;
        }
    }
    m_hooks = {};
}

QString TabletWindowManager::appPairsPath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
        + QStringLiteral("/naomi/app_pairs.json");
}

void TabletWindowManager::loadAppPairs()
{
    m_appPairs.clear();
    QFile f(appPairsPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isArray())
        return;
    for (const QJsonValue &v : doc.array()) {
        if (!v.isObject())
            continue;
        const QVariantMap m = v.toObject().toVariantMap();
        if (!m.value(QStringLiteral("primaryAppId")).toString().isEmpty()
            && !m.value(QStringLiteral("secondaryAppId")).toString().isEmpty()) {
            m_appPairs.append(m);
            if (m_appPairs.size() >= 4)
                break;
        }
    }
}

void TabletWindowManager::saveAppPairs() const
{
    const QString path = appPairsPath();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray arr;
    for (const QVariant &v : m_appPairs)
        arr.append(QJsonObject::fromVariantMap(v.toMap()));
    QSaveFile f(path);
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(arr).toJson(QJsonDocument::Compact));
        f.commit();
    }
}

void TabletWindowManager::setLifecycleHooks(LifecycleHooks hooks)
{
    m_hooks = std::move(hooks);
}

void TabletWindowManager::setDisplayOn(bool on)
{
    if (m_displayOn == on)
        return;
    m_displayOn = on;
    if (on) {
        m_lifecycleTimer.start();
        for (auto &t : m_tasks) {
            if (slotOfTask(t.id) != QLatin1String("none"))
                ensureUnfrozen(t);
        }
    } else {
        m_lifecycleTimer.stop();
    }
}

int TabletWindowManager::indexOfTask(const QString &id) const
{
    for (int i = 0; i < m_tasks.size(); ++i) {
        if (m_tasks[i].id == id)
            return i;
    }
    return -1;
}

QString TabletWindowManager::slotOfTask(const QString &id) const
{
    if (id.isEmpty())
        return QStringLiteral("none");
    if (id == m_floatingTaskId)
        return QStringLiteral("floating");
    if (m_stageMode == QLatin1String("split")) {
        if (id == m_primaryTaskId)
            return QStringLiteral("primary");
        if (id == m_secondaryTaskId)
            return QStringLiteral("secondary");
    } else if (m_stageMode == QLatin1String("fullscreen") && id == m_primaryTaskId) {
        return QStringLiteral("full");
    }
    return QStringLiteral("none");
}

bool TabletWindowManager::activeImmersive() const
{
    if (m_stageMode != QLatin1String("fullscreen"))
        return false;
    const int idx = indexOfTask(m_primaryTaskId);
    return idx >= 0 && m_tasks[idx].immersive;
}

qreal TabletWindowManager::availableStageHeight() const
{
    const qreal base = std::max<qreal>(200.0, m_stageH - m_topInset - m_bottomInset);
    if (m_imeMode == QLatin1String("resize") && m_imeInsetHeight > 0.0)
        return std::max<qreal>(180.0, base - m_imeInsetHeight);
    return base;
}

void TabletWindowManager::promoteRibbonTask(const QString &id)
{
    if (id.isEmpty() || indexOfTask(id) < 0)
        return;
    m_ribbonOrder.removeAll(id);
    m_ribbonOrder.prepend(id);
}

void TabletWindowManager::syncActiveWorkspaceState()
{
    auto &ws = m_workspaces[size_t(m_activeWorkspace)];
    if (m_stageMode != QLatin1String("recents"))
        ws.stageMode = m_stageMode;
    ws.primaryTaskId = m_primaryTaskId;
    ws.secondaryTaskId = m_secondaryTaskId;
    ws.splitRatio = m_splitRatio;
    emit workspaceChanged();
}

void TabletWindowManager::scrubTaskFromOtherWorkspaces(const QString &id)
{
    if (id.isEmpty())
        return;
    bool changed = false;
    for (int w = 0; w < kWorkspaceCount; ++w) {
        if (w == m_activeWorkspace)
            continue;
        auto &ws = m_workspaces[size_t(w)];
        if (ws.primaryTaskId == id) {
            ws.primaryTaskId = ws.secondaryTaskId;
            ws.secondaryTaskId.clear();
            if (ws.stageMode != QLatin1String("home"))
                ws.stageMode = ws.primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
            changed = true;
        } else if (ws.secondaryTaskId == id) {
            ws.secondaryTaskId.clear();
            if (ws.stageMode != QLatin1String("home"))
                ws.stageMode = ws.primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
            changed = true;
        }
    }
    if (changed)
        emit workspaceChanged();
}

QVariantList TabletWindowManager::workspaceSummaries() const
{
    QVariantList out;
    out.reserve(kWorkspaceCount);
    for (int i = 0; i < kWorkspaceCount; ++i) {
        const auto &ws = m_workspaces[size_t(i)];
        const bool isHome = (ws.stageMode == QLatin1String("home"));
        const bool hasPrimary = !isHome && !ws.primaryTaskId.isEmpty() && indexOfTask(ws.primaryTaskId) >= 0;
        const bool hasSecondary = !isHome && !ws.secondaryTaskId.isEmpty() && indexOfTask(ws.secondaryTaskId) >= 0;
        const int count = (hasPrimary ? 1 : 0) + (hasSecondary ? 1 : 0);
        QString label;
        if (hasPrimary) {
            const int pIdx = indexOfTask(ws.primaryTaskId);
            if (pIdx >= 0)
                label = m_tasks[pIdx].title;
            if (hasSecondary) {
                const int sIdx = indexOfTask(ws.secondaryTaskId);
                if (sIdx >= 0)
                    label += QStringLiteral(" + ") + m_tasks[sIdx].title;
            }
        }
        out.append(QVariantMap{
            {QStringLiteral("index"), i},
            {QStringLiteral("active"), i == m_activeWorkspace},
            {QStringLiteral("occupied"), count > 0},
            {QStringLiteral("windowCount"), count},
            {QStringLiteral("split"), hasPrimary && hasSecondary && ws.stageMode == QLatin1String("split")},
            {QStringLiteral("label"), label},
        });
    }
    return out;
}

QVariantList TabletWindowManager::tasks() const
{
    QList<int> order;
    order.reserve(m_tasks.size());
    for (int i = 0; i < m_tasks.size(); ++i)
        order.append(i);
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return m_tasks[a].mruOrder > m_tasks[b].mruOrder;
    });

    QVariantList out;
    out.reserve(order.size());
    for (int idx : order) {
        const Task &t = m_tasks[idx];
        const QString slot = slotOfTask(t.id);
        const bool canSplit = t.supportsSplit
                              && ((m_stageW >= m_stageH)
                                      ? (qreal(t.minWidth) <= m_stageW * 0.7)
                                      : (qreal(t.minHeight) <= availableStageHeight() * 0.7));
        out.append(QVariantMap{
            {QStringLiteral("id"), t.id},
            {QStringLiteral("appId"), t.appId},
            {QStringLiteral("title"), t.title},
            {QStringLiteral("kind"), t.kind},
            {QStringLiteral("icon"), t.icon},
            {QStringLiteral("accent"), t.accent},
            {QStringLiteral("pid"), t.pid},
            {QStringLiteral("slot"), slot},
            {QStringLiteral("active"), t.id == m_activeTaskId && slot != QLatin1String("none")},
            {QStringLiteral("minimized"), t.minimized},
            {QStringLiteral("frozen"), t.frozen},
            {QStringLiteral("pinned"), t.pinned},
            {QStringLiteral("keepAwake"), t.keepAwake},
            {QStringLiteral("immersive"), t.immersive},
            {QStringLiteral("unresponsive"), t.unresponsive},
            {QStringLiteral("canSplit"), canSplit},
            {QStringLiteral("supportsSplit"), t.supportsSplit},
            {QStringLiteral("supportsPip"), t.supportsPip},
            {QStringLiteral("minWidth"), t.minWidth},
            {QStringLiteral("minHeight"), t.minHeight},
        });
    }
    return out;
}

void TabletWindowManager::ensureUnfrozen(Task &t)
{
    t.backgroundSinceMs = 0;
    if (t.pid <= 0)
        return;
    const bool frozenNow = t.frozen || (m_hooks.isPidFrozen && m_hooks.isPidFrozen(t.pid));
    if (frozenNow && m_hooks.freezePid) {
        m_hooks.freezePid(t.pid, false);
        t.frozen = false;
        qCInfo(lcTabletWM, "unfroze task %s (pid %lld)", qPrintable(t.id), qlonglong(t.pid));
    } else {
        t.frozen = false;
    }
}

void TabletWindowManager::updateOomPriorities()
{
    if (!m_hooks.setOomScoreAdj)
        return;
    QHash<qint64, int> bestScoreByPid;
    for (const auto &t : std::as_const(m_tasks)) {
        if (t.pid <= 0)
            continue;
        const QString slot = slotOfTask(t.id);
        int score = 500;
        if (t.id == m_activeTaskId && slot != QLatin1String("none"))
            score = 100; // Active foreground
        else if (t.pinned)
            score = 150; // User pinned-in-RAM
        else if (slot != QLatin1String("none"))
            score = 200; // Visible in Split / Floating
        else if (t.keepAwake || (m_hooks.hasActiveAudio && m_hooks.hasActiveAudio(t.pid)))
            score = 350; // Background audio / whitelisted
        else if (t.frozen)
            score = 700; // Frozen background candidate
        auto it = bestScoreByPid.find(t.pid);
        if (it == bestScoreByPid.end() || score < it.value())
            bestScoreByPid.insert(t.pid, score);
    }
    for (auto it = bestScoreByPid.cbegin(); it != bestScoreByPid.cend(); ++it)
        m_hooks.setOomScoreAdj(it.key(), it.value());
}

void TabletWindowManager::registerTask(const QString &id, const QString &appId, const QString &title,
                                       const QString &kind, const QString &icon, const QString &accent,
                                       qint64 pid, int minWidth, int minHeight)
{
    if (id.isEmpty())
        return;
    const int existing = indexOfTask(id);
    if (existing >= 0) {
        Task &t = m_tasks[existing];
        if (!title.isEmpty())
            t.title = title;
        if (pid > 0)
            t.pid = pid;
        if (!icon.isEmpty())
            t.icon = icon;
        t.mruOrder = ++m_mruSeq;
        promoteRibbonTask(id);
        emit tasksChanged();
        return;
    }

    Task t;
    t.id = id;
    t.appId = appId;
    t.title = title.isEmpty() ? id : title;
    t.kind = kind;
    t.icon = icon;
    t.accent = accent;
    t.pid = pid;
    t.mruOrder = ++m_mruSeq;
    t.minWidth = std::max(240, minWidth);
    t.minHeight = std::max(200, minHeight);
    t.keepAwake = (kind == QLatin1String("builtin") || kind == QLatin1String("term")
                   || kind == QLatin1String("popkalink"));
    m_tasks.append(t);
    promoteRibbonTask(id);
    emit tasksChanged();
}

void TabletWindowManager::updateTaskTitle(const QString &id, const QString &title)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || title.isEmpty() || m_tasks[idx].title == title)
        return;
    m_tasks[idx].title = title;
    emit tasksChanged();
    emit workspaceChanged();
}

void TabletWindowManager::updateTaskPid(const QString &id, qint64 pid)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || m_tasks[idx].pid == pid)
        return;
    m_tasks[idx].pid = pid;
    emit tasksChanged();
}

void TabletWindowManager::setTaskImmersive(const QString &id, bool immersive)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || m_tasks[idx].immersive == immersive)
        return;
    m_tasks[idx].immersive = immersive;
    emit tasksChanged();
    emit stageChanged();
}

void TabletWindowManager::setTaskKeepAwake(const QString &id, bool keepAwake)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || m_tasks[idx].keepAwake == keepAwake)
        return;
    m_tasks[idx].keepAwake = keepAwake;
    if (keepAwake)
        ensureUnfrozen(m_tasks[idx]);
    emit tasksChanged();
}

void TabletWindowManager::setPendingGoHome(bool pending)
{
    if (m_pendingGoHome == pending)
        return;
    m_pendingGoHome = pending;
    emit pendingGoHomeChanged();
}

void TabletWindowManager::incrementConfigureCount()
{
    ++m_waylandConfigureCount;
    emit waylandConfigureCountChanged();
}

QList<qint64> TabletWindowManager::frozenPids() const
{
    QList<qint64> pids;
    for (const auto &t : m_tasks) {
        if (t.frozen && t.pid > 0 && !pids.contains(t.pid))
            pids.append(t.pid);
    }
    return pids;
}

QString TabletWindowManager::allocateTaskId(const QString &kind, const QString &key)
{
    const QString normKind = kind.trimmed().toLower();
    const QString prefix = normKind.isEmpty() ? QStringLiteral("xdg") : normKind;
    const QString cleanKey = key.trimmed().isEmpty() ? QStringLiteral("app") : key.trimmed();

    if (prefix == QLatin1String("android")) {
        QString id;
        do {
            id = QStringLiteral("android:%1#%2").arg(cleanKey).arg(++m_taskIdSeq);
        } while (hasTask(id) || m_allocatedTaskIds.contains(id));
        m_allocatedTaskIds.insert(id);
        return id;
    }

    QString id = prefix + QLatin1Char(':') + cleanKey;
    if (hasTask(id) || m_allocatedTaskIds.contains(id)) {
        do {
            id = QStringLiteral("%1:%2#%3").arg(prefix, cleanKey).arg(++m_taskIdSeq);
        } while (hasTask(id) || m_allocatedTaskIds.contains(id));
    }
    m_allocatedTaskIds.insert(id);
    return id;
}

void TabletWindowManager::pruneExpiredLaunches(qint64 nowMs)
{
    for (int i = m_pendingLaunches.size() - 1; i >= 0; --i) {
        if ((nowMs - m_pendingLaunches[i].createdMs) >= m_pendingLaunchTtlMs)
            m_pendingLaunches.removeAt(i);
    }
}

QString TabletWindowManager::registerPendingLaunch(const QString &appId, const QString &targetSlot)
{
    const QString normApp = appId.trimmed().toLower();
    if (normApp.isEmpty())
        return {};
    const qint64 nowMs = monotonicNowMs();
    pruneExpiredLaunches(nowMs);
    const QString token = QStringLiteral("launch_%1").arg(++m_launchTokenSeq);
    const QString normSlot = targetSlot.trimmed().isEmpty() ? QStringLiteral("fullscreen") : targetSlot.trimmed().toLower();
    m_pendingLaunches.append(PendingLaunch{token, normApp, normSlot, nowMs});
    return token;
}

QString TabletWindowManager::consumePendingLaunchSlot(const QString &appId, qint64 pid)
{
    Q_UNUSED(pid);
    const QString normApp = appId.trimmed().toLower();
    if (normApp.isEmpty())
        return {};
    const qint64 nowMs = monotonicNowMs();
    pruneExpiredLaunches(nowMs);

    auto normalizeAlias = [](const QString &s) -> QString {
        QString out = s;
        if (out.startsWith(QLatin1String("linux-")))
            out = out.mid(6);
        else if (out.startsWith(QLatin1String("android:")))
            out = out.mid(8);
        else if (out.startsWith(QLatin1String("xdg:")))
            out = out.mid(4);
        const int hash = out.indexOf(u'#');
        if (hash >= 0)
            out = out.left(hash);
        return out;
    };

    // 1. Exact appId match (newest non-expired entry wins).
    for (int i = m_pendingLaunches.size() - 1; i >= 0; --i) {
        if (m_pendingLaunches[i].appIdLower == normApp) {
            const QString slot = m_pendingLaunches[i].targetSlot;
            m_pendingLaunches.removeAt(i);
            return slot;
        }
    }

    // 2. Normalized alias match (e.g. "linux-foo" <-> "foo", "android:com.x#1" <-> "com.x").
    const QString alias = normalizeAlias(normApp);
    if (!alias.isEmpty()) {
        for (int i = m_pendingLaunches.size() - 1; i >= 0; --i) {
            if (normalizeAlias(m_pendingLaunches[i].appIdLower) == alias) {
                const QString slot = m_pendingLaunches[i].targetSlot;
                m_pendingLaunches.removeAt(i);
                return slot;
            }
        }
    }
    return {};
}

void TabletWindowManager::setTaskPinned(const QString &id, bool pinned)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || m_tasks[idx].pinned == pinned)
        return;
    m_tasks[idx].pinned = pinned;
    if (pinned)
        ensureUnfrozen(m_tasks[idx]);
    updateOomPriorities();
    emit tasksChanged();
}

void TabletWindowManager::setTaskUnresponsive(const QString &taskId, bool flag)
{
    const int idx = indexOfTask(taskId);
    if (idx < 0 || m_tasks[idx].unresponsive == flag)
        return;
    m_tasks[idx].unresponsive = flag;
    emit tasksChanged();
}

void TabletWindowManager::setTaskPreferredFloatSize(const QString &id, int width, int height)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;
    m_tasks[idx].prefFloatW = std::clamp(width, 300, 960);
    m_tasks[idx].prefFloatH = std::clamp(height, 240, 820);
}

void TabletWindowManager::updateTaskProfile(const QString &id, const QString &appId, const QString &icon,
                                            const QString &accent, bool keepAwake, bool supportsSplit,
                                            bool supportsPip, int floatW, int floatH)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;
    Task &t = m_tasks[idx];
    bool dirty = false;
    if (!appId.isEmpty() && t.appId != appId) {
        t.appId = appId;
        dirty = true;
    }
    if (!icon.isEmpty() && t.icon != icon) {
        t.icon = icon;
        dirty = true;
    }
    if (!accent.isEmpty() && t.accent != accent) {
        t.accent = accent;
        dirty = true;
    }
    if (t.keepAwake != keepAwake) {
        t.keepAwake = keepAwake;
        if (keepAwake)
            ensureUnfrozen(t);
        dirty = true;
    }
    if (t.supportsSplit != supportsSplit) {
        t.supportsSplit = supportsSplit;
        dirty = true;
    }
    if (t.supportsPip != supportsPip) {
        t.supportsPip = supportsPip;
        dirty = true;
    }
    if (floatW > 0 && floatH > 0) {
        t.prefFloatW = std::clamp(floatW, 300, 960);
        t.prefFloatH = std::clamp(floatH, 240, 820);
    }
    if (dirty) {
        emit tasksChanged();
        emit stageChanged();
    }
}

void TabletWindowManager::unregisterTask(const QString &id)
{
    m_allocatedTaskIds.remove(id);
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    // Mandatory unfreeze before cleanup; preserve metadata to restore parent/sibling window (e.g. Telegram Media Viewer).
    ensureUnfrozen(m_tasks[idx]);
    const Task removed = m_tasks[idx];
    m_tasks.removeAt(idx);
    m_ribbonOrder.removeAll(id);

    // Clean any workspace references to this task (preserving explicit "home" workspaces).
    for (int w = 0; w < kWorkspaceCount; ++w) {
        if (w == m_activeWorkspace)
            continue;
        auto &ws = m_workspaces[size_t(w)];
        if (ws.primaryTaskId == id) {
            ws.primaryTaskId = ws.secondaryTaskId;
            ws.secondaryTaskId.clear();
            if (ws.stageMode != QLatin1String("home"))
                ws.stageMode = ws.primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
        } else if (ws.secondaryTaskId == id) {
            ws.secondaryTaskId.clear();
            if (ws.stageMode != QLatin1String("home"))
                ws.stageMode = ws.primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
        }
    }

    if (m_floatingTaskId == id) {
        m_floatingTaskId.clear();
        m_floatingDockedEdge = 0;
        m_floatingMode = QStringLiteral("freeform");
        m_floatingAspect = 0.0;
        emit floatingChanged();
    }

    const bool wasSplit = (m_stageMode == QLatin1String("split"))
                          || (m_stageMode == QLatin1String("recents") && m_prevStageMode == QLatin1String("split"));
    if (wasSplit) {
        if (m_primaryTaskId == id) {
            m_primaryTaskId = m_secondaryTaskId;
            m_secondaryTaskId.clear();
            const QString nextMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
            if (m_stageMode == QLatin1String("recents"))
                m_prevStageMode = nextMode;
            else
                m_stageMode = nextMode;
        } else if (m_secondaryTaskId == id) {
            m_secondaryTaskId.clear();
            const QString nextMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
            if (m_stageMode == QLatin1String("recents"))
                m_prevStageMode = nextMode;
            else
                m_stageMode = nextMode;
        }
    } else if (m_secondaryTaskId == id) {
        m_secondaryTaskId.clear();
    } else if (m_primaryTaskId == id) {
        m_primaryTaskId.clear();
        int bestIdx = -1;
        bool restoredSplit = false;

        // 1. Возврат к родительскому окну того же приложения (например, закрыли просмотр фото в Telegram
        //    или диалоговое окно — возвращаем основное окно приложения, а не выкидываем на рабочий стол!).
        if (!removed.returnTaskId.isEmpty()) {
            const int retIdx = indexOfTask(removed.returnTaskId);
            if (retIdx >= 0 && m_tasks[retIdx].id != m_floatingTaskId) {
                bestIdx = retIdx;
                if (!removed.returnSplitSecondaryId.isEmpty()
                    && removed.returnSplitSecondaryId != removed.returnTaskId) {
                    const int secIdx = indexOfTask(removed.returnSplitSecondaryId);
                    if (secIdx >= 0 && m_tasks[secIdx].id != m_floatingTaskId
                        && canFitSplit(m_tasks[retIdx], m_tasks[secIdx])) {
                        m_tasks[retIdx].minimized = false;
                        m_tasks[secIdx].minimized = false;
                        ensureUnfrozen(m_tasks[retIdx]);
                        ensureUnfrozen(m_tasks[secIdx]);
                        m_primaryTaskId = m_tasks[retIdx].id;
                        m_secondaryTaskId = m_tasks[secIdx].id;
                        if (m_stageMode == QLatin1String("recents"))
                            m_prevStageMode = QStringLiteral("split");
                        else
                            m_stageMode = QStringLiteral("split");
                        restoredSplit = true;
                    }
                }
            }
        }

        // 2. Если явного returnTaskId нет — ищем любое живое окно того же процесса / appId (даже если оно было свёрнуто
        //    при открытии дочернего xdg_toplevel).
        if (!restoredSplit && bestIdx < 0) {
            for (int i = 0; i < m_tasks.size(); ++i) {
                if (m_tasks[i].id == m_floatingTaskId)
                    continue;
                const bool samePid = (removed.pid > 0 && m_tasks[i].pid == removed.pid);
                const bool sameApp = (!removed.appId.isEmpty() && m_tasks[i].appId == removed.appId);
                if (samePid || sameApp) {
                    if (bestIdx < 0 || m_tasks[i].mruOrder > m_tasks[bestIdx].mruOrder)
                        bestIdx = i;
                }
            }
        }

        // 3. Обычный фолбэк: другое не свёрнутое окно сцены.
        if (!restoredSplit && bestIdx < 0) {
            for (int i = 0; i < m_tasks.size(); ++i) {
                if (!m_tasks[i].minimized && m_tasks[i].id != m_floatingTaskId) {
                    if (bestIdx < 0 || m_tasks[i].mruOrder > m_tasks[bestIdx].mruOrder)
                        bestIdx = i;
                }
            }
        }

        if (!restoredSplit) {
            if (bestIdx >= 0) {
                m_tasks[bestIdx].minimized = false;
                m_primaryTaskId = m_tasks[bestIdx].id;
                ensureUnfrozen(m_tasks[bestIdx]);
                if (m_stageMode == QLatin1String("recents"))
                    m_prevStageMode = QStringLiteral("fullscreen");
                else
                    m_stageMode = QStringLiteral("fullscreen");
            } else if (m_stageMode == QLatin1String("recents")) {
                m_prevStageMode = QStringLiteral("home");
                if (m_tasks.isEmpty())
                    m_stageMode = QStringLiteral("home");
            } else {
                m_stageMode = QStringLiteral("home");
            }
        }
    }

    if (m_activeTaskId == id)
        m_activeTaskId = !m_primaryTaskId.isEmpty() ? m_primaryTaskId : m_floatingTaskId;

    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::activateTask(const QString &id, bool fromQuickSwitch)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    // F0593: cancel any deferred go-home settle transition when a task is activated.
    setPendingGoHome(false);

    Task &t = m_tasks[idx];
    // Mandatory synchronous unfreeze BEFORE activating/sending events!
    ensureUnfrozen(t);
    t.minimized = false;
    t.mruOrder = ++m_mruSeq;

    if (fromQuickSwitch) {
        // Defer ribbon reordering until the user dwells >= 2 s so rapid swipes traverse cleanly without A<->B ping-pong.
        m_dwellCandidateId = id;
        m_dwellTimer.start();
    } else {
        m_dwellTimer.stop();
        m_dwellCandidateId.clear();
        promoteRibbonTask(id);
    }

    if (id == m_floatingTaskId) {
        m_floatingDockedEdge = 0;
        m_activeTaskId = id;
        if (m_stageMode == QLatin1String("recents"))
            m_stageMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home")
                          : (m_secondaryTaskId.isEmpty() ? QStringLiteral("fullscreen") : QStringLiteral("split"));
        updateOomPriorities();
        syncActiveWorkspaceState();
        emit floatingChanged();
        emit stageChanged();
        emit tasksChanged();
        return;
    }

    if (m_stageMode == QLatin1String("split") && (id == m_primaryTaskId || id == m_secondaryTaskId)) {
        m_activeTaskId = id;
        updateOomPriorities();
        syncActiveWorkspaceState();
        emit stageChanged();
        emit tasksChanged();
        return;
    }

    // Если открылось дочернее/второе окно уже видимого приложения (напр., просмотрщик фото в Telegram),
    // запоминаем родительское окно (и пару Split-Screen), чтобы при закрытии вернуть пользователя назад.
    auto isSameApp = [&](const QString &otherId) -> bool {
        if (otherId.isEmpty() || otherId == id)
            return false;
        const int oidx = indexOfTask(otherId);
        if (oidx < 0)
            return false;
        const Task &o = m_tasks[oidx];
        return (t.pid > 0 && o.pid == t.pid) || (!t.appId.isEmpty() && o.appId == t.appId);
    };
    if (m_stageMode == QLatin1String("fullscreen") && isSameApp(m_primaryTaskId)) {
        t.returnTaskId = m_primaryTaskId;
        t.returnSplitSecondaryId.clear();
    } else if (m_stageMode == QLatin1String("split")
               && (isSameApp(m_primaryTaskId) || isSameApp(m_secondaryTaskId))) {
        t.returnTaskId = m_primaryTaskId;
        t.returnSplitSecondaryId = m_secondaryTaskId;
    }

    const qint64 nowMs = monotonicNowMs();
    for (auto &other : m_tasks) {
        if (other.id != id && other.id != m_floatingTaskId) {
            if (!other.minimized) {
                other.minimized = true;
                const bool sibling = (t.pid > 0 && other.pid == t.pid);
                if (!sibling)
                    other.backgroundSinceMs = nowMs;
            }
        }
    }

    scrubTaskFromOtherWorkspaces(id);
    m_primaryTaskId = id;
    m_secondaryTaskId.clear();
    m_activeTaskId = id;
    m_stageMode = QStringLiteral("fullscreen");

    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::showHome()
{
    m_dwellTimer.stop();
    m_dwellCandidateId.clear();
    const qint64 nowMs = monotonicNowMs();
    for (auto &t : m_tasks) {
        if (t.id != m_floatingTaskId) {
            t.minimized = true;
            if (t.backgroundSinceMs == 0)
                t.backgroundSinceMs = nowMs;
        }
    }
    m_primaryTaskId.clear();
    m_secondaryTaskId.clear();
    m_stageMode = QStringLiteral("home");
    m_activeTaskId = m_floatingTaskId;
    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::openRecents()
{
    if (m_stageMode == QLatin1String("recents"))
        return;
    m_prevStageMode = m_stageMode;
    m_stageMode = QStringLiteral("recents");
    emit stageChanged();
}

void TabletWindowManager::closeRecents()
{
    if (m_stageMode != QLatin1String("recents"))
        return;
    if (m_prevStageMode == QLatin1String("split") && !m_primaryTaskId.isEmpty() && !m_secondaryTaskId.isEmpty())
        m_stageMode = QStringLiteral("split");
    else if (m_prevStageMode == QLatin1String("fullscreen") && !m_primaryTaskId.isEmpty())
        m_stageMode = QStringLiteral("fullscreen");
    else
        m_stageMode = QStringLiteral("home");
    if (m_stageMode == QLatin1String("fullscreen") || m_stageMode == QLatin1String("split")) {
        if (const int pIdx = indexOfTask(m_primaryTaskId); pIdx >= 0)
            ensureUnfrozen(m_tasks[pIdx]);
        if (m_stageMode == QLatin1String("split")) {
            if (const int sIdx = indexOfTask(m_secondaryTaskId); sIdx >= 0)
                ensureUnfrozen(m_tasks[sIdx]);
        }
    }
    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

bool TabletWindowManager::canFitSplit(const Task &a, const Task &b) const
{
    if (!a.supportsSplit || !b.supportsSplit)
        return false;
    constexpr qreal kDividerDp = 12.0;
    const bool landscape = (m_stageW >= m_stageH);
    if (landscape) {
        const qreal usableW = m_stageW - kDividerDp;
        return qreal(a.minWidth + b.minWidth) <= usableW + 40.0;
    }
    const qreal usableH = availableStageHeight() - kDividerDp;
    return qreal(a.minHeight + b.minHeight) <= usableH + 40.0;
}

bool TabletWindowManager::assignSplit(const QString &id, const QString &side)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || !m_tasks[idx].supportsSplit)
        return false;

    scrubTaskFromOtherWorkspaces(id);
    ensureUnfrozen(m_tasks[idx]);
    m_tasks[idx].minimized = false;
    m_tasks[idx].mruOrder = ++m_mruSeq;
    promoteRibbonTask(id);

    if (m_floatingTaskId == id) {
        m_floatingTaskId.clear();
        m_floatingDockedEdge = 0;
        m_floatingMode = QStringLiteral("freeform");
        m_floatingAspect = 0.0;
        emit floatingChanged();
    }

    const bool toSecondary = (side == QLatin1String("secondary") || side == QLatin1String("right")
                              || side == QLatin1String("bottom"));

    QString otherId = toSecondary ? m_primaryTaskId : m_secondaryTaskId;
    if (otherId.isEmpty() || otherId == id) {
        int bestOther = -1;
        for (int i = 0; i < m_tasks.size(); ++i) {
            if (m_tasks[i].id != id && m_tasks[i].id != m_floatingTaskId) {
                if (bestOther < 0 || m_tasks[i].mruOrder > m_tasks[bestOther].mruOrder)
                    bestOther = i;
            }
        }
        otherId = bestOther >= 0 ? m_tasks[bestOther].id : QString();
    }

    if (otherId.isEmpty()) {
        activateTask(id);
        return false;
    }

    const int otherIdx = indexOfTask(otherId);
    if (otherIdx < 0 || !canFitSplit(m_tasks[idx], m_tasks[otherIdx])) {
        activateTask(id);
        return false;
    }

    ensureUnfrozen(m_tasks[otherIdx]);
    m_tasks[otherIdx].minimized = false;

    if (toSecondary) {
        m_primaryTaskId = otherId;
        m_secondaryTaskId = id;
    } else {
        m_primaryTaskId = id;
        m_secondaryTaskId = otherId;
    }

    m_activeTaskId = id;
    m_splitRatio = 0.5;
    m_stageMode = QStringLiteral("split");

    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
    return true;
}

bool TabletWindowManager::dropAppToZone(const QString &id, const QString &zone)
{
    if (zone == QLatin1String("left") || zone == QLatin1String("top") || zone == QLatin1String("primary"))
        return assignSplit(id, QStringLiteral("primary"));
    if (zone == QLatin1String("right") || zone == QLatin1String("bottom") || zone == QLatin1String("secondary"))
        return assignSplit(id, QStringLiteral("secondary"));
    if (zone == QLatin1String("float") || zone == QLatin1String("floating") || zone == QLatin1String("pip")) {
        openFloating(id, zone == QLatin1String("pip") ? QStringLiteral("pip") : QStringLiteral("freeform"));
        return true;
    }
    if (m_stageMode == QLatin1String("split") && (id == m_primaryTaskId || id == m_secondaryTaskId)) {
        exitSplit(id == m_secondaryTaskId ? QStringLiteral("secondary") : QStringLiteral("primary"));
        return true;
    }
    activateTask(id);
    return true;
}

void TabletWindowManager::swapSplit()
{
    if (m_stageMode != QLatin1String("split") || m_primaryTaskId.isEmpty() || m_secondaryTaskId.isEmpty())
        return;
    std::swap(m_primaryTaskId, m_secondaryTaskId);
    m_splitRatio = 1.0 - m_splitRatio;
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::exitSplit(const QString &keepSide)
{
    if (m_stageMode != QLatin1String("split"))
        return;
    const QString keepId = (keepSide == QLatin1String("secondary") && !m_secondaryTaskId.isEmpty())
                               ? m_secondaryTaskId
                               : m_primaryTaskId;
    if (!keepId.isEmpty()) {
        // Clear split state before calling activateTask() so it does not hit the split-mode
        // early return or misclassify the surviving pane as a child window of the old split.
        m_primaryTaskId.clear();
        m_secondaryTaskId.clear();
        m_stageMode = QStringLiteral("home");
        activateTask(keepId);
    } else {
        showHome();
    }
}

void TabletWindowManager::setSplitRatio(qreal ratio)
{
    const qreal clamped = std::clamp<qreal>(ratio, 0.28, 0.72);
    if (std::fabs(clamped - m_splitRatio) < 0.001)
        return;
    m_splitRatio = clamped;
    syncActiveWorkspaceState();
    emit stageChanged();
}

void TabletWindowManager::setSplitRatioPreset(qreal ratio)
{
    setSplitRatio(ratio);
}

qreal TabletWindowManager::snapSplitRatio(qreal rawRatio)
{
    if (rawRatio < 0.16) {
        exitSplit(QStringLiteral("secondary"));
        return 0.5;
    }
    if (rawRatio > 0.84) {
        exitSplit(QStringLiteral("primary"));
        return 0.5;
    }
    // Snap cleanly to 35/65, 50/50, or 65/35 presets (Priliv 2.0 Smart Split spec).
    qreal snapped = 0.50;
    if (rawRatio < 0.425)
        snapped = 0.35;
    else if (rawRatio > 0.575)
        snapped = 0.65;
    setSplitRatio(snapped);
    return m_splitRatio;
}

bool TabletWindowManager::saveCurrentAppPair()
{
    if (m_stageMode != QLatin1String("split") || m_primaryTaskId.isEmpty() || m_secondaryTaskId.isEmpty())
        return false;
    const int pIdx = indexOfTask(m_primaryTaskId);
    const int sIdx = indexOfTask(m_secondaryTaskId);
    if (pIdx < 0 || sIdx < 0)
        return false;

    const Task &p = m_tasks[pIdx];
    const Task &s = m_tasks[sIdx];
    const QString pairId = p.appId + QStringLiteral("+") + s.appId;

    // Replace existing identical pair if present.
    for (int i = 0; i < m_appPairs.size(); ++i) {
        if (m_appPairs[i].toMap().value(QStringLiteral("id")).toString() == pairId) {
            m_appPairs.removeAt(i);
            break;
        }
    }
    const QVariantMap entry{
        {QStringLiteral("id"), pairId},
        {QStringLiteral("primaryAppId"), p.appId},
        {QStringLiteral("secondaryAppId"), s.appId},
        {QStringLiteral("primaryTitle"), p.title},
        {QStringLiteral("secondaryTitle"), s.title},
        {QStringLiteral("primaryIcon"), p.icon},
        {QStringLiteral("secondaryIcon"), s.icon},
        {QStringLiteral("primaryAccent"), p.accent},
        {QStringLiteral("secondaryAccent"), s.accent},
        {QStringLiteral("ratio"), m_splitRatio},
    };
    m_appPairs.prepend(entry);
    while (m_appPairs.size() > 4)
        m_appPairs.removeLast();
    saveAppPairs();
    emit appPairsChanged();
    return true;
}

void TabletWindowManager::removeAppPair(const QString &pairId)
{
    for (int i = 0; i < m_appPairs.size(); ++i) {
        if (m_appPairs[i].toMap().value(QStringLiteral("id")).toString() == pairId) {
            m_appPairs.removeAt(i);
            saveAppPairs();
            emit appPairsChanged();
            return;
        }
    }
}

void TabletWindowManager::openFloating(const QString &id, const QString &mode, qreal aspect)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    ensureUnfrozen(m_tasks[idx]);
    m_tasks[idx].minimized = false;
    m_tasks[idx].mruOrder = ++m_mruSeq;

    if (!m_floatingTaskId.isEmpty() && m_floatingTaskId != id) {
        if (const int prevFloatIdx = indexOfTask(m_floatingTaskId); prevFloatIdx >= 0) {
            m_tasks[prevFloatIdx].minimized = true;
            m_tasks[prevFloatIdx].backgroundSinceMs = monotonicNowMs();
        }
    }

    // Resolve Recents back to its underlying stage mode first so floating a primary or
    // secondary split task updates split slots cleanly without leaving duplicates or dangling IDs.
    if (m_stageMode == QLatin1String("recents")) {
        if (m_prevStageMode == QLatin1String("split") && !m_primaryTaskId.isEmpty() && !m_secondaryTaskId.isEmpty())
            m_stageMode = QStringLiteral("split");
        else if (m_prevStageMode == QLatin1String("fullscreen") && !m_primaryTaskId.isEmpty())
            m_stageMode = QStringLiteral("fullscreen");
        else
            m_stageMode = QStringLiteral("home");
    }

    if (m_stageMode == QLatin1String("split")) {
        if (m_primaryTaskId == id) {
            m_primaryTaskId = m_secondaryTaskId;
            m_secondaryTaskId.clear();
            m_stageMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
        } else if (m_secondaryTaskId == id) {
            m_secondaryTaskId.clear();
            m_stageMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home") : QStringLiteral("fullscreen");
        }
    } else if (m_primaryTaskId == id) {
        m_primaryTaskId.clear();
        m_secondaryTaskId.clear();
        m_stageMode = QStringLiteral("home");
    }

    if (m_stageMode == QLatin1String("fullscreen") || m_stageMode == QLatin1String("split")) {
        if (const int pIdx = indexOfTask(m_primaryTaskId); pIdx >= 0)
            ensureUnfrozen(m_tasks[pIdx]);
        if (m_stageMode == QLatin1String("split")) {
            if (const int sIdx = indexOfTask(m_secondaryTaskId); sIdx >= 0)
                ensureUnfrozen(m_tasks[sIdx]);
        }
    }

    scrubTaskFromOtherWorkspaces(id);
    const Task &t = m_tasks[idx];
    const bool wantsPip = (mode == QLatin1String("pip")
                           || t.kind == QLatin1String("popkalink")
                           || t.appId == QLatin1String("streamtube"));
    const bool isPip = wantsPip && (t.supportsPip || t.kind == QLatin1String("popkalink")
                                    || t.appId == QLatin1String("streamtube") || mode == QLatin1String("pip"));
    m_floatingTaskId = id;
    m_floatingDockedEdge = 0;
    m_floatingMode = isPip ? QStringLiteral("pip") : QStringLiteral("freeform");
    m_floatingAspect = isPip ? (aspect > 0.5 ? aspect : (t.kind == QLatin1String("popkalink") ? 16.0 / 10.0 : 16.0 / 9.0))
                             : 0.0;

    qreal fw = isPip ? std::min<qreal>(520.0, m_stageW * 0.38)
                     : std::min<qreal>(qreal(t.prefFloatW), m_stageW * 0.48);
    qreal fh = isPip ? std::round(fw / m_floatingAspect)
                     : std::min<qreal>(qreal(t.prefFloatH), availableStageHeight() * 0.74);
    m_userFloatingRect = QRectF(m_stageW - fw - 24.0, m_topInset + 20.0, fw, fh);
    clampFloatingRect();

    m_activeTaskId = id;
    updateOomPriorities();
    syncActiveWorkspaceState();
    emit floatingChanged();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::setFloatingMode(const QString &mode, qreal aspect)
{
    if (m_floatingTaskId.isEmpty())
        return;
    const QString next = (mode == QLatin1String("pip")) ? QStringLiteral("pip") : QStringLiteral("freeform");
    m_floatingMode = next;
    m_floatingAspect = (next == QLatin1String("pip")) ? (aspect > 0.5 ? aspect : 16.0 / 9.0) : 0.0;
    if (m_floatingAspect > 0.5) {
        const qreal fw = std::clamp<qreal>(m_userFloatingRect.width(), 280.0, 640.0);
        m_userFloatingRect.setSize(QSizeF(fw, std::round(fw / m_floatingAspect)));
    }
    clampFloatingRect();
    emit floatingChanged();
}

void TabletWindowManager::closeFloating()
{
    if (m_floatingTaskId.isEmpty())
        return;
    const QString oldId = m_floatingTaskId;
    const int idx = indexOfTask(oldId);
    if (idx >= 0) {
        m_tasks[idx].minimized = true;
        m_tasks[idx].backgroundSinceMs = monotonicNowMs();
    }
    m_floatingTaskId.clear();
    m_floatingDockedEdge = 0;
    m_floatingMode = QStringLiteral("freeform");
    m_floatingAspect = 0.0;
    if (m_activeTaskId == oldId || m_activeTaskId.isEmpty() || !hasTask(m_activeTaskId)) {
        m_activeTaskId = (m_stageMode == QLatin1String("fullscreen") || m_stageMode == QLatin1String("split"))
                             ? m_primaryTaskId
                             : QString();
    }
    updateOomPriorities();
    emit floatingChanged();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::promoteFloatingToFullscreen()
{
    if (m_floatingTaskId.isEmpty())
        return;
    const QString id = m_floatingTaskId;
    m_floatingTaskId.clear();
    m_floatingDockedEdge = 0;
    m_floatingMode = QStringLiteral("freeform");
    m_floatingAspect = 0.0;
    emit floatingChanged();
    activateTask(id);
}

void TabletWindowManager::clampFloatingRect()
{
    const bool isPip = (m_floatingMode == QLatin1String("pip"));
    const qreal minW = isPip ? 280.0 : 320.0;
    const qreal minH = isPip ? 168.0 : 260.0;
    // Плавающее окно и PiP ВСЕГДА поднимаются над открытой клавиатурой независимо от imeMode
    // (resize / pan / floating), но базовый размер/позиция хранятся в m_userFloatingRect и
    // полностью восстанавливаются после скрытия клавиатуры!
    const qreal fullH = std::max<qreal>(200.0, m_stageH - m_topInset - m_bottomInset);
    const qreal availH = std::max<qreal>(minH + 24.0, fullH - m_imeInsetHeight);
    const qreal maxW = std::max(minW, m_stageW - 48.0);
    const qreal maxH = std::max(minH, availH - 28.0);
    const QRectF base = m_userFloatingRect.isValid() ? m_userFloatingRect : m_floatingRect;
    qreal w = std::clamp(base.width(), minW, maxW);
    qreal h = (isPip && m_floatingAspect > 0.5)
                  ? std::round(w / m_floatingAspect)
                  : std::clamp(base.height(), minH, maxH);
    if (h > maxH) {
        h = maxH;
        if (isPip && m_floatingAspect > 0.5)
            w = std::clamp(std::round(h * m_floatingAspect), minW, maxW);
    }
    const qreal minX = 16.0;
    const qreal maxX = std::max(minX, m_stageW - w - 16.0);
    const qreal minY = m_topInset + 12.0;
    const qreal maxY = std::max(minY, m_topInset + availH - h - 12.0);
    m_floatingRect = QRectF(std::clamp(base.x(), minX, maxX),
                            std::clamp(base.y(), minY, maxY),
                            w, h);
    if (m_imeInsetHeight <= 1.0)
        m_userFloatingRect = m_floatingRect;
}

void TabletWindowManager::moveFloating(qreal x, qreal y, qreal w, qreal h)
{
    m_floatingDockedEdge = 0;
    const qreal nw = w > 100.0 ? w : m_userFloatingRect.width();
    const qreal nh = (m_floatingMode == QLatin1String("pip") && m_floatingAspect > 0.5)
                         ? std::round(nw / m_floatingAspect)
                         : (h > 100.0 ? h : m_userFloatingRect.height());
    m_userFloatingRect = QRectF(x, y, nw, nh);
    clampFloatingRect();
    emit floatingChanged();
}

QRectF TabletWindowManager::snapFloatingToCorner(qreal x, qreal y, qreal vx, qreal vy)
{
    const qreal w = m_floatingRect.width();
    const qreal h = m_floatingRect.height();
    const qreal margin = 20.0;
    const qreal fullH = std::max<qreal>(200.0, m_stageH - m_topInset - m_bottomInset);
    const qreal availH = std::max<qreal>(h + 2 * margin, fullH - m_imeInsetHeight);

    const qreal projX = x + vx * 0.14;
    const qreal projY = y + vy * 0.14;

    if (projX < -w * 0.36) {
        m_floatingDockedEdge = -1;
        const qreal dockedY = std::clamp(projY, m_topInset + margin,
                                         std::max(m_topInset + margin, m_topInset + availH - h - margin));
        m_userFloatingRect.moveTop(dockedY);
        m_floatingRect.moveTop(dockedY);
        emit floatingChanged();
        return m_floatingRect;
    }
    if (projX + w > m_stageW + w * 0.36) {
        m_floatingDockedEdge = +1;
        const qreal dockedY = std::clamp(projY, m_topInset + margin,
                                         std::max(m_topInset + margin, m_topInset + availH - h - margin));
        m_userFloatingRect.moveTop(dockedY);
        m_floatingRect.moveTop(dockedY);
        emit floatingChanged();
        return m_floatingRect;
    }

    m_floatingDockedEdge = 0;
    const qreal leftX = margin;
    const qreal rightX = std::max(margin, m_stageW - w - margin);
    const qreal topY = m_topInset + margin;
    const qreal bottomY = std::max(topY, m_topInset + availH - h - margin);

    const qreal targetX = (projX + w * 0.5 < m_stageW * 0.5) ? leftX : rightX;
    const qreal targetY = (projY + h * 0.5 < m_topInset + availH * 0.5) ? topY : bottomY;

    m_userFloatingRect = QRectF(targetX, targetY, w, h);
    clampFloatingRect();
    emit floatingChanged();
    return m_floatingRect;
}

void TabletWindowManager::undockFloating()
{
    if (m_floatingDockedEdge == 0)
        return;
    const qreal margin = 20.0;
    const qreal targetX = (m_floatingDockedEdge < 0)
                              ? margin
                              : std::max(margin, m_stageW - m_floatingRect.width() - margin);
    m_floatingDockedEdge = 0;
    m_userFloatingRect.moveLeft(targetX);
    clampFloatingRect();
    emit floatingChanged();
}

void TabletWindowManager::switchWorkspace(int index)
{
    if (index < 0 || index >= kWorkspaceCount || index == m_activeWorkspace)
        return;

    // Save current workspace slot layout.
    syncActiveWorkspaceState();

    // Mark outgoing tasks as backgrounded unless floating.
    const qint64 nowMs = monotonicNowMs();
    for (auto &t : m_tasks) {
        if (t.id != m_floatingTaskId && !t.minimized) {
            t.minimized = true;
            if (t.backgroundSinceMs == 0)
                t.backgroundSinceMs = nowMs;
        }
    }

    m_activeWorkspace = index;
    auto &ws = m_workspaces[size_t(index)];

    // Respect explicit "home" workspaces and verify stored tasks still exist & aren't floating.
    const bool isHome = (ws.stageMode == QLatin1String("home"));
    const bool hasP = !isHome && !ws.primaryTaskId.isEmpty() && ws.primaryTaskId != m_floatingTaskId
                      && indexOfTask(ws.primaryTaskId) >= 0;
    const bool hasS = !isHome && !ws.secondaryTaskId.isEmpty() && ws.secondaryTaskId != m_floatingTaskId
                      && indexOfTask(ws.secondaryTaskId) >= 0;
    if (hasP && hasS && ws.stageMode == QLatin1String("split")) {
        m_primaryTaskId = ws.primaryTaskId;
        m_secondaryTaskId = ws.secondaryTaskId;
        m_splitRatio = ws.splitRatio;
        m_stageMode = QStringLiteral("split");
        m_activeTaskId = m_primaryTaskId;
        ensureUnfrozen(m_tasks[indexOfTask(m_primaryTaskId)]);
        ensureUnfrozen(m_tasks[indexOfTask(m_secondaryTaskId)]);
        m_tasks[indexOfTask(m_primaryTaskId)].minimized = false;
        m_tasks[indexOfTask(m_secondaryTaskId)].minimized = false;
    } else if (hasP || hasS) {
        m_primaryTaskId = hasP ? ws.primaryTaskId : ws.secondaryTaskId;
        m_secondaryTaskId.clear();
        m_stageMode = QStringLiteral("fullscreen");
        m_activeTaskId = m_primaryTaskId;
        ensureUnfrozen(m_tasks[indexOfTask(m_primaryTaskId)]);
        m_tasks[indexOfTask(m_primaryTaskId)].minimized = false;
    } else {
        m_primaryTaskId.clear();
        m_secondaryTaskId.clear();
        m_stageMode = QStringLiteral("home");
        m_activeTaskId = m_floatingTaskId;
    }

    updateOomPriorities();
    syncActiveWorkspaceState();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::stepWorkspace(int delta)
{
    if (delta == 0)
        return;
    const int next = (m_activeWorkspace + delta + kWorkspaceCount) % kWorkspaceCount;
    switchWorkspace(next);
}

void TabletWindowManager::registerDockIconRect(const QString &appId, const QRectF &rect)
{
    if (appId.isEmpty() || !rect.isValid())
        return;
    m_dockIconRects.insert(appId, rect);
}

QRectF TabletWindowManager::dockIconRectForTask(const QString &taskId) const
{
    const int idx = indexOfTask(taskId);
    if (idx >= 0) {
        const QString &aid = m_tasks[idx].appId;
        if (m_dockIconRects.contains(aid))
            return m_dockIconRects.value(aid);
    }
    if (m_dockIconRects.contains(taskId))
        return m_dockIconRects.value(taskId);
    // Fallback: center of bottom dock.
    return QRectF(m_stageW * 0.5 - 28.0, m_stageH - 80.0, 56.0, 56.0);
}

void TabletWindowManager::closeTask(const QString &id)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    // Mandatory synchronous unfreeze BEFORE sending SIGTERM / xdg_toplevel.close!
    ensureUnfrozen(m_tasks[idx]);
    const qint64 pid = m_tasks[idx].pid;
    const QString kind = m_tasks[idx].kind;

    emit closeTaskRequested(id, pid, kind);
    unregisterTask(id);
}

void TabletWindowManager::closeAllTasks()
{
    unfreezeAll();
    const QList<Task> copy = m_tasks;
    for (const auto &t : copy)
        emit closeTaskRequested(t.id, t.pid, t.kind);
    m_tasks.clear();
    m_ribbonOrder.clear();
    m_allocatedTaskIds.clear();
    m_pendingLaunches.clear();
    for (auto &ws : m_workspaces)
        ws = StageWorkspace{};
    m_primaryTaskId.clear();
    m_secondaryTaskId.clear();
    m_floatingTaskId.clear();
    m_activeTaskId.clear();
    m_floatingDockedEdge = 0;
    m_floatingMode = QStringLiteral("freeform");
    m_floatingAspect = 0.0;
    m_stageMode = QStringLiteral("home");
    emit floatingChanged();
    emit workspaceChanged();
    emit stageChanged();
    emit tasksChanged();
}

QString TabletWindowManager::quickSwitchTarget(int delta) const
{
    if (m_tasks.size() < 2 || delta == 0)
        return {};

    // Walk stabilized m_ribbonOrder (only tasks currently registered).
    QStringList ribbon;
    ribbon.reserve(m_tasks.size());
    for (const QString &id : m_ribbonOrder) {
        if (indexOfTask(id) >= 0)
            ribbon.append(id);
    }
    for (const auto &t : m_tasks) {
        if (!ribbon.contains(t.id))
            ribbon.append(t.id);
    }
    if (ribbon.size() < 2)
        return {};

    int cur = ribbon.indexOf(m_primaryTaskId);
    if (cur < 0)
        cur = 0;
    const int next = (cur + delta + int(ribbon.size())) % int(ribbon.size());
    return ribbon.at(next);
}

void TabletWindowManager::setStageBounds(qreal width, qreal height, qreal topInset, qreal bottomInset)
{
    if (width <= 0.0 || height <= 0.0)
        return;
    const bool changed = std::fabs(width - m_stageW) > 0.5 || std::fabs(height - m_stageH) > 0.5
                         || std::fabs(topInset - m_topInset) > 0.5 || std::fabs(bottomInset - m_bottomInset) > 0.5;
    if (!changed)
        return;
    m_stageW = width;
    m_stageH = height;
    m_topInset = topInset;
    m_bottomInset = bottomInset;
    clampFloatingRect();
    recomputeImePan();
    emit imeChanged();
    emit floatingChanged();
    emit tasksChanged();
}

void TabletWindowManager::setImeInsetHeight(qreal height)
{
    const qreal clamped = std::max<qreal>(0.0, height);
    if (std::fabs(clamped - m_imeInsetHeight) < 0.5)
        return;
    m_imeInsetHeight = clamped;
    recomputeImePan();
    if (!m_floatingTaskId.isEmpty() && m_floatingDockedEdge == 0) {
        clampFloatingRect();
        emit floatingChanged();
    }
    emit imeChanged();
}

void TabletWindowManager::setImeMode(const QString &mode)
{
    const QString norm = (mode == QLatin1String("pan")) ? QStringLiteral("pan")
                       : (mode == QLatin1String("floating")) ? QStringLiteral("floating")
                                                             : QStringLiteral("resize");
    if (norm == m_imeMode)
        return;
    m_imeMode = norm;
    recomputeImePan();
    emit imeChanged();
}

void TabletWindowManager::setCursorRect(const QRectF &rect)
{
    if (rect == m_cursorRect)
        return;
    m_cursorRect = rect;
    recomputeImePan();
    emit imeChanged();
}

void TabletWindowManager::recomputeImePan()
{
    if (m_imeInsetHeight <= 1.0 || m_imeMode == QLatin1String("floating")) {
        m_imePanOffset = 0.0;
        return;
    }

    // F0305: pan ONLY by actual cursor overlap beneath the keyboard top edge (never an unconditional 0.45*inset lift).
    const qreal keyboardTop = m_stageH - m_imeInsetHeight;
    if (!m_cursorRect.isValid() || m_cursorRect.bottom() <= keyboardTop) {
        m_imePanOffset = 0.0;
        return;
    }

    const qreal overlap = m_cursorRect.bottom() - keyboardTop;
    if (m_imeMode == QLatin1String("pan"))
        m_imePanOffset = std::min(m_imeInsetHeight, overlap);
    else
        m_imePanOffset = std::min(m_imeInsetHeight * 0.6, overlap);
}

bool TabletWindowManager::hasTask(const QString &id) const
{
    return indexOfTask(id) >= 0;
}

qreal TabletWindowManager::taskOpenState(const QString &id) const
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return 0.0;
    const QString slot = slotOfTask(id);
    return (slot != QLatin1String("none")) ? 1.0 : 0.5;
}

qint64 TabletWindowManager::taskPid(const QString &id) const
{
    const int idx = indexOfTask(id);
    return idx >= 0 ? m_tasks[idx].pid : -1;
}

QString TabletWindowManager::taskAppId(const QString &id) const
{
    const int idx = indexOfTask(id);
    return idx >= 0 ? m_tasks[idx].appId : QString();
}

void TabletWindowManager::onProcessExited(qint64 pid)
{
    if (pid <= 0)
        return;
    QStringList goneIds;
    for (const auto &t : std::as_const(m_tasks)) {
        if (t.pid == pid)
            goneIds.append(t.id);
    }
    for (const QString &id : goneIds)
        unregisterTask(id);
}

void TabletWindowManager::unfreezeAll()
{
    bool changed = false;
    for (auto &t : m_tasks) {
        if (t.frozen) {
            ensureUnfrozen(t);
            changed = true;
        } else if (t.pid > 0 && m_hooks.freezePid) {
            m_hooks.freezePid(t.pid, false);
        }
    }
    if (changed)
        emit tasksChanged();
}

void TabletWindowManager::evaluateBackgroundFreeze()
{
    if (!m_hooks.freezePid)
        return;

    const qint64 nowMs = monotonicNowMs();
    bool anyChanged = false;

    // Нельзя замораживать PID процесса, если хотя бы одно его окно (например, дочерний просмотрщик фото)
    // сейчас активно или видно на экране!
    QSet<qint64> visiblePids;
    for (const auto &t : std::as_const(m_tasks)) {
        if (t.pid <= 0)
            continue;
        const QString slot = slotOfTask(t.id);
        const bool recentsPinned = (m_stageMode == QLatin1String("recents"))
                                   && ((m_prevStageMode == QLatin1String("fullscreen") && t.id == m_primaryTaskId)
                                       || (m_prevStageMode == QLatin1String("split")
                                           && (t.id == m_primaryTaskId || t.id == m_secondaryTaskId)));
        if (slot != QLatin1String("none") || recentsPinned || t.keepAwake || t.pinned)
            visiblePids.insert(t.pid);
    }

    for (auto &t : m_tasks) {
        if (t.pid <= 0 || t.keepAwake || t.pinned)
            continue;

        const QString slot = slotOfTask(t.id);
        const bool recentsPinned = (m_stageMode == QLatin1String("recents"))
                                   && ((m_prevStageMode == QLatin1String("fullscreen") && t.id == m_primaryTaskId)
                                       || (m_prevStageMode == QLatin1String("split")
                                           && (t.id == m_primaryTaskId || t.id == m_secondaryTaskId)));
        if (slot != QLatin1String("none") || recentsPinned || visiblePids.contains(t.pid)) {
            if (t.frozen) {
                ensureUnfrozen(t);
                anyChanged = true;
            }
            t.backgroundSinceMs = 0;
            continue;
        }

        if (m_hooks.hasActiveAudio && m_hooks.hasActiveAudio(t.pid)) {
            if (t.frozen) {
                ensureUnfrozen(t);
                anyChanged = true;
            }
            t.backgroundSinceMs = nowMs;
            continue;
        }

        if (t.backgroundSinceMs == 0)
            t.backgroundSinceMs = nowMs;

        if (!t.frozen && (nowMs - t.backgroundSinceMs) >= kFreezeDelayMs) {
            if (m_hooks.freezePid(t.pid, true)) {
                t.frozen = true;
                anyChanged = true;
                qCInfo(lcTabletWM, "froze background task %s (pid %lld)", qPrintable(t.id), qlonglong(t.pid));
            }
        }
    }

    if (anyChanged) {
        updateOomPriorities();
        emit tasksChanged();
    }
}

void TabletWindowManager::checkMemoryPressure()
{
    double someAvg10 = 0.0;
    {
        QFile psi(QStringLiteral("/proc/pressure/memory"));
        if (!psi.open(QIODevice::ReadOnly | QIODevice::Text))
            return;
        const QByteArray data = psi.readAll();
        const int idx = data.indexOf("avg10=");
        if (idx >= 0)
            someAvg10 = data.mid(idx + 6, 8).split(' ').first().toDouble();
    }
    if (someAvg10 <= kPsiPressureThreshold)
        return;

    qint64 memAvailKb = kMemAvailableFloorKb + 1;
    {
        QFile mem(QStringLiteral("/proc/meminfo"));
        if (mem.open(QIODevice::ReadOnly | QIODevice::Text)) {
            for (const QByteArray &line : mem.readAll().split('\n')) {
                if (line.startsWith("MemAvailable:")) {
                    const auto parts = line.simplified().split(' ');
                    if (parts.size() >= 2)
                        memAvailKb = parts[1].toLongLong();
                    break;
                }
            }
        }
    }

    if (memAvailKb >= kMemAvailableFloorKb)
        return;

    int victimIdx = -1;
    for (int i = 0; i < m_tasks.size(); ++i) {
        const auto &t = m_tasks[i];
        if (t.frozen && !t.pinned && t.pid > 0 && slotOfTask(t.id) == QLatin1String("none")) {
            if (victimIdx < 0 || t.mruOrder < m_tasks[victimIdx].mruOrder)
                victimIdx = i;
        }
    }
    if (victimIdx >= 0) {
        const QString id = m_tasks[victimIdx].id;
        const QString title = m_tasks[victimIdx].title;
        qCWarning(lcTabletWM, "PSI memory pressure (avg10=%.1f%%, avail=%lld MB): evicting frozen task %s",
                  someAvg10, qlonglong(memAvailKb / 1024), qPrintable(id));
        closeTask(id);
        emit psiEvictionNotice(title);
    }
}

} // namespace naomi::compositor
