// Сцена окон планшетной оболочки «Прилив»:
// Fullscreen, Split-Screen (50/50, 70/30, 30/70; горизонтальный в ландшафте, вертикальный в портрете),
// Floating / PiP с магнитной привязкой к 4 углам и парковкой у края,
// плавный IME adjustResize/adjustPan на пружине и 1:1 живая трансформация для жеста «Домой» / Quick-Switch.
import QtQuick
import Popka.Ui
import Naomi.Tablet

Item {
    id: stage
    property bool portrait: width < height
    property var windowMap: ({})         // taskId -> QQuickItem window instance
    property int windowVersion: 0        // incremented when windowMap mutates

    // Живые параметры жестов от TabletShell (1:1 с пальцем + пружина)
    property real gestureScale: 1.0
    property real gestureOffsetX: 0.0
    property real gestureOffsetY: 0.0
    property real gestureRadius: 0.0
    property real stageOpacity: 1.0

    signal windowFocused(string taskId)

    readonly property string mode: naomiWM ? naomiWM.stageMode : "home"
    readonly property string primaryId: naomiWM ? naomiWM.primaryTaskId : ""
    readonly property string secondaryId: naomiWM ? naomiWM.secondaryTaskId : ""
    readonly property string floatingId: naomiWM ? naomiWM.floatingTaskId : ""
    readonly property bool splitActive: mode === "split" && primaryId !== "" && secondaryId !== ""
    readonly property bool mainVisible: (mode === "fullscreen" || mode === "split") && primaryId !== ""
    readonly property bool immersive: naomiWM ? naomiWM.activeImmersive : false

    readonly property real topInset: immersive ? 0 : ThemePriliv.statusBarHeight
    readonly property real bottomInset: immersive ? 0 : 18
    readonly property real dividerThickness: 12

    // Пружина IME (Android 14/15 spec: response = 0.24 s, dampingRatio = 0.88)
    SpringValue {
        id: imeResizeSpring
        response: 0.24
        dampingRatio: 0.88
        reducedMotion: ThemePriliv.reducedMotion
        target: (naomiWM && naomiWM.imeMode === "resize") ? naomiWM.imeInsetHeight : 0
    }

    SpringValue {
        id: imePanSpring
        response: 0.24
        dampingRatio: 0.88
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

    // Пружины положения плавающего окна PiP
    SpringValue {
        id: floatXSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(naomiWM ? naomiWM.floatingRect.x : 960)
    }
    SpringValue {
        id: floatYSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: ThemePriliv.reducedMotion
        Component.onCompleted: jumpTo(naomiWM ? naomiWM.floatingRect.y : 88)
    }

    property bool floatDragging: false

    Connections {
        target: naomiWM
        function onStageChanged() {
            if (!dividerDrag.active)
                splitSpring.target = naomiWM.splitRatio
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
            // SettingsWindow: preserve its internal split sizing and center cleanly in slot
            w.x = Qt.binding(() => Math.max(0, Math.round((slot.width - w.width) / 2)))
            w.y = Qt.binding(() => Math.max(8, Math.round((slot.height - w.height) / 2)))
        } else {
            // DeskWindow subclasses (FilesWindow, etc.)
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

    function parkWindow(w) {
        if (!w)
            return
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
                attachWindowToSlot(w, primarySlot, id)
            else if (id === sId)
                attachWindowToSlot(w, secondarySlot, id)
            else if (id === fId)
                attachWindowToSlot(w, floatingBody, id)
            else
                parkWindow(w)
        }
    }

    // Невидимый пул для фоновых (свёрнутых/замороженных) живых окон
    Item {
        id: hiddenPool
        visible: false
        width: stage.width
        height: stage.height
    }

    // Нижняя тёмная подложка под полосу жеста (чтобы обои не просвечивали зелёной полосой под окнами)
    Rectangle {
        visible: stage.mainVisible && !stage.immersive && stage.stageOpacity > 0.01 && stage.gestureScale > 0.98
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: stage.bottomInset
        color: ThemePriliv.bgNight
        opacity: stage.stageOpacity
    }

    // ---------- Основная сцена (Fullscreen / Split-Screen) ----------
    Item {
        id: stageBody
        visible: stage.mainVisible && stage.stageOpacity > 0.01
        x: stage.gestureOffsetX
        y: stage.topInset - imePanSpring.value + stage.gestureOffsetY
        width: stage.width
        height: Math.max(200, stage.height - stage.topInset - stage.bottomInset - imeResizeSpring.value)
        opacity: stage.stageOpacity
        scale: stage.gestureScale
        transformOrigin: Item.Center

        // Тёмная подложка сцены (за окнами типа SettingsWindow)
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
        Item {
            id: primarySlot
            x: 0
            y: 0
            width: stage.splitActive ? (stage.portrait ? parent.width : stageBody.usablePrimaryLen) : parent.width
            height: stage.splitActive ? (stage.portrait ? stageBody.usablePrimaryLen : parent.height) : parent.height
            clip: true

            TapHandler {
                enabled: stage.splitActive
                gesturePolicy: TapHandler.DragThreshold
                grabPermissions: PointerHandler.ApprovesTakeOverByAnything
                onPressedChanged: {
                    if (pressed && stage.primaryId !== "" && naomiWM && naomiWM.activeTaskId !== stage.primaryId)
                        stage.windowFocused(stage.primaryId)
                }
            }
        }

        // Индикатор активной половины в Split-Screen (первый слот)
        Rectangle {
            visible: stage.splitActive
            x: primarySlot.x; y: primarySlot.y
            width: primarySlot.width; height: primarySlot.height
            color: "transparent"
            border.width: (naomiWM && naomiWM.activeTaskId === stage.primaryId) ? 2 : 1
            border.color: (naomiWM && naomiWM.activeTaskId === stage.primaryId) ? ThemePriliv.accent : ThemePriliv.rimSoft
            z: 5
        }

        // Второй слот Split-Screen (Правый в ландшафте / Нижний в портрете)
        Item {
            id: secondarySlot
            visible: stage.splitActive
            x: stage.portrait ? 0 : (primarySlot.width + stage.dividerThickness)
            y: stage.portrait ? (primarySlot.height + stage.dividerThickness) : 0
            width: stage.portrait ? parent.width : Math.max(120, parent.width - x)
            height: stage.portrait ? Math.max(120, parent.height - y) : parent.height
            clip: true

            TapHandler {
                enabled: stage.splitActive
                gesturePolicy: TapHandler.DragThreshold
                grabPermissions: PointerHandler.ApprovesTakeOverByAnything
                onPressedChanged: {
                    if (pressed && stage.secondaryId !== "" && naomiWM && naomiWM.activeTaskId !== stage.secondaryId)
                        stage.windowFocused(stage.secondaryId)
                }
            }
        }

        // Индикатор активной половины в Split-Screen (второй слот)
        Rectangle {
            visible: stage.splitActive
            x: secondarySlot.x; y: secondarySlot.y
            width: secondarySlot.width; height: secondarySlot.height
            color: "transparent"
            border.width: (naomiWM && naomiWM.activeTaskId === stage.secondaryId) ? 2 : 1
            border.color: (naomiWM && naomiWM.activeTaskId === stage.secondaryId) ? ThemePriliv.accent : ThemePriliv.rimSoft
            z: 5
        }

        // ---------- Разделитель Split-Screen (12 dp визуально, 36 dp зона захвата) ----------
        Item {
            id: dividerHit
            visible: stage.splitActive
            z: 12
            x: stage.portrait ? 0 : (primarySlot.width - 12)
            y: stage.portrait ? (primarySlot.height - 12) : 0
            width: stage.portrait ? parent.width : (stage.dividerThickness + 24)
            height: stage.portrait ? (stage.dividerThickness + 24) : parent.height

            // Видимая полоса 12 dp
            Rectangle {
                anchors.centerIn: parent
                width: stage.portrait ? parent.width : stage.dividerThickness
                height: stage.portrait ? stage.dividerThickness : parent.height
                color: dividerDrag.active ? ThemePriliv.surfaceRaised : ThemePriliv.bgNight

                // Ручка-капсула по центру разделителя
                Rectangle {
                    anchors.centerIn: parent
                    width: stage.portrait ? 56 : 4
                    height: stage.portrait ? 4 : 56
                    radius: 2
                    color: dividerDrag.active ? ThemePriliv.accent : ThemePriliv.rimColor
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

            // Двойной тап по разделителю меняет окна местами
            TapHandler {
                onDoubleTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(12)
                    if (naomiWM)
                        naomiWM.swapSplit()
                }
            }
        }

        // Светлая рамка-кромка при 1:1 уменьшении окна в жесте «Домой»
        Rectangle {
            visible: stage.gestureRadius > 0.5
            anchors.fill: parent
            radius: stage.gestureRadius
            color: "transparent"
            border.width: 2
            border.color: ThemePriliv.rimBright
            z: 20
        }
    }

    // ---------- Плавающее окно / PiP ----------
    readonly property string floatingTitle: {
        if (!naomiWM || stage.floatingId === "")
            return ""
        const list = naomiWM.tasks || []
        const found = list.find(t => t.id === stage.floatingId)
        return found ? (found.title || "Окно") : "Окно"
    }

    Item {
        id: floatingWindow
        visible: stage.floatingId !== "" && naomiWM && naomiWM.floatingDockedEdge === 0
        z: 40
        x: floatXSpring.value
        y: floatYSpring.value
        width: naomiWM ? Math.max(320, naomiWM.floatingRect.width) : 400
        height: naomiWM ? Math.max(260, naomiWM.floatingRect.height) : 540

        PrilivSurface {
            anchors.fill: parent
            radius: ThemePriliv.radiusCard
            fillColor: ThemePriliv.glassPanel
            borderColor: (naomiWM && naomiWM.activeTaskId === stage.floatingId) ? ThemePriliv.accent : ThemePriliv.rimColor
            borderWidth: 1.5
            elevated: true
        }

        // Заголовок 56 dp: перетаскивание окна, разворачивание на весь экран и закрытие
        Item {
            id: floatHeader
            width: parent.width
            height: 56

            // Индикатор захвата сверху по центру
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 7
                width: 44; height: 4; radius: 2
                color: headerDrag.active ? ThemePriliv.accent : ThemePriliv.rimColor
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 18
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
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                spacing: 4

                // Развернуть на весь экран
                Rectangle {
                    width: 44; height: 44; radius: 14
                    color: expTap.pressed ? ThemePriliv.accentSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "open_in_full"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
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
                    width: 44; height: 44; radius: 14
                    color: clsTap.pressed ? ThemePriliv.statusDangerSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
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

        // Содержимое плавающего окна
        Item {
            id: floatingBody
            x: 1
            y: floatHeader.height
            width: parent.width - 2
            height: Math.max(120, parent.height - floatHeader.height - 1)
            clip: true
        }

        // Нижний правый уголок изменения размера (36×36 dp)
        Item {
            id: resizeHandle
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

    // ---------- Ярлычок припаркованного у края плавающего окна ----------
    Rectangle {
        visible: stage.floatingId !== "" && naomiWM && naomiWM.floatingDockedEdge !== 0
        z: 42
        readonly property bool onLeft: naomiWM && naomiWM.floatingDockedEdge < 0
        x: onLeft ? 0 : (stage.width - width)
        y: naomiWM ? Math.max(stage.topInset + 24, Math.min(stage.height - 140, naomiWM.floatingRect.y)) : 200
        width: 32
        height: 96
        radius: 16
        color: dockTabTap.pressed ? ThemePriliv.accent : ThemePriliv.glassCardHigh
        border.width: 1
        border.color: ThemePriliv.accent

        Text {
            anchors.centerIn: parent
            text: parent.onLeft ? "chevron_right" : "chevron_left"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 24
            color: dockTabTap.pressed ? ThemePriliv.accentText : ThemePriliv.textPrimary
        }

        TapHandler {
            id: dockTabTap
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(12)
                if (naomiWM) {
                    naomiWM.undockFloating()
                    stage.syncSlots()
                }
            }
        }
    }
}
