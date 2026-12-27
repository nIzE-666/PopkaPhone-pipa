// Solaris Monolith AppSpaceSheet (shell_v2/overlays z:40/1):
// Thumb-reachable bottom sheet containing:
// - Top search input driving OmniSearchModel.resultsModel (calc, > cmd, open tasks, actions, files, apps)
// - Pinned/recent strip + saved Split pair (naomiAppCatalog.pinnedAndRecent)
// - Category filter chips (all | recent | linux | android)
// - 144 Hz batched GridView of AppIcon delegates (ZERO MonolithSurface/ShaderEffect in delegates!)
// - 1:1 lift above naomiKeyboard.insetHeight (F0569)
import QtQuick
import Popka.Design

Item {
    id: sheet
    property bool open: false
    property real reveal: 0.0
    property bool portrait: width < height
    property var openStates: ({})

    property alias searchText: searchInput.text
    readonly property real sheetBottomY: sheetCard.y + sheetCard.height

    signal closeRequested()
    signal launchAppRequested(string appId, string targetSlot)
    signal launchPairRequested(string primaryId, string secondaryId)
    signal omniResultActivated(var item, bool inSplit)

    readonly property real keyboardInset: (typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null)
                                          ? Math.max(0, naomiKeyboard.insetHeight) : 0
    readonly property bool searching: searchInput.text.trim() !== ""

    property string actionMenuAppId: ""
    property string actionMenuTitle: ""
    property bool actionMenuPinned: false
    property bool actionMenuCanSplit: true

    visible: reveal > 0.01
    focus: open

    onOpenChanged: {
        if (open) {
            actionMenuAppId = ""
            if (typeof naomiOmniSearch !== "undefined" && naomiOmniSearch)
                naomiOmniSearch.refreshFileIndex()
        } else {
            actionMenuAppId = ""
            searchInput.text = ""
            searchInput.focus = false
            if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                naomiAppCatalog.searchQuery = ""
            if (typeof naomiOmniSearch !== "undefined" && naomiOmniSearch)
                naomiOmniSearch.query = ""
        }
    }

    Keys.onEscapePressed: (ev) => {
        if (actionMenuAppId !== "") {
            actionMenuAppId = ""
        } else if (searchInput.text !== "") {
            searchInput.text = ""
        } else {
            closeRequested()
        }
        ev.accepted = true
    }

    // Scrim backdrop
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        opacity: Math.max(0, Math.min(1, sheet.reveal))

        MouseArea {
            anchors.fill: parent
            onClicked: sheet.closeRequested()
        }
    }

    // Bottom sheet slab — lifted 1:1 above naomiKeyboard.insetHeight (F0569)
    Item {
        id: sheetCard
        objectName: "appSpaceSheetCard"
        readonly property real maxH: Math.max(260, sheet.height - Tokens.statusStripHeight - sheet.keyboardInset - 28)
        readonly property real desiredH: sheet.portrait ? Math.min(maxH, sheet.height * 0.68)
                                                        : Math.min(maxH, Math.max(460, sheet.height * 0.66))
        width: sheet.portrait ? (sheet.width - 28) : Math.min(1080, sheet.width - 64)
        height: desiredH
        x: Math.round((sheet.width - width) * 0.5)
        y: Math.round(sheet.height - sheet.keyboardInset - height - 14 + (1.0 - sheet.reveal) * (height + 40))

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rSheet
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        // Top handle + swipe-down to dismiss
        Item {
            id: grabHandle
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 24

            Rectangle {
                anchors.centerIn: parent
                width: 44
                height: 4
                radius: 2
                color: Tokens.textMuted
            }

            DragHandler {
                target: null
                xAxis.enabled: false
                property real startY: 0
                onActiveChanged: {
                    if (active)
                        startY = centroid.position.y
                    else if ((centroid.position.y - startY) > 48)
                        sheet.closeRequested()
                }
            }
        }

        Column {
            id: bodyCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: grabHandle.bottom
            anchors.bottom: parent.bottom
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.bottomMargin: 16
            spacing: 12

            // Search bar (OmniSearch + AppCatalog filter)
            Rectangle {
                id: searchBox
                width: parent.width
                height: 46
                radius: Tokens.rSm
                color: Tokens.surface2
                border.width: 1
                border.color: searchInput.activeFocus ? Tokens.accent : Tokens.rim

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 14
                    anchors.rightMargin: 10
                    spacing: 10

                    Text {
                        text: "search"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 20
                        color: Tokens.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    TextInput {
                        id: searchInput
                        objectName: "appSpaceSearchInput"
                        width: Math.max(80, parent.width - 70)
                        anchors.verticalCenter: parent.verticalCenter
                        color: Tokens.textPrimary
                        selectionColor: Tokens.accentSoft
                        selectedTextColor: Tokens.textPrimary
                        font.family: Tokens.fontBody
                        font.pixelSize: 15
                        clip: true
                        onTextChanged: {
                            if (typeof naomiOmniSearch !== "undefined" && naomiOmniSearch)
                                naomiOmniSearch.query = text
                            if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                                naomiAppCatalog.searchQuery = text
                        }
                        Keys.onReturnPressed: {
                            if (sheet.searching && typeof naomiOmniSearch !== "undefined" && naomiOmniSearch
                                && naomiOmniSearch.results && naomiOmniSearch.results.length > 0) {
                                sheet.omniResultActivated(naomiOmniSearch.results[0], false)
                                sheet.closeRequested()
                            }
                        }

                        Text {
                            visible: searchInput.text.length === 0
                            anchors.verticalCenter: parent.verticalCenter
                            text: "Найти приложение, файл, расчёт (2+2*10) или > команда…"
                            font: searchInput.font
                            color: Tokens.textMuted
                            elide: Text.ElideRight
                            width: parent.width
                        }
                    }

                    Rectangle {
                        visible: searchInput.text.length > 0
                        width: 28
                        height: 28
                        radius: 14
                        anchors.verticalCenter: parent.verticalCenter
                        color: clearSearchTap.pressed ? Tokens.surface3 : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "close"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 17
                            color: Tokens.textSecondary
                        }
                        TapHandler {
                            id: clearSearchTap
                            onTapped: searchInput.text = ""
                        }
                    }
                }
            }

            // Long-press quick launch bar (Split / Freeform / Pin)
            Rectangle {
                visible: sheet.actionMenuAppId !== ""
                width: parent.width
                height: 48
                radius: Tokens.rSm
                color: Tokens.surface2
                border.width: 1
                border.color: Tokens.accentBorder
                clip: true

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: 14
                    anchors.right: actionBtnsRow.left
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: sheet.actionMenuTitle
                    font.family: Tokens.fontBody
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }

                Row {
                    id: actionBtnsRow
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    MonolithButton {
                        visible: sheet.actionMenuCanSplit
                        height: 36
                        accent: true
                        icon: "splitscreen_right"
                        text: "Split"
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: {
                            const id = sheet.actionMenuAppId
                            sheet.actionMenuAppId = ""
                            sheet.launchAppRequested(id, "split_secondary")
                            sheet.closeRequested()
                        }
                    }

                    MonolithButton {
                        height: 36
                        icon: "picture_in_picture_alt"
                        text: "Окно"
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: {
                            const id = sheet.actionMenuAppId
                            sheet.actionMenuAppId = ""
                            sheet.launchAppRequested(id, "freeform")
                            sheet.closeRequested()
                        }
                    }

                    MonolithButton {
                        height: 36
                        icon: "keep"
                        checked: sheet.actionMenuPinned
                        text: sheet.actionMenuPinned ? "Открепить" : "Закрепить"
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: {
                            const id = sheet.actionMenuAppId
                            sheet.actionMenuAppId = ""
                            if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                                naomiAppCatalog.togglePin(id)
                        }
                    }
                }
            }

            // Top pinned/recent + saved Split pair strip (visible when not searching)
            Flickable {
                visible: !sheet.searching && typeof naomiAppCatalog !== "undefined" && naomiAppCatalog
                         && naomiAppCatalog.pinnedAndRecent && naomiAppCatalog.pinnedAndRecent.length > 0
                width: parent.width
                height: 42
                contentWidth: pinnedRow.implicitWidth
                contentHeight: height
                flickableDirection: Flickable.HorizontalFlick
                boundsBehavior: Flickable.StopAtBounds
                clip: true

                Row {
                    id: pinnedRow
                    spacing: 8
                    anchors.verticalCenter: parent.verticalCenter

                    Repeater {
                        model: (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                               ? naomiAppCatalog.pinnedAndRecent : []
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool isPair: modelData.entryKind === "pair"
                            height: 38
                            width: prRow.implicitWidth + 20
                            radius: Tokens.rSm
                            color: prTap.pressed ? Tokens.surface3 : (isPair ? Tokens.accentSoft : Tokens.surface2)
                            border.width: 1
                            border.color: isPair ? Tokens.accentBorder : Tokens.rim

                            Row {
                                id: prRow
                                anchors.centerIn: parent
                                spacing: 7

                                Text {
                                    text: modelData.icon || (isPair ? "splitscreen_left" : "apps")
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 17
                                    color: isPair ? Tokens.accent : Tokens.cool
                                    anchors.verticalCenter: parent.verticalCenter
                                }

                                Text {
                                    text: modelData.title || modelData.appId || ""
                                    font.family: Tokens.fontBody
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    color: Tokens.textPrimary
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }

                            TapHandler {
                                id: prTap
                                onTapped: {
                                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                        naomiHaptics.tap(10)
                                    if (modelData.entryKind === "pair") {
                                        sheet.launchPairRequested(modelData.primaryId, modelData.secondaryId)
                                    } else {
                                        sheet.launchAppRequested(modelData.appId, "fullscreen")
                                    }
                                    sheet.closeRequested()
                                }
                                onLongPressed: {
                                    if (modelData.entryKind !== "pair" && typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(16)
                                        naomiAppCatalog.togglePin(modelData.appId)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Category filter tabs (hidden during search)
            Row {
                visible: !sheet.searching
                width: parent.width
                spacing: 8

                Repeater {
                    model: [
                        { id: "all",     label: "Все" },
                        { id: "recent",  label: "Недавние" },
                        { id: "linux",   label: "Linux" },
                        { id: "android", label: "Waydroid" }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool activeCat: (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                                                          ? (naomiAppCatalog.category === modelData.id) : (modelData.id === "all")
                        height: 32
                        width: catLbl.implicitWidth + 24
                        radius: 16
                        color: activeCat ? Tokens.textPrimary : (catTap.pressed ? Tokens.surface3 : Tokens.surface2)
                        border.width: 1
                        border.color: activeCat ? Tokens.textPrimary : Tokens.rim

                        Text {
                            id: catLbl
                            anchors.centerIn: parent
                            text: modelData.label
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: activeCat ? Tokens.bg : Tokens.textSecondary
                        }

                        TapHandler {
                            id: catTap
                            onTapped: {
                                if (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog)
                                    naomiAppCatalog.category = modelData.id
                            }
                        }
                    }
                }
            }

            // ---------- Catalog GridView (when search is empty) ----------
            GridView {
                id: appGrid
                visible: !sheet.searching
                width: parent.width
                height: Math.max(100, bodyCol.height - y)
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: Tokens.flickDecel
                maximumFlickVelocity: Tokens.flickMaxVelocity
                pixelAligned: true
                readonly property int cols: Math.max(4, Math.floor(width / 108))
                cellWidth: Math.floor(width / cols)
                cellHeight: 102
                model: (typeof naomiAppCatalog !== "undefined" && naomiAppCatalog) ? naomiAppCatalog.filteredModel : null

                delegate: Item {
                    id: gridCell
                    required property string appId
                    required property string title
                    required property string icon
                    required property string image
                    required property string tint
                    required property bool pinned
                    required property bool canSplit

                    width: appGrid.cellWidth
                    height: appGrid.cellHeight

                    AppIcon {
                        anchors.centerIn: parent
                        title: gridCell.title
                        icon: gridCell.icon
                        imageSource: gridCell.image
                        tint: gridCell.tint || Tokens.accent
                        pinned: gridCell.pinned
                        openState: sheet.openStates && sheet.openStates[gridCell.appId] ? sheet.openStates[gridCell.appId] : 0
                        showLabel: true
                        iconBoxSize: 54
                        onActivated: {
                            sheet.launchAppRequested(gridCell.appId, "fullscreen")
                            sheet.closeRequested()
                        }
                        onLongPressed: {
                            sheet.actionMenuAppId = gridCell.appId
                            sheet.actionMenuTitle = gridCell.title
                            sheet.actionMenuPinned = gridCell.pinned
                            sheet.actionMenuCanSplit = gridCell.canSplit
                        }
                    }
                }
            }

            // ---------- OmniSearch ListView (when searching) ----------
            ListView {
                id: omniList
                visible: sheet.searching
                width: parent.width
                height: Math.max(100, bodyCol.height - y)
                spacing: 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: Tokens.flickDecel
                maximumFlickVelocity: Tokens.flickMaxVelocity
                pixelAligned: true
                model: (typeof naomiOmniSearch !== "undefined" && naomiOmniSearch) ? naomiOmniSearch.resultsModel : null

                delegate: Rectangle {
                    id: resRow
                    required property string kind
                    required property string title
                    required property string subtitle
                    required property string icon
                    required property string accent
                    required property bool canSplit
                    required property var payload
                    required property var appType
                    required property var appId
                    required property var app
                    required property var pkg
                    required property var game

                    width: omniList.width
                    height: 58
                    radius: Tokens.rSm
                    color: rowTap.pressed ? Tokens.surface3 : Tokens.surface2
                    border.width: 1
                    border.color: Tokens.rim

                    function toItemMap() {
                        return {
                            kind: resRow.kind,
                            title: resRow.title,
                            subtitle: resRow.subtitle,
                            icon: resRow.icon,
                            accent: resRow.accent,
                            canSplit: resRow.canSplit,
                            payload: resRow.payload,
                            appType: resRow.appType,
                            appId: resRow.appId,
                            app: resRow.app,
                            pkg: resRow.pkg,
                            game: resRow.game
                        }
                    }

                    MouseArea {
                        id: rowTap
                        anchors.fill: parent
                        onClicked: {
                            sheet.omniResultActivated(resRow.toItemMap(), false)
                            sheet.closeRequested()
                        }
                    }

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 12
                        anchors.rightMargin: 12
                        spacing: 12

                        Rectangle {
                            width: 38
                            height: 38
                            radius: Tokens.rXs
                            anchors.verticalCenter: parent.verticalCenter
                            color: Tokens.surface1
                            border.width: 1
                            border.color: resRow.accent || Tokens.rim

                            Text {
                                anchors.centerIn: parent
                                text: resRow.icon || "apps"
                                font.family: Tokens.fontIcons
                                font.pixelSize: 20
                                color: resRow.accent || Tokens.accent
                            }
                        }

                        Column {
                            width: Math.max(80, parent.width - (resRow.canSplit ? 132 : 56))
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: resRow.title
                                font.family: Tokens.fontBody
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                                color: Tokens.textPrimary
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: resRow.subtitle
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                color: Tokens.textSecondary
                            }
                        }

                        Rectangle {
                            visible: resRow.canSplit
                            z: 5
                            width: 64
                            height: 34
                            radius: Tokens.rXs
                            anchors.verticalCenter: parent.verticalCenter
                            color: splitChipTap.pressed ? Tokens.accent : Tokens.accentSoft
                            border.width: 1
                            border.color: Tokens.accentBorder

                            Text {
                                anchors.centerIn: parent
                                text: "Split"
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: splitChipTap.pressed ? Tokens.accentText : Tokens.accent
                            }

                            MouseArea {
                                id: splitChipTap
                                anchors.fill: parent
                                preventStealing: true
                                onClicked: {
                                    sheet.omniResultActivated(resRow.toItemMap(), true)
                                    sheet.closeRequested()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
