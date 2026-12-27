// Solaris Monolith WindowFactory (shell_v2/stage):
// Centralizes creation, pending-slot routing, profile application, and destruction of all
// ShellWindowHost instances (WaylandSurfaceHost, AndroidSurfaceHost, SecondDisplayHost,
// LegacyWebAdapter, LegacyFilesAdapter, LegacyTermAdapter).
import QtQuick
import "../hosts"
import "../adapters"

Item {
    id: factory
    visible: false

    property Item stageRef: null
    property QtObject shellBridge: null
    property QtObject legacySettings: null

    // Flat dictionary taskId -> ShellWindowHost exposed to WorkspaceStage
    property var hostMap: ({})
    property int hostVersion: 0

    signal windowClosed(string taskId)

    property string _pendingPairSecondary: ""
    property real _pendingPairRatio: 0.5
    property var _gameNow: null
    property var _gameNext: null
    property int _padCount: 0

    Component { id: waylandHostComp; WaylandSurfaceHost {} }
    Component { id: androidHostComp; AndroidSurfaceHost {} }
    Component { id: secondDisplayHostComp; SecondDisplayHost {} }
    Component { id: webAdapterComp; LegacyWebAdapter {} }
    Component { id: filesAdapterComp; LegacyFilesAdapter {} }
    Component { id: termAdapterComp; LegacyTermAdapter {} }

    function setHostEntry(id, host) {
        const next = Object.assign({}, factory.hostMap)
        if (host)
            next[id] = host
        else
            delete next[id]
        factory.hostMap = next
        ++factory.hostVersion
    }

    function findHostByAppId(appId) {
        const keys = Object.keys(hostMap)
        for (let i = 0; i < keys.length; ++i) {
            const h = hostMap[keys[i]]
            if (h && h.appId === appId)
                return h
        }
        return null
    }

    function routeNewTaskToSlot(taskId, appId, pid, explicitSlot) {
        if (typeof naomiWM === "undefined" || !naomiWM)
            return
        let slot = explicitSlot || naomiWM.consumePendingLaunchSlot(appId, pid)
        if (slot === "split_secondary" || slot === "secondary" || slot === "right") {
            if (naomiWM.assignSplit(taskId, "secondary")) {
                if (_pendingPairRatio > 0.25 && _pendingPairRatio < 0.75) {
                    naomiWM.setSplitRatioPreset(_pendingPairRatio)
                    _pendingPairRatio = 0.5
                }
                return
            }
        } else if (slot === "split_primary" || slot === "primary" || slot === "left") {
            if (naomiWM.assignSplit(taskId, "primary"))
                return
        } else if (slot === "freeform" || slot === "floating") {
            naomiWM.openFloating(taskId, "freeform")
            return
        } else if (slot === "pip") {
            naomiWM.openFloating(taskId, "pip")
            return
        }
        naomiWM.activateTask(taskId)
        if (_pendingPairSecondary !== "") {
            const sec = _pendingPairSecondary
            _pendingPairSecondary = ""
            Qt.callLater(() => {
                if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                    naomiAppCatalog.launchApp(sec, "split_secondary")
            })
        }
    }

    function launchAppPair(primaryId, secondaryId, ratio) {
        if (!primaryId || !secondaryId)
            return
        const targetRatio = (ratio > 0.25 && ratio < 0.75) ? ratio : 0.5
        const existingPrimary = findHostByAppId(primaryId)
        const existingSecondary = findHostByAppId(secondaryId)
        if (existingPrimary && existingSecondary && naomiWM) {
            naomiWM.activateTask(existingPrimary.taskId)
            naomiWM.assignSplit(existingSecondary.taskId, "secondary")
            naomiWM.setSplitRatioPreset(targetRatio)
            return
        }
        if (existingPrimary && naomiWM) {
            naomiWM.activateTask(existingPrimary.taskId)
            _pendingPairRatio = targetRatio
            if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                naomiAppCatalog.launchApp(secondaryId, "split_secondary")
            return
        }
        _pendingPairSecondary = secondaryId
        _pendingPairRatio = targetRatio
        if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
            naomiAppCatalog.launchApp(primaryId, "fullscreen")
    }

    function metaForAppTag(tag, toplevel) {
        const title = (toplevel && toplevel.title) ? String(toplevel.title) : ""
        const waylandAppId = (toplevel && toplevel.appId) ? String(toplevel.appId) : ""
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
                    preferredFloatHeight: p.preferredFloatHeight || 560,
                    backStrategy: p.backStrategy || "home"
                }
            }
        }
        return {
            appId: lookupId,
            title: title || lookupId,
            icon: "apps",
            accent: "#9CDBFF",
            kind: "linux",
            nativeTouch: false,
            touchMode: "auto",
            scrollMultiplier: 1.0,
            keepAwake: false,
            supportsSplit: true,
            supportsPip: false,
            preferredFloatWidth: 440,
            preferredFloatHeight: 560,
            backStrategy: "home"
        }
    }

    function wireHostCommon(host, taskId) {
        host.activated.connect((tid) => {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.activateTask(tid)
        })
        host.titleChanged.connect((tid, title) => {
            if (typeof naomiWM !== "undefined" && naomiWM && title)
                naomiWM.updateTaskTitle(tid, title)
        })
        host.immersiveStateChanged.connect((tid, imm) => {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.setTaskImmersive(tid, imm)
        })
        host.stuckDetected.connect((tid) => {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.setTaskUnresponsive(tid, true)
        })
        host.restartRequested.connect((tid) => {
            const h = factory.hostMap[tid]
            if (!h)
                return
            const aid = h.appId
            const role = h.slotRole
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.setTaskUnresponsive(tid, false)
            if (h.windowKind === "android" && typeof naomiAndroid !== "undefined" && naomiAndroid) {
                naomiAndroid.restartStuck(aid)
                return
            }
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.closeTask(tid)
            if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog && aid)
                Qt.callLater(() => naomiAppCatalog.launchApp(aid, role === "none" ? "fullscreen" : role))
        })
        host.forceCloseRequested.connect((tid) => {
            if (typeof naomiWM !== "undefined" && naomiWM)
                naomiWM.closeTask(tid)
        })
        host.closeCompleted.connect((tid) => {
            const existing = factory.hostMap[tid]
            if (existing === host) {
                factory.setHostEntry(tid, null)
                if (typeof naomiWM !== "undefined" && naomiWM)
                    naomiWM.unregisterTask(tid)
                factory.windowClosed(tid)
                host.destroy()
            }
        })
    }

    // ---------- Built-in in-process hosts (files, term, popkalink, settings) ----------
    function openFiles(location, targetSlot) {
        const existing = findHostByAppId("files")
        if (existing) {
            if (location && typeof existing.openLocation === "function")
                existing.openLocation(location)
            routeNewTaskToSlot(existing.taskId, "files", -1, targetSlot)
            return existing
        }
        const tid = naomiWM ? naomiWM.allocateTaskId("builtin", "files") : "builtin:files"
        const h = filesAdapterComp.createObject(stageRef, {
            taskId: tid,
            appId: "files",
            windowKind: "legacy_adapter",
            shellBridge: factory.shellBridge,
            startLocation: location || (typeof naomiFiles !== "undefined" && naomiFiles ? naomiFiles.home : "")
        })
        wireHostCommon(h, tid)
        setHostEntry(tid, h)
        if (naomiWM)
            naomiWM.registerTask(tid, "files", "Файлы", "builtin", "folder", "#9CDBFF", -1, 440, 320)
        routeNewTaskToSlot(tid, "files", -1, targetSlot)
        return h
    }

    function openTerm(dir, pendingCmd, targetSlot) {
        const existing = findHostByAppId("term")
        if (existing) {
            if (dir && typeof naomiTerm !== "undefined" && naomiTerm)
                naomiTerm.newTab(-1, dir)
            if (pendingCmd && typeof existing.queueCommand === "function")
                existing.queueCommand(pendingCmd)
            routeNewTaskToSlot(existing.taskId, "term", -1, targetSlot)
            return existing
        }
        if (typeof naomiTerm !== "undefined" && naomiTerm)
            naomiTerm.start()
        const tid = naomiWM ? naomiWM.allocateTaskId("builtin", "term") : "builtin:term"
        const h = termAdapterComp.createObject(stageRef, {
            taskId: tid,
            appId: "term",
            windowKind: "legacy_adapter",
            shellBridge: factory.shellBridge,
            legacySettings: factory.legacySettings
        })
        wireHostCommon(h, tid)
        setHostEntry(tid, h)
        if (naomiWM)
            naomiWM.registerTask(tid, "term", "Терминал", "term", "terminal", "#B7A7FF", -1, 420, 280)
        routeNewTaskToSlot(tid, "term", -1, targetSlot)
        if (dir && typeof naomiTerm !== "undefined" && naomiTerm)
            naomiTerm.newTab(-1, dir)
        if (pendingCmd && typeof h.queueCommand === "function")
            h.queueCommand(pendingCmd)
        return h
    }

    function openSecondDisplay(targetSlot) {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
            if (!naomiDisplayRx.active)
                naomiDisplayRx.start()
            naomiDisplayRx.viewOpen = true
            naomiDisplayRx.sendSwitchMode(1)
        }
        const existing = findHostByAppId("popkalink")
        if (existing) {
            routeNewTaskToSlot(existing.taskId, "popkalink", -1, targetSlot)
            return existing
        }
        const tid = naomiWM ? naomiWM.allocateTaskId("builtin", "popkalink") : "builtin:popkalink"
        const h = secondDisplayHostComp.createObject(stageRef, {
            taskId: tid,
            appId: "popkalink",
            windowKind: "popkalink",
            shellBridge: factory.shellBridge
        })
        wireHostCommon(h, tid)
        setHostEntry(tid, h)
        if (naomiWM) {
            naomiWM.registerTask(tid, "popkalink", "PopkaLink", "popkalink", "desktop_windows", "#68B5FF", -1, 360, 240)
            naomiWM.setTaskKeepAwake(tid, true)
            naomiWM.setTaskPreferredFloatSize(tid, 560, 350)
        }
        routeNewTaskToSlot(tid, "popkalink", -1, targetSlot)
        return h
    }

    function closeSecondDisplay() {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
            naomiDisplayRx.viewOpen = false
            naomiDisplayRx.sendSwitchMode(0)
        }
        const existing = findHostByAppId("popkalink")
        if (existing)
            existing.requestClose(true)
    }

    function openWebLink(url) {
        if (!url)
            return
        if (typeof naomiWeb !== "undefined" && naomiWeb && naomiWeb.connected) {
            naomiWeb.send({ type: "open", url: url, newTab: true })
            const existing = findHostByAppId("web")
            if (existing && naomiWM)
                naomiWM.activateTask(existing.taskId)
        } else if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) {
            if (shellBridge)
                shellBridge.pendingWebUrl = url
            naomiAppCatalog.launchApp("web", "fullscreen")
        }
    }

    function applyActiveAppProfile() {
        if (typeof naomiWM === "undefined" || !naomiWM || typeof naomiProfiles === "undefined" || !naomiProfiles)
            return
        const hasStage = (naomiWM.stageMode === "fullscreen" || naomiWM.stageMode === "split") && naomiWM.primaryTaskId !== ""
        if (!hasStage) {
            if (typeof naomiDisplay !== "undefined" && naomiDisplay)
                naomiDisplay.setAppRefreshOverride(0)
            naomiWM.imeMode = "resize"
            return
        }
        const tid = naomiWM.activeTaskId || naomiWM.primaryTaskId
        const aid = naomiWM.taskAppId(tid)
        if (!aid) {
            if (typeof naomiDisplay !== "undefined" && naomiDisplay)
                naomiDisplay.setAppRefreshOverride(0)
            naomiWM.imeMode = "resize"
            return
        }
        const p = naomiProfiles.profileFor(aid)
        if (typeof naomiDisplay !== "undefined" && naomiDisplay)
            naomiDisplay.setAppRefreshOverride(p.targetVrrHz || 0)
        naomiWM.imeMode = p.imeStrategy || "resize"
    }

    function applyAllLiveProfiles() {
        if (typeof naomiWM === "undefined" || !naomiWM || typeof naomiProfiles === "undefined" || !naomiProfiles)
            return
        const tasks = naomiWM.tasks || []
        for (let i = 0; i < tasks.length; ++i) {
            const t = tasks[i]
            const p = naomiProfiles.profileFor(t.appId || t.id, t.title || "")
            const h = hostMap[t.id]
            if (h)
                h.applySceneProfile(p)
            const supportsSplit = p.supportsSplit !== undefined ? !!p.supportsSplit : (t.kind !== "game")
            const supportsPip = (p.appId === "streamtube" || p.appId === "popkalink" || p.appId === "web")
            naomiWM.updateTaskProfile(t.id, p.appId || t.appId, p.icon || t.icon, p.accent || t.accent,
                                      !!p.keepAwake, supportsSplit, supportsPip,
                                      p.preferredFloatWidth || 440, p.preferredFloatHeight || 560)
        }
    }

    // ---------- C++ Signal Wiring ----------
    Connections {
        target: typeof naomiAppCatalog !== "undefined" ? naomiAppCatalog : null
        function onBuiltinLaunchRequested(appId, targetSlot) {
            if (appId === "files")
                factory.openFiles("", targetSlot)
            else if (appId === "term")
                factory.openTerm("", "", targetSlot)
            else if (appId === "popkalink")
                factory.openSecondDisplay(targetSlot)
            else if (appId === "settings" && factory.shellBridge)
                factory.shellBridge.openSettings("screen")
        }
    }

    Connections {
        target: typeof naomiApps !== "undefined" ? naomiApps : null
        function onDeskWindow(toplevel, xdgSurface) {
            const clientPid = (xdgSurface && xdgSurface.surface && xdgSurface.surface.client)
                              ? xdgSurface.surface.client.processId : -1
            const tag = naomiApps.deskApp(clientPid)
            const ownerPid = (typeof naomiForce !== "undefined" && naomiForce && clientPid > 0)
                             ? naomiForce.owner(clientPid) : clientPid

            // 1. Browser (naomi-web) -> LegacyWebAdapter
            if (tag === "web") {
                const tid = naomiWM ? naomiWM.allocateTaskId("xdg", "web") : "xdg:web"
                const h = webAdapterComp.createObject(stageRef, {
                    taskId: tid,
                    appId: "web",
                    windowKind: "legacy_adapter",
                    pid: ownerPid,
                    toplevel: toplevel,
                    xdgSurface: xdgSurface,
                    shellBridge: factory.shellBridge
                })
                factory.wireHostCommon(h, tid)
                factory.setHostEntry(tid, h)
                if (naomiWM)
                    naomiWM.registerTask(tid, "web", "Браузер", "web", "public", "#7DE0B7", ownerPid, 480, 320)
                factory.routeNewTaskToSlot(tid, "web", ownerPid, "")
                return
            }

            // 2. Games (naomi-game & win) -> WaylandSurfaceHost
            if (tag === "game" || tag === "win") {
                const isWin = (tag === "win")
                const key = isWin ? "win" : (factory._gameNow ? factory._gameNow.name : "game")
                const tid = naomiWM ? naomiWM.allocateTaskId(isWin ? "win" : "game", key) : ("game:" + key)
                const h = waylandHostComp.createObject(stageRef, {
                    taskId: tid,
                    appId: isWin ? "win" : "game",
                    windowKind: "wayland",
                    pid: ownerPid,
                    toplevel: toplevel,
                    xdgSurface: xdgSurface,
                    surfaceSystem: isWin ? "win" : (factory._gameNow ? factory._gameNow.system : "nes"),
                    gamePath: factory._gameNow ? String(factory._gameNow.path || "") : "",
                    windowTitle: factory._gameNow ? String(factory._gameNow.name || "Игра") : (isWin ? "Windows" : "Игра"),
                    shellBridge: factory.shellBridge
                })
                factory.wireHostCommon(h, tid)
                factory.setHostEntry(tid, h)
                if (naomiWM) {
                    naomiWM.registerTask(tid, isWin ? "win" : "game", h.windowTitle,
                                         "game", isWin ? "desktop_windows" : "sports_esports", "#FFD28B",
                                         ownerPid, 360, 280)
                    naomiWM.updateTaskProfile(tid, isWin ? "win" : "game",
                                              isWin ? "desktop_windows" : "sports_esports", "#FFD28B",
                                              !isWin, isWin, false, isWin ? 560 : 520, isWin ? 420 : 390)
                    naomiWM.setTaskImmersive(tid, true)
                }
                factory.routeNewTaskToSlot(tid, isWin ? "win" : "game", ownerPid, "")
                return
            }

            // 3. All other Linux/Wayland apps -> native WaylandSurfaceHost (zero desktop/ imports)
            const meta = factory.metaForAppTag(tag, toplevel)
            const tid = naomiWM ? naomiWM.allocateTaskId("xdg", meta.appId) : ("xdg:" + meta.appId)
            const h = waylandHostComp.createObject(stageRef, {
                taskId: tid,
                appId: meta.appId,
                windowKind: "wayland",
                pid: ownerPid,
                toplevel: toplevel,
                xdgSurface: xdgSurface,
                surfaceSystem: "app",
                windowTitle: meta.title,
                shellBridge: factory.shellBridge
            })
            h.applySceneProfile(meta)
            factory.wireHostCommon(h, tid)
            factory.setHostEntry(tid, h)
            if (naomiWM) {
                naomiWM.registerTask(tid, meta.appId, meta.title, meta.kind, meta.icon, meta.accent, ownerPid, 360, 280)
                naomiWM.updateTaskProfile(tid, meta.appId, meta.icon, meta.accent,
                                          meta.keepAwake, meta.supportsSplit, meta.supportsPip,
                                          meta.preferredFloatWidth, meta.preferredFloatHeight)
            }
            factory.routeNewTaskToSlot(tid, meta.appId, ownerPid, "")
        }

        function onExited(pid, name, code) {
            const keys = Object.keys(factory.hostMap)
            for (let i = 0; i < keys.length; ++i) {
                const h = factory.hostMap[keys[i]]
                if (h && h.pid === pid) {
                    h.exited(h.taskId, code)
                    if (code !== 0 && h.hosted && typeof naomiWM !== "undefined" && naomiWM) {
                        naomiWM.setTaskUnresponsive(h.taskId, true)
                    }
                }
            }
        }
    }

    Connections {
        target: typeof naomiAndroid !== "undefined" ? naomiAndroid : null
        function onWindow(toplevel, xdgSurface) {
            const rawAppId = (toplevel && toplevel.appId) ? String(toplevel.appId) : ""
            const pkg = rawAppId.startsWith("waydroid.") ? rawAppId.substring(9) : (rawAppId || "app")
            const tid = naomiWM ? naomiWM.allocateTaskId("android", pkg) : ("android:" + pkg)
            const h = androidHostComp.createObject(stageRef, {
                taskId: tid,
                appId: pkg,
                windowKind: "android",
                toplevel: toplevel,
                xdgSurface: xdgSurface,
                shellBridge: factory.shellBridge
            })
            factory.wireHostCommon(h, tid)

            let registered = false
            h.readyChanged.connect(() => {
                if (!h.ready || registered)
                    return
                registered = true
                const aList = naomiAndroid.apps || []
                let title = pkg
                for (let i = 0; i < aList.length; ++i) {
                    if (aList[i].pkg === pkg) {
                        title = aList[i].name || pkg
                        break
                    }
                }
                if (pkg === "com.android.vending") title = "Google Play"
                else if (pkg === "com.android.settings") title = "Настройки Android"
                h.windowTitle = title
                factory.setHostEntry(tid, h)
                if (naomiWM)
                    naomiWM.registerTask(tid, pkg, title, "android", "android", "#7DE0B7", -1, 360, 320)
                factory.routeNewTaskToSlot(tid, pkg, -1, "")
            })

            // Register in hostMap immediately if already ready, or track until ready/closed
            if (h.ready) {
                h.readyChanged()
            } else {
                h.closeCompleted.connect(() => {
                    if (!registered)
                        h.destroy()
                })
            }
        }
    }

    Connections {
        target: typeof naomiWM !== "undefined" ? naomiWM : null
        function onStageChanged() { factory.applyActiveAppProfile() }
        function onCloseTaskRequested(id, pid, kind) {
            const h = factory.hostMap[id]
            if (h)
                h.requestClose(true)
            if (pid > 0 && typeof naomiApps !== "undefined" && naomiApps)
                naomiApps.stop(pid)
        }
        function onPsiEvictionNotice(title) {
            if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) {
                naomiTabletBridge.pushNotification("Память", "Выгружено фоновое окно",
                                                   "Для сохранения плавности освобождена память: " + title, 1, 0)
            }
        }
    }

    Connections {
        target: typeof naomiDisplayRx !== "undefined" ? naomiDisplayRx : null
        function onSwitchModeRequested(mode) {
            if (mode === 1)
                factory.openSecondDisplay("")
            else if (mode === 0)
                factory.closeSecondDisplay()
        }
    }

    Connections {
        target: typeof naomiProfiles !== "undefined" ? naomiProfiles : null
        function onProfilesChanged() {
            factory.applyActiveAppProfile()
            factory.applyAllLiveProfiles()
        }
    }

    // Gamepad hot-plug auto-launch / auto-close via legacySettings.pad
    Timer {
        id: padGoneTimer
        interval: 3000
        onTriggered: {
            if (typeof naomiGames === "undefined" || !naomiGames || naomiGames.gamepads.length > 0)
                return
            if (!factory.legacySettings || !factory.legacySettings.pad || !factory.legacySettings.pad.goneClose)
                return
            const gh = factory.findHostByAppId("game")
            if (gh && naomiWM)
                naomiWM.closeTask(gh.taskId)
        }
    }

    Connections {
        target: typeof naomiGames !== "undefined" ? naomiGames : null
        function onGamepadsChanged() {
            const n = naomiGames.gamepads ? naomiGames.gamepads.length : 0
            if (n > factory._padCount && factory.legacySettings && factory.legacySettings.pad) {
                padGoneTimer.stop()
                const appearGame = factory.legacySettings.pad.appearGame || ""
                if (appearGame !== "" && typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) {
                    const games = naomiGames.games || []
                    const match = games.find(g => g.path === appearGame)
                    if (match) {
                        factory._gameNow = match
                        naomiAppCatalog.launchApp("game:" + match.path, "fullscreen")
                    }
                }
            } else if (n === 0 && factory._padCount > 0) {
                padGoneTimer.restart()
            }
            factory._padCount = n
        }
    }

    Component.onCompleted: {
        _padCount = (typeof naomiGames !== "undefined" && naomiGames && naomiGames.gamepads)
                    ? naomiGames.gamepads.length : 0
    }
}
