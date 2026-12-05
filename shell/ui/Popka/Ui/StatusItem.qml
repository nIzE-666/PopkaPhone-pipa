// Элемент строки состояния «Прилив» (сенсорная цель >= 48 dp, значок + подпись + бейдж).
import QtQuick

Item {
    id: item
    property string icon: ""
    property string label: ""
    property int badgeCount: 0
    property bool active: false
    property bool highlighted: false
    property color iconColor: active ? ThemePriliv.focus : ThemePriliv.textPrimary
    signal clicked()

    implicitWidth: Math.max(ThemePriliv.tapMin, contentRow.implicitWidth + 20)
    implicitHeight: ThemePriliv.tapMin

    Rectangle {
        anchors.fill: parent
        anchors.topMargin: 4
        anchors.bottomMargin: 4
        radius: ThemePriliv.radiusPill
        color: tap.pressed ? ThemePriliv.surfacePressed
             : item.highlighted ? ThemePriliv.accentSoft
             : "transparent"
        border.width: item.highlighted ? 1 : 0
        border.color: ThemePriliv.accentBorder
    }

    Row {
        id: contentRow
        anchors.centerIn: parent
        spacing: 6

        Item {
            visible: item.icon !== ""
            width: 22
            height: 22
            anchors.verticalCenter: parent.verticalCenter

            Text {
                anchors.centerIn: parent
                text: item.icon
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 20
                font.variableAxes: ({ "FILL": item.active ? 1 : 0, "wght": 380 })
                color: item.iconColor
            }

            Rectangle {
                visible: item.badgeCount > 0
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: -4
                anchors.rightMargin: -6
                width: Math.max(16, badgeText.implicitWidth + 6)
                height: 16
                radius: 8
                color: ThemePriliv.accent

                Text {
                    id: badgeText
                    anchors.centerIn: parent
                    text: item.badgeCount > 9 ? "9+" : String(item.badgeCount)
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    color: ThemePriliv.accentText
                }
            }
        }

        Text {
            visible: item.label !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: item.label
            font.family: ThemePriliv.fontBody
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: ThemePriliv.textPrimary
        }
    }

    TapHandler {
        id: tap
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(8)
            item.clicked()
        }
    }
}
