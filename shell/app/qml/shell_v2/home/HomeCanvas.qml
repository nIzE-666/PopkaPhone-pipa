// Solaris Monolith HomeCanvas (z:10):
// Pure widget canvas with 0 app icons, dual 12x7 (landscape) / 7x12 (portrait) grid driven by
// naomiWidgets, per-widget Loader error-boundary, long-press editMode (move/resize/remove),
// WidgetPickerTray, and suspended binding when active windows cover Home.
import QtQuick
import Popka.Design

Item {
    id: canvas
    property date now: new Date()
    property bool portrait: width < height
    property bool editMode: false

    // Defaults to naomiWidgets.items; overridable in headless QML tests for error-boundary verification.
    property var widgetItems: (typeof naomiWidgets !== "undefined" && naomiWidgets !== null)
                              ? naomiWidgets.items : []

    signal openNoteEditor(string widgetId)
    signal openPopkaLinkRequested()
    signal launchAppPairRequested(string primaryId, string secondaryId)

    readonly property int gridCols: (typeof naomiWidgets !== "undefined" && naomiWidgets !== null)
                                    ? naomiWidgets.gridColumns : (portrait ? 7 : 12)
    readonly property int gridRows: (typeof naomiWidgets !== "undefined" && naomiWidgets !== null)
                                    ? naomiWidgets.gridRows : (portrait ? 12 : 7)
    readonly property bool clock24h: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                     ? naomiSolaris.clock24h : true

    readonly property int placedCount: {
        const list = widgetItems || []
        let n = 0
        for (let i = 0; i < list.length; ++i) {
            if (list[i] && list[i].placed !== false)
                ++n
        }
        return n
    }

    function exitEditMode() {
        editMode = false
    }

    function widgetSourceFor(type) {
        switch (String(type || "")) {
        case "clock":     return Qt.resolvedUrl("widgets/ClockWidget.qml")
        case "media":     return Qt.resolvedUrl("widgets/MediaWidget.qml")
        case "popkalink": return Qt.resolvedUrl("widgets/PopkaLinkWidget.qml")
        case "battery":   return Qt.resolvedUrl("widgets/BatteryWidget.qml")
        case "notes":     return Qt.resolvedUrl("widgets/NotesWidget.qml")
        case "app_pair":  return Qt.resolvedUrl("widgets/AppPairWidget.qml")
        default:          return ""
        }
    }

    // Suspend widget layout work while an active app covers Home
    Binding {
        target: naomiWidgets
        property: "suspended"
        when: typeof naomiWidgets !== "undefined" && naomiWidgets !== null
        value: (typeof naomiWM !== "undefined" && naomiWM !== null) ? (naomiWM.stageMode !== "home") : false
    }

    // Tap empty canvas to exit editMode; long-press empty canvas to enter editMode.
    // Strictly a z:0 sibling (not an ancestor TapHandler) so child buttons (+ FAB,
    // WidgetPickerTray, widget remove) never bubble back into editMode dismissal.
    MouseArea {
        anchors.fill: parent
        z: 0
        onClicked: {
            if (canvas.editMode)
                canvas.editMode = false
        }
        onPressAndHold: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(16)
            canvas.editMode = true
        }
    }

    // Subtle edit-mode architectural grid frame
    Rectangle {
        visible: canvas.editMode
        anchors.fill: gridArea
        anchors.margins: -8
        radius: Tokens.rLg
        color: "transparent"
        border.width: 1
        border.color: Tokens.accentBorder
    }

    // Pure Zen empty state when 0 widgets are placed
    Column {
        visible: canvas.placedCount === 0
        anchors.centerIn: gridArea
        spacing: 10

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: Qt.formatTime(canvas.now, canvas.clock24h ? "HH:mm" : "h:mm ap")
            font.family: Tokens.fontDisplay
            font.pixelSize: canvas.portrait ? 72 : 92
            font.weight: Font.ExtraLight
            font.letterSpacing: -3.0
            color: Tokens.textSecondary
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Чистый холст · Нажмите «+» внизу справа или удерживайте экран"
            font.family: Tokens.fontBody
            font.pixelSize: 13
            color: Tokens.textMuted
        }
    }

    // Grid container
    Item {
        id: gridArea
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: canvas.portrait ? 22 : 44
        anchors.rightMargin: canvas.portrait ? 22 : 44
        anchors.topMargin: Tokens.statusStripHeight + 20
        anchors.bottomMargin: canvas.editMode ? 104 : (Tokens.bottomBarHeight + 24)

        readonly property real gap: 14
        readonly property real cellW: Math.max(24, (width - gap * (canvas.gridCols - 1)) / Math.max(1, canvas.gridCols))
        readonly property real cellH: Math.max(24, (height - gap * (canvas.gridRows - 1)) / Math.max(1, canvas.gridRows))

        Repeater {
            id: widgetRepeater
            model: canvas.widgetItems

            delegate: Item {
                id: slot
                required property var modelData
                required property int index

                readonly property bool isPlaced: modelData && modelData.placed !== false
                readonly property int col: modelData ? Number(modelData.col || 0) : 0
                readonly property int row: modelData ? Number(modelData.row || 0) : 0
                readonly property int colSpan: modelData ? Math.max(1, Number(modelData.colSpan || 2)) : 2
                readonly property int rowSpan: modelData ? Math.max(1, Number(modelData.rowSpan || 2)) : 2
                readonly property string widgetId: modelData ? String(modelData.id || "") : ""
                readonly property string widgetType: modelData ? String(modelData.type || "") : ""
                readonly property var widgetConfig: (modelData && modelData.config) ? modelData.config : ({})

                property bool dragging: false
                property real dragDx: 0
                property real dragDy: 0
                property bool resizing: false
                property real resizeDw: 0
                property real resizeDh: 0

                visible: isPlaced
                z: (dragging || resizing) ? 20 : 2
                x: Math.round(col * (gridArea.cellW + gridArea.gap) + dragDx)
                y: Math.round(row * (gridArea.cellH + gridArea.gap) + dragDy)
                width: Math.max(60, Math.round(colSpan * gridArea.cellW + (colSpan - 1) * gridArea.gap + resizeDw))
                height: Math.max(60, Math.round(rowSpan * gridArea.cellH + (rowSpan - 1) * gridArea.gap + resizeDh))

                // Error-boundary Loader per widget
                Loader {
                    id: widgetLoader
                    objectName: "widgetErrorBoundaryLoader"
                    anchors.fill: parent
                    readonly property url resolvedSource: (modelData && modelData.customSource)
                                                          ? modelData.customSource
                                                          : canvas.widgetSourceFor(slot.widgetType)
                    source: resolvedSource
                    onLoaded: {
                        if (!item)
                            return
                        if (item.widgetId !== undefined) item.widgetId = Qt.binding(() => slot.widgetId)
                        if (item.widgetConfig !== undefined) item.widgetConfig = Qt.binding(() => slot.widgetConfig)
                        if (item.now !== undefined) item.now = Qt.binding(() => canvas.now)
                        if (item.editMode !== undefined) item.editMode = Qt.binding(() => canvas.editMode)
                        if (typeof item.editRequested === "function")
                            item.editRequested.connect((wid) => canvas.openNoteEditor(wid))
                        if (typeof item.openPopkaLinkRequested === "function")
                            item.openPopkaLinkRequested.connect(() => canvas.openPopkaLinkRequested())
                        if (typeof item.launchPairRequested === "function")
                            item.launchPairRequested.connect((p, s) => canvas.launchAppPairRequested(p, s))
                    }
                }

                // Graceful fallback card if widget type is unknown or QML component failed to load
                Rectangle {
                    id: errorFallback
                    objectName: "widgetErrorFallback"
                    visible: widgetLoader.status === Loader.Error || widgetLoader.resolvedSource.toString() === ""
                    anchors.fill: parent
                    radius: Tokens.rMd
                    color: Tokens.surface2
                    border.width: 1
                    border.color: Tokens.danger

                    Column {
                        anchors.centerIn: parent
                        spacing: 6
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "error_outline"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 26
                            color: Tokens.danger
                        }
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "Виджет недоступен (" + slot.widgetType + ")"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: Tokens.textSecondary
                        }
                    }
                }

                // Long-press on any widget enters editMode
                TapHandler {
                    enabled: !canvas.editMode
                    onLongPressed: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(16)
                        canvas.editMode = true
                    }
                }

                // Edit mode overlay: accent frame, drag-to-move, delete button, bottom-right resize handle
                Rectangle {
                    visible: canvas.editMode
                    anchors.fill: parent
                    radius: Tokens.rMd
                    color: "transparent"
                    border.width: 2
                    border.color: (slot.dragging || slot.resizing) ? Tokens.accent : Tokens.accentBorder
                    z: 10
                }

                DragHandler {
                    id: moveDrag
                    enabled: canvas.editMode
                    target: null
                    property real startX: 0
                    property real startY: 0
                    onActiveChanged: {
                        slot.dragging = active
                        if (active) {
                            const p = slot.mapToItem(gridArea, centroid.position.x, centroid.position.y)
                            startX = p.x
                            startY = p.y
                            slot.dragDx = 0
                            slot.dragDy = 0
                        } else {
                            const stepX = gridArea.cellW + gridArea.gap
                            const stepY = gridArea.cellH + gridArea.gap
                            const newCol = Math.max(0, Math.min(canvas.gridCols - slot.colSpan,
                                                                Math.round((slot.x) / Math.max(1, stepX))))
                            const newRow = Math.max(0, Math.min(canvas.gridRows - slot.rowSpan,
                                                                Math.round((slot.y) / Math.max(1, stepY))))
                            slot.dragDx = 0
                            slot.dragDy = 0
                            if (typeof naomiWidgets !== "undefined" && naomiWidgets && slot.widgetId !== "")
                                naomiWidgets.moveWidget(slot.widgetId, newCol, newRow)
                        }
                    }
                    onCentroidChanged: {
                        if (!active)
                            return
                        const p = slot.mapToItem(gridArea, centroid.position.x, centroid.position.y)
                        slot.dragDx = p.x - startX
                        slot.dragDy = p.y - startY
                    }
                }

                // Remove widget button (top-right)
                Rectangle {
                    visible: canvas.editMode
                    anchors.top: parent.top
                    anchors.right: parent.right
                    anchors.margins: 8
                    width: 32
                    height: 32
                    radius: 16
                    z: 15
                    color: rmTap.pressed ? Tokens.danger : Tokens.surface2
                    border.width: 1
                    border.color: Tokens.danger

                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 18
                        color: rmTap.pressed ? Tokens.accentText : Tokens.danger
                    }

                    MouseArea {
                        id: rmTap
                        anchors.fill: parent
                        onClicked: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(12)
                            if (typeof naomiWidgets !== "undefined" && naomiWidgets && slot.widgetId !== "")
                                naomiWidgets.removeWidget(slot.widgetId)
                        }
                    }
                }

                // Bottom-right resize handle (36x36 dp)
                Item {
                    id: resizeCorner
                    visible: canvas.editMode
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    width: 36
                    height: 36
                    z: 15

                    Rectangle {
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.margins: 6
                        width: 22
                        height: 22
                        radius: 6
                        color: slot.resizing ? Tokens.accent : Tokens.surface2
                        border.width: 1
                        border.color: Tokens.accent

                        Text {
                            anchors.centerIn: parent
                            text: "open_in_full"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 13
                            color: slot.resizing ? Tokens.accentText : Tokens.accent
                        }
                    }

                    DragHandler {
                        enabled: canvas.editMode
                        target: null
                        property real startX: 0
                        property real startY: 0
                        onActiveChanged: {
                            slot.resizing = active
                            if (active) {
                                const p = resizeCorner.mapToItem(gridArea, centroid.position.x, centroid.position.y)
                                startX = p.x
                                startY = p.y
                                slot.resizeDw = 0
                                slot.resizeDh = 0
                            } else {
                                const stepX = gridArea.cellW + gridArea.gap
                                const stepY = gridArea.cellH + gridArea.gap
                                const nextCols = Math.max(1, Math.min(canvas.gridCols - slot.col,
                                                                      Math.round((slot.width + gridArea.gap) / Math.max(1, stepX))))
                                const nextRows = Math.max(1, Math.min(canvas.gridRows - slot.row,
                                                                      Math.round((slot.height + gridArea.gap) / Math.max(1, stepY))))
                                slot.resizeDw = 0
                                slot.resizeDh = 0
                                if (typeof naomiWidgets !== "undefined" && naomiWidgets && slot.widgetId !== "")
                                    naomiWidgets.resizeWidget(slot.widgetId, nextCols, nextRows)
                            }
                        }
                        onCentroidChanged: {
                            if (!active)
                                return
                            const p = resizeCorner.mapToItem(gridArea, centroid.position.x, centroid.position.y)
                            slot.resizeDw = p.x - startX
                            slot.resizeDh = p.y - startY
                        }
                    }
                }
            }
        }
    }

    // Discreet bottom-right "+" button to open editMode / WidgetPickerTray
    Rectangle {
        objectName: "homeAddWidgetFab"
        visible: !canvas.editMode
        anchors.right: parent.right
        anchors.rightMargin: 28
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Tokens.bottomBarHeight + 14
        width: 44
        height: 44
        radius: 22
        z: 18
        color: fabTap.pressed ? Tokens.accent : Tokens.surface1
        border.width: 1
        border.color: fabTap.pressed ? Tokens.accent : Tokens.rim

        Text {
            anchors.centerIn: parent
            text: "add"
            font.family: Tokens.fontIcons
            font.pixelSize: 22
            color: fabTap.pressed ? Tokens.accentText : Tokens.textSecondary
        }

        MouseArea {
            id: fabTap
            anchors.fill: parent
            onClicked: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(10)
                canvas.editMode = true
            }
        }
    }

    // Widget picker tray at bottom in editMode
    WidgetPickerTray {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: canvas.portrait ? 18 : 40
        anchors.rightMargin: canvas.portrait ? 18 : 40
        anchors.bottomMargin: 14
        z: 25
        open: canvas.editMode
        onDoneRequested: canvas.editMode = false
    }
}
