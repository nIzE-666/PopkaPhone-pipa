// Раздел «Система и службы» — профили SM8250, сон, железо, службы планшета, время, обслуживание и перезагрузка.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    property bool rebootArmed: false
    property string selectedProfileApp: (sw && sw.profileAppId) ? sw.profileAppId : "telegram"
    Timer { id: rebootArmTimer; interval: 4000; onTriggered: page.rebootArmed = false }

    Connections {
        target: page.sw || null
        function onProfileScrollRevChanged() {
            if (page.sw && page.sw.profileAppId)
                page.selectedProfileApp = page.sw.profileAppId
        }
    }

    readonly property var selectedProfile: (typeof naomiProfiles !== "undefined" && naomiProfiles)
                                           ? (naomiProfiles.version, naomiProfiles.profileFor(page.selectedProfileApp))
                                           : null

    readonly property string profileId: (naomiPhone.available && naomiPhone.perf.profile)
                                        ? naomiPhone.perf.profile
                                        : (naomiSystemTools.powerProfile || "balanced")

    function formatTimezone(tz) {
        const s = String(tz || "")
        if (s === "Europe/Moscow") return "Москва (UTC+3)"
        if (s === "Asia/Yekaterinburg") return "Екатеринбург (UTC+5)"
        if (s === "Asia/Novosibirsk") return "Новосибирск (UTC+7)"
        if (s === "Asia/Irkutsk") return "Иркутск (UTC+8)"
        if (s === "Asia/Yakutsk") return "Якутск (UTC+9)"
        if (s === "Asia/Vladivostok") return "Владивосток (UTC+10)"
        if (s === "UTC" || s === "Etc/UTC") return "UTC"
        return s || "—"
    }

    onVisibleChanged: if (visible) naomiSystemTools.refreshSystemInfo()
    Component.onCompleted: if (visible) naomiSystemTools.refreshSystemInfo()

    // ---------- 1. Профиль производительности SM8250 ----------
    SettingsCard {
        width: page.width
        icon: "speed"
        iconColor: ThemePriliv.accent
        title: "Профиль производительности SM8250"
        subtitle: naomiPhone.perf.thermalLevel > 0
                  ? ("Активна термозащита корпуса · уровень " + naomiPhone.perf.thermalLevel)
                  : "Управление частотами CPU/GPU, VRR и термозащитой (39/42/45 °C)"
        badge: ThemePriliv.profileLabel(page.profileId)
        badgeColor: page.profileId === "performance" ? ThemePriliv.statusWarn
                  : page.profileId === "eco" ? ThemePriliv.statusActive : ThemePriliv.accent

        Grid {
            width: parent.width
            columns: page.width >= 540 ? 3 : 1
            columnSpacing: 10
            rowSpacing: 10
            readonly property real w3: Math.floor((width - columnSpacing * (columns - 1)) / columns)

            Repeater {
                model: [
                    { id: "eco", icon: "eco", name: "Эконом", sub: "60 Гц · макс. автономность" },
                    { id: "balanced", icon: "balance", name: "Баланс", sub: "120→30 Гц · быстрый отклик" },
                    { id: "performance", icon: "rocket_launch", name: "Максимум", sub: "144 Гц · полная мощность" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool sel: page.profileId === modelData.id
                    width: parent.w3
                    height: 86
                    radius: 18
                    color: sel ? ThemePriliv.accentSoft
                         : pArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: sel ? 1.5 : 1
                    border.color: sel ? ThemePriliv.accent : ThemePriliv.rimColor

                    Column {
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 14; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4
                        Row {
                            spacing: 6
                            Text {
                                text: modelData.icon
                                font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                                color: sel ? ThemePriliv.accent : ThemePriliv.focus
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: modelData.name
                                font.family: ThemePriliv.fontBody; font.pixelSize: 15; font.weight: Font.Bold
                                color: sel ? ThemePriliv.accent : ThemePriliv.textPrimary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: modelData.sub
                            font.family: ThemePriliv.fontBody; font.pixelSize: 12
                            color: ThemePriliv.textSecondary
                        }
                    }

                    MouseArea {
                        id: pArea
                        anchors.fill: parent
                        enabled: !naomiSystemTools.systemBusy
                        onClicked: naomiSystemTools.setPowerProfile(modelData.id)
                    }
                }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Режим сервера (не засыпать)"
            subtitle: "Планшет остаётся в сети при погашенном экране"
            PrilivSwitch {
                checked: naomiPhone.available && naomiPhone.perf.stayAwake
                onToggled: (v) => naomiSystemTools.setStayAwake(v)
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Глубокий сон (mem-suspend)"
            subtitle: "Уход в глубокий сон через 15 с от батареи без SSH/зарядки"
            PrilivSwitch {
                checked: naomiPhone.available && naomiPhone.perf.deepSuspend
                onToggled: (v) => naomiSystemTools.setDeepSuspend(v)
            }
        }
    }

    // ---------- 2. Об устройстве и телеметрия ----------
    SettingsCard {
        width: page.width
        icon: "tablet"
        iconColor: ThemePriliv.focus
        title: "Xiaomi Pad 6 (pipa)"
        subtitle: "PopkaPhone · Ubuntu Touch 26.04 · Halium 13 (слот _b)"
        badge: naomiSystemTools.sysInfo.ip || "Нет IP"
        badgeColor: naomiSystemTools.sysInfo.ip ? ThemePriliv.statusActive : ThemePriliv.textMuted

        Grid {
            width: parent.width
            columns: page.width >= 420 ? 2 : 1
            columnSpacing: 10
            rowSpacing: 10
            readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
            Repeater {
                model: [
                    { k: "CPU / Корпус", v: (naomiSystemTools.sysInfo.cpuTemp || "—") + " / "
                                          + (naomiPhone.perf.skinTempC > 0 ? naomiPhone.perf.skinTempC.toFixed(1) : (naomiSystemTools.sysInfo.skinTemp || "—")) + " °C" },
                    { k: "ZRAM", v: (naomiSystemTools.sysInfo.zramUsedMb || 0) + " / " + (naomiSystemTools.sysInfo.zramTotalMb || 0) + " МБ" },
                    { k: "Диск свободно", v: (naomiSystemTools.sysInfo.diskFreeGb || "—") + " / " + (naomiSystemTools.sysInfo.diskTotalGb || "—") + " ГБ" },
                    { k: "Часовой пояс", v: page.formatTimezone(naomiSystemTools.sysInfo.timezone) }
                ]
                delegate: Rectangle {
                    required property var modelData
                    width: parent.tileW
                    height: 58
                    radius: 16
                    color: ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: ThemePriliv.rimSoft
                    Column {
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 14; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: modelData.k
                            font.family: ThemePriliv.fontBody; font.pixelSize: 12
                            color: ThemePriliv.textSecondary
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: modelData.v
                            font.family: ThemePriliv.fontMono; font.pixelSize: 13; font.weight: Font.DemiBold
                            color: ThemePriliv.textPrimary
                        }
                    }
                }
            }
        }

        Text {
            width: parent.width
            elide: Text.ElideRight
            text: "Ядро: " + (naomiSystemTools.sysInfo.kernel || "—")
            font.family: ThemePriliv.fontMono; font.pixelSize: 12
            color: ThemePriliv.textMuted
        }

        Text {
            visible: naomiSystemTools.systemStatus !== ""
            width: parent.width
            wrapMode: Text.WordWrap
            text: naomiSystemTools.systemStatus
            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Medium
            color: ThemePriliv.statusWarn
        }

        PrilivChip {
            icon: "refresh"
            text: "Обновить данные"
            disabled: naomiSystemTools.systemBusy
            onClicked: naomiSystemTools.refreshSystemInfo()
        }
    }

    // ---------- 3. Системные службы ----------
    SettingsCard {
        width: page.width
        icon: "dns"
        iconColor: ThemePriliv.statusActive
        title: "Службы планшета"
        subtitle: "Фоновые сервисы PopkaPhone"

        Repeater {
            model: naomiSystemTools.services
            delegate: SettingsRow {
                required property var modelData
                required property int index
                divider: index > 0
                width: parent.width
                title: modelData.name
                subtitle: modelData.desc
                PrilivSwitch {
                    checked: !!modelData.active
                    disabled: naomiSystemTools.systemBusy || !modelData.controllable
                    onToggled: (v) => naomiSystemTools.toggleService(modelData.id, v)
                }
            }
        }

        PrilivChip {
            visible: naomiSystemTools.localSendAvailable
            icon: "share"
            text: "Открыть LocalSend (передача файлов по LAN)"
            onClicked: {
                if (typeof naomiApps !== "undefined" && naomiApps && naomiSystemTools.localSendBin !== "")
                    naomiApps.run("localsend", naomiSystemTools.localSendBin, naomiDesk.scale, [], false)
                else
                    naomiSystemTools.launchLocalSend()
            }
        }
    }

    // ---------- 3.5. Профили сцены приложений (Per-App VRR / Тач / Скролл / Заморозка) ----------
    SettingsCard {
        visible: typeof naomiProfiles !== "undefined" && naomiProfiles !== null
        width: page.width
        icon: "app_settings_alt"
        iconColor: ThemePriliv.accent
        title: "Профили приложений (Прилив 2.0)"
        subtitle: "Индивидуальный режим касаний, множитель скролла, частота VRR и защита от заморозки"
        badge: page.selectedProfile && page.selectedProfile.isCustom ? "Свой" : "Авто"
        badgeColor: page.selectedProfile && page.selectedProfile.isCustom ? ThemePriliv.accent : ThemePriliv.focus

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: (typeof naomiProfiles !== "undefined" && naomiProfiles) ? naomiProfiles.profiles : []
                delegate: PrilivChip {
                    required property var modelData
                    icon: modelData.icon || "apps"
                    text: modelData.title || modelData.appId
                    active: page.selectedProfileApp === modelData.appId
                    onClicked: page.selectedProfileApp = modelData.appId
                }
            }
        }

        Column {
            visible: page.selectedProfile !== null
            width: parent.width
            spacing: 10

            Text {
                text: "Режим касаний и скролла"
                font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                color: ThemePriliv.textSecondary
            }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: [
                        { id: "auto", label: "Авто" },
                        { id: "native", label: "Нативный тач" },
                        { id: "pointer", label: "Указатель + инерция" },
                        { id: "pointer-no-fling", label: "Указатель (без инерции)" }
                    ]
                    PrilivChip {
                        required property var modelData
                        text: modelData.label
                        active: page.selectedProfile && page.selectedProfile.touchMode === modelData.id
                        onClicked: naomiProfiles.setOverride(page.selectedProfileApp, { touchMode: modelData.id })
                    }
                }
            }

            Text {
                text: "Частота экрана VRR для приложения"
                font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                color: ThemePriliv.textSecondary
            }
            Flow {
                width: parent.width
                spacing: 8
                Repeater {
                    model: [
                        { hz: 0, label: "Как система" },
                        { hz: 60, label: "60 Гц" },
                        { hz: 120, label: "120 Гц" },
                        { hz: 144, label: "144 Гц" }
                    ]
                    PrilivChip {
                        required property var modelData
                        text: modelData.label
                        active: page.selectedProfile && page.selectedProfile.targetVrrHz === modelData.hz
                        onClicked: naomiProfiles.setOverride(page.selectedProfileApp, { targetVrrHz: modelData.hz })
                    }
                }
            }

            SettingsRow {
                divider: true
                width: parent.width
                title: "Множитель скорости скролла"
                subtitle: "Тонкая подстройка скорости прокрутки именно для этого приложения"
                PrilivStepper {
                    value: Math.round((page.selectedProfile ? (page.selectedProfile.scrollMultiplier || 1.0) : 1.0) * 100)
                    from: 20
                    to: 250
                    step: 10
                    unit: "%"
                    onMoved: (v) => naomiProfiles.setOverride(page.selectedProfileApp, { scrollMultiplier: Math.round(v) / 100.0 })
                }
            }

            SettingsRow {
                divider: true
                width: parent.width
                title: "Не замораживать в фоне (Keep Awake)"
                subtitle: "Отключает cgroup.freeze через 15 с после сворачивания"
                PrilivSwitch {
                    checked: page.selectedProfile ? !!page.selectedProfile.keepAwake : false
                    onToggled: (v) => naomiProfiles.setOverride(page.selectedProfileApp, { keepAwake: v })
                }
            }

            PrilivChip {
                visible: page.selectedProfile && !!page.selectedProfile.isCustom
                icon: "restart_alt"
                text: "Сбросить профиль по умолчанию"
                onClicked: naomiProfiles.resetOverride(page.selectedProfileApp)
            }
        }
    }

    // ---------- 4. Время, обслуживание и питание ----------
    SettingsCard {
        width: page.width
        icon: "schedule"
        iconColor: ThemePriliv.statusWarn
        title: "Время, обслуживание и перезагрузка"
        subtitle: "Часовой пояс, синхронизация NTP и переключение слота"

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
                PrilivChip {
                    required property var modelData
                    text: modelData.name
                    active: naomiSystemTools.sysInfo.timezone === modelData.tz
                    disabled: naomiSystemTools.systemBusy
                    onClicked: naomiSystemTools.setTimezone(modelData.tz)
                }
            }
        }

        Flow {
            width: parent.width
            spacing: 8
            PrilivChip {
                icon: "sync"
                text: "Синхронизировать NTP"
                disabled: naomiSystemTools.systemBusy
                onClicked: naomiSystemTools.syncTime()
            }
            PrilivChip {
                icon: "cleaning_services"
                text: "Очистить журнал (20 МБ)"
                disabled: naomiSystemTools.systemBusy
                onClicked: naomiSystemTools.cleanJournal()
            }
            PrilivChip {
                icon: "restart_alt"
                danger: page.rebootArmed
                text: page.rebootArmed ? "Подтвердить перезагрузку" : "Перезагрузить планшет"
                onClicked: {
                    if (page.rebootArmed) {
                        page.rebootArmed = false
                        naomiPhone.system.call("Reboot")
                    } else {
                        page.rebootArmed = true
                        rebootArmTimer.restart()
                    }
                }
            }
            PrilivChip {
                visible: naomiSystemTools.androidAvailable
                icon: "android"
                danger: true
                text: "В Android (One UI)"
                onClicked: {
                    if (page.sw && page.sw.desk)
                        page.sw.desk.confirmOneUiOpen = true
                }
            }
        }
    }
}
