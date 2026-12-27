// PopkaPhone OS — Solaris Monolith Shell Composition Root (NAOMI_SHELL_MODE=solaris, Phase 1B).
// Strictly zero imports of ../desktop/* or Naomi.Ui (quarantined inside shell_v2/adapters/).
// Exposes hostSnapshots() and activeAnimations on root Item for DeskProbe::ShellState().
import QtQuick
import Naomi.Tablet
import Popka.Design
import "./home"
import "./stage"
import "./chrome"
import "./overlays"
import "./adapters"

Item {
    id: shell
    width: 1440
    height: 900
    x: parent ? (parent.width - width) * 0.5 : 0
    y: parent ? (parent.height - height) * 0.5 : 0
    rotation: (typeof naomiRotation !== "undefined" && naomiRotation)
              ? naomiRotation.visualRotation
              : ((typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.sceneRotation : 0)
    scale: (typeof naomiRotation !== "undefined" && naomiRotation) ? naomiRotation.transitionScale : 1.0
    opacity: (typeof naomiRotation !== "undefined" && naomiRotation) ? naomiRotation.crossfadeOpacity : 1.0
    transformOrigin: Item.Center

    readonly property bool portrait: width < height
    readonly property string stageMode: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.stageMode : "home"
    readonly property bool hasActiveStage: (stageMode === "fullscreen" || stageMode === "split")
                                           && typeof naomiWM !== "undefined" && naomiWM !== null
                                           && naomiWM.primaryTaskId !== ""
    readonly property bool recentsOpen: stageMode === "recents"

    property bool leftPanelOpen: false
    property bool rightPanelOpen: false
    property bool appSpaceOpen: false
    readonly property bool settingsOpen: settingsSheet.open
    property var windowThumbnails: ({})
    property var windowThumbAspects: ({})
    property point pointer: Qt.point(width * 0.5, height * 0.5)
    property var _menuClosers: ({})

    // Exposed on root Item for DeskProbe::ShellState()
    function hostSnapshots() {
        return stage.hostSnapshots()
    }

    readonly property int activeAnimations:
        (bgThemeAnim.running ? 1 : 0)
        + (leftPanelSpring.running ? 1 : 0)
        + (rightPanelSpring.running ? 1 : 0)
        + (appSpaceSpring.running ? 1 : 0)
        + (recentsSpring.running ? 1 : 0)
        + (homeScaleSpring.running ? 1 : 0)
        + (homeOffsetXSpring.running ? 1 : 0)
        + (homeOffsetYSpring.running ? 1 : 0)
        + (homeRadiusSpring.running ? 1 : 0)
        + (stageOpacitySpring.running ? 1 : 0)
        + (backPeekXSpring.running ? 1 : 0)
        + (backPeekScaleSpring.running ? 1 : 0)
        + (lockScreen.animating ? 1 : 0)
        + stage.runningAnimationCount

    // Shared coarse clock (15 s tick only while display is on — zero per-second idle wakeups)
    property date now: new Date()
    Timer {
        interval: 15000
        running: typeof naomiPower === "undefined" || !naomiPower || naomiPower.displayOn
        repeat: true
        triggeredOnStart: true
        onTriggered: shell.now = new Date()
    }
    Connections {
        target: typeof naomiPower !== "undefined" ? naomiPower : null
        function onDisplayOnChanged() {
            if (naomiPower.displayOn)
                shell.now = new Date()
            else if (typeof naomiPreview !== "undefined" && naomiPreview && naomiPreview.video
                     && !(typeof naomiStream !== "undefined" && naomiStream && naomiStream.connected))
                naomiPreview.video.pause()
        }
        function onVolumeKey(direction) {
            shell.stepVolume(direction)
        }
    }

    // Active window title & open-state map for AppSpaceSheet / StatusStrip
    readonly property string activeAppTitle: {
        if (!hasActiveStage || typeof naomiWM === "undefined" || !naomiWM)
            return ""
        const id = naomiWM.activeTaskId || naomiWM.primaryTaskId
        const tasks = naomiWM.tasks || []
        for (let i = 0; i < tasks.length; ++i) {
            if (tasks[i].id === id)
                return tasks[i].title || ""
        }
        return ""
    }

    readonly property var openStatesMap: {
        windowFactory.hostVersion
        const tasks = (typeof naomiWM !== "undefined" && naomiWM) ? (naomiWM.tasks || []) : []
        const map = {}
        for (let i = 0; i < tasks.length; ++i) {
            const t = tasks[i]
            const st = t.slot !== "none" ? 1.0 : 0.5
            map[t.id] = Math.max(map[t.id] || 0, st)
            if (t.appId)
                map[t.appId] = Math.max(map[t.appId] || 0, st)
        }
        return map
    }

    property int volTarget: -1
    readonly property int shownVolume: volTarget >= 0
                                       ? volTarget
                                       : ((typeof naomiPhone !== "undefined" && naomiPhone
                                           && naomiPhone.available && naomiPhone.audio)
                                          ? Number(naomiPhone.audio.volume || 0) : 0)
    Timer {
        id: volSettle
        interval: 400
        onTriggered: shell.volTarget = -1
    }

    function stepVolume(dir) {
        if (typeof naomiPhone === "undefined" || !naomiPhone || !naomiPhone.available)
            return
        if (dir === 0) {
            naomiPhone.audio.call("SetMuted", [!naomiPhone.audio.muted])
        } else {
            const cur = shownVolume
            const next = Math.max(0, Math.min(100, cur + (dir > 0 ? 5 : -5)))
            volTarget = next
            volSettle.restart()
            if (naomiPhone.audio.muted)
                naomiPhone.audio.call("SetMuted", [false])
            naomiPhone.audio.call("SetVolume", [next])
        }
        if (!shell.rightPanelOpen && !lockScreen.active)
            volumeOsd.show()
    }

    function takeScreenshot(area) {
        if (typeof naomiShot === "undefined" || !naomiShot || naomiShot.busy)
            return
        volumeOsd.hideNow()
        shotThumb.hideNow()
        naomiShot.take(area)
    }

    function takeTempOcr(area) {
        if (typeof naomiShot === "undefined" || !naomiShot || naomiShot.busy)
            return
        volumeOsd.hideNow()
        shotThumb.hideNow()
        if (typeof naomiShot.takeTempOcr === "function")
            naomiShot.takeTempOcr(area)
        else
            naomiShot.take(area)
    }

    function closeAllOverlays() {
        leftPanelOpen = false
        rightPanelOpen = false
        appSpaceOpen = false
        if (settingsSheet.open)
            settingsSheet.close()
        if (powerMenu.open)
            powerMenu.close()
        if (shotSelect.selecting)
            shotSelect.cancel()
        if (noteEditor.open)
            noteEditor.closeSheet()
        if (previewAdapter.isOpen)
            previewAdapter.hide()
        stage.closePopovers()
        const ids = Object.keys(_menuClosers)
        for (let i = 0; i < ids.length; ++i) {
            if (typeof _menuClosers[ids[i]] === "function")
                _menuClosers[ids[i]]()
        }
    }

    function toggleKeyboard() {
        if (typeof naomiKeyboard === "undefined" || !naomiKeyboard)
            return
        if (naomiKeyboard.visible) {
            Qt.inputMethod.hide()
            return
        }
        keyboardAdapter.ensureBuilt()
        const id = (typeof naomiWM !== "undefined" && naomiWM) ? (naomiWM.activeTaskId || naomiWM.primaryTaskId) : ""
        const h = id ? windowFactory.hostMap[id] : null
        if (h && h.hosted)
            h.takeFocus()
        naomiKeyboard.showManual()
    }

    function executeOmniResult(item, inSplit) {
        if (!item)
            return
        const kind = String(item.kind || "")
        if (kind === "calc") {
            if (typeof naomiSystemTools !== "undefined" && naomiSystemTools)
                naomiSystemTools.copyClipboard(String(item.payload || ""))
            volumeOsd.showMessage("КАЛЬКУЛЯТОР", "СКОПИРОВАНО", String(item.payload || ""))
            return
        }
        if (kind === "cmd") {
            windowFactory.openTerm("", String(item.payload || ""), "fullscreen")
            return
        }
        if (kind === "task") {
            if (typeof naomiWM !== "undefined" && naomiWM) {
                if (inSplit) naomiWM.assignSplit(String(item.payload), "secondary")
                else naomiWM.activateTask(String(item.payload))
            }
            return
        }
        if (kind === "file") {
            const fp = String(item.payload || "")
            if (typeof naomiPreview !== "undefined" && naomiPreview && naomiPreview.previewable(fp))
                previewAdapter.open(null, fp)
            else
                windowFactory.openFiles(fp.substring(0, fp.lastIndexOf("/")), "fullscreen")
            return
        }
        if (kind === "action") {
            const act = String(item.payload || "")
            if (act === "hz:144" && naomiDisplay) naomiDisplay.setRefresh(144)
            else if (act === "hz:120" && naomiDisplay) naomiDisplay.setRefresh(120)
            else if (act === "hz:60" && naomiDisplay) naomiDisplay.setRefresh(60)
            else if (act === "profile:eco" && naomiSystemTools) naomiSystemTools.setPowerProfile("eco")
            else if (act === "profile:balanced" && naomiSystemTools) naomiSystemTools.setPowerProfile("balanced")
            else if (act === "profile:performance" && naomiSystemTools) naomiSystemTools.setPowerProfile("performance")
            else if (act === "night:toggle" && naomiDisplay) naomiDisplay.setNightWarmth(naomiDisplay.nightWarmth > 0.05 ? 0.0 : 0.32)
            else if (act === "popkalink:open") windowFactory.openSecondDisplay("fullscreen")
            else if (act.startsWith("settings:")) shellBridge.openSettings(act.substring(9))
            else if (act === "action:screenshot") shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
            else if (act === "action:area_shot" && typeof naomiShot !== "undefined" && naomiShot && !naomiShot.busy) shotSelect.begin(false)
            else if (act === "action:ocr" && typeof naomiShot !== "undefined" && naomiShot && !naomiShot.busy) shotSelect.begin(true)
            else if (act === "action:keyboard") shell.toggleKeyboard()
            else if (act === "action:rotate" && naomiDisplay) naomiDisplay.toggleOrientation()
            else if (act === "action:recents" && naomiWM) naomiWM.openRecents()
            return
        }
        if (kind === "app" && typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) {
            const slot = inSplit ? "split_secondary" : "fullscreen"
            const aid = item.appId || item.pkg || (item.app ? item.app.id : "") || (item.game ? ("game:" + item.game.path) : "")
            if (aid)
                naomiAppCatalog.launchApp(String(aid), slot)
        }
    }

    // ---------- Quarantined legacy settings holder (active only in SolarisShell) ----------
    LegacyDesktopSettings {
        id: legacySettings
    }

    // ---------- Shared shellBridge passed to hosts & adapters ----------
    QtObject {
        id: shellBridge
        readonly property Item rootItem: shell
        readonly property Item webOverlayLayer: webOverlayLayer
        readonly property date now: shell.now
        readonly property point pointer: shell.pointer
        readonly property bool leftPanelOpen: shell.leftPanelOpen
        readonly property real leftPanelDropMaxX: leftPanel.dropMaxX
        readonly property int tabletTouchScrollPercent: legacySettings.screen ? legacySettings.screen.tabletTouchScrollPercent : 100
        property string pendingWebUrl: ""

        function openSettings(section) {
            shell.closeAllOverlays()
            settingsSheet.openSection(section || "screen")
        }
        function openFiles(loc) {
            shell.closeAllOverlays()
            windowFactory.openFiles(loc || "", "fullscreen")
        }
        function openTerminalAt(dir) {
            shell.closeAllOverlays()
            windowFactory.openTerm(dir || "~", "", "fullscreen")
        }
        function openSecondDisplay() {
            shell.closeAllOverlays()
            windowFactory.openSecondDisplay("fullscreen")
        }
        function openLink(url) {
            windowFactory.openWebLink(url)
        }
        function toggleKeyboard() {
            shell.toggleKeyboard()
        }
        function openPreview(src, path) {
            previewAdapter.open(src, path)
        }
        function togglePreview(src, path) {
            previewAdapter.toggle(src, path)
        }
        function previewFollow(src, path) {
            previewAdapter.follow(src, path)
        }
        function detachPreviewSource(src) {
            previewAdapter.detachSource(src)
        }
        function openLeftPanelForDrop() {
            shell.rightPanelOpen = false
            shell.appSpaceOpen = false
            shell.leftPanelOpen = true
            leftPanel.dropHighlight = true
        }
        function dispatchFileDragMove(globalPt) {
            if (shell.leftPanelOpen)
                leftPanel.dropHighlight = (globalPt.x <= leftPanel.dropMaxX)
        }
        function dispatchFileDrop(globalPt, paths) {
            leftPanel.dropHighlight = false
            const map = windowFactory.hostMap || ({})
            const keys = Object.keys(map)
            for (let i = 0; i < keys.length; ++i) {
                const h = map[keys[i]]
                if (!h || !h.hosted || !h.canAcceptDrop())
                    continue
                const lp = shell.mapToItem(h, globalPt.x, globalPt.y)
                if (lp.x >= 0 && lp.y >= 0 && lp.x <= h.width && lp.y <= h.height) {
                    if (h.handleFileDrop(lp, paths))
                        return true
                }
            }
            return false
        }
        function registerMenuCloser(id, fn) {
            shell._menuClosers[id] = fn
        }
        function unregisterMenuCloser(id) {
            delete shell._menuClosers[id]
        }
    }

    // ---------- Sync orientation & global C++ bindings ----------
    Binding {
        target: typeof naomiWidgets !== "undefined" ? naomiWidgets : null
        property: "orientation"
        when: typeof naomiWidgets !== "undefined" && naomiWidgets !== null
        value: shell.portrait ? "portrait" : "landscape"
    }
    Binding {
        target: typeof naomiSprings !== "undefined" ? naomiSprings : null
        property: "reducedMotion"
        when: typeof naomiSprings !== "undefined" && naomiSprings !== null
        value: Tokens.reducedMotion
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "hasActiveWindow"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: shell.hasActiveStage
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "overlayOpen"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: shell.leftPanelOpen || shell.rightPanelOpen || shell.appSpaceOpen
               || shell.settingsOpen || noteEditor.open || previewAdapter.isOpen
               || stage.hasOpenPopover || homeCanvas.editMode
               || shotSelect.selecting || powerMenu.open || ocrCard.active
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "keyboardVisible"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null && naomiKeyboard.visible
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "recentsOpen"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: shell.recentsOpen
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "immersiveMode"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
              && typeof naomiWM !== "undefined" && naomiWM !== null
        value: naomiWM.activeImmersive
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "bottomCornersEnabled"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
               ? naomiSolaris.bottomCornerPanels : true
    }
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "suppressThreeFinger"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: stage.popkaLinkFullscreen
    }

    // ---------- Interruptible Springs ----------
    SpringValue {
        id: leftPanelSpring
        response: Tokens.springResponse
        dampingRatio: 0.94
        reducedMotion: Tokens.reducedMotion
        target: shell.leftPanelOpen ? 1.0 : 0.0
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: rightPanelSpring
        response: Tokens.springResponse
        dampingRatio: 0.94
        reducedMotion: Tokens.reducedMotion
        target: shell.rightPanelOpen ? 1.0 : 0.0
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: appSpaceSpring
        response: Tokens.springResponse
        dampingRatio: 0.92
        reducedMotion: Tokens.reducedMotion
        target: shell.appSpaceOpen ? 1.0 : 0.0
    }
    SpringValue {
        id: recentsSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: Tokens.reducedMotion
        target: shell.recentsOpen ? 1.0 : 0.0
    }
    SpringValue {
        id: backPeekXSpring
        response: 0.24
        dampingRatio: 0.90
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(0.0)
    }
    SpringValue {
        id: backPeekScaleSpring
        response: 0.24
        dampingRatio: 0.90
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(1.0)
    }
    SpringValue {
        id: homeScaleSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(1.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeOffsetXSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(0.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeOffsetYSpring
        response: 0.30
        dampingRatio: 0.86
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(0.0)
        onRunningChanged: shell.syncGestureSettling()
    }
    SpringValue {
        id: homeRadiusSpring
        response: 0.28
        dampingRatio: 0.92
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(0.0)
    }
    SpringValue {
        id: stageOpacitySpring
        response: 0.24
        dampingRatio: 0.94
        reducedMotion: Tokens.reducedMotion
        Component.onCompleted: jumpTo(1.0)
        onRunningChanged: shell.syncGestureSettling()
        onSettled: (val) => {
            if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.pendingGoHome && val <= 0.02) {
                naomiWM.pendingGoHome = false
                naomiWM.showHome()
                shell.resetStageSprings(true)
            }
        }
    }

    function syncGestureSettling() {
        if (typeof naomiGesture === "undefined" || !naomiGesture)
            return
        const moving = homeScaleSpring.running || homeOffsetXSpring.running || homeOffsetYSpring.running
                       || stageOpacitySpring.running || leftPanelSpring.running || rightPanelSpring.running
        naomiGesture.notifySettling(moving)
    }

    function resetStageSprings(snap) {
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

    // ---------- SystemGestureRecognizer Signal Wiring ----------
    Connections {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null

        function onGestureInterrupted() {
            if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.pendingGoHome) {
                naomiWM.pendingGoHome = false
                naomiWM.showHome()
                shell.resetStageSprings(true)
            } else {
                shell.resetStageSprings(false)
            }
            leftPanelSpring.target = shell.leftPanelOpen ? 1.0 : 0.0
            rightPanelSpring.target = shell.rightPanelOpen ? 1.0 : 0.0
            shell.syncGestureSettling()
        }
        function onHomeDragStarted() {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.pendingGoHome = false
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
            if (typeof naomiWM !== "undefined" && naomiWM) {
                naomiWM.pendingGoHome = false
                shell.closeAllOverlays()
                naomiWM.openRecents()
            }
            shell.resetStageSprings(true)
        }
        function onHomeGestureFinished(toHome, toRecents, vx, vy) {
            if (toRecents) {
                if (typeof naomiWM !== "undefined" && naomiWM) {
                    naomiWM.pendingGoHome = false
                    naomiWM.openRecents()
                }
                shell.resetStageSprings(true)
                shell.syncGestureSettling()
            } else if (toHome) {
                if (typeof naomiWM !== "undefined" && naomiWM)
                    naomiWM.pendingGoHome = true
                homeScaleSpring.releaseTo(0.36, -1.0)
                homeOffsetXSpring.releaseTo(0, vx * 0.16)
                homeOffsetYSpring.releaseTo(shell.height * 0.16, vy * 0.18)
                homeRadiusSpring.releaseTo(32, 0)
                stageOpacitySpring.releaseTo(0.0, -3.2)
                shell.syncGestureSettling()
            } else {
                if (typeof naomiWM !== "undefined" && naomiWM)
                    naomiWM.pendingGoHome = false
                homeScaleSpring.releaseTo(1.0, 0)
                homeOffsetXSpring.releaseTo(0, vx * 0.2)
                homeOffsetYSpring.releaseTo(0, vy * 0.2)
                homeRadiusSpring.releaseTo(0, 0)
                stageOpacitySpring.releaseTo(1.0, 0)
                shell.syncGestureSettling()
            }
        }
        function onQuickSwitchUpdated(dx, progress) {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.pendingGoHome = false
            homeOffsetXSpring.dragTo(dx * 0.55)
            homeScaleSpring.dragTo(1.0 - Math.min(0.06, Math.abs(progress) * 0.06))
            homeRadiusSpring.dragTo(Math.min(24, Math.abs(progress) * 24))
        }
        function onQuickSwitchFinished(direction, vx) {
            if (direction !== 0 && typeof naomiWM !== "undefined" && naomiWM) {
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
            if ((shell.hasActiveStage || stage.floatingVisible)
                && !shell.leftPanelOpen && !shell.rightPanelOpen && !shell.appSpaceOpen
                && !shell.settingsOpen && !noteEditor.open && !previewAdapter.isOpen) {
                backPeekXSpring.dragTo((side < 0 ? 1 : -1) * progress * 34)
                backPeekScaleSpring.dragTo(1.0 - progress * 0.04)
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
                shell.leftPanelOpen = false
                shell.appSpaceOpen = false
                rightPanelSpring.interrupt()
            } else {
                shell.rightPanelOpen = false
                shell.appSpaceOpen = false
                leftPanelSpring.interrupt()
            }
        }
        function onShadeUpdated(side, progress, dy) {
            if (side === "right")
                rightPanelSpring.dragTo(progress)
            else
                leftPanelSpring.dragTo(progress)
        }
        function onShadeFinished(side, open, vy) {
            if (side === "right") {
                shell.rightPanelOpen = open
                rightPanelSpring.releaseTo(open ? 1.0 : 0.0, vy / 360.0)
            } else {
                shell.leftPanelOpen = open
                leftPanelSpring.releaseTo(open ? 1.0 : 0.0, vy / 360.0)
            }
        }
        function onSmartBackHideKeyboard() {
            Qt.inputMethod.hide()
        }
        function onSmartBackCloseOverlay() {
            if (powerMenu.open) {
                powerMenu.close()
            } else if (shotSelect.selecting) {
                shotSelect.cancel()
            } else if (ocrCard.active) {
                if (typeof naomiSystemTools !== "undefined" && naomiSystemTools)
                    naomiSystemTools.clearOcrResult()
            } else if (noteEditor.open) {
                noteEditor.closeSheet()
            } else if (previewAdapter.isOpen) {
                previewAdapter.hide()
            } else if (shell.settingsOpen) {
                settingsSheet.close()
            } else if (shell.rightPanelOpen) {
                shell.rightPanelOpen = false
            } else if (shell.leftPanelOpen) {
                shell.leftPanelOpen = false
            } else if (shell.appSpaceOpen) {
                shell.appSpaceOpen = false
            } else if (stage.hasOpenPopover) {
                stage.closePopovers()
            } else if (homeCanvas.editMode) {
                homeCanvas.exitEditMode()
            } else if (shell.recentsOpen && typeof naomiWM !== "undefined" && naomiWM) {
                naomiWM.closeRecents()
            } else {
                shell.closeAllOverlays()
            }
        }
        function onSmartBackWindow() {
            if (previewAdapter.isOpen) {
                previewAdapter.hide()
                return
            }
            const activeId = (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.activeTaskId : ""
            const h = activeId ? windowFactory.hostMap[activeId] : null
            if (h && h.handleBack())
                return
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.showHome()
        }
        function onSmartBackGoHome() {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.showHome()
        }
        function onThreeFingerScreenshot() {
            if (!shotSelect.selecting && !lockScreen.active)
                shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
        }
        function onThreeFingerWorkspaceSwipe(delta) {
            if (shell.leftPanelOpen || shell.rightPanelOpen || shell.appSpaceOpen
                || shell.settingsOpen || noteEditor.open || powerMenu.open
                || shotSelect.selecting || lockScreen.active)
                return
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.stepWorkspace(delta)
        }
    }

    // ---------- Stream & Screenshot signals ----------
    Connections {
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        function onBrightnessShown(percent) { volumeOsd.showLevel("ЯРКОСТЬ", percent) }
        function onVolumeKey(step) { shell.stepVolume(step) }
        function onScreenshotKey(key) {
            if (key === 3 && !shotSelect.selecting)
                shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
            else if (key === 4 && typeof naomiShot !== "undefined" && naomiShot && !naomiShot.busy)
                shotSelect.begin(false)
            else if (key === 0)
                shotSelect.cancel()
        }
    }
    Binding {
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        property: "shotSelecting"
        when: typeof naomiStream !== "undefined" && naomiStream !== null
              && naomiStream.shotSelecting !== undefined
        value: shotSelect.selecting
    }
    Connections {
        target: typeof naomiShot !== "undefined" ? naomiShot : null
        function onSaved(path, thumb, size, folderCreated) {
            if (folderCreated && typeof naomiFiles !== "undefined" && naomiFiles)
                naomiFiles.pin(path.substring(0, path.lastIndexOf("/")))
            if (typeof naomiDropShelf !== "undefined" && naomiDropShelf)
                naomiDropShelf.addImageFile(path, "Скриншот")
            shotThumb.show(path, thumb, size)
        }
        function onOcrReady(path) {
            if (typeof naomiSystemTools !== "undefined" && naomiSystemTools)
                naomiSystemTools.runScreenOcr(path)
        }
        function onFailed(why) {
            volumeOsd.showMessage("СКРИНШОТ", "НЕ ПОЛУЧИЛСЯ", why)
        }
    }

    // PopkaLink telemetry heartbeat (active ONLY while Windows host is connected)
    Timer {
        interval: 3000
        running: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null && naomiDisplayRx.connected
        repeat: true
        triggeredOnStart: true
        onTriggered: {
            if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
                const ok = typeof naomiPhone !== "undefined" && naomiPhone && naomiPhone.available
                naomiDisplayRx.sendTelemetry(
                    ok ? naomiPhone.battery.percent : 0,
                    ok ? naomiPhone.battery.charging : false,
                    ok ? naomiPhone.perf.skinTempC : 0.0,
                    0.0,
                    Math.round(((typeof naomiPower !== "undefined" && naomiPower) ? naomiPower.brightness : 0.6) * 100),
                    Math.round((typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.refreshHz : 120),
                    (typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.sceneRotation : 0
                )
            }
        }
    }

    // Passive pointer tracker for context menus
    MouseArea {
        anchors.fill: parent
        z: 100
        acceptedButtons: Qt.AllButtons
        Component.onCompleted: cursorShape = undefined
        onPressed: (m) => {
            shell.pointer = Qt.point(m.x, m.y)
            m.accepted = false
        }
    }

    // =========================================================================
    // LAYER STACK (z:0 -> z:60)
    // =========================================================================

    // ---------- z:0 BackgroundLayer (monolith_bg.frag, blending: false, IGN dither, uThemeMix) ----------
    Item {
        id: backgroundLayer
        z: 0
        anchors.fill: parent
        readonly property bool occludedByFullscreen: shell.hasActiveStage
            && shell.stageMode === "fullscreen"
            && !shell.recentsOpen && !shell.appSpaceOpen
            && !shell.leftPanelOpen && !shell.rightPanelOpen
            && homeScaleSpring.value >= 0.995 && stageOpacitySpring.value >= 0.995
            && backPeekScaleSpring.value >= 0.998 && Math.abs(backPeekXSpring.value) < 1.0
            && Math.abs(homeOffsetXSpring.value) < 1.0 && Math.abs(homeOffsetYSpring.value) < 1.0
        visible: !occludedByFullscreen

        readonly property int thermalLevel: (typeof naomiPhone !== "undefined" && naomiPhone && naomiPhone.available && naomiPhone.perf)
                                            ? Number(naomiPhone.perf.thermalLevel || 0) : 0

        ShaderEffect {
            id: bgShader
            anchors.fill: parent
            blending: false
            property vector2d uResolution: Qt.vector2d(Math.max(1, width), Math.max(1, height))
            property real uThemeMix: Tokens.isDay ? 1.0 : 0.0
            property color uNightBg: Tokens.nightBg
            property color uDayBg: Tokens.dayBg
            property color uArcNight: Tokens.arcNight
            property color uArcDay: Tokens.arcDay
            property vector2d uArcCenter: Qt.vector2d(0.5, 1.15)
            property real uArcRadius: 0.85
            fragmentShader: Tokens.bgShaderUrl

            Behavior on uThemeMix {
                NumberAnimation {
                    id: bgThemeAnim
                    duration: (Tokens.reducedMotion || backgroundLayer.thermalLevel >= 2) ? 0 : 150
                    easing.type: Easing.OutCubic
                }
            }
        }
    }

    // ---------- z:10 HomeCanvas (0 app icons, 6 modular widgets) ----------
    HomeCanvas {
        id: homeCanvas
        z: 10
        anchors.fill: parent
        now: shell.now
        portrait: shell.portrait
        visible: !shell.hasActiveStage || homeScaleSpring.value < 0.99 || stageOpacitySpring.value < 0.99
                 || backPeekScaleSpring.value < 0.998
        opacity: (shell.recentsOpen || shell.appSpaceOpen) ? 0.25 : 1.0
        scale: (shell.recentsOpen || shell.appSpaceOpen) ? 0.96 : 1.0
        onOpenNoteEditor: (wid) => {
            shell.closeAllOverlays()
            noteEditor.openFor(wid)
        }
        onOpenPopkaLinkRequested: windowFactory.openSecondDisplay("fullscreen")
        onLaunchAppPairRequested: (p, s) => windowFactory.launchAppPair(p, s, 0.5)
    }

    // ---------- z:20 WorkspaceStage + WindowFactory ----------
    WindowFactory {
        id: windowFactory
        stageRef: stage
        shellBridge: shellBridge
        legacySettings: legacySettings
        onWindowClosed: (tid) => {
            if (shell.windowThumbnails[tid]) {
                const nextThumbs = Object.assign({}, shell.windowThumbnails)
                delete nextThumbs[tid]
                shell.windowThumbnails = nextThumbs
            }
            if (shell.windowThumbAspects[tid]) {
                const nextAspects = Object.assign({}, shell.windowThumbAspects)
                delete nextAspects[tid]
                shell.windowThumbAspects = nextAspects
            }
        }
    }

    WorkspaceStage {
        id: stage
        z: 20
        anchors.fill: parent
        portrait: shell.portrait
        hostMap: windowFactory.hostMap
        hostVersion: windowFactory.hostVersion
        gestureScale: homeScaleSpring.value
        gestureOffsetX: homeOffsetXSpring.value
        gestureOffsetY: homeOffsetYSpring.value
        gestureRadius: homeRadiusSpring.value
        stageOpacity: stageOpacitySpring.value
        backPeekX: backPeekXSpring.value
        backPeekScale: backPeekScaleSpring.value
        onWindowFocused: (tid) => {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.activateTask(tid)
        }
        onAppPairSaved: volumeOsd.showMessage("ПАРА ОКОН", "СОХРАНЕНО", "Доступна в «Приложениях»")
        onWindowSnapshotCaptured: (tid, url, aspect) => {
            if (!tid || !url)
                return
            const nt = Object.assign({}, shell.windowThumbnails)
            nt[tid] = url
            shell.windowThumbnails = nt
            const na = Object.assign({}, shell.windowThumbAspects)
            na[tid] = aspect
            shell.windowThumbAspects = na
        }
    }

    // ---------- z:30 SystemChrome (StatusStrip + BottomGestureBar) ----------
    Item {
        id: systemChrome
        z: 30
        anchors.fill: parent

        StatusStrip {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            now: shell.now
            immersive: stage.immersive
            activeTitle: shell.activeAppTitle
            onLeftPanelRequested: {
                shell.rightPanelOpen = false
                shell.appSpaceOpen = false
                shell.leftPanelOpen = !shell.leftPanelOpen
            }
            onRightPanelRequested: {
                shell.leftPanelOpen = false
                shell.appSpaceOpen = false
                shell.rightPanelOpen = !shell.rightPanelOpen
            }
            onCenterClicked: {
                shell.rightPanelOpen = false
                shell.appSpaceOpen = false
                shell.leftPanelOpen = true
            }
        }

        BottomGestureBar {
            anchors.bottom: parent.bottom
            hasActiveWindow: shell.hasActiveStage
            immersive: stage.immersive
            hidden: homeCanvas.editMode || shell.appSpaceOpen || shell.recentsOpen || shell.settingsOpen
                    || powerMenu.open || shotSelect.selecting || lockScreen.active
            onOpenAppSpaceRequested: {
                shell.leftPanelOpen = false
                shell.rightPanelOpen = false
                shell.appSpaceOpen = true
            }
        }
    }

    // ---------- z:40 SystemOverlays ----------
    Item {
        id: systemOverlays
        z: 40
        anchors.fill: parent

        // z:1 AppSpaceSheet
        AppSpaceSheet {
            id: appSpaceSheet
            z: 1
            anchors.fill: parent
            open: shell.appSpaceOpen
            reveal: appSpaceSpring.value
            portrait: shell.portrait
            openStates: shell.openStatesMap
            onCloseRequested: shell.appSpaceOpen = false
            onLaunchAppRequested: (appId, slot) => {
                if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                    naomiAppCatalog.launchApp(appId, slot)
            }
            onLaunchPairRequested: (p, s) => windowFactory.launchAppPair(p, s, 0.5)
            onOmniResultActivated: (item, inSplit) => shell.executeOmniResult(item, inSplit)
        }

        // z:2 RecentsOverlay
        RecentsOverlay {
            id: recentsOverlay
            z: 2
            anchors.fill: parent
            open: shell.recentsOpen
            reveal: recentsSpring.value
            portrait: shell.portrait
            tasks: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.tasks : []
            windowThumbnails: shell.windowThumbnails
            windowThumbAspects: shell.windowThumbAspects
            activeWorkspace: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.activeWorkspace : 0
            workspaces: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.workspaceSummaries : []
            splitCanSavePair: typeof naomiWM !== "undefined" && naomiWM !== null
                              && naomiWM.primaryTaskId !== "" && naomiWM.secondaryTaskId !== ""
            onCloseRequested: if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.closeRecents()
            onTaskActivated: (tid) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.activateTask(tid) }
            onTaskClosed: (tid) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.closeTask(tid) }
            onTaskSplitRequested: (tid, side) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.assignSplit(tid, side) }
            onTaskFloatingRequested: (tid) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.openFloating(tid) }
            onTaskPinToggled: (tid, pin) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.setTaskPinned(tid, pin) }
            onWorkspaceSelected: (idx) => { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.switchWorkspace(idx) }
            onSavePairRequested: { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.saveCurrentAppPair() }
            onClearAllRequested: { if (typeof naomiWM !== "undefined" && naomiWM) naomiWM.closeAllTasks() }
        }

        // z:3 LeftContextPanel & RightControlPanel
        LeftContextPanel {
            id: leftPanel
            z: 3
            anchors.fill: parent
            open: shell.leftPanelOpen
            reveal: leftPanelSpring.value
            portrait: shell.portrait
            onCloseRequested: shell.leftPanelOpen = false
            onNotificationActivated: (notif, resolvedAppId) => {
                shell.leftPanelOpen = false
                if (resolvedAppId && typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) {
                    naomiAppCatalog.launchApp(resolvedAppId, "fullscreen")
                } else {
                    const lower = String((notif && notif.app) || "").toLowerCase()
                    if (lower.includes("vpn") || lower.includes("wi-fi") || lower.includes("сеть"))
                        shellBridge.openSettings("network")
                    else if (lower.includes("battery") || lower.includes("батар"))
                        shellBridge.openSettings("battery")
                }
            }
            onOpenFileRequested: (fp) => {
                if (typeof naomiPreview !== "undefined" && naomiPreview && naomiPreview.previewable(fp))
                    previewAdapter.open(null, fp)
                else
                    windowFactory.openFiles(fp.substring(0, fp.lastIndexOf("/")), "fullscreen")
            }
            onOpenUrlRequested: (u) => windowFactory.openWebLink(u)
        }

        RightControlPanel {
            id: rightPanel
            z: 3
            anchors.fill: parent
            open: shell.rightPanelOpen
            reveal: rightPanelSpring.value
            portrait: shell.portrait
            onCloseRequested: shell.rightPanelOpen = false
            onOpenSettingsSection: (sec) => shellBridge.openSettings(sec)
            onOpenPopkaLinkRequested: windowFactory.openSecondDisplay("fullscreen")
            onScreenshotRequested: shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
            onAreaScreenshotRequested: {
                if (typeof naomiShot !== "undefined" && naomiShot && !naomiShot.busy)
                    shotSelect.begin(false)
            }
            onPowerActionRequested: powerMenu.showMenu()
        }

        // z:4 Native 7-section SolarisSettingsSheet (Phase 1B, replaces LegacySettingsAdapter)
        SolarisSettingsSheet {
            id: settingsSheet
            z: 4
            anchors.fill: parent
            portrait: shell.portrait
            legacySettings: legacySettings
            shellBridge: shellBridge
            onOpenPowerMenuRequested: powerMenu.showMenu()
            onRequestOneUiReboot: powerMenu.showOneUiConfirm()
            onEditHomeWidgetsRequested: {
                shell.closeAllOverlays()
                if (typeof naomiWM !== "undefined" && naomiWM)
                    naomiWM.showHome()
                homeCanvas.editMode = true
            }
        }

        // z:5 Modal NoteEditorSheet (Flickable + TextEdit, 1:1 above keyboard)
        NoteEditorSheet {
            id: noteEditor
            z: 5
            anchors.fill: parent
        }

        // z:6 LegacyPreviewAdapter light-box
        LegacyPreviewAdapter {
            id: previewAdapter
            z: 6
            anchors.fill: parent
        }

        // z:7 Unclipped overlay layer for LegacyWebAdapter / LegacyTermAdapter context menus
        Item {
            id: webOverlayLayer
            z: 7
            anchors.fill: parent
        }

        // z:8 Screenshot Selection, Thumbnail & Screen Lens OCR Card
        ShotSelectV2 {
            id: shotSelect
            z: 8
            anchors.fill: parent
            onTaken: (area) => shell.takeScreenshot(area)
            onTakenOcr: (area) => shell.takeTempOcr(area)
        }

        ShotThumbV2 {
            id: shotThumb
            z: 8
            anchors.right: parent.right
            anchors.rightMargin: 16
            y: Tokens.statusStripHeight + 16
            onOpened: (p) => previewAdapter.open(null, p)
            onOcrRequested: (p) => {
                if (typeof naomiSystemTools !== "undefined" && naomiSystemTools)
                    naomiSystemTools.runScreenOcr(p)
            }
        }

        OcrResultCard {
            id: ocrCard
            z: 8
            anchors.horizontalCenter: parent.horizontalCenter
            y: Tokens.statusStripHeight + 16 + (volumeOsd.shown ? (volumeOsd.height + 10) : 0)
            onCopied: volumeOsd.showMessage("OCR", "СКОПИРОВАНО", "Текст в буфере обмена")
        }

        // z:9 Volume OSD, Waydroid Launch Pill, Rotate Hint Pill & Immersive Guard Pill
        VolumeOsdV2 {
            id: volumeOsd
            z: 9
            anchors.horizontalCenter: parent.horizontalCenter
            y: Tokens.statusStripHeight + 16
            volume: shell.shownVolume
            muted: typeof naomiPhone !== "undefined" && naomiPhone && naomiPhone.available
                   && naomiPhone.audio && !!naomiPhone.audio.muted
        }

        AndroidLaunchOverlay {
            id: androidLaunchOverlay
            z: 9
            anchors.horizontalCenter: parent.horizontalCenter
            y: Tokens.statusStripHeight + 16 + (volumeOsd.shown ? (volumeOsd.height + 8) : 0)
        }

        RotateHintPill {
            id: rotateHintPill
            z: 9
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 28
            anchors.bottomMargin: Tokens.bottomBarHeight + 22
        }

        ImmersiveGuardPill {
            id: immersiveGuardPill
            z: 9
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 32
        }

        // z:10 Native Power & Boot into One UI Modal Dialog
        PowerMenuDialog {
            id: powerMenu
            z: 10
            anchors.fill: parent
        }
    }

    // ---------- z:50 LegacyKeyboardAdapter (Naomi.Ui/KeyboardPanel + solaris-light Day palette) ----------
    LegacyKeyboardAdapter {
        id: keyboardAdapter
        z: 50
        anchors.fill: parent
        sceneRotation: shell.rotation
    }

    // ---------- z:55 SoftwareNightFilter (active ONLY when !hardwareNightFilter && effectiveNightWarmth > 0) ----------
    Rectangle {
        id: softwareNightFilter
        z: 55
        anchors.fill: parent
        visible: typeof naomiDisplay !== "undefined" && naomiDisplay !== null
                 && !naomiDisplay.hardwareNightFilter
                 && naomiDisplay.effectiveNightWarmth > 0.01
        color: Qt.rgba(1.0, 0.50, 0.12,
                       Math.min(0.32, ((typeof naomiDisplay !== "undefined" && naomiDisplay)
                                       ? naomiDisplay.effectiveNightWarmth : 0) * 0.45))
    }

    // ---------- z:60 Optional LockScreen + DiagnosticHud ----------
    Item {
        id: topSystemLayer
        z: 60
        anchors.fill: parent

        LockScreen {
            id: lockScreen
            z: 1
            anchors.fill: parent
            now: shell.now
            portrait: shell.portrait
            onLockedNow: shell.closeAllOverlays()
        }

        Loader {
            id: diagnosticHudLoader
            z: 2
            active: typeof naomiSolaris !== "undefined" && naomiSolaris !== null && naomiSolaris.diagnosticHud
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.topMargin: Tokens.statusStripHeight + 8
            anchors.leftMargin: 12
            sourceComponent: Component {
                DiagnosticHud {
                    activeAnimations: shell.activeAnimations
                }
            }
        }
    }

    // Global keyboard shortcuts (AppSpace + Screenshots)
    Shortcut {
        sequence: "Meta+Space"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (lockScreen.active)
                return
            const next = !shell.appSpaceOpen
            shell.closeAllOverlays()
            shell.appSpaceOpen = next
        }
    }
    Shortcut {
        sequences: ["Shift+Alt+3", "Shift+Alt+#"]
        context: Qt.ApplicationShortcut
        onActivated: if (!shotSelect.selecting && !lockScreen.active) shell.takeScreenshot(Qt.rect(0, 0, 0, 0))
    }
    Shortcut {
        sequences: ["Shift+Alt+4", "Shift+Alt+$"]
        context: Qt.ApplicationShortcut
        onActivated: if (!lockScreen.active && typeof naomiShot !== "undefined" && naomiShot && !naomiShot.busy) shotSelect.begin(false)
    }

    Component.onCompleted: {
        if (typeof naomiSystemTools !== "undefined" && naomiSystemTools) {
            naomiSystemTools.refreshSystemInfo()
            naomiSystemTools.refreshLinuxApps()
        }
    }
}
