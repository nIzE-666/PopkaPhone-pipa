// Solaris Monolith WaylandSurfaceHost (shell_v2/hosts — ZERO desktop/ or Naomi.Ui imports):
// Native ShellWindowHost directly over C++ WebSurface for all Linux/Wayland apps & games
// (Telegram, Stream Tube, Camera, DeepSeek, Claude, .desktop apps, retro/Windows games).
// Blocks configure while liveResizing === true and increments naomiWM.waylandConfigureCount on real configure.
import QtQuick
import QtWayland.Compositor
import Naomi.Desk
import Popka.Design
import "../stage"

ShellWindowHost {
    id: host

    property var toplevel: null
    property var xdgSurface: null
    property string surfaceSystem: "app"       // "app" | "win" | "nes" | "ps1" | ...
    property string gamePath: ""
    property real scrollMultiplier: 1.0
    property string backStrategy: "home"
    property bool _surfaceReady: false
    property size _lastConfiguredPx: Qt.size(0, 0)

    readonly property bool isProgram: surfaceSystem === "app" || surfaceSystem === "win"
    readonly property real deskScale: (typeof naomiDesk !== "undefined" && naomiDesk && naomiDesk.scale > 0)
                                      ? naomiDesk.scale : 2.0
    readonly property real pixelScale: (typeof naomiDesk !== "undefined" && naomiDesk && naomiDesk.pixelScale > 0)
                                       ? naomiDesk.pixelScale : 2.0

    _prefersChromeless: true
    _supportsSplit: surfaceSystem === "app" || surfaceSystem === "win"
    _supportsPip: appId === "streamtube" || appId === "web"
    _rawSurfaceItem: view
    _naturalAspect: screenBox.aspect

    // StreamInput dynamic properties on host (walked up via parentItem())
    gameKeys: !isProgram
    androidKeys: isProgram && !naomiInput
    textCommit: surfaceSystem === "app" && !naomiInput

    function takeFocus() {
        if (view.surface)
            view.takeFocus()
        else
            forceActiveFocus()
    }

    function requestClose(force) {
        if (toplevel)
            toplevel.sendClose()
        if (force && pid > 0 && typeof naomiApps !== "undefined" && naomiApps)
            naomiApps.stop(pid)
    }

    function handleBack() {
        if (backStrategy === "key_alt_left" && typeof naomiStream !== "undefined" && naomiStream) {
            naomiStream.injectKey(true, Qt.Key_Left, Qt.AltModifier, "")
            naomiStream.injectKey(false, Qt.Key_Left, Qt.AltModifier, "")
            return true
        }
        if (backStrategy === "key_escape" && typeof naomiStream !== "undefined" && naomiStream) {
            naomiStream.injectKey(true, Qt.Key_Escape, Qt.NoModifier, "")
            naomiStream.injectKey(false, Qt.Key_Escape, Qt.NoModifier, "")
            return true
        }
        return false
    }

    function applySceneProfile(profile) {
        if (!profile)
            return
        if (profile.scrollMultiplier !== undefined)
            scrollMultiplier = profile.scrollMultiplier
        if (profile.backStrategy !== undefined)
            backStrategy = String(profile.backStrategy)
        naomiInput = (profile.appId === "deepseek")
        view.touchMode = profile.touchMode ? String(profile.touchMode) : (profile.nativeTouch ? "native" : "auto")
        if (profile.supportsSplit !== undefined)
            _supportsSplit = !!profile.supportsSplit
        if (profile.appId === "streamtube" || profile.appId === "web")
            _supportsPip = true
    }

    function syncPadTarget() {
        if (typeof naomiPadKeys === "undefined" || !naomiPadKeys)
            return
        if (surfaceSystem !== "app" && host.active && host.hosted)
            naomiPadKeys.setTarget(view, gamePath, surfaceSystem)
        else if (surfaceSystem !== "app" && !host.active)
            naomiPadKeys.setTarget(null, "", "")
    }

    function fit() {
        if (host.liveResizing || !host.hosted || !toplevel)
            return
        if (surfaceSystem === "win")
            return
        const targetPx = (surfaceSystem === "app")
                         ? Qt.size(Math.round(screenBox.width * deskScale),
                                   Math.round(screenBox.height * deskScale))
                         : Qt.size(Math.round(screenBox.fitW * deskScale),
                                   Math.round(screenBox.fitH * deskScale))
        if (targetPx.width <= 0 || targetPx.height <= 0)
            return
        if (targetPx.width === _lastConfiguredPx.width && targetPx.height === _lastConfiguredPx.height)
            return
        _lastConfiguredPx = targetPx
        if (surfaceSystem === "app") {
            toplevel.sendMaximized(targetPx)
        } else if (toplevel.sendFullscreen) {
            toplevel.sendFullscreen(targetPx)
        }
        if (typeof naomiWM !== "undefined" && naomiWM)
            naomiWM.incrementConfigureCount()
    }

    Timer {
        id: fitTimer
        interval: 33
        onTriggered: host.fit()
    }

    onLiveResizingChanged: {
        if (!liveResizing && hosted)
            fitTimer.restart()
    }
    onHostedChanged: {
        syncPadTarget()
        if (hosted && !liveResizing)
            fitTimer.restart()
    }
    onActiveChanged: {
        syncPadTarget()
        if (active && hosted)
            takeFocus()
    }
    Component.onCompleted: {
        // Guarantee WebSurface.opaque is set strictly BEFORE binding shellSurface.
        view.opaque = host.isProgram
        host._surfaceReady = true
        if (host.hosted && !host.liveResizing)
            fitTimer.restart()
    }
    Component.onDestruction: {
        if (surfaceSystem !== "app" && typeof naomiPadKeys !== "undefined" && naomiPadKeys)
            naomiPadKeys.setTarget(null, "", "")
    }

    Connections {
        target: host.toplevel
        function onTitleChanged() {
            if (host.toplevel && host.toplevel.title)
                host.windowTitle = host.toplevel.title
        }
    }

    Item {
        id: screenBox
        anchors.fill: parent
        clip: true

        Rectangle {
            anchors.fill: parent
            color: "#000000"
            visible: !view.surface || screenBox.fitW < screenBox.width - 1 || screenBox.fitH < screenBox.height - 1
        }

        readonly property real unit: view.surface && view.surface.destinationSize.width > 0
                                     ? view.width / view.surface.destinationSize.width : 1.0
        readonly property rect geo: (host.xdgSurface && host.xdgSurface.windowGeometry)
                                    ? host.xdgSurface.windowGeometry : Qt.rect(0, 0, 0, 0)
        readonly property rect part: (host.surfaceSystem === "app" && geo.width > 0)
                                     ? Qt.rect(geo.x * unit, geo.y * unit, geo.width * unit, geo.height * unit)
                                     : Qt.rect(0, 0, view.width, view.height)
        readonly property size sourceSz: !view.surface ? Qt.size(0, 0)
                                         : host.surfaceSystem === "app" ? Qt.size(part.width, part.height)
                                         : host.isProgram ? view.surface.destinationSize : view.surface.bufferSize
        readonly property real aspect: host.surfaceSystem === "nes" && sourceSz.height > 0
                                       ? (sourceSz.width / sourceSz.height * 8.0 / 7.0)
                                       : (host.isProgram && sourceSz.height > 0 ? (sourceSz.width / sourceSz.height) : (4.0 / 3.0))
        readonly property real fitH: Math.round(Math.min(height, width / Math.max(0.2, aspect)) * host.pixelScale) / host.pixelScale
        readonly property real fitW: Math.round(Math.min(width, fitH * aspect) * host.pixelScale) / host.pixelScale

        onWidthChanged: if (!host.liveResizing) fitTimer.restart()
        onHeightChanged: if (!host.liveResizing) fitTimer.restart()

        WebSurface {
            id: view
            property bool commandKeys: false
            property bool gameKeys: !host.isProgram
            property bool androidKeys: host.isProgram && !host.naomiInput
            property bool textCommit: host.surfaceSystem === "app" && !host.naomiInput

            opaque: host.isProgram
            paintEnabled: host.hosted
            pointerFrames: host.surfaceSystem === "app"
            touchToPointer: host.surfaceSystem === "app"
            touchMode: host.isProgram ? "auto" : "native"
            touchScrollSpeed: {
                const base = (host.shellBridge && host.shellBridge.tabletTouchScrollPercent > 0)
                             ? host.shellBridge.tabletTouchScrollPercent : 100
                return Math.max(10, Math.min(200, Math.round(base * host.scrollMultiplier)))
            }
            shellSurface: host._surfaceReady ? host.xdgSurface : null
            moveItem: Item {}

            readonly property real sx: screenBox.part.width > 0 ? screenBox.fitW / screenBox.part.width : 1.0
            readonly property real sy: screenBox.part.height > 0 ? screenBox.fitH / screenBox.part.height : 1.0
            x: Math.round((screenBox.width - screenBox.fitW) * 0.5 * host.pixelScale) / host.pixelScale - screenBox.part.x * sx
            y: Math.round((screenBox.height - screenBox.fitH) * 0.5 * host.pixelScale) / host.pixelScale - screenBox.part.y * sy
            transform: Scale { xScale: view.sx; yScale: view.sy }

            outline: Qt.rect(-x / sx, -y / sy, screenBox.width / sx, screenBox.height / sy)
            corner: host.cornerRadius / Math.max(0.01, sy)
            pixel: 1.0 / (host.deskScale * Math.max(0.01, sy))

            onPointerPressed: host.activated(host.taskId)
            onHapticRequested: (ms) => {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(ms)
            }
            onSurfaceChanged: {
                if (surface && !host._ready)
                    host._ready = true
            }
            onSurfaceDestroyed: host.closeCompleted(host.taskId)
        }
    }
}
