// Шаговый регулятор «− значение +» в стиле «Прилив» (>= 44 dp).
import QtQuick
import Popka.Ui

Item {
    id: st
    property int value: 0
    property int from: 0
    property int to: 100
    property int step: 5
    property string unit: ""
    property bool disabled: false
    signal moved(int value)

    implicitWidth: 186
    implicitHeight: ThemePriliv.tapMin
    opacity: disabled ? 0.45 : 1.0

    function nudge(dir) {
        const next = Math.max(from, Math.min(to, value + dir * step))
        if (next !== value) {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(8)
            moved(next)
        }
    }

    Rectangle {
        anchors.fill: parent
        radius: 16
        color: ThemePriliv.surfaceRaised
        border.width: 1
        border.color: ThemePriliv.rimColor
    }

    Rectangle {
        id: minusBtn
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 48
        radius: 16
        color: minusArea.pressed ? ThemePriliv.surfacePressed : "transparent"
        Text {
            anchors.centerIn: parent
            text: "remove"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 20
            color: st.value > st.from ? ThemePriliv.textPrimary : ThemePriliv.textMuted
        }
        MouseArea {
            id: minusArea
            anchors.fill: parent
            enabled: !st.disabled && st.value > st.from
            preventStealing: true
            onClicked: st.nudge(-1)
        }
    }

    Text {
        anchors.left: minusBtn.right
        anchors.right: plusBtn.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
        text: st.unit ? (st.value + " " + st.unit) : String(st.value)
        font.family: ThemePriliv.fontBody
        font.pixelSize: 14
        font.weight: Font.Bold
        color: ThemePriliv.accent
    }

    Rectangle {
        id: plusBtn
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 48
        radius: 16
        color: plusArea.pressed ? ThemePriliv.surfacePressed : "transparent"
        Text {
            anchors.centerIn: parent
            text: "add"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 20
            color: st.value < st.to ? ThemePriliv.textPrimary : ThemePriliv.textMuted
        }
        MouseArea {
            id: plusArea
            anchors.fill: parent
            enabled: !st.disabled && st.value < st.to
            preventStealing: true
            onClicked: st.nudge(1)
        }
    }
}
