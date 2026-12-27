#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QRectF>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <array>
#include <functional>

namespace naomi::compositor {

// Unified tablet task & window manager for Priliv 2.0:
// - Manages built-in (Files, Terminal, Settings, PopkaLink, Preview), external Wayland/Linux
//   (Browser naomi-web, Telegram, Stream Tube, Camera, DeepSeek, .desktop), and Waydroid tasks.
// - Supports Fullscreen, Smart Split-Screen (35/65, 50/50, 65/35 + saved App Pairs),
//   Floating Freeform & System PiP (aspect-locked, corner-snapping, edge-parked spine, IME-aware),
//   3 Quick Workspaces, Pin-in-RAM protection, stabilized Quick-Switch ribbon (2 s dwell),
//   and dock-icon morph geometry.
// - Manages per-app cgroup.freeze lifecycle + PSI memory watchdog + IME adjustResize/adjustPan.
class TabletWindowManager : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString stageMode READ stageMode NOTIFY stageChanged)
    Q_PROPERTY(QString activeTaskId READ activeTaskId NOTIFY stageChanged)
    Q_PROPERTY(QString primaryTaskId READ primaryTaskId NOTIFY stageChanged)
    Q_PROPERTY(QString secondaryTaskId READ secondaryTaskId NOTIFY stageChanged)
    Q_PROPERTY(QString floatingTaskId READ floatingTaskId NOTIFY stageChanged)
    Q_PROPERTY(qreal splitRatio READ splitRatio WRITE setSplitRatio NOTIFY stageChanged)
    Q_PROPERTY(QRectF floatingRect READ floatingRect NOTIFY floatingChanged)
    Q_PROPERTY(int floatingDockedEdge READ floatingDockedEdge NOTIFY floatingChanged) // -1 left, 0 free, +1 right
    Q_PROPERTY(QString floatingMode READ floatingMode NOTIFY floatingChanged)        // "freeform" | "pip"
    Q_PROPERTY(qreal floatingAspect READ floatingAspect NOTIFY floatingChanged)
    Q_PROPERTY(qreal imeInsetHeight READ imeInsetHeight NOTIFY imeChanged)
    Q_PROPERTY(QString imeMode READ imeMode WRITE setImeMode NOTIFY imeChanged)       // "resize" | "pan" | "floating"
    Q_PROPERTY(qreal imePanOffset READ imePanOffset NOTIFY imeChanged)
    Q_PROPERTY(qreal availableStageHeight READ availableStageHeight NOTIFY imeChanged)
    Q_PROPERTY(bool activeImmersive READ activeImmersive NOTIFY stageChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(int taskCount READ taskCount NOTIFY tasksChanged)
    Q_PROPERTY(QVariantList appPairs READ appPairs NOTIFY appPairsChanged)
    Q_PROPERTY(int activeWorkspace READ activeWorkspace NOTIFY workspaceChanged)
    Q_PROPERTY(int workspaceCount READ workspaceCount CONSTANT)
    Q_PROPERTY(QVariantList workspaceSummaries READ workspaceSummaries NOTIFY workspaceChanged)
    Q_PROPERTY(bool pendingGoHome READ pendingGoHome WRITE setPendingGoHome NOTIFY pendingGoHomeChanged)
    Q_PROPERTY(quint64 waylandConfigureCount READ waylandConfigureCount NOTIFY waylandConfigureCountChanged)

public:
    static constexpr int kWorkspaceCount = 3;

    struct LifecycleHooks {
        std::function<bool(qint64 pid, bool freeze)> freezePid;
        std::function<bool(qint64 pid)> isPidFrozen;
        std::function<bool(qint64 pid, int oomScoreAdj)> setOomScoreAdj;
        std::function<bool(qint64 pid)> hasActiveAudio;
    };

    explicit TabletWindowManager(QObject *parent = nullptr);
    ~TabletWindowManager() override;

    void setLifecycleHooks(LifecycleHooks hooks);
    void setDisplayOn(bool on);

    QString stageMode() const { return m_stageMode; }
    QString activeTaskId() const { return m_activeTaskId; }
    QString primaryTaskId() const { return m_primaryTaskId; }
    QString secondaryTaskId() const { return m_secondaryTaskId; }
    QString floatingTaskId() const { return m_floatingTaskId; }
    qreal splitRatio() const { return m_splitRatio; }
    void setSplitRatio(qreal ratio);
    QRectF floatingRect() const { return m_floatingRect; }
    int floatingDockedEdge() const { return m_floatingDockedEdge; }
    QString floatingMode() const { return m_floatingMode; }
    qreal floatingAspect() const { return m_floatingAspect; }

    qreal imeInsetHeight() const { return m_imeInsetHeight; }
    QString imeMode() const { return m_imeMode; }
    void setImeMode(const QString &mode);
    qreal imePanOffset() const { return m_imePanOffset; }
    qreal availableStageHeight() const;
    bool activeImmersive() const;

    QVariantList tasks() const;
    int taskCount() const { return m_tasks.size(); }
    QVariantList appPairs() const { return m_appPairs; }

    int activeWorkspace() const { return m_activeWorkspace; }
    int workspaceCount() const { return kWorkspaceCount; }
    QVariantList workspaceSummaries() const;
    bool pendingGoHome() const noexcept { return m_pendingGoHome; }
    void setPendingGoHome(bool pending);
    quint64 waylandConfigureCount() const noexcept { return m_waylandConfigureCount; }
    Q_INVOKABLE void incrementConfigureCount();
    QList<qint64> frozenPids() const;

    // Atomic task ID allocator & pending launch slot routing (F0594-F0597)
    Q_INVOKABLE QString allocateTaskId(const QString &kind, const QString &key);
    Q_INVOKABLE QString registerPendingLaunch(const QString &appId, const QString &targetSlot);
    Q_INVOKABLE QString consumePendingLaunchSlot(const QString &appId, qint64 pid = -1);
    void setPendingLaunchTtlMsForTest(qint64 ttlMs) { m_pendingLaunchTtlMs = ttlMs; }

    // Task registration & state updates
    Q_INVOKABLE void registerTask(const QString &id, const QString &appId, const QString &title,
                                  const QString &kind, const QString &icon, const QString &accent,
                                  qint64 pid = -1, int minWidth = 320, int minHeight = 280);
    Q_INVOKABLE void updateTaskTitle(const QString &id, const QString &title);
    Q_INVOKABLE void updateTaskPid(const QString &id, qint64 pid);
    Q_INVOKABLE void updateTaskProfile(const QString &id, const QString &appId, const QString &icon,
                                       const QString &accent, bool keepAwake, bool supportsSplit,
                                       bool supportsPip, int floatW, int floatH);
    Q_INVOKABLE void setTaskImmersive(const QString &id, bool immersive);
    Q_INVOKABLE void setTaskKeepAwake(const QString &id, bool keepAwake);
    Q_INVOKABLE void setTaskPinned(const QString &id, bool pinned);
    Q_INVOKABLE void setTaskUnresponsive(const QString &taskId, bool flag);
    Q_INVOKABLE void setTaskPreferredFloatSize(const QString &id, int width, int height);
    Q_INVOKABLE void unregisterTask(const QString &id);

    // Navigation & window layout actions
    Q_INVOKABLE void activateTask(const QString &id, bool fromQuickSwitch = false);
    Q_INVOKABLE void showHome();
    Q_INVOKABLE void openRecents();
    Q_INVOKABLE void closeRecents();

    Q_INVOKABLE bool assignSplit(const QString &id, const QString &side); // "primary"|"left" or "secondary"|"right"
    Q_INVOKABLE bool dropAppToZone(const QString &id, const QString &zone); // "left"|"right"|"top"|"bottom"|"float"|"full"
    Q_INVOKABLE void swapSplit();
    Q_INVOKABLE void exitSplit(const QString &keepSide = QStringLiteral("primary"));
    Q_INVOKABLE qreal snapSplitRatio(qreal rawRatio);
    Q_INVOKABLE void setSplitRatioPreset(qreal ratio);

    // Saved App Pairs (1-tap Split-Screen bundles in Dock)
    Q_INVOKABLE bool saveCurrentAppPair();
    Q_INVOKABLE void removeAppPair(const QString &pairId);

    // Floating / System PiP
    Q_INVOKABLE void openFloating(const QString &id, const QString &mode = QStringLiteral("freeform"), qreal aspect = 0.0);
    Q_INVOKABLE void setFloatingMode(const QString &mode, qreal aspect = 0.0);
    Q_INVOKABLE void closeFloating();
    Q_INVOKABLE void promoteFloatingToFullscreen();
    Q_INVOKABLE void moveFloating(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE QRectF snapFloatingToCorner(qreal x, qreal y, qreal vx, qreal vy);
    Q_INVOKABLE void undockFloating();

    // Quick Workspaces (3 scenes)
    Q_INVOKABLE void switchWorkspace(int index);
    Q_INVOKABLE void stepWorkspace(int delta);

    // Dock icon morph coordinates (for RK4 HomeDrag morph-to-icon)
    Q_INVOKABLE void registerDockIconRect(const QString &appId, const QRectF &rect);
    Q_INVOKABLE QRectF dockIconRectForTask(const QString &taskId) const;

    Q_INVOKABLE void closeTask(const QString &id);
    Q_INVOKABLE void closeAllTasks();
    Q_INVOKABLE QString quickSwitchTarget(int delta) const;

    // Geometry & IME insets
    Q_INVOKABLE void setStageBounds(qreal width, qreal height, qreal topInset, qreal bottomInset);
    Q_INVOKABLE void setImeInsetHeight(qreal height);
    Q_INVOKABLE void setCursorRect(const QRectF &rect);

    // Queries for Dock / Shell
    Q_INVOKABLE bool hasTask(const QString &id) const;
    Q_INVOKABLE qreal taskOpenState(const QString &id) const; // 0 closed, 0.5 minimized, 1.0 visible
    Q_INVOKABLE qint64 taskPid(const QString &id) const;
    Q_INVOKABLE QString taskAppId(const QString &id) const;

    // Process lifecycle
    void onProcessExited(qint64 pid);
    Q_INVOKABLE void unfreezeAll();

signals:
    void stageChanged();
    void floatingChanged();
    void imeChanged();
    void tasksChanged();
    void appPairsChanged();
    void workspaceChanged();
    void pendingGoHomeChanged();
    void waylandConfigureCountChanged();
    void closeTaskRequested(const QString &id, qint64 pid, const QString &kind);
    void psiEvictionNotice(const QString &title);

private:
    struct Task {
        QString id;
        QString appId;
        QString title;
        QString kind;    // builtin | web | term | linux | android | game | popkalink
        QString icon;
        QString accent;
        qint64 pid = -1;
        quint64 mruOrder = 0;
        qint64 backgroundSinceMs = 0;
        int minWidth = 320;
        int minHeight = 280;
        int prefFloatW = 420;
        int prefFloatH = 560;
        bool minimized = false;
        bool frozen = false;
        bool keepAwake = false;
        bool pinned = false;
        bool immersive = false;
        bool unresponsive = false;
        bool supportsSplit = true;
        bool supportsPip = false;
        QString returnTaskId;
        QString returnSplitSecondaryId;
    };

    struct StageWorkspace {
        QString stageMode = QStringLiteral("home");
        QString primaryTaskId;
        QString secondaryTaskId;
        qreal splitRatio = 0.5;
    };

    struct PendingLaunch {
        QString token;
        QString appIdLower;
        QString targetSlot;
        qint64 createdMs = 0;
    };

    void pruneExpiredLaunches(qint64 nowMs);

    int indexOfTask(const QString &id) const;
    QString slotOfTask(const QString &id) const;
    bool canFitSplit(const Task &a, const Task &b) const;
    void clampFloatingRect();
    void recomputeImePan();
    void ensureUnfrozen(Task &t);
    void updateOomPriorities();
    void evaluateBackgroundFreeze();
    void checkMemoryPressure();
    void promoteRibbonTask(const QString &id);
    void syncActiveWorkspaceState();
    void scrubTaskFromOtherWorkspaces(const QString &id);
    void loadAppPairs();
    void saveAppPairs() const;
    static QString appPairsPath();

    static constexpr qint64 kFreezeDelayMs = 15000;       // 15 s background -> freeze
    static constexpr int kRibbonDwellMs = 2000;           // 2 s dwell before re-ordering quick-switch ribbon
    static constexpr double kPsiPressureThreshold = 25.0; // some avg10 > 25%
    static constexpr qint64 kMemAvailableFloorKb = 450 * 1024; // 450 MB

    QList<Task> m_tasks;
    QStringList m_ribbonOrder;
    QTimer m_dwellTimer;
    QString m_dwellCandidateId;
    quint64 m_mruSeq = 0;

    std::array<StageWorkspace, kWorkspaceCount> m_workspaces;
    int m_activeWorkspace = 0;

    QString m_stageMode = QStringLiteral("home"); // home | fullscreen | split | recents
    QString m_prevStageMode = QStringLiteral("home");
    QString m_activeTaskId;
    QString m_primaryTaskId;
    QString m_secondaryTaskId;
    QString m_floatingTaskId;
    qreal m_splitRatio = 0.5;

    QRectF m_floatingRect {980.0, 96.0, 420.0, 560.0};
    QRectF m_userFloatingRect {980.0, 96.0, 420.0, 560.0};
    int m_floatingDockedEdge = 0;
    QString m_floatingMode = QStringLiteral("freeform");
    qreal m_floatingAspect = 0.0;

    QHash<QString, QRectF> m_dockIconRects;
    QVariantList m_appPairs;

    qreal m_stageW = 1440.0;
    qreal m_stageH = 900.0;
    qreal m_topInset = 56.0;
    qreal m_bottomInset = 18.0;

    qreal m_imeInsetHeight = 0.0;
    QString m_imeMode = QStringLiteral("resize");
    qreal m_imePanOffset = 0.0;
    QRectF m_cursorRect;

    bool m_displayOn = true;
    bool m_pendingGoHome = false;
    quint64 m_waylandConfigureCount = 0;
    quint64 m_taskIdSeq = 0;
    quint64 m_launchTokenSeq = 0;
    qint64 m_pendingLaunchTtlMs = 8000;
    QSet<QString> m_allocatedTaskIds;
    QList<PendingLaunch> m_pendingLaunches;
    LifecycleHooks m_hooks;
    QTimer m_lifecycleTimer;
};

} // namespace naomi::compositor
