// Раздел «Батарея и заряд» — заряд/температура/ток, лимиты, защита и здоровье аккумулятора.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    readonly property var ch: naomiPhone.charge
    readonly property int level: naomiPhone.available ? naomiPhone.battery.percent : 0
    property var sample: ({})
    property var health: ({})
    property var history: null
    readonly property bool sampleKnown: sample.batteryC !== undefined
    readonly property real tempC: sampleKnown ? sample.batteryC : 0
    readonly property bool healthReady: health.fullMah !== undefined
    readonly property int capPct: healthReady && health.designMah > 0
                                  ? Math.round(health.fullMah / health.designMah * 100) : 0
    readonly property int safeMinUpper: Math.max(50, ch.minUpper || 0)
    readonly property int safeUpper: Math.max(safeMinUpper, ch.upper || 80)
    readonly property int safeLower: Math.min(ch.lower || 75, safeUpper - 5)
    readonly property var modes: [
        { id: "daily", name: "Каждый день", sub: "75–80% · бережно", up: 80, lo: 75 },
        { id: "dock", name: "Только док", sub: "45–55% · от сети", up: 55, lo: 45 },
        { id: "custom", name: "Своё", sub: safeLower + "–" + safeUpper + "%", up: safeUpper, lo: safeLower },
        { id: "off", name: "Без предела", sub: "до 100%", up: 100, lo: 97 }
    ].filter(m => m.id !== "dock" || !(ch.minUpper > m.up))

    function formatMa(v) {
        const n = Math.round(v || 0)
        return (n > 0 ? "+" : "") + n + " мА"
    }

    function stateLabel() {
        switch (ch.state) {
        case "charging": return "Заряжается до " + ch.stop + "%"
        case "holding": return "Удерживает " + level + "%"
        case "resting": return "Пауза до " + ch.start + "%"
        case "hot": return "Пауза: перегрев батареи"
        case "full": return "До 100% один раз"
        case "calibrating": return "Калибровка батареи"
        case "learning": return "Обучение контроллера заряда"
        case "draining": return "Снижение до " + ch.stop + "%"
        case "short": return "Слабый кабель"
        default: return "От батареи"
        }
    }

    function grp(v) { return String(Math.round(v)).replace(/\B(?=(\d{3})+(?!\d))/g, " ") }

    function refreshHealth() {
        if (!naomiPhone.available) return
        naomiPhone.charge.call("Health", [], h => page.health = h || ({}))
        naomiPhone.battery.call("History", [7 * 86400, 168], h => page.history = h)
    }

    Timer {
        interval: 2500
        running: page.visible && naomiPhone.available
        repeat: true
        triggeredOnStart: true
        onTriggered: naomiPhone.battery.call("Sample", [], s => page.sample = s || ({}))
    }
    onVisibleChanged: if (visible) refreshHealth()
    Component.onCompleted: if (visible) refreshHealth()

    // ---------- 1. Сводка заряда и температуры ----------
    SettingsCard {
        width: page.width
        icon: naomiPhone.battery.charging ? "battery_charging_full" : "battery_full"
        iconColor: page.tempC >= 40 ? ThemePriliv.statusDanger : ThemePriliv.statusActive
        title: "Батарея · " + page.level + "%"
        subtitle: page.stateLabel()
        badge: page.sampleKnown ? (page.tempC.toFixed(1) + " °C") : "—"
        badgeColor: page.tempC >= 40 ? ThemePriliv.statusDanger
                  : page.tempC >= 35 ? ThemePriliv.statusWarn : ThemePriliv.statusActive

        // Прогресс-бар уровня заряда
        Rectangle {
            width: parent.width
            height: 22
            radius: 11
            color: ThemePriliv.surfaceRaised
            border.width: 1
            border.color: ThemePriliv.rimSoft
            clip: true

            Rectangle {
                height: parent.height
                width: Math.max(22, Math.round(parent.width * Math.max(0, Math.min(1, page.level / 100))))
                radius: 11
                color: page.level <= 15 ? ThemePriliv.statusDanger
                     : naomiPhone.battery.charging ? ThemePriliv.statusActive : ThemePriliv.accent
                Behavior on width {
                    enabled: !ThemePriliv.reducedMotion
                    NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
                }
            }
        }

        Grid {
            width: parent.width
            columns: page.width >= 560 ? 4 : 2
            columnSpacing: 12
            rowSpacing: 12
            readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
            Repeater {
                model: [
                    { label: "Ток", val: page.sampleKnown ? page.formatMa(page.sample.currentMa) : "—" },
                    { label: "Темп. батареи", val: page.sampleKnown ? (page.tempC.toFixed(1) + " °C") : "—" },
                    { label: "Темп. корпуса", val: naomiPhone.perf.skinTempC > 0 ? (naomiPhone.perf.skinTempC.toFixed(1) + " °C") : "—" },
                    { label: "Темп. CPU", val: page.sampleKnown && page.sample.cpuC !== undefined ? (page.sample.cpuC.toFixed(1) + " °C") : "—" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    width: parent.tileW
                    height: 62
                    radius: 16
                    color: ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: ThemePriliv.rimSoft
                    Column {
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 8; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: modelData.val
                            font.family: ThemePriliv.fontDisplay
                            font.pixelSize: 17
                            font.weight: Font.Bold
                            color: ThemePriliv.textPrimary
                        }
                        Text {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: modelData.label
                            font.family: ThemePriliv.fontBody
                            font.pixelSize: 12
                            color: ThemePriliv.textSecondary
                        }
                    }
                }
            }
        }
    }

    // ---------- 2. Режим заряда и защита ----------
    SettingsCard {
        width: page.width
        icon: "bolt"
        iconColor: ThemePriliv.accent
        title: "Режим заряда и защита"
        subtitle: "Бережное ограничение верхнего порога продлевает срок службы батареи"

        Grid {
            width: parent.width
            columns: page.width >= 560 ? Math.min(3, page.modes.length) : (page.width >= 420 ? 2 : 1)
            columnSpacing: 10
            rowSpacing: 10
            readonly property real w2: Math.floor((width - columnSpacing * (columns - 1)) / columns)

            Repeater {
                model: page.modes
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool sel: page.ch.mode === modelData.id
                    width: parent.w2
                    height: 68
                    radius: 18
                    color: sel ? ThemePriliv.accentSoft
                         : mArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: sel ? 1.5 : 1
                    border.color: sel ? ThemePriliv.accent : ThemePriliv.rimColor

                    Column {
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.leftMargin: 16; anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 2
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: modelData.name
                            font.family: ThemePriliv.fontBody; font.pixelSize: 15; font.weight: Font.Bold
                            color: sel ? ThemePriliv.accent : ThemePriliv.textPrimary
                        }
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: modelData.sub
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13
                            color: ThemePriliv.textSecondary
                        }
                    }

                    MouseArea {
                        id: mArea
                        anchors.fill: parent
                        onClicked: page.ch.call("SetMode", [modelData.id])
                    }
                }
            }
        }

        SettingsRow {
            visible: page.ch.mode === "custom"
            divider: true
            width: parent.width
            title: "Заряжать до"
            subtitle: "Верхний порог остановки заряда"
            PrilivStepper {
                value: page.safeUpper
                from: page.safeMinUpper
                to: 100
                step: 5
                unit: "%"
                onMoved: (v) => page.ch.call("SetLimits", [v, Math.min(page.safeLower, v - 5)])
            }
        }

        SettingsRow {
            visible: page.ch.mode === "custom"
            divider: true
            width: parent.width
            title: "Возобновлять ниже"
            subtitle: "Нижний порог повторного старта заряда"
            PrilivStepper {
                value: page.safeLower
                from: 20
                to: Math.max(25, page.safeUpper - 5)
                step: 5
                unit: "%"
                onMoved: (v) => page.ch.call("SetLimits", [page.safeUpper, v])
            }
        }

        PrilivChip {
            visible: page.ch.mode !== "off"
            icon: "battery_charging_full"
            text: page.ch.fullOnce ? "До 100% один раз · Отменить" : "Зарядить до 100% один раз"
            active: page.ch.fullOnce
            onClicked: page.ch.call("ChargeFull", [!page.ch.fullOnce])
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Защита от перегрева"
            subtitle: "Пауза заряда выше 40 °C до остывания до 37 °C"
            PrilivSwitch {
                checked: page.ch.heat
                onToggled: (v) => page.ch.call("SetOption", ["heat", v])
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Ежемесячная калибровка процентов"
            subtitle: "Раз в месяц в прохладе полный цикл до 100%"
            PrilivSwitch {
                checked: page.ch.calibrate
                onToggled: (v) => page.ch.call("SetOption", ["calibrate", v])
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Аккуратное выключение на 3%"
            subtitle: "Не допускает глубокого разряда в ноль"
            PrilivSwitch {
                checked: page.ch.lowOff
                onToggled: (v) => page.ch.call("SetOption", ["lowoff", v])
            }
        }
    }

    // ---------- 3. Здоровье батареи ----------
    SettingsCard {
        width: page.width
        icon: "favorite"
        iconColor: ThemePriliv.statusActive
        title: "Здоровье аккумулятора"
        subtitle: page.healthReady
                  ? (page.grp(page.health.fullMah) + " из " + page.grp(page.health.designMah) + " мА·ч · " + page.health.cycles + " циклов")
                  : "Чтение телеметрии контроллера…"
        badge: page.healthReady ? (page.capPct + "%") : "…"
        badgeColor: page.capPct >= 85 ? ThemePriliv.statusActive : ThemePriliv.statusWarn

        Grid {
            visible: page.healthReady
            width: parent.width
            columns: page.width >= 420 ? 2 : 1
            columnSpacing: 12
            rowSpacing: 12
            readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)
            Repeater {
                model: page.healthReady ? [
                    { k: "Остаток ёмкости", v: page.capPct + "% (" + page.grp(page.health.fullMah) + " мА·ч)" },
                    { k: "Циклы заряда", v: String(page.health.cycles) },
                    { k: "Сопротивление", v: (page.health.resistanceMohm > 0) ? (page.health.resistanceMohm + " мОм") : "—" },
                    { k: "Напряжение покоя", v: (page.health.ocvMv > 0) ? ((page.health.ocvMv / 1000).toFixed(2) + " В") : "—" }
                ] : []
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
                            font.family: ThemePriliv.fontBody; font.pixelSize: 15; font.weight: Font.Bold
                            color: ThemePriliv.textPrimary
                        }
                    }
                }
            }
        }

        // Родной график заряда за неделю в стиле «Прилив» (без устаревшего DeskStyle)
        Rectangle {
            visible: page.history && page.history.level && page.history.level.length > 0
            width: parent.width
            height: 112
            radius: 16
            color: ThemePriliv.surfaceRaised
            border.width: 1
            border.color: ThemePriliv.rimSoft
            clip: true

            Row {
                anchors.fill: parent
                anchors.leftMargin: 12; anchors.rightMargin: 12
                anchors.topMargin: 16; anchors.bottomMargin: 22
                spacing: 2
                readonly property var samples: {
                    const src = (page.history && page.history.level) ? page.history.level : []
                    if (src.length <= 48) return src
                    const step = src.length / 48
                    const out = []
                    for (let i = 0; i < 48; ++i)
                        out.push(src[Math.min(src.length - 1, Math.floor(i * step))])
                    return out
                }
                Repeater {
                    model: parent.samples
                    delegate: Item {
                        required property var modelData
                        width: Math.max(2, (parent.width - (parent.samples.length - 1) * 2) / Math.max(1, parent.samples.length))
                        height: parent.height
                        Rectangle {
                            visible: modelData >= 0
                            anchors.bottom: parent.bottom
                            width: parent.width
                            height: Math.max(3, Math.round(parent.height * Math.max(0, Math.min(1, modelData / 100))))
                            radius: 2
                            color: modelData <= 20 ? ThemePriliv.statusDanger
                                 : modelData >= 80 ? ThemePriliv.statusActive : ThemePriliv.accent
                            opacity: 0.88
                        }
                    }
                }
            }
            Text {
                anchors.left: parent.left; anchors.bottom: parent.bottom
                anchors.leftMargin: 12; anchors.bottomMargin: 4
                text: "История заряда за 7 дней (0–100%)"
                font.family: ThemePriliv.fontBody; font.pixelSize: 11
                color: ThemePriliv.textMuted
            }
        }
    }
}
