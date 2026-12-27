// Планшетная оболочка «Прилив» (Концепт №1 для Xiaomi Pad 6, 1440×900 / 900×1440 dp).
// Интегрирует C++ ядро тача/жестов/пружин (naomiTouch, naomiGesture, naomiSprings,
// naomiRotation, naomiWM, naomiTabletBridge) и живые окна (Файлы, Браузер, Терминал,
// Настройки, Linux, Android Waydroid, Игры, Просмотр) с безопасным откатом на Desktop.qml.
import QtQuick
import QtCore
import Naomi.Ui as Ui
import Popka.Ui
import Naomi.Tablet
import "../desktop"
import "../desktop/android"
import "../desktop/files"
import "../desktop/game"
import "../desktop/preview"
import "../desktop/settings"
import "../desktop/term"
import "../desktop/web"

Item {
    id: shell
    width: 1440
    height: 900
    x: parent ? (parent.width - width) / 2 : 0
    y: parent ? (parent.height - height) / 2 : 0
    rotation: naomiRotation ? naomiRotation.visualRotation : naomiDisplay.sceneRotation
    scale: naomiRotation ? naomiRotation.transitionScale : 1.0
    opacity: naomiRotation ? naomiRotation.crossfadeOpacity : 1.0
    transformOrigin: Item.Center

    readonly property bool portrait: width < height
    readonly property string stageMode: naomiWM ? naomiWM.stageMode : "home"
    readonly property bool hasActiveStage: (stageMode === "fullscreen" || stageMode === "split")
                                           && naomiWM && naomiWM.primaryTaskId !== ""
    readonly property bool recentsOpen: stageMode === "recents"

    property bool quickSettingsOpen: false
    property bool notificationsOpen: false
    property bool drawerOpen: false
    property bool spotlightOpen: false
    property bool dropShelfOpen: false
    property bool livePopoverOpen: false
    property bool dockPeeking: false
    property bool confirmOneUiOpen: false
    readonly property bool secondDisplayOpen: naomiWM !== null
        && ((shell.hasActiveStage && (naomiWM.primaryTaskId === "popkalink" || naomiWM.secondaryTaskId === "popkalink"))
            || naomiWM.floatingTaskId === "popkalink")
    property bool pendingGoHome: false
    property bool pendingOcrShot: false
    property bool settingsLoaded: false
    property bool keyboardBuilt: false

    // Drag-to-Split состояние перетаскивания иконки из дока
    property string dragSplitAppId: ""
    property string dragSplitTitle: ""
    property string dragSplitZone: ""
    property string pendingDropZone: ""
    property string pendingPairSecondary: ""
    property real pendingPairRatio: 0.5
    property var windowThumbnails: ({})  // taskId -> LastFrameCache grabToImage URL
    property string pendingTermCommand: ""
    property int pendingTermAttempts: 0
    Timer {
        id: pendingTermTimer
        interval: 220
        repeat: true
        onTriggered: {
            if (!shell.pendingTermCommand) {
                stop()
                return
            }
            if (shell.termWindow && shell.termWindow.view && naomiTerm.tabs.length > 0) {
                const cmd = shell.pendingTermCommand
                shell.pendingTermCommand = ""
                shell.pendingTermAttempts = 0
                stop()
                shell.termWindow.view.sendRaw(cmd + "\n")
                return
            }
            if (++shell.pendingTermAttempts >= 25) {
                shell.pendingTermCommand = ""
                shell.pendingTermAttempts = 0
                stop()
            }
        }
    }

    // Общее время для строки состояния и часов домашнего экрана (раз в секунду только при секундах)
    property date now: new Date()
    Timer {
        interval: uiSettings.clockSeconds ? 1000 : 15000
        running: naomiPower.displayOn
        repeat: true
        triggeredOnStart: true
        onTriggered: shell.now = new Date()
    }
    Connections {
        target: naomiPower
        function onDisplayOnChanged() {
            if (naomiPower.displayOn)
                shell.now = new Date()
        }
    }
    Connections {
        target: naomiStream
        function onConnectedChanged() {
            if (naomiStream.connected)
                shell.now = new Date()
        }
    }

    // ---------- Общие Settings (те же конфиги, что и в legacy Desktop.qml) ----------
    Settings {
        id: mouseSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/mouse.conf"
        category: "mouse"
        property int speed: 50
        property int accel: 1
        property bool natural: false
        property int lines: 3
        property bool smooth: true
        property int soft: 130
        property bool wheelAccel: false
    }
    Binding {
        target: naomiStream
        property: "mouse"
        when: shell.settingsLoaded
        delayed: true
        value: ({ speed: mouseSettings.speed, accel: mouseSettings.accel, natural: mouseSettings.natural,
                  lines: mouseSettings.lines, smooth: mouseSettings.smooth, soft: mouseSettings.soft,
                  wheelAccel: mouseSettings.wheelAccel })
    }

    Settings {
        id: touchSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/trackpad.conf"
        category: "trackpad"
        property int speed: 50
        property int accel: 1
        property bool tap: true
        property int right: 1
        property int drag: 1
        property int hold: 700
        property bool natural: true
        property int sspeed: 50
        property int inertia: 1
        property bool pinch: true
        property int jitter: 1
        property bool palm: true
        property bool typing: true
        property bool pin: true
        property int swSide: 1
        property int swUp: 1
        property int swDown: 0
    }
    Binding {
        target: naomiStream
        property: "trackpad"
        when: shell.settingsLoaded
        delayed: true
        value: ({ speed: touchSettings.speed, accel: touchSettings.accel, tap: touchSettings.tap, right: touchSettings.right,
                  drag: touchSettings.drag, hold: touchSettings.hold, natural: touchSettings.natural,
                  sspeed: touchSettings.sspeed, inertia: touchSettings.inertia, pinch: touchSettings.pinch,
                  jitter: touchSettings.jitter, palm: touchSettings.palm, typing: touchSettings.typing,
                  pin: touchSettings.pin, swSide: touchSettings.swSide, swUp: touchSettings.swUp,
                  swDown: touchSettings.swDown,
                  show: false })
    }

    Settings {
        id: screenSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/screen.conf"
        category: "screen"
        property int deskWidth: 1600
        property int sharp: 2
        property int hz: 60
        property bool clock: true
        property int clockX: 275
        property int clockY: 378
        property int sleep: 1800
        property bool dim: false
        property int dimLevel: 10
        property bool wakeMove: false
        property string monitor: ""
        property int exitAfter: 0
        property int touchScrollSpeed: 35
        property int tabletTouchScrollPercent: 100
    }
    Binding {
        target: naomiStream
        property: "screen"
        when: shell.settingsLoaded
        delayed: true
        value: ({ width: screenSettings.deskWidth, sharp: screenSettings.sharp, hz: screenSettings.hz,
                  clock: screenSettings.clock, clockX: screenSettings.clockX, clockY: screenSettings.clockY,
                  exit: screenSettings.exitAfter,
                  sleep: screenSettings.sleep, dim: screenSettings.dim, dimLevel: screenSettings.dimLevel,
                  wakeMove: screenSettings.wakeMove })
    }

    Settings {
        id: uiSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/interface.conf"
        category: "interface"
        property bool clock24h: true
        property bool clockSeconds: false
        property int dateFormat: 1
        property real nightFilter: 0.0
        property int extraKeysMode: 0
        property bool reducedMotion: false
    }

    Settings {
        id: termSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/term.conf"
        category: "term"
        property bool panel: false
        property bool maximized: true
        property rect window: Qt.rect(0, 0, 0, 0)
        property int fontSize: 15
    }

    Settings {
        id: padSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/gamepad.conf"
        category: "gamepad"
        property string appearGame: ""
        property bool goneClose: false
    }

    Settings {
        id: webSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/web.conf"
        category: "web"
        property bool panel: false
        property bool maximized: true
        property rect window: Qt.rect(0, 0, 0, 0)
    }

    Settings {
        id: gameSettings
        location: StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/naomi/desktop/game.conf"
        category: "game"
        property bool panel: false
        property bool maximized: true
        property rect window: Qt.rect(0, 0, 0, 0)
        property string last: ""
    }
    readonly property string lastGame: gameSettings.last

    Binding { target: ThemePriliv; property: "reducedMotion"; value: uiSettings.reducedMotion }
    Binding { target: naomiSprings; property: "reducedMotion"; value: uiSettings.reducedMotion }
    Binding {
        target: naomiStream
        property: "wallpaper"
        value: String(naomiFiles.desktopWallpaper) || "none"
    }
    Binding {
        target: naomiKeyboard
        property: "suppressAutoShow"
        when: naomiKeyboard !== null
        value: naomiSystemTools.hardwareKeyboard
    }

    // ---------- Автоповорот, автояркость и контекстная кнопка поворота (Android 14) ----------
    readonly property bool watchOrientation: naomiPhone.available && naomiPower.displayOn
    readonly property bool watchLight: naomiPhone.available && naomiPower.displayOn && naomiPower.autoBrightness
    function syncSensorWatch() {
        if (!naomiPhone.available)
            return
        const list = []
        if (watchOrientation) list.push("orientation")
        if (watchLight) list.push("light")
        naomiPhone.sensors.call("Watch", [list])
    }
    onWatchOrientationChanged: syncSensorWatch()
    onWatchLightChanged: syncSensorWatch()
    Binding {
        target: naomiPower
        property: "ambientLux"
        when: shell.watchLight
        value: naomiPhone.sensors.light
    }
    readonly property int sensedRotation: {
        if (!watchOrientation)
            return -1
        switch (naomiPhone.sensors.orientation) {
        case "top-up": return 0
        case "right-up": return 90
        case "bottom-up": return 180
        case "left-up": return 270
        default: return -1
        }
    }
    onSensedRotationChanged: {
        if (sensedRotation < 0 || sensedRotation === naomiDisplay.sceneRotation) {
            rotateDelay.stop()
            if (naomiRotation)
                naomiRotation.dismissSuggestion()
            return
        }
        if (naomiDisplay.autoRotate) {
            rotateDelay.restart()
        } else if (naomiRotation) {
            naomiRotation.suggestOrientation(sensedRotation)
        }
    }
    Timer {
        id: rotateDelay
        interval: 420
        onTriggered: {
            if (naomiDisplay.autoRotate && shell.sensedRotation >= 0)
                naomiDisplay.sceneRotation = shell.sensedRotation
        }
    }

    // ---------- Пружины интерфейса «Прилив» ----------
    SpringValue {
        id: quickRevealSpring
        response: 0.28
        dampingRatio: 0.94
        reducedMotion: ThemePriliv.reducedMotion
        target: shell.quickSettingsOpen ? 1.0 : 0.0
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: notifRevealSpring
        response: 0.28
        dampingRatio: 0.94
        reducedMotion: ThemePriliv.reducedMotion
        target: shell.notificationsOpen ? 1.0 : 0.0
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: drawerRevealSpring
        response: 0.28
        dampingRatio: 0.92
        reducedMotion: ThemePriliv.reducedMotion
        target: shell.drawerOpen ? 1.0 : 0.0
    }
    SpringValue {
        id: recentsRevealSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        target: shell.recentsOpen ? 1.0 : 0.0
    }
    SpringValue {
        id: dockRevealSpring
        response: 0.28
        dampingRatio: 0.92
        reducedMotion: ThemePriliv.reducedMotion
        target: (!shell.hasActiveStage || shell.dockPeeking || shell.recentsOpen) && !shell.drawerOpen ? 1.0 : 0.0
        Component.onCompleted: jumpTo(1.0)
    }

    // Пружины 1:1 жеста «Домой», Quick-Switch и Predictive Back 2.0
    SpringValue {
        id: backPeekXSpring
        response: 0.24
        dampingRatio: 0.90
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(0.0)
    }
    SpringValue {
        id: backPeekScaleSpring
        response: 0.24
        dampingRatio: 0.90
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(1.0)
    }
    SpringValue {
        id: homeScaleSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(1.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeOffsetXSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(0.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeOffsetYSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(0.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeRadiusSpring
        response: 0.28
        dampingRatio: 0.92
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(0.0)
    }
    SpringValue {
        id: stageOpacitySpring
        response: 0.24
        dampingRatio: 0.94
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(1.0)
        onRunningChanged: shell.syncGestureSettling()
        onSettled: (val) => {
            if (shell.pendingGoHome && val <= 0.02) {
                shell.pendingGoHome = false
                if (naomiWM)
                    naomiWM.showHome()
                shell.resetStageGestureSprings(true)
            }
        }
    }

    function syncGestureSettling() {
        if (!naomiGesture)
            return
        const moving = homeScaleSpring.running || homeOffsetXSpring.running || homeOffsetYSpring.running
                       || stageOpacitySpring.running || quickRevealSpring.running || notifRevealSpring.running
        naomiGesture.notifySettling(moving)
    }

    function resetStageGestureSprings(snap) {
        if (snap) {
            homeScaleSpring.jumpTo(1.0)
            homeOffsetXSpring.jumpTo(0.0)
            homeOffsetYSpring.jumpTo(0.0)
            homeRadiusSpring.jumpTo(0.0)
            stageOpacitySpring.jumpTo(1.0)
            backPeekXSpring.jumpTo(0.0)
            backPeekScaleSpring.jumpTo(1.0)
        } else {
            homeScaleSpring.target = 1.0
            homeOffsetXSpring.target = 0.0
            homeOffsetYSpring.target = 0.0
            homeRadiusSpring.target = 0.0
            stageOpacitySpring.target = 1.0
            backPeekXSpring.target = 0.0
            backPeekScaleSpring.target = 1.0
        }
    }

    function closeAllOverlays() {
        quickSettingsOpen = false
        notificationsOpen = false
        drawerOpen = false
        spotlightOpen = false
        dropShelfOpen = false
        livePopoverOpen = false
        dockPeeking = false
        confirmOneUiOpen = false
        stage.closePopovers()
        shotSelect.cancel()
        webMenu.close()
        termMenu.close()
        bookmarks.close()
    }

    // Синхронизация контекста системного распознавателя жестов
    Binding { target: naomiGesture; property: "hasActiveWindow"; when: naomiGesture !== null; value: shell.hasActiveStage }
    Binding {
        target: naomiGesture
        property: "overlayOpen"
        when: naomiGesture !== null
        value: shell.quickSettingsOpen || shell.notificationsOpen || shell.drawerOpen
               || shell.spotlightOpen || shell.dropShelfOpen || shell.livePopoverOpen
               || shell.confirmOneUiOpen || stage.hasOpenPopover || shotSelect.selecting
               || (shell.preview !== null && shell.preview.isOpen)
    }
    Binding {
        target: naomiGesture
        property: "keyboardVisible"
        when: naomiGesture !== null
        value: naomiKeyboard !== null && naomiKeyboard.visible
    }
    Binding { target: naomiGesture; property: "recentsOpen"; when: naomiGesture !== null; value: shell.recentsOpen }
    Binding {
        target: naomiGesture
        property: "immersiveMode"
        when: naomiGesture !== null && naomiWM !== null
        value: naomiWM.activeImmersive
    }

    // Обработка всех системных жестов из C++ FSM (SystemGestureRecognizer)
    Connections {
        target: naomiGesture
        function onGestureInterrupted() {
            // Завершаем/возвращаем пружины к логическим целям, чтобы случайный тап не замораживал сцену или шторку в воздухе.
            if (shell.pendingGoHome) {
                shell.pendingGoHome = false
                if (naomiWM)
                    naomiWM.showHome()
                shell.resetStageGestureSprings(true)
            } else {
                shell.resetStageGestureSprings(false)
            }
            quickRevealSpring.target = shell.quickSettingsOpen ? 1.0 : 0.0
            notifRevealSpring.target = shell.notificationsOpen ? 1.0 : 0.0
            shell.syncGestureSettling()
        }
        function onHomeDragStarted() {
            shell.pendingGoHome = false
            shell.closeAllOverlays()
            homeScaleSpring.interrupt()
            homeOffsetXSpring.interrupt()
            homeOffsetYSpring.interrupt()
            homeRadiusSpring.interrupt()
            stageOpacitySpring.jumpTo(1.0)
        }
        function onHomeDragUpdated(dx, dy, progress, cornerRadius, scaleVal) {
            homeScaleSpring.dragTo(scaleVal)
            homeOffsetXSpring.dragTo(dx * 0.22)
            homeOffsetYSpring.dragTo(dy * 0.42)
            homeRadiusSpring.dragTo(cornerRadius)
        }
        function onRecentsHoldTriggered() {
            shell.pendingGoHome = false
            shell.closeAllOverlays()
            if (naomiWM)
                naomiWM.openRecents()
            shell.resetStageGestureSprings(true)
        }
        function onHomeGestureFinished(toHome, toRecents, vx, vy) {
            if (toRecents) {
                shell.pendingGoHome = false
                if (naomiWM)
                    naomiWM.openRecents()
                shell.resetStageGestureSprings(true)
                shell.syncGestureSettling()
            } else if (toHome) {
                shell.pendingGoHome = true
                // RK4 Morph-to-Icon: сворачиваем окно по траектории к его иконке в доке
                const targetRect = naomiWM ? naomiWM.dockIconRectForTask(naomiWM.primaryTaskId)
                                           : Qt.rect(shell.width / 2 - 28, shell.height - 80, 56, 56)
                const tx = ((targetRect.x + targetRect.width * 0.5) - shell.width * 0.5) * 0.52
                const ty = ((targetRect.y + targetRect.height * 0.5) - shell.height * 0.5) * 0.42
                homeScaleSpring.releaseTo(0.32, -1.0)
                homeOffsetXSpring.releaseTo(tx, vx * 0.16)
                homeOffsetYSpring.releaseTo(ty, vy * 0.20)
                homeRadiusSpring.releaseTo(36, 0)
                stageOpacitySpring.releaseTo(0.0, -3.2)
                shell.syncGestureSettling()
            } else {
                shell.pendingGoHome = false
                homeScaleSpring.releaseTo(1.0, 0)
                homeOffsetXSpring.releaseTo(0, vx * 0.2)
                homeOffsetYSpring.releaseTo(0, vy * 0.2)
                homeRadiusSpring.releaseTo(0, 0)
                stageOpacitySpring.releaseTo(1.0, 0)
                shell.syncGestureSettling()
            }
        }
        function onQuickSwitchUpdated(dx, progress) {
            shell.pendingGoHome = false
            homeOffsetXSpring.dragTo(dx * 0.55)
            homeScaleSpring.dragTo(1.0 - Math.min(0.06, Math.abs(progress) * 0.06))
            homeRadiusSpring.dragTo(Math.min(24, Math.abs(progress) * 24))
        }
        function onQuickSwitchFinished(direction, vx) {
            if (direction !== 0 && naomiWM) {
                const nextId = naomiWM.quickSwitchTarget(direction)
                if (nextId !== "") {
                    naomiWM.activateTask(nextId, true)
                    homeOffsetXSpring.jumpTo(-direction * 140)
                }
            }
            homeOffsetXSpring.releaseTo(0, vx * 0.18)
            homeScaleSpring.releaseTo(1.0, 0)
            homeRadiusSpring.releaseTo(0, 0)
            stageOpacitySpring.releaseTo(1.0, 0)
            shell.syncGestureSettling()
        }
        function onBackDragUpdated(side, progress, y, triggered) {
            const hasFloatingOnly = naomiWM !== null && naomiWM.floatingTaskId !== ""
            if ((shell.hasActiveStage || hasFloatingOnly)
                && !shell.quickSettingsOpen && !shell.notificationsOpen
                && !shell.drawerOpen && !shell.spotlightOpen && !shell.dropShelfOpen
                && !shell.confirmOneUiOpen && !stage.hasOpenPopover && !shotSelect.selecting) {
                // Контекстный Predictive Back 2.0: глубже показываем Home только если Back уйдёт на рабочий стол
                const activeId = naomiWM ? naomiWM.activeTaskId : ""
                const activeApp = naomiWM ? naomiWM.taskAppId(activeId) : ""
                const prof = (typeof naomiProfiles !== "undefined" && naomiProfiles && activeApp)
                             ? naomiProfiles.profileFor(activeApp) : null
                const strategy = prof ? String(prof.backStrategy || "home") : "home"
                let goesHome = (strategy === "home")
                if (strategy === "qml_pop" && activeId === "files")
                    goesHome = !(shell.filesWindow && shell.filesWindow.backStack && shell.filesWindow.backStack.length > 0)
                else if (strategy === "web_history" || activeId === "web")
                    goesHome = !(web.activeTab && web.activeTab.canGoBack)
                backPeekXSpring.dragTo((side < 0 ? 1 : -1) * progress * (goesHome ? 42 : 18))
                backPeekScaleSpring.dragTo(1.0 - progress * (goesHome ? 0.055 : 0.018))
            }
        }
        function onBackDragCanceled() {
            backPeekXSpring.releaseTo(0, 0)
            backPeekScaleSpring.releaseTo(1.0, 0)
        }
        function onEdgeBackCompleted() {
            backPeekXSpring.releaseTo(0, 0)
            backPeekScaleSpring.releaseTo(1.0, 0)
        }
        function onShadeStarted(side) {
            if (side === "right") {
                shell.notificationsOpen = false
                shell.drawerOpen = false
                quickRevealSpring.interrupt()
            } else {
                shell.quickSettingsOpen = false
                shell.drawerOpen = false
                notifRevealSpring.interrupt()
            }
        }
        function onShadeUpdated(side, progress, dy) {
            if (side === "right")
                quickRevealSpring.dragTo(progress)
            else
                notifRevealSpring.dragTo(progress)
        }
        function onShadeFinished(side, open, vy) {
            if (side === "right") {
                shell.quickSettingsOpen = open
                quickRevealSpring.releaseTo(open ? 1.0 : 0.0, vy / 360.0)
            } else {
                shell.notificationsOpen = open
                notifRevealSpring.releaseTo(open ? 1.0 : 0.0, vy / 360.0)
            }
        }
        function onSmartBackHideKeyboard() {
            Qt.inputMethod.hide()
        }
        function onSmartBackCloseOverlay() {
            if (shotSelect.selecting) {
                shotSelect.cancel()
            } else if (shell.confirmOneUiOpen) {
                shell.confirmOneUiOpen = false
            } else if (shell.spotlightOpen) {
                shell.spotlightOpen = false
            } else if (shell.dropShelfOpen) {
                shell.dropShelfOpen = false
            } else if (shell.livePopoverOpen) {
                shell.livePopoverOpen = false
            } else if (stage.hasOpenPopover) {
                stage.closePopovers()
            } else if (shell.quickSettingsOpen) {
                shell.quickSettingsOpen = false
            } else if (shell.notificationsOpen) {
                shell.notificationsOpen = false
            } else if (shell.drawerOpen) {
                shell.drawerOpen = false
            } else if (shell.recentsOpen && naomiWM) {
                naomiWM.closeRecents()
            } else if (shell.preview && shell.preview.isOpen) {
                shell.preview.hide()
            } else {
                shell.closeAllOverlays()
            }
        }
        function onSmartBackWindow() {
            const activeId = naomiWM ? naomiWM.activeTaskId : ""
            const activeApp = naomiWM ? naomiWM.taskAppId(activeId) : ""
            const prof = (typeof naomiProfiles !== "undefined" && naomiProfiles && activeApp)
                         ? naomiProfiles.profileFor(activeApp) : null
            const strategy = prof ? String(prof.backStrategy || "home") : "home"
            if (shell.preview && shell.preview.isOpen) {
                shell.preview.hide()
                return
            }
            if (strategy === "qml_pop" && activeId === "files" && shell.filesWindow) {
                if (shell.filesWindow.backStack && shell.filesWindow.backStack.length > 0) {
                    shell.filesWindow.goBack()
                    return
                }
            } else if (strategy === "web_history" || activeId === "web") {
                if (web.activeTab && web.activeTab.canGoBack) {
                    naomiWeb.send({ type: "back" })
                    return
                }
            } else if (strategy === "key_alt_left") {
                naomiStream.injectKey(true, Qt.Key_Left, Qt.AltModifier, "")
                naomiStream.injectKey(false, Qt.Key_Left, Qt.AltModifier, "")
                return
            } else if (strategy === "key_escape" || strategy === "android_back") {
                naomiStream.injectKey(true, Qt.Key_Escape, Qt.NoModifier, "")
                naomiStream.injectKey(false, Qt.Key_Escape, Qt.NoModifier, "")
                return
            }
            if (naomiWM)
                naomiWM.showHome()
        }
        function onSmartBackGoHome() {
            if (naomiWM)
                naomiWM.showHome()
        }
        function onThreeFingerScreenshot() {
            shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
        }
        function onThreeFingerWorkspaceSwipe(delta) {
            if (shell.quickSettingsOpen || shell.notificationsOpen || shell.drawerOpen
                || shell.spotlightOpen || shell.dropShelfOpen || shell.confirmOneUiOpen
                || shotSelect.selecting)
                return
            if (naomiWM)
                naomiWM.stepWorkspace(delta)
        }
    }

    // ---------- Реестр окон и диспетчер приложений ----------
    property var windowMap: ({})         // taskId -> QQuickItem
    property int windowVersion: 0
    property int linuxSeq: 0
    property string pendingSplitApp: ""  // если зажали иконку в доке -> открыть сразу в Split

    property var filesWindow: null
    property var settingsWindow: null
    property var webWindow: null
    property var termWindow: null
    property var gameWindow: null
    property var secondDisplayWindow: null
    property var preview: null

    property real webPid: -1
    property real telegramPid: -1
    property real deepseekPid: -1
    property real claudePid: -1
    property real cameraPid: -1
    property real streamTubePid: -1
    property real gamePid: -1
    property var gameNow: null
    property var gameNext: null
    property string linkPending: ""

    readonly property string claudeProgram: String(StandardPaths.writableLocation(StandardPaths.HomeLocation))
                                            .replace("file://", "") + "/naomi/opt/claude-desktop/naomi-claude"
    readonly property string streamTubeProgram: String(StandardPaths.writableLocation(StandardPaths.HomeLocation))
                                                .replace("file://", "") + "/.local/bin/streamtube"

    function setWindowEntry(id, item) {
        const next = Object.assign({}, shell.windowMap)
        if (item) {
            next[id] = item
        } else {
            delete next[id]
            if (shell.windowThumbnails[id]) {
                const thumbs = Object.assign({}, shell.windowThumbnails)
                delete thumbs[id]
                shell.windowThumbnails = thumbs
            }
        }
        shell.windowMap = next
        ++shell.windowVersion
    }

    function pendingSplitMatches(taskId) {
        if (!shell.pendingSplitApp)
            return false
        if (taskId === shell.pendingSplitApp || taskId.startsWith(shell.pendingSplitApp))
            return true
        if (shell.pendingSplitApp.startsWith("linux-") && taskId.startsWith("linux:"))
            return true
        return false
    }

    function activateOrSplitTask(taskId) {
        if (!naomiWM)
            return
        if (shell.pendingDropZone !== "" && pendingSplitMatches(taskId)) {
            const zone = shell.pendingDropZone
            shell.pendingDropZone = ""
            shell.pendingSplitApp = ""
            if (naomiWM.dropAppToZone(taskId, zone))
                return
        }
        if (pendingSplitMatches(taskId)) {
            shell.pendingSplitApp = ""
            if (naomiWM.assignSplit(taskId, "secondary")) {
                if (shell.pendingPairRatio > 0.25 && shell.pendingPairRatio < 0.75) {
                    naomiWM.setSplitRatioPreset(shell.pendingPairRatio)
                    shell.pendingPairRatio = 0.5
                }
                return
            }
        }
        naomiWM.activateTask(taskId)
        if (shell.pendingPairSecondary !== "") {
            const sec = shell.pendingPairSecondary
            shell.pendingPairSecondary = ""
            Qt.callLater(() => shell.launchAppById(sec, true))
        }
    }

    function launchAppPair(pair) {
        if (!pair || !pair.primaryAppId || !pair.secondaryAppId)
            return
        shell.pendingPairSecondary = pair.secondaryAppId
        shell.pendingPairRatio = pair.ratio || 0.5
        shell.launchAppById(pair.primaryAppId, false)
    }

    // Применяем per-app профиль (VRR Hz + IME strategy) при смене активного окна или профиля
    function applyActiveAppProfile() {
        if (!naomiWM || typeof naomiProfiles === "undefined" || !naomiProfiles)
            return
        if (!shell.hasActiveStage) {
            naomiDisplay.setAppRefreshOverride(0)
            naomiWM.imeMode = "resize"
            return
        }
        const tid = naomiWM.activeTaskId || naomiWM.primaryTaskId
        const aid = naomiWM.taskAppId(tid)
        if (!aid) {
            naomiDisplay.setAppRefreshOverride(0)
            naomiWM.imeMode = "resize"
            return
        }
        const p = naomiProfiles.profileFor(aid)
        naomiDisplay.setAppRefreshOverride(p.targetVrrHz || 0)
        naomiWM.imeMode = p.imeStrategy || "resize"
    }

    // Живое применение изменённых профилей (touchMode, scrollMultiplier, keepAwake, supportsSplit) ко всем открытым окнам
    function applyAllLiveAppProfiles() {
        if (!naomiWM || typeof naomiProfiles === "undefined" || !naomiProfiles)
            return
        const tasks = naomiWM.tasks || []
        for (const t of tasks) {
            const p = naomiProfiles.profileFor(t.appId || t.id, t.title || "")
            const w = shell.windowMap[t.id]
            if (w) {
                if (w.scrollMultiplier !== undefined && p.scrollMultiplier !== undefined)
                    w.scrollMultiplier = p.scrollMultiplier
                if (w.surfaceItem)
                    w.surfaceItem.touchMode = p.touchMode ? p.touchMode : (p.nativeTouch ? "native" : "auto")
            }
            const supportsSplit = p.supportsSplit !== undefined ? !!p.supportsSplit : (t.kind !== "game")
            const supportsPip = (p.appId === "streamtube" || p.appId === "popkalink" || p.appId === "web")
            naomiWM.updateTaskProfile(t.id, p.appId || t.appId, p.icon || t.icon, p.accent || t.accent,
                                      !!p.keepAwake, supportsSplit, supportsPip,
                                      p.preferredFloatWidth || 440, p.preferredFloatHeight || 560)
        }
    }

    // Синхронизация каталога приложений и задач для OmniSpotlight
    function syncOmniCatalog() {
        if (typeof naomiOmniSearch === "undefined" || !naomiOmniSearch)
            return
        const list = []
        for (const b of appDrawer.builtinEntries) {
            const bp = (typeof naomiProfiles !== "undefined" && naomiProfiles) ? naomiProfiles.profileFor(b.appId) : null
            list.push({
                appType: "builtin",
                appId: b.appId,
                title: b.title,
                subtitle: b.subtitle,
                icon: b.icon,
                accent: b.tint,
                canSplit: bp && bp.supportsSplit !== undefined ? !!bp.supportsSplit : (b.appId !== "camera")
            })
        }
        for (const a of (naomiSystemTools.linuxApps || [])) {
            list.push({
                appType: "linux",
                app: a,
                title: a.name || a.id,
                subtitle: a.terminal ? "CLI · Linux" : "Приложение Linux",
                icon: a.terminal ? "terminal" : "apps",
                accent: "#9CDBFF",
                canSplit: true
            })
        }
        if (naomiAndroid.installed) {
            for (const a of (naomiAndroid.apps || [])) {
                list.push({
                    appType: "android",
                    pkg: a.pkg,
                    title: a.name || a.pkg,
                    subtitle: "Android (Waydroid)",
                    icon: "android",
                    accent: "#7DE0B7",
                    canSplit: true
                })
            }
        }
        for (const g of (naomiGames.games || [])) {
            list.push({
                appType: "game",
                game: g,
                title: g.name,
                subtitle: "Игра · " + (g.label || g.system || ""),
                icon: "sports_esports",
                accent: "#FFD28B",
                canSplit: false
            })
        }
        naomiOmniSearch.setAppsCatalog(list)
        if (naomiWM)
            naomiOmniSearch.setOpenTasks(naomiWM.tasks || [])
    }

    function executeOmniResult(item, inSplit) {
        shell.spotlightOpen = false
        if (!item) return
        const kind = item.kind || ""
        if (kind === "calc") {
            naomiSystemTools.copyClipboard(String(item.payload || ""))
            volumeOsd.showMessage("КАЛЬКУЛЯТОР", "СКОПИРОВАНО", String(item.payload || ""))
            return
        }
        if (kind === "cmd") {
            const cmd = String(item.payload || "")
            shell.activateTerm()
            if (cmd !== "") {
                shell.pendingTermCommand = cmd
                shell.pendingTermAttempts = 0
                pendingTermTimer.restart()
            }
            return
        }
        if (kind === "task") {
            if (naomiWM) {
                if (inSplit) naomiWM.assignSplit(String(item.payload), "secondary")
                else naomiWM.activateTask(String(item.payload))
            }
            return
        }
        if (kind === "file") {
            const fp = String(item.payload || "")
            if (naomiPreview.previewable(fp))
                shell.openPreview(null, fp)
            else
                shell.openFiles(fp.substring(0, fp.lastIndexOf("/")))
            return
        }
        if (kind === "action") {
            const act = String(item.payload || "")
            if (act === "hz:144") naomiDisplay.setRefresh(144)
            else if (act === "hz:120") naomiDisplay.setRefresh(120)
            else if (act === "hz:60") naomiDisplay.setRefresh(60)
            else if (act === "profile:eco") naomiSystemTools.setPowerProfile("eco")
            else if (act === "profile:balanced") naomiSystemTools.setPowerProfile("balanced")
            else if (act === "profile:performance") naomiSystemTools.setPowerProfile("performance")
            else if (act === "night:toggle") uiSettings.nightFilter = uiSettings.nightFilter > 0.05 ? 0.0 : 0.35
            else if (act === "popkalink:open") shell.openSecondDisplay()
            else if (act.startsWith("settings:")) shell.openSettings(act.substring(9))
            else if (act === "action:screenshot") shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
            else if (act === "action:area_shot" && !naomiShot.busy) shotSelect.begin(false)
            else if (act === "action:ocr" && !naomiShot.busy) shotSelect.begin(true)
            else if (act === "action:keyboard") shell.toggleKeyboard()
            else if (act === "action:rotate") naomiDisplay.toggleOrientation()
            else if (act === "action:recents" && naomiWM) naomiWM.openRecents()
            return
        }
        if (kind === "app") {
            if (item.appType === "builtin")
                shell.launchAppById(item.appId, inSplit)
            else if (item.appType === "linux")
                shell.launchLinuxApp(item.app, inSplit)
            else if (item.appType === "android")
                shell.activateAndroid(item.pkg, inSplit)
            else if (item.appType === "game")
                shell.activateGame(item.game)
        }
    }

    // Состояние иконок в доке (0 = закрыто, 0.5 = в фоне, 1 = на экране)
    readonly property var dockOpenStates: {
        shell.windowVersion
        const tasks = naomiWM ? naomiWM.tasks : []
        const map = {}
        for (const t of tasks) {
            const st = t.slot !== "none" ? 1.0 : 0.5
            map[t.id] = Math.max(map[t.id] || 0, st)
            if (t.appId)
                map[t.appId] = Math.max(map[t.appId] || 0, st)
        }
        return map
    }

    readonly property string activeAppTitle: {
        if (!naomiWM || !shell.hasActiveStage)
            return ""
        const id = naomiWM.activeTaskId || naomiWM.primaryTaskId
        const tasks = naomiWM.tasks || []
        const t = tasks.find(o => o.id === id)
        return t ? (t.title || "") : ""
    }

    readonly property string activeAppIcon: {
        if (!naomiWM || !shell.hasActiveStage)
            return "apps"
        const id = naomiWM.activeTaskId || naomiWM.primaryTaskId
        const tasks = naomiWM.tasks || []
        const t = tasks.find(o => o.id === id)
        const key = t ? String(t.appId || t.id || "") : String(id || "")
        if (key === "files") return "folder"
        if (key === "web") return "public"
        if (key === "term") return "terminal"
        if (key === "settings") return "tune"
        if (key === "camera") return "photo_camera"
        if (key === "telegram") return "send"
        if (key === "streamtube") return "smart_display"
        if (key === "deepseek") return "auto_awesome"
        if (key === "claude") return "smart_toy"
        if (key === "popkalink") return "desktop_windows"
        if (t && t.kind === "android") return "android"
        if (t && t.kind === "game") return "sports_esports"
        return "apps"
    }

    // Универсальный запуск встроенных / закреплённых приложений из дока и каталога
    function launchAppById(appId, inSplit) {
        shell.closeAllOverlays()
        if (inSplit && shell.hasActiveStage)
            shell.pendingSplitApp = appId
        else
            shell.pendingSplitApp = ""

        if (appId === "files") {
            openFiles()
        } else if (appId === "web") {
            activateWeb()
        } else if (appId === "term") {
            activateTerm()
        } else if (appId === "settings") {
            openSettings("screen")
        } else if (appId === "camera") {
            activateCamera()
        } else if (appId === "telegram") {
            activateTelegram()
        } else if (appId === "streamtube") {
            activateStreamTube()
        } else if (appId === "deepseek") {
            activateDeepseek()
        } else if (appId === "claude") {
            activateClaude()
        } else if (appId === "popkalink") {
            openSecondDisplay()
        }
    }

    function handleWindowMinimized(taskId, w) {
        if (!w || !w.minimized || !naomiWM)
            return
        if (naomiWM.floatingTaskId === taskId) {
            naomiWM.closeFloating()
        } else if (shell.hasActiveStage && (naomiWM.primaryTaskId === taskId || naomiWM.secondaryTaskId === taskId)) {
            if (naomiWM.stageMode === "split")
                naomiWM.exitSplit(naomiWM.primaryTaskId === taskId ? "secondary" : "primary")
            else
                naomiWM.showHome()
        }
    }

    // ---------- 1. Файлы (встроенное окно) ----------
    Component { id: filesWindowComp; FilesWindow {} }
    function openFiles(location) {
        shell.closeAllOverlays()
        if (filesWindow && !filesWindow.closing) {
            if (location && typeof filesWindow.freshen === "function")
                filesWindow.freshen(location)
            activateOrSplitTask("files")
            return filesWindow
        }
        const w = filesWindowComp.createObject(stage, {
            desk: shell, area: stage, start: location || naomiFiles.home,
            x: 0, y: 0, width: stage.width, height: stage.height, maximized: true, tabletHosted: true
        })
        w.activated.connect(() => { if (naomiWM) naomiWM.activateTask("files") })
        w.minimizedChanged.connect(() => shell.handleWindowMinimized("files", w))
        w.openWindow.connect((loc) => shell.openFiles(loc))
        w.closed.connect(() => {
            if (shell.preview && shell.preview.source === w)
                shell.preview.detachSource()
            shell.filesWindow = null
            shell.setWindowEntry("files", null)
            if (naomiWM)
                naomiWM.unregisterTask("files")
            w.destroy()
        })
        filesWindow = w
        setWindowEntry("files", w)
        if (naomiWM)
            naomiWM.registerTask("files", "files", "Файлы", "builtin", "folder", "#9CDBFF", -1, 440, 320)
        activateOrSplitTask("files")
        return w
    }

    // ---------- 2. Настройки (полноэкранное окно «Прилив») ----------
    Component { id: settingsWindowComp; TabletSettingsWindow {} }
    function openSettings(section, profileAppId) {
        shell.closeAllOverlays()
        if (settingsWindow && !settingsWindow.closing) {
            if (profileAppId)
                settingsWindow.focusAppProfile(profileAppId)
            else if (section)
                settingsWindow.page = section
            activateOrSplitTask("settings")
            return
        }
        const w = settingsWindowComp.createObject(stage, {
            cfg: mouseSettings, screen: screenSettings, pad: padSettings, touch: touchSettings,
            ui: uiSettings, term: termSettings, desk: shell, area: stage,
            page: profileAppId ? "system" : (section || "screen")
        })
        w.activated.connect(() => { if (naomiWM) naomiWM.activateTask("settings") })
        w.closed.connect(() => {
            shell.settingsWindow = null
            shell.setWindowEntry("settings", null)
            if (naomiWM)
                naomiWM.unregisterTask("settings")
            w.destroy()
        })
        settingsWindow = w
        setWindowEntry("settings", w)
        if (naomiWM)
            naomiWM.registerTask("settings", "settings", "Настройки", "builtin", "tune", "#AFBDD8", -1, 480, 360)
        activateOrSplitTask("settings")
        if (profileAppId)
            w.focusAppProfile(profileAppId)
    }

    // ---------- 3. Терминал (встроенное окно + naomiTerm) ----------
    TermState {
        id: term
        onRaiseRequested: if (naomiWM && shell.termWindow) naomiWM.activateTask("term")
        onTabMenu: (id) => {
            const t = naomiTerm.tabs.find(o => o.id === id)
            if (!t) return
            termMenu.tabId = id
            termMenu.show(shell.pointer.x, shell.pointer.y, [
                { text: t.pinned ? "Открепить" : "Закрепить", tone: "on", action: "pin" },
                { text: "Переименовать", tone: "off", action: "rename" },
                { text: "Дублировать", tone: "off", action: "duplicate" },
                { text: "Закрыть вкладку", tone: "bad", action: "close" }])
        }
    }
    Component { id: termWindowComp; TermWindow {} }
    function activateTerm() {
        if (termWindow && !termWindow.closing) {
            activateOrSplitTask("term")
            return
        }
        naomiTerm.start()
        const w = termWindowComp.createObject(stage, {
            st: term, area: stage, box: Qt.rect(0, 0, stage.width, stage.height),
            maximized: true, tabletHosted: true,
            fontSize: Qt.binding(() => termSettings.fontSize),
            extraKeysMode: Qt.binding(() => uiSettings.extraKeysMode),
            panelMode: false
        })
        w.fontSizePicked.connect((sz) => { termSettings.fontSize = sz })
        w.activated.connect(() => { if (naomiWM) naomiWM.activateTask("term") })
        w.minimizedChanged.connect(() => shell.handleWindowMinimized("term", w))
        w.closed.connect(() => {
            shell.termWindow = null
            shell.setWindowEntry("term", null)
            if (naomiWM)
                naomiWM.unregisterTask("term")
            w.destroy()
        })
        w.closeClicked.connect((mods) => {
            if (mods & Qt.ShiftModifier) {
                naomiTerm.quit()
                w.close()
            } else if (naomiWM) {
                naomiWM.showHome()
            }
        })
        w.textMenu.connect(() => {
            termMenu.tabId = -1
            termMenu.show(shell.pointer.x, shell.pointer.y, [
                { text: "Копировать", tone: w.view.hasSelection ? "on" : "off", action: "copy" },
                { text: "Вставить", tone: "off", action: "paste" }])
        })
        termWindow = w
        setWindowEntry("term", w)
        if (naomiWM)
            naomiWM.registerTask("term", "term", "Терминал", "term", "terminal", "#B7A7FF", -1, 420, 280)
        activateOrSplitTask("term")
    }
    function openTerminalAt(dir) {
        activateTerm()
        naomiTerm.newTab(-1, dir || "~")
    }
    Connections {
        target: naomiTerm
        function onFinished() {
            term.renaming = -1
            if (shell.termWindow)
                shell.termWindow.close()
        }
    }

    // ---------- 4. Браузер (naomi-web) ----------
    WebState {
        id: web
        onRaiseRequested: if (naomiWM && shell.webWindow) naomiWM.activateTask("web")
        onBlurRequested: (refocus) => { if (refocus && shell.webWindow) shell.webWindow.takeFocus() }
        onTabMenu: (id) => {
            const t = web.tabs.find(o => o.id === id)
            if (!t) return
            webMenu.tabId = id
            webMenu.show(shell.pointer.x, shell.pointer.y, [
                { text: t.pinned ? "Открепить" : "Закрепить", tone: "on", action: "pin" },
                { text: "Дублировать", tone: "off", action: "duplicate" },
                { text: "Закрыть вкладку", tone: "bad", action: "close" }])
        }
    }
    Component { id: webWindowComp; WebWindow {} }
    function activateWeb() {
        if (webWindow) {
            activateOrSplitTask("web")
            return
        }
        if (webPid < 0)
            webPid = naomiApps.launch("web", naomiDesk.scale)
    }
    function openLink(url) {
        if (!naomiWeb.connected) {
            linkPending = url
            if (webPid < 0)
                webPid = naomiApps.launch("web", naomiDesk.scale)
            return
        }
        naomiWeb.send({ type: "open", url: url, newTab: true })
        if (webWindow && naomiWM)
            naomiWM.activateTask("web")
    }
    Connections {
        target: naomiWeb
        function onFullscreenChanged() {
            if (naomiWM)
                naomiWM.setTaskImmersive("web", naomiWeb.fullscreen)
        }
        function onContextMenu(tab) {
            if (!shell.webWindow || !web.tabs.some(t => t.id === tab))
                return
            webMenu.tabId = tab
            webMenu.show(shell.pointer.x, shell.pointer.y, [
                { text: "Назад", tone: "off", action: "back" },
                { text: "Вперёд", tone: "off", action: "forward" },
                { text: "Обновить", tone: "off", action: "reload" },
                { text: "Тёмная / светлая страница", tone: "off", action: "toggle-dark" }])
        }
        function onFieldRequested(text) {
            if (shell.webWindow && naomiWM)
                naomiWM.activateTask("web")
            web.focusField(text === undefined ? null : text)
        }
        function onTabsChanged() {
            if (webMenu.open && !web.tabs.some(t => t.id === webMenu.tabId))
                webMenu.close()
        }
        function onOpenRequested(url) { shell.openLink(url) }
        function onConnectedChanged() {
            if (naomiWeb.connected && shell.linkPending) {
                const url = shell.linkPending
                shell.linkPending = ""
                shell.openLink(url)
            }
        }
    }

    // ---------- 5. Камера / Telegram / Stream Tube / DeepSeek / Claude / Linux / Игры ----------
    Component {
        id: gameWindowComp
        GameWindow {
            property real scrollMultiplier: 1.0
            touchScrollSpeed: Math.max(10, Math.min(200, Math.round(screenSettings.tabletTouchScrollPercent * scrollMultiplier)))
        }
    }

    function findTaskByAppId(appId) {
        const list = naomiWM ? naomiWM.tasks : []
        const t = list.find(o => o.appId === appId)
        return t ? t.id : ""
    }

    function activateCamera() {
        const existing = findTaskByAppId("camera")
        if (existing) { activateOrSplitTask(existing); return }
        if (cameraPid < 0)
            cameraPid = naomiApps.launch("camera", naomiDesk.scale)
    }

    function activateTelegram() {
        const existing = findTaskByAppId("telegram")
        if (existing) { activateOrSplitTask(existing); return }
        if (telegramPid < 0) {
            telegramPid = naomiApps.run("telegram", "/usr/local/lib/naomi/naomi-telegram", naomiDesk.scale, [], false)
            if (telegramPid < 0 && naomiTabletBridge)
                naomiTabletBridge.pushNotification("Telegram", "Не удалось запустить", "Проверьте установку Telegram Desktop", 2, 0)
        }
    }

    function activateDeepseek() {
        const existing = findTaskByAppId("deepseek")
        if (existing) { activateOrSplitTask(existing); return }
        if (deepseekPid < 0) {
            deepseekPid = naomiApps.run("deepseek", "/usr/local/lib/naomi/naomi-deepseek", naomiDesk.scale, [], false)
            if (deepseekPid < 0 && naomiTabletBridge)
                naomiTabletBridge.pushNotification("DeepSeek", "Не удалось запустить", "Проверьте обёртку naomi-deepseek", 2, 0)
        }
    }

    function activateClaude() {
        const existing = findTaskByAppId("claude")
        if (existing) { activateOrSplitTask(existing); return }
        if (claudePid < 0)
            claudePid = naomiApps.run("claude", claudeProgram, naomiDesk.scale, [], false)
    }

    function activateStreamTube() {
        const existing = findTaskByAppId("streamtube")
        if (existing) { activateOrSplitTask(existing); return }
        if (streamTubePid >= 0)
            return
        let program = ""
        let args = []
        if (typeof naomiSystemTools !== "undefined" && naomiSystemTools
            && typeof naomiSystemTools.resolveStreamTubeBin === "function") {
            program = naomiSystemTools.resolveStreamTubeBin()
        }
        if (!program) {
            const apps = naomiSystemTools.linuxApps || []
            const match = apps.find(a => /stream.?tube/i.test(String(a.name || "")) || /stream.?tube/i.test(String(a.id || "")))
            if (match && match.program) {
                program = match.program
                args = match.args || []
            } else {
                program = streamTubeProgram
            }
        }
        streamTubePid = naomiApps.run("streamtube", program, naomiDesk.scale, args, false)
        if (streamTubePid < 0 && naomiTabletBridge) {
            naomiTabletBridge.pushNotification("Stream Tube", "Не удалось запустить",
                "Не найден исполняемый файл ~/.local/bin/streamtube", 2, 0)
        }
    }

    function launchLinuxApp(app, inSplit) {
        shell.closeAllOverlays()
        if (!app || !app.program)
            return
        if (app.terminal) {
            if (inSplit && shell.hasActiveStage)
                shell.pendingSplitApp = "term"
            openTerminalAt("~")
            return
        }
        const tag = "linux-" + (app.id || "app")
        if (inSplit && shell.hasActiveStage)
            shell.pendingSplitApp = tag
        naomiApps.run(tag, app.program, naomiDesk.scale, app.args || [], false)
    }

    function activateGame(game) {
        shell.closeAllOverlays()
        if (!game) return
        if (gamePid >= 0 && gameNow && gameNow.path === game.path && !gameNext) {
            if (gameWindow && naomiWM)
                naomiWM.activateTask("game")
            return
        }
        if (gamePid >= 0) {
            gameNext = game
            naomiApps.stop(gamePid)
            return
        }
        const args = naomiGames.command(game.path)
        if (!args.length) {
            volumeOsd.showMessage("ИГРЫ", "ЭМУЛЯТОР НЕ СОБРАН", "tools/naomi cores")
            return
        }
        gameNow = game
        gamePid = game.system === "win" ? naomiApps.run("win", "/bin/sh", naomiDesk.scale, [args[1]])
                                        : naomiApps.launch("game", naomiDesk.scale, args)
        if (gamePid < 0)
            gameNow = null
        else
            gameSettings.last = game.path
    }

    function metaForAppTag(tag, toplevel) {
        const title = (toplevel && toplevel.title) ? toplevel.title : ""
        const waylandAppId = (toplevel && toplevel.appId) ? toplevel.appId : ""
        const lookupId = tag || waylandAppId || "linux"
        if (typeof naomiProfiles !== "undefined" && naomiProfiles) {
            let p = naomiProfiles.profileFor(lookupId, title)
            if ((!p || !p.appId || p.appId === lookupId) && waylandAppId && waylandAppId !== lookupId) {
                const p2 = naomiProfiles.profileFor(waylandAppId, title)
                if (p2 && p2.appId)
                    p = p2
            }
            if (p && p.appId) {
                return {
                    appId: p.appId,
                    title: title || p.title || lookupId,
                    icon: p.icon || "apps",
                    accent: p.accent || "#9CDBFF",
                    kind: p.kind || "linux",
                    nativeTouch: !!p.nativeTouch,
                    touchMode: p.touchMode || "auto",
                    scrollMultiplier: p.scrollMultiplier !== undefined ? p.scrollMultiplier : 1.0,
                    keepAwake: !!p.keepAwake,
                    supportsSplit: p.supportsSplit !== undefined ? !!p.supportsSplit : true,
                    supportsPip: p.appId === "streamtube" || p.appId === "popkalink" || p.appId === "web",
                    preferredFloatWidth: p.preferredFloatWidth || 440,
                    preferredFloatHeight: p.preferredFloatHeight || 560
                }
            }
        }
        if (tag === "streamtube")
            return { appId: "streamtube", title: title || "Stream Tube", icon: "smart_display", accent: "#FF9CAB", kind: "linux", nativeTouch: false, touchMode: "pointer-no-fling", scrollMultiplier: 0.30, keepAwake: true, supportsSplit: true, supportsPip: true, preferredFloatWidth: 540, preferredFloatHeight: 330 }
        return { appId: lookupId, title: title || lookupId, icon: "apps", accent: "#9CDBFF", kind: "linux", nativeTouch: false, touchMode: "auto", scrollMultiplier: 1.0, keepAwake: false, supportsSplit: true, supportsPip: false, preferredFloatWidth: 440, preferredFloatHeight: 560 }
    }

    Connections {
        target: naomiApps
        function onDeskWindow(toplevel, xdgSurface) {
            const clientPid = xdgSurface && xdgSurface.surface && xdgSurface.surface.client
                              ? xdgSurface.surface.client.processId : -1
            const tag = naomiApps.deskApp(clientPid)

            // Браузер naomi-web
            if (tag === "web") {
                const webId = !shell.windowMap["web"] ? "web" : ("web:" + (++shell.linuxSeq))
                const w = webWindowComp.createObject(stage, {
                    st: web, area: stage, toplevel: toplevel, xdgSurface: xdgSurface,
                    box: Qt.rect(0, 0, stage.width, stage.height),
                    maximized: true, panelMode: false, tabletHosted: true,
                    bookmarksOpen: Qt.binding(() => bookmarks.open)
                })
                w.activated.connect(() => { if (naomiWM) naomiWM.activateTask(webId) })
                w.minimizedChanged.connect(() => shell.handleWindowMinimized(webId, w))
                w.closed.connect(() => {
                    if (shell.webWindow === w)
                        shell.webWindow = null
                    shell.setWindowEntry(webId, null)
                    if (naomiWM) naomiWM.unregisterTask(webId)
                    w.destroy()
                })
                w.starClicked.connect((x, y) => {
                    const pt = (w.area && w.area.parent) ? w.area.parent.mapToItem(shell, x, y) : Qt.point(x, y)
                    if (bookmarks.open) bookmarks.close()
                    else bookmarks.show(pt.x, pt.y)
                })
                w.downloadActivated.connect((d) => {
                    if (d.state === "completed")
                        shell.openFiles(d.path.substring(0, d.path.lastIndexOf("/")))
                    naomiWeb.send({ type: "dismiss-download", id: d.id })
                })
                if (webId === "web")
                    shell.webWindow = w
                shell.setWindowEntry(webId, w)
                if (naomiWM)
                    naomiWM.registerTask(webId, "web", "Браузер", "web", "public", "#7DE0B7",
                                         shell.webPid > 0 ? shell.webPid : clientPid, 480, 320)
                shell.activateOrSplitTask(webId)
                return
            }

            // Игры (naomi-game и Windows-игры win)
            if (tag === "game" || tag === "win") {
                const isWin = tag === "win"
                const gameId = !shell.windowMap["game"] ? "game" : ("game:" + (++shell.linuxSeq))
                const w = gameWindowComp.createObject(stage, {
                    area: stage, toplevel: toplevel, xdgSurface: xdgSurface,
                    box: Qt.rect(0, 0, stage.width, stage.height),
                    title: shell.gameNow ? shell.gameNow.name : (isWin ? "Windows" : "Игра"),
                    system: isWin ? "win" : (shell.gameNow ? shell.gameNow.system : "nes"),
                    label: isWin ? "WINDOWS" : (shell.gameNow ? shell.gameNow.label : ""),
                    maximized: true, panelMode: true, tabletHosted: true
                })
                if (w.surfaceItem) {
                    w.surfaceItem.touchMode = isWin ? "auto" : "native"
                    w.surfaceItem.hapticRequested.connect((ms) => { if (naomiHaptics) naomiHaptics.tap(ms) })
                }
                w.activated.connect(() => { if (naomiWM) naomiWM.activateTask(gameId) })
                w.closeClicked.connect(() => {
                    if (shell.gamePid >= 0) naomiApps.stop(shell.gamePid)
                    else if (toplevel) toplevel.sendClose()
                })
                w.closed.connect(() => {
                    if (shell.gameWindow === w)
                        shell.gameWindow = null
                    shell.setWindowEntry(gameId, null)
                    if (naomiWM) naomiWM.unregisterTask(gameId)
                    w.destroy()
                })
                shell.gameWindow = w
                shell.setWindowEntry(gameId, w)
                if (naomiWM) {
                    naomiWM.registerTask(gameId, isWin ? "win" : "game",
                                         shell.gameNow ? shell.gameNow.name : (isWin ? "Windows" : "Игра"),
                                         "game", isWin ? "desktop_windows" : "sports_esports", "#FFD28B",
                                         shell.gamePid > 0 ? shell.gamePid : clientPid, 360, 280)
                    naomiWM.updateTaskProfile(gameId, isWin ? "win" : "game",
                                              isWin ? "desktop_windows" : "sports_esports", "#FFD28B",
                                              !isWin, isWin, false, isWin ? 560 : 520, isWin ? 420 : 390)
                    naomiWM.setTaskImmersive(gameId, true)
                }
                shell.activateOrSplitTask(gameId)
                return
            }

            // Любое Wayland / Linux / Wine приложение (Telegram, Stream Tube, Камера, DeepSeek, Claude, .desktop)
            const meta = shell.metaForAppTag(tag, toplevel)
            const id = (meta.appId === "telegram" || meta.appId === "streamtube" || meta.appId === "camera"
                        || meta.appId === "deepseek" || meta.appId === "claude") && !shell.windowMap[meta.appId]
                       ? meta.appId : ("linux:" + (++shell.linuxSeq))
            const w = gameWindowComp.createObject(stage, {
                area: stage, toplevel: toplevel, xdgSurface: xdgSurface,
                system: tag === "win" ? "win" : "app",
                label: tag === "win" ? "WINDOWS" : "",
                glyph: meta.appId === "claude" || meta.appId === "telegram" || meta.appId === "deepseek" ? meta.appId : "monitor",
                title: Qt.binding(() => toplevel ? toplevel.title : meta.title),
                box: Qt.rect(0, 0, stage.width, stage.height),
                maximized: true,
                panelMode: true,
                alwaysMaximized: true,
                tabletHosted: true,
                naomiInput: meta.appId === "deepseek",
                scrollMultiplier: meta.scrollMultiplier !== undefined ? meta.scrollMultiplier : 1.0
            })
            if (w.surfaceItem) {
                w.surfaceItem.touchMode = meta.touchMode ? meta.touchMode : (meta.nativeTouch ? "native" : "auto")
                w.surfaceItem.hapticRequested.connect((ms) => { if (naomiHaptics) naomiHaptics.tap(ms) })
            }
            w.activated.connect(() => { if (naomiWM) naomiWM.activateTask(id) })
            w.closeClicked.connect(() => { if (toplevel) toplevel.sendClose() })
            w.closed.connect(() => {
                shell.setWindowEntry(id, null)
                if (naomiWM) naomiWM.unregisterTask(id)
                w.destroy()
            })
            const refreshLateProfile = () => {
                if (!toplevel || !w)
                    return
                const updated = shell.metaForAppTag(tag, toplevel)
                if (w.surfaceItem)
                    w.surfaceItem.touchMode = updated.touchMode ? updated.touchMode : (updated.nativeTouch ? "native" : "auto")
                w.scrollMultiplier = updated.scrollMultiplier !== undefined ? updated.scrollMultiplier : 1.0
                w.naomiInput = (updated.appId === "deepseek")
                if (naomiWM) {
                    naomiWM.updateTaskProfile(id, updated.appId, updated.icon, updated.accent,
                                              updated.keepAwake, updated.supportsSplit, updated.supportsPip,
                                              updated.preferredFloatWidth, updated.preferredFloatHeight)
                    if (naomiWM.activeTaskId === id || naomiWM.primaryTaskId === id)
                        shell.applyActiveAppProfile()
                }
            }
            if (toplevel) {
                toplevel.titleChanged.connect(() => {
                    if (naomiWM && toplevel.title)
                        naomiWM.updateTaskTitle(id, toplevel.title)
                    refreshLateProfile()
                })
                toplevel.appIdChanged.connect(refreshLateProfile)
            }
            shell.setWindowEntry(id, w)
            const ownerPid = (typeof naomiForce !== "undefined" && naomiForce && clientPid > 0)
                             ? naomiForce.owner(clientPid) : clientPid
            if (naomiWM) {
                naomiWM.registerTask(id, meta.appId, meta.title, meta.kind, meta.icon, meta.accent, ownerPid, 360, 280)
                naomiWM.updateTaskProfile(id, meta.appId, meta.icon, meta.accent,
                                          meta.keepAwake, meta.supportsSplit, meta.supportsPip,
                                          meta.preferredFloatWidth, meta.preferredFloatHeight)
            }
            shell.activateOrSplitTask(id)
        }

        function onExited(pid, name, code) {
            if (pid === shell.webPid) shell.webPid = -1
            if (pid === shell.telegramPid) shell.telegramPid = -1
            if (pid === shell.deepseekPid) shell.deepseekPid = -1
            if (pid === shell.claudePid) shell.claudePid = -1
            if (pid === shell.cameraPid) shell.cameraPid = -1
            if (pid === shell.streamTubePid) shell.streamTubePid = -1
            if (pid === shell.gamePid) {
                shell.gamePid = -1
                shell.gameNow = null
                if (shell.gameNext) {
                    const next = shell.gameNext
                    shell.gameNext = null
                    shell.activateGame(next)
                }
            }
        }
    }

    // ---------- 6. Android приложения (Waydroid) ----------
    Component { id: androidWindowComp; AndroidWindow {} }
    readonly property int androidHiddenPx: 64
    readonly property real androidHidden: androidHiddenPx / naomiDesk.scale
    property var androidLaunching: ({})
    property int androidCount: 0

    function setAndroidLaunching(pkg, on) {
        const l = Object.assign({}, androidLaunching)
        if (on) l[pkg] = Date.now()
        else delete l[pkg]
        androidLaunching = l
    }

    function androidName(pkg) {
        const a = (naomiAndroid.apps || []).find(o => o.pkg === pkg)
        return a ? a.name : pkg === "com.android.vending" ? "Google Play"
                          : pkg === "com.android.settings" ? "Настройки Android" : pkg
    }

    function activateAndroid(pkg, inSplit) {
        shell.closeAllOverlays()
        const taskId = "android:" + pkg
        if (inSplit && shell.hasActiveStage)
            shell.pendingSplitApp = taskId
        if (shell.windowMap[taskId] && naomiWM) {
            activateOrSplitTask(taskId)
            return
        }
        if (!androidLaunching[pkg]) {
            setAndroidLaunching(pkg, true)
            naomiAndroid.launch(pkg)
        }
    }

    readonly property bool androidVisibleNow: {
        shell.windowVersion
        if (!naomiPower.displayOn && !naomiStream.connected)
            return false
        if (Object.keys(androidLaunching).length > 0)
            return true
        if (!naomiWM)
            return false
        const ids = []
        if (shell.hasActiveStage && naomiWM.primaryTaskId)
            ids.push(naomiWM.primaryTaskId)
        if (shell.stageMode === "split" && naomiWM.secondaryTaskId)
            ids.push(naomiWM.secondaryTaskId)
        if (naomiWM.floatingTaskId)
            ids.push(naomiWM.floatingTaskId)
        return ids.some(id => id && id.startsWith("android:") && shell.windowMap[id])
    }
    onAndroidVisibleNowChanged: naomiAndroid.setSeen(androidVisibleNow, 400)
    onAndroidCountChanged: naomiAndroid.setWindows(androidCount > 0)

    Connections {
        target: naomiAndroid
        function onWindow(toplevel, xdgSurface) {
            const w = androidWindowComp.createObject(stage, {
                area: stage, toplevel: toplevel, xdgSurface: xdgSurface,
                hiddenPx: shell.androidHiddenPx,
                hidden: Qt.binding(() => shell.androidHidden)
            })
            const sizePx = Qt.size(Math.round(stage.width * naomiDesk.scale),
                                   Math.round(Math.max(320, stage.height - ThemePriliv.statusBarHeight) * naomiDesk.scale) + shell.androidHiddenPx)
            if (toplevel && sizePx.width > 0 && sizePx.height > 0)
                toplevel.sendMaximized(sizePx)

            shell.androidCount++
            let registeredPkg = ""
            let registeredId = ""
            w.stuck.connect(() => naomiAndroid.restartStuck(w.pkg))
            w.shownChanged.connect(() => {
                if (!w.shown) return
                const pkg = w.pkg || ("task-" + (++shell.linuxSeq))
                const taskId = "android:" + pkg
                registeredPkg = pkg
                registeredId = taskId
                shell.setAndroidLaunching(pkg, false)
                shell.setWindowEntry(taskId, w)
                if (naomiWM)
                    naomiWM.registerTask(taskId, pkg, shell.androidName(pkg), "android", "android", "#7DE0B7", -1, 360, 320)
                shell.activateOrSplitTask(taskId)
            })
            w.minimizedChanged.connect(() => {
                const tid = registeredId || (w.pkg ? ("android:" + w.pkg) : "")
                if (tid)
                    shell.handleWindowMinimized(tid, w)
            })
            w.pressedAt.connect(() => {
                const tid = registeredId || (w.pkg ? ("android:" + w.pkg) : "")
                if (tid && naomiWM)
                    naomiWM.activateTask(tid)
            })
            w.closed.connect(() => {
                shell.androidCount = Math.max(0, shell.androidCount - 1)
                const pkg = registeredPkg || w.pkg || ""
                if (pkg)
                    shell.setAndroidLaunching(pkg, false)
                const tid = registeredId || (w.pkg ? ("android:" + w.pkg) : "")
                if (tid) {
                    if (shell.windowMap[tid] === w)
                        shell.setWindowEntry(tid, null)
                    if (naomiWM)
                        naomiWM.unregisterTask(tid)
                }
                w.destroy()
            })
        }
    }

    // ---------- 7. Обработка закрытия задач, профилей и уведомлений PSI из TabletWindowManager ----------
    Connections {
        target: naomiWM
        function onStageChanged() { shell.applyActiveAppProfile() }
        function onTasksChanged() {
            if (typeof naomiOmniSearch !== "undefined" && naomiOmniSearch)
                naomiOmniSearch.setOpenTasks(naomiWM.tasks || [])
        }
        function onCloseTaskRequested(id, pid, kind) {
            const w = shell.windowMap[id]
            if (id === "popkalink") {
                shell.closeSecondDisplay()
            } else if (id === "web") {
                naomiWeb.send({ type: "quit" })
                if (shell.webPid > 0)
                    naomiApps.stop(shell.webPid)
            } else if (id === "term") {
                naomiTerm.quit()
                if (w) w.close()
            } else if (kind === "builtin") {
                if (w && typeof w.close === "function")
                    w.close()
            } else if (kind === "android") {
                if (w) {
                    w.closeAsked = true
                    if (w.toplevel) w.toplevel.sendClose()
                }
            } else {
                if (w && w.toplevel)
                    w.toplevel.sendClose()
                if (pid > 0)
                    naomiApps.stop(pid)
                // Если приложение запускалось через скрипт-обёртку (naomi-telegram и т.п.),
                // дополнительно останавливаем tracked PID, чтобы не оставалось висящего процесса.
                if (id === "telegram" && shell.telegramPid > 0 && shell.telegramPid !== pid)
                    naomiApps.stop(shell.telegramPid)
                else if (id === "streamtube" && shell.streamTubePid > 0 && shell.streamTubePid !== pid)
                    naomiApps.stop(shell.streamTubePid)
                else if (id === "deepseek" && shell.deepseekPid > 0 && shell.deepseekPid !== pid)
                    naomiApps.stop(shell.deepseekPid)
                else if (id === "claude" && shell.claudePid > 0 && shell.claudePid !== pid)
                    naomiApps.stop(shell.claudePid)
                else if (id === "camera" && shell.cameraPid > 0 && shell.cameraPid !== pid)
                    naomiApps.stop(shell.cameraPid)
            }
        }
        function onPsiEvictionNotice(title) {
            if (naomiTabletBridge)
                naomiTabletBridge.pushNotification("Память", "Выгружено фоновое окно",
                    "Для сохранения плавности освобождена память: " + title, 1, 0)
        }
    }

    // Привязка геймпада к активной игре + автозапуск/автозакрытие по padSettings
    readonly property var padTarget: {
        shell.windowVersion
        if (!gameNow || !gameWindow || gameWindow.minimized || !gameWindow.active)
            return null
        return gameWindow.surfaceItem
    }
    onPadTargetChanged: naomiPadKeys.setTarget(padTarget, gameNow ? gameNow.path : "", gameNow ? gameNow.system : "")

    property int padCount: 0
    Timer {
        id: padGoneTimer
        interval: 3000
        onTriggered: {
            if (naomiGames.gamepads.length || !padSettings.goneClose || shell.gamePid < 0)
                return
            console.info("прилив: геймпад пропал — закрываю игру", shell.gameNow ? shell.gameNow.name : "")
            naomiApps.stop(shell.gamePid)
        }
    }
    function gamepadAppeared() {
        padGoneTimer.stop()
        if (!padSettings.appearGame || gameNext)
            return
        if (gamePid >= 0) {
            if (gameNow)
                activateGame(gameNow)
            return
        }
        const path = padSettings.appearGame === "last" ? gameSettings.last : padSettings.appearGame
        const game = (naomiGames.games || []).find(g => g.path === path)
        if (!game)
            return
        console.info("прилив: геймпад появился — запускаю", game.name)
        activateGame(game)
    }
    Connections {
        target: naomiGames
        function onGamepadsChanged() {
            const n = naomiGames.gamepads.length
            if (n > shell.padCount)
                shell.gamepadAppeared()
            else if (n === 0 && shell.padCount > 0 && padSettings.goneClose && shell.gamePid >= 0)
                padGoneTimer.restart()
            shell.padCount = n
        }
    }

    // ---------- 8. «Просмотр» (PreviewWindow) и перетаскивание файлов (FilesWindow) ----------
    property var dragPaths: []
    property var dragInfo: null
    property point dragPos
    function dragStart(from, paths, info) { dragPaths = paths; dragInfo = info }
    function dragMove(p) {
        dragPos = p
        for (const w of [filesWindow, termWindow]) {
            if (w && w.visible && !w.minimized && typeof w.dragOver === "function")
                w.dragOver(shell.mapToItem(w, p.x, p.y))
        }
    }
    function dragEnd(p) {
        const paths = dragPaths
        dragPaths = []
        dragInfo = null
        if (!paths || !paths.length)
            return
        for (const w of [filesWindow, termWindow]) {
            if (w && w.visible && !w.minimized && typeof w.dropAt === "function") {
                const lp = shell.mapToItem(w, p.x, p.y)
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= w.width && lp.y <= w.height) {
                    w.dropAt(lp, paths)
                    break
                }
            }
        }
    }

    Component { id: previewComp; PreviewWindow {} }
    function openPreview(source, path) {
        if (!path) return
        if (!preview)
            preview = previewComp.createObject(previewArea, { desk: shell, area: previewArea, parked: true })
        preview.open(source, path)
    }
    function togglePreview(source, path) {
        if (preview && preview.isOpen) preview.hide()
        else openPreview(source, path)
    }
    function previewFollow(source, path) {
        if (preview && preview.isOpen && preview.source === source)
            preview.show(path, false)
    }

    // ---------- 9. Клавиатура и автопауза видео при погашенном экране ----------
    Connections {
        target: naomiKeyboard
        function onVisibleChanged() {
            if (naomiKeyboard && naomiKeyboard.visible)
                shell.keyboardBuilt = true
        }
    }
    function ensureWindowFocus() {
        if (naomiKeyboard && naomiKeyboard.inputEnabled)
            return
        const id = naomiWM ? (naomiWM.activeTaskId || naomiWM.primaryTaskId) : ""
        const active = id ? shell.windowMap[id] : null
        if (!active || active.minimized || active.closing || typeof active.takeFocus !== "function")
            return
        active.takeFocus()
    }
    function toggleKeyboard() {
        if (!naomiKeyboard) return
        if (naomiKeyboard.visible) {
            Qt.inputMethod.hide()
            return
        }
        shell.keyboardBuilt = true
        ensureWindowFocus()
        naomiKeyboard.showManual()
    }
    Connections {
        target: naomiPower
        function onDisplayOnChanged() {
            if (!naomiPower.displayOn && !naomiStream.connected)
                naomiPreview.video.pause()
        }
        function onVolumeKey(direction) {
            shell.soundStep(direction)
            if (!shell.quickSettingsOpen)
                volumeOsd.show()
        }
    }

    // ---------- 10. Звук и скриншоты ----------
    property int volTarget: -1
    readonly property int shownVolume: volTarget >= 0 ? volTarget : (naomiPhone.available ? naomiPhone.audio.volume : 0)
    Timer { id: volSettle; interval: 400; onTriggered: shell.volTarget = -1 }

    function setVolume(v) {
        if (!naomiPhone.available) return
        volTarget = v
        volSettle.restart()
        if (naomiPhone.audio.muted)
            naomiPhone.audio.call("SetMuted", [false])
        naomiPhone.audio.call("SetVolume", [v])
    }
    function soundStep(dir) {
        if (!naomiPhone.available) return
        if (dir === 0) {
            naomiPhone.audio.call("SetMuted", [!naomiPhone.audio.muted])
            return
        }
        const steps = shownVolume / 5
        setVolume(Math.max(0, Math.min(100, (dir > 0 ? Math.floor(steps + 0.01) + 1 : Math.ceil(steps - 0.01) - 1) * 5)))
    }
    function takeScreenshot(area) {
        if (naomiShot.busy) return
        volumeOsd.hideNow()
        shotThumb.hideNow()
        naomiShot.take(area)
    }
    function takeTempOcr(area) {
        if (naomiShot.busy) return
        volumeOsd.hideNow()
        shotThumb.hideNow()
        naomiShot.takeTempOcr(area)
    }

    Connections {
        target: naomiStream
        function onBrightnessShown(percent) { volumeOsd.showLevel("ЯРКОСТЬ", percent) }
        function onVolumeKey(step) {
            shell.soundStep(step)
            if (!shell.quickSettingsOpen)
                volumeOsd.show()
        }
        function onScreenshotKey(key) {
            if (key === 3 && !shotSelect.selecting)
                shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
            else if (key === 4 && !naomiShot.busy)
                shotSelect.begin()
            else if (key === 0)
                shotSelect.cancel()
        }
    }
    Binding { target: naomiStream; property: "shotSelecting"; value: shotSelect.selecting }
    Connections {
        target: naomiShot
        function onSaved(path, thumb, size, folderCreated) {
            if (folderCreated)
                naomiFiles.pin(path.substring(0, path.lastIndexOf("/")))
            if (typeof naomiDropShelf !== "undefined" && naomiDropShelf)
                naomiDropShelf.addImageFile(path, "Скриншот")
            if (shell.pendingOcrShot) {
                shell.pendingOcrShot = false
                naomiSystemTools.runScreenOcr(path)
                return
            }
            shotThumb.show(path, thumb, size)
        }
        function onOcrReady(path) {
            shell.pendingOcrShot = false
            naomiSystemTools.runScreenOcr(path)
        }
        function onFailed(why) {
            shell.pendingOcrShot = false
            volumeOsd.showMessage("СКРИНШОТ", "НЕ ПОЛУЧИЛСЯ", why)
        }
    }

    // Положение указателя (для контекстных меню браузера/терминала)
    property point pointer: Qt.point(width / 2, height / 2)
    MouseArea {
        anchors.fill: parent
        z: 2500
        acceptedButtons: Qt.AllButtons
        Component.onCompleted: cursorShape = undefined
        onPressed: (m) => {
            shell.pointer = Qt.point(m.x, m.y)
            m.accepted = false
        }
    }

    // =========================================================================
    // ВИЗУАЛЬНЫЕ СЛОИ «ПРИЛИВ»
    // =========================================================================

    // ---------- Слой 0: Глубокий ночной горизонт «Прилив» ----------
    // Отсекаем 3-4 полных прохода overdraw под полноэкранным приложением (экономит fill-rate Adreno 650 на 120/144 Гц).
    Item {
        id: bgLayer
        anchors.fill: parent
        readonly property bool occludedByFullscreen: shell.hasActiveStage
            && naomiWM && naomiWM.stageMode === "fullscreen"
            && !shell.recentsOpen && !shell.drawerOpen
            && !shell.quickSettingsOpen && !shell.notificationsOpen
            && !shell.dockPeeking
            && homeScaleSpring.value >= 0.995 && stageOpacitySpring.value >= 0.995
            && backPeekScaleSpring.value >= 0.998 && Math.abs(backPeekXSpring.value) < 1.0
            && Math.abs(homeOffsetXSpring.value) < 1.0 && Math.abs(homeOffsetYSpring.value) < 1.0
        visible: !occludedByFullscreen

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: ThemePriliv.bgNight }
                GradientStop { position: 0.65; color: ThemePriliv.bgDeep }
                GradientStop { position: 1.0; color: ThemePriliv.bgNight }
            }
        }
        // Мягкий световой горизонт (только если нет пользовательских обоев, чтобы дуги не резали фото)
        Rectangle {
            visible: wallpaperImg.status !== Image.Ready
            x: shell.portrait ? -width * 0.15 : parent.width * 0.24
            y: shell.portrait ? parent.height * 0.12 : parent.height * 0.06
            width: Math.max(parent.width, parent.height) * 0.85
            height: width * 0.52
            radius: height / 2
            opacity: 0.20
            gradient: Gradient {
                GradientStop { position: 0.0; color: ThemePriliv.horizon }
                GradientStop { position: 0.55; color: ThemePriliv.withAlpha(ThemePriliv.horizon, 0.30) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        Rectangle {
            visible: wallpaperImg.status !== Image.Ready
            x: parent.width * 0.44
            y: parent.height * 0.24
            width: Math.max(parent.width, parent.height) * 0.62
            height: width * 0.48
            radius: height / 2
            opacity: 0.12
            gradient: Gradient {
                GradientStop { position: 0.0; color: ThemePriliv.withAlpha(ThemePriliv.accent, 0.30) }
                GradientStop { position: 0.60; color: ThemePriliv.withAlpha(ThemePriliv.focus, 0.08) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        // Пользовательские обои (если выбраны в Настройках — приглушены ради контраста >= 4.5:1)
        Image {
            id: wallpaperImg
            anchors.fill: parent
            visible: status === Image.Ready
            source: naomiFiles.desktopWallpaper
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: width * naomiDesk.scale
            opacity: 0.42
            asynchronous: true
            cache: true
        }
    }

    // ---------- Слой 10: Домашний экран (часы, телеметрия, медиаплеер) ----------
    HomeDashboard {
        id: homeDash
        z: 10
        anchors.fill: parent
        now: shell.now
        clock24h: uiSettings.clock24h
        portrait: shell.portrait
        visible: !shell.hasActiveStage || homeScaleSpring.value < 0.99 || stageOpacitySpring.value < 0.99
                 || backPeekScaleSpring.value < 0.998
        opacity: (shell.recentsOpen || shell.notificationsOpen) ? 0.14 : 1.0
        scale: shell.recentsOpen ? 0.96 : 1.0
        Behavior on opacity {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
        }
        Behavior on scale {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
        }
        onOpenSettingsRequested: shell.openSettings("network")
        onOpenQuickSettingsRequested: {
            shell.notificationsOpen = false
            shell.quickSettingsOpen = true
        }
        onOpenDrawerRequested: {
            shell.quickSettingsOpen = false
            shell.notificationsOpen = false
            shell.spotlightOpen = false
            shell.drawerOpen = true
        }
        onOpenSpotlightRequested: {
            shell.closeAllOverlays()
            shell.syncOmniCatalog()
            shell.spotlightOpen = true
        }
    }

    // ---------- Слой 20: Сцена окон (Fullscreen / Smart Split / Floating PiP) ----------
    SplitStage {
        id: stage
        z: 20
        anchors.fill: parent
        portrait: shell.portrait
        windowMap: shell.windowMap
        windowVersion: shell.windowVersion
        gestureScale: homeScaleSpring.value
        gestureOffsetX: homeOffsetXSpring.value
        gestureOffsetY: homeOffsetYSpring.value
        gestureRadius: homeRadiusSpring.value
        stageOpacity: stageOpacitySpring.value
        backPeekX: backPeekXSpring.value
        backPeekScale: backPeekScaleSpring.value
        onWindowFocused: (taskId) => {
            if (naomiWM)
                naomiWM.activateTask(taskId)
        }
        onWindowProfileRequested: (taskId) => {
            const aid = naomiWM ? naomiWM.taskAppId(taskId) : ""
            shell.openSettings("system", aid)
        }
        onAppPairSaved: {
            volumeOsd.showMessage("APP PAIR", "СОХРАНЕНО В ДОК", "Запуск пары в 1 касание")
        }
        onWindowSnapshotCaptured: (taskId, url) => {
            if (!taskId || !url) return
            const next = Object.assign({}, shell.windowThumbnails)
            next[taskId] = url
            shell.windowThumbnails = next
        }
    }

    // ---------- Слой 50: Просмотр файлов / скриншотов (PreviewWindow) ----------
    Item {
        id: previewArea
        z: shell.preview && shell.preview.full ? 1985 : 50
        y: ThemePriliv.statusBarHeight
        width: parent.width
        height: parent.height - y
    }

    // ---------- Слой 100: Парящий док + нижняя полоса жеста ----------
    Item {
        id: dockLayer
        z: 100
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin + 20

        // Прозрачный перехватчик тапа при выглядывающем доке поверх приложения
        MouseArea {
            visible: shell.dockPeeking && shell.hasActiveStage
            x: 0; y: -shell.height + dockLayer.height
            width: shell.width; height: shell.height - dockLayer.height
            onClicked: shell.dockPeeking = false
        }

        FloatingDock {
            id: dock
            anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height - height - ThemePriliv.dockBottomMargin + (1 - dockRevealSpring.value) * 124
            visible: dockRevealSpring.value > 0.01
            opacity: dockRevealSpring.value
            portrait: shell.portrait
            sceneItem: shell
            revealProgress: dockRevealSpring.value
            activeTaskId: naomiWM ? naomiWM.activeTaskId : ""
            taskCount: naomiWM ? naomiWM.taskCount : 0
            drawerOpen: shell.drawerOpen
            recentsOpen: shell.recentsOpen
            openStates: shell.dockOpenStates
            appPairs: naomiWM ? naomiWM.appPairs : []
            activeWorkspace: naomiWM ? naomiWM.activeWorkspace : 0
            workspaces: naomiWM ? naomiWM.workspaceSummaries : []
            onDrawerClicked: {
                shell.dockPeeking = false
                shell.quickSettingsOpen = false
                shell.notificationsOpen = false
                shell.spotlightOpen = false
                shell.drawerOpen = !shell.drawerOpen
            }
            onRecentsClicked: {
                shell.dockPeeking = false
                shell.quickSettingsOpen = false
                shell.notificationsOpen = false
                shell.drawerOpen = false
                shell.spotlightOpen = false
                if (naomiWM) {
                    if (shell.recentsOpen) naomiWM.closeRecents()
                    else naomiWM.openRecents()
                }
            }
            onAppClicked: (appId) => shell.launchAppById(appId, false)
            onAppLongPressed: (appId) => shell.launchAppById(appId, true)
            onAppDragStarted: (appId, title) => {
                shell.dragSplitAppId = appId
                shell.dragSplitTitle = title
                shell.dragSplitZone = ""
            }
            onAppDragMoved: (sx, sy) => {
                const pt = dropOverlay.mapFromItem(shell, sx, sy)
                shell.dragSplitZone = dropOverlay.zoneAt(pt.x, pt.y)
            }
            onAppDragEnded: (appId, sx, sy) => {
                const pt = dropOverlay.mapFromItem(shell, sx, sy)
                const zone = dropOverlay.zoneAt(pt.x, pt.y)
                shell.dragSplitAppId = ""
                shell.dragSplitTitle = ""
                shell.dragSplitZone = ""
                if (zone !== "") {
                    shell.pendingSplitApp = appId
                    shell.pendingDropZone = zone
                    shell.launchAppById(appId, zone !== "float")
                }
            }
            onAppPairClicked: (pair) => shell.launchAppPair(pair)
            onAppPairRemoved: (pairId) => { if (naomiWM) naomiWM.removeAppPair(pairId) }
            onWorkspaceSelected: (idx) => { if (naomiWM) naomiWM.switchWorkspace(idx) }
        }

        // Тонкая полоса навигационного жеста у нижней кромки (тап поверх приложения вызывает док)
        Item {
            visible: shell.hasActiveStage && !shell.dockPeeking && !(naomiWM && naomiWM.activeImmersive)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            width: 220
            height: 36

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 7
                width: 128
                height: 4.5
                radius: 2.5
                color: ThemePriliv.withAlpha(ThemePriliv.textPrimary, 0.45)
            }

            TapHandler {
                onTapped: {
                    if (naomiHaptics) naomiHaptics.tap(8)
                    shell.dockPeeking = true
                }
            }
        }
    }

    // ---------- Слой 200: Строка состояния (56 dp) ----------
    StatusBar {
        id: statusBar
        z: 200
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        now: shell.now
        clock24h: uiSettings.clock24h
        clockSeconds: uiSettings.clockSeconds
        dateFormat: uiSettings.dateFormat
        hasActiveApp: shell.hasActiveStage
        activeAppTitle: shell.activeAppTitle
        activeAppIcon: shell.activeAppIcon
        quickSettingsOpen: shell.quickSettingsOpen
        notificationsOpen: shell.notificationsOpen
        spotlightOpen: shell.spotlightOpen
        dropShelfOpen: shell.dropShelfOpen
        livePopoverOpen: shell.livePopoverOpen
        windowMenuOpen: stage.hasOpenPopover
        immersive: naomiWM ? naomiWM.activeImmersive : false
        onQuickSettingsToggled: {
            shell.notificationsOpen = false
            shell.drawerOpen = false
            shell.spotlightOpen = false
            shell.dropShelfOpen = false
            shell.livePopoverOpen = false
            shell.quickSettingsOpen = !shell.quickSettingsOpen
        }
        onNotificationsToggled: {
            shell.quickSettingsOpen = false
            shell.drawerOpen = false
            shell.spotlightOpen = false
            shell.dropShelfOpen = false
            shell.livePopoverOpen = false
            shell.notificationsOpen = !shell.notificationsOpen
        }
        onHomeClicked: {
            shell.closeAllOverlays()
            if (naomiWM) naomiWM.showHome()
        }
        onWindowMenuRequested: stage.toggleActiveWindowMenu()
        onWindowFloatRequested: {
            if (naomiWM && (naomiWM.activeTaskId || naomiWM.primaryTaskId))
                naomiWM.openFloating(naomiWM.activeTaskId || naomiWM.primaryTaskId)
        }
        onKeyboardClicked: shell.toggleKeyboard()
        onSpotlightClicked: {
            const next = !shell.spotlightOpen
            shell.closeAllOverlays()
            if (next) {
                shell.syncOmniCatalog()
                shell.spotlightOpen = true
            }
        }
        onDropShelfClicked: {
            const next = !shell.dropShelfOpen
            shell.closeAllOverlays()
            shell.dropShelfOpen = next
        }
        onPopkaLinkClicked: shell.openSecondDisplay()
        onVpnClicked: shell.openSettings("network")
        onLivePopoverToggled: shell.livePopoverOpen = !shell.livePopoverOpen
        onLivePopoverClosed: shell.livePopoverOpen = false
    }

    // ---------- Слой 80: Обзор открытых приложений (Recents / Exposé 2.0) ----------
    RecentsView {
        id: recentsView
        z: 80
        anchors.fill: parent
        open: shell.recentsOpen
        reveal: recentsRevealSpring.value
        portrait: shell.portrait
        tasks: naomiWM ? naomiWM.tasks : []
        windowMap: shell.windowMap
        windowThumbnails: shell.windowThumbnails
        activeWorkspace: naomiWM ? naomiWM.activeWorkspace : 0
        workspaces: naomiWM ? naomiWM.workspaceSummaries : []
        onCloseRequested: if (naomiWM) naomiWM.closeRecents()
        onTaskActivated: (taskId) => { if (naomiWM) naomiWM.activateTask(taskId) }
        onTaskClosed: (taskId) => { if (naomiWM) naomiWM.closeTask(taskId) }
        onTaskSplitRequested: (taskId, side) => { if (naomiWM) naomiWM.assignSplit(taskId, side) }
        onTaskFloatingRequested: (taskId) => { if (naomiWM) naomiWM.openFloating(taskId) }
        onTaskPinToggled: (taskId, pin) => { if (naomiWM) naomiWM.setTaskPinned(taskId, pin) }
        onWorkspaceSelected: (idx) => { if (naomiWM) naomiWM.switchWorkspace(idx) }
        onClearAllRequested: if (naomiWM) naomiWM.closeAllTasks()
    }

    // ---------- Слой 500: Каталог приложений (AppDrawer) ----------
    AppDrawer {
        id: appDrawer
        z: 500
        anchors.fill: parent
        open: shell.drawerOpen
        reveal: drawerRevealSpring.value
        portrait: shell.portrait
        openStates: shell.dockOpenStates
        onCloseRequested: shell.drawerOpen = false
        onLaunchBuiltin: (appId) => shell.launchAppById(appId, false)
        onLaunchBuiltinSplit: (appId) => shell.launchAppById(appId, true)
        onLaunchLinuxApp: (app) => shell.launchLinuxApp(app, false)
        onLaunchLinuxAppSplit: (app) => shell.launchLinuxApp(app, true)
        onLaunchAndroidApp: (pkg) => shell.activateAndroid(pkg, false)
        onLaunchAndroidAppSplit: (pkg) => shell.activateAndroid(pkg, true)
        onLaunchGame: (game) => shell.activateGame(game)
    }

    // ---------- Слой 550: Оверлей зон Drag-to-Split ----------
    PrilivDropZoneOverlay {
        id: dropOverlay
        z: 550
        anchors.fill: parent
        active: shell.dragSplitAppId !== ""
        dragTitle: shell.dragSplitTitle
        hoveredZone: shell.dragSplitZone
        portrait: shell.portrait
    }

    // ---------- Слой 620: Поповер LiveActivityCapsule (управление MPRIS поверх любых окон) ----------
    Item {
        visible: shell.livePopoverOpen && naomiTabletBridge !== null && naomiTabletBridge.hasMedia
        anchors.fill: parent
        z: 620
        MouseArea { anchors.fill: parent; onClicked: shell.livePopoverOpen = false }
        PrilivSurface {
            anchors.top: parent.top
            anchors.topMargin: ThemePriliv.statusBarHeight + 10
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(420, parent.width - 36)
            height: 92
            radius: 22
            fillColor: ThemePriliv.glassPanel
            borderColor: ThemePriliv.accentBorder
            elevated: true
            MouseArea { anchors.fill: parent }
            Row {
                anchors.fill: parent
                anchors.margins: 16
                spacing: 12
                Column {
                    width: parent.width - 156
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: naomiTabletBridge ? naomiTabletBridge.mediaTitle : ""
                        font.family: ThemePriliv.fontBody; font.pixelSize: 15; font.weight: Font.Bold
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        width: parent.width; elide: Text.ElideRight
                        text: naomiTabletBridge ? (naomiTabletBridge.mediaArtist || naomiTabletBridge.mediaPlayerName) : ""
                        font.family: ThemePriliv.fontBody; font.pixelSize: 13
                        color: ThemePriliv.textSecondary
                    }
                }
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    Rectangle {
                        width: 44; height: 44; radius: 14
                        color: lpPrev.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                        Text { anchors.centerIn: parent; text: "skip_previous"; font.family: ThemePriliv.fontIcons; font.pixelSize: 22; color: ThemePriliv.textPrimary }
                        MouseArea { id: lpPrev; anchors.fill: parent; onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaPrevious() }
                    }
                    Rectangle {
                        width: 48; height: 48; radius: 16
                        color: ThemePriliv.accent
                        Text { anchors.centerIn: parent; text: (naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"; font.family: ThemePriliv.fontIcons; font.pixelSize: 24; color: ThemePriliv.accentText }
                        MouseArea { anchors.fill: parent; onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaPlayPause() }
                    }
                    Rectangle {
                        width: 44; height: 44; radius: 14
                        color: lpNext.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                        Text { anchors.centerIn: parent; text: "skip_next"; font.family: ThemePriliv.fontIcons; font.pixelSize: 22; color: ThemePriliv.textPrimary }
                        MouseArea { id: lpNext; anchors.fill: parent; onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaNext() }
                    }
                }
            }
        }
    }

    // ---------- Слой 650: Полка быстрого переноса DropShelf и OmniSpotlight ----------
    DropShelf {
        z: 650
        anchors.fill: parent
        open: shell.dropShelfOpen
        onCloseRequested: shell.dropShelfOpen = false
        onOpenFileRequested: (fp) => {
            if (naomiPreview.previewable(fp)) shell.openPreview(null, fp)
            else shell.openFiles(fp.substring(0, fp.lastIndexOf("/")))
        }
        onOpenUrlRequested: (u) => shell.openLink(u)
    }

    OmniSpotlight {
        z: 700
        anchors.fill: parent
        open: shell.spotlightOpen
        portrait: shell.portrait
        onCloseRequested: shell.spotlightOpen = false
        onActivateResult: (item, inSplit) => shell.executeOmniResult(item, inSplit)
    }

    // ---------- Слой 600: Панель быстрых настроек (справа) и Шторка уведомлений (слева) ----------
    // Фон-закрыватель при открытой любой из шторок (оставляет видны часы слева и док снизу!)
    MouseArea {
        z: 595
        anchors.fill: parent
        visible: shell.quickSettingsOpen || shell.notificationsOpen
        onClicked: {
            shell.quickSettingsOpen = false
            shell.notificationsOpen = false
        }
    }

    QuickSettingsPanel {
        id: quickPanel
        z: 600
        x: shell.portrait ? Math.round((parent.width - width) / 2)
                          : (parent.width - width - ThemePriliv.marginOuter)
        y: ThemePriliv.statusBarHeight + 12
        maxHeight: shell.height - ThemePriliv.statusBarHeight - ThemePriliv.dockHeight - ThemePriliv.dockBottomMargin - 28
        open: shell.quickSettingsOpen
        reveal: quickRevealSpring.value
        portrait: shell.portrait
        nightFilter: uiSettings.nightFilter
        reducedMotion: uiSettings.reducedMotion
        onCloseRequested: shell.quickSettingsOpen = false
        onNightFilterEdited: (warmth) => { uiSettings.nightFilter = Math.max(0.0, Math.min(0.60, warmth)) }
        onReducedMotionToggled: uiSettings.reducedMotion = !uiSettings.reducedMotion
        onOpenSettingsSection: (section) => shell.openSettings(section)
        onOpenSecondDisplayRequested: shell.openSecondDisplay()
        onScreenOcrRequested: {
            shell.quickSettingsOpen = false
            if (!naomiShot.busy)
                shotSelect.begin(true)
        }
        onAreaScreenshotRequested: {
            shell.quickSettingsOpen = false
            if (!naomiShot.busy)
                shotSelect.begin(false)
        }
        onBootOneUiRequested: shell.confirmOneUiOpen = true
    }

    NotificationsPanel {
        id: notifPanel
        z: 600
        x: shell.portrait ? Math.round((parent.width - width) / 2) : ThemePriliv.marginOuter
        y: ThemePriliv.statusBarHeight + 12
        maxHeight: shell.height - ThemePriliv.statusBarHeight - ThemePriliv.dockHeight - ThemePriliv.dockBottomMargin - 28
        open: shell.notificationsOpen
        reveal: notifRevealSpring.value
        portrait: shell.portrait
        onCloseRequested: shell.notificationsOpen = false
        onNotificationActivated: (notif) => {
            shell.notificationsOpen = false
            const appName = String((notif && notif.appName) || "").toLowerCase()
            if (appName.includes("telegram")) shell.launchAppById("telegram", false)
            else if (appName.includes("browser") || appName.includes("web") || appName.includes("браузер")) shell.launchAppById("web", false)
            else if (appName.includes("term") || appName.includes("терминал")) shell.launchAppById("term", false)
            else if (appName.includes("file") || appName.includes("файл")) shell.launchAppById("files", false)
            else if (appName.includes("camera") || appName.includes("камер")) shell.launchAppById("camera", false)
            else if (appName.includes("vpn") || appName.includes("wi-fi") || appName.includes("network") || appName.includes("сеть")) shell.openSettings("network")
            else if (appName.includes("battery") || appName.includes("батар")) shell.openSettings("battery")
        }
    }

    // ---------- Слой 900: Контекстные меню браузера и терминала ----------
    MouseArea {
        anchors.fill: parent
        z: 895
        enabled: webMenu.open || bookmarks.open || termMenu.open
        Component.onCompleted: cursorShape = undefined
        acceptedButtons: Qt.AllButtons
        onPressed: {
            webMenu.close()
            bookmarks.close()
            termMenu.close()
        }
    }
    WebMenu {
        id: webMenu
        property int tabId: -1
        z: 900
        bounds: shell
        onPicked: (action) => {
            if (action === "pin") {
                const t = web.tabs.find(o => o.id === tabId)
                naomiWeb.send({ type: "pin", id: tabId, pinned: !(t && t.pinned) })
            } else if (action === "close") {
                web.close(tabId)
            } else {
                naomiWeb.send({ type: action, id: tabId })
            }
        }
        onDismissed: if (shell.webWindow && !web.focused) shell.webWindow.takeFocus()
    }
    WebMenu {
        id: termMenu
        property int tabId: -1
        z: 900
        bounds: shell
        onPicked: (action) => {
            if (action === "pin") {
                const t = naomiTerm.tabs.find(o => o.id === tabId)
                naomiTerm.pin(tabId, !(t && t.pinned))
            } else if (action === "rename") {
                term.startRename(tabId)
            } else if (action === "duplicate") {
                naomiTerm.duplicate(tabId)
            } else if (action === "close") {
                term.close(tabId)
            } else if (action === "copy" && shell.termWindow) {
                shell.termWindow.view.copy()
            } else if (action === "paste" && shell.termWindow) {
                shell.termWindow.view.paste()
            }
        }
        onDismissed: if (shell.termWindow && term.renaming < 0) shell.termWindow.takeFocus()
    }
    WebBookmarks {
        id: bookmarks
        z: 900
        st: web
        onOpened: (url) => {
            naomiWeb.send({ type: "open", url: url, newTab: !!(web.activeTab && web.activeTab.pinned) })
            if (shell.webWindow && naomiWM) naomiWM.activateTask("web")
        }
        onDismissed: if (shell.webWindow && !web.focused) shell.webWindow.takeFocus()
    }

    // ---------- Слой 1200: Всплывающий баннер уведомления + OSD + Скриншот ----------
    Item {
        id: toastBanner
        z: 1200
        readonly property bool shown: naomiTabletBridge !== null && naomiTabletBridge.bannerVisible
                                      && !shell.notificationsOpen
        anchors.horizontalCenter: parent.horizontalCenter
        y: shown ? (ThemePriliv.statusBarHeight + 12) : -120
        width: Math.min(480, parent.width - 48)
        height: 82
        visible: opacity > 0.01
        opacity: shown ? 1.0 : 0.0
        Behavior on y {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
        }
        Behavior on opacity {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 180 }
        }

        NotificationRow {
            anchors.fill: parent
            notification: naomiTabletBridge ? naomiTabletBridge.bannerNotification : ({})
            onDismissed: if (naomiTabletBridge) naomiTabletBridge.dismissBanner()
            onActivated: {
                if (naomiTabletBridge) naomiTabletBridge.dismissBanner()
                shell.quickSettingsOpen = false
                shell.notificationsOpen = true
            }
        }
    }

    AndroidLaunch {
        z: 1210
        x: Math.round((shell.width - width) / 2)
        y: ThemePriliv.statusBarHeight + 18
        starting: naomiAndroid.state !== "on"
        names: Object.keys(shell.androidLaunching).map(pkg => shell.androidName(pkg))
    }

    DeskVolumeOsd {
        id: volumeOsd
        z: 1220
        x: Math.round((shell.width - width) / 2)
        y: ThemePriliv.statusBarHeight + 18
        volume: shell.shownVolume
        muted: naomiPhone.available && naomiPhone.audio.muted
    }

    ShotThumb {
        id: shotThumb
        z: 1230
        restX: Math.round((shell.width - 18) * naomiDesk.pixelScale) / naomiDesk.pixelScale - width
        y: Math.round((ThemePriliv.statusBarHeight + 18) * naomiDesk.pixelScale) / naomiDesk.pixelScale
        onOpened: (path) => shell.openPreview(null, path)
    }

    ShotSelect {
        id: shotSelect
        z: 1240
        anchors.fill: parent
        onTaken: (area) => shell.takeScreenshot(area)
        onTakenOcr: (area) => shell.takeTempOcr(area)
    }

    // Карточка результата офлайн Screen Lens OCR (прокручиваемая, с выделением и копированием)
    PrilivSurface {
        visible: naomiSystemTools !== null && (naomiSystemTools.ocrResult !== "" || naomiSystemTools.ocrError !== "")
        z: 1245
        anchors.horizontalCenter: parent.horizontalCenter
        y: ThemePriliv.statusBarHeight + 18
        width: Math.min(560, parent.width - 48)
        height: Math.min(shell.height * 0.48, ocrHeader.height + Math.max(54, Math.min(260, ocrTextEdit.contentHeight + 12)) + 40)
        radius: 20
        fillColor: ThemePriliv.glassPanel
        borderColor: naomiSystemTools.ocrError !== "" ? ThemePriliv.statusWarn : ThemePriliv.statusActive
        elevated: true
        Column {
            id: ocrCol
            anchors.fill: parent
            anchors.margins: 16
            spacing: 10
            Row {
                id: ocrHeader
                width: parent.width
                height: 44
                spacing: 8
                Text {
                    width: parent.width - (naomiSystemTools.ocrError === "" ? 104 : 52)
                    elide: Text.ElideRight
                    text: naomiSystemTools.ocrError !== "" ? "Screen Lens OCR" : "Текст распознан и скопирован"
                    font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Bold
                    color: naomiSystemTools.ocrError !== "" ? ThemePriliv.statusWarn : ThemePriliv.statusActive
                    anchors.verticalCenter: parent.verticalCenter
                }
                Rectangle {
                    visible: naomiSystemTools.ocrError === "" && naomiSystemTools.ocrResult !== ""
                    width: 44; height: 44; radius: 13
                    color: ocrCopyMa.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    Text { anchors.centerIn: parent; text: "content_copy"; font.family: ThemePriliv.fontIcons; font.pixelSize: 19; color: ThemePriliv.accent }
                    MouseArea {
                        id: ocrCopyMa
                        anchors.fill: parent
                        onClicked: {
                            naomiSystemTools.copyClipboard(naomiSystemTools.ocrResult)
                            volumeOsd.showMessage("OCR", "СКОПИРОВАНО", "Текст в буфере обмена")
                        }
                    }
                }
                Rectangle {
                    width: 44; height: 44; radius: 13
                    color: ocrCloseMa.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    Text { anchors.centerIn: parent; text: "close"; font.family: ThemePriliv.fontIcons; font.pixelSize: 20; color: ThemePriliv.textPrimary }
                    MouseArea { id: ocrCloseMa; anchors.fill: parent; onClicked: naomiSystemTools.clearOcrResult() }
                }
            }
            Flickable {
                width: parent.width
                height: Math.max(48, parent.height - ocrHeader.height - 10)
                contentWidth: width
                contentHeight: ocrTextEdit.contentHeight + 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: ThemePriliv.flickDecel
                maximumFlickVelocity: ThemePriliv.flickMaxVelocity
                TextEdit {
                    id: ocrTextEdit
                    width: parent.width
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WordWrap
                    text: naomiSystemTools.ocrError !== "" ? naomiSystemTools.ocrError : naomiSystemTools.ocrResult
                    font.family: ThemePriliv.fontBody; font.pixelSize: 13
                    color: ThemePriliv.textPrimary
                    selectionColor: ThemePriliv.accentSoft
                    selectedTextColor: ThemePriliv.textPrimary
                }
            }
        }
    }

    // ---------- Слой 1500: Контекстная кнопка поворота (4 с) + Immersive Gesture Guard ----------
    Rectangle {
        visible: naomiRotation !== null && naomiRotation.suggestVisible
        z: 1500
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.rightMargin: 28
        anchors.bottomMargin: 28
        width: ThemePriliv.tapPrimary
        height: ThemePriliv.tapPrimary
        radius: 28
        color: rotSugTap.pressed ? ThemePriliv.accent : ThemePriliv.glassCardHigh
        border.width: 1.5
        border.color: ThemePriliv.accent

        Text {
            anchors.centerIn: parent
            text: "screen_rotation"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 26
            color: rotSugTap.pressed ? ThemePriliv.accentText : ThemePriliv.accent
        }

        TapHandler {
            id: rotSugTap
            onTapped: {
                if (naomiHaptics) naomiHaptics.tap(12)
                if (naomiRotation && naomiRotation.suggestedRotation >= 0) {
                    naomiDisplay.chooseOrientation(naomiRotation.suggestedRotation)
                    naomiRotation.dismissSuggestion()
                }
            }
        }
    }

    Rectangle {
        visible: naomiGesture !== null && naomiGesture.immersiveHintVisible
        z: 1510
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 32
        height: 44
        width: guardLbl.implicitWidth + 36
        radius: 22
        color: ThemePriliv.glassPanel
        border.width: 1
        border.color: ThemePriliv.accent

        Text {
            id: guardLbl
            anchors.centerIn: parent
            text: "Смахните ещё раз, чтобы выйти из полноэкранного режима"
            font.family: ThemePriliv.fontBody
            font.pixelSize: 14
            font.weight: Font.Medium
            color: ThemePriliv.textPrimary
        }
    }

    // ---------- Слой 20 (интеграция): Второй монитор Windows PopkaLink как полноценное окно сцены ----------
    Component { id: secondDisplayComp; SecondDisplayView {} }
    function openSecondDisplay() {
        shell.closeAllOverlays()
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
            if (!naomiDisplayRx.active)
                naomiDisplayRx.start()
            naomiDisplayRx.viewOpen = true
            naomiDisplayRx.sendSwitchMode(1)
        }
        if (secondDisplayWindow && !secondDisplayWindow.closing) {
            activateOrSplitTask("popkalink")
            return
        }
        const w = secondDisplayComp.createObject(stage, {
            tabletHosted: true,
            open: true,
            area: stage,
            now: Qt.binding(() => shell.now),
            clock24h: Qt.binding(() => uiSettings.clock24h)
        })
        w.exitRequested.connect(() => shell.closeSecondDisplay())
        w.keyboardRequested.connect(() => shell.toggleKeyboard())
        w.activated.connect(() => { if (naomiWM) naomiWM.activateTask("popkalink") })
        w.closed.connect(() => {
            shell.secondDisplayWindow = null
            shell.setWindowEntry("popkalink", null)
            if (naomiWM) naomiWM.unregisterTask("popkalink")
            w.destroy()
        })
        secondDisplayWindow = w
        setWindowEntry("popkalink", w)
        if (naomiWM) {
            naomiWM.registerTask("popkalink", "popkalink", "PopkaLink", "popkalink", "desktop_windows", "#9CDBFF", -1, 360, 240)
            naomiWM.setTaskKeepAwake("popkalink", true)
            naomiWM.setTaskPreferredFloatSize("popkalink", 560, 350)
        }
        activateOrSplitTask("popkalink")
    }
    function closeSecondDisplay() {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
            naomiDisplayRx.viewOpen = false
            naomiDisplayRx.sendSwitchMode(0)
        }
        if (secondDisplayWindow && !secondDisplayWindow.closing) {
            const w = secondDisplayWindow
            secondDisplayWindow = null
            setWindowEntry("popkalink", null)
            if (naomiWM)
                naomiWM.unregisterTask("popkalink")
            w.destroy()
        }
    }
    onSecondDisplayOpenChanged: {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
            naomiDisplayRx.viewOpen = shell.secondDisplayOpen
    }

    Connections {
        target: typeof naomiDisplayRx !== "undefined" ? naomiDisplayRx : null
        function onSwitchModeRequested(mode) {
            if (mode === 1)
                shell.openSecondDisplay()
            else if (mode === 0)
                shell.closeSecondDisplay()
        }
    }

    Timer {
        interval: 3000
        running: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null && naomiDisplayRx.connected
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
                naomiDisplayRx.sendTelemetry(
                    naomiPhone.available ? naomiPhone.battery.percent : 0,
                    naomiPhone.available ? naomiPhone.battery.charging : false,
                    naomiPhone.available ? naomiPhone.perf.skinTempC : 0.0,
                    0.0,
                    Math.round(naomiPower.brightness * 100),
                    Math.round(naomiDisplay.refreshHz),
                    naomiDisplay.sceneRotation
                )
            }
        }
    }

    // ---------- Слой 2000: Индикатор краевого жеста «Назад» ----------
    EdgeBackIndicator {
        z: 2000
        anchors.fill: parent
        active: naomiGesture !== null && naomiGesture.backActive
        side: naomiGesture ? naomiGesture.backSide : 0
        touchY: naomiGesture ? naomiGesture.backY : 0
        progress: naomiGesture ? naomiGesture.backProgress : 0
        triggered: naomiGesture !== null && naomiGesture.backTriggered
    }

    // ---------- Слой 3000: Экранная 3D-клавиатура 2.0 (Docked + Floating Compact) ----------
    Loader {
        id: keyboardLoader
        active: shell.keyboardBuilt
        z: 3000
        anchors.fill: parent
        sourceComponent: Item {
            Ui.KeyboardPanel {
                id: kbPanel
                tablet: true
                visible: naomiPower.displayOn && visibleHeight > 0
                readonly property rect windowRect: (shell.rotation !== undefined && visible)
                                                   ? parent.mapToItem(null, Qt.rect(x, y, width, visibleHeight))
                                                   : Qt.rect(0, 0, 0, 0)
                onWindowRectChanged: if (naomiKeyboard)
                    naomiKeyboard.setRect(windowRect.x, windowRect.y, windowRect.width, windowRect.height)
                onEffectiveInsetHeightChanged: if (naomiKeyboard)
                    naomiKeyboard.setInsetHeight(visible ? effectiveInsetHeight : 0)
                onVisibleChanged: if (naomiKeyboard)
                    naomiKeyboard.setInsetHeight(visible ? effectiveInsetHeight : 0)
            }
        }
    }

    // ---------- Слой 3500: Диалог подтверждения перезагрузки в One UI ----------
    Loader {
        id: confirmOneUi
        anchors.fill: parent
        active: shell.confirmOneUiOpen
        z: 3500
        focus: active
        onLoaded: item.forceActiveFocus()
        sourceComponent: BootAndroidDialog {
            onDismissed: shell.confirmOneUiOpen = false
        }
    }

    // ---------- Слой 9999: Программный ночной фильтр (fallback, если HWC2 CTM недоступен) ----------
    Connections {
        target: uiSettings
        function onNightFilterChanged() { naomiDisplay.setNightWarmth(uiSettings.nightFilter) }
    }
    Rectangle {
        z: 9999
        anchors.fill: parent
        visible: uiSettings.nightFilter > 0.01 && !naomiDisplay.hardwareNightFilter
        color: Qt.rgba(1.0, 0.50, 0.12, Math.min(0.32, uiSettings.nightFilter * 0.45))
    }

    Connections {
        target: typeof naomiProfiles !== "undefined" ? naomiProfiles : null
        function onProfilesChanged() {
            shell.applyActiveAppProfile()
            shell.applyAllLiveAppProfiles()
        }
    }
    Connections {
        target: naomiSystemTools
        function onLinuxAppsChanged() { shell.syncOmniCatalog() }
    }
    function toggleSpotlight() {
        const next = !shell.spotlightOpen
        shell.closeAllOverlays()
        if (next) {
            shell.syncOmniCatalog()
            shell.spotlightOpen = true
        }
    }
    Shortcut {
        sequence: "Meta+Space"
        context: Qt.ApplicationShortcut
        onActivated: shell.toggleSpotlight()
    }
    Shortcut {
        sequences: ["Shift+Alt+3", "Shift+Alt+#"]
        context: Qt.ApplicationShortcut
        onActivated: if (!shotSelect.selecting) shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
    }
    Shortcut {
        sequences: ["Shift+Alt+4", "Shift+Alt+$"]
        context: Qt.ApplicationShortcut
        onActivated: if (!naomiShot.busy) shotSelect.begin(false)
    }
    Keys.onPressed: (e) => {
        if ((e.modifiers & Qt.MetaModifier) && e.key === Qt.Key_Space) {
            shell.toggleSpotlight()
            e.accepted = true
        } else if ((e.modifiers & (Qt.ShiftModifier | Qt.AltModifier)) === (Qt.ShiftModifier | Qt.AltModifier)) {
            if ((e.key === Qt.Key_3 || e.key === Qt.Key_NumberSign) && !shotSelect.selecting) {
                shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
                e.accepted = true
            } else if ((e.key === Qt.Key_4 || e.key === Qt.Key_Dollar) && !naomiShot.busy) {
                shotSelect.begin(false)
                e.accepted = true
            }
        }
    }

    Component.onCompleted: {
        settingsLoaded = true
        padCount = naomiGames ? naomiGames.gamepads.length : 0
        if (naomiKeyboard && naomiKeyboard.visible)
            keyboardBuilt = true
        naomiDisplay.setNightWarmth(uiSettings.nightFilter)
        naomiSystemTools.refreshSystemInfo()
        naomiSystemTools.refreshLinuxApps()
        syncOmniCatalog()
        syncSensorWatch()
    }
}
