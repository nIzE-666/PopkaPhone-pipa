// Визуальный индикатор жеста Edge Back у левого/правого края экрана (в стиле Android 14 / Прилив).
import QtQuick

Item {
    id: indicator
    property bool active: false
    property int side: 0          // -1 left edge, +1 right edge
    property real touchY: 450
    property real progress: 0     // 0..1
    property bool triggered: false

    visible: active && side !== 0 && progress > 0.01
    anchors.fill: parent
    z: 4500

    readonly property real pillW: 44 + 14 * Math.min(1, progress)
    readonly property real pillH: 56
    readonly property real travel: 18 + 38 * Math.min(1, progress)

    Rectangle {
        id: pill
        width: indicator.pillW
        height: indicator.pillH
        radius: height / 2
        x: indicator.side < 0
               ? (-width * 0.4 + indicator.travel)
               : (indicator.width - width * 0.6 - indicator.travel)
        y: Math.max(72, Math.min(indicator.height - 96, indicator.touchY - height / 2))
        color: indicator.triggered ? ThemePriliv.accent : ThemePriliv.glassCardHigh
        border.width: 1
        border.color: indicator.triggered ? "#E0D6FF" : ThemePriliv.rimColor
        opacity: Math.min(1.0, indicator.progress * 2.2)
        scale: indicator.triggered ? 1.06 : (0.85 + 0.15 * indicator.progress)

        Behavior on color {
            enabled: !ThemePriliv.reducedMotion
            ColorAnimation { duration: 120 }
        }
        Behavior on scale {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
        }

        Text {
            anchors.centerIn: parent
            text: indicator.side < 0 ? "arrow_forward" : "arrow_back"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 24
            font.variableAxes: ({ "wght": 500 })
            color: indicator.triggered ? ThemePriliv.accentText : ThemePriliv.textPrimary
        }
    }
}
