// Solaris Monolith Slider (Popka.Design 1.0):
// Supports horizontal (Settings) and vertical thumb-pillar (RightControlPanel) modes.
// Throttles live D-Bus/backlight emissions to 32 ms during drag and emits committed() on release.
import QtQuick

Item {
    id: slider
    property string icon: "brightness_6"
    property string label: ""
    property real value: 0.5          // 0.0 .. 1.0
    property bool muted: false
    property bool interactive: true
    property bool vertical: false
    property color fillColor: muted ? Tokens.surface3 : Tokens.accent

    signal moved(real newValue)
    signal committed(real finalValue)
    signal iconClicked()

    implicitWidth: vertical ? 64 : 360
    implicitHeight: vertical ? 220 : Tokens.tapPrimary

    property bool dragging: false
    property real liveValue: Math.max(0, Math.min(1, value))
    onValueChanged: if (!dragging) liveValue = Math.max(0, Math.min(1, value))
    readonly property real shown: dragging ? liveValue : Math.max(0, Math.min(1, value))

    property real pendingEmit: -1
    Timer {
        id: throttle
        interval: 32
        onTriggered: {
            if (slider.pendingEmit >= 0) {
                const v = slider.pendingEmit
                slider.pendingEmit = -1
                slider.moved(v)
            }
        }
    }

    function pushValue(v) {
        const clamped = Math.max(0, Math.min(1, v))
        liveValue = clamped
        pendingEmit = clamped
        if (!throttle.running)
            throttle.start()
    }

    function updateFromPoint(mx, my) {
        if (vertical) {
            const topEdge = 6
            const botEdge = Math.max(topEdge + 1, track.height - 6)
            const v = 1.0 - (my - topEdge) / (botEdge - topEdge)
            pushValue(v)
        } else {
            const leftEdge = hIconBtn.width + 8
            const rightEdge = Math.max(leftEdge + 1, track.width - 8)
            const v = (mx - leftEdge) / (rightEdge - leftEdge)
            pushValue(v)
        }
    }

    Rectangle {
        id: track
        anchors.fill: parent
        radius: Tokens.rMd
        color: Tokens.surface2
        border.width: 1
        border.color: slider.dragging ? Tokens.accent : Tokens.rim
        clip: true

        // Horizontal fill (left -> right)
        Rectangle {
            id: hFill
            visible: !slider.vertical
            x: 0
            y: 0
            width: Math.max(height, Math.round(track.width * slider.shown))
            height: track.height
            radius: track.radius
            color: slider.fillColor
            opacity: slider.muted ? 0.42 : 0.92
        }

        // Vertical fill (bottom -> top)
        Rectangle {
            id: vFill
            visible: slider.vertical
            x: 0
            width: track.width
            height: Math.max(0, Math.round(track.height * slider.shown))
            y: track.height - height
            color: slider.fillColor
            opacity: slider.muted ? 0.42 : 0.90
        }

        // ---------- Horizontal layout ----------
        Item {
            id: hIconBtn
            visible: !slider.vertical
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 48
            height: 48
            z: 2

            Text {
                anchors.centerIn: parent
                text: slider.icon
                font.family: Tokens.fontIcons
                font.pixelSize: 21
                font.variableAxes: ({ "FILL": 1, "wght": 400 })
                color: slider.muted ? Tokens.textPrimary : Tokens.accentText
            }

            MouseArea {
                anchors.fill: parent
                enabled: slider.interactive && !slider.vertical
                onClicked: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    slider.iconClicked()
                }
            }
        }

        Text {
            visible: !slider.vertical && slider.label !== ""
            anchors.left: hIconBtn.right
            anchors.leftMargin: 12
            anchors.right: hPctText.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: slider.label
            font.family: Tokens.fontBody
            font.pixelSize: 14
            font.weight: Font.Medium
            color: !slider.muted && hFill.width > (x + Math.min(width, implicitWidth) * 0.45)
                   ? Tokens.accentText : Tokens.textPrimary
            z: 2
        }

        Text {
            id: hPctText
            visible: !slider.vertical
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(slider.shown * 100) + "%"
            font.family: Tokens.fontMono
            font.pixelSize: 14
            font.weight: Font.Bold
            color: !slider.muted && hFill.width > (x + width * 0.35)
                   ? Tokens.accentText : Tokens.textPrimary
            z: 2
        }

        // ---------- Vertical layout (thumb pillar) ----------
        Text {
            visible: slider.vertical
            anchors.top: parent.top
            anchors.topMargin: 10
            anchors.horizontalCenter: parent.horizontalCenter
            text: Math.round(slider.shown * 100) + "%"
            font.family: Tokens.fontMono
            font.pixelSize: 11
            font.weight: Font.Bold
            color: !slider.muted && vFill.y < 24 ? Tokens.accentText : Tokens.textSecondary
            z: 2
        }

        Column {
            visible: slider.vertical
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 10
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 2
            z: 2

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: slider.icon
                font.family: Tokens.fontIcons
                font.pixelSize: 20
                font.variableAxes: ({ "FILL": 1, "wght": 400 })
                color: !slider.muted && vFill.height > 32 ? Tokens.accentText : Tokens.textPrimary
            }
            Text {
                visible: slider.label !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                text: slider.label
                font.family: Tokens.fontBody
                font.pixelSize: 10
                font.weight: Font.DemiBold
                color: !slider.muted && vFill.height > 18 ? Tokens.accentText : Tokens.textSecondary
            }
        }

        // Drag area (horizontal starts right of icon button; vertical covers whole pillar, tap bottom toggles icon)
        MouseArea {
            anchors.left: slider.vertical ? parent.left : hIconBtn.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            enabled: slider.interactive
            preventStealing: true
            property real pressX: 0
            property real pressY: 0
            property bool movedEnough: false
            onPressed: (e) => {
                pressX = e.x
                pressY = e.y
                movedEnough = false
                slider.dragging = true
                if (!slider.vertical)
                    slider.updateFromPoint(e.x + hIconBtn.width + 4, e.y)
                else if (e.y < track.height - 44) {
                    movedEnough = true
                    slider.updateFromPoint(e.x, e.y)
                }
            }
            onPositionChanged: (e) => {
                if (!slider.dragging)
                    return
                if (slider.vertical && !movedEnough && Math.abs(e.y - pressY) > 6)
                    movedEnough = true
                if (!slider.vertical)
                    slider.updateFromPoint(e.x + hIconBtn.width + 4, e.y)
                else if (movedEnough)
                    slider.updateFromPoint(e.x, e.y)
            }
            onReleased: (e) => {
                if (!slider.dragging)
                    return
                throttle.stop()
                slider.pendingEmit = -1
                slider.dragging = false
                if (slider.vertical && !movedEnough && e.y >= track.height - 44) {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    slider.iconClicked()
                    return
                }
                slider.committed(slider.liveValue)
            }
            onCanceled: {
                throttle.stop()
                slider.pendingEmit = -1
                slider.dragging = false
            }
        }
    }
}
