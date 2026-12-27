// Solaris Monolith VolumeOsdV2 (shell_v2/overlays z:40/9):
// Top-center floating HUD pill for volume, brightness level, and transient system messages.
// Replaces desktop/DeskVolumeOsd with native Popka.Design + MonolithSurface. Zero idle animations.
import QtQuick
import Popka.Design

Item {
    id: osd
    objectName: "volumeOsdV2"

    property int volume: 0
    property bool muted: false
    property bool shown: false
    property bool message: false
    property string title: ""
    property string value: ""
    property string line: ""
    property string levelTitle: ""
    property int level: 0

    readonly property int displayPercent: levelTitle !== "" ? Math.max(0, Math.min(100, level))
                                                            : Math.max(0, Math.min(100, volume))
    readonly property bool meterMuted: muted && levelTitle === ""
    readonly property string headerTitle: message ? title : (levelTitle !== "" ? levelTitle : "ГРОМКОСТЬ")
    readonly property string headerValue: message ? value
                                        : (levelTitle !== "" ? (displayPercent + "%")
                                           : (muted ? "БЕЗ ЗВУКА" : (displayPercent + "%")))

    function show() {
        message = false
        levelTitle = ""
        present(1500)
    }

    function showLevel(t, percent) {
        message = false
        levelTitle = String(t || "")
        level = Math.max(0, Math.min(100, Math.round(Number(percent || 0))))
        present(1500)
    }

    function showMessage(t, v, l) {
        title = String(t || "")
        value = String(v || "")
        line = String(l || "")
        message = true
        present(2000)
    }

    function present(ms) {
        hideTimer.interval = ms
        hideTimer.restart()
        shown = true
    }

    function hideNow() {
        hideTimer.stop()
        shown = false
    }

    Timer {
        id: hideTimer
        onTriggered: osd.shown = false
    }

    visible: shown
    width: 308
    height: 70

    MonolithSurface {
        anchors.fill: parent
        fillColor: Tokens.surface1
        rimColor: Tokens.rim
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline
    }

    Column {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        spacing: 10

        Item {
            width: parent.width
            height: 20

            Row {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Text {
                    text: osd.message ? "info"
                        : osd.levelTitle !== "" ? "brightness_6"
                        : osd.muted ? "volume_off"
                        : osd.volume > 50 ? "volume_up" : "volume_down"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 17
                    color: osd.meterMuted ? Tokens.textMuted : Tokens.accent
                    anchors.verticalCenter: parent.verticalCenter
                }

                Text {
                    objectName: "osdTitleText"
                    text: osd.headerTitle
                    font.family: Tokens.fontMono
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                    color: Tokens.textSecondary
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Text {
                objectName: "osdValueText"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: osd.headerValue
                font.family: Tokens.fontMono
                font.pixelSize: 12
                font.weight: Font.Bold
                color: osd.meterMuted ? Tokens.textMuted : Tokens.textPrimary
            }
        }

        // Message subtitle line
        Text {
            objectName: "osdLineText"
            visible: osd.message
            width: parent.width
            elide: Text.ElideRight
            text: osd.line
            font.family: Tokens.fontBody
            font.pixelSize: 12
            color: Tokens.textSecondary
        }

        // Level progress meter
        Rectangle {
            visible: !osd.message
            width: parent.width
            height: 8
            radius: 4
            color: Tokens.surface3
            clip: true

            Rectangle {
                height: parent.height
                width: Math.round(parent.width * (osd.displayPercent / 100.0))
                radius: 4
                color: osd.meterMuted ? Tokens.textMuted
                     : (osd.levelTitle !== "" ? Tokens.accent : Tokens.cool)
            }
        }
    }
}
