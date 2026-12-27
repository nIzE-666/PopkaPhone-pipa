// Solaris Monolith AppIcon (Popka.Design 1.0):
// Pure batched Rectangle + 1 px rim + centered 68% Image + Material Symbols fallback.
// Zero shaders and zero MonolithSurface so GridView/ListView scrolling stays locked at 144 Hz.
import QtQuick

Item {
    id: tile
    property string title: ""
    property string icon: "apps"
    property string imageSource: ""
    property color tint: Tokens.accent
    property real openState: 0        // 0 = closed, 0.5 = background, 1.0 = active
    property bool activeApp: false
    property bool pinned: false
    property bool showLabel: true
    property int iconBoxSize: 56

    signal activated()
    signal longPressed()

    implicitWidth: showLabel ? Math.max(iconBoxSize + 36, 92) : iconBoxSize + 12
    implicitHeight: showLabel ? iconBoxSize + 34 : iconBoxSize + 14

    Column {
        anchors.centerIn: parent
        spacing: tile.showLabel ? 6 : 4

        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: tile.iconBoxSize
            height: tile.iconBoxSize
            scale: tap.pressed ? 0.92 : 1.0

            Rectangle {
                anchors.fill: parent
                radius: Math.round(tile.iconBoxSize * 0.28)
                color: tile.activeApp ? Tokens.accentSoft
                     : tap.pressed ? Tokens.surface3
                     : Tokens.surface2
                border.width: 1
                border.color: tile.activeApp ? Tokens.accent : Tokens.rim
            }

            Image {
                id: img
                anchors.centerIn: parent
                width: Math.round(tile.iconBoxSize * 0.68)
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
                text: tile.icon || "apps"
                font.family: Tokens.fontIcons
                font.pixelSize: Math.round(tile.iconBoxSize * 0.48)
                font.variableAxes: ({ "FILL": 1, "wght": 400 })
                color: tile.activeApp ? Tokens.accent : tile.tint
            }

            // Running indicator bar at bottom center of icon box
            Rectangle {
                visible: tile.openState > 0
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 4
                width: tile.openState >= 1 ? 16 : 8
                height: 3
                radius: 1.5
                color: tile.openState >= 1 ? Tokens.accent : Tokens.cool
            }

            // Pin indicator dot at top-right
            Rectangle {
                visible: tile.pinned
                anchors.top: parent.top
                anchors.topMargin: 5
                anchors.right: parent.right
                anchors.rightMargin: 5
                width: 6
                height: 6
                radius: 3
                color: Tokens.accent
            }
        }

        Text {
            visible: tile.showLabel
            anchors.horizontalCenter: parent.horizontalCenter
            width: tile.implicitWidth - 6
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: tile.title
            font.family: Tokens.fontBody
            font.pixelSize: 12
            font.weight: Font.Medium
            color: Tokens.textPrimary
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
