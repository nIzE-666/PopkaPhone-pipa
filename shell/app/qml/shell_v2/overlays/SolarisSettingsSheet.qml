// Solaris Monolith SolarisSettingsSheet (shell_v2/overlays z:40/4):
// Native 7-section Popka.Design + MonolithSurface settings overlay replacing Phase 1A LegacySettingsAdapter.
// Sections (1:1 parity with spec): network, screen, popkalink, appearance, battery, input, system.
// Strictly zero imports of ../desktop/*, Popka.Ui, Naomi.Ui, or QtQuick.Controls.
// Zero MonolithSurface/ShaderEffect inside Repeater or ListView delegates; integer font.pixelSize only.
import QtQuick
import Popka.Design

Item {
    id: sheet
    objectName: "solarisSettingsSheet"

    property bool open: false
    property string page: "screen"
    property QtObject legacySettings: null
    property QtObject shellBridge: null
    property string profileAppId: ""
    property bool portrait: width < height

    signal closed()
    signal openPowerMenuRequested()
    signal requestOneUiReboot()
    signal editHomeWidgetsRequested()

    function normalizeSection(s) {
        switch (String(s || "")) {
        case "network": case "wifi": case "bluetooth": case "vpn": return "network"
        case "screen": case "sound": return "screen"
        case "popkalink": case "display": case "second-display": case "screens": return "popkalink"
        case "appearance": case "wall": case "interface": case "lock": return "appearance"
        case "battery": case "health": return "battery"
        case "input": case "mouse": case "more": case "touch": case "pad": return "input"
        case "system": return "system"
        default: return "screen"
        }
    }

    readonly property string sectionId: normalizeSection(page)
    readonly property bool compact: width < 920
    readonly property real keyboardInset: (typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null)
                                          ? Math.max(0, naomiKeyboard.insetHeight) : 0
    readonly property bool phoneOk: typeof naomiPhone !== "undefined" && naomiPhone !== null && !!naomiPhone.available
    readonly property bool sysToolsOk: typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null
    readonly property bool displayOk: typeof naomiDisplay !== "undefined" && naomiDisplay !== null
    readonly property bool powerOk: typeof naomiPower !== "undefined" && naomiPower !== null
    readonly property bool solarisOk: typeof naomiSolaris !== "undefined" && naomiSolaris !== null
    readonly property bool bridgeOk: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge !== null
    readonly property bool rxOk: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null
    readonly property bool streamOk: typeof naomiStream !== "undefined" && naomiStream !== null

    property var visitedSections: ({ "screen": true })
    property int profileScrollRev: 0

    readonly property var sections: [
        { id: "network",    icon: "wifi",             title: "Сеть и VPN",      sub: "Wi-Fi, Bluetooth, pipa-mode" },
        { id: "screen",     icon: "display_settings", title: "Экран и звук",    sub: "Яркость, VRR, тёплый свет" },
        { id: "popkalink",  icon: "desktop_windows",  title: "PopkaLink",       sub: "2-й экран, зеркало, буфер" },
        { id: "appearance", icon: "palette",          title: "Внешний вид",     sub: "Ночь/День, блокировка, углы" },
        { id: "battery",    icon: "battery_full",     title: "Батарея",         sub: "Заряд, лимиты, здоровье" },
        { id: "input",      icon: "mouse",            title: "Ввод и жесты",    sub: "Клавиатура, тач, геймпад" },
        { id: "system",     icon: "tune",             title: "Система",         sub: "SM8250, HUD, профили, питание" }
    ]

    readonly property var currentMeta: {
        for (let i = 0; i < sections.length; ++i) {
            if (sections[i].id === sectionId)
                return sections[i]
        }
        return sections[1]
    }

    function openSection(sec) {
        page = normalizeSection(sec || "screen")
        markVisited(sectionId)
        open = true
        scroller.contentY = 0
        forceActiveFocus()
    }

    function focusAppProfile(appId) {
        if (appId)
            profileAppId = String(appId)
        ++profileScrollRev
        openSection("system")
    }

    function close() {
        if (!open)
            return
        open = false
        closed()
    }

    function markVisited(id) {
        if (!visitedSections[id]) {
            const next = Object.assign({}, visitedSections)
            next[id] = true
            visitedSections = next
        }
    }

    onSectionIdChanged: {
        markVisited(sectionId)
        scroller.contentY = 0
        const idx = sections.findIndex(s => s.id === sectionId)
        if (idx >= 0 && compact)
            Qt.callLater(() => topNavList.positionViewAtIndex(idx, ListView.Contain))
    }

    onOpenChanged: {
        if (open) {
            markVisited(sectionId)
            if (sysToolsOk)
                naomiSystemTools.refreshSystemInfo()
        }
    }

    visible: open
    focus: open

    Keys.onEscapePressed: (ev) => {
        close()
        ev.accepted = true
    }

    // ---------- Reusable Pure-Batched Settings Primitives (ZERO MonolithSurface!) ----------
    component SectionCard: Rectangle {
        id: card
        property string icon: "tune"
        property color iconColor: Tokens.accent
        property string title: ""
        property string subtitle: ""
        property string badge: ""
        property color badgeColor: Tokens.accent
        default property alias content: bodyColumn.data

        width: parent ? parent.width : 600
        implicitHeight: outerCol.implicitHeight + 32
        height: implicitHeight
        radius: Tokens.rMd
        color: Tokens.surface2
        border.width: 1
        border.color: Tokens.rim

        Column {
            id: outerCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 16
            spacing: 12

            Item {
                width: parent.width
                height: Math.max(38, headTextCol.implicitHeight)

                Row {
                    anchors.left: parent.left
                    anchors.right: badgeRect.visible ? badgeRect.left : parent.right
                    anchors.rightMargin: badgeRect.visible ? 10 : 0
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 10

                    Rectangle {
                        width: 36
                        height: 36
                        radius: Tokens.rSm
                        color: Tokens.surface1
                        border.width: 1
                        border.color: Tokens.rimSoft
                        anchors.verticalCenter: parent.verticalCenter

                        Text {
                            anchors.centerIn: parent
                            text: card.icon
                            font.family: Tokens.fontIcons
                            font.pixelSize: 19
                            color: card.iconColor
                        }
                    }

                    Column {
                        id: headTextCol
                        width: Math.max(80, parent.width - 46)
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2

                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: card.title
                            font.family: Tokens.fontBody
                            font.pixelSize: 15
                            font.weight: Font.Bold
                            color: Tokens.textPrimary
                        }
                        Text {
                            visible: card.subtitle !== ""
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: card.subtitle
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: Tokens.textSecondary
                        }
                    }
                }

                Rectangle {
                    id: badgeRect
                    visible: card.badge !== ""
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: 26
                    width: badgeLbl.implicitWidth + 18
                    radius: 13
                    color: Tokens.withAlpha(card.badgeColor, 0.16)
                    border.width: 1
                    border.color: Tokens.withAlpha(card.badgeColor, 0.45)

                    Text {
                        id: badgeLbl
                        anchors.centerIn: parent
                        text: card.badge
                        font.family: Tokens.fontMono
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        color: card.badgeColor
                    }
                }
            }

            Column {
                id: bodyColumn
                width: parent.width
                spacing: 10
            }
        }
    }

    component SettingRow: Item {
        id: rowItem
        property string title: ""
        property string subtitle: ""
        property bool divider: false
        default property alias control: ctrlWrap.data

        width: parent ? parent.width : 560
        implicitHeight: (divider ? 11 : 0) + Math.max(44, txtCol.implicitHeight, ctrlWrap.implicitHeight)
        height: implicitHeight

        Rectangle {
            visible: rowItem.divider
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 1
            color: Tokens.rimSoft
        }

        Item {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.topMargin: rowItem.divider ? 11 : 0
            anchors.bottom: parent.bottom

            Column {
                id: txtCol
                anchors.left: parent.left
                anchors.right: ctrlWrap.left
                anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                spacing: 2

                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: rowItem.title
                    font.family: Tokens.fontBody
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Tokens.textPrimary
                }
                Text {
                    visible: rowItem.subtitle !== ""
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: rowItem.subtitle
                    font.family: Tokens.fontBody
                    font.pixelSize: 12
                    color: Tokens.textSecondary
                }
            }

            Row {
                id: ctrlWrap
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
            }
        }
    }

    component SettingChip: Rectangle {
        id: chip
        property string text: ""
        property string icon: ""
        property bool active: false
        property bool danger: false
        property bool disabled: false
        signal clicked()

        height: 40
        width: chipRow.implicitWidth + (text !== "" ? 24 : 16)
        radius: Tokens.rSm
        opacity: disabled ? 0.45 : 1.0
        color: {
            if (danger) return chipTap.pressed && !disabled ? Tokens.danger : Tokens.dangerSoft
            if (active) return Tokens.accent
            return chipTap.pressed && !disabled ? Tokens.surface3 : Tokens.surface1
        }
        border.width: 1
        border.color: {
            if (danger) return Tokens.danger
            if (active) return Tokens.accent
            return Tokens.rim
        }

        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 6
            Text {
                visible: chip.icon !== ""
                text: chip.icon
                font.family: Tokens.fontIcons
                font.pixelSize: 17
                color: chip.danger ? (chipTap.pressed ? Tokens.accentText : Tokens.danger)
                     : chip.active ? Tokens.accentText : Tokens.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: chip.text !== ""
                text: chip.text
                font.family: Tokens.fontBody
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: chip.danger ? (chipTap.pressed ? Tokens.accentText : Tokens.danger)
                     : chip.active ? Tokens.accentText : Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        TapHandler {
            id: chipTap
            enabled: !chip.disabled
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(8)
                chip.clicked()
            }
        }
    }

    component SettingStepper: Row {
        id: stp
        property int value: 0
        property int from: 0
        property int to: 100
        property int step: 5
        property string unit: ""
        signal moved(int newValue)

        spacing: 6

        Rectangle {
            width: 36; height: 36; radius: Tokens.rXs
            color: decTap.pressed ? Tokens.surface3 : Tokens.surface1
            border.width: 1; border.color: Tokens.rim
            opacity: stp.value > stp.from ? 1.0 : 0.4
            Text { anchors.centerIn: parent; text: "remove"; font.family: Tokens.fontIcons; font.pixelSize: 18; color: Tokens.textPrimary }
            TapHandler {
                id: decTap
                enabled: stp.value > stp.from
                onTapped: stp.moved(Math.max(stp.from, stp.value - stp.step))
            }
        }

        Rectangle {
            height: 36
            width: Math.max(66, stpLbl.implicitWidth + 18)
            radius: Tokens.rXs
            color: Tokens.surface1
            border.width: 1; border.color: Tokens.rimSoft
            Text {
                id: stpLbl
                anchors.centerIn: parent
                text: stp.value + (stp.unit !== "" ? (" " + stp.unit) : "")
                font.family: Tokens.fontMono
                font.pixelSize: 12
                font.weight: Font.Bold
                color: Tokens.textPrimary
            }
        }

        Rectangle {
            width: 36; height: 36; radius: Tokens.rXs
            color: incTap.pressed ? Tokens.surface3 : Tokens.surface1
            border.width: 1; border.color: Tokens.rim
            opacity: stp.value < stp.to ? 1.0 : 0.4
            Text { anchors.centerIn: parent; text: "add"; font.family: Tokens.fontIcons; font.pixelSize: 18; color: Tokens.textPrimary }
            TapHandler {
                id: incTap
                enabled: stp.value < stp.to
                onTapped: stp.moved(Math.min(stp.to, stp.value + stp.step))
            }
        }
    }

    // ---------- Backdrop scrim ----------
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: sheet.close()
        }
    }

    // ---------- Main Monolith Settings Slab ----------
    Item {
        id: slab
        readonly property real topPad: Tokens.statusStripHeight + 12
        readonly property real botPad: Math.max(14, sheet.keyboardInset + 10)
        readonly property real availH: Math.max(320, sheet.height - topPad - botPad)
        width: sheet.compact ? (sheet.width - 24) : Math.min(1180, sheet.width - 48)
        height: Math.min(availH, sheet.compact ? availH : Math.max(540, Math.round(sheet.height * 0.88)))
        x: Math.round((sheet.width - width) * 0.5)
        y: Math.max(topPad, Math.round(sheet.height - botPad - height))

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rLg
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        // ---------- Wide Sidebar (landscape / >= 920 dp) ----------
        Rectangle {
            id: sidebar
            visible: !sheet.compact
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.margins: 14
            width: 264
            radius: Tokens.rMd
            color: Tokens.surface2
            border.width: 1
            border.color: Tokens.rimSoft

            Column {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12

                Row {
                    width: parent.width
                    spacing: 8
                    Column {
                        width: parent.width - 48
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            text: "Настройки"
                            font.family: Tokens.fontDisplay
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            color: Tokens.textPrimary
                        }
                        Text {
                            text: "Solaris Monolith · Pad 6"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: Tokens.textSecondary
                        }
                    }
                    Rectangle {
                        objectName: "settingsCloseBtn"
                        width: 40; height: 40; radius: Tokens.rSm
                        anchors.verticalCenter: parent.verticalCenter
                        color: closeSideTap.pressed ? Tokens.surface3 : Tokens.surface1
                        border.width: 1; border.color: Tokens.rim
                        Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 19; color: Tokens.textSecondary }
                        TapHandler { id: closeSideTap; onTapped: sheet.close() }
                    }
                }

                // Device quick telemetry pill
                Rectangle {
                    width: parent.width
                    height: 40
                    radius: Tokens.rSm
                    color: Tokens.surface1
                    border.width: 1
                    border.color: Tokens.rimSoft
                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        spacing: 8
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (sheet.phoneOk && naomiPhone.battery && naomiPhone.battery.charging)
                                  ? "battery_charging_full" : "battery_full"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 17
                            color: Tokens.ok
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (sheet.phoneOk && naomiPhone.battery ? naomiPhone.battery.percent : 0) + "% · "
                                  + (sheet.displayOk ? Math.round(naomiDisplay.refreshHz || 120) : 120) + " Гц"
                            font.family: Tokens.fontMono
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: Tokens.textPrimary
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: Tokens.isDay ? "· День" : "· Ночь"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: Tokens.accent
                        }
                    }
                }

                // Section navigation list (pure Rectangle delegates)
                Flickable {
                    width: parent.width
                    height: Math.max(120, parent.height - 108)
                    contentWidth: width
                    contentHeight: navCol.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: Tokens.flickDecel
                    maximumFlickVelocity: Tokens.flickMaxVelocity

                    Column {
                        id: navCol
                        width: parent.width
                        spacing: 6

                        Repeater {
                            model: sheet.sections
                            delegate: Rectangle {
                                required property var modelData
                                objectName: "settingsNav_" + modelData.id
                                readonly property bool sel: sheet.sectionId === modelData.id
                                width: navCol.width
                                height: 54
                                radius: Tokens.rSm
                                color: sel ? Tokens.accentSoft
                                     : navTap.pressed ? Tokens.surface3 : "transparent"
                                border.width: sel ? 1 : 0
                                border.color: sel ? Tokens.accentBorder : "transparent"

                                Rectangle {
                                    visible: sel
                                    x: 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 4
                                    height: 26
                                    radius: 2
                                    color: Tokens.accent
                                }

                                Row {
                                    anchors.left: parent.left; anchors.leftMargin: 14
                                    anchors.right: parent.right; anchors.rightMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 10

                                    Rectangle {
                                        width: 34; height: 34; radius: Tokens.rXs
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: sel ? Tokens.accent : Tokens.surface1
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.icon
                                            font.family: Tokens.fontIcons
                                            font.pixelSize: 18
                                            color: sel ? Tokens.accentText : Tokens.textSecondary
                                        }
                                    }

                                    Column {
                                        width: Math.max(60, parent.width - 44)
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 1
                                        Text {
                                            width: parent.width; elide: Text.ElideRight
                                            text: modelData.title
                                            font.family: Tokens.fontBody
                                            font.pixelSize: 14
                                            font.weight: sel ? Font.Bold : Font.DemiBold
                                            color: sel ? Tokens.textPrimary : Tokens.textSecondary
                                        }
                                        Text {
                                            width: parent.width; elide: Text.ElideRight
                                            text: modelData.sub
                                            font.family: Tokens.fontBody
                                            font.pixelSize: 11
                                            color: Tokens.textMuted
                                        }
                                    }
                                }

                                TapHandler {
                                    id: navTap
                                    onTapped: {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(8)
                                        sheet.page = modelData.id
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // ---------- Compact Top Pill Bar (portrait / < 920 dp) ----------
        Item {
            id: topNav
            visible: sheet.compact
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 14
            height: 92

            Row {
                id: compactHeader
                anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                height: 40
                spacing: 8
                Text {
                    width: parent.width - 48
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Настройки"
                    font.family: Tokens.fontDisplay
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }
                Rectangle {
                    width: 40; height: 40; radius: Tokens.rSm
                    color: closeCmpTap.pressed ? Tokens.surface3 : Tokens.surface2
                    border.width: 1; border.color: Tokens.rim
                    Text { anchors.centerIn: parent; text: "close"; font.family: Tokens.fontIcons; font.pixelSize: 19; color: Tokens.textSecondary }
                    TapHandler { id: closeCmpTap; onTapped: sheet.close() }
                }
            }

            ListView {
                id: topNavList
                anchors.left: parent.left; anchors.right: parent.right
                anchors.top: compactHeader.bottom; anchors.topMargin: 10
                height: 42
                orientation: ListView.Horizontal
                spacing: 8
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                flickDeceleration: Tokens.flickDecel
                maximumFlickVelocity: Tokens.flickMaxVelocity
                model: sheet.sections
                delegate: SettingChip {
                    required property var modelData
                    icon: modelData.icon
                    text: modelData.title
                    active: sheet.sectionId === modelData.id
                    onClicked: sheet.page = modelData.id
                }
            }
        }

        // ---------- Right Scrollable Detail Area ----------
        Flickable {
            id: scroller
            anchors.left: sheet.compact ? parent.left : sidebar.right
            anchors.right: parent.right
            anchors.top: sheet.compact ? topNav.bottom : parent.top
            anchors.bottom: parent.bottom
            anchors.leftMargin: 16
            anchors.rightMargin: 18
            anchors.topMargin: sheet.compact ? 8 : 16
            anchors.bottomMargin: 16
            contentWidth: width
            contentHeight: detailCol.implicitHeight + 28
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: Tokens.flickDecel
            maximumFlickVelocity: Tokens.flickMaxVelocity
            pixelAligned: true

            Column {
                id: detailCol
                width: Math.min(scroller.width, 800)
                x: Math.max(0, Math.round((scroller.width - width) * 0.5))
                spacing: 16

                // Active section header
                Column {
                    width: parent.width
                    spacing: 2
                    Text {
                        objectName: "settingsSectionTitle"
                        text: sheet.currentMeta.title
                        font.family: Tokens.fontDisplay
                        font.pixelSize: 24
                        font.weight: Font.Bold
                        color: Tokens.textPrimary
                    }
                    Text {
                        text: sheet.currentMeta.sub
                        font.family: Tokens.fontBody
                        font.pixelSize: 13
                        color: Tokens.textSecondary
                    }
                }

                // Lazy-cached 7 section Loaders
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["network"]
                    visible: sheet.sectionId === "network"
                    sourceComponent: networkPageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["screen"]
                    visible: sheet.sectionId === "screen"
                    sourceComponent: screenPageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["popkalink"]
                    visible: sheet.sectionId === "popkalink"
                    sourceComponent: popkalinkPageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["appearance"]
                    visible: sheet.sectionId === "appearance"
                    sourceComponent: appearancePageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["battery"]
                    visible: sheet.sectionId === "battery"
                    sourceComponent: batteryPageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["input"]
                    visible: sheet.sectionId === "input"
                    sourceComponent: inputPageComp
                }
                Loader {
                    width: detailCol.width
                    active: sheet.open && !!sheet.visitedSections["system"]
                    visible: sheet.sectionId === "system"
                    sourceComponent: systemPageComp
                }
            }
        }
    }

    // =========================================================================
    // SECTION 1: NETWORK (Wi-Fi, 4-arg BlueZ Pairing, VPN vpnActive, pipa-mode, pipa-tg-proxy)
    // =========================================================================
    Component {
        id: networkPageComp
        Column {
            id: netPage
            width: parent ? parent.width : 640
            spacing: 14

            property string wifiPassSsid: ""
            readonly property bool wifiOn: sheet.phoneOk && naomiPhone.wifi && !!naomiPhone.wifi.enabled
            readonly property bool btOn: sheet.phoneOk && naomiPhone.bluetooth && !!naomiPhone.bluetooth.powered
            readonly property bool vpnActive: sheet.sysToolsOk && !!naomiSystemTools.vpnActive

            function refreshNetwork() {
                if (wifiOn)
                    naomiPhone.wifi.call("Scan")
                if (sheet.sysToolsOk && naomiSystemTools.vpnAvailable)
                    naomiSystemTools.refreshVpn()
                if (sheet.bridgeOk) {
                    naomiTabletBridge.refreshMode()
                    naomiTabletBridge.refreshTgProxy()
                }
            }

            Component.onCompleted: if (visible) refreshNetwork()
            onVisibleChanged: {
                if (visible) refreshNetwork()
                else {
                    wifiPassSsid = ""
                    if (sheet.phoneOk && naomiPhone.bluetooth && naomiPhone.bluetooth.discovering)
                        naomiPhone.bluetooth.call("StopScan")
                }
            }

            // 1.1 Wi-Fi
            SectionCard {
                icon: netPage.wifiOn ? "wifi" : "wifi_off"
                iconColor: Tokens.cool
                title: "Wi-Fi"
                subtitle: (sheet.phoneOk ? Tokens.wifiSummary(naomiPhone.wifi) : "Нет службы")
                          + (sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.ip
                             ? (" · " + naomiSystemTools.sysInfo.ip) : "")
                badge: netPage.wifiOn ? (naomiPhone.wifi.state === "connected" ? "Подключено" : "Вкл") : "Выкл"
                badgeColor: netPage.wifiOn ? Tokens.ok : Tokens.textMuted

                SettingRow {
                    title: "Беспроводная сеть Wi-Fi"
                    subtitle: netPage.wifiOn ? "Поиск доступных сетей рядом" : "Включите, чтобы увидеть сети"
                    SettingChip {
                        visible: netPage.wifiOn
                        icon: "refresh"
                        text: "Поиск"
                        onClicked: naomiPhone.wifi.call("Scan")
                    }
                    MonolithSwitch {
                        checked: netPage.wifiOn
                        enabled: sheet.phoneOk
                        onToggled: (v) => naomiPhone.wifi.call("SetEnabled", [v])
                    }
                }

                Column {
                    visible: netPage.wifiOn
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: netPage.wifiOn ? ((naomiPhone.wifi.networks || []).slice(0, 10)) : []
                        delegate: Rectangle {
                            required property var modelData
                            width: parent.width
                            height: 50
                            radius: Tokens.rSm
                            color: modelData.active ? Tokens.accentSoft
                                 : wTap.pressed ? Tokens.surface3 : Tokens.surface1
                            border.width: 1
                            border.color: modelData.active ? Tokens.accent : Tokens.rimSoft

                            Row {
                                anchors.left: parent.left; anchors.leftMargin: 12
                                anchors.right: wStateLbl.left; anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 10
                                Text {
                                    text: modelData.secure ? "wifi_lock" : "wifi"
                                    font.family: Tokens.fontIcons
                                    font.pixelSize: 19
                                    color: modelData.active ? Tokens.accent : Tokens.cool
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                                Text {
                                    width: Math.max(40, parent.width - 30)
                                    elide: Text.ElideRight
                                    text: modelData.ssid || "(скрытая сеть)"
                                    font.family: Tokens.fontBody
                                    font.pixelSize: 14
                                    font.weight: modelData.active ? Font.Bold : Font.Medium
                                    color: Tokens.textPrimary
                                    anchors.verticalCenter: parent.verticalCenter
                                }
                            }

                            Text {
                                id: wStateLbl
                                anchors.right: parent.right; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.active ? "Отключить"
                                    : (modelData.known ? ("Сохр. · " + modelData.strength + "%") : (modelData.strength + "%"))
                                font.family: Tokens.fontMono
                                font.pixelSize: 12
                                color: modelData.active ? Tokens.textSecondary : Tokens.textMuted
                            }

                            TapHandler {
                                id: wTap
                                onTapped: {
                                    if (modelData.active)
                                        naomiPhone.wifi.call("Disconnect")
                                    else if (modelData.known || !modelData.secure)
                                        naomiPhone.wifi.call("Connect", [modelData.ssid, ""])
                                    else {
                                        netPage.wifiPassSsid = modelData.ssid
                                        Qt.callLater(() => {
                                            wifiPwdInput.forceActiveFocus()
                                            if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                                                naomiKeyboard.showManual()
                                        })
                                    }
                                }
                            }
                        }
                    }

                    // Inline WPA2/WPA3 password bar
                    Column {
                        visible: netPage.wifiPassSsid !== ""
                        width: parent.width
                        spacing: 6

                        Row {
                            width: parent.width
                            spacing: 8
                            Rectangle {
                                width: Math.max(120, parent.width - 172)
                                height: 44
                                radius: Tokens.rSm
                                color: Tokens.bg
                                border.width: 1
                                border.color: Tokens.accent

                                TextInput {
                                    id: wifiPwdInput
                                    anchors.fill: parent
                                    anchors.leftMargin: 12; anchors.rightMargin: 12
                                    verticalAlignment: TextInput.AlignVCenter
                                    echoMode: TextInput.Password
                                    color: Tokens.textPrimary
                                    font.family: Tokens.fontBody
                                    font.pixelSize: 14
                                    onAccepted: {
                                        if (text.length >= 8) {
                                            naomiPhone.wifi.call("Connect", [netPage.wifiPassSsid, text])
                                            text = ""
                                            netPage.wifiPassSsid = ""
                                            Qt.inputMethod.hide()
                                        }
                                    }
                                    Text {
                                        visible: wifiPwdInput.text.length === 0
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "Пароль для " + netPage.wifiPassSsid
                                        font: wifiPwdInput.font
                                        color: Tokens.textMuted
                                    }
                                }
                            }
                            SettingChip {
                                text: "Войти"
                                active: wifiPwdInput.text.length >= 8
                                disabled: wifiPwdInput.text.length < 8
                                onClicked: {
                                    if (wifiPwdInput.text.length >= 8) {
                                        naomiPhone.wifi.call("Connect", [netPage.wifiPassSsid, wifiPwdInput.text])
                                        wifiPwdInput.text = ""
                                        netPage.wifiPassSsid = ""
                                        Qt.inputMethod.hide()
                                    }
                                }
                            }
                            SettingChip {
                                icon: "close"
                                onClicked: {
                                    wifiPwdInput.text = ""
                                    netPage.wifiPassSsid = ""
                                    Qt.inputMethod.hide()
                                }
                            }
                        }
                        Text {
                            visible: wifiPwdInput.text.length > 0 && wifiPwdInput.text.length < 8
                            text: "Минимум 8 символов (WPA2/WPA3)"
                            font.family: Tokens.fontBody
                            font.pixelSize: 12
                            color: Tokens.warn
                        }
                    }
                }
            }

            // 1.2 Bluetooth (uses PhoneClient C++ 4-arg BlueZ pairing state machine)
            SectionCard {
                icon: netPage.btOn ? "bluetooth" : "bluetooth_disabled"
                iconColor: Tokens.accent
                title: "Bluetooth"
                subtitle: sheet.phoneOk ? Tokens.btSummary(naomiPhone.bluetooth) : "Нет службы"
                badge: netPage.btOn ? (naomiPhone.bluetooth.discovering ? "Поиск…" : "Вкл") : "Выкл"
                badgeColor: netPage.btOn ? Tokens.ok : Tokens.textMuted

                SettingRow {
                    title: "Адаптер Bluetooth"
                    subtitle: "Наушники, клавиатуры, мыши и геймпады"
                    SettingChip {
                        visible: netPage.btOn
                        icon: naomiPhone.bluetooth.discovering ? "stop" : "bluetooth_searching"
                        text: naomiPhone.bluetooth.discovering ? "Стоп" : "Поиск"
                        onClicked: naomiPhone.bluetooth.call(naomiPhone.bluetooth.discovering ? "StopScan" : "Scan")
                    }
                    MonolithSwitch {
                        checked: netPage.btOn
                        enabled: sheet.phoneOk
                        onToggled: (v) => naomiPhone.bluetooth.call("SetPowered", [v])
                    }
                }

                // 4-arg BlueZ Pairing confirmation / display card
                Rectangle {
                    visible: netPage.btOn && sheet.phoneOk && !!naomiPhone.btPairingActive
                    width: parent.width
                    height: btPairCol.implicitHeight + 24
                    radius: Tokens.rSm
                    color: Tokens.accentSoft
                    border.width: 1
                    border.color: Tokens.accent

                    Column {
                        id: btPairCol
                        x: 14; y: 12
                        width: parent.width - 28
                        spacing: 8
                        Text {
                            width: parent.width
                            wrapMode: Text.WordWrap
                            text: (naomiPhone.btPairingMode === "confirm"
                                   ? "Подтвердите код сопряжения на устройстве: "
                                   : "Введите этот код на устройстве: ")
                                  + (naomiPhone.btPairingDevice || naomiPhone.btPairingAddress || "")
                            font.family: Tokens.fontBody
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: Tokens.textPrimary
                        }
                        Text {
                            text: naomiPhone.btPairingPin || ""
                            font.family: Tokens.fontMono
                            font.pixelSize: 26
                            font.weight: Font.Bold
                            color: Tokens.accent
                        }
                        Row {
                            visible: naomiPhone.btPairingMode === "confirm"
                            spacing: 8
                            SettingChip {
                                active: true
                                icon: "check"
                                text: "Подтвердить"
                                onClicked: naomiPhone.confirmBtPairing(true)
                            }
                            SettingChip {
                                danger: true
                                icon: "close"
                                text: "Отклонить"
                                onClicked: naomiPhone.confirmBtPairing(false)
                            }
                        }
                    }
                }

                Column {
                    visible: netPage.btOn
                    width: parent.width
                    spacing: 8

                    Repeater {
                        model: netPage.btOn ? ((naomiPhone.bluetooth.devices || []).slice(0, 10)) : []
                        delegate: Rectangle {
                            required property var modelData
                            width: parent.width
                            height: 48
                            radius: Tokens.rSm
                            color: modelData.connected ? Tokens.accentSoft
                                 : btTap.pressed ? Tokens.surface3 : Tokens.surface1
                            border.width: 1
                            border.color: modelData.connected ? Tokens.accent : Tokens.rimSoft

                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 14
                                anchors.right: btLbl.left; anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: modelData.name || modelData.address || ""
                                font.family: Tokens.fontBody
                                font.pixelSize: 14
                                font.weight: modelData.connected ? Font.Bold : Font.Medium
                                color: Tokens.textPrimary
                            }
                            Text {
                                id: btLbl
                                anchors.right: parent.right; anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                text: modelData.busy ? "…"
                                    : (modelData.connected ? "Подключено" : (modelData.paired ? "Сохранено" : "Рядом"))
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: modelData.connected ? Tokens.ok : Tokens.textSecondary
                            }
                            TapHandler {
                                id: btTap
                                onTapped: {
                                    if (modelData.connected)
                                        naomiPhone.bluetooth.call("Disconnect", [modelData.address])
                                    else
                                        naomiPhone.bluetooth.call("Connect", [modelData.address])
                                }
                            }
                        }
                    }
                }
            }

            // 1.3 VPN, pipa-mode & pipa-tg-proxy
            SectionCard {
                icon: "shield"
                iconColor: Tokens.ok
                title: "VPN, pipa-mode и прокси"
                subtitle: (sheet.sysToolsOk && naomiSystemTools.vpnSummary)
                          ? naomiSystemTools.vpnSummary
                          : "Туннели VPN, сетевой режим pipa-mode и Telegram-прокси"
                badge: netPage.vpnActive ? "VPN активен" : "Без VPN"
                badgeColor: netPage.vpnActive ? Tokens.ok : Tokens.textMuted

                SettingRow {
                    visible: sheet.bridgeOk && naomiTabletBridge.modeAvailable
                    title: "Режим pipa-mode"
                    subtitle: sheet.bridgeOk ? ("Активен: " + naomiTabletBridge.modeLabel) : ""
                }

                Flow {
                    visible: sheet.bridgeOk && naomiTabletBridge.modeAvailable
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { id: "home", label: "Дома" },
                            { id: "away", label: "Вне дома" },
                            { id: "auto", label: "Авто" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.label
                            active: sheet.bridgeOk && naomiTabletBridge.modeSelected === modelData.id
                            disabled: !sheet.bridgeOk || naomiTabletBridge.modeBusy
                            onClicked: naomiTabletBridge.setSecurityMode(modelData.id)
                        }
                    }
                }

                SettingRow {
                    visible: sheet.bridgeOk
                    divider: sheet.bridgeOk && naomiTabletBridge.modeAvailable
                    title: "Telegram-прокси (pipa-tg-proxy)"
                    subtitle: sheet.bridgeOk && naomiTabletBridge.tgProxyError !== ""
                              ? naomiTabletBridge.tgProxyError
                              : (sheet.bridgeOk && naomiTabletBridge.tgProxyActive ? "Локальный SOCKS5 прокси запущен" : "Выключен")
                    MonolithSwitch {
                        checked: sheet.bridgeOk && naomiTabletBridge.tgProxyActive
                        enabled: sheet.bridgeOk && !naomiTabletBridge.tgProxyBusy
                        onToggled: naomiTabletBridge.toggleTgProxy()
                    }
                }

                Column {
                    visible: sheet.sysToolsOk && naomiSystemTools.vpnAvailable
                    width: parent.width
                    spacing: 8

                    Rectangle { width: parent.width; height: 1; color: Tokens.rimSoft }

                    Text {
                        visible: sheet.sysToolsOk && naomiSystemTools.vpnError !== ""
                        width: parent.width
                        wrapMode: Text.WordWrap
                        text: sheet.sysToolsOk ? naomiSystemTools.vpnError : ""
                        font.family: Tokens.fontBody
                        font.pixelSize: 12
                        color: Tokens.danger
                    }

                    Flow {
                        width: parent.width
                        spacing: 8
                        SettingChip {
                            icon: "refresh"
                            text: "Обновить VPN"
                            disabled: sheet.sysToolsOk && naomiSystemTools.busy
                            onClicked: naomiSystemTools.refreshVpn()
                        }
                        SettingChip {
                            visible: netPage.vpnActive
                            danger: true
                            icon: "vpn_key_off"
                            text: "Отключить VPN"
                            disabled: sheet.sysToolsOk && naomiSystemTools.busy
                            onClicked: naomiSystemTools.setVpn("")
                        }
                    }

                    Repeater {
                        model: sheet.sysToolsOk ? (naomiSystemTools.vpnProfiles || []) : []
                        delegate: Rectangle {
                            required property string modelData
                            readonly property bool isCur: netPage.vpnActive && naomiSystemTools.vpnActiveProfile === modelData
                            width: parent.width
                            height: 48
                            radius: Tokens.rSm
                            color: isCur ? Tokens.accentSoft : (vpTap.pressed ? Tokens.surface3 : Tokens.surface1)
                            border.width: 1
                            border.color: isCur ? Tokens.accent : Tokens.rimSoft

                            Text {
                                anchors.left: parent.left; anchors.leftMargin: 14
                                anchors.right: vpState.left; anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                elide: Text.ElideRight
                                text: modelData
                                font.family: Tokens.fontBody
                                font.pixelSize: 14
                                font.weight: isCur ? Font.Bold : Font.Medium
                                color: Tokens.textPrimary
                            }
                            Text {
                                id: vpState
                                anchors.right: parent.right; anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                text: isCur ? "Активен" : "Подключить"
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                font.weight: Font.Bold
                                color: isCur ? Tokens.ok : Tokens.accent
                            }
                            TapHandler {
                                id: vpTap
                                enabled: sheet.sysToolsOk && !naomiSystemTools.busy
                                onTapped: naomiSystemTools.setVpn(isCur ? "" : modelData)
                            }
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 2: SCREEN & SOUND (Brightness, Volume, Night Warmth, VRR, Rotation, Timeout)
    // =========================================================================
    Component {
        id: screenPageComp
        Column {
            width: parent ? parent.width : 640
            spacing: 14

            readonly property real nightWarmthVal: sheet.displayOk ? Number(naomiDisplay.nightWarmth || 0) : 0

            SectionCard {
                icon: "brightness_6"
                iconColor: Tokens.warn
                title: "Яркость, звук и тёплый фильтр"
                subtitle: "Дисплей 2880×1800 IPS LCD · 4 динамика Xiaomi Pad 6"

                MonolithSlider {
                    width: parent.width
                    icon: (sheet.powerOk && naomiPower.autoBrightness) ? "brightness_auto" : "brightness_6"
                    label: "Яркость"
                    value: sheet.powerOk ? naomiPower.brightness : 0.6
                    onIconClicked: if (sheet.powerOk) naomiPower.autoBrightness = !naomiPower.autoBrightness
                    onMoved: (v) => { if (sheet.powerOk) naomiPower.brightness = v }
                    onCommitted: (v) => { if (sheet.powerOk) naomiPower.brightness = v }
                }

                SettingRow {
                    title: "Автояркость"
                    subtitle: (sheet.powerOk && naomiPower.autoBrightness && naomiPower.ambientLux >= 0)
                              ? ("Датчик света: " + naomiPower.ambientLux + " лк")
                              : "Подстройка яркости по датчику освещённости"
                    MonolithSwitch {
                        checked: sheet.powerOk && naomiPower.autoBrightness
                        enabled: sheet.powerOk
                        onToggled: (v) => { if (sheet.powerOk) naomiPower.autoBrightness = v }
                    }
                }

                MonolithSlider {
                    width: parent.width
                    icon: !sheet.phoneOk ? "volume_off"
                        : naomiPhone.audio.muted ? "volume_off"
                        : naomiPhone.audio.volume > 50 ? "volume_up" : "volume_down"
                    label: "Громкость"
                    value: sheet.phoneOk ? (naomiPhone.audio.volume / 100.0) : 0
                    muted: sheet.phoneOk && naomiPhone.audio.muted
                    interactive: sheet.phoneOk
                    fillColor: Tokens.cool
                    onIconClicked: if (sheet.phoneOk) naomiPhone.audio.call("SetMuted", [!naomiPhone.audio.muted])
                    onMoved: (v) => {
                        if (!sheet.phoneOk) return
                        if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                        naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                    }
                    onCommitted: (v) => {
                        if (!sheet.phoneOk) return
                        if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                        naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                    }
                }

                MonolithSlider {
                    width: parent.width
                    icon: "nightlight"
                    label: Tokens.isDay ? "Тёплый свет (приглушён днём)" : "Ночной тёплый фильтр"
                    value: Math.min(1.0, nightWarmthVal / 0.60)
                    fillColor: Tokens.warn
                    onIconClicked: if (sheet.displayOk) naomiDisplay.setNightWarmth(nightWarmthVal > 0.03 ? 0.0 : 0.24)
                    onMoved: (v) => { if (sheet.displayOk) naomiDisplay.setNightWarmth(Math.round(v * 20) * 0.03) }
                    onCommitted: (v) => { if (sheet.displayOk) naomiDisplay.setNightWarmth(Math.round(v * 20) * 0.03) }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { v: 0.0, t: "Выкл" },
                            { v: 0.18, t: "Мягкий (30%)" },
                            { v: 0.36, t: "Ночной (60%)" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.t
                            active: Math.abs(nightWarmthVal - modelData.v) < 0.025
                            onClicked: if (sheet.displayOk) naomiDisplay.setNightWarmth(modelData.v)
                        }
                    }
                }
            }

            SectionCard {
                icon: "display_settings"
                iconColor: Tokens.cool
                title: "Частота VRR и ориентация"
                subtitle: "7 аппаратных режимов HWC2 (30 Гц — автоматический idle, 48–144 Гц — выбор)"
                badge: (sheet.displayOk ? Math.round(naomiDisplay.refreshHz || 120) : 120) + " Гц"
                badgeColor: Tokens.accent

                Flow {
                    visible: sheet.displayOk && naomiDisplay.selectableRefreshRates
                             && naomiDisplay.selectableRefreshRates.length > 0
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: sheet.displayOk ? (naomiDisplay.selectableRefreshRates || []) : []
                        delegate: SettingChip {
                            required property int modelData
                            text: modelData + " Гц"
                            active: sheet.displayOk && Math.round(naomiDisplay.baseRefreshHz || naomiDisplay.refreshHz) === modelData
                            onClicked: if (sheet.displayOk) naomiDisplay.setRefresh(modelData)
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Автоповорот экрана"
                    subtitle: "Поворачивать интерфейс по датчику ориентации"
                    MonolithSwitch {
                        checked: sheet.displayOk && naomiDisplay.autoRotate
                        enabled: sheet.displayOk
                        onToggled: (v) => { if (sheet.displayOk) naomiDisplay.autoRotate = v }
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { deg: 90,  label: "Альбом 90°",  icon: "stay_current_landscape" },
                            { deg: 270, label: "Альбом 270°", icon: "stay_current_landscape" },
                            { deg: 0,   label: "Портрет 0°",  icon: "stay_current_portrait" },
                            { deg: 180, label: "Портрет 180°", icon: "stay_current_portrait" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            icon: modelData.icon
                            text: modelData.label
                            active: sheet.displayOk && naomiDisplay.sceneRotation === modelData.deg
                            onClicked: {
                                if (!sheet.displayOk) return
                                if (typeof naomiDisplay.chooseOrientation === "function")
                                    naomiDisplay.chooseOrientation(modelData.deg)
                                else
                                    naomiDisplay.sceneRotation = modelData.deg
                            }
                        }
                    }
                }
            }

            SectionCard {
                icon: "touch_app"
                iconColor: Tokens.ok
                title: "Гашение экрана и тактильность"
                subtitle: "Таймер сна дисплея и виброотклик"

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [60, 180, 300, 600, 0]
                        delegate: SettingChip {
                            required property int modelData
                            text: modelData > 0 ? (Math.round(modelData / 60) + " мин") : "Никогда"
                            active: sheet.powerOk && naomiPower.screenTimeout === modelData
                            onClicked: if (sheet.powerOk) naomiPower.screenTimeout = modelData
                        }
                    }
                }

                SettingRow {
                    divider: true
                    visible: typeof naomiHaptics !== "undefined" && naomiHaptics !== null && !!naomiHaptics.available
                    title: "Виброотклик интерфейса"
                    subtitle: "Короткие тактильные импульсы при касании и жестах"
                    MonolithSwitch {
                        checked: typeof naomiHaptics !== "undefined" && naomiHaptics ? !!naomiHaptics.enabled : false
                        onToggled: (v) => { if (typeof naomiHaptics !== "undefined" && naomiHaptics) naomiHaptics.enabled = v }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 3: POPKALINK (2nd Display, win-mirror, Shared PC Clipboard)
    // =========================================================================
    Component {
        id: popkalinkPageComp
        Column {
            width: parent ? parent.width : 640
            spacing: 14

            readonly property bool rxConnected: sheet.rxOk && !!naomiDisplayRx.connected
            readonly property bool rxActive: sheet.rxOk && !!naomiDisplayRx.active

            SectionCard {
                icon: "desktop_windows"
                iconColor: Tokens.accent
                title: "Второй монитор Windows (PopkaLink)"
                subtitle: sheet.rxOk
                          ? (naomiDisplayRx.statusText || "USB (adb) или Wi-Fi 5 ГГц · до 120 к/с NV12")
                          : "Служба DisplayRx недоступна"
                badge: rxConnected ? (naomiDisplayRx.transportLabel + " · " + Math.round(naomiDisplayRx.fps || 0) + " Гц")
                     : rxActive ? "Ожидание ПК" : "Выкл"
                badgeColor: rxConnected ? Tokens.ok : (rxActive ? Tokens.warn : Tokens.textMuted)

                SettingRow {
                    title: "Приёмник второго экрана"
                    subtitle: rxConnected
                              ? ((naomiDisplayRx.videoWidth || 0) + "×" + (naomiDisplayRx.videoHeight || 0)
                                 + " · RTT " + Number(naomiDisplayRx.rttMs || 0).toFixed(1) + " мс · " + (naomiDisplayRx.codecName || "H.264"))
                              : "Принимает виртуальный монитор Windows с мультитачем и курсором"
                    SettingChip {
                        visible: rxActive
                        icon: "open_in_full"
                        text: "Открыть"
                        onClicked: {
                            sheet.close()
                            if (sheet.shellBridge && typeof sheet.shellBridge.openSecondDisplay === "function")
                                sheet.shellBridge.openSecondDisplay()
                        }
                    }
                    MonolithSwitch {
                        checked: rxActive
                        enabled: sheet.rxOk
                        onToggled: (v) => {
                            if (!sheet.rxOk) return
                            if (v) {
                                naomiDisplayRx.start()
                                sheet.close()
                                if (sheet.shellBridge && typeof sheet.shellBridge.openSecondDisplay === "function")
                                    sheet.shellBridge.openSecondDisplay()
                            } else {
                                naomiDisplayRx.stop()
                            }
                        }
                    }
                }

                Rectangle {
                    visible: sheet.rxOk && (naomiDisplayRx.pairingCode || "") !== ""
                    width: parent.width
                    height: rxPairCol.implicitHeight + 22
                    radius: Tokens.rSm
                    color: Tokens.accentSoft
                    border.width: 1
                    border.color: Tokens.accent

                    Column {
                        id: rxPairCol
                        x: 14; y: 11
                        width: parent.width - 28
                        spacing: 8
                        Text {
                            width: parent.width; wrapMode: Text.WordWrap
                            text: "Код сопряжения Wi-Fi (X25519 + AES-256-GCM)"
                            font.family: Tokens.fontBody; font.pixelSize: 13; font.weight: Font.Bold
                            color: Tokens.textPrimary
                        }
                        Text {
                            text: sheet.rxOk ? (naomiDisplayRx.pairingCode || "") : ""
                            font.family: Tokens.fontMono; font.pixelSize: 26; font.weight: Font.Bold
                            color: Tokens.accent
                        }
                        Row {
                            spacing: 8
                            SettingChip { active: true; icon: "check"; text: "Подтвердить"; onClicked: naomiDisplayRx.confirmPairing(true) }
                            SettingChip { danger: true; icon: "close"; text: "Отклонить"; onClicked: naomiDisplayRx.confirmPairing(false) }
                        }
                    }
                }

                SettingRow {
                    visible: sheet.rxOk
                    divider: true
                    title: "Звук Windows на динамики планшета"
                    subtitle: "Выводить аудиопоток ПК (48 кГц) на 4 динамика"
                    MonolithSwitch {
                        checked: sheet.rxOk && !!naomiDisplayRx.audioEnabled
                        onToggled: (v) => { if (sheet.rxOk) naomiDisplayRx.audioEnabled = v }
                    }
                }
            }

            SectionCard {
                icon: (sheet.streamOk && naomiStream.connected) ? "cast_connected" : "cast"
                iconColor: Tokens.cool
                title: "Трансляция pipa → ПК (win-mirror)"
                subtitle: !sheet.streamOk ? "Недоступно"
                        : !naomiStream.enabled ? "Служба трансляции выключена"
                        : naomiStream.connected
                          ? ("Подключён " + (naomiStream.viewer || "ПК") + " · " + Math.round(naomiStream.fps || 0) + " к/с")
                          : "Включено · ожидает подключения win-mirror"
                badge: (sheet.streamOk && naomiStream.connected) ? "В эфире"
                     : (sheet.streamOk && naomiStream.enabled) ? "Ждёт ПК" : "Выкл"
                badgeColor: (sheet.streamOk && naomiStream.connected) ? Tokens.ok : Tokens.textMuted

                SettingRow {
                    title: "Разрешить подключение win-mirror"
                    subtitle: "Передаёт экран планшета и принимает общую мышь/клавиатуру ПК"
                    MonolithSwitch {
                        checked: sheet.streamOk && !!naomiStream.enabled
                        enabled: sheet.streamOk
                        onToggled: (v) => { if (sheet.streamOk) naomiStream.enabled = v }
                    }
                }
            }

            SectionCard {
                icon: "content_paste_go"
                iconColor: Tokens.ok
                title: "Общий буфер обмена с ПК"
                subtitle: "Записей: " + (sheet.sysToolsOk && naomiSystemTools.clipboardHistory ? naomiSystemTools.clipboardHistory.length : 0)
                          + (sheet.sysToolsOk && naomiSystemTools.pcClipboardStatus ? (" · " + naomiSystemTools.pcClipboardStatus) : "")

                Flow {
                    width: parent.width
                    spacing: 8
                    SettingChip {
                        icon: "download"
                        text: "С ПК → Планшет"
                        disabled: !sheet.sysToolsOk || naomiSystemTools.pcClipboardBusy
                        onClicked: naomiSystemTools.pullPcClipboard()
                    }
                    SettingChip {
                        icon: "upload"
                        text: "Планшет → ПК"
                        disabled: !sheet.sysToolsOk || naomiSystemTools.pcClipboardBusy
                        onClicked: naomiSystemTools.pushPcClipboard("")
                    }
                    SettingChip {
                        icon: "delete_sweep"
                        text: "Очистить историю"
                        disabled: !sheet.sysToolsOk || !naomiSystemTools.clipboardHistory || naomiSystemTools.clipboardHistory.length === 0
                        onClicked: naomiSystemTools.clearClipboardHistory()
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 4: APPEARANCE (Night/Day Polarity, Bottom Corners, LockScreen, Motion, Clock, Widgets, Terminal)
    // =========================================================================
    Component {
        id: appearancePageComp
        Column {
            width: parent ? parent.width : 640
            spacing: 14

            // 4.1 Bipolar Night / Day Theme
            SectionCard {
                icon: Tokens.isDay ? "light_mode" : "dark_mode"
                iconColor: Tokens.accent
                title: "Полярность Solaris Monolith"
                subtitle: "Калибровано для 8-битного IPS LCD (8-bit IGN dithering + дневная клавиатура)"
                badge: Tokens.isDay ? "День" : "Ночь"
                badgeColor: Tokens.accent

                Row {
                    width: parent.width
                    spacing: 10

                    Rectangle {
                        objectName: "themeNightBtn"
                        width: Math.floor((parent.width - 10) * 0.5)
                        height: 76
                        radius: Tokens.rSm
                        color: !Tokens.isDay ? Tokens.accentSoft : Tokens.surface1
                        border.width: !Tokens.isDay ? 2 : 1
                        border.color: !Tokens.isDay ? Tokens.accent : Tokens.rim

                        Row {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 12
                            Rectangle {
                                width: 42; height: 42; radius: Tokens.rXs
                                anchors.verticalCenter: parent.verticalCenter
                                color: "#0E1014"
                                border.width: 1; border.color: "#47FFFFFF"
                                Text { anchors.centerIn: parent; text: "dark_mode"; font.family: Tokens.fontIcons; font.pixelSize: 20; color: "#F4F5F7" }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text { text: "Ночь"; font.family: Tokens.fontBody; font.pixelSize: 15; font.weight: Font.Bold; color: Tokens.textPrimary }
                                Text { text: "#0E1014 · Глубокий IPS"; font.family: Tokens.fontMono; font.pixelSize: 11; color: Tokens.textSecondary }
                            }
                        }
                        TapHandler {
                            onTapped: if (sheet.solarisOk) naomiSolaris.themePolarity = "dark"
                        }
                    }

                    Rectangle {
                        objectName: "themeDayBtn"
                        width: parent.width - Math.floor((parent.width - 10) * 0.5) - 10
                        height: 76
                        radius: Tokens.rSm
                        color: Tokens.isDay ? Tokens.accentSoft : Tokens.surface1
                        border.width: Tokens.isDay ? 2 : 1
                        border.color: Tokens.isDay ? Tokens.accent : Tokens.rim

                        Row {
                            anchors.fill: parent
                            anchors.margins: 14
                            spacing: 12
                            Rectangle {
                                width: 42; height: 42; radius: Tokens.rXs
                                anchors.verticalCenter: parent.verticalCenter
                                color: "#EFEAE2"
                                border.width: 1; border.color: "#2415181E"
                                Text { anchors.centerIn: parent; text: "light_mode"; font.family: Tokens.fontIcons; font.pixelSize: 20; color: "#15181E" }
                            }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text { text: "День"; font.family: Tokens.fontBody; font.pixelSize: 15; font.weight: Font.Bold; color: Tokens.textPrimary }
                                Text { text: "#EFEAE2 · Тёплая бумага"; font.family: Tokens.fontMono; font.pixelSize: 11; color: Tokens.textSecondary }
                            }
                        }
                        TapHandler {
                            onTapped: if (sheet.solarisOk) naomiSolaris.themePolarity = "light"
                        }
                    }
                }
            }

            // 4.2 Solaris Shell Behavior (Bottom Corners, Lock Screen, Motion, Clock)
            SectionCard {
                icon: "tune"
                iconColor: Tokens.cool
                title: "Оболочка и эргономика Solaris"
                subtitle: "Настройки сохраняются в ~/.config/naomi/solaris/shell.conf"

                SettingRow {
                    title: "Нижние углы для панелей (48×48 dp)"
                    subtitle: "Диагональный вызов шторки и панели управления большими пальцами"
                    MonolithSwitch {
                        objectName: "bottomCornersSwitch"
                        checked: sheet.solarisOk && naomiSolaris.bottomCornerPanels
                        enabled: sheet.solarisOk
                        onToggled: (v) => { if (sheet.solarisOk) naomiSolaris.bottomCornerPanels = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Экран блокировки при пробуждении"
                    subtitle: "Показывает часы, плеер и заголовки уведомлений (текст скрыт) до свайпа вверх"
                    MonolithSwitch {
                        objectName: "lockScreenSwitch"
                        checked: sheet.solarisOk && naomiSolaris.lockScreenEnabled
                        enabled: sheet.solarisOk
                        onToggled: (v) => { if (sheet.solarisOk) naomiSolaris.lockScreenEnabled = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Уменьшить анимации (Reduced Motion)"
                    subtitle: "Мгновенные переходы без пружин для максимальной резкости"
                    MonolithSwitch {
                        objectName: "reducedMotionSwitch"
                        checked: sheet.solarisOk && naomiSolaris.reducedMotion
                        enabled: sheet.solarisOk
                        onToggled: (v) => {
                            if (sheet.solarisOk)
                                naomiSolaris.reducedMotion = v
                            if (sheet.legacySettings && sheet.legacySettings.ui)
                                sheet.legacySettings.ui.reducedMotion = v
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "24-часовой формат времени"
                    subtitle: (sheet.solarisOk && naomiSolaris.clock24h) ? "Например: 19:30" : "Например: 7:30 PM"
                    MonolithSwitch {
                        objectName: "clock24hSwitch"
                        checked: sheet.solarisOk ? naomiSolaris.clock24h : true
                        enabled: sheet.solarisOk
                        onToggled: (v) => {
                            if (sheet.solarisOk)
                                naomiSolaris.clock24h = v
                            if (sheet.legacySettings && sheet.legacySettings.ui)
                                sheet.legacySettings.ui.clock24h = v
                        }
                    }
                }
            }

            // 4.3 HomeCanvas Widgets & Terminal
            SectionCard {
                icon: "widgets"
                iconColor: Tokens.ok
                title: "Холст виджетов и терминал"
                subtitle: "Активных виджетов: "
                          + ((typeof naomiWidgets !== "undefined" && naomiWidgets && naomiWidgets.items)
                             ? naomiWidgets.items.length : 0) + " / 16"

                SettingChip {
                    icon: "dashboard_customize"
                    text: "Редактировать виджеты на HomeCanvas"
                    onClicked: {
                        sheet.close()
                        sheet.editHomeWidgetsRequested()
                    }
                }

                SettingRow {
                    divider: true
                    visible: sheet.legacySettings !== null && sheet.legacySettings.term !== null
                    title: "Размер шрифта терминала"
                    subtitle: "Сохраняется в term.conf"
                    SettingStepper {
                        value: (sheet.legacySettings && sheet.legacySettings.term) ? sheet.legacySettings.term.fontSize : 15
                        from: 10; to: 26; step: 1; unit: "px"
                        onMoved: (v) => { if (sheet.legacySettings && sheet.legacySettings.term) sheet.legacySettings.term.fontSize = v }
                    }
                }

                Flow {
                    visible: sheet.legacySettings !== null && sheet.legacySettings.ui !== null
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { v: 0, t: "Спецклавиши: Авто" },
                            { v: 1, t: "Спецклавиши: Всегда" },
                            { v: 2, t: "Спецклавиши: Скрыть" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.t
                            active: sheet.legacySettings && sheet.legacySettings.ui
                                    && sheet.legacySettings.ui.extraKeysMode === modelData.v
                            onClicked: if (sheet.legacySettings && sheet.legacySettings.ui) sheet.legacySettings.ui.extraKeysMode = modelData.v
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 5: BATTERY (Level, Live Sample, Charge Limits w/ minUpper/backend F0216, Health)
    // =========================================================================
    Component {
        id: batteryPageComp
        Column {
            id: batPage
            width: parent ? parent.width : 640
            spacing: 14

            readonly property var ch: sheet.phoneOk ? naomiPhone.charge : null
            readonly property int level: (sheet.phoneOk && naomiPhone.battery) ? Number(naomiPhone.battery.percent || 0) : 0
            readonly property bool charging: sheet.phoneOk && naomiPhone.battery && !!naomiPhone.battery.charging
            property var sample: ({})
            property var health: ({})
            readonly property bool sampleKnown: sample && sample.batteryC !== undefined
            readonly property real tempC: sampleKnown ? Number(sample.batteryC) : 0
            readonly property bool healthReady: health && health.fullMah !== undefined
            readonly property int capPct: healthReady && health.designMah > 0
                                          ? Math.round(health.fullMah / health.designMah * 100) : 0
            readonly property int safeMinUpper: Math.max(50, (ch && ch.minUpper) ? Number(ch.minUpper) : 50)
            readonly property int safeUpper: Math.max(safeMinUpper, (ch && ch.upper) ? Number(ch.upper) : 80)
            readonly property int safeLower: Math.min((ch && ch.lower) ? Number(ch.lower) : 75, safeUpper - 5)
            readonly property string backendName: (ch && ch.backend) ? String(ch.backend) : "none"
            readonly property string profileId: (sheet.phoneOk && naomiPhone.perf && naomiPhone.perf.profile)
                                                ? String(naomiPhone.perf.profile)
                                                : (sheet.sysToolsOk ? (naomiSystemTools.powerProfile || "balanced") : "balanced")

            readonly property var modes: [
                { id: "daily",  name: "Каждый день", sub: "75–80% · бережно", up: 80 },
                { id: "dock",   name: "Только док",  sub: "45–55% · от сети", up: 55 },
                { id: "custom", name: "Своё",        sub: safeLower + "–" + safeUpper + "%", up: safeUpper },
                { id: "off",    name: "Без предела", sub: "до 100%", up: 100 }
            ].filter(m => m.id !== "dock" || !(safeMinUpper > m.up))

            function stateLabel() {
                const st = ch ? String(ch.state || "") : ""
                switch (st) {
                case "charging": return "Заряжается до " + (ch.stop || 100) + "%"
                case "holding": return "Удерживает " + level + "%"
                case "resting": return "Пауза до " + (ch.start || 75) + "%"
                case "hot": return "Пауза: перегрев батареи"
                case "full": return "До 100% один раз"
                case "calibrating": return "Калибровка батареи"
                case "draining": return "Снижение до " + (ch.stop || 80) + "%"
                case "short": return "Слабый кабель"
                default: return charging ? "Зарядка" : "От батареи"
                }
            }

            function refreshHealth() {
                if (!sheet.phoneOk) return
                naomiPhone.charge.call("Health", [], (h) => { batPage.health = h || ({}) })
            }

            Timer {
                interval: 2500
                running: sheet.open && batPage.visible && sheet.phoneOk
                repeat: true
                triggeredOnStart: true
                onTriggered: naomiPhone.battery.call("Sample", [], (s) => { batPage.sample = s || ({}) })
            }

            Component.onCompleted: if (visible) refreshHealth()
            onVisibleChanged: if (visible) refreshHealth()

            // 5.1 Charge summary
            SectionCard {
                icon: batPage.charging ? "battery_charging_full" : "battery_full"
                iconColor: batPage.tempC >= 40 ? Tokens.danger : Tokens.ok
                title: "Батарея · " + batPage.level + "%"
                subtitle: batPage.stateLabel() + " · контроллер: " + batPage.backendName
                badge: batPage.sampleKnown ? (batPage.tempC.toFixed(1) + " °C") : (batPage.level + "%")
                badgeColor: batPage.tempC >= 40 ? Tokens.danger : (batPage.tempC >= 35 ? Tokens.warn : Tokens.ok)

                Rectangle {
                    width: parent.width
                    height: 18
                    radius: 9
                    color: Tokens.surface1
                    border.width: 1
                    border.color: Tokens.rimSoft
                    clip: true

                    Rectangle {
                        height: parent.height
                        width: Math.max(18, Math.round(parent.width * Math.max(0, Math.min(1, batPage.level / 100.0))))
                        radius: 9
                        color: batPage.level <= 15 ? Tokens.danger : (batPage.charging ? Tokens.ok : Tokens.accent)
                    }
                }

                Grid {
                    width: parent.width
                    columns: batPage.width >= 520 ? 4 : 2
                    columnSpacing: 10
                    rowSpacing: 10
                    readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
                    Repeater {
                        model: (sheet.open && batPage.visible) ? [
                            { k: "Ток", v: batPage.sampleKnown ? (Math.round(batPage.sample.currentMa || 0) + " мА") : "—" },
                            { k: "Батарея", v: batPage.sampleKnown ? (batPage.tempC.toFixed(1) + " °C") : "—" },
                            { k: "Корпус", v: (sheet.phoneOk && naomiPhone.perf && naomiPhone.perf.skinTempC > 0) ? (naomiPhone.perf.skinTempC.toFixed(1) + " °C") : "—" },
                            { k: "CPU", v: (batPage.sampleKnown && batPage.sample.cpuC !== undefined) ? (Number(batPage.sample.cpuC).toFixed(1) + " °C") : "—" }
                        ] : []
                        delegate: Rectangle {
                            required property var modelData
                            width: parent.tileW
                            height: 56
                            radius: Tokens.rSm
                            color: Tokens.surface1
                            border.width: 1
                            border.color: Tokens.rimSoft
                            Column {
                                anchors.centerIn: parent
                                width: parent.width - 12
                                spacing: 2
                                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: modelData.v; font.family: Tokens.fontMono; font.pixelSize: 15; font.weight: Font.Bold; color: Tokens.textPrimary }
                                Text { width: parent.width; horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight; text: modelData.k; font.family: Tokens.fontBody; font.pixelSize: 11; color: Tokens.textSecondary }
                            }
                        }
                    }
                }
            }

            // 5.2 Charge Limits & Protection
            SectionCard {
                icon: "bolt"
                iconColor: Tokens.accent
                title: "Лимиты заряда и защита"
                subtitle: "Минимальный верхний порог: " + batPage.safeMinUpper + "%"

                Grid {
                    width: parent.width
                    columns: batPage.width >= 520 ? Math.min(4, batPage.modes.length) : 2
                    columnSpacing: 8
                    rowSpacing: 8
                    readonly property real cellW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
                    Repeater {
                        model: batPage.modes
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool sel: batPage.ch && batPage.ch.mode === modelData.id
                            width: parent.cellW
                            height: 62
                            radius: Tokens.rSm
                            color: sel ? Tokens.accentSoft : (cmTap.pressed ? Tokens.surface3 : Tokens.surface1)
                            border.width: sel ? 2 : 1
                            border.color: sel ? Tokens.accent : Tokens.rim
                            Column {
                                anchors.left: parent.left; anchors.right: parent.right
                                anchors.leftMargin: 12; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.name; font.family: Tokens.fontBody; font.pixelSize: 13; font.weight: Font.Bold; color: sel ? Tokens.accent : Tokens.textPrimary }
                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.sub; font.family: Tokens.fontBody; font.pixelSize: 11; color: Tokens.textSecondary }
                            }
                            TapHandler {
                                id: cmTap
                                enabled: batPage.ch !== null
                                onTapped: batPage.ch.call("SetMode", [modelData.id])
                            }
                        }
                    }
                }

                SettingRow {
                    visible: batPage.ch && batPage.ch.mode === "custom"
                    divider: true
                    title: "Заряжать до"
                    subtitle: "Верхний порог остановки заряда"
                    SettingStepper {
                        value: batPage.safeUpper
                        from: batPage.safeMinUpper; to: 100; step: 5; unit: "%"
                        onMoved: (v) => batPage.ch.call("SetLimits", [v, Math.min(batPage.safeLower, v - 5)])
                    }
                }

                SettingRow {
                    visible: batPage.ch && batPage.ch.mode === "custom"
                    divider: true
                    title: "Возобновлять ниже"
                    subtitle: "Нижний порог повторного старта заряда"
                    SettingStepper {
                        value: batPage.safeLower
                        from: 20; to: Math.max(25, batPage.safeUpper - 5); step: 5; unit: "%"
                        onMoved: (v) => batPage.ch.call("SetLimits", [batPage.safeUpper, v])
                    }
                }

                SettingChip {
                    visible: batPage.ch && batPage.ch.mode !== "off"
                    icon: "battery_charging_full"
                    text: (batPage.ch && batPage.ch.fullOnce) ? "До 100% один раз · Отменить" : "Зарядить до 100% один раз"
                    active: batPage.ch && !!batPage.ch.fullOnce
                    onClicked: if (batPage.ch) batPage.ch.call("ChargeFull", [!batPage.ch.fullOnce])
                }

                SettingRow {
                    divider: true
                    title: "Защита от перегрева (> 40 °C)"
                    subtitle: "Пауза заряда до остывания батареи до 37 °C"
                    MonolithSwitch {
                        checked: batPage.ch && !!batPage.ch.heat
                        enabled: batPage.ch !== null
                        onToggled: (v) => batPage.ch.call("SetOption", ["heat", v])
                    }
                }

                SettingRow {
                    divider: true
                    title: "Ежемесячная калибровка"
                    subtitle: "Полный цикл до 100% раз в месяц в прохладе"
                    MonolithSwitch {
                        checked: batPage.ch && !!batPage.ch.calibrate
                        enabled: batPage.ch !== null
                        onToggled: (v) => batPage.ch.call("SetOption", ["calibrate", v])
                    }
                }

                SettingRow {
                    divider: true
                    title: "Аккуратное выключение на 3%"
                    subtitle: "Защита от глубокого разряда аккумулятора"
                    MonolithSwitch {
                        checked: batPage.ch && !!batPage.ch.lowOff
                        enabled: batPage.ch !== null
                        onToggled: (v) => batPage.ch.call("SetOption", ["lowoff", v])
                    }
                }
            }

            // 5.3 Power profile & Battery health
            SectionCard {
                icon: "favorite"
                iconColor: Tokens.ok
                title: "Здоровье и профиль питания"
                subtitle: batPage.healthReady
                          ? (Math.round(batPage.health.fullMah) + " / " + Math.round(batPage.health.designMah)
                             + " мА·ч · " + (batPage.health.cycles || 0) + " циклов")
                          : "Профиль энергопотребления SM8250"
                badge: batPage.healthReady ? (batPage.capPct + "%") : Tokens.profileLabel(batPage.profileId)
                badgeColor: Tokens.ok

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { id: "eco", icon: "eco", label: "Эконом (60 Гц)" },
                            { id: "balanced", icon: "balance", label: "Баланс (120 Гц)" },
                            { id: "performance", icon: "rocket_launch", label: "Максимум (144 Гц)" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            icon: modelData.icon
                            text: modelData.label
                            active: batPage.profileId === modelData.id
                            onClicked: if (sheet.sysToolsOk) naomiSystemTools.setPowerProfile(modelData.id)
                        }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 6: INPUT & GESTURES (Keyboard, Touch/Gestures, Mouse, Trackpad, Gamepad -> legacy INI)
    // =========================================================================
    Component {
        id: inputPageComp
        Column {
            id: inPage
            width: parent ? parent.width : 640
            spacing: 14

            readonly property var cfg: sheet.legacySettings ? sheet.legacySettings.cfg : null
            readonly property var touchCfg: sheet.legacySettings ? sheet.legacySettings.touch : null
            readonly property var screenCfg: sheet.legacySettings ? sheet.legacySettings.screen : null
            readonly property var pad: sheet.legacySettings ? sheet.legacySettings.pad : null
            readonly property var pads: (typeof naomiGames !== "undefined" && naomiGames && naomiGames.gamepads) ? naomiGames.gamepads : []
            readonly property var games: (typeof naomiGames !== "undefined" && naomiGames && naomiGames.games) ? naomiGames.games : []

            readonly property var mousePresets: [
                { id: "precise", name: "Точно",  speed: 35, lines: 2, soft: 100, smooth: true, accel: 0, wheelAccel: false },
                { id: "normal",  name: "Обычно", speed: 50, lines: 3, soft: 130, smooth: true, accel: 1, wheelAccel: false },
                { id: "fast",    name: "Быстро", speed: 70, lines: 5, soft: 200, smooth: true, accel: 2, wheelAccel: true }
            ]

            function applyMousePreset(p) {
                if (!cfg) return
                cfg.speed = p.speed; cfg.lines = p.lines; cfg.soft = p.soft
                cfg.smooth = p.smooth; cfg.accel = p.accel; cfg.wheelAccel = p.wheelAccel
            }

            // 6.1 Touch, Gestures & Keyboard
            SectionCard {
                icon: "touch_app"
                iconColor: Tokens.cool
                title: "Жесты, сенсор и клавиатура"
                subtitle: (sheet.sysToolsOk && naomiSystemTools.hardwareKeyboard ? "Подключена физическая клавиатура" : "Сенсорный режим планшета")
                          + " · USB-C DP: " + (sheet.sysToolsOk && naomiSystemTools.externalDisplay ? "подключён" : "нет")

                SettingRow {
                    title: "Нижние углы для панелей (48×48 dp)"
                    subtitle: "Отключаются автоматически при открытой клавиатуре и блокировке"
                    MonolithSwitch {
                        checked: sheet.solarisOk && naomiSolaris.bottomCornerPanels
                        enabled: sheet.solarisOk
                        onToggled: (v) => { if (sheet.solarisOk) naomiSolaris.bottomCornerPanels = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Автопоказ экранной клавиатуры (IME)"
                    subtitle: "Поднимать клавиатуру при фокусе текстового поля"
                    MonolithSwitch {
                        checked: typeof naomiKeyboard !== "undefined" && naomiKeyboard ? !!naomiKeyboard.autoShow : false
                        enabled: typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null
                        onToggled: (v) => {
                            if (typeof naomiKeyboard !== "undefined" && naomiKeyboard && typeof naomiKeyboard.setAutoShow === "function")
                                naomiKeyboard.setAutoShow(v)
                        }
                    }
                }

                SettingRow {
                    divider: true
                    visible: inPage.screenCfg !== null
                    title: "Скорость прокрутки пальцем в Linux-приложениях"
                    subtitle: "Множитель свайпа в браузере, Telegram и редакторах"
                    SettingStepper {
                        value: (inPage.screenCfg && inPage.screenCfg.tabletTouchScrollPercent !== undefined)
                               ? inPage.screenCfg.tabletTouchScrollPercent : 100
                        from: 20; to: 180; step: 5; unit: "%"
                        onMoved: (v) => { if (inPage.screenCfg) inPage.screenCfg.tabletTouchScrollPercent = v }
                    }
                }
            }

            // 6.2 Mouse & Scroll (backwards-compatible desktop/mouse.conf)
            SectionCard {
                visible: inPage.cfg !== null
                icon: "mouse"
                iconColor: Tokens.accent
                title: "Мышь и колесо прокрутки"
                subtitle: "Обратно-совместимые параметры desktop/mouse.conf"
                badge: (inPage.cfg ? inPage.cfg.speed : 50) + "%"
                badgeColor: Tokens.accent

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: inPage.mousePresets
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.name
                            active: inPage.cfg !== null && inPage.cfg.speed === modelData.speed && inPage.cfg.accel === modelData.accel
                            onClicked: inPage.applyMousePreset(modelData)
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Скорость указателя"
                    subtitle: "Чувствительность курсора мыши"
                    SettingStepper {
                        value: inPage.cfg ? inPage.cfg.speed : 50
                        from: 10; to: 100; step: 5; unit: "%"
                        onMoved: (v) => { if (inPage.cfg) inPage.cfg.speed = v }
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [{ v: 0, t: "Ускорение: Выкл" }, { v: 1, t: "Мягкое" }, { v: 2, t: "Сильное" }]
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.t
                            active: inPage.cfg !== null && inPage.cfg.accel === modelData.v
                            onClicked: if (inPage.cfg) inPage.cfg.accel = modelData.v
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Естественное направление колеса"
                    subtitle: (inPage.cfg && inPage.cfg.natural) ? "Как пальцем на экране" : "Классическое направление"
                    MonolithSwitch {
                        checked: inPage.cfg ? !!inPage.cfg.natural : false
                        onToggled: (v) => { if (inPage.cfg) inPage.cfg.natural = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Плавная прокрутка колеса"
                    subtitle: "Экспоненциальное дотягивание страницы"
                    MonolithSwitch {
                        checked: inPage.cfg ? !!inPage.cfg.smooth : true
                        onToggled: (v) => { if (inPage.cfg) inPage.cfg.smooth = v }
                    }
                }
            }

            // 6.3 Trackpad (desktop/trackpad.conf)
            SectionCard {
                visible: inPage.touchCfg !== null
                icon: "trackpad_input"
                iconColor: Tokens.cool
                title: "Трекпад"
                subtitle: "Обратно-совместимые параметры desktop/trackpad.conf"

                SettingRow {
                    title: "Скорость трекпада"
                    SettingStepper {
                        value: inPage.touchCfg ? inPage.touchCfg.speed : 50
                        from: 10; to: 100; step: 5; unit: "%"
                        onMoved: (v) => { if (inPage.touchCfg) inPage.touchCfg.speed = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Нажатие касанием (Tap-to-click)"
                    MonolithSwitch {
                        checked: inPage.touchCfg ? !!inPage.touchCfg.tap : true
                        onToggled: (v) => { if (inPage.touchCfg) inPage.touchCfg.tap = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Защита от ладони (Palm rejection)"
                    MonolithSwitch {
                        checked: inPage.touchCfg ? !!inPage.touchCfg.palm : true
                        onToggled: (v) => { if (inPage.touchCfg) inPage.touchCfg.palm = v }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Щипок (Pinch-to-zoom)"
                    MonolithSwitch {
                        checked: inPage.touchCfg ? !!inPage.touchCfg.pinch : true
                        onToggled: (v) => { if (inPage.touchCfg) inPage.touchCfg.pinch = v }
                    }
                }
            }

            // 6.4 Gamepad (desktop/gamepad.conf)
            SectionCard {
                visible: inPage.pad !== null
                icon: "sports_esports"
                iconColor: Tokens.warn
                title: "Геймпад"
                subtitle: inPage.pads.length > 0 ? ("Подключён: " + inPage.pads.join(", ")) : "Геймпад не подключён"
                badge: inPage.pads.length > 0 ? "Активен" : "Нет"
                badgeColor: inPage.pads.length > 0 ? Tokens.ok : Tokens.textMuted

                Flow {
                    width: parent.width
                    spacing: 8
                    SettingChip {
                        text: "При подключении: Ничего"
                        active: inPage.pad && inPage.pad.appearGame === ""
                        onClicked: if (inPage.pad) inPage.pad.appearGame = ""
                    }
                    SettingChip {
                        text: "Последняя игра"
                        active: inPage.pad && inPage.pad.appearGame === "last"
                        onClicked: if (inPage.pad) inPage.pad.appearGame = "last"
                    }
                    Repeater {
                        model: inPage.games.slice(0, 6)
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.name || ""
                            active: inPage.pad && inPage.pad.appearGame === modelData.path
                            onClicked: if (inPage.pad) inPage.pad.appearGame = modelData.path
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Закрывать игру при отключении геймпада"
                    subtitle: "Через 3 секунды после пропажи контроллера"
                    MonolithSwitch {
                        checked: inPage.pad ? !!inPage.pad.goneClose : false
                        onToggled: (v) => { if (inPage.pad) inPage.pad.goneClose = v }
                    }
                }
            }
        }
    }

    // =========================================================================
    // SECTION 7: SYSTEM & ABOUT (SM8250, Device Info, Diagnostic HUD, Services, AppSceneProfile, Reboot/One UI)
    // =========================================================================
    Component {
        id: systemPageComp
        Column {
            id: sysPage
            width: parent ? parent.width : 640
            spacing: 14

            property string selectedProfileApp: sheet.profileAppId !== "" ? sheet.profileAppId : "telegram"

            Connections {
                target: sheet
                function onProfileScrollRevChanged() {
                    if (sheet.profileAppId !== "")
                        sysPage.selectedProfileApp = sheet.profileAppId
                }
            }

            readonly property var selectedProfile: (typeof naomiProfiles !== "undefined" && naomiProfiles)
                                                   ? (naomiProfiles.version, naomiProfiles.profileFor(sysPage.selectedProfileApp))
                                                   : null
            readonly property string profileId: (sheet.phoneOk && naomiPhone.perf && naomiPhone.perf.profile)
                                                ? String(naomiPhone.perf.profile)
                                                : (sheet.sysToolsOk ? (naomiSystemTools.powerProfile || "balanced") : "balanced")

            Component.onCompleted: if (visible && sheet.sysToolsOk) naomiSystemTools.refreshSystemInfo()
            onVisibleChanged: if (visible && sheet.sysToolsOk) naomiSystemTools.refreshSystemInfo()

            // 7.1 SM8250 Performance & Sleep
            SectionCard {
                icon: "speed"
                iconColor: Tokens.accent
                title: "Производительность SM8250"
                subtitle: (sheet.phoneOk && naomiPhone.perf && naomiPhone.perf.thermalLevel > 0)
                          ? ("Активна термозащита · уровень " + naomiPhone.perf.thermalLevel)
                          : "Частоты CPU/GPU, VRR и термоконтроль (39/42/45 °C)"
                badge: Tokens.profileLabel(sysPage.profileId)
                badgeColor: sysPage.profileId === "performance" ? Tokens.warn : Tokens.accent

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { id: "eco", icon: "eco", label: "Эконом" },
                            { id: "balanced", icon: "balance", label: "Баланс" },
                            { id: "performance", icon: "rocket_launch", label: "Максимум" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            icon: modelData.icon
                            text: modelData.label
                            active: sysPage.profileId === modelData.id
                            disabled: sheet.sysToolsOk && naomiSystemTools.systemBusy
                            onClicked: if (sheet.sysToolsOk) naomiSystemTools.setPowerProfile(modelData.id)
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Режим сервера (не засыпать)"
                    subtitle: "Сохраняет Wi-Fi и SSH при погашенном экране"
                    MonolithSwitch {
                        checked: sheet.phoneOk && naomiPhone.perf && !!naomiPhone.perf.stayAwake
                        enabled: sheet.sysToolsOk
                        onToggled: (v) => naomiSystemTools.setStayAwake(v)
                    }
                }

                SettingRow {
                    divider: true
                    title: "Глубокий сон (mem-suspend)"
                    subtitle: "Уход в mem-suspend от батареи без SSH/зарядки"
                    MonolithSwitch {
                        checked: sheet.phoneOk && naomiPhone.perf && !!naomiPhone.perf.deepSuspend
                        enabled: sheet.sysToolsOk
                        onToggled: (v) => naomiSystemTools.setDeepSuspend(v)
                    }
                }
            }

            // 7.2 About Device & SRE Diagnostic HUD
            SectionCard {
                icon: "tablet"
                iconColor: Tokens.cool
                title: "О планшете · Xiaomi Pad 6 (pipa)"
                subtitle: "PopkaPhone · Solaris Monolith (" + (sheet.solarisOk ? naomiSolaris.activeShellMode : "solaris") + ") · Слот _b"
                badge: (sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.ip)
                       ? naomiSystemTools.sysInfo.ip : "Нет IP"
                badgeColor: (sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.ip)
                            ? Tokens.ok : Tokens.textMuted

                Grid {
                    width: parent.width
                    columns: sysPage.width >= 440 ? 2 : 1
                    columnSpacing: 10
                    rowSpacing: 10
                    readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
                    Repeater {
                        model: [
                            { k: "CPU / Корпус", v: ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.cpuTemp) || "—")
                                                  + " / "
                                                  + ((sheet.phoneOk && naomiPhone.perf && naomiPhone.perf.skinTempC > 0)
                                                     ? naomiPhone.perf.skinTempC.toFixed(1)
                                                     : ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.skinTemp) || "—")) + " °C" },
                            { k: "ZRAM", v: ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.zramUsedMb) || 0)
                                            + " / " + ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.zramTotalMb) || 0) + " МБ" },
                            { k: "Диск свободно", v: ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.diskFreeGb) || "—")
                                                     + " / " + ((sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.diskTotalGb) || "—") + " ГБ" },
                            { k: "Ядро", v: (sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.kernel) || "4.19-pipa" }
                        ]
                        delegate: Rectangle {
                            required property var modelData
                            width: parent.tileW
                            height: 54
                            radius: Tokens.rSm
                            color: Tokens.surface1
                            border.width: 1
                            border.color: Tokens.rimSoft
                            Column {
                                anchors.left: parent.left; anchors.right: parent.right
                                anchors.leftMargin: 12; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.k; font.family: Tokens.fontBody; font.pixelSize: 11; color: Tokens.textSecondary }
                                Text { width: parent.width; elide: Text.ElideRight; text: modelData.v; font.family: Tokens.fontMono; font.pixelSize: 12; font.weight: Font.Bold; color: Tokens.textPrimary }
                            }
                        }
                    }
                }

                SettingRow {
                    divider: true
                    title: "Диагностический HUD (FPS / p95 / sync / render)"
                    subtitle: "Телеметрия 144 Гц поверх интерфейса (переопределяется NAOMI_HUD=1)"
                    MonolithSwitch {
                        objectName: "diagnosticHudSwitch"
                        checked: sheet.solarisOk && naomiSolaris.diagnosticHud
                        enabled: sheet.solarisOk
                        onToggled: (v) => { if (sheet.solarisOk) naomiSolaris.diagnosticHud = v }
                    }
                }

                SettingChip {
                    icon: "refresh"
                    text: "Обновить телеметрию"
                    disabled: !sheet.sysToolsOk || naomiSystemTools.systemBusy
                    onClicked: naomiSystemTools.refreshSystemInfo()
                }
            }

            // 7.3 Per-App Scene Profiles (AppSceneProfile)
            SectionCard {
                visible: typeof naomiProfiles !== "undefined" && naomiProfiles !== null
                icon: "app_settings_alt"
                iconColor: Tokens.accent
                title: "Профили приложений (VRR / Тач / Заморозка)"
                subtitle: "Индивидуальные переопределения для приложений"
                badge: (sysPage.selectedProfile && sysPage.selectedProfile.isCustom) ? "Свой" : "Авто"
                badgeColor: (sysPage.selectedProfile && sysPage.selectedProfile.isCustom) ? Tokens.accent : Tokens.cool

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: (typeof naomiProfiles !== "undefined" && naomiProfiles) ? (naomiProfiles.profiles || []) : []
                        delegate: SettingChip {
                            required property var modelData
                            icon: modelData.icon || "apps"
                            text: modelData.title || modelData.appId
                            active: sysPage.selectedProfileApp === modelData.appId
                            onClicked: sysPage.selectedProfileApp = modelData.appId
                        }
                    }
                }

                Column {
                    visible: sysPage.selectedProfile !== null
                    width: parent.width
                    spacing: 8

                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [
                                { id: "auto", label: "Тач: Авто" },
                                { id: "native", label: "Нативный тач" },
                                { id: "pointer", label: "Указатель + инерция" },
                                { id: "pointer-no-fling", label: "Указатель (без инерции)" }
                            ]
                            delegate: SettingChip {
                                required property var modelData
                                text: modelData.label
                                active: sysPage.selectedProfile && sysPage.selectedProfile.touchMode === modelData.id
                                onClicked: naomiProfiles.setOverride(sysPage.selectedProfileApp, { touchMode: modelData.id })
                            }
                        }
                    }

                    Flow {
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [
                                { hz: 0, label: "VRR: Система" },
                                { hz: 60, label: "60 Гц" },
                                { hz: 120, label: "120 Гц" },
                                { hz: 144, label: "144 Гц" }
                            ]
                            delegate: SettingChip {
                                required property var modelData
                                text: modelData.label
                                active: sysPage.selectedProfile && sysPage.selectedProfile.targetVrrHz === modelData.hz
                                onClicked: naomiProfiles.setOverride(sysPage.selectedProfileApp, { targetVrrHz: modelData.hz })
                            }
                        }
                    }

                    SettingRow {
                        divider: true
                        title: "Множитель скорости скролла"
                        subtitle: "Индивидуальная скорость прокрутки для выбранного приложения"
                        SettingStepper {
                            value: Math.round((sysPage.selectedProfile ? (sysPage.selectedProfile.scrollMultiplier || 1.0) : 1.0) * 100)
                            from: 20; to: 250; step: 10; unit: "%"
                            onMoved: (v) => naomiProfiles.setOverride(sysPage.selectedProfileApp, { scrollMultiplier: Math.round(v) / 100.0 })
                        }
                    }

                    SettingRow {
                        divider: true
                        title: "Не замораживать в фоне (Keep Awake)"
                        subtitle: "Отключает cgroup.freeze через 15 с после сворачивания"
                        MonolithSwitch {
                            checked: sysPage.selectedProfile ? !!sysPage.selectedProfile.keepAwake : false
                            onToggled: (v) => naomiProfiles.setOverride(sysPage.selectedProfileApp, { keepAwake: v })
                        }
                    }

                    SettingChip {
                        visible: sysPage.selectedProfile && !!sysPage.selectedProfile.isCustom
                        icon: "restart_alt"
                        text: "Сбросить профиль"
                        onClicked: naomiProfiles.resetOverride(sysPage.selectedProfileApp)
                    }
                }
            }

            // 7.4 Services, Maintenance & Power / One UI Reboot
            SectionCard {
                icon: "power_settings_new"
                iconColor: Tokens.warn
                title: "Службы, обслуживание и перезагрузка"
                subtitle: "NTP, очистка журнала и переключение в Android (One UI)"

                Repeater {
                    model: (sheet.sysToolsOk && naomiSystemTools.services) ? naomiSystemTools.services : []
                    delegate: SettingRow {
                        required property var modelData
                        required property int index
                        divider: index > 0
                        title: modelData.name || ""
                        subtitle: modelData.desc || ""
                        MonolithSwitch {
                            checked: !!modelData.active
                            enabled: sheet.sysToolsOk && !naomiSystemTools.systemBusy && !!modelData.controllable
                            onToggled: (v) => naomiSystemTools.toggleService(modelData.id, v)
                        }
                    }
                }

                SettingChip {
                    visible: sheet.sysToolsOk && !!naomiSystemTools.localSendAvailable
                    icon: "share"
                    text: "Открыть LocalSend (передача файлов по LAN)"
                    onClicked: {
                        sheet.close()
                        if (typeof naomiApps !== "undefined" && naomiApps && naomiSystemTools.localSendBin !== "")
                            naomiApps.run("localsend", naomiSystemTools.localSendBin,
                                          (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.scale : 2.0, [], false)
                        else
                            naomiSystemTools.launchLocalSend()
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: [
                            { tz: "Europe/Moscow", name: "Москва (+3)" },
                            { tz: "Asia/Yekaterinburg", name: "Екб (+5)" },
                            { tz: "Asia/Novosibirsk", name: "Нск (+7)" },
                            { tz: "Asia/Irkutsk", name: "Иркутск (+8)" },
                            { tz: "Asia/Yakutsk", name: "Якутск (+9)" },
                            { tz: "Asia/Vladivostok", name: "Владив. (+10)" }
                        ]
                        delegate: SettingChip {
                            required property var modelData
                            text: modelData.name
                            active: sheet.sysToolsOk && naomiSystemTools.sysInfo && naomiSystemTools.sysInfo.timezone === modelData.tz
                            disabled: !sheet.sysToolsOk || naomiSystemTools.systemBusy
                            onClicked: naomiSystemTools.setTimezone(modelData.tz)
                        }
                    }
                }

                Flow {
                    width: parent.width
                    spacing: 8
                    SettingChip {
                        icon: "sync"
                        text: "Синхронизировать NTP"
                        disabled: !sheet.sysToolsOk || naomiSystemTools.systemBusy
                        onClicked: naomiSystemTools.syncTime()
                    }
                    SettingChip {
                        icon: "cleaning_services"
                        text: "Очистить журнал (20 МБ)"
                        disabled: !sheet.sysToolsOk || naomiSystemTools.systemBusy
                        onClicked: naomiSystemTools.cleanJournal()
                    }
                    SettingChip {
                        objectName: "settingsPowerMenuBtn"
                        icon: "restart_alt"
                        text: "Питание / Перезагрузка"
                        onClicked: {
                            sheet.close()
                            sheet.openPowerMenuRequested()
                        }
                    }
                    SettingChip {
                        objectName: "settingsOneUiBtn"
                        visible: sheet.sysToolsOk && naomiSystemTools.androidAvailable
                        danger: true
                        icon: "android"
                        text: "В Android (One UI)"
                        onClicked: {
                            sheet.close()
                            sheet.requestOneUiReboot()
                        }
                    }
                }
            }
        }
    }
}
