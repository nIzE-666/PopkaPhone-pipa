// Solaris Monolith BottomGestureBar (shell_v2/chrome z:30):
// Occupies strictly the central band x in (48 .. W - 48), height 36 dp so bottom corner panel zones
// (48x48 dp) remain completely unobstructed. On HomeCanvas, tap or swipe-up opens AppSpaceSheet.
import QtQuick
import Popka.Design

Item {
    id: bar
    property bool hasActiveWindow: false
    property bool immersive: false
    property bool hidden: false

    signal openAppSpaceRequested()

    x: 48
    width: Math.max(120, (parent ? parent.width : 1440) - 96)
    height: Tokens.bottomBarHeight
    visible: !hidden && !immersive

    // HomeCanvas minimalist thumb pill ("Приложения")
    Rectangle {
        id: homePill
        visible: !bar.hasActiveWindow
        anchors.centerIn: parent
        height: 30
        width: pillRow.implicitWidth + 26
        radius: 15
        scale: pillTap.pressed ? 0.96 : 1.0
        color: pillTap.pressed ? Tokens.surface3 : Tokens.surface1
        border.width: 1
        border.color: pillTap.pressed ? Tokens.accent : Tokens.rim

        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 8

            Rectangle {
                width: 14
                height: 2.5
                radius: 1.25
                color: Tokens.accent
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: "Приложения"
                font.family: Tokens.fontBody
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        TapHandler {
            id: pillTap
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(8)
                bar.openAppSpaceRequested()
            }
        }
    }

    // Minimal home indicator bar over active apps
    Rectangle {
        visible: bar.hasActiveWindow
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 6
        width: 116
        height: 4
        radius: 2
        color: Tokens.withAlpha(Tokens.textPrimary, 0.42)
    }

    // Swipe-up anywhere along central bottom bar on HomeCanvas opens AppSpaceSheet
    DragHandler {
        enabled: !bar.hasActiveWindow
        target: null
        xAxis.enabled: false
        dragThreshold: 8
        property real startY: 0
        property bool fired: false
        onActiveChanged: {
            if (active) {
                startY = centroid.position.y
                fired = false
            }
        }
        onCentroidChanged: {
            if (active && !fired && (startY - centroid.position.y) >= 24) {
                fired = true
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(10)
                bar.openAppSpaceRequested()
            }
        }
    }
}
