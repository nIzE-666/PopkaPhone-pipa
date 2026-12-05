// Обзор открытых приложений «Прилив» (Recents):
// до 4 крупных карточек на экране (горизонтальный скролл при большем числе задач),
// смахивание карточки вверх для закрытия, кнопки размещения в Split-Screen (Слева/Справа или Сверху/Снизу),
// Плавающее окно и «Очистить всё».
import QtQuick
import Popka.Ui

Item {
    id: recents
    property bool open: false
    property real reveal: 0          // 0..1 driven by SpringValue in TabletShell
    property bool portrait: false
    property var tasks: []           // naomiWM.tasks

    signal closeRequested()
    signal taskActivated(string taskId)
    signal taskClosed(string taskId)
    signal taskSplitRequested(string taskId, string side)
    signal taskFloatingRequested(string taskId)
    signal clearAllRequested()

    visible: reveal > 0.01
    opacity: Math.max(0, Math.min(1, reveal))

    function kindLabel(kind) {
        switch (kind) {
        case "web": return "Браузер"
        case "term": return "Терминал"
        case "linux": return "Linux"
        case "android": return "Android"
        case "game": return "Игра"
        default: return "Система"
        }
    }

    function slotLabel(slot) {
        switch (slot) {
        case "primary": return recents.portrait ? "Сверху" : "Слева"
        case "secondary": return recents.portrait ? "Снизу" : "Справа"
        case "floating": return "Плавающее"
        case "full": return "На экране"
        default: return ""
        }
    }

    // Затемнение фона — тап мимо карточек закрывает обзор (оставляет док внизу кликабельным!)
    Rectangle {
        anchors.fill: parent
        color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.72)
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.bottomMargin: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin
            onClicked: recents.closeRequested()
        }
    }

    // Шапка обзора
    Item {
        id: header
        x: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        y: ThemePriliv.statusBarHeight + 20
        width: parent.width - 2 * x
        height: 52

        Column {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2
            Text {
                text: "Недавние"
                font.family: ThemePriliv.fontDisplay
                font.pixelSize: 28
                font.weight: Font.Bold
                color: ThemePriliv.textPrimary
            }
            Text {
                text: recents.tasks.length > 0
                      ? ("Открыто окон: " + recents.tasks.length + " · смахните вверх для закрытия")
                      : "Нет открытых приложений"
                font.family: ThemePriliv.fontBody
                font.pixelSize: 14
                color: ThemePriliv.textSecondary
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 12

            Rectangle {
                visible: recents.tasks.length > 0
                height: ThemePriliv.tapMin
                width: clearRow.implicitWidth + 30
                radius: 18
                color: clearTap.pressed ? ThemePriliv.statusDangerSoft : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.rimColor

                Row {
                    id: clearRow
                    anchors.centerIn: parent
                    spacing: 8
                    Text {
                        text: "clear_all"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
                        color: ThemePriliv.statusDanger
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "Очистить всё"
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea {
                    id: clearTap
                    anchors.fill: parent
                    onClicked: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(14)
                        recents.clearAllRequested()
                    }
                }
            }

            Rectangle {
                width: ThemePriliv.tapMin
                height: ThemePriliv.tapMin
                radius: 18
                color: doneTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 22
                    color: ThemePriliv.textPrimary
                }
                MouseArea {
                    id: doneTap
                    anchors.fill: parent
                    onClicked: recents.closeRequested()
                }
            }
        }
    }

    // Пустое состояние
    Column {
        visible: recents.tasks.length === 0
        anchors.centerIn: parent
        spacing: 12
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "view_carousel"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 56
            color: ThemePriliv.textMuted
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Все приложения закрыты"
            font.family: ThemePriliv.fontDisplay
            font.pixelSize: 22
            font.weight: Font.DemiBold
            color: ThemePriliv.textPrimary
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Откройте приложение из дока или каталога"
            font.family: ThemePriliv.fontBody
            font.pixelSize: 15
            color: ThemePriliv.textSecondary
        }
    }

    // Визуальная мозаика карточек (до 4 на экране, горизонтальная прокрутка при >4)
    Flickable {
        id: cardsFlick
        visible: recents.tasks.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: 20
        anchors.bottomMargin: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin + 22
        anchors.leftMargin: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        anchors.rightMargin: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        contentWidth: Math.max(width, cardsGrid.implicitWidth)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        boundsBehavior: Flickable.StopAtBounds
        clip: false

        readonly property int rowsCount: recents.tasks.length <= 2 ? 1 : 2
        readonly property int colsPerScreen: recents.portrait ? (recents.tasks.length === 1 ? 1 : 2)
                                                              : (recents.tasks.length === 1 ? 1 : 2)
        readonly property real gap: 20
        readonly property real cardW: recents.tasks.length === 1
                                      ? Math.min(680, width * 0.72)
                                      : Math.floor((width - gap * (colsPerScreen - 1)) / colsPerScreen)
        readonly property real cardH: rowsCount === 1
                                      ? Math.min(460, height - 16)
                                      : Math.max(220, Math.floor((height - gap) / 2))

        Grid {
            id: cardsGrid
            anchors.verticalCenter: parent.verticalCenter
            x: implicitWidth < cardsFlick.width ? Math.round((cardsFlick.width - implicitWidth) / 2) : 0
            rows: cardsFlick.rowsCount
            flow: Grid.TopToBottom
            columnSpacing: cardsFlick.gap
            rowSpacing: cardsFlick.gap

            Repeater {
                model: recents.tasks
                delegate: Item {
                    id: cardWrap
                    required property var modelData
                    width: cardsFlick.cardW
                    height: cardsFlick.cardH

                    property real dragOffsetY: 0
                    readonly property color accentColor: modelData.accent || ThemePriliv.accent
                    readonly property real dismissProgress: Math.max(0, Math.min(1, -dragOffsetY / 150))

                    Item {
                        id: card
                        width: parent.width
                        height: parent.height
                        y: cardWrap.dragOffsetY + (1 - recents.reveal) * 32
                        scale: 1.0 - cardWrap.dismissProgress * 0.08
                        opacity: 1.0 - cardWrap.dismissProgress * 0.65

                        Behavior on y {
                            enabled: !swipeUp.active && recents.reveal >= 0.99 && !ThemePriliv.reducedMotion
                            NumberAnimation { duration: 190; easing.type: Easing.OutCubic }
                        }

                        PrilivSurface {
                            anchors.fill: parent
                            radius: ThemePriliv.radiusCard
                            fillColor: ThemePriliv.glassCardHigh
                            borderColor: modelData.active ? ThemePriliv.accent : ThemePriliv.rimColor
                            borderWidth: modelData.active ? 2 : 1
                            elevated: true
                        }

                        // Смахивание вверх закрывает карточку (координаты в статичном cardWrap без осцилляции!)
                        DragHandler {
                            id: swipeUp
                            target: null
                            xAxis.enabled: false
                            dragThreshold: 14
                            property real startY: 0
                            onActiveChanged: {
                                if (active) {
                                    startY = card.mapToItem(cardWrap, centroid.position.x, centroid.position.y).y
                                } else {
                                    if (cardWrap.dragOffsetY < -110) {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(14)
                                        recents.taskClosed(modelData.id)
                                    }
                                    cardWrap.dragOffsetY = 0
                                }
                            }
                            onCentroidChanged: {
                                if (active) {
                                    const curY = card.mapToItem(cardWrap, centroid.position.x, centroid.position.y).y
                                    cardWrap.dragOffsetY = Math.min(20, curY - startY)
                                }
                            }
                        }

                        // Тап по телу карточки активирует окно (строго ниже кнопок закрытия и Split/PiP!)
                        MouseArea {
                            id: cardTap
                            anchors.fill: parent
                            z: 1
                            onClicked: {
                                if (swipeUp.active || Math.abs(cardWrap.dragOffsetY) > 10)
                                    return
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                recents.taskActivated(modelData.id)
                            }
                        }

                        // Шапка карточки
                        Row {
                            id: cardHeader
                            z: 2
                            x: 18; y: 16
                            width: parent.width - 80
                            spacing: 12

                            Rectangle {
                                width: 42; height: 42; radius: 14
                                anchors.verticalCenter: parent.verticalCenter
                                color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.22)
                                border.width: 1
                                border.color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.5)
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.icon || "apps"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 22
                                    font.variableAxes: ({ "FILL": 1 })
                                    color: cardWrap.accentColor
                                }
                            }

                            Column {
                                width: parent.width - 54
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 2
                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: modelData.title || "Окно"
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 17
                                    font.weight: Font.DemiBold
                                    color: ThemePriliv.textPrimary
                                }
                                Row {
                                    spacing: 8
                                    Text {
                                        text: recents.kindLabel(modelData.kind)
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 13
                                        color: ThemePriliv.textSecondary
                                    }
                                    Text {
                                        visible: recents.slotLabel(modelData.slot) !== ""
                                        text: "· " + recents.slotLabel(modelData.slot)
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: ThemePriliv.focus
                                    }
                                    Text {
                                        visible: !!modelData.frozen
                                        text: "· Заморожено (0% CPU)"
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 12
                                        font.weight: Font.Medium
                                        color: ThemePriliv.statusActive
                                    }
                                }
                            }
                        }

                        // Кнопка закрытия карточки (расширенная зона касания 56×56 в углу, z: 10)
                        Item {
                            id: xBtn
                            z: 10
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.top: parent.top
                            anchors.topMargin: 10
                            width: 56
                            height: 56

                            Rectangle {
                                anchors.centerIn: parent
                                width: ThemePriliv.tapMin
                                height: ThemePriliv.tapMin
                                radius: 16
                                color: xTap.pressed ? ThemePriliv.statusDangerSoft : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: xTap.pressed ? ThemePriliv.statusDanger : ThemePriliv.rimSoft
                                Text {
                                    anchors.centerIn: parent
                                    text: "close"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 20
                                    color: xTap.pressed ? ThemePriliv.statusDanger : ThemePriliv.textPrimary
                                }
                            }
                            MouseArea {
                                id: xTap
                                anchors.fill: parent
                                preventStealing: true
                                onClicked: {
                                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                        naomiHaptics.tap(12)
                                    recents.taskClosed(modelData.id)
                                }
                            }
                        }

                        // Центральная область превью карточки
                        Rectangle {
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: cardHeader.bottom
                            anchors.bottom: actionBar.top
                            anchors.leftMargin: 18
                            anchors.rightMargin: 18
                            anchors.topMargin: 14
                            anchors.bottomMargin: 14
                            radius: 16
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.16) }
                                GradientStop { position: 1.0; color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.65) }
                            }
                            border.width: 1
                            border.color: ThemePriliv.rimSoft

                            Column {
                                anchors.centerIn: parent
                                spacing: 8
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.icon || "apps"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 44
                                    font.variableAxes: ({ "FILL": 1 })
                                    color: cardWrap.accentColor
                                    opacity: 0.85
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.frozen ? "Состояние сохранено в памяти"
                                        : modelData.active ? "Активное окно" : "Нажмите, чтобы развернуть"
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 13
                                    color: ThemePriliv.textSecondary
                                }
                            }
                        }

                        // Нижняя панель действий: Split Left / Split Right / Floating (>= 48 dp, z: 10)
                        Item {
                            id: actionBar
                            z: 10
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 16
                            anchors.rightMargin: 16
                            anchors.bottomMargin: 14
                            height: ThemePriliv.tapMin

                            // Перехватчик на всю полосу действий: зазоры и неактивные кнопки НЕ проваливаются в cardTap
                            MouseArea {
                                anchors.fill: parent
                                preventStealing: true
                            }

                            Row {
                                anchors.fill: parent
                                spacing: 8
                                readonly property real btnW: Math.floor((width - 16) / 3)

                            // В левую / верхнюю половину Split-Screen
                            Rectangle {
                                width: parent.btnW
                                height: ThemePriliv.tapMin
                                radius: 14
                                opacity: modelData.canSplit ? 1.0 : 0.45
                                color: splitLTap.pressed && modelData.canSplit ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: modelData.slot === "primary" ? ThemePriliv.accent : ThemePriliv.rimColor
                                Row {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Text {
                                        text: recents.portrait ? "splitscreen_top" : "splitscreen_left"
                                        font.family: ThemePriliv.fontIcons
                                        font.pixelSize: 18
                                        color: ThemePriliv.focus
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: recents.portrait ? "Сверху" : "Слева"
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: ThemePriliv.textPrimary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                MouseArea {
                                    id: splitLTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: {
                                        if (!modelData.canSplit) return
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(10)
                                        recents.taskSplitRequested(modelData.id, "primary")
                                    }
                                }
                            }

                            // В правую / нижнюю половину Split-Screen
                            Rectangle {
                                width: parent.btnW
                                height: ThemePriliv.tapMin
                                radius: 14
                                opacity: modelData.canSplit ? 1.0 : 0.45
                                color: splitRTap.pressed && modelData.canSplit ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: modelData.slot === "secondary" ? ThemePriliv.accent : ThemePriliv.rimColor
                                Row {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Text {
                                        text: recents.portrait ? "splitscreen_bottom" : "splitscreen_right"
                                        font.family: ThemePriliv.fontIcons
                                        font.pixelSize: 18
                                        color: ThemePriliv.focus
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: recents.portrait ? "Снизу" : "Справа"
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: ThemePriliv.textPrimary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                MouseArea {
                                    id: splitRTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: {
                                        if (!modelData.canSplit) return
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(10)
                                        recents.taskSplitRequested(modelData.id, "secondary")
                                    }
                                }
                            }

                            // В плавающее окно (PiP)
                            Rectangle {
                                width: parent.btnW
                                height: ThemePriliv.tapMin
                                radius: 14
                                color: floatTap.pressed ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: modelData.slot === "floating" ? ThemePriliv.accent : ThemePriliv.rimColor
                                Row {
                                    anchors.centerIn: parent
                                    spacing: 6
                                    Text {
                                        text: "picture_in_picture_alt"
                                        font.family: ThemePriliv.fontIcons
                                        font.pixelSize: 18
                                        color: ThemePriliv.accent
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                    Text {
                                        text: "Окно"
                                        font.family: ThemePriliv.fontBody
                                        font.pixelSize: 13
                                        font.weight: Font.DemiBold
                                        color: ThemePriliv.textPrimary
                                        anchors.verticalCenter: parent.verticalCenter
                                    }
                                }
                                MouseArea {
                                    id: floatTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(10)
                                        recents.taskFloatingRequested(modelData.id)
                                    }
                                }
                            }
                            }
                        }
                    }
                }
            }
        }
    }
}
