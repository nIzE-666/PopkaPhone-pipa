// Домашний экран «Прилив» (1440×900 dp / 900×1440 dp).
// Слева: крупные светящиеся часы + дата, системная карточка (заряд %, температура °C, профиль)
// и компактный медиаплеер MPRIS (или обзор сети/безопасности при отсутствии активного плеера).
// Центр и правая часть оставлены свободными для светового горизонта и раскрывающейся справа шторки.
import QtQuick
import Popka.Ui

Item {
    id: home
    property date now: new Date()
    property bool clock24h: true
    property bool portrait: width < height

    signal openSettingsRequested()
    signal openQuickSettingsRequested()
    signal openDrawerRequested()
    signal openSpotlightRequested()

    function formatHoursMinutes(d) {
        let h = d.getHours()
        if (!clock24h) {
            h = h % 12
            if (h === 0) h = 12
        }
        const hh = clock24h ? (h < 10 ? "0" + h : "" + h) : "" + h
        const mm = d.getMinutes() < 10 ? "0" + d.getMinutes() : "" + d.getMinutes()
        return hh + ":" + mm
    }

    function formatRussianDate(d) {
        const days = ["воскресенье", "понедельник", "вторник", "среда", "четверг", "пятница", "суббота"]
        const months = ["января", "февраля", "марта", "апреля", "мая", "июня",
                        "июля", "августа", "сентября", "октября", "ноября", "декабря"]
        const wd = days[d.getDay()]
        return wd.charAt(0).toUpperCase() + wd.slice(1) + ", " + d.getDate() + " " + months[d.getMonth()]
    }

    readonly property int batPct: naomiPhone.available ? naomiPhone.battery.percent : -1
    readonly property bool batCharging: naomiPhone.available && naomiPhone.battery.charging
    readonly property real skinTemp: naomiPhone.available && naomiPhone.perf.skinTempC > 0
                                     ? naomiPhone.perf.skinTempC
                                     : parseFloat(naomiSystemTools.sysInfo.skinTemp || "0")
    readonly property string tempText: skinTemp > 1 ? (skinTemp.toFixed(0) + " °C") : "Нет данных"
    readonly property string profileId: (naomiPhone.available && naomiPhone.perf.profile)
                                        ? naomiPhone.perf.profile
                                        : (naomiSystemTools.powerProfile || "balanced")
    readonly property int thermalLevel: naomiPhone.available ? (naomiPhone.perf.thermalLevel || 0) : 0
    readonly property bool hasMedia: naomiTabletBridge ? naomiTabletBridge.hasMedia : false

    // Свайп вверх по фону дома -> Каталог приложений; свайп вниз (ниже StatusBar) -> OmniSpotlight
    DragHandler {
        target: null
        xAxis.enabled: false
        property real startY: 0
        property bool validStart: false
        onActiveChanged: {
            if (active) {
                startY = centroid.position.y
                validStart = (startY >= ThemePriliv.statusBarHeight + 8)
            } else if (validStart && !(typeof naomiGesture !== "undefined" && naomiGesture && naomiGesture.active)) {
                const dy = centroid.position.y - startY
                if (dy < -72)
                    home.openDrawerRequested()
                else if (dy > 72)
                    home.openSpotlightRequested()
            }
        }
    }

    // ---------- Левая (в портрете центральная) колонка виджетов ----------
    Column {
        id: leftCol
        x: home.portrait ? Math.round((home.width - width) / 2) : ThemePriliv.marginOuter
        y: home.portrait ? ThemePriliv.statusBarHeight + 44 : ThemePriliv.statusBarHeight + 52
        width: home.portrait ? Math.min(540, home.width - 2 * ThemePriliv.marginPortrait) : 444
        spacing: 20

        // Крупные светящиеся часы + дата
        Column {
            width: parent.width
            spacing: 4

            Item {
                width: parent.width
                height: clockText.implicitHeight

                // Мягкое свечение под цифрами
                Text {
                    x: 0
                    y: 4
                    text: home.formatHoursMinutes(home.now)
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: home.portrait ? ThemePriliv.clockPortraitSize : ThemePriliv.clockSize
                    font.weight: Font.Bold
                    color: ThemePriliv.focus
                    opacity: 0.16
                }

                Text {
                    id: clockText
                    text: home.formatHoursMinutes(home.now)
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: home.portrait ? ThemePriliv.clockPortraitSize : ThemePriliv.clockSize
                    font.weight: Font.Bold
                    color: ThemePriliv.textPrimary
                    renderType: Text.QtRendering
                }
            }

            Text {
                text: home.formatRussianDate(home.now)
                font.family: ThemePriliv.fontBody
                font.pixelSize: 20
                font.weight: Font.Medium
                color: ThemePriliv.textSecondary
            }
        }

        // Системная карточка: заряд %, температура платы °C, профиль питания и частота Гц
        Item {
            width: parent.width
            height: 112
            scale: sysCardTap.pressed ? 0.985 : 1.0
            Behavior on scale {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 100 }
            }

            PrilivSurface {
                anchors.fill: parent
                radius: ThemePriliv.radiusCard
                fillColor: sysCardTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.glassCard
                elevated: true
            }

            Row {
                anchors.fill: parent
                anchors.margins: 20
                spacing: 16

                // Заряд
                Column {
                    width: (parent.width - 32) / 3
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Row {
                        spacing: 6
                        Text {
                            text: home.batCharging ? "bolt" : "battery_full"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 20
                            color: home.batCharging ? ThemePriliv.statusActive
                                 : (home.batPct >= 0 && home.batPct <= 20) ? ThemePriliv.statusDanger
                                 : ThemePriliv.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: home.batPct >= 0 ? (home.batPct + "%") : "—"
                            font.family: ThemePriliv.fontDisplay
                            font.pixelSize: 22
                            font.weight: Font.Bold
                            color: ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    Text {
                        text: home.batCharging ? "Зарядка" : "Батарея"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        color: ThemePriliv.textSecondary
                    }
                }

                // Температура платы (quiet_therm)
                Column {
                    width: (parent.width - 32) / 3
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Row {
                        spacing: 6
                        Text {
                            text: "device_thermostat"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 20
                            color: home.thermalLevel >= 2 ? ThemePriliv.statusDanger
                                 : home.thermalLevel === 1 ? ThemePriliv.statusWarn
                                 : ThemePriliv.focus
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: home.tempText
                            font.family: ThemePriliv.fontDisplay
                            font.pixelSize: home.skinTemp > 1 ? 22 : 15
                            font.weight: Font.Bold
                            color: home.thermalLevel >= 2 ? ThemePriliv.statusDanger : ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    Text {
                        text: home.thermalLevel > 0 ? ("Ограничение ур. " + home.thermalLevel) : "Плата"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        color: home.thermalLevel > 0 ? ThemePriliv.statusWarn : ThemePriliv.textSecondary
                        elide: Text.ElideRight
                        width: parent.width
                    }
                }

                // Профиль питания
                Column {
                    width: (parent.width - 32) / 3
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Row {
                        spacing: 6
                        Text {
                            text: home.profileId === "eco" ? "eco"
                                : home.profileId === "performance" ? "rocket_launch" : "balance"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 20
                            color: home.profileId === "performance" ? ThemePriliv.statusWarn
                                 : ThemePriliv.statusActive
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: ThemePriliv.profileLabel(home.profileId)
                            font.family: ThemePriliv.fontDisplay
                            font.pixelSize: 18
                            font.weight: Font.Bold
                            color: ThemePriliv.textPrimary
                            elide: Text.ElideRight
                            width: parent.parent.width - 26
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    Text {
                        text: naomiDisplay.refreshHz > 1 ? (Math.round(naomiDisplay.refreshHz) + " Гц экран") : "Профиль"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        color: ThemePriliv.textSecondary
                    }
                }
            }

            TapHandler {
                id: sysCardTap
                onTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    home.openQuickSettingsRequested()
                }
            }
        }

        // Компактная карточка медиаплеера MPRIS (если активен плеер) или статус безопасности/хранилища
        Item {
            width: parent.width
            height: 108
            scale: (!home.hasMedia && netCardTap.pressed) ? 0.985 : 1.0
            Behavior on scale {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 100 }
            }

            PrilivSurface {
                anchors.fill: parent
                radius: ThemePriliv.radiusCard
                fillColor: (!home.hasMedia && netCardTap.pressed) ? ThemePriliv.surfacePressed : ThemePriliv.glassCard
                elevated: true
            }

            // Активный MPRIS плеер
            Item {
                anchors.fill: parent
                anchors.margins: 18
                visible: home.hasMedia

                Column {
                    anchors.left: parent.left
                    anchors.right: mediaBtns.left
                    anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4

                    Text {
                        width: parent.width
                        text: naomiTabletBridge ? naomiTabletBridge.mediaPlayerName : ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                        color: ThemePriliv.focus
                        elide: Text.ElideRight
                    }

                    Text {
                        width: parent.width
                        text: naomiTabletBridge ? naomiTabletBridge.mediaTitle : ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                        elide: Text.ElideRight
                    }

                    Text {
                        width: parent.width
                        visible: text !== ""
                        text: naomiTabletBridge ? naomiTabletBridge.mediaArtist : ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 14
                        color: ThemePriliv.textSecondary
                        elide: Text.ElideRight
                    }
                }

                Row {
                    id: mediaBtns
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8

                    // Назад
                    Rectangle {
                        width: ThemePriliv.tapMin
                        height: ThemePriliv.tapMin
                        radius: 24
                        color: prevTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                        border.width: 1
                        border.color: ThemePriliv.rimColor
                        Text {
                            anchors.centerIn: parent
                            text: "skip_previous"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 24
                            color: ThemePriliv.textPrimary
                        }
                        TapHandler {
                            id: prevTap
                            onTapped: {
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                if (naomiTabletBridge)
                                    naomiTabletBridge.mediaPrevious()
                            }
                        }
                    }

                    // Пауза / Пуск
                    Rectangle {
                        width: ThemePriliv.tapPrimary
                        height: ThemePriliv.tapPrimary
                        radius: 28
                        color: playTap.pressed ? "#C8BBFF" : ThemePriliv.accent
                        Text {
                            anchors.centerIn: parent
                            text: (naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 28
                            font.variableAxes: ({ "FILL": 1 })
                            color: ThemePriliv.accentText
                        }
                        TapHandler {
                            id: playTap
                            onTapped: {
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(12)
                                if (naomiTabletBridge)
                                    naomiTabletBridge.mediaPlayPause()
                            }
                        }
                    }

                    // Далее
                    Rectangle {
                        width: ThemePriliv.tapMin
                        height: ThemePriliv.tapMin
                        radius: 24
                        color: nextTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                        border.width: 1
                        border.color: ThemePriliv.rimColor
                        Text {
                            anchors.centerIn: parent
                            text: "skip_next"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 24
                            color: ThemePriliv.textPrimary
                        }
                        TapHandler {
                            id: nextTap
                            onTapped: {
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                if (naomiTabletBridge)
                                    naomiTabletBridge.mediaNext()
                            }
                        }
                    }
                }
            }

            // Альтернативный компактный системный виджет при отсутствии активной медиа-сессии
            Item {
                anchors.fill: parent
                anchors.margins: 18
                visible: !home.hasMedia

                Row {
                    anchors.fill: parent
                    spacing: 14

                    Rectangle {
                        width: 52
                        height: 52
                        radius: 18
                        anchors.verticalCenter: parent.verticalCenter
                        color: ThemePriliv.accentSoft
                        border.width: 1
                        border.color: ThemePriliv.accentBorder
                        Text {
                            anchors.centerIn: parent
                            text: "shield"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 26
                            color: ThemePriliv.accent
                        }
                    }

                    Column {
                        width: parent.width - 66
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Text {
                            width: parent.width
                            text: "Сеть · " + ThemePriliv.wifiSummary(naomiPhone.wifi)
                            elide: Text.ElideRight
                            font.family: ThemePriliv.fontBody
                            font.pixelSize: 16
                            font.weight: Font.DemiBold
                            color: ThemePriliv.textPrimary
                        }

                        Text {
                            width: parent.width
                            text: "Режим: " + (naomiTabletBridge ? naomiTabletBridge.modeLabel : "—")
                                  + (naomiSystemTools.sysInfo.diskFreeGb
                                     ? ("  ·  Свободно " + naomiSystemTools.sysInfo.diskFreeGb + " ГБ") : "")
                            elide: Text.ElideRight
                            font.family: ThemePriliv.fontBody
                            font.pixelSize: 14
                            color: ThemePriliv.textSecondary
                        }
                    }
                }

                TapHandler {
                    id: netCardTap
                    onTapped: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                        home.openSettingsRequested()
                    }
                }
            }
        }

        // Компактная строка быстрого поиска OmniSpotlight на главном экране
        Item {
            width: parent.width
            height: 52
            scale: spotCardTap.pressed ? 0.985 : 1.0
            Behavior on scale {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 100 }
            }

            PrilivSurface {
                anchors.fill: parent
                radius: 20
                fillColor: spotCardTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.glassCard
                borderColor: ThemePriliv.rimColor
            }

            Row {
                anchors.fill: parent
                anchors.leftMargin: 18
                anchors.rightMargin: 18
                spacing: 12
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "search"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 22
                    color: ThemePriliv.accent
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 44
                    elide: Text.ElideRight
                    text: "Поиск приложений, файлов, 144 Гц, калькулятор…"
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 15
                    color: ThemePriliv.textSecondary
                }
            }

            TapHandler {
                id: spotCardTap
                onTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    home.openSpotlightRequested()
                }
            }
        }
    }
}
