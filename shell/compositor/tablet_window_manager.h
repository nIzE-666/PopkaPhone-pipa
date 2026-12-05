#pragma once

#include <QHash>
#include <QList>
#include <QObject>
#include <QRectF>
#include <QString>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>

#include <functional>

namespace naomi::compositor {

// Unified tablet task & window manager for Priliv shell:
// - Manages built-in (Files, Terminal, Settings, Preview), external Wayland/Linux
//   (Browser naomi-web, Telegram, Stream Tube, Camera, DeepSeek, .desktop), and Waydroid tasks.
// - Supports Fullscreen, Split-Screen (50/50, 70/30, 30/70 with min-size guard; horizontal in
//   landscape, vertical in portrait), and Floating / PiP with corner snapping & edge parking.
// - Manages per-app cgroup.freeze lifecycle (background freeze after 15 s unless audio-active
//   or whitelisted, mandatory synchronous unfreeze before show/close/exit) + PSI memory watchdog.
// - Computes IME adjustResize / adjustPan geometry from KeyboardContext inset & cursor rect.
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
    Q_PROPERTY(qreal imeInsetHeight READ imeInsetHeight NOTIFY imeChanged)
    Q_PROPERTY(QString imeMode READ imeMode WRITE setImeMode NOTIFY imeChanged)       // "resize" | "pan"
    Q_PROPERTY(qreal imePanOffset READ imePanOffset NOTIFY imeChanged)
    Q_PROPERTY(qreal availableStageHeight READ availableStageHeight NOTIFY imeChanged)
    Q_PROPERTY(bool activeImmersive READ activeImmersive NOTIFY stageChanged)
    Q_PROPERTY(QVariantList tasks READ tasks NOTIFY tasksChanged)
    Q_PROPERTY(int taskCount READ taskCount NOTIFY tasksChanged)

public:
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

    qreal imeInsetHeight() const { return m_imeInsetHeight; }
    QString imeMode() const { return m_imeMode; }
    void setImeMode(const QString &mode);
    qreal imePanOffset() const { return m_imePanOffset; }
    qreal availableStageHeight() const;
    bool activeImmersive() const;

    QVariantList tasks() const;
    int taskCount() const { return m_tasks.size(); }

    // Task registration & state updates
    Q_INVOKABLE void registerTask(const QString &id, const QString &appId, const QString &title,
                                  const QString &kind, const QString &icon, const QString &accent,
                                  qint64 pid = -1, int minWidth = 320, int minHeight = 280);
    Q_INVOKABLE void updateTaskTitle(const QString &id, const QString &title);
    Q_INVOKABLE void updateTaskPid(const QString &id, qint64 pid);
    Q_INVOKABLE void setTaskImmersive(const QString &id, bool immersive);
    Q_INVOKABLE void setTaskKeepAwake(const QString &id, bool keepAwake);
    Q_INVOKABLE void unregisterTask(const QString &id);

    // Navigation & window layout actions
    Q_INVOKABLE void activateTask(const QString &id);
    Q_INVOKABLE void showHome();
    Q_INVOKABLE void openRecents();
    Q_INVOKABLE void closeRecents();

    Q_INVOKABLE bool assignSplit(const QString &id, const QString &side); // "primary"|"left" or "secondary"|"right"
    Q_INVOKABLE void swapSplit();
    Q_INVOKABLE void exitSplit(const QString &keepSide = QStringLiteral("primary"));
    Q_INVOKABLE qreal snapSplitRatio(qreal rawRatio);

    Q_INVOKABLE void openFloating(const QString &id);
    Q_INVOKABLE void closeFloating();
    Q_INVOKABLE void promoteFloatingToFullscreen();
    Q_INVOKABLE void moveFloating(qreal x, qreal y, qreal w, qreal h);
    Q_INVOKABLE QRectF snapFloatingToCorner(qreal x, qreal y, qreal vx, qreal vy);
    Q_INVOKABLE void undockFloating();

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

    // Process lifecycle
    void onProcessExited(qint64 pid);
    Q_INVOKABLE void unfreezeAll();

signals:
    void stageChanged();
    void floatingChanged();
    void imeChanged();
    void tasksChanged();
    void closeTaskRequested(const QString &id, qint64 pid, const QString &kind);
    void psiEvictionNotice(const QString &title);

private:
    struct Task {
        QString id;
        QString appId;
        QString title;
        QString kind;    // builtin | web | term | linux | android | game
        QString icon;
        QString accent;
        qint64 pid = -1;
        quint64 mruOrder = 0;
        qint64 backgroundSinceMs = 0;
        int minWidth = 320;
        int minHeight = 280;
        bool minimized = false;
        bool frozen = false;
        bool keepAwake = false;
        bool immersive = false;
    };

    int indexOfTask(const QString &id) const;
    QString slotOfTask(const QString &id) const;
    bool canFitSplit(const Task &a, const Task &b) const;
    void clampFloatingRect();
    void recomputeImePan();
    void ensureUnfrozen(Task &t);
    void updateOomPriorities();
    void evaluateBackgroundFreeze();
    void checkMemoryPressure();

    static constexpr qint64 kFreezeDelayMs = 15000;     // 15 s background -> freeze
    static constexpr double kPsiPressureThreshold = 25.0; // some avg10 > 25%
    static constexpr qint64 kMemAvailableFloorKb = 450 * 1024; // 450 MB

    QList<Task> m_tasks;
    quint64 m_mruSeq = 0;

    QString m_stageMode = QStringLiteral("home"); // home | fullscreen | split | recents
    QString m_prevStageMode = QStringLiteral("home");
    QString m_activeTaskId;
    QString m_primaryTaskId;
    QString m_secondaryTaskId;
    QString m_floatingTaskId;
    qreal m_splitRatio = 0.5;

    QRectF m_floatingRect {980.0, 96.0, 400.0, 560.0};
    int m_floatingDockedEdge = 0;

    qreal m_stageW = 1440.0;
    qreal m_stageH = 900.0;
    qreal m_topInset = 56.0;
    qreal m_bottomInset = 24.0;

    qreal m_imeInsetHeight = 0.0;
    QString m_imeMode = QStringLiteral("resize");
    qreal m_imePanOffset = 0.0;
    QRectF m_cursorRect;

    bool m_displayOn = true;
    LifecycleHooks m_hooks;
    QTimer m_lifecycleTimer;
};

} // namespace naomi::compositor
