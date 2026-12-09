// Раздел «Ввод и геймпад» — физическая клавиатура, мышь (пресеты, скорость, колесо, ускорение) и геймпады.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    readonly property var cfg: sw.cfg
    readonly property var touchCfg: sw.touch
    readonly property var screenCfg: sw.screen
    readonly property var pad: sw.pad
    readonly property var pads: naomiGames.gamepads || []
    readonly property var games: naomiGames.games || []

    readonly property var presets: [
        { id: "tochno", name: "Точно", speed: 35, lines: 2, soft: 100, smooth: true, accel: 0, wheelAccel: false },
        { id: "obychno", name: "Обычно", speed: 50, lines: 3, soft: 130, smooth: true, accel: 1, wheelAccel: false },
        { id: "bystro", name: "Быстро", speed: 70, lines: 5, soft: 200, smooth: true, accel: 2, wheelAccel: true }
    ]

    function currentPreset() {
        for (const p of presets) {
            if (cfg.speed === p.speed && cfg.lines === p.lines && cfg.soft === p.soft
                && cfg.smooth === p.smooth && cfg.accel === p.accel && cfg.wheelAccel === p.wheelAccel)
                return p.id
        }
        return "svoe"
    }
    function applyPreset(p) {
        cfg.speed = p.speed; cfg.lines = p.lines; cfg.soft = p.soft
        cfg.smooth = p.smooth; cfg.accel = p.accel; cfg.wheelAccel = p.wheelAccel
    }

    // ---------- 1. Клавиатура и режим ввода ----------
    SettingsCard {
        width: page.width
        icon: "keyboard"
        iconColor: ThemePriliv.focus
        title: "Клавиатура и периферия"
        subtitle: (naomiSystemTools.hardwareKeyboard ? "Подключена физическая клавиатура (режим ноутбука)"
                                                     : "Сенсорный режим планшета")
                  + " · USB-C DP: " + (naomiSystemTools.externalDisplay ? "подключён" : "нет")

        SettingsRow {
            width: parent.width
            title: "Автопоказ экранной клавиатуры (IME)"
            subtitle: "Автоматически поднимать клавиатуру при фокусе в текстовом поле"
            PrilivSwitch {
                checked: naomiKeyboard ? naomiKeyboard.autoShow : false
                onToggled: (v) => { if (naomiKeyboard) naomiKeyboard.setAutoShow(v) }
            }
        }
    }

    // ---------- 2. Мышь и прокрутка ----------
    SettingsCard {
        width: page.width
        icon: "mouse"
        iconColor: ThemePriliv.accent
        title: "Мышь и колесо прокрутки"
        subtitle: "Параметры указателя и плавности колеса"
        badge: page.cfg.speed + "%"
        badgeColor: ThemePriliv.accent

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: page.presets
                PrilivChip {
                    required property var modelData
                    text: modelData.name
                    active: page.currentPreset() === modelData.id
                    onClicked: page.applyPreset(modelData)
                }
            }
            PrilivChip {
                visible: page.currentPreset() === "svoe"
                text: "Свой режим"
                active: true
                enabled: false
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Скорость указателя"
            subtitle: "Чувствительность движения курсора"
            PrilivStepper {
                value: page.cfg.speed
                from: 10; to: 100; step: 5; unit: "%"
                onMoved: (v) => { page.cfg.speed = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Ускорение курсора"
            subtitle: "Усиливает ход при быстром рывке рукой"
        }

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: [{ v: 0, t: "Выкл" }, { v: 1, t: "Мягкое" }, { v: 2, t: "Сильное" }]
                PrilivChip {
                    required property var modelData
                    text: modelData.t
                    active: page.cfg.accel === modelData.v
                    onClicked: page.cfg.accel = modelData.v
                }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Естественное направление колеса"
            subtitle: page.cfg.natural ? "Колесо к себе — страница вверх (как пальцем)" : "Классическое направление"
            PrilivSwitch {
                checked: page.cfg.natural
                onToggled: (v) => { page.cfg.natural = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Строк за один щелчок"
            subtitle: "Дистанция прокрутки одного деления колеса"
            PrilivStepper {
                value: page.cfg.lines
                from: 1; to: 10; step: 1; unit: "стр"
                onMoved: (v) => { page.cfg.lines = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Плавная прокрутка колеса"
            subtitle: "Экспоненциальное дотягивание страницы"
            PrilivSwitch {
                checked: page.cfg.smooth
                onToggled: (v) => { page.cfg.smooth = v }
            }
        }

        SettingsRow {
            visible: page.cfg.smooth
            divider: true
            width: parent.width
            title: "Мягкость плавной прокрутки"
            subtitle: "Время доезда на 95% дистанции"
            PrilivStepper {
                value: page.cfg.soft
                from: 60; to: 400; step: 10; unit: "мс"
                onMoved: (v) => { page.cfg.soft = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Разгон колеса"
            subtitle: "Быстрое вращение прокручивает длинные списки быстрее"
            PrilivSwitch {
                checked: page.cfg.wheelAccel
                onToggled: (v) => { page.cfg.wheelAccel = v }
            }
        }
    }

    // ---------- 2.5. Тачскрин и трекпад ----------
    SettingsCard {
        visible: page.touchCfg !== null && page.touchCfg !== undefined
        width: page.width
        icon: "touch_app"
        iconColor: ThemePriliv.focus
        title: "Тачскрин и трекпад"
        subtitle: "Кинетическая прокрутка пальцем в веб-приложениях и жесты трекпада"

        SettingsRow {
            visible: page.screenCfg !== null && page.screenCfg !== undefined
            width: parent.width
            title: "Скорость прокрутки пальцем"
            subtitle: "Чувствительность свайпа в браузере, Telegram и DeepSeek"
            PrilivStepper {
                value: page.screenCfg && page.screenCfg.tabletTouchScrollPercent !== undefined ? page.screenCfg.tabletTouchScrollPercent : 100
                from: 20; to: 180; step: 5; unit: "%"
                onMoved: (v) => { if (page.screenCfg) page.screenCfg.tabletTouchScrollPercent = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Скорость трекпада"
            subtitle: "Чувствительность курсора при работе с трекпадом"
            PrilivStepper {
                value: page.touchCfg ? page.touchCfg.speed : 50
                from: 10; to: 100; step: 5; unit: "%"
                onMoved: (v) => { if (page.touchCfg) page.touchCfg.speed = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Нажатие касанием (Tap-to-click)"
            subtitle: "Лёгкое касание трекпада вместо физического щелчка"
            PrilivSwitch {
                checked: page.touchCfg ? page.touchCfg.tap : true
                onToggled: (v) => { if (page.touchCfg) page.touchCfg.tap = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Защита от случайных касаний ладонью"
            subtitle: "Игнорирует край ладони при наборе текста и скролле"
            PrilivSwitch {
                checked: page.touchCfg ? page.touchCfg.palm : true
                onToggled: (v) => { if (page.touchCfg) page.touchCfg.palm = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Масштабирование щипком (Pinch-to-zoom)"
            subtitle: "Двухпальцевый зум на трекпаде и в веб-приложениях"
            PrilivSwitch {
                checked: page.touchCfg ? page.touchCfg.pinch : true
                onToggled: (v) => { if (page.touchCfg) page.touchCfg.pinch = v }
            }
        }
    }

    // ---------- 3. Геймпад ----------
    SettingsCard {
        width: page.width
        icon: "sports_esports"
        iconColor: ThemePriliv.statusWarn
        title: "Геймпад"
        subtitle: page.pads.length ? ("Подключён: " + page.pads.join(", ")) : "Геймпад не подключён"
        badge: page.pads.length ? "Активен" : "Нет"
        badgeColor: page.pads.length ? ThemePriliv.statusActive : ThemePriliv.textMuted

        Text {
            text: "При подключении геймпада"
            font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Medium
            color: ThemePriliv.textSecondary
        }

        Flow {
            width: parent.width
            spacing: 8
            PrilivChip {
                text: "Ничего"
                active: page.pad.appearGame === ""
                onClicked: page.pad.appearGame = ""
            }
            PrilivChip {
                text: "Последняя игра"
                active: page.pad.appearGame === "last"
                onClicked: page.pad.appearGame = "last"
            }
            Repeater {
                model: page.games.slice(0, 8)
                PrilivChip {
                    required property var modelData
                    text: modelData.name
                    active: page.pad.appearGame === modelData.path
                    onClicked: page.pad.appearGame = modelData.path
                }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Закрывать игру при отключении геймпада"
            subtitle: "Если контроллер пропал на 3 секунды — аккуратно закрыть эмулятор"
            PrilivSwitch {
                checked: page.pad.goneClose
                onToggled: (v) => { page.pad.goneClose = v }
            }
        }
    }
}
