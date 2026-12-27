// Solaris Monolith RightControlPanel (shell_v2/overlays z:40/3):
// Thumb-ergonomic right panel pairing a 2-column control tile grid (Wi-Fi, BT, VPN via vpnActive F0579,
// PopkaLink, pipa-mode, Power Profile, Night/Day, Parakeet STT, Night Filter, Auto-Rotate, TG Proxy,
// selectable VRR >= 48 Hz) with vertical Brightness & Volume MonolithSlider pillars right under the right thumb.
// Zero MonolithSurface/ShaderEffect inside Repeater delegates.
import QtQuick
import Popka.Design

Item {
    id: panel
    property bool open: false
    property real reveal: 0.0
    property bool portrait: width < height

    signal closeRequested()
    signal openSettingsSection(string section)
    signal openPopkaLinkRequested()
    signal screenshotRequested()
    signal areaScreenshotRequested()
    signal powerActionRequested()

    readonly property real panelWidth: portrait ? Math.min(500, parent ? parent.width - 28 : 500) : 430
    readonly property real panelHeight: Math.min(
        Math.max(380, (parent ? parent.height : 900) - Tokens.statusStripHeight - 28),
        Math.max(500, Math.round((parent ? parent.height : 900) * 0.76)))

    visible: reveal > 0.01

    readonly property bool phoneOk: typeof naomiPhone !== "undefined" && naomiPhone !== null && naomiPhone.available
    readonly property bool wifiOn: phoneOk && naomiPhone.wifi && !!naomiPhone.wifi.enabled
    readonly property bool btOn: phoneOk && naomiPhone.bluetooth && !!naomiPhone.bluetooth.powered
    readonly property bool vpnActive: typeof naomiSystemTools !== "undefined" && naomiSystemTools && !!naomiSystemTools.vpnActive
    readonly property bool rxConnected: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && !!naomiDisplayRx.connected
    readonly property string profileId: (phoneOk && naomiPhone.perf && naomiPhone.perf.profile)
                                        ? String(naomiPhone.perf.profile)
                                        : ((typeof naomiSystemTools !== "undefined" && naomiSystemTools && naomiSystemTools.powerProfile)
                                           ? naomiSystemTools.powerProfile : "balanced")
    readonly property bool voiceActive: typeof naomiKeyboard !== "undefined" && naomiKeyboard
                                        && (naomiKeyboard.voiceState === "listening" || naomiKeyboard.voiceState === "processing")
    readonly property real nightWarmth: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.nightWarmth : 0.0

    onOpenChanged: {
        if (open) {
            if (typeof naomiSystemTools !== "undefined" && naomiSystemTools && naomiSystemTools.vpnAvailable)
                naomiSystemTools.refreshVpn()
            if (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) {
                naomiTabletBridge.refreshMode()
                naomiTabletBridge.refreshTgProxy()
            }
        }
    }

    // Reusable batched tile component (pure Rectangle — zero MonolithSurface)
    component ControlCard: Rectangle {
        id: c
        property string icon: "tune"
        property string title: ""
        property string subtitle: ""
        property bool active: false
        property bool coolTone: false
        property bool warnTone: false
        property bool enabledTile: true
        signal toggled()
        signal detailsRequested()

        height: 66
        radius: Tokens.rSm
        opacity: enabledTile ? 1.0 : 0.45
        color: {
            if (cTap.pressed && enabledTile) return Tokens.surface3
            if (active && warnTone) return Tokens.warnSoft
            if (active && coolTone) return Tokens.coolSoft
            if (active) return Tokens.accentSoft
            return Tokens.surface2
        }
        border.width: 1
        border.color: {
            if (active && warnTone) return Tokens.warn
            if (active && coolTone) return Tokens.cool
            if (active) return Tokens.accent
            return Tokens.rim
        }

        Column {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 4

            Row {
                width: parent.width
                spacing: 6
                Text {
                    text: c.icon
                    font.family: Tokens.fontIcons
                    font.pixelSize: 18
                    font.variableAxes: ({ "FILL": c.active ? 1 : 0, "wght": 400 })
                    color: c.active ? (c.warnTone ? Tokens.warn : (c.coolTone ? Tokens.cool : Tokens.accent))
                                    : Tokens.textSecondary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    width: Math.max(30, parent.width - 24)
                    elide: Text.ElideRight
                    text: c.title
                    font.family: Tokens.fontBody
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: c.subtitle
                font.family: Tokens.fontBody
                font.pixelSize: 11
                color: Tokens.textSecondary
            }
        }

        TapHandler {
            id: cTap
            enabled: c.enabledTile
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(10)
                c.toggled()
            }
            onLongPressed: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(16)
                c.detailsRequested()
            }
        }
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

    // Right monolith panel
    Item {
        id: slab
        x: panel.portrait ? Math.round((parent.width - width) * 0.5) : (parent.width - width - 14)
        y: Math.max(Tokens.statusStripHeight + 12, parent.height - height - 14)
        width: panel.panelWidth
        height: panel.panelHeight
        transform: Translate { x: (1.0 - panel.reveal) * (slab.width + 28) }

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rLg
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        Item {
            anchors.fill: parent
            anchors.margins: 16

            // Header with quick Settings / Screenshot / Sleep actions
            Row {
                id: topHeader
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 40
                spacing: 6

                Text {
                    width: Math.max(70, parent.width - actionRow.width - 6)
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: "Управление"
                    font.family: Tokens.fontDisplay
                    font.pixelSize: 19
                    font.weight: Font.Bold
                    color: Tokens.textPrimary
                }

                Row {
                    id: actionRow
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    MonolithButton {
                        width: 38; height: 38
                        icon: "screenshot_monitor"
                        onClicked: { panel.closeRequested(); panel.screenshotRequested() }
                        onLongPressed: { panel.closeRequested(); panel.areaScreenshotRequested() }
                    }
                    MonolithButton {
                        width: 38; height: 38
                        icon: "settings"
                        onClicked: { panel.closeRequested(); panel.openSettingsSection("screen") }
                    }
                    MonolithButton {
                        width: 38; height: 38
                        icon: "power_settings_new"
                        onClicked: { panel.closeRequested(); panel.powerActionRequested() }
                    }
                }
            }

            // Main split body: scrollable tiles on left + 2 vertical thumb sliders on right edge
            Row {
                anchors.top: topHeader.bottom
                anchors.topMargin: 12
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                spacing: 10

                // Left scrollable tile grid
                Flickable {
                    width: Math.max(180, parent.width - pillarsRow.width - 10)
                    height: parent.height
                    contentWidth: width
                    contentHeight: tilesCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: Tokens.flickDecel
                    maximumFlickVelocity: Tokens.flickMaxVelocity
                    pixelAligned: true
                    clip: true

                    Column {
                        id: tilesCol
                        width: parent.width
                        spacing: 10

                        Grid {
                            width: parent.width
                            columns: 2
                            columnSpacing: 8
                            rowSpacing: 8
                            readonly property real tileW: Math.floor((width - columnSpacing) / 2)

                            // 1. Wi-Fi
                            ControlCard {
                                width: parent.tileW
                                icon: panel.wifiOn ? "wifi" : "wifi_off"
                                title: "Wi-Fi"
                                subtitle: panel.phoneOk ? Tokens.wifiSummary(naomiPhone.wifi) : "Нет службы"
                                active: panel.wifiOn
                                enabledTile: panel.phoneOk
                                onToggled: naomiPhone.wifi.call("SetEnabled", [!panel.wifiOn])
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("network") }
                            }

                            // 2. Bluetooth
                            ControlCard {
                                width: parent.tileW
                                icon: panel.btOn ? "bluetooth" : "bluetooth_disabled"
                                title: "Bluetooth"
                                subtitle: panel.phoneOk ? Tokens.btSummary(naomiPhone.bluetooth) : "Нет службы"
                                active: panel.btOn
                                coolTone: true
                                enabledTile: panel.phoneOk
                                onToggled: naomiPhone.bluetooth.call("SetPowered", [!panel.btOn])
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("network") }
                            }

                            // 3. VPN (uses C++ naomiSystemTools.vpnActive — fixes F0579)
                            ControlCard {
                                width: parent.tileW
                                icon: "vpn_key"
                                title: "VPN"
                                subtitle: (typeof naomiSystemTools === "undefined" || !naomiSystemTools || !naomiSystemTools.vpnAvailable)
                                          ? "Недоступно"
                                          : (panel.vpnActive ? (naomiSystemTools.vpnActiveProfile || "Активен") : "Выкл")
                                active: panel.vpnActive
                                enabledTile: typeof naomiSystemTools !== "undefined" && naomiSystemTools && naomiSystemTools.vpnAvailable
                                onToggled: {
                                    if (panel.vpnActive)
                                        naomiSystemTools.setVpn("")
                                    else if (naomiSystemTools.vpnProfiles && naomiSystemTools.vpnProfiles.length > 0)
                                        naomiSystemTools.setVpn(naomiSystemTools.vpnProfiles[0])
                                    else {
                                        panel.closeRequested()
                                        panel.openSettingsSection("network")
                                    }
                                }
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("network") }
                            }

                            // 4. PopkaLink
                            ControlCard {
                                width: parent.tileW
                                icon: "desktop_windows"
                                title: "PopkaLink"
                                subtitle: panel.rxConnected ? (Math.round(naomiDisplayRx.fps || 120) + " FPS") : "Готов"
                                active: panel.rxConnected
                                coolTone: true
                                onToggled: { panel.closeRequested(); panel.openPopkaLinkRequested() }
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("popkalink") }
                            }

                            // 5. Night / Day Polarity
                            ControlCard {
                                width: parent.tileW
                                icon: Tokens.isDay ? "light_mode" : "dark_mode"
                                title: "Тема"
                                subtitle: Tokens.isDay ? "День" : "Ночь"
                                active: Tokens.isDay
                                onToggled: {
                                    if (typeof naomiSolaris !== "undefined" && naomiSolaris)
                                        naomiSolaris.themePolarity = Tokens.isDay ? "dark" : "light"
                                }
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("appearance") }
                            }

                            // 6. Parakeet STT Voice Dictation
                            ControlCard {
                                width: parent.tileW
                                icon: "mic"
                                title: "Parakeet STT"
                                subtitle: panel.voiceActive ? "Слушаю…" : "Голос RU/EN"
                                active: panel.voiceActive
                                enabledTile: typeof naomiKeyboard !== "undefined" && naomiKeyboard !== null
                                onToggled: if (naomiKeyboard) naomiKeyboard.toggleVoice()
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("input") }
                            }

                            // 7. pipa-mode Security Mode
                            ControlCard {
                                width: parent.tileW
                                icon: "shield"
                                title: "pipa-mode"
                                subtitle: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) ? naomiTabletBridge.modeLabel : "—"
                                active: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.modeEffective === "away"
                                enabledTile: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.modeAvailable
                                onToggled: if (naomiTabletBridge) naomiTabletBridge.cycleSecurityMode()
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("network") }
                            }

                            // 8. Power Profile (SM8250)
                            ControlCard {
                                width: parent.tileW
                                icon: panel.profileId === "eco" ? "eco"
                                    : panel.profileId === "performance" ? "rocket_launch" : "balance"
                                title: "Питание"
                                subtitle: Tokens.profileLabel(panel.profileId)
                                active: panel.profileId !== "eco"
                                warnTone: panel.profileId === "performance"
                                onToggled: {
                                    if (typeof naomiSystemTools !== "undefined" && naomiSystemTools) {
                                        const next = panel.profileId === "eco" ? "balanced"
                                                   : panel.profileId === "balanced" ? "performance" : "eco"
                                        naomiSystemTools.setPowerProfile(next)
                                    }
                                }
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("system") }
                            }

                            // 9. Night Warmth Filter
                            ControlCard {
                                width: parent.tileW
                                icon: "nightlight"
                                title: "Тёплый свет"
                                subtitle: Tokens.isDay ? "Приглушён днём"
                                        : (panel.nightWarmth > 0.05 ? (Math.round(panel.nightWarmth * 100) + "%") : "Выкл")
                                active: !Tokens.isDay && panel.nightWarmth > 0.05
                                warnTone: true
                                onToggled: {
                                    if (typeof naomiDisplay !== "undefined" && naomiDisplay)
                                        naomiDisplay.setNightWarmth(panel.nightWarmth > 0.05 ? 0.0 : 0.32)
                                }
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("screen") }
                            }

                            // 10. Auto-Rotate
                            ControlCard {
                                width: parent.tileW
                                icon: (typeof naomiDisplay !== "undefined" && naomiDisplay && naomiDisplay.autoRotate)
                                      ? "screen_rotation" : "screen_lock_rotation"
                                title: "Поворот"
                                subtitle: (typeof naomiDisplay !== "undefined" && naomiDisplay && naomiDisplay.autoRotate)
                                          ? "Авто" : (((typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.sceneRotation : 0) + "°")
                                active: typeof naomiDisplay !== "undefined" && naomiDisplay && naomiDisplay.autoRotate
                                onToggled: if (typeof naomiDisplay !== "undefined" && naomiDisplay) naomiDisplay.autoRotate = !naomiDisplay.autoRotate
                                onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("screen") }
                            }
                        }

                        // Selectable VRR Refresh Rates (>= 48 Hz, excluding 30 Hz idle)
                        Rectangle {
                            visible: typeof naomiDisplay !== "undefined" && naomiDisplay
                                     && naomiDisplay.selectableRefreshRates && naomiDisplay.selectableRefreshRates.length > 0
                            width: parent.width
                            height: vrrCol.implicitHeight + 18
                            radius: Tokens.rSm
                            color: Tokens.surface2
                            border.width: 1
                            border.color: Tokens.rim

                            Column {
                                id: vrrCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 9
                                spacing: 7

                                Text {
                                    text: "ЧАСТОТА VRR · " + ((typeof naomiDisplay !== "undefined" && naomiDisplay)
                                          ? Math.round(naomiDisplay.refreshHz || 120) : 120) + " Гц"
                                    font.family: Tokens.fontMono
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    color: Tokens.textMuted
                                }

                                Flow {
                                    width: parent.width
                                    spacing: 6

                                    Repeater {
                                        model: (typeof naomiDisplay !== "undefined" && naomiDisplay)
                                               ? naomiDisplay.selectableRefreshRates : []
                                        delegate: Rectangle {
                                            required property int modelData
                                            readonly property int baseHz: (typeof naomiDisplay !== "undefined" && naomiDisplay)
                                                                          ? Math.round(naomiDisplay.baseRefreshHz || naomiDisplay.refreshHz) : 120
                                            readonly property bool selected: Math.abs(baseHz - modelData) < 1
                                            height: 34
                                            width: hzLbl.implicitWidth + 18
                                            radius: Tokens.rXs
                                            color: selected ? Tokens.accent : (hzTap.pressed ? Tokens.surface3 : Tokens.surface1)
                                            border.width: 1
                                            border.color: selected ? Tokens.accent : Tokens.rim

                                            Text {
                                                id: hzLbl
                                                anchors.centerIn: parent
                                                text: modelData + " Гц"
                                                font.family: Tokens.fontMono
                                                font.pixelSize: 11
                                                font.weight: Font.Bold
                                                color: selected ? Tokens.accentText : Tokens.textPrimary
                                            }
                                            TapHandler {
                                                id: hzTap
                                                onTapped: if (typeof naomiDisplay !== "undefined" && naomiDisplay) naomiDisplay.setRefresh(modelData)
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        // Full-width TG-proxy card when available
                        ControlCard {
                            visible: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.tgProxyAvailable
                            width: parent.width
                            height: 54
                            icon: "send"
                            title: "Telegram-прокси"
                            subtitle: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge)
                                      ? (naomiTabletBridge.tgProxyActive ? "Активен" : "Выкл") : "—"
                            active: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.tgProxyActive
                            coolTone: true
                            onToggled: if (naomiTabletBridge) naomiTabletBridge.toggleTgProxy()
                            onDetailsRequested: { panel.closeRequested(); panel.openSettingsSection("network") }
                        }
                    }
                }

                // Right vertical thumb pillars (Brightness & Volume)
                Row {
                    id: pillarsRow
                    height: parent.height
                    spacing: 8

                    MonolithSlider {
                        width: 58
                        height: parent.height
                        vertical: true
                        icon: (typeof naomiPower !== "undefined" && naomiPower && naomiPower.autoBrightness)
                              ? "brightness_auto" : "brightness_6"
                        label: "Свет"
                        value: (typeof naomiPower !== "undefined" && naomiPower) ? naomiPower.brightness : 0.6
                        fillColor: Tokens.accent
                        onIconClicked: if (typeof naomiPower !== "undefined" && naomiPower) naomiPower.autoBrightness = !naomiPower.autoBrightness
                        onMoved: (v) => { if (typeof naomiPower !== "undefined" && naomiPower) naomiPower.brightness = v }
                        onCommitted: (v) => { if (typeof naomiPower !== "undefined" && naomiPower) naomiPower.brightness = v }
                    }

                    MonolithSlider {
                        width: 58
                        height: parent.height
                        vertical: true
                        icon: !panel.phoneOk ? "volume_off"
                            : naomiPhone.audio.muted ? "volume_off"
                            : naomiPhone.audio.volume > 50 ? "volume_up" : "volume_down"
                        label: "Звук"
                        value: panel.phoneOk ? (naomiPhone.audio.volume / 100.0) : 0
                        muted: panel.phoneOk && naomiPhone.audio.muted
                        interactive: panel.phoneOk
                        fillColor: Tokens.cool
                        onIconClicked: if (panel.phoneOk) naomiPhone.audio.call("SetMuted", [!naomiPhone.audio.muted])
                        onMoved: (v) => {
                            if (!panel.phoneOk) return
                            if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                            naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                        }
                        onCommitted: (v) => {
                            if (!panel.phoneOk) return
                            if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                            naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
                        }
                    }
                }
            }
        }
    }
}
