// Solaris Monolith NotesWidget (HomeCanvas):
// Read-only preview card backed by naomiWidgets.noteText(widgetId).
// Tapping opens the modal NoteEditorSheet at z:40 (isolated from IME pan).
import QtQuick
import Popka.Design

MonolithSurface {
    id: card
    property string widgetId: ""
    property var widgetConfig: ({})
    property date now: new Date()
    property bool editMode: false

    signal editRequested(string widgetId)

    fillColor: Tokens.surface1
    rimColor: Tokens.rim
    rimHighlightColor: Tokens.rimHighlight
    cornerRadius: Tokens.rMd
    hairlineWidth: Tokens.hairline

    property string noteContent: ""

    function refreshNote() {
        if (typeof naomiWidgets !== "undefined" && naomiWidgets && widgetId !== "")
            noteContent = naomiWidgets.noteText(widgetId)
        else
            noteContent = ""
    }

    Component.onCompleted: refreshNote()
    onWidgetIdChanged: refreshNote()

    Connections {
        target: typeof naomiWidgets !== "undefined" ? naomiWidgets : null
        function onNoteChanged(id) {
            if (id === card.widgetId)
                card.refreshNote()
        }
        function onLayoutChanged() {
            card.refreshNote()
        }
    }

    Item {
        anchors.fill: parent
        anchors.margins: 16

        Item {
            id: headerRow
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 20

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "ЗАМЕТКА"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                color: Tokens.textMuted
            }

            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "edit_note"
                font.family: Tokens.fontIcons
                font.pixelSize: 18
                color: Tokens.accent
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: headerRow.bottom
            anchors.topMargin: 10
            anchors.bottom: parent.bottom
            text: card.noteContent !== "" ? card.noteContent : "Коснитесь, чтобы записать заметку…"
            wrapMode: Text.Wrap
            elide: Text.ElideRight
            font.family: Tokens.fontBody
            font.pixelSize: 14
            lineHeight: 1.35
            color: card.noteContent !== "" ? Tokens.textPrimary : Tokens.textMuted
        }
    }

    TapHandler {
        enabled: !card.editMode
        onTapped: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            card.editRequested(card.widgetId)
        }
    }
}
