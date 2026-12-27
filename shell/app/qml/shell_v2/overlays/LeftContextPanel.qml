// Solaris Monolith LeftContextPanel (shell_v2/overlays z:40/3):
// Anchored in the lower thumb-reachable zone on the left edge. Contains:
// 1. Collapsible Notifications (strictly capped at max 45% panel height in both orientations;
//    reads actual TabletStatusBridge keys title/body/timeText/app/appIcon;
//    resolves appId & emits notificationActivated BEFORE calling dismissNotification -> fixes F0570!).
// 2. Live MPRIS media player with album art & progress.
// 3. DropShelf pocket (type/filePath/thumb/payload + PC clipboard sync).
// Zero MonolithSurface or ShaderEffect inside Repeater/ListView delegates.
import QtQuick
import Popka.Design

Item {
    id: panel
    property bool open: false
    property real reveal: 0.0
    property bool portrait: width < height
    property bool dropHighlight: false
    property bool notificationsCollapsed: false

    readonly property real panelWidth: portrait ? Math.min(500, parent ? parent.width - 28 : 500) : 396
    readonly property real panelHeight: Math.min(
        Math.max(360, (parent ? parent.height : 900) - Tokens.statusStripHeight - 28),
        Math.max(460, Math.round((parent ? parent.height : 900) * 0.72)))
    readonly property real dropMaxX: portrait
        ? (Math.round(((parent ? parent.width : 900) + panelWidth) * 0.5) + 24)
        : (panelWidth + 24)

    signal closeRequested()
    signal notificationActivated(var notification, string resolvedAppId)
    signal openFileRequested(string path)
    signal openUrlRequested(string url)

    visible: reveal > 0.01

    readonly property var notifications: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                         ? naomiTabletBridge.notifications : []
    readonly property bool dnd: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                ? naomiTabletBridge.dnd : false
    readonly property bool hasMedia: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                     && naomiTabletBridge.hasMedia
    readonly property var dropItems: (typeof naomiDropShelf !== "undefined" && naomiDropShelf)
                                     ? naomiDropShelf.items : []

    onOpenChanged: {
        if (open && typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
            naomiTabletBridge.markAllRead()
        if (!open)
            dropHighlight = false
    }

    function activateNotification(notif) {
        if (!notif)
            return
        // F0570: copy payload and deliver BEFORE dismissNotification mutates the list.
        const payload = Object.assign({}, notif)
        const resolvedId = (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                           ? naomiAppCatalog.resolveAppId(String(payload.app || "")) : ""
        panel.notificationActivated(payload, resolvedId)
        if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && payload.id !== undefined)
            naomiTabletBridge.dismissNotification(payload.id)
    }

    // Scrim
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        opacity: Math.max(0, Math.min(1, panel.reveal))
        MouseArea {
            anchors.fill: parent
            onClicked: panel.closeRequested()
        }
    }

    // Lower-anchored left monolith slab
    Item {
        id: slab
        x: panel.portrait ? Math.round((parent.width - width) * 0.5) : 14
        y: Math.max(Tokens.statusStripHeight + 12, parent.height - height - 14)
        width: panel.panelWidth
        height: panel.panelHeight
        transform: Translate { x: (1.0 - panel.reveal) * -(slab.width + 28) }

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: panel.dropHighlight ? Tokens.accent : Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rLg
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        Item {
            anchors.fill: parent
            anchors.margins: 16

            // ---------- Header ----------
            Row {
                id: topHeader
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 40
                spacing: 6

                Text {
                    width: Math.max(80, parent.width - headerActions.width - 6)
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: "Контекст"
                    font.family: Tokens.fontDisplay
                    font.pixelSize: 19
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }

                Row {
                    id: headerActions
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Rectangle {
                        height: 36
                        width: dndRow.implicitWidth + 18
                        radius: Tokens.rSm
                        color: panel.dnd ? Tokens.warnSoft : Tokens.surface2
                        border.width: 1
                        border.color: panel.dnd ? Tokens.warn : Tokens.rim

                        Row {
                            id: dndRow
                            anchors.centerIn: parent
                            spacing: 4
                            Text {
                                text: panel.dnd ? "notifications_off" : "do_not_disturb_on"
                                font.family: Tokens.fontIcons
                                font.pixelSize: 16
                                color: panel.dnd ? Tokens.warn : Tokens.textSecondary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: "Тихо"
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: panel.dnd ? Tokens.warn : Tokens.textPrimary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        TapHandler {
                            onTapped: if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) naomiTabletBridge.dnd = !naomiTabletBridge.dnd
                        }
                    }

                    Rectangle {
                        width: 36
                        height: 36
                        radius: Tokens.rSm
                        color: closeTap.pressed ? Tokens.surface3 : Tokens.surface2
                        border.width: 1
                        border.color: Tokens.rim
                        Text {
                            anchors.centerIn: parent
                            text: "close"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 18
                            color: Tokens.textSecondary
                        }
                        TapHandler { id: closeTap; onTapped: panel.closeRequested() }
                    }
                }
            }

            // ---------- 1. Collapsible Notifications (strictly <= 45% of panelHeight) ----------
            Item {
                id: notifSection
                readonly property real maxSectionH: Math.floor(slab.height * 0.45)
                anchors.top: topHeader.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                height: panel.notificationsCollapsed ? 32 : Math.min(maxSectionH, Math.max(82, 32 + notifList.contentHeight + 8))

                Item {
                    id: notifHead
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 28

                    Text {
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        text: "УВЕДОМЛЕНИЯ (" + panel.notifications.length + ")"
                        font.family: Tokens.fontMono
                        font.pixelSize: 10
                        font.weight: Font.Bold
                        font.letterSpacing: 0.9
                        color: Tokens.textMuted
                    }

                    Row {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10

                        Text {
                            visible: panel.notifications.length > 0 && !panel.notificationsCollapsed
                            text: "Очистить"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            color: Tokens.accent
                            anchors.verticalCenter: parent.verticalCenter
                            MouseArea {
                                anchors.fill: parent
                                onClicked: if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) naomiTabletBridge.clearNotifications()
                            }
                        }

                        Text {
                            text: panel.notificationsCollapsed ? "expand_more" : "expand_less"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 18
                            color: Tokens.textSecondary
                            anchors.verticalCenter: parent.verticalCenter
                            MouseArea {
                                anchors.fill: parent
                                onClicked: panel.notificationsCollapsed = !panel.notificationsCollapsed
                            }
                        }
                    }
                }

                ListView {
                    id: notifList
                    objectName: "leftPanelNotifList"
                    visible: !panel.notificationsCollapsed
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: notifHead.bottom
                    anchors.topMargin: 4
                    anchors.bottom: parent.bottom
                    spacing: 7
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: Tokens.flickDecel
                    maximumFlickVelocity: Tokens.flickMaxVelocity
                    model: panel.notifications

                    delegate: Rectangle {
                        id: nRow
                        required property var modelData
                        objectName: "notifRowItem"
                        width: notifList.width
                        height: Math.max(58, nCol.implicitHeight + 18)
                        radius: Tokens.rSm
                        color: nTap.pressed ? Tokens.surface3 : Tokens.surface2
                        border.width: 1
                        border.color: (modelData.urgency >= 2) ? Tokens.accent : Tokens.rim

                        MouseArea {
                            id: nTap
                            anchors.fill: parent
                            onClicked: panel.activateNotification(nRow.modelData)
                        }

                        Row {
                            anchors.fill: parent
                            anchors.margins: 9
                            spacing: 9

                            Rectangle {
                                width: 32
                                height: 32
                                radius: Tokens.rXs
                                anchors.verticalCenter: parent.verticalCenter
                                color: Tokens.surface1
                                border.width: 1
                                border.color: Tokens.rimSoft
                                clip: true

                                Image {
                                    id: nImg
                                    anchors.fill: parent
                                    visible: (nRow.modelData.appIcon || "") !== "" && status === Image.Ready
                                    source: nRow.modelData.appIcon || ""
                                    sourceSize: Qt.size(64, 64)
                                    asynchronous: true
                                }
                                Text {
                                    anchors.centerIn: parent
                                    visible: !nImg.visible
                                    text: "notifications"
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 17
                                    color: Tokens.accent
                                }
                            }

                            Column {
                                id: nCol
                                width: Math.max(60, parent.width - 78)
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2

                                Row {
                                    width: parent.width
                                    spacing: 6
                                    Text {
                                        width: Math.max(40, parent.width - timeLbl.implicitWidth - 6)
                                        elide: Text.ElideRight
                                        text: (nRow.modelData.app || "Система") + (nRow.modelData.title ? (" · " + nRow.modelData.title) : "")
                                        font.family: Tokens.fontBody
                                        font.pixelSize: 13
                                        font.weight: Font.Bold
                                        color: Tokens.textPrimary
                                    }
                                    Text {
                                        id: timeLbl
                                        text: nRow.modelData.timeText || ""
                                        font.family: Tokens.fontMono
                                        font.pixelSize: 10
                                        color: Tokens.textMuted
                                    }
                                }

                                Text {
                                    visible: (nRow.modelData.body || "") !== ""
                                    width: parent.width
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    wrapMode: Text.WordWrap
                                    text: nRow.modelData.body || ""
                                    font.family: Tokens.fontBody
                                    font.pixelSize: 12
                                    color: Tokens.textSecondary
                                }
                            }

                            Rectangle {
                                width: 26
                                height: 26
                                radius: 8
                                z: 5
                                anchors.verticalCenter: parent.verticalCenter
                                color: dismissTap.pressed ? Tokens.dangerSoft : "transparent"
                                Text {
                                    anchors.centerIn: parent
                                    text: "close"
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 15
                                    color: Tokens.textMuted
                                }
                                MouseArea {
                                    id: dismissTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: {
                                        if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                            naomiTabletBridge.dismissNotification(nRow.modelData.id)
                                    }
                                }
                            }
                        }
                    }

                    Text {
                        visible: panel.notifications.length === 0
                        anchors.centerIn: parent
                        text: panel.dnd ? "Режим «Не беспокоить»" : "Нет новых уведомлений"
                        font.family: Tokens.fontBody
                        font.pixelSize: 13
                        color: Tokens.textMuted
                    }
                }
            }

            // ---------- 2. Live MPRIS Player ----------
            Rectangle {
                id: mediaCard
                visible: panel.hasMedia
                anchors.top: notifSection.bottom
                anchors.topMargin: visible ? 10 : 0
                anchors.left: parent.left
                anchors.right: parent.right
                height: visible ? 82 : 0
                radius: Tokens.rSm
                color: Tokens.surface2
                border.width: 1
                border.color: Tokens.rim

                Column {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 7

                    Row {
                        width: parent.width
                        spacing: 9

                        Rectangle {
                            width: 42
                            height: 42
                            radius: Tokens.rXs
                            color: Tokens.surface1
                            border.width: 1
                            border.color: Tokens.rimSoft
                            clip: true

                            Image {
                                id: mArt
                                anchors.fill: parent
                                visible: (naomiTabletBridge ? naomiTabletBridge.mediaArtUrl : "") !== "" && status === Image.Ready
                                source: naomiTabletBridge ? naomiTabletBridge.mediaArtUrl : ""
                                fillMode: Image.PreserveAspectCrop
                                sourceSize: Qt.size(84, 84)
                                asynchronous: true
                            }
                            Text {
                                anchors.centerIn: parent
                                visible: !mArt.visible
                                text: "music_note"
                                font.family: Tokens.fontIcons
                                font.pixelSize: 20
                                color: Tokens.accent
                            }
                        }

                        Column {
                            width: Math.max(60, parent.width - 154)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1

                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: naomiTabletBridge ? (naomiTabletBridge.mediaTitle || "Медиаплеер") : ""
                                font.family: Tokens.fontBody
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                color: Tokens.textPrimary
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: naomiTabletBridge ? (naomiTabletBridge.mediaArtist || naomiTabletBridge.mediaPlayerName || "MPRIS") : ""
                                font.family: Tokens.fontBody
                                font.pixelSize: 11
                                color: Tokens.textSecondary
                            }
                        }

                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4

                            Rectangle {
                                width: 30; height: 30; radius: 8
                                color: mpPrevTap.pressed ? Tokens.surface3 : Tokens.surface1
                                Text { anchors.centerIn: parent; text: "skip_previous"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.textPrimary }
                                TapHandler { id: mpPrevTap; onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaPrevious() }
                            }
                            Rectangle {
                                width: 34; height: 34; radius: 10
                                color: Tokens.accent
                                Text {
                                    anchors.centerIn: parent
                                    text: (naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"
                                    font.family: Tokens.fontIcons; font.pixelSize: 19; color: Tokens.accentText
                                }
                                TapHandler { onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaPlayPause() }
                            }
                            Rectangle {
                                width: 30; height: 30; radius: 8
                                color: mpNextTap.pressed ? Tokens.surface3 : Tokens.surface1
                                Text { anchors.centerIn: parent; text: "skip_next"; font.family: Tokens.fontIcons; font.pixelSize: 17; color: Tokens.textPrimary }
                                TapHandler { id: mpNextTap; onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaNext() }
                            }
                        }
                    }

                    // Track progress bar
                    Rectangle {
                        width: parent.width
                        height: 3
                        radius: 1.5
                        color: Tokens.surface3
                        Rectangle {
                            readonly property real ratio: (naomiTabletBridge && naomiTabletBridge.mediaLengthUs > 0)
                                ? Math.max(0, Math.min(1, naomiTabletBridge.mediaPositionUs / naomiTabletBridge.mediaLengthUs)) : 0
                            width: Math.round(parent.width * ratio)
                            height: parent.height
                            radius: 1.5
                            color: Tokens.accent
                        }
                    }
                }
            }

            // ---------- 3. DropShelf Pocket (always fills remaining space — never pushed off-screen!) ----------
            Rectangle {
                id: shelfBox
                anchors.top: mediaCard.bottom
                anchors.topMargin: 10
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                radius: Tokens.rSm
                color: Tokens.surface2
                border.width: 1
                border.color: panel.dropHighlight ? Tokens.accent : Tokens.rim

                Column {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Item {
                        id: shelfHead
                        width: parent.width
                        height: 26

                        Text {
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            text: "DROPSHELF · " + panel.dropItems.length + "/12"
                            font.family: Tokens.fontMono
                            font.pixelSize: 10
                            font.weight: Font.Bold
                            font.letterSpacing: 0.8
                            color: Tokens.textMuted
                        }

                        Row {
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 6

                            Rectangle {
                                height: 24; width: 46; radius: 7
                                color: pullTap.pressed ? Tokens.coolSoft : Tokens.surface1
                                border.width: 1; border.color: Tokens.rim
                                Text { anchors.centerIn: parent; text: "↓ ПК"; font.family: Tokens.fontMono; font.pixelSize: 10; font.weight: Font.Bold; color: Tokens.cool }
                                MouseArea { id: pullTap; anchors.fill: parent; onClicked: if (typeof naomiSystemTools !== "undefined" && naomiSystemTools) naomiSystemTools.pullPcClipboard() }
                            }

                            Rectangle {
                                height: 24; width: 46; radius: 7
                                color: pushTap.pressed ? Tokens.accentSoft : Tokens.surface1
                                border.width: 1; border.color: Tokens.rim
                                Text { anchors.centerIn: parent; text: "↑ ПК"; font.family: Tokens.fontMono; font.pixelSize: 10; font.weight: Font.Bold; color: Tokens.accent }
                                MouseArea { id: pushTap; anchors.fill: parent; onClicked: if (typeof naomiSystemTools !== "undefined" && naomiSystemTools) naomiSystemTools.pushPcClipboard("") }
                            }

                            Rectangle {
                                visible: panel.dropItems.length > 0
                                height: 24; width: 26; radius: 7
                                color: clrShelfTap.pressed ? Tokens.dangerSoft : Tokens.surface1
                                border.width: 1; border.color: Tokens.rim
                                Text { anchors.centerIn: parent; text: "delete_sweep"; font.family: Tokens.fontIcons; font.pixelSize: 14; color: Tokens.textSecondary }
                                MouseArea { id: clrShelfTap; anchors.fill: parent; onClicked: if (typeof naomiDropShelf !== "undefined" && naomiDropShelf) naomiDropShelf.clearUnpinned() }
                            }
                        }
                    }

                    ListView {
                        id: shelfList
                        width: parent.width
                        height: Math.max(60, parent.height - shelfHead.height - 8)
                        spacing: 6
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        flickDeceleration: Tokens.flickDecel
                        maximumFlickVelocity: Tokens.flickMaxVelocity
                        model: panel.dropItems

                        delegate: Rectangle {
                            id: dRow
                            required property var modelData
                            width: shelfList.width
                            height: 50
                            radius: Tokens.rXs
                            color: dTap.pressed ? Tokens.surface3 : Tokens.surface1
                            border.width: 1
                            border.color: modelData.pinned ? Tokens.accent : Tokens.rimSoft

                            MouseArea {
                                id: dTap
                                anchors.fill: parent
                                onClicked: {
                                    if (typeof naomiDropShelf !== "undefined" && naomiDropShelf)
                                        naomiDropShelf.copyToClipboard(dRow.modelData.id)
                                }
                            }

                            Row {
                                anchors.fill: parent
                                anchors.leftMargin: 8
                                anchors.rightMargin: 6
                                spacing: 8

                                Rectangle {
                                    width: 34; height: 34; radius: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: Tokens.surface2
                                    clip: true
                                    Image {
                                        visible: dRow.modelData.type === "image" && (dRow.modelData.thumb || "") !== ""
                                        anchors.fill: parent
                                        source: dRow.modelData.thumb || ""
                                        fillMode: Image.PreserveAspectCrop
                                        sourceSize: Qt.size(68, 68)
                                        asynchronous: true
                                    }
                                    Text {
                                        visible: dRow.modelData.type !== "image" || (dRow.modelData.thumb || "") === ""
                                        anchors.centerIn: parent
                                        text: dRow.modelData.type === "url" ? "link"
                                            : dRow.modelData.type === "file" ? "description" : "notes"
                                        font.family: Tokens.fontIcons; font.pixelSize: 17
                                        color: dRow.modelData.type === "url" ? Tokens.ok : Tokens.cool
                                    }
                                }

                                Column {
                                    width: Math.max(40, parent.width - 126)
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text {
                                        width: parent.width; elide: Text.ElideRight
                                        text: dRow.modelData.title || dRow.modelData.filePath || ""
                                        font.family: Tokens.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                        color: Tokens.textPrimary
                                    }
                                    Text {
                                        width: parent.width; elide: Text.ElideRight
                                        text: (dRow.modelData.source || "") + (dRow.modelData.filePath ? (" · " + dRow.modelData.filePath) : "")
                                        font.family: Tokens.fontBody; font.pixelSize: 11
                                        color: Tokens.textMuted
                                    }
                                }

                                Row {
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 2
                                    z: 5

                                    Rectangle {
                                        visible: dRow.modelData.type === "url" || dRow.modelData.type === "file" || dRow.modelData.type === "image"
                                        width: 26; height: 26; radius: 7
                                        color: openDropTap.pressed ? Tokens.okSoft : "transparent"
                                        Text { anchors.centerIn: parent; text: "open_in_new"; font.family: Tokens.fontIcons; font.pixelSize: 15; color: Tokens.ok }
                                        MouseArea {
                                            id: openDropTap
                                            anchors.fill: parent
                                            preventStealing: true
                                            onClicked: {
                                                panel.closeRequested()
                                                if (dRow.modelData.type === "url")
                                                    panel.openUrlRequested(String(dRow.modelData.payload || ""))
                                                else
                                                    panel.openFileRequested(String(dRow.modelData.filePath || ""))
                                            }
                                        }
                                    }
                                    Rectangle {
                                        width: 26; height: 26; radius: 7
                                        color: pinDropTap.pressed ? Tokens.accentSoft : "transparent"
                                        Text { anchors.centerIn: parent; text: "keep"; font.family: Tokens.fontIcons; font.pixelSize: 15; color: dRow.modelData.pinned ? Tokens.accent : Tokens.textMuted }
                                        MouseArea { id: pinDropTap; anchors.fill: parent; preventStealing: true; onClicked: if (typeof naomiDropShelf !== "undefined" && naomiDropShelf) naomiDropShelf.togglePin(dRow.modelData.id) }
                                    }
                                    Rectangle {
                                        width: 26; height: 26; radius: 7
                                        color: rmDropTap.pressed ? Tokens.dangerSoft : "transparent"
                                        Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 15; color: Tokens.textMuted }
                                        MouseArea { id: rmDropTap; anchors.fill: parent; preventStealing: true; onClicked: if (typeof naomiDropShelf !== "undefined" && naomiDropShelf) naomiDropShelf.removeItem(dRow.modelData.id) }
                                    }
                                }
                            }
                        }

                        Text {
                            visible: panel.dropItems.length === 0
                            anchors.centerIn: parent
                            text: panel.dropHighlight ? "Отпустите файлы сюда" : "Перетащите файлы или скопируйте текст"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: panel.dropHighlight ? Tokens.accent : Tokens.textMuted
                        }
                    }
                }
            }
        }
    }
}
