// Строка уведомления в шторке «Прилив» с высоким контрастом, временем и кнопкой закрытия (>= 48 dp).
import QtQuick

Item {
    id: row
    property var notification: ({})
    signal dismissed(int id)
    signal activated()

    implicitWidth: 384
    implicitHeight: Math.max(76, bodyCol.implicitHeight + 28)

    readonly property int urgency: notification.urgency !== undefined ? notification.urgency : 1

        Rectangle {
            anchors.fill: parent
            radius: 20
            color: rowTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
            border.width: 1
            border.color: row.urgency >= 2 ? ThemePriliv.statusDanger : ThemePriliv.rimColor
            MouseArea {
                id: rowTap
                anchors.left: parent.left
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.rightMargin: ThemePriliv.tapMin + 6
                onClicked: row.activated()
            }
        }

    // Цветовая метка важности слева
    Rectangle {
        x: 12
        y: 16
        width: 4
        height: parent.height - 32
        radius: 2
        color: row.urgency >= 2 ? ThemePriliv.statusDanger
             : row.urgency === 0 ? ThemePriliv.textMuted
             : ThemePriliv.accent
    }

    Column {
        id: bodyCol
        anchors.left: parent.left
        anchors.leftMargin: 26
        anchors.right: closeBtn.left
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3

        Row {
            width: parent.width
            spacing: 8
            Text {
                text: row.notification.app || "Система"
                font.family: ThemePriliv.fontBody
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: ThemePriliv.focus
            }
            Text {
                text: row.notification.timeText || ""
                font.family: ThemePriliv.fontBody
                font.pixelSize: 12
                color: ThemePriliv.textMuted
            }
        }

        Text {
            width: parent.width
            visible: text !== ""
            text: row.notification.title || ""
            elide: Text.ElideRight
            font.family: ThemePriliv.fontBody
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: ThemePriliv.textPrimary
        }

        Text {
            width: parent.width
            visible: text !== ""
            text: row.notification.body || ""
            wrapMode: Text.WordWrap
            maximumLineCount: 3
            elide: Text.ElideRight
            font.family: ThemePriliv.fontBody
            font.pixelSize: 14
            color: ThemePriliv.textSecondary
        }
    }

    Item {
        id: closeBtn
        anchors.right: parent.right
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        width: ThemePriliv.tapMin
        height: ThemePriliv.tapMin

        Rectangle {
            anchors.centerIn: parent
            width: 34
            height: 34
            radius: 17
            color: closeTap.pressed ? ThemePriliv.surfacePressed : "transparent"
        }

        Text {
            anchors.centerIn: parent
            text: "close"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 19
            color: ThemePriliv.textSecondary
        }

        MouseArea {
            id: closeTap
            anchors.fill: parent
            preventStealing: true
            onClicked: row.dismissed(row.notification.id || 0)
        }
    }
}
