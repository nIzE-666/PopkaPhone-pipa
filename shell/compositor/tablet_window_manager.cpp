#include "tablet_window_manager.h"

#include <QDateTime>
#include <QFile>
#include <QLoggingCategory>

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
    m_lifecycleTimer.setInterval(3000);
    connect(&m_lifecycleTimer, &QTimer::timeout, this, [this] {
        if (!m_displayOn)
            return;
        evaluateBackgroundFreeze();
        checkMemoryPressure();
    });
    m_lifecycleTimer.start();
}

TabletWindowManager::~TabletWindowManager()
{
    unfreezeAll();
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
        // Ensure any currently visible tasks are immediately unfrozen on wake.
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
        const bool canSplit = (m_stageW >= m_stageH)
                                  ? (qreal(t.minWidth) <= m_stageW * 0.7)
                                  : (qreal(t.minHeight) <= availableStageHeight() * 0.7);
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
            {QStringLiteral("immersive"), t.immersive},
            {QStringLiteral("canSplit"), canSplit},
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
    for (const auto &t : std::as_const(m_tasks)) {
        if (t.pid <= 0)
            continue;
        const QString slot = slotOfTask(t.id);
        int score = 500;
        if (t.id == m_activeTaskId && slot != QLatin1String("none"))
            score = 100; // Active foreground
        else if (slot != QLatin1String("none"))
            score = 200; // Visible in Split / Floating
        else if (t.keepAwake || (m_hooks.hasActiveAudio && m_hooks.hasActiveAudio(t.pid)))
            score = 350; // Background audio / whitelisted
        else if (t.frozen)
            score = 700; // Frozen background candidate
        m_hooks.setOomScoreAdj(t.pid, score);
    }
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
    t.keepAwake = (kind == QLatin1String("builtin") || kind == QLatin1String("term"));
    m_tasks.append(t);
    emit tasksChanged();
}

void TabletWindowManager::updateTaskTitle(const QString &id, const QString &title)
{
    const int idx = indexOfTask(id);
    if (idx < 0 || title.isEmpty() || m_tasks[idx].title == title)
        return;
    m_tasks[idx].title = title;
    emit tasksChanged();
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

void TabletWindowManager::unregisterTask(const QString &id)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    // Mandatory unfreeze before cleanup.
    ensureUnfrozen(m_tasks[idx]);
    m_tasks.removeAt(idx);

    if (m_floatingTaskId == id) {
        m_floatingTaskId.clear();
        m_floatingDockedEdge = 0;
        emit floatingChanged();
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
        // Promote top non-minimized task if any, otherwise go Home.
        int bestIdx = -1;
        for (int i = 0; i < m_tasks.size(); ++i) {
            if (!m_tasks[i].minimized && m_tasks[i].id != m_floatingTaskId) {
                if (bestIdx < 0 || m_tasks[i].mruOrder > m_tasks[bestIdx].mruOrder)
                    bestIdx = i;
            }
        }
        if (bestIdx >= 0) {
            m_primaryTaskId = m_tasks[bestIdx].id;
            ensureUnfrozen(m_tasks[bestIdx]);
            if (m_stageMode != QLatin1String("recents"))
                m_stageMode = QStringLiteral("fullscreen");
        } else if (m_stageMode != QLatin1String("recents") || m_tasks.isEmpty()) {
            m_stageMode = QStringLiteral("home");
        }
    }

    if (m_activeTaskId == id)
        m_activeTaskId = !m_primaryTaskId.isEmpty() ? m_primaryTaskId : m_floatingTaskId;

    updateOomPriorities();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::activateTask(const QString &id)
{
    const int idx = indexOfTask(id);
    if (idx < 0)
        return;

    Task &t = m_tasks[idx];
    // Mandatory synchronous unfreeze BEFORE activating/sending events!
    ensureUnfrozen(t);
    t.minimized = false;
    t.mruOrder = ++m_mruSeq;

    if (id == m_floatingTaskId) {
        m_floatingDockedEdge = 0;
        m_activeTaskId = id;
        if (m_stageMode == QLatin1String("recents"))
            m_stageMode = m_primaryTaskId.isEmpty() ? QStringLiteral("home")
                          : (m_secondaryTaskId.isEmpty() ? QStringLiteral("fullscreen") : QStringLiteral("split"));
        updateOomPriorities();
        emit floatingChanged();
        emit stageChanged();
        emit tasksChanged();
        return;
    }

    if (m_stageMode == QLatin1String("split") && (id == m_primaryTaskId || id == m_secondaryTaskId)) {
        m_activeTaskId = id;
        updateOomPriorities();
        emit stageChanged();
        emit tasksChanged();
        return;
    }

    // Mark previously visible stage tasks as backgrounded with monotonic timestamp for 15 s freeze grace.
    const qint64 nowMs = monotonicNowMs();
    for (auto &other : m_tasks) {
        if (other.id != id && other.id != m_floatingTaskId) {
            if (!other.minimized) {
                other.minimized = true;
                other.backgroundSinceMs = nowMs;
            }
        }
    }

    m_primaryTaskId = id;
    m_secondaryTaskId.clear();
    m_activeTaskId = id;
    m_stageMode = QStringLiteral("fullscreen");

    updateOomPriorities();
    emit stageChanged();
    emit tasksChanged();
}

void TabletWindowManager::showHome()
{
    const qint64 nowMs = monotonicNowMs();
    for (auto &t : m_tasks) {
        if (t.id != m_floatingTaskId) {
            t.minimized = true;
            if (t.backgroundSinceMs == 0)
                t.backgroundSinceMs = nowMs;
        }
    }
    m_stageMode = QStringLiteral("home");
    m_activeTaskId = m_floatingTaskId;
    updateOomPriorities();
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
    emit stageChanged();
    emit tasksChanged();
}

bool TabletWindowManager::canFitSplit(const Task &a, const Task &b) const
{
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
    if (idx < 0)
        return false;

    ensureUnfrozen(m_tasks[idx]);
    m_tasks[idx].minimized = false;
    m_tasks[idx].mruOrder = ++m_mruSeq;

    if (m_floatingTaskId == id) {
        m_floatingTaskId.clear();
        m_floatingDockedEdge = 0;
        emit floatingChanged();
    }

    const bool toSecondary = (side == QLatin1String("secondary") || side == QLatin1String("right")
                              || side == QLatin1String("bottom"));

    QString otherId = toSecondary ? m_primaryTaskId : m_secondaryTaskId;
    if (otherId.isEmpty() || otherId == id) {
        // Pick the highest MRU other task as partner.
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
        // Only one task open -> open fullscreen cleanly.
        activateTask(id);
        return false;
    }

    const int otherIdx = indexOfTask(otherId);
    if (otherIdx < 0 || !canFitSplit(m_tasks[idx], m_tasks[otherIdx])) {
        // Pair does not fit minimum sizes -> fall back gracefully to fullscreen.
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
    emit stageChanged();
    emit tasksChanged();
    return true;
}

void TabletWindowManager::swapSplit()
{
    if (m_stageMode != QLatin1String("split") || m_primaryTaskId.isEmpty() || m_secondaryTaskId.isEmpty())
        return;
    std::swap(m_primaryTaskId, m_secondaryTaskId);
    m_splitRatio = 1.0 - m_splitRatio;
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
    if (!keepId.isEmpty())
        activateTask(keepId);
    else
        showHome();
}

void TabletWindowManager::setSplitRatio(qreal ratio)
{
    const qreal clamped = std::clamp<qreal>(ratio, 0.28, 0.72);
    if (std::fabs(clamped - m_splitRatio) < 0.001)
        return;
    m_splitRatio = clamped;
    emit stageChanged();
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
    // Snap cleanly to 30/70, 50/50, or 70/30.
    qreal snapped = 0.5;
    if (rawRatio < 0.40)
        snapped = 0.30;
    else if (rawRatio > 0.60)
        snapped = 0.70;
    setSplitRatio(snapped);
    return m_splitRatio;
}

void TabletWindowManager::openFloating(const QString &id)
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

    // If it was occupying a split slot, collapse split cleanly.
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
        m_stageMode = QStringLiteral("home");
    } else if (m_stageMode == QLatin1String("recents")) {
        if (m_prevStageMode == QLatin1String("split") && !m_primaryTaskId.isEmpty() && !m_secondaryTaskId.isEmpty()) {
            m_stageMode = QStringLiteral("split");
        } else if (m_prevStageMode == QLatin1String("fullscreen") && !m_primaryTaskId.isEmpty()) {
            m_stageMode = QStringLiteral("fullscreen");
        } else {
            m_stageMode = QStringLiteral("home");
        }
    }

    if (m_stageMode == QLatin1String("fullscreen") || m_stageMode == QLatin1String("split")) {
        if (const int pIdx = indexOfTask(m_primaryTaskId); pIdx >= 0)
            ensureUnfrozen(m_tasks[pIdx]);
        if (m_stageMode == QLatin1String("split")) {
            if (const int sIdx = indexOfTask(m_secondaryTaskId); sIdx >= 0)
                ensureUnfrozen(m_tasks[sIdx]);
        }
    }

    m_floatingTaskId = id;
    m_floatingDockedEdge = 0;
    const qreal fw = std::min<qreal>(420.0, m_stageW * 0.44);
    const qreal fh = std::min<qreal>(580.0, availableStageHeight() * 0.72);
    m_floatingRect = QRectF(m_stageW - fw - 28.0, m_topInset + 20.0, fw, fh);
    clampFloatingRect();

    m_activeTaskId = id;
    updateOomPriorities();
    emit floatingChanged();
    emit stageChanged();
    emit tasksChanged();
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
    emit floatingChanged();
    activateTask(id);
}

void TabletWindowManager::clampFloatingRect()
{
    const qreal minW = 300.0;
    const qreal minH = 260.0;
    const qreal maxW = std::max(minW, m_stageW - 48.0);
    const qreal maxH = std::max(minH, availableStageHeight() - 32.0);
    const qreal w = std::clamp(m_floatingRect.width(), minW, maxW);
    const qreal h = std::clamp(m_floatingRect.height(), minH, maxH);
    const qreal minX = 16.0;
    const qreal maxX = std::max(minX, m_stageW - w - 16.0);
    const qreal minY = m_topInset + 12.0;
    const qreal maxY = std::max(minY, m_topInset + availableStageHeight() - h - 12.0);
    m_floatingRect = QRectF(std::clamp(m_floatingRect.x(), minX, maxX),
                            std::clamp(m_floatingRect.y(), minY, maxY),
                            w, h);
}

void TabletWindowManager::moveFloating(qreal x, qreal y, qreal w, qreal h)
{
    m_floatingDockedEdge = 0;
    m_floatingRect = QRectF(x, y, w > 100.0 ? w : m_floatingRect.width(),
                            h > 100.0 ? h : m_floatingRect.height());
    clampFloatingRect();
    emit floatingChanged();
}

QRectF TabletWindowManager::snapFloatingToCorner(qreal x, qreal y, qreal vx, qreal vy)
{
    const qreal w = m_floatingRect.width();
    const qreal h = m_floatingRect.height();
    const qreal margin = 20.0;

    // Project position gently along fling velocity so corner snap feels magnetic & natural.
    const qreal projX = x + vx * 0.14;
    const qreal projY = y + vy * 0.14;

    // Edge parking: if flung far off left or right edge, dock as slim side pull-tab.
    if (projX < -w * 0.38) {
        m_floatingDockedEdge = -1;
        m_floatingRect.moveTop(std::clamp(projY, m_topInset + margin,
                                          std::max(m_topInset + margin, m_topInset + availableStageHeight() - h - margin)));
        emit floatingChanged();
        return m_floatingRect;
    }
    if (projX + w > m_stageW + w * 0.38) {
        m_floatingDockedEdge = +1;
        m_floatingRect.moveTop(std::clamp(projY, m_topInset + margin,
                                          std::max(m_topInset + margin, m_topInset + availableStageHeight() - h - margin)));
        emit floatingChanged();
        return m_floatingRect;
    }

    m_floatingDockedEdge = 0;
    const qreal leftX = margin;
    const qreal rightX = std::max(margin, m_stageW - w - margin);
    const qreal topY = m_topInset + margin;
    const qreal bottomY = std::max(topY, m_topInset + availableStageHeight() - h - margin);

    const qreal targetX = (projX + w * 0.5 < m_stageW * 0.5) ? leftX : rightX;
    const qreal targetY = (projY + h * 0.5 < m_topInset + availableStageHeight() * 0.5) ? topY : bottomY;

    m_floatingRect = QRectF(targetX, targetY, w, h);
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
    m_floatingRect.moveLeft(targetX);
    clampFloatingRect();
    emit floatingChanged();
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
    m_primaryTaskId.clear();
    m_secondaryTaskId.clear();
    m_floatingTaskId.clear();
    m_activeTaskId.clear();
    m_floatingDockedEdge = 0;
    m_stageMode = QStringLiteral("home");
    emit floatingChanged();
    emit stageChanged();
    emit tasksChanged();
}

QString TabletWindowManager::quickSwitchTarget(int delta) const
{
    if (m_tasks.size() < 2 || delta == 0)
        return {};

    QList<int> order;
    order.reserve(m_tasks.size());
    for (int i = 0; i < m_tasks.size(); ++i)
        order.append(i);
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return m_tasks[a].mruOrder > m_tasks[b].mruOrder;
    });

    int cur = 0;
    for (int i = 0; i < order.size(); ++i) {
        if (m_tasks[order[i]].id == m_primaryTaskId) {
            cur = i;
            break;
        }
    }
    const int next = (cur + delta + int(order.size())) % int(order.size());
    return m_tasks[order[next]].id;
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
    emit imeChanged();
}

void TabletWindowManager::setImeMode(const QString &mode)
{
    const QString norm = (mode == QLatin1String("pan")) ? QStringLiteral("pan") : QStringLiteral("resize");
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
    if (m_imeInsetHeight <= 1.0) {
        m_imePanOffset = 0.0;
        return;
    }

    if (m_imeMode == QLatin1String("pan")) {
        // Lift active surface smoothly so the cursor rectangle stays at least 24 dp above keyboard.
        const qreal visibleBottom = m_stageH - m_imeInsetHeight - 24.0;
        if (m_cursorRect.isValid() && m_cursorRect.bottom() > visibleBottom) {
            m_imePanOffset = std::min(m_imeInsetHeight, m_cursorRect.bottom() - visibleBottom);
        } else {
            m_imePanOffset = m_imeInsetHeight * 0.45;
        }
    } else {
        // Hybrid adjustResize + adjustPan safety: if a client hasn't resized and cursor is below keyboard,
        // apply gentle pan uplift so input fields are never hidden!
        const qreal visibleBottom = m_stageH - m_imeInsetHeight - 20.0;
        if (m_cursorRect.isValid() && m_cursorRect.bottom() > visibleBottom)
            m_imePanOffset = std::min(m_imeInsetHeight * 0.6, m_cursorRect.bottom() - visibleBottom);
        else
            m_imePanOffset = 0.0;
    }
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

    for (auto &t : m_tasks) {
        if (t.pid <= 0 || t.keepAwake)
            continue;

        const QString slot = slotOfTask(t.id);
        const bool recentsPinned = (m_stageMode == QLatin1String("recents"))
                                   && ((m_prevStageMode == QLatin1String("fullscreen") && t.id == m_primaryTaskId)
                                       || (m_prevStageMode == QLatin1String("split")
                                           && (t.id == m_primaryTaskId || t.id == m_secondaryTaskId)));
        if (slot != QLatin1String("none") || recentsPinned) {
            if (t.frozen) {
                ensureUnfrozen(t);
                anyChanged = true;
            }
            continue;
        }

        // Background task: check audio stream whitelist before freezing.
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
    // Read /proc/pressure/memory (some avg10) & /proc/meminfo (MemAvailable).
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

    // Evict oldest frozen background task to protect foreground fluidity.
    int victimIdx = -1;
    for (int i = 0; i < m_tasks.size(); ++i) {
        const auto &t = m_tasks[i];
        if (t.frozen && t.pid > 0 && slotOfTask(t.id) == QLatin1String("none")) {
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
