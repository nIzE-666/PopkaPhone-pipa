// Solaris Monolith MediaWidget (HomeCanvas):
// Live MPRIS player card bound to naomiTabletBridge with album art, track info, progress, and transport buttons.
import QtQuick
import Popka.Design

MonolithSurface {
    id: card
    property string widgetId: ""
    property var widgetConfig: ({})
    property date now: new Date()
    property bool editMode: false

    fillColor: Tokens.surface1
    rimColor: Tokens.rim
    rimHighlightColor: Tokens.rimHighlight
    cornerRadius: Tokens.rMd
    hairlineWidth: Tokens.hairline

    readonly property bool hasMedia: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge !== null && naomiTabletBridge.hasMedia
    readonly property bool playing: hasMedia && naomiTabletBridge.mediaPlaying
    readonly property string title: hasMedia ? (naomiTabletBridge.mediaTitle || "Медиаплеер") : "Нет активного плеера"
    readonly property string artist: hasMedia ? (naomiTabletBridge.mediaArtist || naomiTabletBridge.mediaPlayerName || "MPRIS") : "Запустите музыку или видео"
    readonly property string artUrl: hasMedia ? (naomiTabletBridge.mediaArtUrl || "") : ""
    readonly property real progress: {
        if (!hasMedia || naomiTabletBridge.mediaLengthUs <= 0)
            return 0
        return Math.max(0, Math.min(1, naomiTabletBridge.mediaPositionUs / naomiTabletBridge.mediaLengthUs))
    }

    Item {
        anchors.fill: parent
        anchors.margins: 16

        Row {
            id: topRow
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 10

            // Album artwork or music symbol
            Rectangle {
                width: 48
                height: 48
                radius: Tokens.rSm
                color: Tokens.surface2
                border.width: 1
                border.color: Tokens.rim
                clip: true

                Image {
                    id: artImg
                    anchors.fill: parent
                    visible: card.artUrl !== "" && status === Image.Ready
                    source: card.artUrl
                    fillMode: Image.PreserveAspectCrop
                    sourceSize: Qt.size(96, 96)
                    asynchronous: true
                }

                Text {
                    anchors.centerIn: parent
                    visible: !artImg.visible
                    text: card.playing ? "graphic_eq" : "music_note"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 22
                    color: card.hasMedia ? Tokens.accent : Tokens.textMuted
                }
            }

            Column {
                width: Math.max(40, parent.width - 58)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    text: "МЕДИА · MPRIS"
                    font.family: Tokens.fontMono
                    font.pixelSize: 9
                    font.weight: Font.Bold
                    font.letterSpacing: 0.9
                    color: Tokens.textMuted
                }
                Text {
                    width: parent.width
                    text: card.title
                    elide: Text.ElideRight
                    font.family: Tokens.fontBody
                    font.pixelSize: 15
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }
                Text {
                    width: parent.width
                    text: card.artist
                    elide: Text.ElideRight
                    font.family: Tokens.fontBody
                    font.pixelSize: 12
                    color: Tokens.textSecondary
                }
            }
        }

        // Progress track
        Rectangle {
            id: progBar
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: controlsRow.top
            anchors.bottomMargin: 10
            height: 4
            radius: 2
            color: Tokens.surface3

            Rectangle {
                width: Math.round(parent.width * card.progress)
                height: parent.height
                radius: 2
                color: card.playing ? Tokens.accent : Tokens.textMuted
            }
        }

        // Transport controls
        Row {
            id: controlsRow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            spacing: 8
            enabled: !card.editMode && card.hasMedia

            MonolithButton {
                width: 44
                height: 38
                icon: "skip_previous"
                enabled: card.hasMedia && !card.editMode
                onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaPrevious()
            }
            MonolithButton {
                width: Math.max(56, parent.width - 104)
                height: 38
                accent: card.playing
                icon: card.playing ? "pause" : "play_arrow"
                text: card.playing ? "Пауза" : "Играть"
                enabled: card.hasMedia && !card.editMode
                onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaPlayPause()
            }
            MonolithButton {
                width: 44
                height: 38
                icon: "skip_next"
                enabled: card.hasMedia && !card.editMode
                onClicked: if (naomiTabletBridge) naomiTabletBridge.mediaNext()
            }
        }
    }
}
