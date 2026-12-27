// Solaris Monolith AndroidSurfaceHost (shell_v2/hosts — ZERO desktop/ or Naomi.Ui imports):
// Native ShellWindowHost over AndroidSurface + AndroidMove for Waydroid tasks.
// Crops DecorCaptionView (hiddenPx = 64), installs passive PointHandler on subsurfaces for focus,
// forwards smooth scroll via naomiAndroid.wheel, holds liveResizing snapshot across mover.resizing
// (up to 600 ms), calls naomiAndroid.markWindowShown(pkg) on ready (F0592), and emits stuckDetected after 12 s.
import QtQuick
import QtWayland.Compositor
import Naomi.Desk
import Popka.Design
import "../stage"

ShellWindowHost {
    id: host

    property var toplevel: null
    property var xdgSurface: null
    property int hiddenPx: 64
    property bool _closing: false
    property bool _androidResizeHold: false
    property var _watchedLayers: []

    readonly property real deskScale: (typeof naomiDesk !== "undefined" && naomiDesk && naomiDesk.scale > 0)
                                      ? naomiDesk.scale : 2.0
    readonly property real hidden: hiddenPx / deskScale
    readonly property string pkg: {
        const aid = toplevel && toplevel.appId ? String(toplevel.appId) : host.appId
        return aid.startsWith("waydroid.") ? aid.substring(9) : aid
    }

    _prefersChromeless: true
    _supportsSplit: true
    _supportsPip: false
    _rawSurfaceItem: app
    androidKeys: true

    function takeFocus() {
        if (app.surface)
            app.takeFocus()
        else
            forceActiveFocus()
    }

    function requestClose(force) {
        _closing = true
        if (toplevel)
            toplevel.sendClose()
        else
            closeCompleted(taskId)
    }

    function handleBack() {
        if (typeof naomiStream !== "undefined" && naomiStream) {
            naomiStream.injectKey(true, Qt.Key_Escape, Qt.NoModifier, "")
            naomiStream.injectKey(false, Qt.Key_Escape, Qt.NoModifier, "")
            return true
        }
        return false
    }

    function layerAt(p) {
        const q = mapToItem(app, p.x, p.y)
        let top = null
        for (let i = 0; i < app.children.length; ++i) {
            const c = app.children[i]
            if (c.surface && c.visible && q.x >= c.x && q.y >= c.y && q.x < c.x + c.width && q.y < c.y + c.height)
                top = c
        }
        return top
    }

    function watchLayers() {
        for (let i = 0; i < app.children.length; ++i) {
            const c = app.children[i]
            if (!c.surface || _watchedLayers.indexOf(c) >= 0)
                continue
            c.focusOnClick = false
            pressWatchComp.createObject(c)
            _watchedLayers.push(c)
        }
        _watchedLayers = _watchedLayers.filter(c => app.children.indexOf(c) >= 0)
    }

    function commitAndroidResize() {
        if (!host.hosted || host.width <= 40 || host.height <= 40)
            return
        mover.setPreview(Qt.rect(0, hidden, host.width, host.height))
        mover.commitResize()
        if (mover.resizing) {
            _androidResizeHold = true
            resizeHoldTimer.restart()
        }
    }

    // 12-second stuck-window watchdog (Waydroid display hang)
    Timer {
        interval: 12000
        running: !host._ready && !host._closing
                 && typeof naomiAndroid !== "undefined" && naomiAndroid !== null
                 && !naomiAndroid.frozen && naomiAndroid.state === "on"
        onTriggered: host.stuckDetected(host.taskId)
    }

    // Caps asynchronous Android resize snapshot hold to 600 ms
    Timer {
        id: resizeHoldTimer
        interval: 600
        onTriggered: host._androidResizeHold = false
    }

    // Keep snapshot visible during asynchronous Waydroid ResizeTask
    Loader {
        anchors.fill: parent
        z: 41
        active: host._androidResizeHold && !host.liveResizing && host.width > 40 && host.height > 40
        sourceComponent: ShaderEffectSource {
            readonly property real dpr: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0
            anchors.fill: parent
            sourceItem: mover
            live: false
            hideSource: true
            smooth: true
            textureSize: Qt.size(Math.max(16, Math.round(mover.width * dpr * 0.5)),
                                 Math.max(16, Math.round(mover.height * dpr * 0.5)))
            Component.onCompleted: scheduleUpdate()
        }
    }

    Component {
        id: pressWatchComp
        PointHandler {
            acceptedButtons: Qt.AllButtons
            onActiveChanged: {
                if (active) {
                    host.activated(host.taskId)
                    host.takeFocus()
                }
            }
        }
    }

    // Debounced resize commit for Split View, Portrait 900x1440, Freeform, and slot changes
    Timer {
        id: androidResizeTimer
        interval: 33
        onTriggered: {
            if (!host.liveResizing && host.hosted)
                host.commitAndroidResize()
        }
    }

    onLiveResizingChanged: {
        if (!liveResizing && hosted)
            androidResizeTimer.restart()
    }
    onHostedChanged: {
        if (hosted && !liveResizing)
            androidResizeTimer.restart()
    }
    onWidthChanged: if (hosted && !liveResizing) androidResizeTimer.restart()
    onHeightChanged: if (hosted && !liveResizing) androidResizeTimer.restart()

    Component.onCompleted: {
        const wPx = Math.round(Math.max(480, host.width > 0 ? host.width : 1440) * deskScale)
        const hPx = Math.round(Math.max(320, host.height > 0 ? host.height : 880) * deskScale) + hiddenPx
        if (toplevel && wPx > 0 && hPx > 0)
            toplevel.sendMaximized(Qt.size(wPx, hPx))
    }

    Connections {
        target: host.toplevel
        function onSetMinimized() {
            if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.primaryTaskId === host.taskId)
                naomiWM.showHome()
        }
    }

    Connections {
        target: typeof naomiAndroid !== "undefined" ? naomiAndroid : null
        function onScrollEnded(layer) {
            if (host.active && host.hosted && app.children.indexOf(layer) < 0)
                naomiAndroid.refocus(app)
        }
    }

    Rectangle {
        anchors.fill: parent
        color: "#000000"
    }

    AndroidMove {
        id: mover
        x: 0
        y: -host.hidden
        width: host.width
        height: host.height + host.hidden
        surface: app
        pkg: host.pkg
        hiddenPx: host.hiddenPx
        tasks: (typeof naomiAndroid !== "undefined" && naomiAndroid) ? naomiAndroid.tasks : []
        onWantTasks: if (typeof naomiAndroid !== "undefined" && naomiAndroid) naomiAndroid.refreshTasks()
        onMoveTask: (from, to) => { if (typeof naomiAndroid !== "undefined" && naomiAndroid) naomiAndroid.moveTask(host.pkg, from, to) }
        onResizeTask: (from, to) => { if (typeof naomiAndroid !== "undefined" && naomiAndroid) naomiAndroid.resizeTask(host.pkg, from, to) }
        onResizingChanged: {
            if (!resizing) {
                resizeHoldTimer.stop()
                host._androidResizeHold = false
            }
        }

        AndroidSurface {
            id: app
            property bool androidKeys: true
            property bool commandKeys: false
            surface: host.xdgSurface ? host.xdgSurface.surface : null
            paintEnabled: host.hosted
            focusOnClick: true
            readonly property real px: surface && width > 0 ? surface.destinationSize.width / width : 1.0
            scale: px / host.deskScale
            transformOrigin: Item.TopLeft
            onSurfaceDestroyed: host.closeCompleted(host.taskId)
            onChildrenChanged: {
                host.watchLayers()
                if (!host._ready) {
                    for (let i = 0; i < children.length; ++i) {
                        if (children[i].surface) {
                            host._ready = true
                            if (typeof naomiAndroid !== "undefined" && naomiAndroid)
                                naomiAndroid.markWindowShown(host.pkg)
                            break
                        }
                    }
                }
            }
        }
    }

    // Smooth wheel gesture forwarding to Android layer
    MouseArea {
        anchors.fill: parent
        z: 50
        acceptedButtons: Qt.NoButton
        Component.onCompleted: cursorShape = undefined
        onWheel: (e) => {
            if (typeof naomiAndroid === "undefined" || !naomiAndroid) {
                e.accepted = false
                return
            }
            const layer = host.layerAt(Qt.point(e.x, e.y))
            if (!layer) {
                e.accepted = false
                return
            }
            const dx = e.pixelDelta.x !== 0 ? e.pixelDelta.x : e.angleDelta.x / 120 * 100
            const dy = e.pixelDelta.y !== 0 ? e.pixelDelta.y : e.angleDelta.y / 120 * 100
            const a = mapToItem(layer, e.x, e.y)
            const b = mapToItem(layer, e.x + dx, e.y + dy)
            naomiAndroid.wheel(layer, a, Qt.point(b.x - a.x, b.y - a.y), e.phase === Qt.ScrollEnd)
        }
    }
}
