// Solaris Monolith Button (Popka.Design 1.0):
// Pure batched Rectangle button with optional Material Symbol icon, checked/accent/danger states.
import QtQuick

Item {
    id: btn
    property string text: ""
    property string icon: ""
    property bool checked: false
    property bool accent: false
    property bool danger: false
    property bool enabled: true
    property int radius: Tokens.rSm

    signal clicked()
    signal longPressed()

    implicitWidth: contentRow.implicitWidth + (text !== "" ? 28 : 20)
    implicitHeight: Tokens.tapMin
    opacity: enabled ? 1.0 : 0.45

    Rectangle {
        anchors.fill: parent
        radius: btn.radius
        scale: tap.pressed && btn.enabled ? 0.96 : 1.0
        color: {
            if (btn.danger)
                return tap.pressed ? Tokens.danger : Tokens.dangerSoft
            if (btn.accent || btn.checked)
                return tap.pressed ? Tokens.withAlpha(Tokens.accent, 0.85) : Tokens.accent
            return tap.pressed ? Tokens.surface3 : Tokens.surface2
        }
        border.width: 1
        border.color: {
            if (btn.danger) return Tokens.danger
            if (btn.accent || btn.checked) return Tokens.accent
            return Tokens.rim
        }

        Row {
            id: contentRow
            anchors.centerIn: parent
            spacing: 7

            Text {
                visible: btn.icon !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.icon
                font.family: Tokens.fontIcons
                font.pixelSize: 19
                font.variableAxes: ({ "FILL": (btn.accent || btn.checked) ? 1 : 0, "wght": 400 })
                color: btn.danger ? (tap.pressed ? Tokens.accentText : Tokens.danger)
                     : (btn.accent || btn.checked) ? Tokens.accentText
                     : Tokens.textPrimary
            }

            Text {
                visible: btn.text !== ""
                anchors.verticalCenter: parent.verticalCenter
                text: btn.text
                font.family: Tokens.fontBody
                font.pixelSize: 14
                font.weight: Font.DemiBold
                color: btn.danger ? (tap.pressed ? Tokens.accentText : Tokens.danger)
                     : (btn.accent || btn.checked) ? Tokens.accentText
                     : Tokens.textPrimary
            }
        }
    }

    TapHandler {
        id: tap
        enabled: btn.enabled
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            btn.clicked()
        }
        onLongPressed: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(16)
            btn.longPressed()
        }
    }
}
