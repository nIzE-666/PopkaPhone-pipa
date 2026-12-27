// Solaris Monolith ShotThumbV2 (shell_v2/overlays z:40/8):
// Top-right floating screenshot thumbnail (image://deskshot/N) with quick Open Preview & Screen Lens OCR actions.
// Zero ../desktop/* imports, zero QtQuick.Shapes/DeskStyle, zero idle animations.
import QtQuick
import Popka.Design

Item {
    id: th
    objectName: "shotThumbV2"

    property string path: ""
    property string image: ""
    property bool shown: false
    property real cardWidth: 268
    property real cardHeight: 168

    signal opened(string path)
    signal ocrRequested(string path)

    readonly property int showMs: 6000

    function show(file, picture, size) {
        path = String(file || "")
        image = String(picture || "")
        if (size && size.width > 40 && size.height > 40) {
            cardWidth = Math.max(180, Math.min(300, Math.round(size.width)))
            cardHeight = Math.max(112, Math.min(196, Math.round(size.height)))
        } else {
            cardWidth = 268
            cardHeight = 168
        }
        shown = true
        hideTimer.interval = showMs
        hideTimer.restart()
    }

    function hideNow() {
        hideTimer.stop()
        shown = false
        image = ""
    }

    visible: shown
    width: cardWidth + 16
    height: cardHeight + 56

    Timer {
        id: hideTimer
        onTriggered: {
            if (hoverProbe.containsMouse) {
                interval = 1000
                restart()
                return
            }
            th.hideNow()
        }
    }

    MonolithSurface {
        anchors.fill: parent
        fillColor: Tokens.surface1
        rimColor: Tokens.rim
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline
    }

    MouseArea {
        id: hoverProbe
        anchors.fill: parent
        hoverEnabled: true
    }

    Column {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        // Thumbnail preview (click opens full Preview light-box)
        Rectangle {
            width: parent.width
            height: th.cardHeight
            radius: Tokens.rSm
            color: Tokens.surface2
            border.width: 1
            border.color: Tokens.rimSoft
            clip: true

            Image {
                anchors.fill: parent
                source: th.image
                fillMode: Image.PreserveAspectCrop
                cache: false
                smooth: true
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    const p = th.path
                    th.hideNow()
                    th.opened(p)
                }
            }
        }

        // Action row: Open / OCR / Dismiss
        Row {
            width: parent.width
            height: 32
            spacing: 6

            Rectangle {
                height: 32
                width: Math.max(70, parent.width - ocrBtn.width - closeBtn.width - 12)
                radius: Tokens.rXs
                color: openTap.pressed ? Tokens.surface3 : Tokens.surface2
                border.width: 1
                border.color: Tokens.rim
                Text {
                    anchors.centerIn: parent
                    text: "Открыть"
                    font.family: Tokens.fontBody
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                    color: Tokens.textPrimary
                }
                TapHandler {
                    id: openTap
                    onTapped: {
                        const p = th.path
                        th.hideNow()
                        th.opened(p)
                    }
                }
            }

            Rectangle {
                id: ocrBtn
                objectName: "shotThumbOcrBtn"
                height: 32
                width: ocrRow.implicitWidth + 18
                radius: Tokens.rXs
                color: ocrTap.pressed ? Tokens.accent : Tokens.accentSoft
                border.width: 1
                border.color: Tokens.accentBorder

                Row {
                    id: ocrRow
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: "document_scanner"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 15
                        color: ocrTap.pressed ? Tokens.accentText : Tokens.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "OCR"
                        font.family: Tokens.fontBody
                        font.pixelSize: 12
                        font.weight: Font.Bold
                        color: ocrTap.pressed ? Tokens.accentText : Tokens.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                TapHandler {
                    id: ocrTap
                    onTapped: {
                        const p = th.path
                        th.hideNow()
                        th.ocrRequested(p)
                    }
                }
            }

            Rectangle {
                id: closeBtn
                width: 32
                height: 32
                radius: Tokens.rXs
                color: dismissTap.pressed ? Tokens.surface3 : Tokens.surface2
                border.width: 1
                border.color: Tokens.rim
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 16
                    color: Tokens.textSecondary
                }
                TapHandler {
                    id: dismissTap
                    onTapped: th.hideNow()
                }
            }
        }
    }
}
