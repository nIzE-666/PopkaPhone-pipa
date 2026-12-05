// Раздел «Система и службы» — профили SM8250, сон, железо, службы планшета, время, обслуживание и перезагрузка.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    property bool rebootArmed: false
    Timer { id: rebootArmTimer; interval: 4000; onTriggered: page.rebootArmed = false }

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
