// Solaris Monolith PowerMenuDialog (shell_v2/overlays z:40/10):
// Native Popka.Design + MonolithSurface power & boot modal:
// - Sleep (screen off via naomiPower.sleep())
// - Reboot (naomiPhone.system.call("Reboot"))
// - Power Off (naomiPhone.system.call("PowerOff"))
// - Boot into Android / One UI (native confirmation calling naomiSystemTools.bootAndroid() directly —
//   ZERO import of desktop/BootAndroidDialog.qml!).
import QtQuick
import Popka.Design

Item {
    id: dialog
    objectName: "powerMenuDialog"

    property bool open: false
    // "" = main power menu | "reboot" | "poweroff" | "oneui"
    property string confirmMode: ""

    signal closed()

    readonly property bool sysBusy: typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null
                                    && !!naomiSystemTools.busy
    readonly property bool androidAvailable: typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null
                                             && !!naomiSystemTools.androidAvailable
    readonly property string androidError: (typeof naomiSystemTools !== "undefined" && naomiSystemTools !== null)
                                           ? String(naomiSystemTools.androidError || "") : ""
    readonly property bool phoneAvailable: typeof naomiPhone !== "undefined" && naomiPhone !== null
                                           && !!naomiPhone.available

    function showMenu() {
        confirmMode = ""
        open = true
        forceActiveFocus()
    }

    function showOneUiConfirm() {
        confirmMode = "oneui"
        open = true
        forceActiveFocus()
    }

    function close() {
        if (sysBusy)
            return
        if (!open)
            return
        confirmMode = ""
        open = false
        closed()
    }

    function confirmAction() {
        if (confirmMode === "oneui") {
            if (typeof naomiSystemTools !== "undefined" && naomiSystemTools)
                naomiSystemTools.bootAndroid()
        } else if (confirmMode === "reboot") {
            if (phoneAvailable && naomiPhone.system)
                naomiPhone.system.call("Reboot")
            close()
        } else if (confirmMode === "poweroff") {
            if (phoneAvailable && naomiPhone.system)
                naomiPhone.system.call("PowerOff")
            close()
        }
    }

    visible: open
    focus: open

    Keys.onEscapePressed: (ev) => {
        if (!sysBusy) {
            if (confirmMode !== "")
                confirmMode = ""
            else
                close()
        }
        ev.accepted = true
    }

    // Modal backdrop scrim
    Rectangle {
        anchors.fill: parent
        color: Tokens.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: dialog.close()
        }
    }

    // Centered monolith dialog card
    Item {
        id: card
        anchors.centerIn: parent
        width: Math.min(448, parent ? (parent.width - 36) : 448)
        height: cardCol.implicitHeight + 40

        MonolithSurface {
            anchors.fill: parent
            fillColor: Tokens.surface1
            rimColor: dialog.confirmMode !== "" ? Tokens.danger : Tokens.rim
            rimHighlightColor: Tokens.rimHighlight
            cornerRadius: Tokens.rLg
            hairlineWidth: Tokens.hairline
        }

        MouseArea { anchors.fill: parent }

        Column {
            id: cardCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 20
            spacing: 14

            // Header
            Row {
                width: parent.width
                spacing: 10

                Rectangle {
                    width: 40
                    height: 40
                    radius: Tokens.rSm
                    color: dialog.confirmMode !== "" ? Tokens.dangerSoft : Tokens.accentSoft
                    border.width: 1
                    border.color: dialog.confirmMode !== "" ? Tokens.danger : Tokens.accentBorder
                    Text {
                        anchors.centerIn: parent
                        text: dialog.confirmMode === "oneui" ? "android"
                            : dialog.confirmMode === "reboot" ? "restart_alt"
                            : "power_settings_new"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 21
                        color: dialog.confirmMode !== "" ? Tokens.danger : Tokens.accent
                    }
                }

                Column {
                    width: Math.max(80, parent.width - 96)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Text {
                        objectName: "powerDialogTitle"
                        width: parent.width
                        elide: Text.ElideRight
                        text: dialog.confirmMode === "oneui" ? "Перезагрузить в Android (One UI)"
                            : dialog.confirmMode === "reboot" ? "Перезагрузить планшет?"
                            : dialog.confirmMode === "poweroff" ? "Выключить планшет?"
                            : "Питание и система"
                        font.family: Tokens.fontDisplay
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        color: Tokens.textPrimary
                    }

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: dialog.confirmMode === "" ? "Xiaomi Pad 6 (pipa) · Слот _b" : "Требуется подтверждение"
                        font.family: Tokens.fontBody
                        font.pixelSize: 12
                        color: Tokens.textSecondary
                    }
                }

                Rectangle {
                    width: 36
                    height: 36
                    radius: Tokens.rSm
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: dialog.sysBusy ? 0.4 : 1.0
                    color: closeTap.pressed ? Tokens.surface3 : Tokens.surface2
                    border.width: 1
                    border.color: Tokens.rim
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 18
                        color: Tokens.textSecondary
                    }
                    TapHandler {
                        id: closeTap
                        enabled: !dialog.sysBusy
                        onTapped: dialog.close()
                    }
                }
            }

            // ---------- Main 4-action menu ----------
            Column {
                visible: dialog.confirmMode === ""
                width: parent.width
                spacing: 8

                component PowerRow: Rectangle {
                    id: pr
                    property string icon: "power_settings_new"
                    property string title: ""
                    property string subtitle: ""
                    property bool dangerRow: false
                    property bool enabledRow: true
                    signal activated()

                    width: parent.width
                    height: 60
                    radius: Tokens.rSm
                    opacity: enabledRow ? 1.0 : 0.45
                    color: prTap.pressed && enabledRow
                           ? (dangerRow ? Tokens.dangerSoft : Tokens.surface3)
                           : Tokens.surface2
                    border.width: 1
                    border.color: dangerRow ? Tokens.withAlpha(Tokens.danger, 0.45) : Tokens.rim

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        Text {
                            text: pr.icon
                            font.family: Tokens.fontIcons
                            font.pixelSize: 22
                            color: pr.dangerRow ? Tokens.danger : Tokens.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Column {
                            width: Math.max(80, parent.width - 56)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: pr.title
                                font.family: Tokens.fontBody
                                font.pixelSize: 14
                                font.weight: Font.Bold
                                color: pr.dangerRow ? Tokens.danger : Tokens.textPrimary
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: pr.subtitle
                                font.family: Tokens.fontBody
                                font.pixelSize: 12
                                color: Tokens.textSecondary
                            }
                        }

                        Text {
                            text: "chevron_right"
                            font.family: Tokens.fontIcons
                            font.pixelSize: 18
                            color: Tokens.textMuted
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    TapHandler {
                        id: prTap
                        enabled: pr.enabledRow
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            pr.activated()
                        }
                    }
                }

                PowerRow {
                    objectName: "powerSleepRow"
                    icon: "bedtime"
                    title: "Погасить экран"
                    subtitle: "Перевести дисплей в сон"
                    onActivated: {
                        dialog.close()
                        if (typeof naomiPower !== "undefined" && naomiPower)
                            naomiPower.sleep()
                    }
                }

                PowerRow {
                    objectName: "powerRebootRow"
                    icon: "restart_alt"
                    title: "Перезагрузить"
                    subtitle: "Перезапуск PopkaPhone OS (слот _b)"
                    enabledRow: dialog.phoneAvailable
                    onActivated: dialog.confirmMode = "reboot"
                }

                PowerRow {
                    objectName: "powerOffRow"
                    icon: "power_settings_new"
                    title: "Выключить питание"
                    subtitle: "Полное завершение работы планшета"
                    dangerRow: true
                    enabledRow: dialog.phoneAvailable
                    onActivated: dialog.confirmMode = "poweroff"
                }

                PowerRow {
                    objectName: "powerOneUiRow"
                    visible: dialog.androidAvailable
                    icon: "android"
                    title: "Перезагрузить в Android (One UI)"
                    subtitle: "Смена активного слота _b → _a через naomid"
                    dangerRow: true
                    onActivated: dialog.confirmMode = "oneui"
                }
            }

            // ---------- Confirmation view (Reboot / PowerOff / One UI) ----------
            Column {
                visible: dialog.confirmMode !== ""
                width: parent.width
                spacing: 14

                Text {
                    objectName: "powerConfirmBody"
                    width: parent.width
                    wrapMode: Text.WordWrap
                    textFormat: Text.PlainText
                    text: {
                        if (dialog.confirmMode === "oneui") {
                            if (dialog.androidError !== "")
                                return dialog.androidError
                            if (dialog.sysBusy)
                                return "Переключаем активный слот _b → _a и перезагружаемся в One UI…"
                            return "Сохраните работу. Планшет закроет сеанс Ubuntu Touch и загрузит Android (One UI) из слота _a."
                        }
                        if (dialog.confirmMode === "reboot")
                            return "Все запущенные приложения будут закрыты, после чего Xiaomi Pad 6 перезагрузится в PopkaPhone OS."
                        return "Все запущенные приложения будут закрыты, после чего питание планшета будет выключено."
                    }
                    font.family: Tokens.fontBody
                    font.pixelSize: 14
                    color: (dialog.confirmMode === "oneui" && dialog.androidError !== "")
                           ? Tokens.danger : Tokens.textSecondary
                }

                Row {
                    width: parent.width
                    spacing: 10

                    MonolithButton {
                        objectName: "powerCancelBtn"
                        width: Math.floor((parent.width - 10) * 0.45)
                        text: "Отмена"
                        enabled: !dialog.sysBusy
                        onClicked: dialog.close()
                    }

                    MonolithButton {
                        objectName: "powerConfirmBtn"
                        width: parent.width - Math.floor((parent.width - 10) * 0.45) - 10
                        danger: true
                        enabled: !dialog.sysBusy
                        icon: dialog.confirmMode === "oneui" ? "android"
                            : dialog.confirmMode === "reboot" ? "restart_alt"
                            : "power_settings_new"
                        text: dialog.confirmMode === "oneui" ? "В One UI"
                            : dialog.confirmMode === "reboot" ? "Перезагрузить"
                            : "Выключить"
                        onClicked: dialog.confirmAction()
                    }
                }
            }
        }
    }
}
