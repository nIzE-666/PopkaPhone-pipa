// Solaris Monolith SplitDivider (shell_v2/stage):
// Draggable Split View handle with 35/50/65 magnetic snap points, portrait vertical orientation,
// swap button, and Save Split Pair popover. Zero MonolithSurface/ShaderEffect in Repeater delegates.
import QtQuick
import Popka.Design

Item {
    id: divider
    property bool portrait: false
    property real currentRatio: 0.5
    property Item stageRef: null
    property bool popoverOpen: false
    readonly property bool dragging: dividerDrag.active

    signal dragStarted()
    signal dragRatioChanged(real rawRatio)
    signal dragFinished(real rawRatio)
    signal ratioSelected(real ratio)
    signal swapRequested()
    signal savePairRequested()

    property real _rawRatio: 0.5

    // Visual 12 dp track centered inside the 36 dp hit band
    Rectangle {
        anchors.centerIn: parent
        width: divider.portrait ? parent.width : 12
        height: divider.portrait ? 12 : parent.height
        color: divider.dragging || divider.popoverOpen ? Tokens.surface2 : Tokens.bg

        Rectangle {
            anchors.centerIn: parent
            width: divider.portrait ? 56 : 4
            height: divider.portrait ? 4 : 56
            radius: 2
            color: divider.dragging || divider.popoverOpen ? Tokens.accent : Tokens.textMuted
        }
    }

    DragHandler {
        id: dividerDrag
        target: null
        xAxis.enabled: !divider.portrait
        yAxis.enabled: divider.portrait
        onActiveChanged: {
            if (active) {
                divider.popoverOpen = false
                divider._rawRatio = divider.currentRatio
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(8)
                divider.dragStarted()
            } else {
                divider.dragFinished(divider._rawRatio)
            }
        }
        onCentroidChanged: {
            if (!active || !divider.stageRef)
                return
            const p = divider.mapToItem(divider.stageRef, centroid.position.x, centroid.position.y)
            const total = divider.portrait ? divider.stageRef.height : divider.stageRef.width
            if (total > 100) {
                const r = Math.max(0.10, Math.min(0.90, (divider.portrait ? p.y : p.x) / total))
                divider._rawRatio = r
                divider.dragRatioChanged(r)
            }
        }
    }

    TapHandler {
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(8)
            divider.popoverOpen = !divider.popoverOpen
        }
        onDoubleTapped: {
            divider.popoverOpen = false
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(12)
            divider.swapRequested()
        }
    }

    // Compact action popover (35:65 / 50:50 / 65:35 / Swap / Save Pair)
    Rectangle {
        visible: divider.popoverOpen
        z: 30
        width: popRow.implicitWidth + 20
        height: 52
        radius: Tokens.rMd
        color: Tokens.surface1
        border.width: 1
        border.color: Tokens.accentBorder
        anchors.centerIn: parent

        Row {
            id: popRow
            anchors.centerIn: parent
            spacing: 6

            Repeater {
                model: [
                    { label: "35:65", ratio: 0.35 },
                    { label: "50:50", ratio: 0.50 },
                    { label: "65:35", ratio: 0.65 }
                ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool sel: Math.abs(divider.currentRatio - modelData.ratio) < 0.04
                    height: 36
                    width: 54
                    radius: Tokens.rSm
                    color: sel ? Tokens.accent : (rTap.pressed ? Tokens.surface3 : Tokens.surface2)
                    border.width: 1
                    border.color: sel ? Tokens.accent : Tokens.rim

                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        font.family: Tokens.fontMono
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: sel ? Tokens.accentText : Tokens.textPrimary
                    }
                    TapHandler {
                        id: rTap
                        onTapped: {
                            divider.popoverOpen = false
                            divider.ratioSelected(modelData.ratio)
                        }
                    }
                }
            }

            Rectangle {
                height: 36
                width: 36
                radius: Tokens.rSm
                color: swapTap.pressed ? Tokens.surface3 : Tokens.surface2
                border.width: 1
                border.color: Tokens.rim
                Text {
                    anchors.centerIn: parent
                    text: divider.portrait ? "swap_vert" : "swap_horiz"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 18
                    color: Tokens.textPrimary
                }
                TapHandler {
                    id: swapTap
                    onTapped: {
                        divider.popoverOpen = false
                        divider.swapRequested()
                    }
                }
            }

            Rectangle {
                height: 36
                width: saveRow.implicitWidth + 16
                radius: Tokens.rSm
                color: saveTap.pressed ? Tokens.accent : Tokens.accentSoft
                border.width: 1
                border.color: Tokens.accentBorder
                Row {
                    id: saveRow
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: "bookmark_add"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 16
                        color: saveTap.pressed ? Tokens.accentText : Tokens.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "Пара"
                        font.family: Tokens.fontBody
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: saveTap.pressed ? Tokens.accentText : Tokens.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                TapHandler {
                    id: saveTap
                    onTapped: {
                        divider.popoverOpen = false
                        divider.savePairRequested()
                    }
                }
            }
        }
    }
}
