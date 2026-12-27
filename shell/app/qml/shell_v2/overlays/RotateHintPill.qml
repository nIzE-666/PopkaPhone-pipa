// Solaris Monolith RotateHintPill (shell_v2/overlays z:40/9):
// Contextual 4-second orientation suggestion button driven by naomiRotation.suggestVisible / suggestedRotation.
// Zero idle animations, zero ../desktop imports.
import QtQuick
import Popka.Design

Rectangle {
    id: pill
    objectName: "rotateHintPill"

    readonly property bool suggested: typeof naomiRotation !== "undefined" && naomiRotation !== null
                                      && !!naomiRotation.suggestVisible
                                      && naomiRotation.suggestedRotation >= 0

    signal rotateApplied(int degrees)

    visible: suggested
    width: Tokens.tapPrimary
    height: Tokens.tapPrimary
    radius: Math.round(Tokens.tapPrimary / 2)
    color: rotTap.pressed ? Tokens.accent : Tokens.surface1
    border.width: 2
    border.color: Tokens.accent

    Text {
        anchors.centerIn: parent
        text: "screen_rotation"
        font.family: Tokens.fontIcons
        font.pixelSize: 24
        color: rotTap.pressed ? Tokens.accentText : Tokens.accent
    }

    TapHandler {
        id: rotTap
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(12)
            if (typeof naomiRotation !== "undefined" && naomiRotation && naomiRotation.suggestedRotation >= 0) {
                const deg = naomiRotation.suggestedRotation
                if (typeof naomiDisplay !== "undefined" && naomiDisplay) {
                    if (typeof naomiDisplay.chooseOrientation === "function")
                        naomiDisplay.chooseOrientation(deg)
                    else
                        naomiDisplay.sceneRotation = deg
                }
                naomiRotation.dismissSuggestion()
                pill.rotateApplied(deg)
            }
        }
    }
}
