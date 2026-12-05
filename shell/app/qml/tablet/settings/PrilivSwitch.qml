// Тактильный переключатель «Прилив» (56×32 dp, лавандовый акцент и мягкая анимация).
import QtQuick
import Popka.Ui

Item {
    id: sw
    property bool checked: false
    property bool disabled: false
    signal toggled(bool value)

    implicitWidth: 58
    implicitHeight: ThemePriliv.tapMin
    opacity: disabled ? 0.45 : 1.0

    Rectangle {
        id: track
        anchors.centerIn: parent
        width: 56
        height: 32
        radius: 16
        color: sw.checked
               ? (area.pressed ? "#C8BBFF" : ThemePriliv.accent)
               : (area.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised)
        border.width: 1
        border.color: sw.checked ? ThemePriliv.accent : (area.pressed ? ThemePriliv.focus : ThemePriliv.rimColor)
        scale: area.pressed ? 0.95 : 1.0
        Behavior on scale {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 90; easing.type: Easing.OutCubic }
        }
        Behavior on color {
            enabled: !ThemePriliv.reducedMotion
            ColorAnimation { duration: 150 }
        }

        Rectangle {
            width: area.pressed ? 28 : 24
            height: 24
            radius: 12
            y: 4
            x: sw.checked ? (track.width - width - 4) : 4
            color: sw.checked ? ThemePriliv.accentText : ThemePriliv.textPrimary
            Behavior on x {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 160; easing.type: Easing.OutCubic }
            }
            Behavior on width {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 90 }
            }
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: !sw.disabled
        onClicked: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            sw.toggled(!sw.checked)
        }
    }
}
