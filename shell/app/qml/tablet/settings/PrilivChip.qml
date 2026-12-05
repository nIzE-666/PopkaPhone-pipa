// Кнопка-пилюля выбора «Прилив» (>= 44 dp): обычная, активная (лавандовая), акцентная или опасная.
import QtQuick
import Popka.Ui

Item {
    id: chip
    property string text: ""
    property string icon: ""
    property bool active: false
    property bool danger: false
    property bool disabled: false
    property bool fillWidth: false
    signal clicked()

    implicitWidth: Math.max(92, row.implicitWidth + 32)
    implicitHeight: ThemePriliv.tapMin
    opacity: disabled ? 0.48 : 1.0

    Rectangle {
        anchors.fill: parent
        radius: 16
        color: chip.danger
               ? (area.pressed ? ThemePriliv.withAlpha(ThemePriliv.statusDanger, 0.34) : ThemePriliv.statusDangerSoft)
               : chip.active
                 ? (area.pressed ? "#C8BBFF" : ThemePriliv.accent)
                 : (area.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised)
        border.width: 1
        border.color: chip.danger ? ThemePriliv.statusDanger
                    : chip.active ? "#D4CAFF"
                    : ThemePriliv.rimColor
        scale: area.pressed ? 0.97 : 1.0
        Behavior on scale {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 100; easing.type: Easing.OutCubic }
        }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        Text {
            visible: chip.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: chip.icon
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 19
            font.variableAxes: ({ "FILL": chip.active ? 1 : 0, "wght": 400 })
            color: chip.danger ? ThemePriliv.statusDanger
                 : chip.active ? ThemePriliv.accentText : ThemePriliv.focus
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: chip.text
            font.family: ThemePriliv.fontBody
            font.pixelSize: 14
            font.weight: Font.DemiBold
            color: chip.danger ? ThemePriliv.statusDanger
                 : chip.active ? ThemePriliv.accentText : ThemePriliv.textPrimary
        }
    }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: !chip.disabled
        preventStealing: true
        onClicked: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            chip.clicked()
        }
    }
}
