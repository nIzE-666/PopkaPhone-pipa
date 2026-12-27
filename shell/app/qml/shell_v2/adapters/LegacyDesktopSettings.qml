// Solaris Monolith LegacyDesktopSettings (shell_v2/adapters):
// Active ONLY in SolarisShell; holds the 6 backwards-compatible INI Settings groups
// (mouse, trackpad, screen, interface, term, gamepad) for naomiStream, naomiKeyboard,
// Phase 1A LegacySettingsAdapter, and Phase 1B SolarisSettingsSheet input section.
import QtQuick
import QtCore

Item {
    id: root
    visible: false

    property bool loaded: false
    readonly property alias cfg: mouseSettings
    readonly property alias touch: touchSettings
    readonly property alias screen: screenSettings
    readonly property alias ui: uiSettings
    readonly property alias term: termSettings
    readonly property alias pad: padSettings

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
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        property: "mouse"
        when: root.loaded && typeof naomiStream !== "undefined" && naomiStream !== null
        delayed: true
        value: ({
            speed: mouseSettings.speed, accel: mouseSettings.accel, natural: mouseSettings.natural,
            lines: mouseSettings.lines, smooth: mouseSettings.smooth, soft: mouseSettings.soft,
            wheelAccel: mouseSettings.wheelAccel
        })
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
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        property: "trackpad"
        when: root.loaded && typeof naomiStream !== "undefined" && naomiStream !== null
        delayed: true
        value: ({
            speed: touchSettings.speed, accel: touchSettings.accel, tap: touchSettings.tap,
            right: touchSettings.right, drag: touchSettings.drag, hold: touchSettings.hold,
            natural: touchSettings.natural, sspeed: touchSettings.sspeed, inertia: touchSettings.inertia,
            pinch: touchSettings.pinch, jitter: touchSettings.jitter, palm: touchSettings.palm,
            typing: touchSettings.typing, pin: touchSettings.pin, swSide: touchSettings.swSide,
            swUp: touchSettings.swUp, swDown: touchSettings.swDown, show: false
        })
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
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        property: "screen"
        when: root.loaded && typeof naomiStream !== "undefined" && naomiStream !== null
        delayed: true
        value: ({
            width: screenSettings.deskWidth, sharp: screenSettings.sharp, hz: screenSettings.hz,
            clock: screenSettings.clock, clockX: screenSettings.clockX, clockY: screenSettings.clockY,
            exit: screenSettings.exitAfter, sleep: screenSettings.sleep, dim: screenSettings.dim,
            dimLevel: screenSettings.dimLevel, wakeMove: screenSettings.wakeMove
        })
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

    Binding {
        target: typeof naomiKeyboard !== "undefined" ? naomiKeyboard : null
        property: "suppressAutoShow"
        when: typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null
              && typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null
        value: naomiSystemTools.hardwareKeyboard
    }

    Binding {
        target: typeof naomiStream !== "undefined" ? naomiStream : null
        property: "wallpaper"
        when: typeof naomiStream !== "undefined" && naomiStream !== null
              && typeof naomiFiles !== "undefined" && naomiFiles !== null
        value: String(naomiFiles.desktopWallpaper) || "none"
    }

    Component.onCompleted: loaded = true
}
