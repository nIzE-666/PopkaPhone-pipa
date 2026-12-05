// Плитка иконки приложения для дока и каталога «Прилив».
// Поддерживает файловые иконки (.desktop / Waydroid), значки Material Symbols,
// дугу запущенного окна и выделенную подложку активного приложения.
import QtQuick

Item {
    id: tile
    property string title: ""
    property string icon: "apps"           // Material Symbol name
    property string imageSource: ""        // file://... icon from .desktop / Waydroid
    property color tint: ThemePriliv.accent
    property real openState: 0             // 0 = closed, 0.5 = background/minimized, 1.0 = active/visible
    property bool activeApp: false
    property bool showLabel: false
    property int iconBoxSize: 56
    signal activated()
    signal longPressed()

    implicitWidth: showLabel ? Math.max(iconBoxSize + 36, 92) : iconBoxSize + 12
    implicitHeight: showLabel ? iconBoxSize + 34 : iconBoxSize + 14

    Column {
        anchors.centerIn: parent
        spacing: tile.showLabel ? 6 : 4

        Item {
            id: boxWrap
            anchors.horizontalCenter: parent.horizontalCenter
            width: tile.iconBoxSize
            height: tile.iconBoxSize
            scale: tap.pressed ? 0.91 : 1.0
            Behavior on scale {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
            }

            Rectangle {
                anchors.fill: parent
                radius: Math.round(tile.iconBoxSize * 0.30)
                color: tile.activeApp ? ThemePriliv.withAlpha(tile.tint, 0.32)
                     : tap.pressed ? ThemePriliv.surfacePressed
                     : ThemePriliv.withAlpha(tile.tint, 0.16)
                border.width: 1
                border.color: tile.activeApp ? ThemePriliv.accent
                            : ThemePriliv.withAlpha(tile.tint, 0.38)
            }

            Image {
                id: img
                anchors.centerIn: parent
                width: Math.round(tile.iconBoxSize * 0.64)
                height: width
                visible: tile.imageSource !== "" && status === Image.Ready
                source: tile.imageSource
                sourceSize: Qt.size(width * 2, height * 2)
                smooth: true
                asynchronous: true
            }

            Text {
                anchors.centerIn: parent
                visible: !img.visible
                text: tile.icon
                font.family: ThemePriliv.fontIcons
                font.pixelSize: Math.round(tile.iconBoxSize * 0.50)
                font.variableAxes: ({ "FILL": 1, "wght": 400 })
                color: tile.activeApp ? ThemePriliv.textPrimary : tile.tint
            }

            // Точка запущенного приложения в каталоге (showLabel: true)
            Rectangle {
                visible: tile.showLabel && tile.openState > 0
                anchors.top: parent.top; anchors.topMargin: 5
                anchors.right: parent.right; anchors.rightMargin: 5
                width: 8; height: 8; radius: 4
                color: tile.openState >= 1 ? ThemePriliv.accent : ThemePriliv.focus
                border.width: 1.5
                border.color: ThemePriliv.bgNight
            }
        }

        // Тонкая дуга/капсула под запущенным приложением (в доке)
        Rectangle {
            visible: !tile.showLabel
            anchors.horizontalCenter: parent.horizontalCenter
            width: tile.activeApp ? 24 : tile.openState > 0 ? 14 : 0
            height: 3.5
            radius: 2
            color: tile.activeApp ? ThemePriliv.accent : ThemePriliv.focus
            opacity: tile.openState > 0 ? (tile.openState >= 1 ? 1.0 : 0.6) : 0.0
            Behavior on width {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 150; easing.type: Easing.OutCubic }
            }
        }

        // Подпись (в каталоге приложений)
        Text {
            visible: tile.showLabel
            anchors.horizontalCenter: parent.horizontalCenter
            width: tile.implicitWidth - 6
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.title
            font.family: ThemePriliv.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: ThemePriliv.textPrimary
        }
    }

    TapHandler {
        id: tap
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            tile.activated()
        }
        onLongPressed: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(16)
            tile.longPressed()
        }
    }
}
