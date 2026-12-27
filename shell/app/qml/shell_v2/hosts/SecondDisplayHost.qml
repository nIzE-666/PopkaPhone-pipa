// Solaris Monolith SecondDisplayHost (shell_v2/hosts — ZERO desktop/ or Naomi.Ui imports):
// Zero-copy NV12 PopkaLink Windows 2nd-display receiver using nv12_rounded.frag.qsb with
// blending: cornerRadiusPx > 0.0 (zero blending in 120 fps fullscreen, G2 rounded corners in PiP/Freeform),
// PiP 60 Hz VRR override (naomiDisplay.setPipRefreshOverride), CursorOverlay, and multitouch -> Windows.
import QtQuick
import Naomi.DisplayRx
import Popka.Design
import "../stage"

ShellWindowHost {
    id: host

    property bool hudVisible: false
    property bool barVisible: false
    property bool _closing: false

    readonly property bool inPip: host.hosted && host.slotRole === "pip"
    readonly property bool clock24h: (typeof naomiSolaris !== "undefined" && naomiSolaris) ? naomiSolaris.clock24h : true
    readonly property date now: (host.shellBridge && host.shellBridge.now) ? host.shellBridge.now : new Date()

    _ready: true
    _prefersChromeless: true
    _supportsSplit: true
    _supportsPip: true
    _naturalAspect: srcW / Math.max(1, srcH)

    function syncPipRefresh() {
        if (typeof naomiDisplay !== "undefined" && naomiDisplay)
            naomiDisplay.setPipRefreshOverride(inPip ? 60 : 0)
    }

    onInPipChanged: syncPipRefresh()
    onHostedChanged: {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
            naomiDisplayRx.viewOpen = hosted
        if (!hosted)
            barVisible = false
    }
    onActiveChanged: {
        if (active && hosted)
            Qt.callLater(() => host.forceActiveFocus())
    }

    Component.onCompleted: {
        syncPipRefresh()
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
            naomiDisplayRx.setCursorOverlay(cursorOverlay)
    }
    Component.onDestruction: {
        if (typeof naomiDisplay !== "undefined" && naomiDisplay)
            naomiDisplay.setPipRefreshOverride(0)
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
            naomiDisplayRx.viewOpen = false
    }

    function takeFocus() {
        forceActiveFocus()
    }

    function requestClose(force) {
        if (_closing)
            return
        _closing = true
        if (typeof naomiDisplay !== "undefined" && naomiDisplay)
            naomiDisplay.setPipRefreshOverride(0)
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
            naomiDisplayRx.viewOpen = false
            naomiDisplayRx.sendSwitchMode(0)
        }
        Qt.callLater(() => host.closeCompleted(host.taskId))
    }

    Timer {
        id: barHideTimer
        interval: 4500
        onTriggered: host.barVisible = false
    }

    function showBar() {
        barVisible = true
        barHideTimer.restart()
    }

    // Black backing & wake-on-tap when PC is sleeping
    Rectangle {
        anchors.fill: parent
        radius: host.cornerRadius
        color: "#000000"

        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {
                host.activated(host.taskId)
                if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.hostSleeping) {
                    naomiDisplayRx.sendKey(true, Qt.Key_Shift, 0, "")
                    naomiDisplayRx.sendKey(false, Qt.Key_Shift, 0, "")
                }
            }
        }
    }

    // Invisible NV12 plane texture providers (zero-copy QRhiTexture R8 + RG8)
    DisplayVideoPlane {
        id: yPlane
        decoder: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) ? naomiDisplayRx.decoder : null
        plane: 0
        width: 1; height: 1; opacity: 0
    }
    DisplayVideoPlane {
        id: uvPlane
        decoder: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) ? naomiDisplayRx.decoder : null
        plane: 1
        width: 1; height: 1; opacity: 0
    }

    readonly property int srcW: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.videoWidth > 0)
                                ? naomiDisplayRx.videoWidth : 1920
    readonly property int srcH: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.videoHeight > 0)
                                ? naomiDisplayRx.videoHeight : 1200
    readonly property real fitScale: Math.min(width / Math.max(1, srcW), height / Math.max(1, srcH))
    readonly property real videoW: Math.round(srcW * fitScale)
    readonly property real videoH: Math.round(srcH * fitScale)
    readonly property real videoX: Math.round((width - videoW) * 0.5)
    readonly property real videoY: Math.round((height - videoH) * 0.5)

    Item {
        id: videoBox
        x: host.videoX
        y: host.videoY
        width: host.videoW
        height: host.videoH
        visible: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null
                 && naomiDisplayRx.decoder && naomiDisplayRx.decoder.hasFrame && !naomiDisplayRx.hostSleeping

        ShaderEffect {
            anchors.fill: parent
            readonly property real scalePx: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0
            property variant luma: yPlane
            property variant chroma: uvPlane
            property matrix4x4 colorMatrix: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.decoder)
                                            ? naomiDisplayRx.decoder.colorMatrix : Qt.matrix4x4()
            property vector2d sizePx: Qt.vector2d(Math.max(1, width * scalePx), Math.max(1, height * scalePx))
            property real cornerRadiusPx: host.cornerRadius * scalePx
            blending: cornerRadiusPx > 0.0
            fragmentShader: Qt.resolvedUrl("../../../shaders/nv12_rounded.frag.qsb")
        }

        CursorOverlay {
            id: cursorOverlay
            anchors.fill: parent
            z: 5
            cursorScale: host.fitScale
            visible: typeof naomiDisplayRx === "undefined" || !naomiDisplayRx || !naomiDisplayRx.movieActive
        }

        // Multitouch -> Windows (disabled in PiP so PiP drag/tap works cleanly)
        MultiPointTouchArea {
            id: touchArea
            anchors.fill: parent
            z: 2
            enabled: !host.inPip
            maximumTouchPoints: 3
            property var activePts: ({})
            property bool lmbDown: false
            property real lastScrollY: 0
            property real lastScrollX: 0
            property bool twoFingerScroll: false
            property bool threeFingerActive: false
            property bool pendingTap: false
            property real downX: 0
            property real downY: 0
            property bool longPressed: false

            function activeIds() { return Object.keys(activePts) }

            Timer {
                id: rmbTimer
                interval: 480
                onTriggered: {
                    if (!touchArea.twoFingerScroll && !touchArea.threeFingerActive
                        && (touchArea.pendingTap || touchArea.lmbDown)
                        && typeof naomiDisplayRx !== "undefined" && naomiDisplayRx) {
                        touchArea.longPressed = true
                        touchArea.pendingTap = false
                        if (touchArea.lmbDown) {
                            touchArea.lmbDown = false
                            naomiDisplayRx.sendTouch(3, 0, touchArea.downX, touchArea.downY, 0, 0)
                        }
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(16)
                        naomiDisplayRx.sendTouch(5, 0, touchArea.downX, touchArea.downY, 0, 0)
                    }
                }
            }

            onPressed: (pts) => {
                host.activated(host.taskId)
                if (typeof naomiDisplayRx === "undefined" || !naomiDisplayRx)
                    return
                for (let i = 0; i < pts.length; ++i)
                    activePts[String(pts[i].pointId)] = { x: pts[i].x, y: pts[i].y }
                const ids = activeIds()
                if (ids.length >= 3) {
                    rmbTimer.stop(); pendingTap = false
                    if (lmbDown) { lmbDown = false; naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0) }
                    twoFingerScroll = false; threeFingerActive = true
                    host.showBar()
                    return
                }
                if (ids.length === 2) {
                    rmbTimer.stop(); pendingTap = false
                    if (lmbDown) { lmbDown = false; naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0) }
                    if (!threeFingerActive) {
                        twoFingerScroll = true
                        const a = activePts[ids[0]], b = activePts[ids[1]]
                        lastScrollX = (a.x + b.x) * 0.5
                        lastScrollY = (a.y + b.y) * 0.5
                    }
                    return
                }
                if (ids.length === 1 && !twoFingerScroll && !threeFingerActive) {
                    const p0 = activePts[ids[0]]
                    longPressed = false
                    const nx = Math.max(0, Math.min(1, p0.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, p0.y / Math.max(1, height)))
                    downX = nx; downY = ny
                    pendingTap = true; lmbDown = false
                    rmbTimer.restart()
                    naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                }
            }

            onUpdated: (pts) => {
                if (typeof naomiDisplayRx === "undefined" || !naomiDisplayRx)
                    return
                for (let i = 0; i < pts.length; ++i)
                    activePts[String(pts[i].pointId)] = { x: pts[i].x, y: pts[i].y }
                const ids = activeIds()
                if (threeFingerActive || ids.length >= 3)
                    return
                if (ids.length === 2) {
                    rmbTimer.stop(); pendingTap = false
                    if (lmbDown) { lmbDown = false; naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0) }
                    const a = activePts[ids[0]], b = activePts[ids[1]]
                    const cx = (a.x + b.x) * 0.5, cy = (a.y + b.y) * 0.5
                    if (!twoFingerScroll) {
                        twoFingerScroll = true; lastScrollX = cx; lastScrollY = cy
                        return
                    }
                    const dx = (cx - lastScrollX) / Math.max(1, width)
                    const dy = (cy - lastScrollY) / Math.max(1, height)
                    lastScrollX = cx; lastScrollY = cy
                    naomiDisplayRx.sendTouch(4, 0, Math.max(0, Math.min(1, cx / Math.max(1, width))),
                                             Math.max(0, Math.min(1, cy / Math.max(1, height))), dx, dy)
                    return
                }
                if (!twoFingerScroll && (pendingTap || lmbDown) && ids.length === 1) {
                    const p0 = activePts[ids[0]]
                    const nx = Math.max(0, Math.min(1, p0.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, p0.y / Math.max(1, height)))
                    const dist = Math.hypot((nx - downX) * width, (ny - downY) * height)
                    if (pendingTap && dist > 10) {
                        rmbTimer.stop(); pendingTap = false; lmbDown = true
                        naomiDisplayRx.sendTouch(0, 0, downX, downY, 0, 0)
                        naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                    } else if (lmbDown) {
                        naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                    }
                }
            }

            onReleased: (pts) => {
                rmbTimer.stop()
                let lastPos = null
                for (let i = 0; i < pts.length; ++i) {
                    lastPos = { x: pts[i].x, y: pts[i].y }
                    delete activePts[String(pts[i].pointId)]
                }
                const remaining = activeIds().length
                if (typeof naomiDisplayRx === "undefined" || !naomiDisplayRx || twoFingerScroll || threeFingerActive) {
                    if (remaining === 0) {
                        twoFingerScroll = false; threeFingerActive = false
                        pendingTap = false; lmbDown = false; longPressed = false
                    }
                    return
                }
                if (pendingTap && !longPressed && remaining === 0 && lastPos) {
                    pendingTap = false
                    const nx = Math.max(0, Math.min(1, lastPos.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, lastPos.y / Math.max(1, height)))
                    naomiDisplayRx.sendTouch(0, 0, nx, ny, 0, 0)
                    naomiDisplayRx.sendTouch(2, 0, nx, ny, 0, 0)
                } else if (lmbDown && !longPressed && remaining === 0 && lastPos) {
                    lmbDown = false
                    const nx = Math.max(0, Math.min(1, lastPos.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, lastPos.y / Math.max(1, height)))
                    naomiDisplayRx.sendTouch(2, 0, nx, ny, 0, 0)
                }
                if (remaining === 0) {
                    pendingTap = false; lmbDown = false; longPressed = false
                }
            }

            onCanceled: {
                rmbTimer.stop()
                activePts = ({})
                twoFingerScroll = false; threeFingerActive = false
                pendingTap = false; longPressed = false
                if (lmbDown && typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
                    naomiDisplayRx.sendTouch(3, 0, 0, 0, 0, 0)
                lmbDown = false
            }
        }
    }

    // Standby / PC sleep screen styled with Solaris Monolith Tokens
    Item {
        anchors.fill: parent
        visible: !videoBox.visible

        Rectangle {
            anchors.fill: parent
            radius: host.cornerRadius
            color: Tokens.bg
        }

        Column {
            anchors.centerIn: parent
            spacing: 14

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatTime(host.now, host.clock24h ? "HH:mm" : "h:mm ap")
                font.family: Tokens.fontDisplay
                font.pixelSize: host.inPip ? 40 : 88
                font.weight: Font.Light
                color: Tokens.textPrimary
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.hostSleeping)
                      ? "ПК спит · коснитесь экрана или нажмите клавишу"
                      : ((typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
                         ? naomiDisplayRx.statusText : "Ожидание подключения PopkaLink…")
                font.family: Tokens.fontBody
                font.pixelSize: host.inPip ? 12 : 15
                color: Tokens.textSecondary
            }

            // Wi-Fi 6-digit pairing card
            MonolithSurface {
                visible: !host.inPip && typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.pairingCode !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: 400
                height: 148
                fillColor: Tokens.surface1
                rimColor: Tokens.accent
                rimHighlightColor: Tokens.rimHighlight
                cornerRadius: Tokens.rMd
                hairlineWidth: Tokens.hairline

                Column {
                    anchors.centerIn: parent
                    spacing: 10
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Сопряжение · " + (naomiDisplayRx ? naomiDisplayRx.pairingPeerName : "")
                        font.family: Tokens.fontBody; font.pixelSize: 13
                        color: Tokens.textSecondary
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: naomiDisplayRx ? naomiDisplayRx.pairingCode : ""
                        font.family: Tokens.fontMono; font.pixelSize: 30; font.weight: Font.Bold
                        color: Tokens.accent
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 10
                        MonolithButton {
                            accent: true
                            height: 42
                            text: "Подтвердить"
                            onClicked: if (naomiDisplayRx) naomiDisplayRx.confirmPairing(true)
                        }
                        MonolithButton {
                            danger: true
                            height: 42
                            text: "Отклонить"
                            onClicked: if (naomiDisplayRx) naomiDisplayRx.confirmPairing(false)
                        }
                    }
                }
            }

            MonolithButton {
                visible: !host.inPip
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Вернуться в PopkaPhone"
                onClicked: host.requestClose(true)
            }
        }
    }

    // Top-center reveal area for PopkaLink toolbar
    MouseArea {
        visible: !host.inPip
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: 220
        height: 24
        z: 20
        onClicked: host.showBar()
    }

    Rectangle {
        visible: !host.inPip && !host.barVisible && videoBox.visible
        anchors.top: parent.top
        anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        width: 56; height: 3.5; radius: 2
        color: Tokens.withAlpha(Tokens.textPrimary, 0.38)
        z: 19
    }

    // Floating Solaris Monolith control toolbar
    MonolithSurface {
        visible: !host.inPip && host.barVisible
        z: 30
        anchors.top: parent.top
        anchors.topMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: barRow.implicitWidth + 24
        height: 58
        fillColor: Tokens.surface1
        rimColor: Tokens.rim
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 8

            MonolithButton {
                height: 42
                accent: true
                icon: "tablet"
                text: "В PopkaPhone"
                onClicked: { host.barVisible = false; host.requestClose(true) }
            }
            MonolithButton {
                height: 42
                width: 44
                icon: "keyboard"
                onClicked: {
                    barHideTimer.restart()
                    if (host.shellBridge && typeof host.shellBridge.toggleKeyboard === "function")
                        host.shellBridge.toggleKeyboard()
                }
            }
            MonolithButton {
                height: 42
                width: 44
                checked: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.audioEnabled
                icon: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.audioEnabled)
                      ? "volume_up" : "volume_off"
                onClicked: {
                    barHideTimer.restart()
                    if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
                        naomiDisplayRx.audioEnabled = !naomiDisplayRx.audioEnabled
                }
            }
            MonolithButton {
                height: 42
                width: 44
                icon: "refresh"
                onClicked: {
                    barHideTimer.restart()
                    if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
                        naomiDisplayRx.requestKeyFrame()
                }
            }
            MonolithButton {
                height: 42
                width: 44
                checked: host.hudVisible
                icon: "monitoring"
                onClicked: {
                    barHideTimer.restart()
                    host.hudVisible = !host.hudVisible
                }
            }
        }
    }

    // Stream telemetry pill
    Rectangle {
        visible: host.hudVisible && typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null
        z: 25
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.margins: 12
        width: hudLbl.implicitWidth + 20
        height: 30
        radius: Tokens.rXs
        color: Tokens.surface1
        border.width: 1
        border.color: Tokens.rim

        Text {
            id: hudLbl
            anchors.centerIn: parent
            text: (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
                  ? (naomiDisplayRx.transportLabel + " · " + naomiDisplayRx.codecName + " "
                     + naomiDisplayRx.videoWidth + "×" + naomiDisplayRx.videoHeight
                     + " · " + Math.round(naomiDisplayRx.fps) + " fps · "
                     + naomiDisplayRx.rttMs.toFixed(1) + " ms · потери " + naomiDisplayRx.lossPercent.toFixed(1) + "%")
                  : ""
            font.family: Tokens.fontMono
            font.pixelSize: 11
            color: Tokens.ok
        }
    }

    Keys.onPressed: (e) => {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && host.hosted && host.active) {
            naomiDisplayRx.sendKey(true, e.key, e.modifiers, e.text)
            e.accepted = true
        }
    }
    Keys.onReleased: (e) => {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && host.hosted && host.active) {
            naomiDisplayRx.sendKey(false, e.key, e.modifiers, "")
            e.accepted = true
        }
    }
}
