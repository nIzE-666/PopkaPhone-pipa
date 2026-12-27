// Solaris Monolith NoteEditorSheet (SystemOverlays z:40):
// Modal editor for NotesWidget anchored 1:1 above naomiKeyboard.insetHeight.
// Strictly uses QtQuick Flickable + TextEdit (NEVER QtQuick.Controls / TextArea).
// Enforces hard 32768-char cap and persists atomically via naomiWidgets.setNoteText / flushNotes.
import QtQuick
import Popka.Design

Item {
    id: sheet
    property bool open: false
    property string widgetId: ""
    readonly property int maxChars: 32768
    property alias editorText: noteEdit.text

    signal closed()

    visible: open
    focus: open

    readonly property real keyboardInset: (typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null)
                                          ? Math.max(0, naomiKeyboard.insetHeight) : 0

    function openFor(id) {
        widgetId = id || ""
        const initial = (typeof naomiWidgets !== "undefined" && naomiWidgets && widgetId !== "")
                        ? naomiWidgets.noteText(widgetId) : ""
        noteEdit.text = initial.length > maxChars ? initial.slice(0, maxChars) : initial
        open = true
        Qt.callLater(() => {
            if (sheet.open)
                noteEdit.forceActiveFocus()
        })
    }

    function closeSheet() {
        if (!open)
            return
        if (typeof naomiWidgets !== "undefined" && naomiWidgets) {
            if (widgetId !== "")
                naomiWidgets.setNoteText(widgetId, noteEdit.text)
            naomiWidgets.flushNotes()
        }
        noteEdit.focus = false
        Qt.inputMethod.hide()
        open = false
        closed()
    }

    Keys.onEscapePressed: (ev) => {
        closeSheet()
        ev.accepted = true
    }

    // Scrim backdrop
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim

        MouseArea {
            anchors.fill: parent
            onClicked: sheet.closeSheet()
        }
    }

    // Main modal slab lifted 1:1 above virtual keyboard
    Item {
        id: cardWrap
        readonly property real availableH: Math.max(200, sheet.height - sheet.keyboardInset - 44)
        width: Math.min(640, sheet.width - 36)
        height: Math.min(460, availableH)
        x: Math.round((sheet.width - width) / 2)
        y: Math.max(24, Math.min(Math.round((availableH - height) / 2) + 24,
                                 sheet.height - sheet.keyboardInset - height - 16))

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rSheet
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        // Header
        Row {
            id: header
            x: 20
            y: 16
            width: parent.width - 40
            height: 44
            spacing: 10

            Column {
                width: Math.max(80, parent.width - doneBtn.width - 10)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    text: "Заметка"
                    font.family: Tokens.fontDisplay
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }
                Text {
                    text: noteEdit.text.length + " / " + sheet.maxChars
                    font.family: Tokens.fontMono
                    font.pixelSize: 11
                    color: noteEdit.text.length >= sheet.maxChars ? Tokens.warn : Tokens.textMuted
                }
            }

            MonolithButton {
                id: doneBtn
                height: 42
                accent: true
                text: "Готово"
                onClicked: sheet.closeSheet()
            }
        }

        // Pure QtQuick Flickable + TextEdit body
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: header.bottom
            anchors.bottom: parent.bottom
            anchors.leftMargin: 18
            anchors.rightMargin: 18
            anchors.topMargin: 12
            anchors.bottomMargin: 18
            radius: Tokens.rMd
            color: Tokens.surface2
            border.width: 1
            border.color: noteEdit.activeFocus ? Tokens.accent : Tokens.rim

            Flickable {
                id: flick
                anchors.fill: parent
                anchors.margins: 14
                contentWidth: width
                contentHeight: Math.max(height, noteEdit.paintedHeight + 24)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: Tokens.flickDecel
                maximumFlickVelocity: Tokens.flickMaxVelocity
                pixelAligned: true

                function ensureVisible(r) {
                    if (contentY >= r.y)
                        contentY = r.y
                    else if (contentY + height <= r.y + r.height)
                        contentY = Math.max(0, r.y + r.height - height)
                }

                TextEdit {
                    id: noteEdit
                    width: flick.width
                    height: Math.max(flick.height, paintedHeight + 24)
                    wrapMode: TextEdit.Wrap
                    selectByMouse: true
                    color: Tokens.textPrimary
                    selectionColor: Tokens.accentSoft
                    selectedTextColor: Tokens.textPrimary
                    font.family: Tokens.fontBody
                    font.pixelSize: 16
                    onCursorRectangleChanged: flick.ensureVisible(cursorRectangle)
                    onTextChanged: {
                        if (text.length > sheet.maxChars) {
                            const pos = Math.min(cursorPosition, sheet.maxChars)
                            text = text.slice(0, sheet.maxChars)
                            cursorPosition = pos
                            return
                        }
                        if (sheet.open && typeof naomiWidgets !== "undefined" && naomiWidgets && sheet.widgetId !== "")
                            naomiWidgets.setNoteText(sheet.widgetId, text)
                    }

                    Text {
                        visible: noteEdit.text.length === 0
                        text: "Введите текст заметки…"
                        font: noteEdit.font
                        color: Tokens.textMuted
                    }
                }
            }
        }
    }
}
