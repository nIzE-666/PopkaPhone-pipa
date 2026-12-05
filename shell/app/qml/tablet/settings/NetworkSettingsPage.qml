// Раздел «Сеть и подключения» — Wi-Fi, Bluetooth, VPN, режим безопасности pipa-mode и TG-прокси.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    property string wifiPassSsid: ""
    property string btPairAddr: ""
    property string btPairName: ""
    property string btPairCode: ""
    property string btPairMode: ""   // "confirm" | "display" | ""
    readonly property bool wifiOn: naomiPhone.available && naomiPhone.wifi.enabled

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
                page.btPairAddr = addr
                page.btPairName = devName || addr
                page.btPairCode = code
                page.btPairMode = mode
            } else if (addr === "" || addr === page.btPairAddr) {
                page.btPairAddr = ""
                page.btPairName = ""
                page.btPairCode = ""
                page.btPairMode = ""
            }
        }
    }
    readonly property bool btOn: naomiPhone.available && naomiPhone.bluetooth.powered
    readonly property bool vpnActive: {
        if (naomiSystemTools.vpnActiveProfile !== "")
            return true
        const s = (naomiSystemTools.vpnStatus || "").toLowerCase()
        return s !== "" && !s.includes("off") && !s.includes("выкл") && !s.includes("inactive") && !s.includes("not running")
    }

    function refreshAll() {
        if (naomiPhone.available && naomiPhone.wifi.enabled)
            naomiPhone.wifi.call("Scan")
        if (naomiSystemTools.vpnAvailable)
            naomiSystemTools.refreshVpn()
        if (naomiTabletBridge) {
            naomiTabletBridge.refreshMode()
            naomiTabletBridge.refreshTgProxy()
        }
    }

    function cleanupScans() {
        wifiPassSsid = ""
        if (naomiPhone.available && naomiPhone.bluetooth.discovering)
            naomiPhone.bluetooth.call("StopScan")
    }

    Component.onCompleted: {
        if (visible)
            refreshAll()
    }

    Component.onDestruction: cleanupScans()

    onVisibleChanged: {
        if (visible)
            refreshAll()
        else
            cleanupScans()
    }

    // ---------- 1. Wi-Fi ----------
    SettingsCard {
        width: page.width
        icon: page.wifiOn ? "wifi" : "wifi_off"
        iconColor: ThemePriliv.focus
        title: "Wi-Fi"
        subtitle: ThemePriliv.wifiSummary(naomiPhone.wifi)
                  + (naomiSystemTools.sysInfo.ip ? (" · " + naomiSystemTools.sysInfo.ip) : "")
        badge: page.wifiOn ? (naomiPhone.wifi.state === "connected" ? "Подключено" : "Вкл") : "Выкл"
        badgeColor: page.wifiOn ? ThemePriliv.statusActive : ThemePriliv.textMuted

        SettingsRow {
            width: parent.width
            title: "Беспроводная сеть Wi-Fi"
            subtitle: page.wifiOn ? "Поиск доступных сетей рядом" : "Включите, чтобы увидеть сети"
            Row {
                spacing: 10
                PrilivChip {
                    visible: page.wifiOn
                    icon: "refresh"
                    text: "Поиск"
                    onClicked: naomiPhone.wifi.call("Scan")
                }
                PrilivSwitch {
                    checked: page.wifiOn
                    disabled: !naomiPhone.available
                    onToggled: (v) => naomiPhone.wifi.call("SetEnabled", [v])
                }
            }
        }

        Column {
            visible: page.wifiOn
            width: parent.width
            spacing: 8

            Repeater {
                model: page.wifiOn ? (naomiPhone.wifi.networks || []).slice(0, 10) : []
                delegate: Rectangle {
                    required property var modelData
                    width: parent.width
                    height: 54
                    radius: 16
                    color: modelData.active ? ThemePriliv.accentSoft
                         : netArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: modelData.active ? ThemePriliv.accent : ThemePriliv.rimSoft

                    Row {
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.right: stateLbl.left; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 10
                        Text {
                            text: modelData.secure ? "wifi_lock" : "wifi"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 20
                            color: modelData.active ? ThemePriliv.accent : ThemePriliv.focus
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            width: parent.width - 32
                            elide: Text.ElideRight
                            text: modelData.ssid || "(скрытая сеть)"
                            font.family: ThemePriliv.fontBody
                            font.pixelSize: 15
                            font.weight: modelData.active ? Font.Bold : Font.Medium
                            color: ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    Text {
                        id: stateLbl
                        anchors.right: parent.right; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.active ? "Отключить"
                            : (modelData.known ? ("Сохр. · " + modelData.strength + "%") : (modelData.strength + "%"))
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: modelData.active ? ThemePriliv.textSecondary : ThemePriliv.textMuted
                    }

                    MouseArea {
                        id: netArea
                        anchors.fill: parent
                        onClicked: {
                            if (modelData.active) {
                                naomiPhone.wifi.call("Disconnect")
                            } else if (modelData.known || !modelData.secure) {
                                naomiPhone.wifi.call("Connect", [modelData.ssid, ""])
                            } else {
                                page.wifiPassSsid = modelData.ssid
                                Qt.callLater(() => {
                                    pwdInput.forceActiveFocus()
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

            // Поле ввода пароля для новой защищённой сети
            Column {
                visible: page.wifiPassSsid !== ""
                width: parent.width
                spacing: 8
                Row {
                    width: parent.width
                    spacing: 8
                    Rectangle {
                        width: parent.width - 178
                        height: ThemePriliv.tapMin
                        radius: 14
                        color: ThemePriliv.bgNight
                        border.width: 1.5
                        border.color: ThemePriliv.focus
                        TextInput {
                            id: pwdInput
                            anchors.fill: parent
                            anchors.leftMargin: 14; anchors.rightMargin: 44
                            verticalAlignment: TextInput.AlignVCenter
                            echoMode: TextInput.Password
                            color: ThemePriliv.textPrimary
                            font.family: ThemePriliv.fontBody; font.pixelSize: 15
                            onAccepted: {
                                if (pwdInput.text.length >= 8) {
                                    naomiPhone.wifi.call("Connect", [page.wifiPassSsid, pwdInput.text])
                                    pwdInput.text = ""
                                    page.wifiPassSsid = ""
                                    Qt.inputMethod.hide()
                                }
                            }
                            Text {
                                visible: !pwdInput.text
                                anchors.verticalCenter: parent.verticalCenter
                                text: "Пароль для " + page.wifiPassSsid
                                font: pwdInput.font
                                color: ThemePriliv.textMuted
                            }
                        }
                        Rectangle {
                            anchors.right: parent.right; anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            width: 38; height: 38; radius: 10
                            color: kbdPassArea.pressed ? ThemePriliv.surfacePressed : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: "keyboard"
                                font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                                color: ThemePriliv.focus
                            }
                            MouseArea {
                                id: kbdPassArea
                                anchors.fill: parent
                                onClicked: {
                                    pwdInput.forceActiveFocus()
                                    if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                                        naomiKeyboard.showManual()
                                    else
                                        Qt.inputMethod.show()
                                }
                            }
                        }
                    }
                    PrilivChip {
                        width: 106
                        active: pwdInput.text.length >= 8
                        disabled: pwdInput.text.length < 8
                        text: "Войти"
                        onClicked: {
                            if (pwdInput.text.length >= 8) {
                                naomiPhone.wifi.call("Connect", [page.wifiPassSsid, pwdInput.text])
                                pwdInput.text = ""
                                page.wifiPassSsid = ""
                                Qt.inputMethod.hide()
                            }
                        }
                    }
                    PrilivChip {
                        width: 56
                        icon: "close"
                        text: ""
                        onClicked: {
                            pwdInput.text = ""
                            page.wifiPassSsid = ""
                            Qt.inputMethod.hide()
                        }
                    }
                }
                Text {
                    visible: pwdInput.text.length > 0 && pwdInput.text.length < 8
                    text: "Минимум 8 символов (WPA2/WPA3)"
                    font.family: ThemePriliv.fontBody; font.pixelSize: 12
                    color: ThemePriliv.statusWarn
                }
            }
        }
    }

    // ---------- 2. Bluetooth ----------
    SettingsCard {
        width: page.width
        icon: page.btOn ? "bluetooth" : "bluetooth_disabled"
        iconColor: ThemePriliv.accent
        title: "Bluetooth"
        subtitle: ThemePriliv.btSummary(naomiPhone.bluetooth)
        badge: page.btOn ? (naomiPhone.bluetooth.discovering ? "Поиск…" : "Вкл") : "Выкл"
        badgeColor: page.btOn ? ThemePriliv.statusActive : ThemePriliv.textMuted

        SettingsRow {
            width: parent.width
            title: "Адаптер Bluetooth"
            subtitle: "Наушники, клавиатуры, мыши и геймпады"
            Row {
                spacing: 10
                PrilivChip {
                    visible: page.btOn
                    icon: naomiPhone.bluetooth.discovering ? "stop" : "bluetooth_searching"
                    text: naomiPhone.bluetooth.discovering ? "Стоп" : "Поиск"
                    onClicked: naomiPhone.bluetooth.call(naomiPhone.bluetooth.discovering ? "StopScan" : "Scan")
                }
                PrilivSwitch {
                    checked: page.btOn
                    disabled: !naomiPhone.available
                    onToggled: (v) => naomiPhone.bluetooth.call("SetPowered", [v])
                }
            }
        }

        // Карточка подтверждения PIN / Passkey сопряжения Bluetooth
        Rectangle {
            visible: page.btOn && page.btPairMode !== ""
            width: parent.width
            height: btPairCol.implicitHeight + 24
            radius: 18
            color: ThemePriliv.accentSoft
            border.width: 1
            border.color: ThemePriliv.accent

            Column {
                id: btPairCol
                x: 16; y: 12
                width: parent.width - 32
                spacing: 10
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: (page.btPairMode === "confirm"
                           ? "Подтвердите код сопряжения на устройстве: "
                           : "Введите этот код на устройстве: ") + page.btPairName
                    font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.DemiBold
                    color: ThemePriliv.textPrimary
                }
                Text {
                    text: page.btPairCode
                    font.family: ThemePriliv.fontMono; font.pixelSize: 28; font.weight: Font.Bold
                    color: ThemePriliv.accent
                }
                Row {
                    visible: page.btPairMode === "confirm"
                    spacing: 10
                    PrilivChip {
                        active: true
                        icon: "check"
                        text: "Подтвердить"
                        onClicked: {
                            naomiPhone.bluetooth.call("ConfirmPairing", [true])
                            page.btPairMode = ""
                        }
                    }
                    PrilivChip {
                        danger: true
                        icon: "close"
                        text: "Отклонить"
                        onClicked: {
                            naomiPhone.bluetooth.call("ConfirmPairing", [false])
                            page.btPairMode = ""
                        }
                    }
                }
            }
        }

        Column {
            visible: page.btOn
            width: parent.width
            spacing: 8

            Repeater {
                model: page.btOn ? (naomiPhone.bluetooth.devices || []).slice(0, 10) : []
                delegate: Rectangle {
                    required property var modelData
                    width: parent.width
                    height: 54
                    radius: 16
                    color: modelData.connected ? ThemePriliv.accentSoft
                         : btArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: modelData.connected ? ThemePriliv.accent : ThemePriliv.rimSoft

                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 16
                        anchors.right: btStateLbl.left; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: modelData.name || modelData.address || ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        font.weight: modelData.connected ? Font.Bold : Font.Medium
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        id: btStateLbl
                        anchors.right: parent.right; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        text: modelData.busy ? "…"
                            : (modelData.connected ? "Подключено" : (modelData.paired ? "Сохранено" : "Рядом"))
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: modelData.connected ? ThemePriliv.statusActive : ThemePriliv.textSecondary
                    }
                    MouseArea {
                        id: btArea
                        anchors.fill: parent
                        onClicked: {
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

    // ---------- 3. VPN и безопасность ----------
    SettingsCard {
        width: page.width
        icon: "shield"
        iconColor: ThemePriliv.statusActive
        title: "VPN и режим безопасности"
        subtitle: naomiSystemTools.vpnSummary || "Управление защищёнными туннелями и pipa-mode"
        badge: page.vpnActive ? "VPN активен" : "Без VPN"
        badgeColor: page.vpnActive ? ThemePriliv.statusActive : ThemePriliv.textMuted

        SettingsRow {
            visible: naomiTabletBridge && naomiTabletBridge.modeAvailable
            width: parent.width
            title: "Режим pipa-mode"
            subtitle: naomiTabletBridge ? ("Сейчас: " + naomiTabletBridge.modeLabel) : ""
        }

        Flow {
            visible: naomiTabletBridge && naomiTabletBridge.modeAvailable
            width: parent.width
            spacing: 8
            Repeater {
                model: [
                    { id: "home", label: "Дома" },
                    { id: "away", label: "Вне дома" },
                    { id: "auto", label: "Авто" }
                ]
                PrilivChip {
                    required property var modelData
                    text: modelData.label
                    active: naomiTabletBridge && naomiTabletBridge.modeSelected === modelData.id
                    disabled: naomiTabletBridge ? naomiTabletBridge.modeBusy : true
                    onClicked: if (naomiTabletBridge) naomiTabletBridge.setSecurityMode(modelData.id)
                }
            }
        }

        SettingsRow {
            visible: naomiTabletBridge !== null
            divider: naomiTabletBridge && naomiTabletBridge.modeAvailable
            width: parent.width
            title: "Telegram-прокси"
            subtitle: naomiTabletBridge && naomiTabletBridge.tgProxyError !== ""
                      ? naomiTabletBridge.tgProxyError
                      : (naomiTabletBridge && naomiTabletBridge.tgProxyActive ? "Локальный прокси запущен" : "Выключен")
            PrilivSwitch {
                checked: naomiTabletBridge ? naomiTabletBridge.tgProxyActive : false
                disabled: naomiTabletBridge ? naomiTabletBridge.tgProxyBusy : true
                onToggled: if (naomiTabletBridge) naomiTabletBridge.toggleTgProxy()
            }
        }

        Column {
            visible: naomiSystemTools.vpnAvailable
            width: parent.width
            spacing: 10

            Rectangle { width: parent.width; height: 1; color: ThemePriliv.rimSoft }

            Text {
                visible: naomiSystemTools.vpnError !== ""
                width: parent.width
                wrapMode: Text.WordWrap
                text: naomiSystemTools.vpnError
                font.family: ThemePriliv.fontBody; font.pixelSize: 13
                color: ThemePriliv.statusDanger
            }

            Flow {
                width: parent.width
                spacing: 8
                PrilivChip {
                    icon: "refresh"
                    text: "Обновить VPN"
                    disabled: naomiSystemTools.busy
                    onClicked: naomiSystemTools.refreshVpn()
                }
                PrilivChip {
                    visible: page.vpnActive
                    danger: true
                    icon: "vpn_key_off"
                    text: "Отключить VPN"
                    disabled: naomiSystemTools.busy
                    onClicked: naomiSystemTools.setVpn("")
                }
            }

            Repeater {
                model: naomiSystemTools.vpnProfiles
                delegate: Rectangle {
                    required property string modelData
                    readonly property bool isCurrent: page.vpnActive && naomiSystemTools.vpnActiveProfile === modelData
                    width: parent.width
                    height: 52
                    radius: 16
                    color: isCurrent ? ThemePriliv.accentSoft
                         : vpnArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: isCurrent ? ThemePriliv.accent : ThemePriliv.rimSoft
                    Row {
                        anchors.left: parent.left; anchors.leftMargin: 16
                        anchors.right: vpnBtnLbl.left; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        Text {
                            visible: isCurrent
                            text: "check_circle"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 19
                            color: ThemePriliv.statusActive
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            width: parent.width - (isCurrent ? 28 : 0)
                            elide: Text.ElideRight
                            text: modelData
                            font.family: ThemePriliv.fontBody; font.pixelSize: 15
                            font.weight: isCurrent ? Font.Bold : Font.Medium
                            color: ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    Text {
                        id: vpnBtnLbl
                        anchors.right: parent.right; anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: isCurrent ? "Активен" : "Подключить"
                        font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Bold
                        color: isCurrent ? ThemePriliv.statusActive : ThemePriliv.accent
                    }
                    MouseArea {
                        id: vpnArea
                        anchors.fill: parent
                        enabled: !naomiSystemTools.busy
                        onClicked: naomiSystemTools.setVpn(isCurrent ? "" : modelData)
                    }
                }
            }
        }
    }
}
