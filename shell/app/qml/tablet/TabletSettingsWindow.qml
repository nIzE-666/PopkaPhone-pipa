// Полностью переработанное приложение «Настройки» в дизайн-системе «Прилив» для Xiaomi Pad 6.
// Полноэкранный / адаптивный двухколоночный макет (Master-Detail в ландшафте, верхняя лента в портрете/Split-Screen),
// матовое стекло, лавандовые акценты, крупные цели >= 48 dp и полный контроль над всеми подсистемами PopkaPhone.
import QtQuick
import Popka.Ui
import "./settings"

Item {
    id: settingsRoot
    property var cfg
    property var screen
    property var pad
    property var touch
    property var ui
    property var term
    property Item desk
    property Item area
    property string page: "screen"
    property bool active: true
    property bool minimized: false
    property bool closing: false
    property bool maximized: true
    readonly property bool fullBleed: true

    signal activated()
    signal closed()

    function close() {
        if (closing) return
        closing = true
        Qt.callLater(() => closed())
    }
    function takeFocus() {
        forceActiveFocus()
    }

    function normalizeSection(s) {
        switch (s) {
        case "network": case "wifi": case "bluetooth": case "vpn": return "network"
        case "screen": case "sound": return "screen"
        case "popkalink": case "display": case "second-display": case "screens": return "popkalink"
        case "appearance": case "wall": case "interface": case "lock": return "appearance"
        case "battery": case "health": return "battery"
        case "input": case "mouse": case "more": case "touch": case "pad": return "input"
        case "system": return "system"
        default: return "screen"
        }
    }

    readonly property string sectionId: normalizeSection(page)
    property string profileAppId: ""
    property int profileScrollRev: 0
    property var visitedSections: ({ "screen": true })
    readonly property bool compact: width < 960
    Keys.onEscapePressed: settingsRoot.close()

    function focusAppProfile(appId) {
        page = "system"
        if (appId)
            profileAppId = appId
        ++profileScrollRev
        Qt.callLater(() => {
            if (scroller.contentHeight > scroller.height)
                scroller.contentY = Math.max(0, Math.min(scroller.contentHeight - scroller.height, scroller.contentHeight * 0.58))
        })
    }

    readonly property var sections: [
        { id: "network",    icon: "wifi",            title: "Сеть и VPN",        sub: "Wi-Fi, Bluetooth, защита" },
        { id: "screen",     icon: "display_settings",title: "Экран и звук",      sub: "Яркость, 120 Гц, поворот" },
        { id: "popkalink",  icon: "desktop_windows", title: "PopkaLink",         sub: "2-й монитор, зеркало, буфер" },
        { id: "appearance", icon: "palette",         title: "Внешний вид",       sub: "Обои, часы, терминал" },
        { id: "battery",    icon: "battery_full",    title: "Батарея",           sub: "Заряд, лимиты, здоровье" },
        { id: "input",      icon: "mouse",           title: "Ввод и геймпад",    sub: "Мышь, клавиатура, игры" },
        { id: "system",     icon: "tune",            title: "Система",           sub: "SM8250, службы, сброс" }
    ]

    readonly property var currentMeta: {
        for (const s of sections)
            if (s.id === sectionId) return s
        return sections[1]
    }

    onSectionIdChanged: {
        if (!visitedSections[sectionId]) {
            const next = Object.assign({}, visitedSections)
            next[sectionId] = true
            visitedSections = next
        }
        scroller.contentY = 0
        const idx = sections.findIndex(s => s.id === sectionId)
        if (idx >= 0)
            Qt.callLater(() => topNavList.positionViewAtIndex(idx, ListView.Contain))
    }
    Component.onCompleted: {
        if (!visitedSections[sectionId]) {
            const next = Object.assign({}, visitedSections)
            next[sectionId] = true
            visitedSections = next
        }
    }

    // Фон приложения в фирменной ночной палитре «Прилив»
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: ThemePriliv.bgNight }
            GradientStop { position: 0.55; color: ThemePriliv.bgDeep }
            GradientStop { position: 1.0; color: ThemePriliv.bgNight }
        }
    }

    // ---------- ШИРОКИЙ РЕЖИМ: левый сайдбар навигации (280 dp) ----------
    Item {
        id: sidebar
        visible: !settingsRoot.compact
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.margins: 18
        width: 276

        PrilivSurface {
            anchors.fill: parent
            radius: ThemePriliv.radiusCard
            fillColor: ThemePriliv.glassPanel
            borderColor: ThemePriliv.rimColor
            elevated: true
        }

        Column {
            anchors.fill: parent
            anchors.margins: 16
            spacing: 12

            // Заголовок и кнопка закрытия
            Row {
                width: parent.width
                spacing: 8
                Column {
                    width: parent.width - 52
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        text: "Настройки"
                        font.family: ThemePriliv.fontDisplay
                        font.pixelSize: 24
                        font.weight: Font.Bold
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        text: "PopkaPhone · Xiaomi Pad 6"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 12
                        color: ThemePriliv.textSecondary
                    }
                }
                Rectangle {
                    width: 42
                    height: 42
                    radius: 14
                    anchors.verticalCenter: parent.verticalCenter
                    color: closeSideArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: ThemePriliv.rimSoft
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
                        color: ThemePriliv.textSecondary
                    }
                    MouseArea {
                        id: closeSideArea
                        anchors.fill: parent
                        onClicked: settingsRoot.close()
                    }
                }
            }

            // Плашка быстрого статуса устройства
            Rectangle {
                width: parent.width
                height: 44
                radius: 14
                color: ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.rimSoft
                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 12; anchors.rightMargin: 12
                    spacing: 10
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: naomiPhone.battery.charging ? "battery_charging_full" : "battery_full"
                        font.family: ThemePriliv.fontIcons; font.pixelSize: 18
                        color: ThemePriliv.statusActive
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: (naomiPhone.available ? naomiPhone.battery.percent : 0) + "% · "
                              + Math.round(naomiDisplay.refreshHz) + " Гц"
                        font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: naomiPhone.available && naomiPhone.wifi.state === "connected" ? "· Wi-Fi" : ""
                        font.family: ThemePriliv.fontBody; font.pixelSize: 12
                        color: ThemePriliv.focus
                    }
                }
            }

            // Список категорий
            Flickable {
                width: parent.width
                height: parent.height - 122
                contentWidth: width
                contentHeight: navCol.implicitHeight
                clip: true
                flickDeceleration: ThemePriliv.flickDecel
                maximumFlickVelocity: ThemePriliv.flickMaxVelocity
                pixelAligned: true
                boundsBehavior: Flickable.StopAtBounds

                Column {
                    id: navCol
                    width: parent.width
                    spacing: 6

                    Repeater {
                        model: settingsRoot.sections
                        delegate: Rectangle {
                            required property var modelData
                            readonly property bool sel: settingsRoot.sectionId === modelData.id
                            width: navCol.width
                            height: 58
                            radius: 16
                            color: sel ? ThemePriliv.accentSoft
                                 : navArea.pressed ? ThemePriliv.surfacePressed : "transparent"
                            border.width: sel ? 1 : 0
                            border.color: sel ? ThemePriliv.accentBorder : "transparent"

                            // Левая лавандовая полоска активного пункта
                            Rectangle {
                                visible: sel
                                x: 4
                                anchors.verticalCenter: parent.verticalCenter
                                width: 4
                                height: 28
                                radius: 2
                                color: ThemePriliv.accent
                            }

                            Row {
                                anchors.left: parent.left; anchors.leftMargin: 16
                                anchors.right: parent.right; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 12

                                Rectangle {
                                    width: 36; height: 36; radius: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: sel ? ThemePriliv.accent : ThemePriliv.surfaceRaised
                                    Text {
                                        anchors.centerIn: parent
                                        text: modelData.icon
                                        font.family: ThemePriliv.fontIcons
                                        font.pixelSize: 20
                                        font.variableAxes: ({ "FILL": sel ? 1 : 0, "wght": 400 })
                                        color: sel ? ThemePriliv.accentText : ThemePriliv.focus
                                    }
                                }

                                Column {
                                    width: parent.width - 48
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text {
                                        width: parent.width; elide: Text.ElideRight
                                        text: modelData.title
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 15
                                        font.weight: sel ? Font.Bold : Font.DemiBold
                                        color: sel ? ThemePriliv.textPrimary : ThemePriliv.textSecondary
                                    }
                                    Text {
                                        width: parent.width; elide: Text.ElideRight
                                        text: modelData.sub
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 11
                                        color: ThemePriliv.textMuted
                                    }
                                }
                            }

                            MouseArea {
                                id: navArea
                                anchors.fill: parent
                                onClicked: {
                                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                        naomiHaptics.tap(8)
                                    settingsRoot.page = modelData.id
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------- КОМПАКТНЫЙ РЕЖИМ (Портрет / Split-Screen): верхняя полоса пилюль ----------
    Item {
        id: topNav
        visible: settingsRoot.compact
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        anchors.topMargin: 12
        height: 106

        Row {
            id: compactHeader
            anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
            height: 44
            spacing: 8
            Text {
                width: parent.width - 52
                anchors.verticalCenter: parent.verticalCenter
                text: "Настройки"
                font.family: ThemePriliv.fontDisplay
                font.pixelSize: 22
                font.weight: Font.Bold
                color: ThemePriliv.textPrimary
            }
            Rectangle {
                width: 42; height: 42; radius: 14
                color: closeCompactArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimSoft
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                    color: ThemePriliv.textSecondary
                }
                MouseArea {
                    id: closeCompactArea
                    anchors.fill: parent
                    onClicked: settingsRoot.close()
                }
            }
        }

        ListView {
            id: topNavList
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: compactHeader.bottom; anchors.topMargin: 10
            height: 48
            orientation: ListView.Horizontal
            spacing: 8
            clip: true
            flickDeceleration: ThemePriliv.flickDecel
            maximumFlickVelocity: ThemePriliv.flickMaxVelocity
            pixelAligned: true
            boundsBehavior: Flickable.StopAtBounds
            model: settingsRoot.sections
            delegate: PrilivChip {
                required property var modelData
                icon: modelData.icon
                text: modelData.title
                active: settingsRoot.sectionId === modelData.id
                onClicked: settingsRoot.page = modelData.id
            }
        }
    }

    // ---------- ПРАВАЯ ОБЛАСТЬ СОДЕРЖИМОГО ----------
    Flickable {
        id: scroller
        anchors.left: settingsRoot.compact ? parent.left : sidebar.right
        anchors.right: parent.right
        anchors.top: settingsRoot.compact ? topNav.bottom : parent.top
        anchors.bottom: parent.bottom
        anchors.leftMargin: settingsRoot.compact ? 14 : 20
        anchors.rightMargin: settingsRoot.compact ? 14 : 24
        anchors.topMargin: settingsRoot.compact ? 10 : 18
        anchors.bottomMargin: 18
        contentWidth: width
        contentHeight: detailWrapper.implicitHeight + 48
        clip: true
        flickDeceleration: ThemePriliv.flickDecel
        maximumFlickVelocity: ThemePriliv.flickMaxVelocity
        pixelAligned: true
        boundsBehavior: Flickable.DragOverBounds

        // Тонкий вертикальный индикатор прокрутки для всех 7 длинных страниц Настроек
        Rectangle {
            z: 20
            visible: scroller.contentHeight > scroller.height + 4
            anchors.right: parent.right
            anchors.rightMargin: 2
            width: 4
            radius: 2
            color: ThemePriliv.focus
            opacity: scroller.moving ? 0.85 : 0.34
            y: Math.max(0, Math.min(1, scroller.contentY / Math.max(1, scroller.contentHeight - scroller.height)))
               * Math.max(0, scroller.height - height)
            height: Math.max(36, Math.round(scroller.height * scroller.height / Math.max(1, scroller.contentHeight)))
            Behavior on opacity {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 180 }
            }
        }

        Column {
            id: detailWrapper
            readonly property real maxW: Math.min(scroller.width, 820)
            width: maxW
            x: Math.max(0, Math.round((scroller.width - width) / 2))
            spacing: 18

            // Заголовок открытого раздела
            Column {
                width: parent.width
                spacing: 2
                Text {
                    text: settingsRoot.currentMeta.title
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: 28
                    font.weight: Font.Bold
                    color: ThemePriliv.textPrimary
                }
                Text {
                    text: settingsRoot.currentMeta.sub
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 14
                    color: ThemePriliv.textSecondary
                }
            }

            // Кэшируемые загрузчики разделов: повторное переключение 0 мс, асинхронный прогрев неактивных страниц
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["network"]
                asynchronous: settingsRoot.sectionId !== "network"
                visible: settingsRoot.sectionId === "network"
                sourceComponent: NetworkSettingsPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["screen"]
                visible: settingsRoot.sectionId === "screen"
                sourceComponent: DisplaySoundPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["popkalink"]
                asynchronous: settingsRoot.sectionId !== "popkalink"
                visible: settingsRoot.sectionId === "popkalink"
                sourceComponent: PopkaLinkSettingsPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["appearance"]
                asynchronous: settingsRoot.sectionId !== "appearance"
                visible: settingsRoot.sectionId === "appearance"
                sourceComponent: AppearanceSettingsPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["battery"]
                asynchronous: settingsRoot.sectionId !== "battery"
                visible: settingsRoot.sectionId === "battery"
                sourceComponent: BatterySettingsPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["input"]
                asynchronous: settingsRoot.sectionId !== "input"
                visible: settingsRoot.sectionId === "input"
                sourceComponent: InputGamepadPage { sw: settingsRoot; width: detailWrapper.width }
            }
            Loader {
                width: detailWrapper.width
                active: !!settingsRoot.visitedSections["system"]
                asynchronous: settingsRoot.sectionId !== "system"
                visible: settingsRoot.sectionId === "system"
                sourceComponent: SystemSettingsPage { sw: settingsRoot; width: detailWrapper.width }
            }
        }
    }
}
