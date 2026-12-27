// Solaris Monolith ShotSelectV2 (shell_v2/overlays z:40/8):
// Native Popka.Design interactive screenshot & Screen Lens OCR region selector.
// Supports mouse/touch drag rectangle selection (min 4x4 dp), fullscreen capture button,
// mode toggle (Screenshot / Screen Lens OCR), right-click & Escape cancel.
// Zero imports of ../desktop/* or QtQuick.Controls.
import QtQuick
import Popka.Design

MouseArea {
    id: sel
    objectName: "shotSelectV2"

    property bool selecting: false
    property bool ocrMode: false
    property bool pulling: false
    property point from: Qt.point(0, 0)
    property rect box: Qt.rect(0, 0, 0, 0)
    readonly property int minSize: 4

    signal taken(rect area)
    signal takenOcr(rect area)
    signal selectionCanceled()

    function begin(withOcr) {
        pulling = false
        box = Qt.rect(0, 0, 0, 0)
        ocrMode = withOcr === true
        selecting = true
        forceActiveFocus()
    }

    function cancel() {
        if (!selecting)
            return
        pulling = false
        ocrMode = false
        selecting = false
        box = Qt.rect(0, 0, 0, 0)
        selectionCanceled()
    }

    function trackPoint(mx, my) {
        const left = Math.max(0, Math.floor(Math.min(from.x, mx)))
        const right = Math.min(width, Math.ceil(Math.max(from.x, mx)))
        const top = Math.max(0, Math.floor(Math.min(from.y, my)))
        const bottom = Math.min(height, Math.ceil(Math.max(from.y, my)))
        box = Qt.rect(left, top, Math.max(0, right - left), Math.max(0, bottom - top))
    }

    visible: selecting
    focus: selecting
    hoverEnabled: true
    acceptedButtons: Qt.LeftButton | Qt.RightButton
    cursorShape: Qt.CrossCursor

    Keys.onEscapePressed: (ev) => {
        cancel()
        ev.accepted = true
    }

    onPressed: (m) => {
        if (m.button === Qt.RightButton) {
            cancel()
            return
        }
        pulling = true
        from = Qt.point(m.x, m.y)
        trackPoint(m.x, m.y)
    }

    onPositionChanged: (m) => {
        if (pulling)
            trackPoint(m.x, m.y)
    }

    onReleased: (m) => {
        if (m.button !== Qt.LeftButton || !pulling)
            return
        pulling = false
        trackPoint(m.x, m.y)
        if (box.width < minSize || box.height < minSize) {
            box = Qt.rect(0, 0, 0, 0)
            return
        }
        const area = Qt.rect(box.x, box.y, box.width, box.height)
        const isOcr = ocrMode
        ocrMode = false
        selecting = false
        box = Qt.rect(0, 0, 0, 0)
        if (isOcr)
            takenOcr(area)
        else
            taken(area)
    }

    // Subtle full-screen dim scrim before drag begins
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        opacity: sel.pulling ? 0.25 : 0.42
    }

    // Crisp 1-physical-pixel selection frame
    readonly property real s: (typeof naomiDesk !== "undefined" && naomiDesk && naomiDesk.pixelScale > 0)
                              ? naomiDesk.pixelScale : 2.0
    readonly property int px0: Math.round(box.x * s)
    readonly property int py0: Math.round(box.y * s)
    readonly property int px1: Math.round((box.x + box.width) * s)
    readonly property int py1: Math.round((box.y + box.height) * s)

    Item {
        visible: sel.pulling && sel.px1 > sel.px0 && sel.py1 > sel.py0

        Rectangle {
            x: sel.px0 / sel.s
            y: sel.py0 / sel.s
            width: (sel.px1 - sel.px0) / sel.s
            height: (sel.py1 - sel.py0) / sel.s
            color: sel.ocrMode ? Tokens.coolSoft : Qt.rgba(0.5, 0.5, 0.5, 0.26)
        }

        component FrameEdge: Rectangle {
            color: sel.ocrMode ? Tokens.cool : Tokens.accent
        }

        FrameEdge { x: sel.px0 / sel.s; y: sel.py0 / sel.s; width: (sel.px1 - sel.px0) / sel.s; height: 2 / sel.s }
        FrameEdge { x: sel.px0 / sel.s; y: (sel.py1 - 2) / sel.s; width: (sel.px1 - sel.px0) / sel.s; height: 2 / sel.s }
        FrameEdge { x: sel.px0 / sel.s; y: sel.py0 / sel.s; width: 2 / sel.s; height: (sel.py1 - sel.py0) / sel.s }
        FrameEdge { x: (sel.px1 - 2) / sel.s; y: sel.py0 / sel.s; width: 2 / sel.s; height: (sel.py1 - sel.py0) / sel.s }

        // Dimensions readout pill
        Rectangle {
            x: Math.max(8, Math.min(sel.width - width - 8, sel.px0 / sel.s))
            y: Math.max(8, (sel.py0 / sel.s) - height - 8)
            width: dimText.implicitWidth + 16
            height: 24
            radius: Tokens.rXs
            color: Tokens.surface1
            border.width: 1
            border.color: sel.ocrMode ? Tokens.cool : Tokens.accent

            Text {
                id: dimText
                anchors.centerIn: parent
                text: Math.round(sel.box.width) + " × " + Math.round(sel.box.height)
                      + (sel.ocrMode ? " · OCR" : "")
                font.family: Tokens.fontMono
                font.pixelSize: 11
                font.weight: Font.Bold
                color: Tokens.textPrimary
            }
        }
    }

    // Floating Solaris Monolith mode toolbar (hidden during active drag)
    Item {
        visible: sel.selecting && !sel.pulling
        anchors.top: parent.top
        anchors.topMargin: Tokens.statusStripHeight + 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: toolbarRow.implicitWidth + 24
        height: 54
        z: 10

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: sel.ocrMode ? Tokens.cool : Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rMd
            hairlineWidth: Tokens.hairline
        }

        // Prevent clicks on the toolbar from starting a drag selection
        MouseArea { anchors.fill: parent }

        Row {
            id: toolbarRow
            anchors.centerIn: parent
            spacing: 8

            MonolithButton {
                height: 38
                icon: "crop"
                text: "Область"
                checked: !sel.ocrMode
                onClicked: sel.ocrMode = false
            }

            MonolithButton {
                height: 38
                icon: "document_scanner"
                text: "Screen Lens OCR"
                checked: sel.ocrMode
                onClicked: sel.ocrMode = true
            }

            MonolithButton {
                height: 38
                icon: "screenshot_monitor"
                text: "Весь экран"
                onClicked: {
                    const isOcr = sel.ocrMode
                    sel.ocrMode = false
                    sel.selecting = false
                    sel.box = Qt.rect(0, 0, 0, 0)
                    if (isOcr)
                        sel.takenOcr(Qt.rect(0, 0, 0, 0))
                    else
                        sel.taken(Qt.rect(0, 0, 0, 0))
                }
            }

            MonolithButton {
                height: 38
                icon: "close"
                text: "Отмена"
                onClicked: sel.cancel()
            }
        }
    }
}
