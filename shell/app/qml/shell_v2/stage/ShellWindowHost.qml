// Solaris Monolith unified ShellWindowHost contract (shell_v2/stage):
// Every window in WorkspaceStage inherits this exact interface (0 hasOwnProperty, 0 dynamic Qt.binding).
// Provides an ephemeral 0.5x ShaderEffectSource snapshot strictly while liveResizing === true
// (zero FBO allocation at rest) and a non-blocking ANR/unresponsive recovery banner.
import QtQuick
import Popka.Design

Item {
    id: host

    // ---------- Stage -> Host contract ----------
    required property string taskId
    required property string appId
    required property string windowKind       // "wayland" | "android" | "popkalink" | "legacy_adapter"

    property bool active: false
    property bool hosted: false
    property string slotRole: "none"          // "none" | "fullscreen" | "split_primary" | "split_secondary" | "freeform" | "pip"
    property bool liveResizing: false
    property bool unresponsive: false
    property real cornerRadius: 0
    property QtObject shellBridge: null
    property int pid: -1
    property string windowTitle: ""

    // Dynamic properties inspected by StreamInput (shell/stream/stream_input.cpp:392-415,603-605).
    // Note: commandKeys is declared directly on the focusable child item (TermView/WebSurface/AndroidSurface).
    property bool androidKeys: false
    property bool gameKeys: false
    property bool naomiInput: false
    property bool textCommit: false

    // ---------- Host -> Stage readonly contract (backed by internal writable props for subclasses) ----------
    property bool _ready: false
    property bool _immersive: false
    property bool _prefersChromeless: false
    property bool _supportsSplit: true
    property bool _supportsPip: false
    property real _naturalAspect: 16.0 / 10.0
    property Item _rawSurfaceItem: null

    readonly property bool ready: _ready
    readonly property bool immersive: _immersive
    readonly property bool prefersChromeless: _prefersChromeless
    readonly property bool supportsSplit: _supportsSplit
    readonly property bool supportsPip: _supportsPip
    readonly property real naturalAspect: _naturalAspect
    readonly property Item snapshotSource: contentContainer
    readonly property Item rawSurfaceItem: _rawSurfaceItem

    default property alias hostContent: contentContainer.data

    // ---------- Host -> Stage signals ----------
    signal activated(string taskId)
    signal closeCompleted(string taskId)
    signal exited(string taskId, int exitCode)
    signal titleChanged(string taskId, string title)
    signal immersiveStateChanged(string taskId, bool immersive)
    signal stuckDetected(string taskId)
    signal restartRequested(string taskId)
    signal forceCloseRequested(string taskId)

    onImmersiveChanged: immersiveStateChanged(taskId, immersive)
    onWindowTitleChanged: titleChanged(taskId, windowTitle)

    // ---------- Overridable lifecycle & interaction methods ----------
    function takeFocus() {
        forceActiveFocus()
    }
    function requestClose(force) {
        closeCompleted(taskId)
    }
    function handleBack() {
        return false
    }
    function applySceneProfile(profile) {
    }
    function canAcceptDrop() {
        return false
    }
    function handleFileDrop(localPt, paths) {
        return false
    }

    // ---------- Ephemeral 0.5x snapshot during liveResizing ----------
    property real _frozenW: 0
    property real _frozenH: 0

    onLiveResizingChanged: {
        if (liveResizing) {
            _frozenW = width
            _frozenH = height
        } else {
            _frozenW = 0
            _frozenH = 0
        }
    }

    Item {
        id: contentContainer
        x: 0
        y: 0
        width: (host.liveResizing && host._frozenW > 40) ? host._frozenW : host.width
        height: (host.liveResizing && host._frozenH > 40) ? host._frozenH : host.height
        clip: true
    }

    Loader {
        id: liveSnapshotLoader
        anchors.fill: parent
        z: 40
        active: host.liveResizing && host.width > 40 && host.height > 40
        sourceComponent: ShaderEffectSource {
            readonly property real dpr: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0
            anchors.fill: parent
            sourceItem: contentContainer
            live: false
            hideSource: true
            smooth: true
            textureSize: Qt.size(Math.max(16, Math.round(contentContainer.width * dpr * 0.5)),
                                 Math.max(16, Math.round(contentContainer.height * dpr * 0.5)))
            Component.onCompleted: scheduleUpdate()
        }
    }

    // ---------- Non-blocking ANR / crash recovery banner ----------
    Rectangle {
        visible: host.unresponsive && host.hosted
        z: 80
        anchors.top: parent.top
        anchors.topMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.min(parent.width - 32, bannerRow.implicitWidth + 28)
        height: 56
        radius: Tokens.rMd
        color: Tokens.surface1
        border.width: 1.5
        border.color: Tokens.warn

        Row {
            id: bannerRow
            anchors.centerIn: parent
            spacing: 10

            Text {
                text: "warning"
                font.family: Tokens.fontIcons
                font.pixelSize: 20
                color: Tokens.warn
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: (host.windowTitle || host.appId) + " не отвечает"
                font.family: Tokens.fontBody
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }

            MonolithButton {
                height: 36
                accent: true
                text: "Перезапустить"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: host.restartRequested(host.taskId)
            }

            MonolithButton {
                height: 36
                danger: true
                text: "Закрыть"
                anchors.verticalCenter: parent.verticalCenter
                onClicked: host.forceCloseRequested(host.taskId)
            }
        }
    }
}
