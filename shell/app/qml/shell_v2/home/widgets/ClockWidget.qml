// Solaris Monolith ClockWidget (HomeCanvas):
// Zero-idle-animation clock card driven by the shared shell minute clock (`now`).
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

    readonly property bool clock24h: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                     ? naomiSolaris.clock24h : true

    function formatDateRu(d) {
        const days = ["Воскресенье", "Понедельник", "Вторник", "Среда", "Четверг", "Пятница", "Суббота"]
        const months = ["янв", "фев", "мар", "апр", "май", "июн", "июл", "авг", "сен", "окт", "ноя", "дек"]
        return days[d.getDay()] + ", " + d.getDate() + " " + months[d.getMonth()]
    }

    Item {
        anchors.fill: parent
        anchors.margins: 18

        Row {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 8

            Text {
                text: "ВРЕМЯ"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                color: Tokens.textMuted
                anchors.verticalCenter: parent.verticalCenter
            }

            Rectangle {
                width: 6
                height: 6
                radius: 3
                color: Tokens.accent
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: 2
            text: Qt.formatTime(card.now, card.clock24h ? "HH:mm" : "h:mm ap")
            font.family: Tokens.fontDisplay
            font.pixelSize: Math.max(32, Math.min(64, Math.round(card.height * 0.36)))
            font.weight: Font.Light
            font.letterSpacing: -1.6
            color: Tokens.textPrimary
            elide: Text.ElideRight
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            text: card.formatDateRu(card.now)
            font.family: Tokens.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Tokens.textSecondary
            elide: Text.ElideRight
        }
    }
}
