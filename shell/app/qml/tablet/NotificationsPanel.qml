// Шторка уведомлений «Прилив» (слева сверху под строкой состояния; в портрете по центру).
// Показывает ленту системных и Linux-уведомлений (org.freedesktop.Notifications),
// переключатель «Не беспокоить» и очистку.
import QtQuick
import QtQuick.Layouts
import Popka.Ui

Item {
    id: panel
    property bool open: false
    property real reveal: 0        // 0..1 driven by SpringValue in TabletShell
    property bool portrait: false
    property real maxHeight: 680

    signal closeRequested()
    signal notificationActivated(var notification)

    onOpenChanged: {
        if (open && naomiTabletBridge)
            naomiTabletBridge.markAllRead()
    }

    width: portrait ? Math.min(520, parent ? parent.width - 32 : 520) : 420
    height: Math.min(maxHeight, Math.max(220, headerRow.height + listCol.implicitHeight + 56))
    visible: reveal > 0.01
    opacity: Math.max(0, Math.min(1, reveal))
    transform: Translate { y: (1 - panel.reveal) * -24 }

    readonly property var items: naomiTabletBridge ? naomiTabletBridge.notifications : []
    readonly property bool dnd: naomiTabletBridge ? naomiTabletBridge.dnd : false

    MouseArea { anchors.fill: parent }

    PrilivSurface {
        anchors.fill: parent
        radius: ThemePriliv.radiusCard
        fillColor: ThemePriliv.glassPanel
        elevated: true
    }

    // Шапка
    RowLayout {
        id: headerRow
        x: 20; y: 18
        width: parent.width - 40
        height: 44
        spacing: 8

        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignVCenter
            elide: Text.ElideRight
            text: "Уведомления"
            font.family: ThemePriliv.fontDisplay
            font.pixelSize: 20
            font.weight: Font.Bold
            color: ThemePriliv.textPrimary
        }

        // Переключатель «Не беспокоить»
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredHeight: ThemePriliv.tapMin
            Layout.preferredWidth: dndRow.implicitWidth + 24
            radius: 14
            scale: dndTap.pressed ? 0.96 : 1.0
            color: dndTap.pressed ? ThemePriliv.surfacePressed
                 : panel.dnd ? ThemePriliv.statusWarnSoft : ThemePriliv.surfaceRaised
            border.width: 1
            border.color: panel.dnd ? ThemePriliv.statusWarn : ThemePriliv.rimColor

            Row {
                id: dndRow
                anchors.centerIn: parent
                spacing: 5
                Text {
                    text: panel.dnd ? "notifications_off" : "do_not_disturb_on"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 18
                    color: panel.dnd ? ThemePriliv.statusWarn : ThemePriliv.textSecondary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "Тихо"
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                    color: panel.dnd ? ThemePriliv.statusWarn : ThemePriliv.textPrimary
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            TapHandler {
                id: dndTap
                onTapped: if (naomiTabletBridge) naomiTabletBridge.dnd = !naomiTabletBridge.dnd
            }
        }

        // Очистить всё
        Rectangle {
            visible: panel.items.length > 0
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredWidth: ThemePriliv.tapMin
            Layout.preferredHeight: ThemePriliv.tapMin
            radius: 14
            scale: clearTap.pressed ? 0.96 : 1.0
            color: clearTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
            border.width: 1
            border.color: ThemePriliv.rimColor
            Text {
                anchors.centerIn: parent
                text: "delete_sweep"
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 20
                color: ThemePriliv.textPrimary
            }
            TapHandler {
                id: clearTap
                onTapped: if (naomiTabletBridge) naomiTabletBridge.clearNotifications()
            }
        }
    }

    Flickable {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: headerRow.bottom
        anchors.bottom: parent.bottom
        anchors.leftMargin: 18
        anchors.rightMargin: 18
        anchors.topMargin: 14
        anchors.bottomMargin: 18
        contentWidth: width
        contentHeight: listCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: ThemePriliv.flickDecel
        maximumFlickVelocity: ThemePriliv.flickMaxVelocity
        pixelAligned: true
        clip: true

        Column {
            id: listCol
            width: parent.width
            spacing: 10

            // Пустое состояние
            Item {
                visible: panel.items.length === 0
                width: parent.width
                height: 112
                Column {
                    anchors.centerIn: parent
                    spacing: 8
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: panel.dnd ? "notifications_off" : "notifications_none"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 32
                        color: ThemePriliv.textMuted
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: panel.dnd ? "Режим «Не беспокоить» включён" : "Новых уведомлений нет"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        color: ThemePriliv.textSecondary
                    }
                }
            }

            Repeater {
                model: panel.items
                delegate: NotificationRow {
                    required property var modelData
                    width: listCol.width
                    notification: modelData
                    onDismissed: (id) => {
                        if (naomiTabletBridge)
                            naomiTabletBridge.dismissNotification(id)
                    }
                    onActivated: (id) => {
                        if (naomiTabletBridge)
                            naomiTabletBridge.dismissNotification(id)
                        panel.notificationActivated(modelData)
                    }
                }
            }
        }
    }
}
