// Раздел «Экран и звук» — яркость, громкость, ночной фильтр, частота VRR (30..144 Гц), ориентация, сон и отклик.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    // ---------- 1. Яркость и звук ----------
    SettingsCard {
        width: page.width
        icon: "brightness_6"
        iconColor: ThemePriliv.statusWarn
        title: "Яркость и звук"
        subtitle: "Дисплей 2880×1800 · 4 динамика Xiaomi Pad 6"

        LevelSlider {
            width: parent.width
            icon: naomiPower.autoBrightness ? "brightness_auto" : "brightness_6"
            label: "Яркость"
            value: naomiPower.brightness
            onIconClicked: naomiPower.autoBrightness = !naomiPower.autoBrightness
            onMoved: (v) => { naomiPower.brightness = v }
            onCommitted: (v) => { naomiPower.brightness = v }
        }

        SettingsRow {
            width: parent.width
            title: "Автояркость"
            subtitle: naomiPower.autoBrightness && naomiPower.ambientLux >= 0
                      ? ("Датчик освещённости: " + naomiPower.ambientLux + " лк")
                      : "Автоматическая подстройка по датчику света"
            PrilivSwitch {
                checked: naomiPower.autoBrightness
                onToggled: (v) => { naomiPower.autoBrightness = v }
            }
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
                if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
            }
            onCommitted: (v) => {
                if (naomiPhone.audio.muted) naomiPhone.audio.call("SetMuted", [false])
                naomiPhone.audio.call("SetVolume", [Math.round(v * 100)])
            }
        }

        LevelSlider {
            width: parent.width
            icon: "nightlight"
            label: "Ночной тёплый фильтр"
            value: Math.min(1.0, page.sw.ui.nightFilter / 0.60)
            fillColor: ThemePriliv.statusWarn
            onIconClicked: page.sw.ui.nightFilter = page.sw.ui.nightFilter > 0.03 ? 0.0 : 0.24
            onMoved: (v) => { page.sw.ui.nightFilter = Math.round(v * 20) * 0.03 }
            onCommitted: (v) => { page.sw.ui.nightFilter = Math.round(v * 20) * 0.03 }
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
                PrilivChip {
                    required property var modelData
                    text: modelData.t
                    active: Math.abs(page.sw.ui.nightFilter - modelData.v) < 0.025
                    onClicked: page.sw.ui.nightFilter = modelData.v
                }
            }
        }
    }

    // ---------- 2. Частота и ориентация ----------
    SettingsCard {
        width: page.width
        icon: "display_settings"
        iconColor: ThemePriliv.focus
        title: "Частота панели и поворот"
        subtitle: "Аппаратные режимы HWC2 VRR"
        badge: Math.round(naomiDisplay.refreshHz) + " Гц"
        badgeColor: ThemePriliv.accent

        Flow {
            visible: naomiDisplay.refreshRates && naomiDisplay.refreshRates.length > 0
            width: parent.width
            spacing: 8
            Repeater {
                model: {
                    const out = []
                    const list = naomiDisplay.refreshRates || []
                    for (let i = 0; i < list.length; ++i) {
                        // 30 Гц — автоматический idle-пол VRR; ручной выбор от 48 Гц и выше
                        if (list[i] >= 48)
                            out.push(list[i])
                    }
                    return out
                }
                PrilivChip {
                    required property int modelData
                    text: modelData + " Гц"
                    active: naomiDisplay.baseRefreshHz === modelData
                    onClicked: naomiDisplay.setRefresh(modelData)
                }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Автоповорот экрана"
            subtitle: "Поворачивать интерфейс по датчику акселерометра"
            PrilivSwitch {
                checked: naomiDisplay.autoRotate
                onToggled: (v) => { naomiDisplay.autoRotate = v }
            }
        }

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: [
                    { deg: 90, label: "Альбом (90°)", icon: "stay_current_landscape" },
                    { deg: 270, label: "Альбом (270°)", icon: "stay_current_landscape" },
                    { deg: 0, label: "Портрет (0°)", icon: "stay_current_portrait" },
                    { deg: 180, label: "Портрет (180°)", icon: "stay_current_portrait" }
                ]
                PrilivChip {
                    required property var modelData
                    icon: modelData.icon
                    text: modelData.label
                    active: naomiDisplay.sceneRotation === modelData.deg
                    onClicked: naomiDisplay.chooseOrientation(modelData.deg)
                }
            }
        }
    }

    // ---------- 3. Гашение и тактильность ----------
    SettingsCard {
        width: page.width
        icon: "touch_app"
        iconColor: ThemePriliv.statusActive
        title: "Гашение экрана и сенсор"
        subtitle: "Время отключения, виброотклик и плавность прокрутки"

        Text {
            text: "Гасить экран при бездействии"
            font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Medium
            color: ThemePriliv.textSecondary
        }

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: [60, 180, 300, 600, 0]
                PrilivChip {
                    required property int modelData
                    text: modelData > 0 ? (modelData / 60 + " мин") : "Никогда"
                    active: naomiPower.screenTimeout === modelData
                    onClicked: { naomiPower.screenTimeout = modelData }
                }
            }
        }

        SettingsRow {
            divider: true
            visible: typeof naomiHaptics !== "undefined" && naomiHaptics !== null && naomiHaptics.available
            width: parent.width
            title: "Виброотклик интерфейса и клавиатуры"
            subtitle: "Короткие тактильные щелчки при касании"
            PrilivSwitch {
                checked: typeof naomiHaptics !== "undefined" && naomiHaptics ? naomiHaptics.enabled : false
                onToggled: (v) => { if (typeof naomiHaptics !== "undefined" && naomiHaptics) naomiHaptics.enabled = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Скорость прокрутки пальцем в Linux-приложениях"
            subtitle: "Множитель скорости скролла в Telegram, браузере и редакторах"
            PrilivStepper {
                value: page.sw.screen.tabletTouchScrollPercent !== undefined ? page.sw.screen.tabletTouchScrollPercent : 100
                from: 20; to: 180; step: 5; unit: "%"
                onMoved: (v) => { page.sw.screen.tabletTouchScrollPercent = v }
            }
        }
    }
}
