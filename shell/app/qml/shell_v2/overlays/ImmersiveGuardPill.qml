// Solaris Monolith ImmersiveGuardPill (shell_v2/overlays z:40/9):
// Transient 2-second guard banner shown on first edge/corner swipe in immersiveMode.
// Driven directly by naomiGesture.immersiveHintVisible / immersiveHintEdge.
import QtQuick
import Popka.Design

Rectangle {
    id: pill
    objectName: "immersiveGuardPill"

    readonly property bool active: typeof naomiGesture !== "undefined" && naomiGesture !== null
                                   && !!naomiGesture.immersiveHintVisible
    readonly property string edgeName: (typeof naomiGesture !== "undefined" && naomiGesture !== null)
                                       ? String(naomiGesture.immersiveHintEdge || "") : ""

    visible: active
    height: 44
    width: Math.min(parent ? (parent.width - 36) : 520, guardRow.implicitWidth + 32)
    radius: 22
    color: Tokens.surface1
    border.width: 1
    border.color: Tokens.accent

    Row {
        id: guardRow
        anchors.centerIn: parent
        spacing: 8

        Text {
            text: "swipe_up"
            font.family: Tokens.fontIcons
            font.pixelSize: 18
            color: Tokens.accent
            anchors.verticalCenter: parent.verticalCenter
        }

        Text {
            objectName: "immersiveGuardText"
            text: (pill.edgeName === "top-left" || pill.edgeName === "bottom-left")
                  ? "Смахните ещё раз для открытия панели уведомлений"
                  : (pill.edgeName === "top-right" || pill.edgeName === "bottom-right")
                    ? "Смахните ещё раз для открытия панели управления"
                    : "Смахните ещё раз, чтобы выйти из полноэкранного режима"
            font.family: Tokens.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Tokens.textPrimary
            anchors.verticalCenter: parent.verticalCenter
        }
    }
}
