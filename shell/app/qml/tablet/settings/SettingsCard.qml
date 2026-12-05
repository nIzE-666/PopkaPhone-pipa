// Карточка раздела в новых Настройках «Прилив».
import QtQuick
import Popka.Ui

Item {
    id: card
    property string title: ""
    property string subtitle: ""
    property string icon: ""
    property color iconColor: ThemePriliv.accent
    property string badge: ""
    property color badgeColor: ThemePriliv.statusActive
    default property alias content: bodyCol.data

    implicitWidth: 640
    implicitHeight: innerCol.implicitHeight + 40

    PrilivSurface {
        anchors.fill: parent
        radius: ThemePriliv.radiusCard
        fillColor: ThemePriliv.glassCard
        borderColor: ThemePriliv.rimColor
    }

    Column {
        id: innerCol
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 22
        anchors.rightMargin: 22
        anchors.topMargin: 20
        spacing: 16

        Row {
            visible: card.title !== ""
            width: parent.width
            spacing: 12

            Rectangle {
                visible: card.icon !== ""
                width: 38
                height: 38
                radius: 12
                anchors.verticalCenter: parent.verticalCenter
                color: ThemePriliv.withAlpha(card.iconColor, 0.16)
                border.width: 1
                border.color: ThemePriliv.withAlpha(card.iconColor, 0.42)
                Text {
                    anchors.centerIn: parent
                    text: card.icon
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 21
                    font.variableAxes: ({ "FILL": 1, "wght": 400 })
                    color: card.iconColor
                }
            }

            Column {
                width: parent.width - (card.icon !== "" ? 50 : 0) - (badgeBox.visible ? badgeBox.width + 12 : 0)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: card.title
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: 18
                    font.weight: Font.Bold
                    color: ThemePriliv.textPrimary
                }

                Text {
                    visible: card.subtitle !== ""
                    width: parent.width
                    elide: Text.ElideRight
                    text: card.subtitle
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 13
                    color: ThemePriliv.textSecondary
                }
            }

            Rectangle {
                id: badgeBox
                visible: card.badge !== ""
                anchors.verticalCenter: parent.verticalCenter
                height: 28
                width: badgeLbl.implicitWidth + 20
                radius: 14
                color: ThemePriliv.withAlpha(card.badgeColor, 0.16)
                border.width: 1
                border.color: ThemePriliv.withAlpha(card.badgeColor, 0.45)
                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: card.badge
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: card.badgeColor
                }
            }
        }

        Column {
            id: bodyCol
            width: parent.width
            spacing: 12
        }
    }
}
