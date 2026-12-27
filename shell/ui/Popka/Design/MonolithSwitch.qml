// Solaris Monolith Switch (Popka.Design 1.0):
// Pure batched Rectangle pill switch with tactile 48 dp touch target.
import QtQuick

Item {
    id: sw
    property bool checked: false
    property bool enabled: true

    signal toggled(bool checked)

    implicitWidth: 52
    implicitHeight: 32
    opacity: enabled ? 1.0 : 0.45

    Rectangle {
        id: track
        anchors.centerIn: parent
        width: 50
        height: 28
        radius: 14
        color: sw.checked ? Tokens.accent : Tokens.surface3
        border.width: 1
        border.color: sw.checked ? Tokens.accent : Tokens.rim

        Rectangle {
            id: thumb
            width: 22
            height: 22
            radius: 11
            y: 3
            x: sw.checked ? (track.width - width - 3) : 3
            color: sw.checked ? Tokens.accentText : Tokens.textPrimary
        }
    }

    TapHandler {
        enabled: sw.enabled
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            const next = !sw.checked
            sw.checked = next
            sw.toggled(next)
        }
    }
}
