// Сцена окон планшетной оболочки «Прилив 2.0»:
// Fullscreen, Smart Split-Screen (35:65, 50:50, 65:35 + SplitDividerPopover + App Pairs),
// Floating Freeform & System PiP (aspect-locked, chromeless video/PopkaLink PiP, 4 magnetic corners,
// 28x96 dp edge spine), 1:1 synced IME resize/pan (zero double-spring lag), UnifiedSceneSurface
// with Window Handle Pill + transient LiveResizeSnapshot (live: false), and Predictive Back 2.0 peek.
import QtQuick
import Popka.Ui
import Naomi.Tablet

Item {
    id: stage
    property bool portrait: width < height
    property var windowMap: ({})         // taskId -> QQuickItem window instance
    property int windowVersion: 0        // incremented when windowMap mutates

    // Живые параметры жестов от TabletShell (1:1 с пальцем + RK4 пружина)
    property real gestureScale: 1.0
    property real gestureOffsetX: 0.0
    property real gestureOffsetY: 0.0
    property real gestureRadius: 0.0
    property real stageOpacity: 1.0

    // Живой предпросмотр Predictive Back 2.0
    property real backPeekX: 0.0
    property real backPeekScale: 1.0

    signal windowFocused(string taskId)
    signal windowProfileRequested(string taskId)
    signal appPairSaved()
    signal windowSnapshotCaptured(string taskId, string imageUrl)

    readonly property bool hasOpenPopover: primarySurface.menuOpen || secondarySurface.menuOpen || dividerMenuOpen

    function closePopovers() {
        primarySurface.menuOpen = false
        secondarySurface.menuOpen = false
        dividerMenuOpen = false
    }

    function toggleActiveWindowMenu() {
        if (splitActive && naomiWM && naomiWM.activeTaskId === secondaryId) {
            primarySurface.menuOpen = false
            dividerMenuOpen = false
            secondarySurface.menuOpen = !secondarySurface.menuOpen
        } else if (primaryId !== "") {
            secondarySurface.menuOpen = false
            dividerMenuOpen = false
            primarySurface.menuOpen = !primarySurface.menuOpen
        }
    }

    readonly property string mode: naomiWM ? naomiWM.stageMode : "home"
    readonly property string primaryId: naomiWM ? naomiWM.primaryTaskId : ""
    readonly property string secondaryId: naomiWM ? naomiWM.secondaryTaskId : ""
    readonly property string floatingId: naomiWM ? naomiWM.floatingTaskId : ""
    readonly property bool splitActive: mode === "split" && primaryId !== "" && secondaryId !== ""
    readonly property bool mainVisible: (mode === "fullscreen" || mode === "split") && primaryId !== ""
    readonly property bool immersive: naomiWM ? naomiWM.activeImmersive : false
    readonly property bool isPipFloating: naomiWM !== null && naomiWM.floatingMode === "pip"

    readonly property real topInset: immersive ? 0 : ThemePriliv.statusBarHeight
    readonly property real bottomInset: immersive ? 0 : 18
    readonly property real dividerThickness: 12

    // 1:1 синхронный IME resize от KeyboardPanel.visibleHeight (убрано двойное отставание пружин!)
    readonly property real imeResizeValue: (naomiWM && naomiWM.imeMode === "resize") ? naomiWM.imeInsetHeight : 0

    SpringValue {
        id: imePanSpring
        response: 0.22
        dampingRatio: 0.90
        reducedMotion: ThemePriliv.reducedMotion
        target: naomiWM ? naomiWM.imePanOffset : 0
    }

    // Пружина пропорции Split-Screen (response = 0.28 s, dampingRatio = 0.94)
    SpringValue {
        id: splitSpring
        response: 0.28
        dampingRatio: 0.94
        reducedMotion: ThemePriliv.reducedMotion
        target: naomiWM ? naomiWM.splitRatio : 0.5
        Component.onCompleted: jumpTo(naomiWM ? naomiWM.splitRatio : 0.5)
    }

    // Пружины положения плавающего окна / PiP
    SpringValue {
        id: floatXSpring
        response: 0.28
        dampingRatio: 0.88
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(naomiWM ? naomiWM.floatingRect.x : 960)
    }
    SpringValue {
        id: floatYSpring
        response: 0.28
        dampingRatio: 0.88
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(naomiWM ? naomiWM.floatingRect.y : 88)
    }

    property bool floatDragging: false
    property bool dividerMenuOpen: false
    property bool pipControlsVisible: false
    Timer { id: pipControlsTimer; interval: 3200; onTriggered: stage.pipControlsVisible = false }

    function taskMeta(tid) {
        if (!naomiWM || !tid) return null
        const list = naomiWM.tasks || []
        return list.find(t => t.id === tid) || null
    }

    readonly property var primaryMeta: taskMeta(primaryId)
    readonly property var secondaryMeta: taskMeta(secondaryId)

    Connections {
        target: naomiWM
        function onStageChanged() {
            if (!dividerDrag.active)
                splitSpring.target = naomiWM.splitRatio
            if (!stage.splitActive)
                stage.dividerMenuOpen = false
            stage.syncSlots()
        }
        function onFloatingChanged() {
            if (!stage.floatDragging) {
                floatXSpring.target = naomiWM.floatingRect.x
                floatYSpring.target = naomiWM.floatingRect.y
                stage.syncSlots()
            }
        }
    }

    onWidthChanged: pushBounds()
    onHeightChanged: pushBounds()
    onTopInsetChanged: pushBounds()
    onBottomInsetChanged: pushBounds()
    onWindowVersionChanged: syncSlots()
    Component.onCompleted: {
        pushBounds()
        syncSlots()
    }

    function pushBounds() {
        if (naomiWM && width > 0 && height > 0)
            naomiWM.setStageBounds(width, height, topInset, bottomInset)
    }

    function attachWindowToSlot(w, slot, taskId) {
        if (!w || !slot)
            return
        if (w.parent !== slot)
            w.parent = slot
        if (w.area !== undefined)
            w.area = slot
        w.minimized = false
        w.visible = true
        w.z = 1

        if (w.android) {
            // AndroidWindow binds its own width/height to area
        } else if (w.hasOwnProperty("box") && w.hasOwnProperty("maximized")) {
            // WebWindow, TermWindow, GameWindow
            w.maximized = true
        } else if (w.hasOwnProperty("page") && w.hasOwnProperty("sideW")) {
            // Legacy SettingsWindow compatibility
            w.x = Qt.binding(() => Math.max(0, Math.round((slot.width - w.width) / 2)))
            w.y = Qt.binding(() => Math.max(8, Math.round((slot.height - w.height) / 2)))
        } else {
            // DeskWindow subclasses (FilesWindow, TabletSettingsWindow, SecondDisplayView, etc.)
            if (w.hasOwnProperty("maximized"))
                w.maximized = true
            w.x = 0
            w.y = 0
            w.width = Qt.binding(() => slot.width)
            w.height = Qt.binding(() => slot.height)
        }

        const isActive = naomiWM && naomiWM.activeTaskId === taskId
        w.active = isActive
        if (isActive && typeof w.takeFocus === "function")
            Qt.callLater(() => { if (w && w.active && !w.minimized) w.takeFocus() })
    }

    function parkWindow(w, taskId) {
        if (!w)
            return
        // Захватываем одноразовую миниатюру 480x300 ДО скрытия окна (LastFrameCache для Recents 2.0)
        if (taskId && !w.minimized && w.visible && w.opacity > 0.5 && w.width > 40 && w.height > 40
                && typeof w.grabToImage === "function") {
            const capId = taskId
            w.grabToImage(function(res) {
                if (res && res.url)
                    stage.windowSnapshotCaptured(capId, res.url.toString())
            }, Qt.size(480, 300))
        }
        w.active = false
        w.minimized = true
        if (w.parent !== hiddenPool)
            w.parent = hiddenPool
    }

    function syncSlots() {
        const map = stage.windowMap || ({})
        const pId = stage.mainVisible ? stage.primaryId : ""
        const sId = stage.splitActive ? stage.secondaryId : ""
        const fId = (stage.floatingId !== "" && naomiWM && naomiWM.floatingDockedEdge === 0) ? stage.floatingId : ""

        for (const id in map) {
            const w = map[id]
            if (!w)
                continue
            if (id === pId)
                attachWindowToSlot(w, primarySurface.contentHost, id)
            else if (id === sId)
                attachWindowToSlot(w, secondarySurface.contentHost, id)
            else if (id === fId)
                attachWindowToSlot(w, floatingBody, id)
            else
                parkWindow(w, id)
        }
    }

    // Невидимый пул для фоновых (свёрнутых/замороженных) живых окон
    Item {
        id: hiddenPool
        visible: false
        width: stage.width
        height: stage.height
    }

    // Нижняя тёмная подложка под полосу жеста
    Rectangle {
        visible: stage.mainVisible && !stage.immersive && stage.stageOpacity > 0.01 && stage.gestureScale > 0.98
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: stage.bottomInset
        color: ThemePriliv.bgNight
        opacity: stage.stageOpacity
    }

    // ---------- Основная сцена (Fullscreen / Smart Split-Screen) ----------
    readonly property bool floatingIsActive: stage.floatingId !== "" && naomiWM && naomiWM.activeTaskId === stage.floatingId && naomiWM.floatingDockedEdge === 0

    Item {
        id: stageBody
        visible: stage.mainVisible && stage.stageOpacity > 0.01
        x: stage.gestureOffsetX + (stage.floatingIsActive ? 0 : stage.backPeekX)
        y: stage.topInset - imePanSpring.value + stage.gestureOffsetY
        width: stage.width
        height: Math.max(200, stage.height - stage.topInset - stage.bottomInset - stage.imeResizeValue)
        opacity: stage.stageOpacity
        scale: stage.gestureScale * (stage.floatingIsActive ? 1.0 : stage.backPeekScale)
        transformOrigin: Item.Center

        Rectangle {
            anchors.fill: parent
            radius: stage.gestureRadius
            color: ThemePriliv.bgNight
        }

        readonly property real usablePrimaryLen: stage.portrait
            ? Math.max(120, Math.min(Math.max(120, height - stage.dividerThickness - 120),
                                     Math.round((height - stage.dividerThickness) * splitSpring.value)))
            : Math.max(200, Math.min(Math.max(200, width - stage.dividerThickness - 200),
                                     Math.round((width - stage.dividerThickness) * splitSpring.value)))

        // Основной слот (Fullscreen или Левый/Верхний в Split-Screen)
        UnifiedSceneSurface {
            id: primarySurface
            x: 0
            y: 0
            width: stage.splitActive ? (stage.portrait ? parent.width : stageBody.usablePrimaryLen) : parent.width
            height: stage.splitActive ? (stage.portrait ? stageBody.usablePrimaryLen : parent.height) : parent.height
            taskId: stage.primaryId
            title: stage.primaryMeta ? (stage.primaryMeta.title || "") : ""
            active: naomiWM !== null && naomiWM.activeTaskId === stage.primaryId
            splitActive: stage.splitActive
            immersive: stage.immersive
            pinned: stage.primaryMeta ? !!stage.primaryMeta.pinned : false
            supportsSplit: stage.primaryMeta ? (stage.primaryMeta.supportsSplit !== false) : true
            supportsPip: stage.primaryMeta ? !!stage.primaryMeta.supportsPip : false
            portrait: stage.portrait
            snapshotActive: dividerDrag.active
            onMenuOpened: { secondarySurface.menuOpen = false; stage.dividerMenuOpen = false }
            onFocusedRequested: (tid) => stage.windowFocused(tid)
            onSplitRequested: (tid, side) => { if (naomiWM) naomiWM.assignSplit(tid, side) }
            onFloatRequested: (tid, mode) => { if (naomiWM) naomiWM.openFloating(tid, mode) }
            onPinToggled: (tid, pin) => { if (naomiWM) naomiWM.setTaskPinned(tid, pin) }
            onProfileRequested: (tid) => stage.windowProfileRequested(tid)
            onCloseRequested: (tid) => { if (naomiWM) naomiWM.closeTask(tid) }
        }

        // Второй слот Split-Screen (Правый в ландшафте / Нижний в портрете)
        UnifiedSceneSurface {
            id: secondarySurface
            visible: stage.splitActive
            x: stage.portrait ? 0 : (primarySurface.width + stage.dividerThickness)
            y: stage.portrait ? (primarySurface.height + stage.dividerThickness) : 0
            width: stage.portrait ? parent.width : Math.max(120, parent.width - x)
            height: stage.portrait ? Math.max(120, parent.height - y) : parent.height
            taskId: stage.secondaryId
            title: stage.secondaryMeta ? (stage.secondaryMeta.title || "") : ""
            active: naomiWM !== null && naomiWM.activeTaskId === stage.secondaryId
            splitActive: stage.splitActive
            immersive: stage.immersive
            pinned: stage.secondaryMeta ? !!stage.secondaryMeta.pinned : false
            supportsSplit: stage.secondaryMeta ? (stage.secondaryMeta.supportsSplit !== false) : true
            supportsPip: stage.secondaryMeta ? !!stage.secondaryMeta.supportsPip : false
            portrait: stage.portrait
            snapshotActive: dividerDrag.active
            onMenuOpened: { primarySurface.menuOpen = false; stage.dividerMenuOpen = false }
            onFocusedRequested: (tid) => stage.windowFocused(tid)
            onSplitRequested: (tid, side) => { if (naomiWM) naomiWM.assignSplit(tid, side) }
            onFloatRequested: (tid, mode) => { if (naomiWM) naomiWM.openFloating(tid, mode) }
            onPinToggled: (tid, pin) => { if (naomiWM) naomiWM.setTaskPinned(tid, pin) }
            onProfileRequested: (tid) => stage.windowProfileRequested(tid)
            onCloseRequested: (tid) => { if (naomiWM) naomiWM.closeTask(tid) }
        }

        // ---------- Разделитель Smart Split-Screen (12 dp визуально, 36 dp зона захвата) ----------
        Item {
            id: dividerHit
            visible: stage.splitActive
            z: 14
            x: stage.portrait ? 0 : (primarySurface.width - 12)
            y: stage.portrait ? (primarySurface.height - 12) : 0
            width: stage.portrait ? parent.width : (stage.dividerThickness + 24)
            height: stage.portrait ? (stage.dividerThickness + 24) : parent.height

            Rectangle {
                anchors.centerIn: parent
                width: stage.portrait ? parent.width : stage.dividerThickness
                height: stage.portrait ? stage.dividerThickness : parent.height
                color: dividerDrag.active || stage.dividerMenuOpen ? ThemePriliv.surfaceRaised : ThemePriliv.bgNight

                // Ручка-капсула по центру разделителя
                Rectangle {
                    anchors.centerIn: parent
                    width: stage.portrait ? 60 : 4
                    height: stage.portrait ? 4 : 60
                    radius: 2
                    color: dividerDrag.active || stage.dividerMenuOpen ? ThemePriliv.accent : ThemePriliv.rimColor
                }
            }

            property real rawRatio: 0.5

            DragHandler {
                id: dividerDrag
                target: null
                xAxis.enabled: !stage.portrait
                yAxis.enabled: stage.portrait
                onActiveChanged: {
                    if (active) {
                        stage.dividerMenuOpen = false
                        dividerHit.rawRatio = splitSpring.value
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(8)
                    } else if (naomiWM) {
                        if (dividerHit.rawRatio < 0.16) {
                            naomiWM.exitSplit("secondary")
                        } else if (dividerHit.rawRatio > 0.84) {
                            naomiWM.exitSplit("primary")
                        } else {
                            const snapped = naomiWM.snapSplitRatio(dividerHit.rawRatio)
                            naomiWM.splitRatio = snapped
                            splitSpring.releaseTo(snapped, 0)
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                        }
                    }
                }
                onCentroidChanged: {
                    if (!active)
                        return
                    const p = dividerHit.mapToItem(stageBody, centroid.position.x, centroid.position.y)
                    const total = stage.portrait ? stageBody.height : stageBody.width
                    if (total > 100) {
                        const r = Math.max(0.10, Math.min(0.90, (stage.portrait ? p.y : p.x) / total))
                        dividerHit.rawRatio = r
                        splitSpring.dragTo(r)
                    }
                }
            }

            // Одиночный тап -> меню Smart Split (35:65 / 50:50 / 65:35 / ★ В док), двойной тап -> мгновенный обмен
            TapHandler {
                onTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(8)
                    stage.dividerMenuOpen = !stage.dividerMenuOpen
                }
                onDoubleTapped: {
                    stage.dividerMenuOpen = false
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(12)
                    if (naomiWM)
                        naomiWM.swapSplit()
                }
            }
        }

        // Меню разделителя Smart Split-Screen
        SplitDividerPopover {
            anchors.fill: parent
            z: 24
            open: stage.dividerMenuOpen && stage.splitActive
            currentRatio: splitSpring.value
            onCloseRequested: stage.dividerMenuOpen = false
            onSwapRequested: if (naomiWM) naomiWM.swapSplit()
            onRatioSelected: (r) => {
                if (naomiWM) {
                    naomiWM.setSplitRatioPreset(r)
                    splitSpring.releaseTo(r, 0)
                }
            }
            onSavePairRequested: {
                if (naomiWM && naomiWM.saveCurrentAppPair())
                    stage.appPairSaved()
            }
        }

        // Светлая рамка-кромка при 1:1 уменьшении окна в жесте «Домой» / Predictive Back
        Rectangle {
            visible: stage.gestureRadius > 0.5 || stage.backPeekScale < 0.995
            anchors.fill: parent
            radius: Math.max(stage.gestureRadius, stage.backPeekScale < 0.995 ? 24 : 0)
            color: "transparent"
            border.width: 2
            border.color: ThemePriliv.rimBright
            z: 28
        }
    }

    // ---------- Плавающее окно (Freeform) / Системный PiP ----------
    readonly property string floatingTitle: {
        const found = taskMeta(stage.floatingId)
        return found ? (found.title || "Окно") : "Окно"
    }

    Item {
        id: floatingWindow
        visible: stage.floatingId !== "" && naomiWM && naomiWM.floatingDockedEdge === 0
        z: 40
        x: floatXSpring.value + (stage.floatingIsActive ? stage.backPeekX : 0)
        y: floatYSpring.value
        width: naomiWM ? Math.max(stage.isPipFloating ? 280 : 320, naomiWM.floatingRect.width) : 420
        height: naomiWM ? Math.max(stage.isPipFloating ? 168 : 260, naomiWM.floatingRect.height) : 540
        scale: stage.floatingIsActive ? stage.backPeekScale : 1.0
        transformOrigin: Item.Center

        PrilivSurface {
            anchors.fill: parent
            radius: stage.isPipFloating ? 20 : ThemePriliv.radiusCard
            fillColor: stage.isPipFloating ? "#000000" : ThemePriliv.glassPanel
            borderColor: (naomiWM && naomiWM.activeTaskId === stage.floatingId) ? ThemePriliv.accent : ThemePriliv.rimColor
            borderWidth: 1.5
            elevated: true
        }

        // Заголовок Freeform (52 dp) — скрыт в безрамочном режиме PiP
        Item {
            id: floatHeader
            visible: !stage.isPipFloating
            width: parent.width
            height: visible ? 52 : 0

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                width: 44; height: 4; radius: 2
                color: headerDrag.active ? ThemePriliv.accent : ThemePriliv.rimColor
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 16
                anchors.right: floatBtns.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                elide: Text.ElideRight
                text: stage.floatingTitle
                font.family: ThemePriliv.fontBody
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: ThemePriliv.textPrimary
            }

            DragHandler {
                id: headerDrag
                target: null
                property real startX: 0
                property real startY: 0
                property real startWinX: 0
                property real startWinY: 0
                property real lastX: 0
                property real lastY: 0
                property real lastMs: 0
                property real vx: 0
                property real vy: 0
                onActiveChanged: {
                    stage.floatDragging = active
                    if (active) {
                        if (stage.floatingId !== "")
                            stage.windowFocused(stage.floatingId)
                        const p = floatHeader.mapToItem(stage, centroid.position.x, centroid.position.y)
                        startX = p.x; startY = p.y
                        startWinX = floatXSpring.value; startWinY = floatYSpring.value
                        lastX = p.x; lastY = p.y
                        lastMs = Date.now()
                        vx = 0; vy = 0
                        floatXSpring.interrupt()
                        floatYSpring.interrupt()
                    } else if (naomiWM) {
                        const r = naomiWM.snapFloatingToCorner(floatXSpring.value, floatYSpring.value, vx, vy)
                        floatXSpring.releaseTo(r.x, vx * 0.45)
                        floatYSpring.releaseTo(r.y, vy * 0.45)
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                    }
                }
                onCentroidChanged: {
                    if (!active)
                        return
                    const p = floatHeader.mapToItem(stage, centroid.position.x, centroid.position.y)
                    const now = Date.now()
                    const dt = Math.max(0.008, (now - lastMs) / 1000.0)
                    vx = (p.x - lastX) / dt
                    vy = (p.y - lastY) / dt
                    lastX = p.x; lastY = p.y; lastMs = now
                    floatXSpring.dragTo(startWinX + (p.x - startX))
                    floatYSpring.dragTo(Math.max(stage.topInset + 8, startWinY + (p.y - startY)))
                }
            }

            Row {
                id: floatBtns
                anchors.right: parent.right
                anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                // Переключить в компактный PiP 16:9
                Rectangle {
                    width: 40; height: 40; radius: 12
                    color: pipModeTap.pressed ? ThemePriliv.accentSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "pip"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 19
                        color: ThemePriliv.focus
                    }
                    TapHandler {
                        id: pipModeTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            if (naomiWM)
                                naomiWM.setFloatingMode("pip", 16.0 / 9.0)
                        }
                    }
                }

                // Развернуть на весь экран
                Rectangle {
                    width: 40; height: 40; radius: 12
                    color: expTap.pressed ? ThemePriliv.accentSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "open_in_full"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 19
                        color: ThemePriliv.textPrimary
                    }
                    TapHandler {
                        id: expTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            if (naomiWM)
                                naomiWM.promoteFloatingToFullscreen()
                        }
                    }
                }

                // Закрыть плавающее окно
                Rectangle {
                    width: 40; height: 40; radius: 12
                    color: clsTap.pressed ? ThemePriliv.statusDangerSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 19
                        color: ThemePriliv.textPrimary
                    }
                    TapHandler {
                        id: clsTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            if (naomiWM)
                                naomiWM.closeFloating()
                        }
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: ThemePriliv.rimSoft
            }
        }

        // Содержимое плавающего окна / PiP
        Item {
            id: floatingBody
            x: 1
            y: floatHeader.height + (stage.isPipFloating ? 1 : 0)
            width: parent.width - 2
            height: Math.max(120, parent.height - floatHeader.height - (stage.isPipFloating ? 2 : 1))
            clip: true
        }

        // Безрамочное перетаскивание и вызов мини-панели в режиме System PiP
        Item {
            visible: stage.isPipFloating
            anchors.fill: floatingBody
            z: 6

            TapHandler {
                onTapped: {
                    if (stage.floatingId !== "")
                        stage.windowFocused(stage.floatingId)
                    stage.pipControlsVisible = !stage.pipControlsVisible
                    if (stage.pipControlsVisible)
                        pipControlsTimer.restart()
                }
                onDoubleTapped: {
                    if (naomiWM)
                        naomiWM.promoteFloatingToFullscreen()
                }
            }

            // Щипок 2 пальцами (Pinch-to-Resize 280..560 dp) для System PiP
            PinchHandler {
                id: pipPinch
                target: null
                property real startW: 400
                onActiveChanged: {
                    stage.floatDragging = active
                    if (active) {
                        if (stage.floatingId !== "")
                            stage.windowFocused(stage.floatingId)
                        startW = floatingWindow.width
                    } else if (naomiWM) {
                        floatXSpring.jumpTo(naomiWM.floatingRect.x)
                        floatYSpring.jumpTo(naomiWM.floatingRect.y)
                        stage.syncSlots()
                    }
                }
                onActiveScaleChanged: {
                    if (!active || !naomiWM) return
                    const targetW = Math.max(280, Math.min(560, startW * activeScale))
                    naomiWM.moveFloating(floatXSpring.value, floatYSpring.value, targetW, 0)
                }
            }

            DragHandler {
                id: pipDrag
                target: null
                property real startX: 0
                property real startY: 0
                property real startWinX: 0
                property real startWinY: 0
                property real lastX: 0
                property real lastY: 0
                property real lastMs: 0
                property real vx: 0
                property real vy: 0
                onActiveChanged: {
                    stage.floatDragging = active
                    if (active) {
                        if (stage.floatingId !== "")
                            stage.windowFocused(stage.floatingId)
                        const p = floatingWindow.mapToItem(stage, centroid.position.x, centroid.position.y)
                        startX = p.x; startY = p.y
                        startWinX = floatXSpring.value; startWinY = floatYSpring.value
                        lastX = p.x; lastY = p.y; lastMs = Date.now(); vx = 0; vy = 0
                        floatXSpring.interrupt(); floatYSpring.interrupt()
                    } else if (naomiWM) {
                        const r = naomiWM.snapFloatingToCorner(floatXSpring.value, floatYSpring.value, vx, vy)
                        floatXSpring.releaseTo(r.x, vx * 0.45)
                        floatYSpring.releaseTo(r.y, vy * 0.45)
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                    }
                }
                onCentroidChanged: {
                    if (!active) return
                    const p = floatingWindow.mapToItem(stage, centroid.position.x, centroid.position.y)
                    const now = Date.now()
                    const dt = Math.max(0.008, (now - lastMs) / 1000.0)
                    vx = (p.x - lastX) / dt; vy = (p.y - lastY) / dt
                    lastX = p.x; lastY = p.y; lastMs = now
                    floatXSpring.dragTo(startWinX + (p.x - startX))
                    floatYSpring.dragTo(Math.max(stage.topInset + 8, startWinY + (p.y - startY)))
                }
            }

            // Плавающие кнопки PiP (появляются по тапу на 3.2 с)
            Rectangle {
                visible: stage.pipControlsVisible
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                width: pipRow.implicitWidth + 14
                height: 40
                radius: 14
                color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.84)
                border.width: 1; border.color: ThemePriliv.rimColor
                z: 10

                Row {
                    id: pipRow
                    anchors.centerIn: parent
                    spacing: 4
                    // Кнопка Play/Pause в 1 тап прямо в PiP при активном MPRIS-медиа
                    Rectangle {
                        visible: naomiTabletBridge !== null && naomiTabletBridge.hasMedia
                        width: 34; height: 34; radius: 10
                        color: pipPlayArea.pressed ? ThemePriliv.accentSoft : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: (naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: ThemePriliv.accent
                        }
                        MouseArea {
                            id: pipPlayArea
                            anchors.fill: parent
                            onClicked: {
                                pipControlsTimer.restart()
                                if (naomiTabletBridge) naomiTabletBridge.mediaPlayPause()
                            }
                        }
                    }
                    Rectangle {
                        width: 34; height: 34; radius: 10
                        color: pipFreeArea.pressed ? ThemePriliv.accentSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "web_asset"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.focus }
                        MouseArea { id: pipFreeArea; anchors.fill: parent; onClicked: if (naomiWM) naomiWM.setFloatingMode("freeform", 0) }
                    }
                    Rectangle {
                        width: 34; height: 34; radius: 10
                        color: pipFullArea.pressed ? ThemePriliv.accentSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "open_in_full"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.textPrimary }
                        MouseArea { id: pipFullArea; anchors.fill: parent; onClicked: if (naomiWM) naomiWM.promoteFloatingToFullscreen() }
                    }
                    Rectangle {
                        width: 34; height: 34; radius: 10
                        color: pipClsArea.pressed ? ThemePriliv.statusDangerSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "close"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.statusDanger }
                        MouseArea { id: pipClsArea; anchors.fill: parent; onClicked: if (naomiWM) naomiWM.closeFloating() }
                    }
                }
            }
        }

        // Нижний правый уголок изменения размера (36×36 dp; в безрамочном PiP виден только при открытых контролах)
        Item {
            id: resizeHandle
            visible: !stage.isPipFloating || stage.pipControlsVisible
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            width: 36; height: 36
            z: 8

            Text {
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 6
                text: "drag_handle"
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 16
                color: resizeDrag.active ? ThemePriliv.accent : ThemePriliv.textMuted
            }

            DragHandler {
                id: resizeDrag
                target: null
                property real startX: 0
                property real startY: 0
                property real startW: 400
                property real startH: 540
                onActiveChanged: {
                    stage.floatDragging = active
                    if (active) {
                        const p = resizeHandle.mapToItem(stage, centroid.position.x, centroid.position.y)
                        startX = p.x; startY = p.y
                        startW = floatingWindow.width
                        startH = floatingWindow.height
                    } else if (naomiWM) {
                        floatXSpring.jumpTo(naomiWM.floatingRect.x)
                        floatYSpring.jumpTo(naomiWM.floatingRect.y)
                        stage.syncSlots()
                    }
                }
                onCentroidChanged: {
                    if (!active || !naomiWM)
                        return
                    const p = resizeHandle.mapToItem(stage, centroid.position.x, centroid.position.y)
                    naomiWM.moveFloating(floatXSpring.value, floatYSpring.value,
                                         startW + (p.x - startX), startH + (p.y - startY))
                }
            }
        }
    }

    // ---------- Корешок припаркованного у края плавающего окна (28×96 dp Edge Spine) ----------
    Rectangle {
        visible: stage.floatingId !== "" && naomiWM && naomiWM.floatingDockedEdge !== 0
        z: 42
        readonly property bool onLeft: naomiWM && naomiWM.floatingDockedEdge < 0
        x: onLeft ? 0 : (stage.width - width)
        y: naomiWM ? Math.max(stage.topInset + 24, Math.min(stage.height - 140, naomiWM.floatingRect.y)) : 200
        width: 28
        height: 96
        radius: 14
        color: dockTabTap.pressed ? ThemePriliv.accent : ThemePriliv.glassCardHigh
        border.width: 1
        border.color: ThemePriliv.accent

        Column {
            anchors.centerIn: parent
            spacing: 6
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 6; height: 6; radius: 3
                color: dockTabTap.pressed ? ThemePriliv.accentText : ThemePriliv.statusActive
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: parent.parent.onLeft ? "chevron_right" : "chevron_left"
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 22
                color: dockTabTap.pressed ? ThemePriliv.accentText : ThemePriliv.textPrimary
            }
        }

        TapHandler {
            id: dockTabTap
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(12)
                if (naomiWM) {
                    // Стартуем пружину строго из-за того края, у которого припаркован корешок
                    floatXSpring.jumpTo(parent.onLeft ? -floatingWindow.width : stage.width)
                    naomiWM.undockFloating()
                    stage.syncSlots()
                }
            }
        }
    }
}
