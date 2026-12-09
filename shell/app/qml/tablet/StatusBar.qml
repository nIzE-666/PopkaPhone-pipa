// Строка состояния «Прилив» (высота 56 dp): слева время и кнопка клавиатуры,
// справа Wi-Fi, Bluetooth, колокольчик со счётчиком уведомлений и батарея %.
// Тап по колокольчику открывает шторку уведомлений, тап по правой группе — Центр управления.
import QtQuick
import Popka.Ui

Item {
    id: bar
    property date now: new Date()
    property bool clock24h: true
    property bool clockSeconds: false
    property int dateFormat: 1
    property bool hasActiveApp: false
    property string activeAppTitle: ""
    property string activeAppIcon: "apps"
    property bool quickSettingsOpen: false
    property bool notificationsOpen: false
    property bool spotlightOpen: false
    property bool dropShelfOpen: false
    property bool livePopoverOpen: false
    property bool windowMenuOpen: false
    property bool immersive: false

    signal quickSettingsToggled()
    signal notificationsToggled()
    signal homeClicked()
    signal windowMenuRequested()
    signal windowFloatRequested()
    signal keyboardClicked()
    signal spotlightClicked()
    signal dropShelfClicked()
    signal popkaLinkClicked()
    signal vpnClicked()
    signal livePopoverToggled()
    signal livePopoverClosed()

    readonly property bool compactBar: width < 1100

    height: ThemePriliv.statusBarHeight
    visible: opacity > 0.01
    opacity: immersive ? 0.0 : 1.0
    Behavior on opacity {
        enabled: !ThemePriliv.reducedMotion
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    function formatClock(d) {
        let h = d.getHours()
        let suffix = ""
        if (!clock24h) {
            suffix = h >= 12 ? " PM" : " AM"
            h = h % 12
            if (h === 0) h = 12
        }
        const hh = clock24h ? (h < 10 ? "0" + h : "" + h) : "" + h
        const mm = d.getMinutes() < 10 ? "0" + d.getMinutes() : "" + d.getMinutes()
        const ss = clockSeconds ? (":" + (d.getSeconds() < 10 ? "0" + d.getSeconds() : "" + d.getSeconds())) : ""
        const timeStr = hh + ":" + mm + ss + suffix
        if (dateFormat === 0) return timeStr
        const ruDays = ["ВС", "ПН", "ВТ", "СР", "ЧТ", "ПТ", "СБ"]
        const ruMon = ["ЯНВ", "ФЕВ", "МАР", "АПР", "МАЯ", "ИЮН", "ИЮЛ", "АВГ", "СЕН", "ОКТ", "НОЯ", "ДЕК"]
        const dd = d.getDate()
        const mo = d.getMonth() + 1
        if (dateFormat === 2) return timeStr + " · " + (dd < 10 ? "0" + dd : dd) + "." + (mo < 10 ? "0" + mo : mo)
        if (dateFormat === 3) return timeStr + " · " + ruDays[d.getDay()] + " " + dd
        return timeStr + " · " + ruDays[d.getDay()] + " " + dd + " " + ruMon[d.getMonth()]
    }

    readonly property bool wifiConnected: naomiPhone.available && naomiPhone.wifi.enabled && naomiPhone.wifi.state === "connected"
    readonly property bool wifiOn: naomiPhone.available && naomiPhone.wifi.enabled
    readonly property bool btOn: naomiPhone.available && naomiPhone.bluetooth.powered
    readonly property bool btConnected: btOn && (naomiPhone.bluetooth.devices || []).some(d => d.connected)
    readonly property int batPct: naomiPhone.available ? naomiPhone.battery.percent : -1
    readonly property bool batCharging: naomiPhone.available && naomiPhone.battery.charging
    readonly property bool batLow: batPct >= 0 && !batCharging && batPct <= 20
    readonly property int unread: naomiTabletBridge ? naomiTabletBridge.unreadCount : 0
    readonly property bool dnd: naomiTabletBridge ? naomiTabletBridge.dnd : false

    // Полупрозрачная матовая подложка при открытом приложении (читаемость поверх светлых страниц)
    Rectangle {
        anchors.fill: parent
        color: bar.hasActiveApp ? ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.86) : "transparent"
        Behavior on color {
            enabled: !ThemePriliv.reducedMotion
            ColorAnimation { duration: 160 }
        }
        Rectangle {
            visible: bar.hasActiveApp
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 1
            color: ThemePriliv.rimSoft
        }
    }

    // ---------- Левая группа: время + пилюля управления активным окном ----------
    Row {
        id: leftRow
        anchors.left: parent.left
        anchors.leftMargin: bar.compactBar ? 12 : 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: bar.compactBar ? 6 : 8

        StatusItem {
            id: clockItem
            label: (bar.compactBar && liveCapsule.hasAny)
                   ? bar.formatClock(bar.now).split(" · ")[0]
                   : bar.formatClock(bar.now)
            onClicked: bar.notificationsToggled()
        }

        // Пилюля активного приложения (42 dp цель): тап открывает меню окна (Split/Float/PiP/RAM/Профиль/Закрыть),
        // свайп вниз по пилюле переводит окно в Floating / PiP (0% перекрытия контента приложений!).
        Rectangle {
            visible: bar.hasActiveApp && bar.activeAppTitle !== ""
            anchors.verticalCenter: parent.verticalCenter
            height: 42
            width: Math.min(bar.compactBar ? 138 : 260, appTitleRow.implicitWidth + 24)
            radius: 21
            scale: activePillTap.pressed ? 0.96 : 1.0
            color: activePillTap.pressed ? ThemePriliv.surfacePressed
                 : bar.windowMenuOpen ? ThemePriliv.accentSoft
                 : ThemePriliv.surfaceRaised
            border.width: 1
            border.color: bar.windowMenuOpen ? ThemePriliv.accent : ThemePriliv.rimSoft
            Behavior on scale {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 100 }
            }

            Row {
                id: appTitleRow
                anchors.centerIn: parent
                spacing: 5
                Text {
                    text: bar.activeAppIcon || "apps"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 17
                    color: ThemePriliv.accent
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    width: Math.min(bar.compactBar ? 74 : 184, implicitWidth)
                    elide: Text.ElideRight
                    text: bar.activeAppTitle
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 13
                    font.weight: Font.Medium
                    color: ThemePriliv.textPrimary
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: bar.windowMenuOpen ? "expand_less" : "expand_more"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 16
                    color: bar.windowMenuOpen ? ThemePriliv.accent : ThemePriliv.textMuted
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            TapHandler {
                id: activePillTap
                onTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(8)
                    bar.windowMenuRequested()
                }
            }

            DragHandler {
                target: null
                xAxis.enabled: false
                dragThreshold: 12
                property bool fired: false
                onActiveChanged: if (active) fired = false
                onCentroidChanged: {
                    if (!active || fired) return
                    if (centroid.position.y - centroid.pressPosition.y > 26) {
                        fired = true
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(14)
                        bar.windowFloatRequested()
                    }
                }
            }
        }
    }

    // ---------- Центральная группа: Живая капсула «Прилив 2.0» (LiveActivityCapsule) ----------
    // Строго в свободном коридоре между leftRow и rightRow — ноль наложений даже в портрете 900 dp!
    readonly property real corridorLeft: leftRow.x + leftRow.width + 10
    readonly property real corridorRight: rightRow.x - 10
    readonly property real corridorWidth: Math.max(0, corridorRight - corridorLeft)

    LiveActivityCapsule {
        id: liveCapsule
        anchors.verticalCenter: parent.verticalCenter
        maxWidth: Math.min(300, bar.corridorWidth)
        x: Math.round(bar.corridorLeft + Math.max(0, (bar.corridorWidth - width) / 2))
        visible: hasAny && bar.corridorWidth >= 96
        popoverOpen: bar.livePopoverOpen
        onOpenPopkaLinkRequested: bar.popkaLinkClicked()
        onOpenVpnRequested: bar.vpnClicked()
        onTogglePopoverRequested: bar.livePopoverToggled()
        onClosePopoverRequested: bar.livePopoverClosed()
    }

    // ---------- Правая группа: поиск, полка обмена, клавиатура, уведомления и Центр управления ----------
    Row {
        id: rightRow
        anchors.right: parent.right
        anchors.rightMargin: bar.compactBar ? 12 : 20
        anchors.verticalCenter: parent.verticalCenter
        spacing: bar.compactBar ? 4 : 6

        // Быстрый поиск OmniSpotlight
        StatusItem {
            icon: "search"
            active: bar.spotlightOpen
            highlighted: bar.spotlightOpen
            iconColor: bar.spotlightOpen ? ThemePriliv.accent : ThemePriliv.textSecondary
            onClicked: bar.spotlightClicked()
        }

        // Полка быстрого переноса DropShelf
        StatusItem {
            visible: typeof naomiDropShelf !== "undefined" && naomiDropShelf !== null
            icon: "inventory_2"
            badgeCount: (typeof naomiDropShelf !== "undefined" && naomiDropShelf) ? naomiDropShelf.count : 0
            active: bar.dropShelfOpen
            highlighted: bar.dropShelfOpen
            iconColor: bar.dropShelfOpen ? ThemePriliv.accent : ThemePriliv.textSecondary
            onClicked: bar.dropShelfClicked()
        }

        // Быстрая кнопка вызова 3D-клавиатуры (ручной режим по умолчанию — всегда в 1 тап)
        StatusItem {
            visible: naomiKeyboard !== null
            icon: "keyboard"
            active: naomiKeyboard !== null && naomiKeyboard.visible
            highlighted: active
            iconColor: active ? ThemePriliv.accent : ThemePriliv.textSecondary
            onClicked: bar.keyboardClicked()
        }

        // Колокольчик уведомлений со счётчиком
        StatusItem {
            icon: bar.dnd ? "notifications_off" : "notifications"
            badgeCount: bar.unread
            active: bar.unread > 0 || bar.notificationsOpen
            highlighted: bar.notificationsOpen
            iconColor: bar.dnd ? ThemePriliv.statusWarn
                     : bar.unread > 0 ? ThemePriliv.accent
                     : ThemePriliv.textPrimary
            onClicked: bar.notificationsToggled()
        }

        // Кластер состояния (USB-зеркало, Wi-Fi, BT, Батарея) -> Центр управления «Прилив»
        Rectangle {
            id: rightCluster
            anchors.verticalCenter: parent.verticalCenter
            height: 44
            width: Math.max(ThemePriliv.tapMin, clusterRow.implicitWidth + 28)
            radius: 22
            color: clusterTap.pressed ? ThemePriliv.surfacePressed
                 : bar.quickSettingsOpen ? ThemePriliv.accentSoft
                 : ThemePriliv.withAlpha(ThemePriliv.surfaceRaised, 0.72)
            border.width: 1
            border.color: bar.quickSettingsOpen ? ThemePriliv.accent : ThemePriliv.rimColor

            Row {
                id: clusterRow
                anchors.centerIn: parent
                spacing: 12

                // Индикатор USB-зеркала (win-mirror)
                Text {
                    visible: naomiStream.connected
                    anchors.verticalCenter: parent.verticalCenter
                    text: naomiStream.route === "cable" ? "usb" : "cast_connected"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 19
                    color: ThemePriliv.statusActive
                }

                // Wi-Fi
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: !bar.wifiOn ? "wifi_off" : bar.wifiConnected ? "wifi" : "wifi_find"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 19
                    color: bar.wifiConnected ? ThemePriliv.statusActive
                         : bar.wifiOn ? ThemePriliv.textPrimary : ThemePriliv.textMuted
                }

                // Bluetooth
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: bar.btConnected ? "bluetooth_connected" : bar.btOn ? "bluetooth" : "bluetooth_disabled"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 19
                    color: bar.btConnected ? ThemePriliv.focus
                         : bar.btOn ? ThemePriliv.textPrimary : ThemePriliv.textMuted
                }

                // Батарея + процент
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 4
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.batCharging ? "battery_charging_full"
                            : bar.batLow ? "battery_alert"
                            : "battery_full"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
                        color: bar.batCharging ? ThemePriliv.statusActive
                             : bar.batLow ? ThemePriliv.statusDanger
                             : ThemePriliv.textPrimary
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: bar.batPct >= 0 ? (bar.batPct + "%") : "—"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: bar.batLow ? ThemePriliv.statusDanger : ThemePriliv.textPrimary
                    }
                }
            }

            TapHandler {
                id: clusterTap
                onTapped: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    bar.quickSettingsToggled()
                }
            }
        }
    }
}
