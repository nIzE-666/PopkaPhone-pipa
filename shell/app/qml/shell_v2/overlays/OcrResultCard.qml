// Solaris Monolith OcrResultCard (shell_v2/overlays z:40/8):
// Scrollable Screen Lens OCR result & status card on Popka.Design + MonolithSurface.
// Strictly uses QtQuick Flickable + TextEdit (zero QtQuick.Controls).
import QtQuick
import Popka.Design

Item {
    id: card
    objectName: "ocrResultCard"

    readonly property bool hasTools: typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null
    readonly property bool ocrBusy: hasTools && !!naomiSystemTools.ocrBusy
    readonly property string ocrResult: hasTools ? String(naomiSystemTools.ocrResult || "") : ""
    readonly property string ocrError: hasTools ? String(naomiSystemTools.ocrError || "") : ""
    readonly property bool active: ocrBusy || ocrResult !== "" || ocrError !== ""

    signal copied()

    visible: active
    width: Math.min(560, parent ? (parent.width - 48) : 560)
    height: Math.min(parent ? Math.round(parent.height * 0.48) : 420,
                     ocrHeader.height + (ocrBusy ? 52 : Math.max(54, Math.min(240, ocrEdit.contentHeight + 16))) + 42)

    MonolithSurface {
        anchors.fill: parent
        fillColor: Tokens.surface1
        rimColor: card.ocrError !== "" ? Tokens.warn : (card.ocrBusy ? Tokens.cool : Tokens.ok)
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline
    }

    MouseArea { anchors.fill: parent }

    Column {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 10

        Row {
            id: ocrHeader
            width: parent.width
            height: 40
            spacing: 8

            Text {
                text: card.ocrError !== "" ? "warning"
                    : card.ocrBusy ? "document_scanner" : "check_circle"
                font.family: Tokens.fontIcons
                font.pixelSize: 20
                color: card.ocrError !== "" ? Tokens.warn
                     : card.ocrBusy ? Tokens.cool : Tokens.ok
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                width: Math.max(80, parent.width - (copyBtn.visible ? 116 : 68))
                elide: Text.ElideRight
                text: card.ocrBusy ? "Screen Lens OCR · Распознавание…"
                    : card.ocrError !== "" ? "Screen Lens OCR"
                    : "Текст распознан и скопирован"
                font.family: Tokens.fontBody
                font.pixelSize: 14
                font.weight: Font.Bold
                color: card.ocrError !== "" ? Tokens.warn
                     : card.ocrBusy ? Tokens.cool : Tokens.ok
                anchors.verticalCenter: parent.verticalCenter
            }

            Rectangle {
                id: copyBtn
                objectName: "ocrCopyBtn"
                visible: !card.ocrBusy && card.ocrError === "" && card.ocrResult !== ""
                width: 40
                height: 40
                radius: Tokens.rSm
                color: copyTap.pressed ? Tokens.accent : Tokens.surface2
                border.width: 1
                border.color: copyTap.pressed ? Tokens.accent : Tokens.rim

                Text {
                    anchors.centerIn: parent
                    text: "content_copy"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 18
                    color: copyTap.pressed ? Tokens.accentText : Tokens.accent
                }

                TapHandler {
                    id: copyTap
                    onTapped: {
                        if (card.hasTools)
                            naomiSystemTools.copyClipboard(card.ocrResult)
                        card.copied()
                    }
                }
            }

            Rectangle {
                objectName: "ocrCloseBtn"
                width: 40
                height: 40
                radius: Tokens.rSm
                color: closeTap.pressed ? Tokens.surface3 : Tokens.surface2
                border.width: 1
                border.color: Tokens.rim

                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 19
                    color: Tokens.textPrimary
                }

                TapHandler {
                    id: closeTap
                    onTapped: {
                        if (card.hasTools)
                            naomiSystemTools.clearOcrResult()
                    }
                }
            }
        }

        Text {
            visible: card.ocrBusy
            width: parent.width
            text: "Анализируем выделенную область экрана офлайн…"
            font.family: Tokens.fontBody
            font.pixelSize: 13
            color: Tokens.textSecondary
        }

        Flickable {
            visible: !card.ocrBusy
            width: parent.width
            height: Math.max(48, parent.height - ocrHeader.height - 10)
            contentWidth: width
            contentHeight: ocrEdit.contentHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: Tokens.flickDecel
            maximumFlickVelocity: Tokens.flickMaxVelocity
            pixelAligned: true

            TextEdit {
                id: ocrEdit
                objectName: "ocrResultText"
                width: parent.width
                readOnly: true
                selectByMouse: true
                wrapMode: TextEdit.WordWrap
                text: card.ocrError !== "" ? card.ocrError : card.ocrResult
                font.family: Tokens.fontBody
                font.pixelSize: 13
                color: Tokens.textPrimary
                selectionColor: Tokens.accentSoft
                selectedTextColor: Tokens.textPrimary
            }
        }
    }
}
