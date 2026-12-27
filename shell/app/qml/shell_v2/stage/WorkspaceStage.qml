// Solaris Monolith WorkspaceStage (z:20):
// Manages ONLY ShellWindowHost instances with ZERO hasOwnProperty and ZERO dynamic Qt.binding.
// Supports Fullscreen, horizontal/vertical Split View (35/50/65, portrait 900x1440),
// 1 active floating slot (Freeform with 4-corner 36x36 dp resize OR chromeless System PiP,
// both supporting docked 28x96 dp edge spine + naomiGesture.setEdgeExclusionBand),
// 3 Workspaces, 1:1 IME resize/pan, async true-aspect grabToImage (F0585),
// and global naomiAndroid.setSeen / setWindows aggregation.
import QtQuick
import Naomi.Tablet
import Popka.Design

Item {
    id: stage
    property bool portrait: width < height
    property var hostMap: ({})          // flat taskId -> ShellWindowHost
    property int hostVersion: 0

    // Gesture-driven transforms from SolarisShell
    property real gestureScale: 1.0
    property real gestureOffsetX: 0.0
    property real gestureOffsetY: 0.0
    property real gestureRadius: 0.0
    property real stageOpacity: 1.0
    property real backPeekX: 0.0
    property real backPeekScale: 1.0

    signal windowFocused(string taskId)
    signal appPairSaved()
    signal windowSnapshotCaptured(string taskId, string imageUrl, real aspect)

    readonly property string mode: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.stageMode : "home"
    readonly property string primaryId: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.primaryTaskId : ""
    readonly property string secondaryId: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.secondaryTaskId : ""
    readonly property string floatingId: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.floatingTaskId : ""
    readonly property bool splitActive: mode === "split" && primaryId !== "" && secondaryId !== ""
    readonly property bool mainVisible: (mode === "fullscreen" || mode === "split") && primaryId !== ""
    readonly property bool immersive: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.activeImmersive : false
    readonly property bool isPipFloating: (typeof naomiWM !== "undefined" && naomiWM) && naomiWM.floatingMode === "pip"
    readonly property int dockedEdge: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.floatingDockedEdge : 0
    readonly property bool floatingVisible: floatingId !== "" && dockedEdge === 0
    readonly property bool floatingDocked: floatingId !== "" && dockedEdge !== 0
    readonly property bool floatingIsActive: floatingVisible && naomiWM && naomiWM.activeTaskId === floatingId

    readonly property real topInset: immersive ? 0 : Tokens.statusStripHeight
    readonly property real bottomInset: immersive ? 0 : 14
    readonly property real dividerThickness: 12

    readonly property bool hasOpenPopover: splitDivider.popoverOpen
    readonly property int runningAnimationCount: (imePanSpring.running ? 1 : 0)
                                                 + (splitSpring.running ? 1 : 0)
                                                 + (floatXSpring.running ? 1 : 0)
                                                 + (floatYSpring.running ? 1 : 0)

    readonly property bool popkaLinkFullscreen: {
        hostVersion
        if (mode !== "fullscreen" || primaryId === "")
            return false
        const h = hostMap[primaryId]
        return h !== undefined && h !== null && h.windowKind === "popkalink"
    }

    property bool floatDragging: false
    property bool floatResizing: false
    property bool pipControlsVisible: false

    Timer {
        id: pipControlsTimer
        interval: 3200
        onTriggered: stage.pipControlsVisible = false
    }

    function closePopovers() {
        splitDivider.popoverOpen = false
    }

    function taskMeta(tid) {
        if (typeof naomiWM === "undefined" || !naomiWM || !tid)
            return null
        const list = naomiWM.tasks || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i].id === tid)
                return list[i]
        }
        return null
    }

    // Returns structured snapshot list for DeskProbe::ShellState()
    function hostSnapshots() {
        const out = []
        const map = hostMap || ({})
        const keys = Object.keys(map)
        for (let i = 0; i < keys.length; ++i) {
            const id = keys[i]
            const h = map[id]
            if (!h)
                continue
            const pt = h.mapToItem(stage, 0, 0)
            out.push({
                taskId: h.taskId,
                appId: h.appId,
                kind: h.windowKind,
                ready: !!h.ready,
                hosted: !!h.hosted,
                active: !!h.active,
                unresponsive: !!h.unresponsive,
                pid: h.pid,
                rect: {
                    x: Math.round(pt.x),
                    y: Math.round(pt.y),
                    width: Math.round(h.width),
                    height: Math.round(h.height)
                }
            })
        }
        return out
    }

    // 1:1 synchronous IME resize from TabletWindowManager
    readonly property real imeResizeValue: (typeof naomiWM !== "undefined" && naomiWM && naomiWM.imeMode === "resize")
                                           ? naomiWM.imeInsetHeight : 0

    SpringValue {
        id: imePanSpring
        response: 0.22
        dampingRatio: 0.90
        reducedMotion: Tokens.reducedMotion
        target: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.imePanOffset : 0
    }

    SpringValue {
        id: splitSpring
        response: Tokens.springResponse
        dampingRatio: 0.94
        reducedMotion: Tokens.reducedMotion
        target: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.splitRatio : 0.5
        Component.onCompleted: jumpTo((typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.splitRatio : 0.5)
    }

    SpringValue {
        id: floatXSpring
        response: Tokens.springResponse
        dampingRatio: Tokens.springDamping
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo((typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.floatingRect.x : 960)
    }

    SpringValue {
        id: floatYSpring
        response: Tokens.springResponse
        dampingRatio: Tokens.springDamping
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo((typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.floatingRect.y : 88)
    }

    Connections {
        target: typeof naomiWM !== "undefined" ? naomiWM : null
        function onStageChanged() {
            if (!splitDivider.dragging)
                splitSpring.target = naomiWM.splitRatio
            if (!stage.splitActive)
                splitDivider.popoverOpen = false
            stage.syncSlots()
        }
        function onFloatingChanged() {
            if (!stage.floatDragging && !stage.floatResizing) {
                floatXSpring.target = naomiWM.floatingRect.x
                floatYSpring.target = naomiWM.floatingRect.y
            }
            stage.syncSlots()
            stage.syncDockedExclusionBand()
        }
        function onTasksChanged() {
            stage.syncTaskFlags()
        }
    }

    onWidthChanged: { pushBounds(); syncDockedExclusionBand() }
    onHeightChanged: { pushBounds(); syncDockedExclusionBand() }
    onTopInsetChanged: pushBounds()
    onBottomInsetChanged: pushBounds()
    onHostVersionChanged: { syncSlots(); syncAndroidVisibility() }
    onFloatResizingChanged: syncLiveResizeFlags()
    Component.onCompleted: {
        pushBounds()
        syncSlots()
        syncDockedExclusionBand()
        syncAndroidVisibility()
    }

    function pushBounds() {
        if (typeof naomiWM !== "undefined" && naomiWM && width > 0 && height > 0)
            naomiWM.setStageBounds(width, height, topInset, bottomInset)
    }

    function syncDockedExclusionBand() {
        if (typeof naomiGesture === "undefined" || !naomiGesture)
            return
        if (stage.floatingDocked) {
            naomiGesture.setEdgeExclusionBand(stage.dockedEdge,
                                              Math.max(0, dockedSpine.y - 8),
                                              Math.min(stage.height, dockedSpine.y + dockedSpine.height + 8))
        } else {
            naomiGesture.setEdgeExclusionBand(0, 0, 0)
        }
    }

    function syncLiveResizeFlags() {
        const map = stage.hostMap || ({})
        const pId = stage.mainVisible ? stage.primaryId : ""
        const sId = stage.splitActive ? stage.secondaryId : ""
        const fId = stage.floatingVisible ? stage.floatingId : ""
        if (pId && map[pId])
            map[pId].liveResizing = splitDivider.dragging
        if (sId && map[sId])
            map[sId].liveResizing = splitDivider.dragging
        if (fId && map[fId])
            map[fId].liveResizing = stage.floatResizing
    }

    function syncTaskFlags() {
        if (typeof naomiWM === "undefined" || !naomiWM)
            return
        const map = stage.hostMap || ({})
        const list = naomiWM.tasks || []
        for (let i = 0; i < list.length; ++i) {
            const t = list[i]
            const h = map[t.id]
            if (h)
                h.unresponsive = !!t.unresponsive
        }
    }

    function attachHostToSlot(host, slot, role, cornerRad, isLiveResizing) {
        if (!host || !slot)
            return
        if (host.parent !== slot)
            host.parent = slot
        host.anchors.fill = slot
        host.slotRole = role
        host.cornerRadius = cornerRad
        host.liveResizing = isLiveResizing
        host.hosted = true
        host.visible = true
        host.z = 1

        const isActive = (typeof naomiWM !== "undefined" && naomiWM) && naomiWM.activeTaskId === host.taskId
        host.active = isActive
        if (isActive)
            Qt.callLater(() => { if (host && host.active && host.hosted) host.takeFocus() })
    }

    function captureHostSnapshot(host, taskId) {
        if (!host || !taskId || !host.hosted || !host.visible || host.width <= 40 || host.height <= 40)
            return
        const src = host.snapshotSource || host
        if (!src || typeof src.grabToImage !== "function")
            return
        const aspect = host.width / Math.max(1, host.height)
        const maxDim = 480
        const capW = aspect >= 1.0 ? maxDim : Math.max(96, Math.round(maxDim * aspect))
        const capH = aspect >= 1.0 ? Math.max(96, Math.round(maxDim / aspect)) : maxDim
        const capturedId = taskId
        src.grabToImage(function(res) {
            if (res && res.url)
                stage.windowSnapshotCaptured(capturedId, res.url.toString(), aspect)
        }, Qt.size(capW, capH))
    }

    function parkHost(host, taskId) {
        if (!host)
            return
        if (host.hosted)
            captureHostSnapshot(host, taskId)
        host.liveResizing = false
        host.active = false
        host.hosted = false
        host.slotRole = "none"
        host.cornerRadius = 0
        host.visible = false
        host.anchors.fill = undefined
        if (host.parent !== hiddenPool)
            host.parent = hiddenPool
    }

    function syncSlots() {
        const map = stage.hostMap || ({})
        const pId = stage.mainVisible ? stage.primaryId : ""
        const sId = stage.splitActive ? stage.secondaryId : ""
        const fId = stage.floatingVisible ? stage.floatingId : ""
        const keys = Object.keys(map)

        for (let i = 0; i < keys.length; ++i) {
            const id = keys[i]
            const h = map[id]
            if (!h)
                continue
            if (id === pId) {
                attachHostToSlot(h, primarySlot,
                                 stage.splitActive ? "split_primary" : "fullscreen",
                                 stage.gestureRadius, splitDivider.dragging)
            } else if (id === sId) {
                attachHostToSlot(h, secondarySlot, "split_secondary",
                                 stage.gestureRadius, splitDivider.dragging)
            } else if (id === fId) {
                attachHostToSlot(h, floatingBody,
                                 stage.isPipFloating ? "pip" : "freeform",
                                 stage.isPipFloating ? 18 : Tokens.rMd,
                                 stage.floatResizing)
            } else {
                parkHost(h, id)
            }
        }
        syncAndroidVisibility()
    }

    // Global aggregation for naomiAndroid.setSeen() and setWindows()
    function syncAndroidVisibility() {
        if (typeof naomiAndroid === "undefined" || !naomiAndroid)
            return
        const map = stage.hostMap || ({})
        const keys = Object.keys(map)
        let androidOpen = 0
        let androidVisible = false
        const displayActive = ((typeof naomiPower !== "undefined" && naomiPower && naomiPower.displayOn)
                               || (typeof naomiStream !== "undefined" && naomiStream && naomiStream.connected))
        for (let i = 0; i < keys.length; ++i) {
            const h = map[keys[i]]
            if (!h || h.windowKind !== "android")
                continue
            ++androidOpen
            if (displayActive && h.hosted)
                androidVisible = true
        }
        if (displayActive && naomiAndroid.launchingCount > 0)
            androidVisible = true
        naomiAndroid.setWindows(androidOpen > 0)
        naomiAndroid.setSeen(androidVisible, 400)
    }

    Connections {
        target: typeof naomiAndroid !== "undefined" ? naomiAndroid : null
        function onLaunchingChanged() { stage.syncAndroidVisibility() }
    }
    Connections {
        target: typeof naomiPower !== "undefined" ? naomiPower : null
        function onDisplayOnChanged() { stage.syncAndroidVisibility() }
    }

    // Off-stage pool for minimized / backgrounded hosts
    Item {
        id: hiddenPool
        visible: false
        width: stage.width
        height: stage.height
    }

    // ---------- Main Stage (Fullscreen / Split View — horizontal landscape & vertical portrait) ----------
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
            color: Tokens.bg
        }

        readonly property real primaryExtent: stage.portrait
            ? Math.max(140, Math.min(Math.max(140, height - stage.dividerThickness - 140),
                                     Math.round((height - stage.dividerThickness) * splitSpring.value)))
            : Math.max(220, Math.min(Math.max(220, width - stage.dividerThickness - 220),
                                     Math.round((width - stage.dividerThickness) * splitSpring.value)))

        // Primary Slot (Fullscreen OR Left in landscape / Top in portrait)
        Item {
            id: primarySlot
            objectName: "primarySlot"
            x: 0
            y: 0
            width: stage.splitActive ? (stage.portrait ? parent.width : stageBody.primaryExtent) : parent.width
            height: stage.splitActive ? (stage.portrait ? stageBody.primaryExtent : parent.height) : parent.height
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

            Rectangle {
                visible: stage.splitActive
                anchors.fill: parent
                z: 10
                color: "transparent"
                border.width: (naomiWM && naomiWM.activeTaskId === stage.primaryId) ? 2 : 1
                border.color: (naomiWM && naomiWM.activeTaskId === stage.primaryId) ? Tokens.accent : Tokens.rimSoft
            }
        }

        // Secondary Slot (Right in landscape / Bottom in portrait)
        Item {
            id: secondarySlot
            objectName: "secondarySlot"
            visible: stage.splitActive
            x: stage.portrait ? 0 : (primarySlot.width + stage.dividerThickness)
            y: stage.portrait ? (primarySlot.height + stage.dividerThickness) : 0
            width: stage.portrait ? parent.width : Math.max(140, parent.width - x)
            height: stage.portrait ? Math.max(140, parent.height - y) : parent.height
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

            Rectangle {
                visible: stage.splitActive
                anchors.fill: parent
                z: 10
                color: "transparent"
                border.width: (naomiWM && naomiWM.activeTaskId === stage.secondaryId) ? 2 : 1
                border.color: (naomiWM && naomiWM.activeTaskId === stage.secondaryId) ? Tokens.accent : Tokens.rimSoft
            }
        }

        // Split Divider (36 dp hit band around 12 dp track)
        SplitDivider {
            id: splitDivider
            visible: stage.splitActive
            z: 20
            portrait: stage.portrait
            currentRatio: splitSpring.value
            stageRef: stageBody
            x: stage.portrait ? 0 : (primarySlot.width - 12)
            y: stage.portrait ? (primarySlot.height - 12) : 0
            width: stage.portrait ? parent.width : (stage.dividerThickness + 24)
            height: stage.portrait ? (stage.dividerThickness + 24) : parent.height

            onDragStarted: stage.syncLiveResizeFlags()
            onDragRatioChanged: (r) => splitSpring.dragTo(r)
            onDragFinished: (rawRatio) => {
                if (typeof naomiWM !== "undefined" && naomiWM) {
                    if (rawRatio < 0.16) {
                        naomiWM.exitSplit("secondary")
                    } else if (rawRatio > 0.84) {
                        naomiWM.exitSplit("primary")
                    } else {
                        const snapped = naomiWM.snapSplitRatio(rawRatio)
                        naomiWM.splitRatio = snapped
                        splitSpring.releaseTo(snapped, 0)
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                    }
                }
                stage.syncLiveResizeFlags()
            }
            onRatioSelected: (r) => {
                if (typeof naomiWM !== "undefined" && naomiWM) {
                    naomiWM.setSplitRatioPreset(r)
                    splitSpring.releaseTo(r, 0)
                }
            }
            onSwapRequested: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.swapSplit()
            onSavePairRequested: {
                if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.saveCurrentAppPair())
                    stage.appPairSaved()
            }
        }

        // Crisp rim highlight during Home/Back gesture peek
        Rectangle {
            visible: stage.gestureRadius > 0.5 || stage.backPeekScale < 0.995
            anchors.fill: parent
            radius: Math.max(stage.gestureRadius, stage.backPeekScale < 0.995 ? 24 : 0)
            color: "transparent"
            border.width: 2
            border.color: Tokens.rimHighlight
            z: 28
        }
    }

    // ---------- Floating Window (Freeform with 4-corner resize OR Chromeless System PiP) ----------
    readonly property string floatingTitle: {
        const meta = taskMeta(stage.floatingId)
        return meta ? (meta.title || "Окно") : "Окно"
    }

    Item {
        id: floatingWindow
        visible: stage.floatingVisible
        z: 40
        x: floatXSpring.value + (stage.floatingIsActive ? stage.backPeekX : 0)
        y: floatYSpring.value
        width: (typeof naomiWM !== "undefined" && naomiWM)
               ? Math.max(stage.isPipFloating ? 280 : 320, naomiWM.floatingRect.width) : 420
        height: (typeof naomiWM !== "undefined" && naomiWM)
                ? Math.max(stage.isPipFloating ? 168 : 260, naomiWM.floatingRect.height) : 540
        scale: stage.floatingIsActive ? stage.backPeekScale : 1.0
        transformOrigin: Item.Center

        MonolithSurface {
            anchors.fill: parent
            fillColor: stage.isPipFloating ? "#000000" : Tokens.surface1
            rimColor: stage.floatingIsActive ? Tokens.accent : Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: stage.isPipFloating ? 18 : Tokens.rMd
            hairlineWidth: Tokens.hairline
        }

        // Freeform header (48 dp) — hidden in chromeless System PiP
        Item {
            id: floatHeader
            visible: !stage.isPipFloating
            width: parent.width
            height: visible ? 48 : 0

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 6
                width: 40
                height: 3.5
                radius: 2
                color: headerDrag.active ? Tokens.accent : Tokens.textMuted
            }

            Text {
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.right: floatBtns.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                elide: Text.ElideRight
                text: stage.floatingTitle
                font.family: Tokens.fontBody
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: Tokens.textPrimary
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
                        lastX = p.x; lastY = p.y; lastMs = Date.now()
                        vx = 0; vy = 0
                        floatXSpring.interrupt(); floatYSpring.interrupt()
                    } else if (typeof naomiWM !== "undefined" && naomiWM) {
                        const r = naomiWM.snapFloatingToCorner(floatXSpring.value, floatYSpring.value, vx, vy)
                        if (naomiWM.floatingDockedEdge !== 0) {
                            floatXSpring.jumpTo(r.x)
                            floatYSpring.jumpTo(r.y)
                        } else {
                            floatXSpring.releaseTo(r.x, vx * 0.45)
                            floatYSpring.releaseTo(r.y, vy * 0.45)
                        }
                        stage.syncDockedExclusionBand()
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                    }
                }
                onCentroidChanged: {
                    if (!active) return
                    const p = floatHeader.mapToItem(stage, centroid.position.x, centroid.position.y)
                    const now = Date.now()
                    const dt = Math.max(0.008, (now - lastMs) / 1000.0)
                    vx = (p.x - lastX) / dt; vy = (p.y - lastY) / dt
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

                // Dock/stow to nearest side edge (Slide Over)
                Rectangle {
                    width: 34; height: 34; radius: 10
                    color: dockBtnTap.pressed ? Tokens.surface3 : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: (floatingWindow.x + floatingWindow.width * 0.5 < stage.width * 0.5) ? "chevron_left" : "chevron_right"
                        font.family: Tokens.fontIcons; font.pixelSize: 19
                        color: Tokens.textSecondary
                    }
                    TapHandler {
                        id: dockBtnTap
                        onTapped: {
                            if (typeof naomiWM !== "undefined" && naomiWM) {
                                const leftSide = (floatingWindow.x + floatingWindow.width * 0.5) < (stage.width * 0.5)
                                naomiWM.snapFloatingToCorner(leftSide ? -floatingWindow.width : stage.width,
                                                             floatingWindow.y, leftSide ? -900 : 900, 0)
                                stage.syncDockedExclusionBand()
                            }
                        }
                    }
                }

                // Switch to PiP 16:9
                Rectangle {
                    width: 34; height: 34; radius: 10
                    color: pipBtnTap.pressed ? Tokens.accentSoft : "transparent"
                    Text { anchors.centerIn: parent; text: "pip"; font.family: Tokens.fontIcons; font.pixelSize: 18; color: Tokens.cool }
                    TapHandler {
                        id: pipBtnTap
                        onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.setFloatingMode("pip", 16.0 / 9.0)
                    }
                }

                // Promote to Fullscreen
                Rectangle {
                    width: 34; height: 34; radius: 10
                    color: fullBtnTap.pressed ? Tokens.accentSoft : "transparent"
                    Text { anchors.centerIn: parent; text: "open_in_full"; font.family: Tokens.fontIcons; font.pixelSize: 18; color: Tokens.textPrimary }
                    TapHandler {
                        id: fullBtnTap
                        onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.promoteFloatingToFullscreen()
                    }
                }

                // Close floating
                Rectangle {
                    width: 34; height: 34; radius: 10
                    color: closeBtnTap.pressed ? Tokens.dangerSoft : "transparent"
                    Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 18; color: Tokens.textPrimary }
                    TapHandler {
                        id: closeBtnTap
                        onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.closeFloating()
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: 1
                color: Tokens.rimSoft
            }
        }

        // Hosted window body
        Item {
            id: floatingBody
            x: 1
            y: floatHeader.height + (stage.isPipFloating ? 1 : 0)
            width: parent.width - 2
            height: Math.max(120, parent.height - floatHeader.height - (stage.isPipFloating ? 2 : 1))
            clip: true
        }

        // Chromeless System PiP drag + pinch-to-resize + tap controls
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
                    if (typeof naomiWM !== "undefined" && naomiWM)
                        naomiWM.promoteFloatingToFullscreen()
                }
            }

            PinchHandler {
                target: null
                property real startW: 400
                onActiveChanged: {
                    stage.floatResizing = active
                    if (active) {
                        if (stage.floatingId !== "")
                            stage.windowFocused(stage.floatingId)
                        startW = floatingWindow.width
                    } else if (typeof naomiWM !== "undefined" && naomiWM) {
                        floatXSpring.jumpTo(naomiWM.floatingRect.x)
                        floatYSpring.jumpTo(naomiWM.floatingRect.y)
                        stage.syncSlots()
                    }
                }
                onActiveScaleChanged: {
                    if (!active || typeof naomiWM === "undefined" || !naomiWM)
                        return
                    const targetW = Math.max(280, Math.min(560, startW * activeScale))
                    naomiWM.moveFloating(floatXSpring.value, floatYSpring.value, targetW, 0)
                }
            }

            DragHandler {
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
                        lastX = p.x; lastY = p.y; lastMs = Date.now()
                        vx = 0; vy = 0
                        floatXSpring.interrupt(); floatYSpring.interrupt()
                    } else if (typeof naomiWM !== "undefined" && naomiWM) {
                        const r = naomiWM.snapFloatingToCorner(floatXSpring.value, floatYSpring.value, vx, vy)
                        if (naomiWM.floatingDockedEdge !== 0) {
                            floatXSpring.jumpTo(r.x)
                            floatYSpring.jumpTo(r.y)
                        } else {
                            floatXSpring.releaseTo(r.x, vx * 0.45)
                            floatYSpring.releaseTo(r.y, vy * 0.45)
                        }
                        stage.syncDockedExclusionBand()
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

            Rectangle {
                visible: stage.pipControlsVisible
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.margins: 8
                width: pipRow.implicitWidth + 14
                height: 40
                radius: Tokens.rSm
                color: Tokens.surface1
                border.width: 1
                border.color: Tokens.rim
                z: 10

                Row {
                    id: pipRow
                    anchors.centerIn: parent
                    spacing: 4

                    Rectangle {
                        visible: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.hasMedia
                        width: 32; height: 32; radius: 8
                        color: pipPlayTap.pressed ? Tokens.accentSoft : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"
                            font.family: Tokens.fontIcons; font.pixelSize: 19; color: Tokens.accent
                        }
                        TapHandler {
                            id: pipPlayTap
                            onTapped: {
                                pipControlsTimer.restart()
                                if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                    naomiTabletBridge.mediaPlayPause()
                            }
                        }
                    }
                    Rectangle {
                        width: 32; height: 32; radius: 8
                        color: pipFreeTap.pressed ? Tokens.accentSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "web_asset"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.cool }
                        TapHandler {
                            id: pipFreeTap
                            onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.setFloatingMode("freeform", 0)
                        }
                    }
                    Rectangle {
                        width: 32; height: 32; radius: 8
                        color: pipFullTap.pressed ? Tokens.accentSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "open_in_full"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.textPrimary }
                        TapHandler {
                            id: pipFullTap
                            onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.promoteFloatingToFullscreen()
                        }
                    }
                    Rectangle {
                        width: 32; height: 32; radius: 8
                        color: pipClsTap.pressed ? Tokens.dangerSoft : "transparent"
                        Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.danger }
                        TapHandler {
                            id: pipClsTap
                            onTapped: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.closeFloating()
                        }
                    }
                }
            }
        }

        // 4 Freeform corner resize handles (36x36 dp each); triggers liveResizing = true during drag!
        component CornerResizeHandle: Item {
            id: corner
            property int sx: 1   // -1 left, +1 right
            property int sy: 1   // -1 top, +1 bottom
            visible: !stage.isPipFloating || stage.pipControlsVisible
            width: 36
            height: 36
            x: sx < 0 ? 0 : (parent.width - width)
            y: sy < 0 ? 0 : (parent.height - height)
            z: 12

            Rectangle {
                visible: corner.sx > 0 && corner.sy > 0
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.margins: 5
                width: 12
                height: 12
                radius: 3
                color: cDrag.active ? Tokens.accent : Tokens.surface3
                border.width: 1
                border.color: cDrag.active ? Tokens.accent : Tokens.rim
            }

            DragHandler {
                id: cDrag
                target: null
                property real startX: 0
                property real startY: 0
                property real startWinX: 0
                property real startWinY: 0
                property real startW: 400
                property real startH: 520
                onActiveChanged: {
                    stage.floatResizing = active
                    if (active) {
                        if (stage.floatingId !== "")
                            stage.windowFocused(stage.floatingId)
                        const p = corner.mapToItem(stage, centroid.position.x, centroid.position.y)
                        startX = p.x; startY = p.y
                        startWinX = floatXSpring.value; startWinY = floatYSpring.value
                        startW = floatingWindow.width; startH = floatingWindow.height
                        floatXSpring.interrupt(); floatYSpring.interrupt()
                    } else if (typeof naomiWM !== "undefined" && naomiWM) {
                        floatXSpring.jumpTo(naomiWM.floatingRect.x)
                        floatYSpring.jumpTo(naomiWM.floatingRect.y)
                        stage.syncSlots()
                    }
                }
                onCentroidChanged: {
                    if (!active || typeof naomiWM === "undefined" || !naomiWM)
                        return
                    const p = corner.mapToItem(stage, centroid.position.x, centroid.position.y)
                    const dx = p.x - startX
                    const dy = p.y - startY
                    const minW = stage.isPipFloating ? 280 : 320
                    const minH = stage.isPipFloating ? 168 : 260
                    const minX = 16
                    const minY = stage.topInset + 8
                    let nx = startWinX
                    let ny = startWinY
                    let nw = startW
                    let nh = startH
                    if (corner.sx > 0) {
                        nw = Math.max(minW, Math.min(stage.width - startWinX - 16, startW + dx))
                    } else {
                        const maxLeftShift = startWinX - minX
                        const clampedDx = Math.max(-maxLeftShift, Math.min(startW - minW, dx))
                        nw = Math.max(minW, startW - clampedDx)
                        nx = startWinX + (startW - nw)
                    }
                    if (stage.isPipFloating) {
                        const aspect = Math.max(0.2, naomiWM.floatingAspect || (16.0 / 9.0))
                        nw = Math.max(280, Math.min(560, nw))
                        if (corner.sx < 0)
                            nx = Math.max(minX, startWinX + (startW - nw))
                        nh = Math.round(nw / aspect)
                        if (corner.sy < 0) {
                            ny = Math.max(minY, startWinY + (startH - nh))
                        }
                    } else if (corner.sy > 0) {
                        nh = Math.max(minH, startH + dy)
                    } else {
                        nh = Math.max(minH, startH - dy)
                        ny = Math.max(minY, startWinY + (startH - nh))
                        nh = startWinY + startH - ny
                    }
                    floatXSpring.dragTo(nx)
                    floatYSpring.dragTo(ny)
                    naomiWM.moveFloating(nx, ny, nw, nh)
                }
            }
        }

        CornerResizeHandle { sx: -1; sy: -1 }
        CornerResizeHandle { sx:  1; sy: -1 }
        CornerResizeHandle { sx: -1; sy:  1 }
        CornerResizeHandle { sx:  1; sy:  1 }
    }

    // ---------- Docked Edge Spine (28x96 dp Slide-Over tab, excluded from Edge Back) ----------
    Rectangle {
        id: dockedSpine
        visible: stage.floatingDocked
        z: 42
        readonly property bool onLeft: stage.dockedEdge < 0
        x: onLeft ? 0 : (stage.width - width)
        y: (typeof naomiWM !== "undefined" && naomiWM)
           ? Math.max(stage.topInset + 24, Math.min(stage.height - 140, naomiWM.floatingRect.y)) : 200
        width: 28
        height: 96
        radius: 14
        color: spineTap.pressed ? Tokens.accent : Tokens.surface1
        border.width: 1.5
        border.color: Tokens.accent

        onYChanged: stage.syncDockedExclusionBand()

        Column {
            anchors.centerIn: parent
            spacing: 6

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 6
                height: 6
                radius: 3
                color: spineTap.pressed ? Tokens.accentText : Tokens.ok
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: dockedSpine.onLeft ? "chevron_right" : "chevron_left"
                font.family: Tokens.fontIcons
                font.pixelSize: 20
                color: spineTap.pressed ? Tokens.accentText : Tokens.textPrimary
            }
        }

        TapHandler {
            id: spineTap
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(12)
                if (typeof naomiWM !== "undefined" && naomiWM) {
                    floatXSpring.jumpTo(dockedSpine.onLeft ? -floatingWindow.width : stage.width)
                    naomiWM.undockFloating()
                    stage.syncSlots()
                    stage.syncDockedExclusionBand()
                }
            }
        }
    }
}
