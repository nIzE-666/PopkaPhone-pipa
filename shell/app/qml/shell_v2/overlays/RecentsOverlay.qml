// Solaris Monolith RecentsOverlay (shell_v2/overlays z:40/2):
// 3-Workspace switcher + task overview on naomiWM.tasks using pure batched Rectangles
// (ZERO MonolithSurface or ShaderEffect inside Repeater/ListView delegates).
// Renders async cached grabToImage snapshots preserving true aspect ratio (F0585) with icon fallback,
// plus Save Split Pair, Pin-in-RAM, Split, Floating, and swipe-up dismiss.
import QtQuick
import Popka.Design

Item {
    id: recents
    property bool open: false
    property real reveal: 0.0
    property bool portrait: width < height
    property var tasks: []
    property var windowThumbnails: ({})       // taskId -> grabToImage URL
    property var windowThumbAspects: ({})     // taskId -> real width/height aspect ratio (F0585)
    property int activeWorkspace: 0
    property var workspaces: []
    property bool splitCanSavePair: false

    signal closeRequested()
    signal taskActivated(string taskId)
    signal taskClosed(string taskId)
    signal taskSplitRequested(string taskId, string side)
    signal taskFloatingRequested(string taskId)
    signal taskPinToggled(string taskId, bool pinned)
    signal workspaceSelected(int index)
    signal savePairRequested()
    signal clearAllRequested()

    visible: reveal > 0.01
    opacity: Math.max(0, Math.min(1, reveal))

    function slotLabel(slot) {
        switch (slot) {
        case "primary": return recents.portrait ? "Сверху" : "Слева"
        case "secondary": return recents.portrait ? "Снизу" : "Справа"
        case "floating": return "Плавающее"
        case "full": return "На экране"
        default: return ""
        }
    }

    // Scrim backdrop
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: recents.closeRequested()
        }
    }

    // Header + 3 Workspaces switcher
    Item {
        id: header
        x: recents.portrait ? 20 : 40
        y: Tokens.statusStripHeight + 16
        width: parent.width - 2 * x
        height: 52

        Column {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Text {
                text: "Недавние"
                font.family: Tokens.fontDisplay
                font.pixelSize: 24
                font.weight: Font.Bold
                color: Tokens.textPrimary
            }
            Text {
                text: recents.tasks.length > 0
                      ? ("Окон: " + recents.tasks.length + " · смахните вверх для закрытия")
                      : "Нет открытых приложений"
                font.family: Tokens.fontBody
                font.pixelSize: 12
                color: Tokens.textSecondary
            }
        }

        // 3 Workspaces switcher
        Row {
            visible: recents.workspaces && recents.workspaces.length >= 3
            anchors.centerIn: parent
            spacing: 6

            Repeater {
                model: recents.workspaces || []
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool cur: modelData.index === recents.activeWorkspace
                    height: 38
                    width: wsRow.implicitWidth + 20
                    radius: Tokens.rSm
                    color: cur ? Tokens.accent : (wsTap.pressed ? Tokens.surface3 : Tokens.surface1)
                    border.width: 1
                    border.color: cur ? Tokens.accent : Tokens.rim

                    Row {
                        id: wsRow
                        anchors.centerIn: parent
                        spacing: 5
                        Text {
                            text: recents.portrait ? String(modelData.index + 1) : ("Стол " + (modelData.index + 1))
                            font.family: Tokens.fontBody
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: cur ? Tokens.accentText : Tokens.textPrimary
                        }
                        Rectangle {
                            visible: !!modelData.occupied
                            width: 6; height: 6; radius: 3
                            anchors.verticalCenter: parent.verticalCenter
                            color: cur ? Tokens.accentText : Tokens.ok
                        }
                    }

                    TapHandler {
                        id: wsTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(8)
                            recents.workspaceSelected(modelData.index)
                        }
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            MonolithButton {
                visible: recents.splitCanSavePair
                height: 40
                accent: true
                icon: "bookmark_add"
                text: "Сохранить пару"
                onClicked: recents.savePairRequested()
            }

            MonolithButton {
                visible: recents.tasks.length > 0
                height: 40
                danger: true
                icon: "clear_all"
                text: recents.portrait ? "" : "Очистить"
                onClicked: recents.clearAllRequested()
            }

            MonolithButton {
                width: 40
                height: 40
                icon: "close"
                onClicked: recents.closeRequested()
            }
        }
    }

    // Empty state
    Column {
        visible: recents.tasks.length === 0
        anchors.centerIn: parent
        spacing: 10

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "view_carousel"
            font.family: Tokens.fontIcons
            font.pixelSize: 48
            color: Tokens.textMuted
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Все приложения закрыты"
            font.family: Tokens.fontDisplay
            font.pixelSize: 20
            font.weight: Font.DemiBold
            color: Tokens.textPrimary
        }
    }

    // Cards grid (pure batched Rectangles + cached true-aspect grabToImage Image)
    Flickable {
        id: cardsFlick
        visible: recents.tasks.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: 16
        anchors.bottomMargin: 28
        anchors.leftMargin: recents.portrait ? 20 : 40
        anchors.rightMargin: recents.portrait ? 20 : 40
        contentWidth: Math.max(width, cardsGrid.implicitWidth)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        flickDeceleration: Tokens.flickDecel
        maximumFlickVelocity: Tokens.flickMaxVelocity
        pixelAligned: true
        boundsBehavior: Flickable.StopAtBounds
        clip: false

        readonly property int rowsCount: recents.tasks.length <= (recents.portrait ? 2 : 3) ? 1 : 2
        readonly property int colsPerScreen: recents.portrait
                                             ? (recents.tasks.length === 1 ? 1 : 2)
                                             : (recents.tasks.length === 1 ? 1 : (recents.tasks.length <= 2 ? 2 : 3))
        readonly property real gap: 16
        readonly property real cardW: recents.tasks.length === 1
                                      ? Math.min(640, width * 0.72)
                                      : Math.floor((width - gap * (colsPerScreen - 1)) / colsPerScreen)
        readonly property real cardH: rowsCount === 1
                                      ? Math.min(460, height - 12)
                                      : Math.max(216, Math.floor((height - gap) / 2))

        Grid {
            id: cardsGrid
            anchors.verticalCenter: parent.verticalCenter
            x: implicitWidth < cardsFlick.width ? Math.round((cardsFlick.width - implicitWidth) * 0.5) : 0
            rows: cardsFlick.rowsCount
            flow: Grid.TopToBottom
            columnSpacing: cardsFlick.gap
            rowSpacing: cardsFlick.gap

            Repeater {
                id: cardsRepeater
                model: recents.tasks

                delegate: Item {
                    id: cardWrap
                    objectName: "recentsTaskCard"
                    required property var modelData
                    required property int index

                    width: cardsFlick.cardW
                    height: cardsFlick.cardH

                    property real dragOffsetY: 0
                    readonly property real dismissProgress: Math.max(0, Math.min(1, -dragOffsetY / 140))
                    readonly property string cachedThumb: (recents.windowThumbnails && recents.windowThumbnails[modelData.id])
                                                          ? String(recents.windowThumbnails[modelData.id]) : ""
                    readonly property real cachedAspect: (recents.windowThumbAspects && recents.windowThumbAspects[modelData.id] > 0.1)
                                                         ? Number(recents.windowThumbAspects[modelData.id])
                                                         : (recents.portrait ? 0.625 : 1.6)

                    Rectangle {
                        id: card
                        width: parent.width
                        height: parent.height
                        y: cardWrap.dragOffsetY + (1.0 - recents.reveal) * 28
                        scale: 1.0 - cardWrap.dismissProgress * 0.08
                        opacity: 1.0 - cardWrap.dismissProgress * 0.65
                        radius: Tokens.rMd
                        color: Tokens.surface1
                        border.width: modelData.active ? 2 : 1
                        border.color: modelData.active ? Tokens.accent : Tokens.rim

                        DragHandler {
                            id: swipeUp
                            target: null
                            xAxis.enabled: false
                            dragThreshold: 14
                            property real startY: 0
                            onActiveChanged: {
                                if (active) {
                                    startY = card.mapToItem(cardWrap, centroid.position.x, centroid.position.y).y
                                } else {
                                    if (cardWrap.dragOffsetY < -100) {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(14)
                                        recents.taskClosed(modelData.id)
                                    }
                                    cardWrap.dragOffsetY = 0
                                }
                            }
                            onCentroidChanged: {
                                if (active) {
                                    const curY = card.mapToItem(cardWrap, centroid.position.x, centroid.position.y).y
                                    cardWrap.dragOffsetY = Math.min(20, curY - startY)
                                }
                            }
                        }

                        MouseArea {
                            anchors.fill: parent
                            z: 1
                            onClicked: {
                                if (swipeUp.active || Math.abs(cardWrap.dragOffsetY) > 10)
                                    return
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                recents.taskActivated(modelData.id)
                            }
                        }

                        // Card header
                        Row {
                            id: cardHeader
                            x: 14; y: 12
                            width: parent.width - 102
                            spacing: 10

                            Rectangle {
                                width: 34; height: 34; radius: 10
                                anchors.verticalCenter: parent.verticalCenter
                                color: Tokens.surface2
                                border.width: 1
                                border.color: Tokens.rim
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.icon || "apps"
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 18
                                    color: modelData.accent || Tokens.accent
                                }
                            }

                            Column {
                                width: Math.max(40, parent.width - 44)
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text {
                                    width: parent.width; elide: Text.ElideRight
                                    text: modelData.title || "Окно"
                                    font.family: Tokens.fontBody; font.pixelSize: 14; font.weight: Font.Bold
                                    color: Tokens.textPrimary
                                }
                                Text {
                                    width: parent.width; elide: Text.ElideRight
                                    text: {
                                        const parts = []
                                        const sl = recents.slotLabel(modelData.slot)
                                        if (sl !== "") parts.push(sl)
                                        if (modelData.pinned) parts.push("В RAM")
                                        else if (modelData.frozen) parts.push("0% CPU")
                                        if (modelData.unresponsive) parts.push("Не отвечает")
                                        return parts.length > 0 ? parts.join(" · ") : (modelData.kind || "Окно")
                                    }
                                    font.family: Tokens.fontBody; font.pixelSize: 11
                                    color: modelData.unresponsive ? Tokens.warn
                                         : modelData.pinned ? Tokens.accent : Tokens.textSecondary
                                }
                            }
                        }

                        // Pin + Close buttons
                        Row {
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.top: parent.top
                            anchors.topMargin: 10
                            spacing: 5
                            z: 5

                            Rectangle {
                                width: 36; height: 36; radius: 10
                                color: modelData.pinned ? Tokens.accentSoft : Tokens.surface2
                                border.width: 1; border.color: modelData.pinned ? Tokens.accent : Tokens.rim
                                Text { anchors.centerIn: parent; text: "keep"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: modelData.pinned ? Tokens.accent : Tokens.textSecondary }
                                MouseArea { anchors.fill: parent; preventStealing: true; onClicked: recents.taskPinToggled(modelData.id, !modelData.pinned) }
                            }
                            Rectangle {
                                width: 36; height: 36; radius: 10
                                color: clsCardTap.pressed ? Tokens.dangerSoft : Tokens.surface2
                                border.width: 1; border.color: clsCardTap.pressed ? Tokens.danger : Tokens.rim
                                Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.textPrimary }
                                MouseArea { id: clsCardTap; anchors.fill: parent; preventStealing: true; onClicked: recents.taskClosed(modelData.id) }
                            }
                        }

                        // Aspect-preserving preview box (F0585 fix: exact natural proportions in portrait & 35/65 Split)
                        Rectangle {
                            id: previewBox
                            objectName: "recentsPreviewBox"
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: cardHeader.bottom
                            anchors.bottom: actionRow.top
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            radius: Tokens.rSm
                            color: Tokens.surface2
                            border.width: 1
                            border.color: Tokens.rimSoft
                            clip: true

                            readonly property real boxAspect: width / Math.max(1, height)
                            readonly property real fitW: cardWrap.cachedAspect >= boxAspect
                                                         ? width : Math.round(height * cardWrap.cachedAspect)
                            readonly property real fitH: cardWrap.cachedAspect >= boxAspect
                                                         ? Math.round(width / Math.max(0.1, cardWrap.cachedAspect)) : height

                            // Aspect-matched snapshot frame
                            Item {
                                id: previewFrame
                                objectName: "recentsPreviewFrame"
                                anchors.centerIn: parent
                                width: Math.max(16, previewBox.fitW)
                                height: Math.max(16, previewBox.fitH)

                                Image {
                                    anchors.fill: parent
                                    visible: cardWrap.cachedThumb !== ""
                                    source: cardWrap.cachedThumb
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    smooth: true
                                    opacity: modelData.frozen ? 0.72 : 1.0
                                }
                            }

                            // Clean icon fallback when no snapshot is cached
                            Column {
                                visible: cardWrap.cachedThumb === ""
                                anchors.centerIn: parent
                                spacing: 6
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.icon || "apps"
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 34
                                    color: modelData.accent || Tokens.accent
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.frozen ? "Заморожено · 0% CPU" : "Нажмите, чтобы открыть"
                                    font.family: Tokens.fontBody
                                    font.pixelSize: 12
                                    color: Tokens.textMuted
                                }
                            }
                        }

                        // Bottom action bar: Split Primary / Split Secondary / Floating
                        Row {
                            id: actionRow
                            z: 5
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 12
                            anchors.rightMargin: 12
                            anchors.bottomMargin: 10
                            height: 38
                            spacing: 6
                            readonly property real bw: Math.floor((width - 12) / 3)

                            Rectangle {
                                width: parent.bw; height: 38; radius: Tokens.rXs
                                opacity: modelData.canSplit === false ? 0.42 : 1.0
                                color: spLTap.pressed ? Tokens.accentSoft : Tokens.surface2
                                border.width: 1; border.color: modelData.slot === "primary" ? Tokens.accent : Tokens.rim
                                Text {
                                    anchors.centerIn: parent
                                    text: recents.portrait ? "Сверху" : "Слева"
                                    font.family: Tokens.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                    color: Tokens.textPrimary
                                }
                                MouseArea {
                                    id: spLTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    enabled: modelData.canSplit !== false
                                    onClicked: recents.taskSplitRequested(modelData.id, "primary")
                                }
                            }

                            Rectangle {
                                width: parent.bw; height: 38; radius: Tokens.rXs
                                opacity: modelData.canSplit === false ? 0.42 : 1.0
                                color: spRTap.pressed ? Tokens.accentSoft : Tokens.surface2
                                border.width: 1; border.color: modelData.slot === "secondary" ? Tokens.accent : Tokens.rim
                                Text {
                                    anchors.centerIn: parent
                                    text: recents.portrait ? "Снизу" : "Справа"
                                    font.family: Tokens.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                    color: Tokens.textPrimary
                                }
                                MouseArea {
                                    id: spRTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    enabled: modelData.canSplit !== false
                                    onClicked: recents.taskSplitRequested(modelData.id, "secondary")
                                }
                            }

                            Rectangle {
                                width: parent.bw; height: 38; radius: Tokens.rXs
                                color: flTap.pressed ? Tokens.accentSoft : Tokens.surface2
                                border.width: 1; border.color: modelData.slot === "floating" ? Tokens.accent : Tokens.rim
                                Text {
                                    anchors.centerIn: parent
                                    text: "Окно"
                                    font.family: Tokens.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                    color: Tokens.textPrimary
                                }
                                MouseArea {
                                    id: flTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: recents.taskFloatingRequested(modelData.id)
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
