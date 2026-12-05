// Раздел «PopkaLink и экраны» — Второй монитор Windows, трансляция экрана pipa (win-mirror) и буфер обмена с ПК.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    readonly property bool hasDisplayRx: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null
    readonly property bool rxConnected: hasDisplayRx && naomiDisplayRx.connected
    readonly property bool rxActive: hasDisplayRx && naomiDisplayRx.active

    // ---------- 1. Второй монитор Windows (PopkaDisplay-Win) ----------
    SettingsCard {
        width: page.width
        icon: "desktop_windows"
        iconColor: ThemePriliv.accent
        title: "Второй монитор Windows (PopkaLink)"
        subtitle: hasDisplayRx
                  ? (naomiDisplayRx.statusText || "Подключите ПК по USB (adb) или Wi-Fi 5 ГГц")
                  : "Готово к подключению к Windows-хосту PopkaLink"
        badge: rxConnected ? (naomiDisplayRx.transportLabel + " · " + Math.round(naomiDisplayRx.fps) + " Гц")
             : rxActive ? "Ожидание ПК" : "Выкл"
        badgeColor: rxConnected ? ThemePriliv.statusActive
                  : rxActive ? ThemePriliv.statusWarn : ThemePriliv.textMuted

        SettingsRow {
            width: parent.width
            title: "Приёмник второго монитора"
            subtitle: rxConnected
                      ? (naomiDisplayRx.videoWidth + "×" + naomiDisplayRx.videoHeight
                         + " · задержка " + naomiDisplayRx.rttMs.toFixed(1) + " мс · кодек " + naomiDisplayRx.codecName)
                      : "Принимает виртуальный экран Windows с отдельным курсором и тач-вводом"
            Row {
                spacing: 10
                PrilivChip {
                    visible: page.hasDisplayRx && page.rxActive
                    icon: "open_in_full"
                    text: "На весь экран"
                    active: true
                    onClicked: {
                        if (page.sw && page.sw.desk && typeof page.sw.desk.openSecondDisplay === "function")
                            page.sw.desk.openSecondDisplay()
                    }
                }
                PrilivSwitch {
                    checked: page.rxActive
                    disabled: !page.hasDisplayRx
                    onToggled: (v) => {
                        if (!page.hasDisplayRx) return
                        if (v) {
                            naomiDisplayRx.start()
                            if (page.sw && page.sw.desk && typeof page.sw.desk.openSecondDisplay === "function")
                                page.sw.desk.openSecondDisplay()
                        } else {
                            naomiDisplayRx.stop()
                        }
                    }
                }
            }
        }

        SettingsRow {
            visible: page.hasDisplayRx && naomiDisplayRx.pairingCode !== ""
            divider: true
            width: parent.width
            title: "Код сопряжения Wi-Fi (X25519 + AES-256-GCM)"
            subtitle: "Сравните 6 цифр на экране Windows и подтвердите"
            Row {
                spacing: 10
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: page.hasDisplayRx ? naomiDisplayRx.pairingCode : ""
                    font.family: ThemePriliv.fontMono
                    font.pixelSize: 22
                    font.weight: Font.Bold
                    color: ThemePriliv.accent
                }
                PrilivChip {
                    active: true
                    text: "Подтвердить"
                    onClicked: if (page.hasDisplayRx) naomiDisplayRx.confirmPairing(true)
                }
                PrilivChip {
                    danger: true
                    text: "Отклонить"
                    onClicked: if (page.hasDisplayRx) naomiDisplayRx.confirmPairing(false)
                }
            }
        }

        SettingsRow {
            visible: page.hasDisplayRx
            divider: true
            width: parent.width
            title: "Звук Windows на динамики планшета"
            subtitle: "Выводить системный звук ПК (48 кГц) на 4 динамика Xiaomi Pad 6"
            PrilivSwitch {
                checked: page.hasDisplayRx ? naomiDisplayRx.audioEnabled : false
                onToggled: (v) => { if (page.hasDisplayRx) naomiDisplayRx.audioEnabled = v }
            }
        }
    }

    // ---------- 2. Зеркало pipa → Windows (win-mirror / naomiStream) ----------
    SettingsCard {
        width: page.width
        icon: naomiStream.connected ? (naomiStream.route === "cable" ? "usb" : "cast_connected") : "cast"
        iconColor: ThemePriliv.focus
        title: "Трансляция pipa → ПК (win-mirror)"
        subtitle: !naomiStream.enabled ? "Служба трансляции выключена"
                : naomiStream.connected
                  ? ("Подключён " + (naomiStream.viewer || "ПК") + " · "
                     + (naomiStream.route === "cable" ? "USB" : "Wi-Fi") + " · " + Math.round(naomiStream.fps) + " к/с")
                  : "Включено · ожидает подключения win-mirror (USB adb / Wi-Fi)"
        badge: naomiStream.connected ? "В эфире" : (naomiStream.enabled ? "Ждёт ПК" : "Выкл")
        badgeColor: naomiStream.connected ? ThemePriliv.statusActive
                  : naomiStream.enabled ? ThemePriliv.focus : ThemePriliv.textMuted

        SettingsRow {
            width: parent.width
            title: "Разрешить подключение win-mirror"
            subtitle: "Передаёт экран PopkaPhone и принимает общую мышь/клавиатуру с ПК"
            PrilivSwitch {
                checked: naomiStream.enabled
                onToggled: (v) => { naomiStream.enabled = v }
            }
        }
    }

    // ---------- 3. Буфер обмена между ПК и планшетом ----------
    SettingsCard {
        width: page.width
        icon: "content_paste_go"
        iconColor: ThemePriliv.statusActive
        title: "Общий буфер обмена с ПК"
        subtitle: "Записей в истории: " + naomiSystemTools.clipboardHistory.length
                  + (naomiSystemTools.pcClipboardStatus ? (" · " + naomiSystemTools.pcClipboardStatus) : "")

        Flow {
            width: parent.width
            spacing: 10
            PrilivChip {
                icon: "download"
                text: "С ПК → Планшет"
                active: true
                disabled: naomiSystemTools.pcClipboardBusy
                onClicked: naomiSystemTools.pullPcClipboard()
            }
            PrilivChip {
                icon: "upload"
                text: "Планшет → ПК"
                disabled: naomiSystemTools.pcClipboardBusy
                onClicked: naomiSystemTools.pushPcClipboard()
            }
            PrilivChip {
                icon: "delete_sweep"
                text: "Очистить историю"
                disabled: naomiSystemTools.clipboardHistory.length === 0
                onClicked: naomiSystemTools.clearClipboardHistory()
            }
        }
    }
}
