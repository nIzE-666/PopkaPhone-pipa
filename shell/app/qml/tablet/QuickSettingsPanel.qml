// Панель быстрых настроек «Прилив» (справа под статусом, ширина 432 dp в ландшафте / 520 dp в портрете).
// Оставляет видимыми часы слева и парящий док снизу!
// Содержит сетку 2×3 (Wi-Fi, Bluetooth, VPN, Режим pipa-mode, Профиль, USB-зеркало),
// 56 dp ползунки яркости и громкости, и раскрываемый блок «Ещё» (ночной фильтр, Гц,
// автоповорот, сон/режим сервера, Telegram-прокси, автоклавиатура, One UI).
import QtQuick
import Popka.Ui

Item {
    id: panel
    property bool open: false
    property real reveal: 0        // 0..1 driven by SpringValue in TabletShell
    property bool portrait: false
    property real nightFilter: 0.0
    property bool reducedMotion: false

    signal closeRequested()
    signal nightFilterEdited(real warmth)
    signal reducedMotionToggled()
    signal openSettingsSection(string section)
    signal openSecondDisplayRequested()
    signal screenOcrRequested()
    signal areaScreenshotRequested()
    signal bootOneUiRequested()

    property string detailSection: ""   // "" | "wifi" | "bt" | "vpn" | "mode" | "profile"
    property bool moreExpanded: false
    property string wifiPassSsid: ""
    property string btPairAddr: ""
    property string btPairName: ""
    property string btPairCode: ""
    property string btPairMode: ""   // "confirm" | "display" | ""

    Connections {
        target: naomiPhone.available ? naomiPhone.bluetooth : null
        function onBusSignal(name, args) {
            if (name !== "Pairing")
                return
            const addr = args.length > 0 ? String(args[0]) : ""
            const devName = args.length > 1 ? String(args[1]) : ""
            const code = args.length > 2 ? String(args[2]) : ""
            const mode = args.length > 3 ? String(args[3]) : ""
            if (mode === "confirm" || mode === "display") {
                panel.btPairAddr = addr
                panel.btPairName = devName || addr
                panel.btPairCode = code
                panel.btPairMode = mode
                if (panel.open)
                    panel.detailSection = "bt"
            } else if (addr === "" || addr === panel.btPairAddr) {
                panel.btPairAddr = ""
                panel.btPairName = ""
                panel.btPairCode = ""
                panel.btPairMode = ""
            }
        }
    }

    onOpenChanged: {
        if (open) {
            if (naomiSystemTools.vpnAvailable)
                naomiSystemTools.refreshVpn()
            if (naomiTabletBridge) {
                naomiTabletBridge.refreshMode()
                naomiTabletBridge.refreshTgProxy()
            }
        } else {
            detailSection = ""
            moreExpanded = false
            wifiPassSsid = ""
            wifiPwdInput.text = ""
            contentFlick.contentY = 0
            if (naomiPhone.available && naomiPhone.bluetooth.discovering)
                naomiPhone.bluetooth.call("StopScan")
        }
    }

    width: portrait ? Math.min(ThemePriliv.quickPanelPortraitWidth, parent ? parent.width - 32 : 520)
                    : ThemePriliv.quickPanelWidth
    height: Math.min(maxHeight, contentFlick.contentHeight + 40)
    property real maxHeight: 720

    visible: reveal > 0.01
    opacity: Math.max(0, Math.min(1, reveal))
    transform: Translate { y: (1 - panel.reveal) * -24 }

    readonly property bool wifiOn: naomiPhone.available && naomiPhone.wifi.enabled
    readonly property bool btOn: naomiPhone.available && naomiPhone.bluetooth.powered
    readonly property string profileId: (naomiPhone.available && naomiPhone.perf.profile)
                                        ? naomiPhone.perf.profile
                                        : (naomiSystemTools.powerProfile || "balanced")
    readonly property bool vpnActive: {
        if (naomiSystemTools.vpnActiveProfile !== "")
            return true
        const s = (naomiSystemTools.vpnStatus || "").toLowerCase()
        return s !== "" && !s.includes("off") && !s.includes("выкл") && !s.includes("inactive") && !s.includes("not running")
    }
    readonly property bool rxConnected: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.connected
    readonly property string mirrorSubtitle: {
        if (!naomiStream.enabled) return "2-й экран ПК"
        if (naomiStream.connected) {
            const via = naomiStream.route === "cable" ? "USB" : (naomiStream.route === "wifi" ? "Wi-Fi" : "Сеанс")
            return "Зеркало · " + via
        }
        return "Открыть 2-й экран"
    }

    // Блокируем прохождение тапов на фон
    MouseArea { anchors.fill: parent }

    PrilivSurface {
        anchors.fill: parent
        radius: ThemePriliv.radiusCard
        fillColor: ThemePriliv.glassPanel
        elevated: true
    }

    Flickable {
        id: contentFlick
        anchors.fill: parent
        anchors.margins: 20
        contentWidth: width
        contentHeight: mainCol.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        flickDeceleration: ThemePriliv.flickDecel
        maximumFlickVelocity: ThemePriliv.flickMaxVelocity
        pixelAligned: true
        clip: true

        Column {
            id: mainCol
            width: contentFlick.width
            spacing: 14

            // ---------- Шапка ----------
            Row {
                width: parent.width
                spacing: 8

                Text {
                    width: parent.width - 56
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Центр управления"
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: 20
                    font.weight: Font.Bold
                    color: ThemePriliv.textPrimary
                }

                Rectangle {
                    width: ThemePriliv.tapMin
                    height: 40
                    radius: 14
                    color: gearTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: ThemePriliv.rimColor
                    Text {
                        anchors.centerIn: parent
                        text: "settings"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 21
                        color: ThemePriliv.textPrimary
                    }
                    TapHandler {
                        id: gearTap
                        onTapped: {
                            panel.closeRequested()
                            panel.openSettingsSection("screen")
                        }
                    }
                }
            }

            // ---------- Сетка 2×3 основных плиток ----------
            Grid {
                id: tileGrid
                width: parent.width
                columns: 2
                columnSpacing: 12
                rowSpacing: 12
                readonly property real tileW: Math.floor((width - columnSpacing) / 2)

                // 1. Wi-Fi
                ControlTile {
                    width: tileGrid.tileW
                    icon: panel.wifiOn ? "wifi" : "wifi_off"
                    title: "Wi-Fi"
                    subtitle: ThemePriliv.wifiSummary(naomiPhone.wifi)
                    active: panel.wifiOn
                    unavailable: !naomiPhone.available
                    expandable: true
                    expanded: panel.detailSection === "wifi"
                    onActivated: naomiPhone.wifi.call("SetEnabled", [!panel.wifiOn])
                    onDetailsRequested: {
                        panel.detailSection = panel.detailSection === "wifi" ? "" : "wifi"
                        if (panel.detailSection === "wifi" && panel.wifiOn)
                            naomiPhone.wifi.call("Scan")
                    }
                }

                // 2. Bluetooth
                ControlTile {
                    width: tileGrid.tileW
                    icon: panel.btOn ? "bluetooth" : "bluetooth_disabled"
                    title: "Bluetooth"
                    subtitle: ThemePriliv.btSummary(naomiPhone.bluetooth)
                    active: panel.btOn
                    unavailable: !naomiPhone.available
                    expandable: true
                    expanded: panel.detailSection === "bt"
                    onActivated: naomiPhone.bluetooth.call("SetPowered", [!panel.btOn])
                    onDetailsRequested: {
                        panel.detailSection = panel.detailSection === "bt" ? "" : "bt"
                        if (panel.detailSection === "bt" && panel.btOn)
                            naomiPhone.bluetooth.call("Scan")
                    }
                }

                // 3. VPN
                ControlTile {
                    width: tileGrid.tileW
                    icon: "vpn_key"
                    title: "VPN"
                    subtitle: !naomiSystemTools.vpnAvailable ? "Недоступно"
                            : naomiSystemTools.vpnError !== "" ? "Ошибка"
                            : panel.vpnActive ? "Подключён" : "Выкл"
                    active: panel.vpnActive
                    busy: naomiSystemTools.busy
                    danger: naomiSystemTools.vpnError !== ""
                    unavailable: !naomiSystemTools.vpnAvailable
                    expandable: true
                    expanded: panel.detailSection === "vpn"
                    onActivated: {
                        if (panel.vpnActive)
                            naomiSystemTools.setVpn("")
                        else if (naomiSystemTools.vpnProfiles.length === 1)
                            naomiSystemTools.setVpn(naomiSystemTools.vpnProfiles[0])
                        else
                            panel.detailSection = panel.detailSection === "vpn" ? "" : "vpn"
                    }
                    onDetailsRequested: {
                        panel.detailSection = panel.detailSection === "vpn" ? "" : "vpn"
                        if (panel.detailSection === "vpn")
                            naomiSystemTools.refreshVpn()
                    }
                }

                // 4. Режим безопасности (pipa-mode: Дома / Вне дома / Авто)
                ControlTile {
                    width: tileGrid.tileW
                    icon: "shield"
                    title: "Режим"
                    subtitle: naomiTabletBridge ? naomiTabletBridge.modeLabel : "Нет данных"
                    active: naomiTabletBridge && naomiTabletBridge.modeAvailable && naomiTabletBridge.modeEffective === "away"
                    busy: naomiTabletBridge ? naomiTabletBridge.modeBusy : false
                    danger: naomiTabletBridge ? naomiTabletBridge.modeError !== "" : false
                    unavailable: !naomiTabletBridge || !naomiTabletBridge.modeAvailable
                    expandable: true
                    expanded: panel.detailSection === "mode"
                    onActivated: if (naomiTabletBridge) naomiTabletBridge.cycleSecurityMode()
                    onDetailsRequested: panel.detailSection = panel.detailSection === "mode" ? "" : "mode"
                }

                // 5. Профиль питания (Эконом / Баланс / Максимум)
                ControlTile {
                    width: tileGrid.tileW
                    icon: panel.profileId === "eco" ? "eco"
                        : panel.profileId === "performance" ? "rocket_launch" : "balance"
                    title: ThemePriliv.profileLabel(panel.profileId)
                    subtitle: panel.profileId === "eco" ? "60 Гц · бережно"
                            : panel.profileId === "performance" ? "144 Гц · макс" : "120→30 Гц"
                    active: panel.profileId !== "eco"
                    warning: panel.profileId === "performance"
                    busy: naomiSystemTools.systemBusy
                    expandable: true
                    expanded: panel.detailSection === "profile"
                    onActivated: {
                        const next = panel.profileId === "eco" ? "balanced"
                                   : panel.profileId === "balanced" ? "performance" : "eco"
                        naomiSystemTools.setPowerProfile(next)
                    }
                    onDetailsRequested: panel.detailSection = panel.detailSection === "profile" ? "" : "profile"
                }

                // 6. PopkaLink (2-й монитор Windows)
                ControlTile {
                    width: tileGrid.tileW
                    icon: panel.rxConnected ? "desktop_windows"
                          : (naomiStream.connected ? (naomiStream.route === "cable" ? "usb" : "cast_connected") : "cast")
                    title: "PopkaLink"
                    subtitle: panel.rxConnected
                              ? ("2-й монитор · " + Math.round(naomiDisplayRx.fps) + " Гц")
                              : panel.mirrorSubtitle
                    active: panel.rxConnected
                    expandable: true
                    onActivated: {
                        panel.closeRequested()
                        panel.openSecondDisplayRequested()
                    }
                    onDetailsRequested: {
                        panel.closeRequested()
                        panel.openSettingsSection("popkalink")
                    }
                }
            }

            // ---------- Встроенная карточка деталей выбранной плитки ----------
            Rectangle {
                visible: panel.detailSection !== ""
                width: parent.width
                height: detailCol.implicitHeight + 24
                radius: 18
                color: ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.focus

                Column {
                    id: detailCol
                    x: 14; y: 12
                    width: parent.width - 28
                    spacing: 8

                    // Детали: Профиль питания
                    Column {
                        visible: panel.detailSection === "profile"
                        width: parent.width
                        spacing: 8
                        Text {
                            text: "Профиль производительности SM8250"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                            color: ThemePriliv.textSecondary
                        }
                        Row {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [
                                    { id: "eco", label: "Эконом" },
                                    { id: "balanced", label: "Баланс" },
                                    { id: "performance", label: "Максимум" }
                                ]
                                Rectangle {
                                    required property var modelData
                                    width: Math.floor((parent.width - 16) / 3)
                                    height: ThemePriliv.tapMin
                                    radius: 14
                                    scale: profChipTap.pressed ? 0.96 : 1.0
                                    color: panel.profileId === modelData.id ? ThemePriliv.accent
                                         : profChipTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                    border.width: 1
                                    border.color: panel.profileId === modelData.id ? ThemePriliv.accent : ThemePriliv.rimColor
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                                        color: panel.profileId === modelData.id ? ThemePriliv.accentText : ThemePriliv.textPrimary
                                    }
                                    TapHandler { id: profChipTap; onTapped: naomiSystemTools.setPowerProfile(modelData.id) }
                                }
                            }
                        }
                    }

                    // Детали: pipa-mode
                    Column {
                        visible: panel.detailSection === "mode"
                        width: parent.width
                        spacing: 8
                        Text {
                            text: "Режим безопасности (pipa-mode)"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                            color: ThemePriliv.textSecondary
                        }
                        Row {
                            width: parent.width
                            spacing: 8
                            Repeater {
                                model: [
                                    { id: "home", label: "Дома" },
                                    { id: "away", label: "Вне дома" },
                                    { id: "auto", label: "Авто" }
                                ]
                                Rectangle {
                                    required property var modelData
                                    readonly property bool sel: naomiTabletBridge && naomiTabletBridge.modeSelected === modelData.id
                                    width: Math.floor((parent.width - 16) / 3)
                                    height: ThemePriliv.tapMin
                                    radius: 14
                                    scale: modeChipTap.pressed ? 0.96 : 1.0
                                    color: sel ? ThemePriliv.accent
                                         : modeChipTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                    border.width: 1
                                    border.color: sel ? ThemePriliv.accent : ThemePriliv.rimColor
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.label
                                        font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                                        color: sel ? ThemePriliv.accentText : ThemePriliv.textPrimary
                                    }
                                    TapHandler {
                                        id: modeChipTap
                                        onTapped: if (naomiTabletBridge) naomiTabletBridge.setSecurityMode(modelData.id)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: naomiTabletBridge && naomiTabletBridge.modeError !== ""
                            text: naomiTabletBridge ? naomiTabletBridge.modeError : ""
                            font.family: ThemePriliv.fontBody; font.pixelSize: 12
                            color: ThemePriliv.statusDanger
                        }
                    }

                    // Детали: VPN профили
                    Column {
                        visible: panel.detailSection === "vpn"
                        width: parent.width
                        spacing: 6
                        Text {
                            width: parent.width
                            text: naomiSystemTools.vpnSummary || "Статус VPN проверяется…"
                            wrapMode: Text.WordWrap
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13
                            color: ThemePriliv.textSecondary
                        }
                        Repeater {
                            model: naomiSystemTools.vpnProfiles
                            delegate: Rectangle {
                                required property string modelData
                                readonly property bool isCurrent: panel.vpnActive && naomiSystemTools.vpnActiveProfile === modelData
                                width: parent.width
                                height: ThemePriliv.tapMin
                                radius: 12
                                color: isCurrent ? ThemePriliv.accentSoft
                                     : vpnRowTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                border.width: 1
                                border.color: isCurrent ? ThemePriliv.accent : ThemePriliv.rimColor
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 14
                                    anchors.right: vpnRowStatus.left; anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    elide: Text.ElideRight
                                    text: modelData
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 15
                                    font.weight: isCurrent ? Font.Bold : Font.Medium
                                    color: ThemePriliv.textPrimary
                                }
                                Text {
                                    id: vpnRowStatus
                                    anchors.right: parent.right; anchors.rightMargin: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: isCurrent ? "Активен" : "Подключить"
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                                    color: isCurrent ? ThemePriliv.statusActive : ThemePriliv.accent
                                }
                                TapHandler {
                                    id: vpnRowTap
                                    onTapped: naomiSystemTools.setVpn(isCurrent ? "" : modelData)
                                }
                            }
                        }
                        Rectangle {
                            visible: panel.vpnActive
                            width: parent.width
                            height: ThemePriliv.tapMin
                            radius: 12
                            scale: vpnOffTap.pressed ? 0.97 : 1.0
                            color: vpnOffTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.statusDangerSoft
                            border.width: 1
                            border.color: ThemePriliv.statusDanger
                            Text {
                                anchors.centerIn: parent
                                text: "Отключить VPN"
                                font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                                color: ThemePriliv.statusDanger
                            }
                            TapHandler { id: vpnOffTap; onTapped: naomiSystemTools.setVpn("") }
                        }
                    }

                    // Детали: Wi-Fi сети
                    Column {
                        visible: panel.detailSection === "wifi"
                        width: parent.width
                        spacing: 6
                        Text {
                            visible: !panel.wifiOn
                            text: "Wi-Fi выключен"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; color: ThemePriliv.textSecondary
                        }
                        Repeater {
                            model: panel.wifiOn ? (naomiPhone.wifi.networks || []).slice(0, 6) : []
                            delegate: Rectangle {
                                required property var modelData
                                width: parent.width
                                height: ThemePriliv.tapMin
                                radius: 12
                                color: modelData.active ? ThemePriliv.accentSoft
                                     : wifiRowTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                border.width: 1
                                border.color: modelData.active ? ThemePriliv.accent : ThemePriliv.rimColor
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 12
                                    anchors.right: wifiStateLbl.left; anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    elide: Text.ElideRight
                                    text: modelData.ssid || ""
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 15
                                    color: ThemePriliv.textPrimary
                                }
                                Text {
                                    id: wifiStateLbl
                                    anchors.right: parent.right; anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.active ? "Подключено" : (modelData.known ? "Сохр." : (modelData.strength + "%"))
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 13
                                    color: modelData.active ? ThemePriliv.statusActive : ThemePriliv.textSecondary
                                }
                                TapHandler {
                                    id: wifiRowTap
                                    onTapped: {
                                        if (modelData.active)
                                            naomiPhone.wifi.call("Disconnect")
                                        else if (modelData.known || !modelData.secure)
                                            naomiPhone.wifi.call("Connect", [modelData.ssid, ""])
                                        else {
                                            panel.wifiPassSsid = modelData.ssid
                                            Qt.callLater(() => {
                                                wifiPwdInput.forceActiveFocus()
                                                if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                                                    naomiKeyboard.showManual()
                                                else
                                                    Qt.inputMethod.show()
                                            })
                                        }
                                    }
                                }
                            }
                        }
                        // Ввод пароля для новой закрытой сети Wi-Fi
                        Column {
                            visible: panel.wifiPassSsid !== ""
                            width: parent.width
                            spacing: 6
                            Row {
                                width: parent.width
                                spacing: 6
                                Rectangle {
                                    width: parent.width - 134
                                    height: ThemePriliv.tapMin
                                    radius: 12
                                    color: ThemePriliv.bgNight
                                    border.width: 1
                                    border.color: ThemePriliv.focus
                                    TextInput {
                                        id: wifiPwdInput
                                        anchors.fill: parent
                                        anchors.leftMargin: 12; anchors.rightMargin: 40
                                        verticalAlignment: TextInput.AlignVCenter
                                        echoMode: TextInput.Password
                                        color: ThemePriliv.textPrimary
                                        font.family: ThemePriliv.fontBody; font.pixelSize: 15
                                        onAccepted: {
                                            if (wifiPwdInput.text.length >= 8) {
                                                naomiPhone.wifi.call("Connect", [panel.wifiPassSsid, wifiPwdInput.text])
                                                wifiPwdInput.text = ""
                                                panel.wifiPassSsid = ""
                                                Qt.inputMethod.hide()
                                            }
                                        }
                                        Text {
                                            visible: !wifiPwdInput.text
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: "Пароль для " + panel.wifiPassSsid
                                            font: wifiPwdInput.font
                                            color: ThemePriliv.textMuted
                                        }
                                    }
                                    Rectangle {
                                        anchors.right: parent.right; anchors.rightMargin: 4
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 34; height: 34; radius: 9
                                        color: qsKbdTap.pressed ? ThemePriliv.surfacePressed : "transparent"
                                        Text {
                                            anchors.centerIn: parent
                                            text: "keyboard"
                                            font.family: ThemePriliv.fontIcons; font.pixelSize: 19
                                            color: ThemePriliv.focus
                                        }
                                        TapHandler {
                                            id: qsKbdTap
                                            onTapped: {
                                                wifiPwdInput.forceActiveFocus()
                                                if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                                                    naomiKeyboard.showManual()
                                                else
                                                    Qt.inputMethod.show()
                                            }
                                        }
                                    }
                                }
                                Rectangle {
                                    id: joinBtn
                                    readonly property bool canJoin: wifiPwdInput.text.length >= 8
                                    width: 78; height: ThemePriliv.tapMin; radius: 12
                                    scale: joinTap.pressed && canJoin ? 0.96 : 1.0
                                    opacity: canJoin ? 1.0 : 0.45
                                    color: canJoin ? ThemePriliv.accent : ThemePriliv.surfaceBase
                                    border.width: canJoin ? 0 : 1
                                    border.color: ThemePriliv.rimColor
                                    Text {
                                        anchors.centerIn: parent
                                        text: "Войти"
                                        font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Bold
                                        color: joinBtn.canJoin ? ThemePriliv.accentText : ThemePriliv.textMuted
                                    }
                                    TapHandler {
                                        id: joinTap
                                        enabled: joinBtn.canJoin
                                        onTapped: {
                                            naomiPhone.wifi.call("Connect", [panel.wifiPassSsid, wifiPwdInput.text])
                                            wifiPwdInput.text = ""
                                            panel.wifiPassSsid = ""
                                            Qt.inputMethod.hide()
                                        }
                                    }
                                }
                                Rectangle {
                                    width: 44; height: ThemePriliv.tapMin; radius: 12
                                    color: cancelPwdTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                    border.width: 1; border.color: ThemePriliv.rimColor
                                    Text {
                                        anchors.centerIn: parent
                                        text: "close"
                                        font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                                        color: ThemePriliv.textSecondary
                                    }
                                    TapHandler {
                                        id: cancelPwdTap
                                        onTapped: {
                                            wifiPwdInput.text = ""
                                            panel.wifiPassSsid = ""
                                            Qt.inputMethod.hide()
                                        }
                                    }
                                }
                            }
                            Text {
                                visible: wifiPwdInput.text.length > 0 && wifiPwdInput.text.length < 8
                                text: "Минимум 8 символов"
                                font.family: ThemePriliv.fontBody; font.pixelSize: 12
                                color: ThemePriliv.statusWarn
                            }
                        }
                    }

                    // Детали: Bluetooth устройства
                    Column {
                        visible: panel.detailSection === "bt"
                        width: parent.width
                        spacing: 6
                        Text {
                            visible: !panel.btOn
                            text: "Bluetooth выключен"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; color: ThemePriliv.textSecondary
                        }
                        // Подтверждение PIN / Passkey сопряжения Bluetooth
                        Rectangle {
                            visible: panel.btOn && panel.btPairMode !== ""
                            width: parent.width
                            height: btPairColQs.implicitHeight + 20
                            radius: 14
                            color: ThemePriliv.accentSoft
                            border.width: 1
                            border.color: ThemePriliv.accent
                            Column {
                                id: btPairColQs
                                x: 12; y: 10
                                width: parent.width - 24
                                spacing: 8
                                Text {
                                    width: parent.width
                                    wrapMode: Text.WordWrap
                                    text: (panel.btPairMode === "confirm"
                                           ? "Подтвердите код на " : "Введите код на ") + panel.btPairName
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                                    color: ThemePriliv.textPrimary
                                }
                                Text {
                                    text: panel.btPairCode
                                    font.family: ThemePriliv.fontMono; font.pixelSize: 24; font.weight: Font.Bold
                                    color: ThemePriliv.accent
                                }
                                Row {
                                    visible: panel.btPairMode === "confirm"
                                    spacing: 8
                                    Rectangle {
                                        width: 124; height: 42; radius: 12
                                        scale: btOkArea.pressed ? 0.96 : 1.0
                                        color: btOkArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.accent
                                        Text {
                                            anchors.centerIn: parent; text: "Подтвердить"
                                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Bold
                                            color: ThemePriliv.accentText
                                        }
                                        MouseArea {
                                            id: btOkArea
                                            anchors.fill: parent
                                            onClicked: {
                                                naomiPhone.bluetooth.call("ConfirmPairing", [true])
                                                panel.btPairMode = ""
                                            }
                                        }
                                    }
                                    Rectangle {
                                        width: 108; height: 42; radius: 12
                                        scale: btNoArea.pressed ? 0.96 : 1.0
                                        color: btNoArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.statusDangerSoft
                                        border.width: 1; border.color: ThemePriliv.statusDanger
                                        Text {
                                            anchors.centerIn: parent; text: "Отклонить"
                                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Bold
                                            color: ThemePriliv.statusDanger
                                        }
                                        MouseArea {
                                            id: btNoArea
                                            anchors.fill: parent
                                            onClicked: {
                                                naomiPhone.bluetooth.call("ConfirmPairing", [false])
                                                panel.btPairMode = ""
                                            }
                                        }
                                    }
                                }
                            }
                        }
                        Repeater {
                            model: panel.btOn ? (naomiPhone.bluetooth.devices || []).slice(0, 6) : []
                            delegate: Rectangle {
                                required property var modelData
                                width: parent.width
                                height: ThemePriliv.tapMin
                                radius: 12
                                color: modelData.connected ? ThemePriliv.accentSoft
                                     : btRowTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceBase
                                border.width: 1
                                border.color: modelData.connected ? ThemePriliv.accent : ThemePriliv.rimColor
                                Text {
                                    anchors.left: parent.left; anchors.leftMargin: 12
                                    anchors.right: btSt.left; anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    elide: Text.ElideRight
                                    text: modelData.name || modelData.address || ""
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 15
                                    color: ThemePriliv.textPrimary
                                }
                                Text {
                                    id: btSt
                                    anchors.right: parent.right; anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.busy ? "…" : (modelData.connected ? "Подключено" : (modelData.paired ? "Своё" : "Рядом"))
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 13
                                    color: modelData.connected ? ThemePriliv.statusActive : ThemePriliv.textSecondary
                                }
                                TapHandler {
                                    id: btRowTap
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
            }

            // ---------- Ползунки Яркости и Громкости (56 dp) ----------
            LevelSlider {
                width: parent.width
                icon: naomiPower.autoBrightness ? "brightness_auto" : "brightness_6"
                label: "Яркость"
                value: naomiPower.brightness
                onIconClicked: naomiPower.autoBrightness = !naomiPower.autoBrightness
                onMoved: (v) => { naomiPower.brightness = v }
                onCommitted: (v) => { naomiPower.brightness = v }
            }

            LevelSlider {
                width: parent.width
                icon: !naomiPhone.available ? "volume_off"
                    : naomiPhone.audio.muted ? "volume_off"
                    : naomiPhone.audio.volume > 50 ? "volume_up" : "volume_down"
                label: "Громкость"
                value: naomiPhone.available ? (naomiPhone.audio.volume / 100.0) : 0
                muted: naomiPhone.available && naomiPhone.audio.muted
                interactive: naomiPhone.available
                onIconClicked: naomiPhone.audio.call("SetMuted", [!naomiPhone.audio.muted])
                onMoved: (v) => {
                    if (naomiPhone.audio.muted)
                        naomiPhone.audio.call("SetMuted", [false])
                    naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                }
                onCommitted: (v) => {
                    if (naomiPhone.audio.muted)
                        naomiPhone.audio.call("SetMuted", [false])
                    naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                }
            }

            // ---------- Быстрые инструменты: Screen Lens OCR и Скриншот области ----------
            Row {
                width: parent.width
                spacing: 10

                Rectangle {
                    width: Math.floor((parent.width - 10) / 2)
                    height: ThemePriliv.tapMin
                    radius: 16
                    scale: ocrBtnTap.pressed ? 0.96 : 1.0
                    color: ocrBtnTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.accentSoft
                    border.width: 1
                    border.color: ThemePriliv.accentBorder
                    Behavior on scale { enabled: !ThemePriliv.reducedMotion; NumberAnimation { duration: 90 } }
                    Row {
                        anchors.centerIn: parent; spacing: 7
                        Text {
                            text: "document_scanner"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: ThemePriliv.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: "Screen OCR"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                            color: ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: ocrBtnTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            panel.closeRequested()
                            panel.screenOcrRequested()
                        }
                    }
                }

                Rectangle {
                    width: parent.width - Math.floor((parent.width - 10) / 2) - 10
                    height: ThemePriliv.tapMin
                    radius: 16
                    scale: shotBtnTap.pressed ? 0.96 : 1.0
                    color: shotBtnTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: ThemePriliv.rimColor
                    Behavior on scale { enabled: !ThemePriliv.reducedMotion; NumberAnimation { duration: 90 } }
                    Row {
                        anchors.centerIn: parent; spacing: 7
                        Text {
                            text: "crop"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: ThemePriliv.focus
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: "Снимок области"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                            color: ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    TapHandler {
                        id: shotBtnTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            panel.closeRequested()
                            panel.areaScreenshotRequested()
                        }
                    }
                }
            }

            // ---------- Кнопка раскрытия блока «Ещё» ----------
            Rectangle {
                width: parent.width
                height: ThemePriliv.tapMin
                radius: 16
                color: moreTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: panel.moreExpanded ? ThemePriliv.focus : ThemePriliv.rimColor

                Row {
                    anchors.centerIn: parent
                    spacing: 6
                    Text {
                        text: panel.moreExpanded ? "Свернуть «Ещё»" : "Ещё · экран, сон, One UI"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: panel.moreExpanded ? "expand_less" : "expand_more"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 22
                        color: ThemePriliv.focus
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                TapHandler {
                    id: moreTap
                    onTapped: panel.moreExpanded = !panel.moreExpanded
                }
            }

            // ---------- Раскрываемый блок «Ещё» ----------
            Column {
                visible: panel.moreExpanded
                width: parent.width
                spacing: 12

                // Ночной фильтр (HWC2 CTM)
                LevelSlider {
                    width: parent.width
                    icon: "nightlight"
                    label: "Ночной фильтр"
                    value: Math.min(1.0, panel.nightFilter / 0.60)
                    fillColor: ThemePriliv.statusWarn
                    onIconClicked: panel.nightFilterEdited(panel.nightFilter > 0.05 ? 0.0 : 0.30)
                    onMoved: (v) => panel.nightFilterEdited(v * 0.60)
                    onCommitted: (v) => panel.nightFilterEdited(v * 0.60)
                }

                // Частота экрана (из HWC2: 30..144 Гц)
                Column {
                    visible: naomiDisplay.refreshRates && naomiDisplay.refreshRates.length > 0
                    width: parent.width
                    spacing: 8
                    Text {
                        readonly property int tgt: Math.round(naomiDisplay.targetRefreshHz || naomiDisplay.refreshHz)
                        readonly property int cur: Math.round(naomiDisplay.refreshHz)
                        text: tgt !== cur
                              ? ("Частота экрана · цель " + tgt + " Гц (сейчас " + cur + " Гц)")
                              : ("Частота экрана · " + cur + " Гц")
                        font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Medium
                        color: ThemePriliv.textSecondary
                    }
                    Grid {
                        width: parent.width
                        columns: 3
                        columnSpacing: 8
                        rowSpacing: 8
                        readonly property real chipW: Math.floor((width - columnSpacing * 2) / 3)
                        Repeater {
                            model: {
                                const out = []
                                const list = naomiDisplay.refreshRates || []
                                for (let i = 0; i < list.length; ++i)
                                    if (list[i] >= 48) out.push(list[i])
                                return out
                            }
                            delegate: Rectangle {
                                required property int modelData
                                readonly property int activeTarget: Math.round(naomiDisplay.baseRefreshHz > 0 ? naomiDisplay.baseRefreshHz : naomiDisplay.refreshHz)
                                readonly property bool current: Math.abs(activeTarget - modelData) < 1
                                width: parent.chipW
                                height: ThemePriliv.tapMin
                                radius: 14
                                scale: hzTap.pressed ? 0.96 : 1.0
                                color: current ? ThemePriliv.accent
                                     : hzTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: current ? ThemePriliv.accent : ThemePriliv.rimColor
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData + " Гц"
                                    font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                                    color: current ? ThemePriliv.accentText : ThemePriliv.textPrimary
                                }
                                TapHandler { id: hzTap; onTapped: naomiDisplay.setRefresh(modelData) }
                            }
                        }
                    }
                }

                // Вспомогательные переключатели 2×2
                Grid {
                    width: parent.width
                    columns: 2
                    columnSpacing: 12
                    rowSpacing: 12
                    readonly property real w2: Math.floor((width - columnSpacing) / 2)

                    ControlTile {
                        width: parent.w2
                        icon: naomiDisplay.autoRotate ? "screen_rotation" : "screen_lock_rotation"
                        title: "Автоповорот"
                        subtitle: naomiDisplay.autoRotate ? "Вкл" : (naomiDisplay.sceneRotation + "°")
                        active: naomiDisplay.autoRotate
                        onActivated: naomiDisplay.autoRotate = !naomiDisplay.autoRotate
                    }

                    ControlTile {
                        width: parent.w2
                        icon: "dns"
                        title: "Режим сервера"
                        subtitle: (naomiPhone.available && naomiPhone.perf.stayAwake) ? "Не засыпать" : "Обычный сон"
                        active: naomiPhone.available && naomiPhone.perf.stayAwake
                        onActivated: naomiSystemTools.setStayAwake(!(naomiPhone.available && naomiPhone.perf.stayAwake))
                    }

                    ControlTile {
                        width: parent.w2
                        icon: "send"
                        title: "TG-прокси"
                        subtitle: !naomiTabletBridge ? "—"
                                : naomiTabletBridge.tgProxyError !== "" ? "Нет прав"
                                : naomiTabletBridge.tgProxyActive ? "Активен" : "Выкл"
                        active: naomiTabletBridge ? naomiTabletBridge.tgProxyActive : false
                        busy: naomiTabletBridge ? naomiTabletBridge.tgProxyBusy : false
                        danger: naomiTabletBridge ? naomiTabletBridge.tgProxyError !== "" : false
                        onActivated: if (naomiTabletBridge) naomiTabletBridge.toggleTgProxy()
                    }

                    ControlTile {
                        width: parent.w2
                        icon: "keyboard"
                        title: "Клавиатура"
                        subtitle: (naomiKeyboard && naomiKeyboard.autoShow) ? "Авто (IME)" : "Вручную"
                        active: naomiKeyboard ? naomiKeyboard.autoShow : false
                        onActivated: if (naomiKeyboard) naomiKeyboard.setAutoShow(!naomiKeyboard.autoShow)
                    }
                }

                // Меньше движения + Сон
                Row {
                    width: parent.width
                    spacing: 12
                    ControlTile {
                        width: Math.floor((parent.width - 12) / 2)
                        icon: "bedtime"
                        title: "Погасить экран"
                        subtitle: "В сон"
                        onActivated: {
                            panel.closeRequested()
                            naomiPower.sleep()
                        }
                    }
                    ControlTile {
                        width: Math.floor((parent.width - 12) / 2)
                        icon: "animation"
                        title: "Анимации"
                        subtitle: panel.reducedMotion ? "Упрощены" : "Пружины"
                        active: !panel.reducedMotion
                        onActivated: panel.reducedMotionToggled()
                    }
                }

                // Перезагрузить в One UI (с диалогом подтверждения!)
                ControlTile {
                    visible: naomiSystemTools.androidAvailable
                    width: parent.width
                    icon: "restart_alt"
                    title: "Перезагрузить в One UI"
                    subtitle: "Переключение на Android (слот _a)"
                    danger: true
                    onActivated: {
                        panel.closeRequested()
                        panel.bootOneUiRequested()
                    }
                }
            }
        }
    }

    // Тонкий вертикальный индикатор прокрутки
    Rectangle {
        visible: contentFlick.contentHeight > contentFlick.height + 4
        anchors.right: parent.right
        anchors.rightMargin: 6
        width: 4
        radius: 2
        color: ThemePriliv.focus
        opacity: contentFlick.moving ? 0.85 : 0.32
        y: 20 + Math.max(0, Math.min(1, contentFlick.contentY / Math.max(1, contentFlick.contentHeight - contentFlick.height)))
               * Math.max(0, contentFlick.height - height)
        height: Math.max(32, Math.round(contentFlick.height * contentFlick.height / Math.max(1, contentFlick.contentHeight)))
        Behavior on opacity {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 180 }
        }
    }
}
