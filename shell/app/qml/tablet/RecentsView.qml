// Обзор открытых приложений «Прилив 2.0» (Recents / Exposé 2.0):
// До 6 карточек (сетка 3×2 в ландшафте / 2×2 в портрете), живые снапшоты активных окон
// (ShaderEffectSource live: false, уничтожаются при закрытии Recents),
// переключатель 3 Сцен (Workspaces), кнопка «Закрепить в RAM» (защита от cgroup.freeze и PSI),
// смахивание вверх для закрытия и кнопки Split / Плавающее окно.
import QtQuick
import Popka.Ui

Item {
    id: recents
    property bool open: false
    property real reveal: 0          // 0..1 driven by SpringValue in TabletShell
    property bool portrait: false
    property var tasks: []           // naomiWM.tasks
    property var windowMap: ({})     // taskId -> QQuickItem (для однократного превью)
    property var windowThumbnails: ({}) // taskId -> cached grabToImage URL (LastFrameCache)
    property int activeWorkspace: 0
    property var workspaces: []

    signal closeRequested()
    signal taskActivated(string taskId)
    signal taskClosed(string taskId)
    signal taskSplitRequested(string taskId, string side)
    signal taskFloatingRequested(string taskId)
    signal taskPinToggled(string taskId, bool pinned)
    signal workspaceSelected(int index)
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
        case "popkalink": return "PopkaLink"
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
        color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.76)
        MouseArea {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.bottomMargin: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin
            onClicked: recents.closeRequested()
        }
    }

    // Шапка обзора + переключатель 3 Быстрых Сцен
    Item {
        id: header
        x: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        y: ThemePriliv.statusBarHeight + 18
        width: parent.width - 2 * x
        height: 54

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
                font.pixelSize: 13
                color: ThemePriliv.textSecondary
            }
        }

        // Переключатель 3 Сцен по центру шапки (работает и в портрете 900 dp!)
        Row {
            visible: recents.workspaces && recents.workspaces.length >= 3
            anchors.centerIn: parent
            spacing: recents.portrait ? 6 : 8
            Repeater {
                model: recents.workspaces || []
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool cur: modelData.index === recents.activeWorkspace
                    height: 40
                    width: wsChipRow.implicitWidth + (recents.portrait ? 18 : 24)
                    radius: 14
                    color: cur ? ThemePriliv.accent
                         : wsChipArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1
                    border.color: cur ? ThemePriliv.accent : ThemePriliv.rimColor
                    Row {
                        id: wsChipRow
                        anchors.centerIn: parent
                        spacing: 5
                        Text {
                            text: recents.portrait ? String(modelData.index + 1) : ("Сцена " + (modelData.index + 1))
                            font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold
                            color: cur ? ThemePriliv.accentText : ThemePriliv.textPrimary
                        }
                        Rectangle {
                            visible: !!modelData.occupied
                            width: 6; height: 6; radius: 3
                            anchors.verticalCenter: parent.verticalCenter
                            color: cur ? ThemePriliv.accentText : ThemePriliv.statusActive
                        }
                    }
                    MouseArea {
                        id: wsChipArea
                        anchors.fill: parent
                        onClicked: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(8)
                            recents.workspaceSelected(modelData.index)
                        }
                    }
                }
            }
        }

        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            Rectangle {
                visible: recents.tasks.length > 0
                height: ThemePriliv.tapMin
                width: clearRow.implicitWidth + 28
                radius: 16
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
                        font.pixelSize: 14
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
                radius: 16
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

    // Визуальная мозаика Exposé 2.0 (до 6 карточек 3×2 в ландшафте, 2×2 в портрете)
    Flickable {
        id: cardsFlick
        visible: recents.tasks.length > 0
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: header.bottom
        anchors.bottom: parent.bottom
        anchors.topMargin: 18
        anchors.bottomMargin: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin + 20
        anchors.leftMargin: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        anchors.rightMargin: recents.portrait ? ThemePriliv.marginPortrait : ThemePriliv.marginOuter
        contentWidth: Math.max(width, cardsGrid.implicitWidth)
        contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        flickDeceleration: ThemePriliv.flickDecel
        maximumFlickVelocity: ThemePriliv.flickMaxVelocity
        pixelAligned: true
        boundsBehavior: Flickable.StopAtBounds
        clip: false

        readonly property int rowsCount: recents.tasks.length <= (recents.portrait ? 2 : 3) ? 1 : 2
        readonly property int colsPerScreen: recents.portrait
                                             ? (recents.tasks.length === 1 ? 1 : 2)
                                             : (recents.tasks.length === 1 ? 1 : (recents.tasks.length <= 2 ? 2 : 3))
        readonly property real gap: 18
        readonly property real cardW: recents.tasks.length === 1
                                      ? Math.min(680, width * 0.72)
                                      : Math.floor((width - gap * (colsPerScreen - 1)) / colsPerScreen)
        readonly property real cardH: rowsCount === 1
                                      ? Math.min(460, height - 12)
                                      : Math.max(216, Math.floor((height - gap) / 2))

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
                    required property int index
                    width: cardsFlick.cardW
                    height: cardsFlick.cardH

                    property real dragOffsetY: 0
                    readonly property color accentColor: modelData.accent || ThemePriliv.accent
                    readonly property real dismissProgress: Math.max(0, Math.min(1, -dragOffsetY / 150))
                    readonly property var liveWindow: recents.windowMap ? (recents.windowMap[modelData.id] || null) : null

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

                        // Смахивание вверх закрывает карточку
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

                        // Тап по телу карточки активирует окно
                        Rectangle {
                            anchors.fill: parent
                            radius: ThemePriliv.radiusCard
                            color: ThemePriliv.surfacePressed
                            opacity: cardTap.pressed ? 0.45 : 0.0
                            z: 0
                        }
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
                            x: 16; y: 14
                            width: parent.width - 118
                            spacing: 10

                            Rectangle {
                                width: 38; height: 38; radius: 12
                                anchors.verticalCenter: parent.verticalCenter
                                color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.22)
                                border.width: 1
                                border.color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.5)
                                Text {
                                    anchors.centerIn: parent
                                    text: modelData.icon || "apps"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 20
                                    font.variableAxes: ({ "FILL": 1 })
                                    color: cardWrap.accentColor
                                }
                            }

                            Column {
                                width: parent.width - 48
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 1
                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: modelData.title || "Окно"
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 15
                                    font.weight: Font.DemiBold
                                    color: ThemePriliv.textPrimary
                                }
                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: {
                                        const parts = [recents.kindLabel(modelData.kind)]
                                        const sl = recents.slotLabel(modelData.slot)
                                        if (sl !== "") parts.push(sl)
                                        if (modelData.pinned) parts.push("В RAM")
                                        else if (modelData.frozen) parts.push("0% CPU")
                                        return parts.join(" · ")
                                    }
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 12
                                    color: modelData.pinned ? ThemePriliv.accent
                                         : modelData.frozen ? ThemePriliv.statusActive : ThemePriliv.textSecondary
                                }
                            }
                        }

                        // Кнопки Pin-in-RAM и Закрыть в правом верхнем углу (z: 10)
                        Row {
                            z: 10
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.top: parent.top
                            anchors.topMargin: 10
                            spacing: 6

                            Rectangle {
                                width: 44; height: 44; radius: 14
                                color: modelData.pinned ? ThemePriliv.accentSoft
                                     : pinTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: modelData.pinned ? ThemePriliv.accent : ThemePriliv.rimSoft
                                Text {
                                    anchors.centerIn: parent
                                    text: "keep"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 19
                                    color: modelData.pinned ? ThemePriliv.accent : ThemePriliv.textSecondary
                                }
                                MouseArea {
                                    id: pinTap
                                    anchors.fill: parent
                                    preventStealing: true
                                    onClicked: {
                                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                            naomiHaptics.tap(10)
                                        recents.taskPinToggled(modelData.id, !modelData.pinned)
                                    }
                                }
                            }

                            Rectangle {
                                width: 44; height: 44; radius: 14
                                color: xTap.pressed ? ThemePriliv.statusDangerSoft : ThemePriliv.surfaceRaised
                                border.width: 1
                                border.color: xTap.pressed ? ThemePriliv.statusDanger : ThemePriliv.rimSoft
                                Text {
                                    anchors.centerIn: parent
                                    text: "close"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 19
                                    color: xTap.pressed ? ThemePriliv.statusDanger : ThemePriliv.textPrimary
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
                        }

                        // Центральная область превью: живой снапшот видимого окна, LastFrameCache миниатюра
                        // для свёрнутых/замороженных окон, или чистая карточка с крупной иконкой
                        Rectangle {
                            id: previewBox
                            readonly property bool canLivePreview: recents.open && cardWrap.index < 6
                                && cardWrap.liveWindow !== null && modelData.slot !== "none"
                                && cardWrap.liveWindow.visible && cardWrap.liveWindow.opacity > 0.5
                                && cardWrap.liveWindow.width > 40 && cardWrap.liveWindow.height > 40
                                && !modelData.frozen
                            readonly property string cachedThumb: (recents.windowThumbnails && recents.windowThumbnails[modelData.id])
                                ? recents.windowThumbnails[modelData.id] : ""
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.top: cardHeader.bottom
                            anchors.bottom: actionBar.top
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            anchors.topMargin: 10
                            anchors.bottomMargin: 10
                            radius: 14
                            clip: true
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: ThemePriliv.withAlpha(cardWrap.accentColor, 0.16) }
                                GradientStop { position: 1.0; color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.65) }
                            }
                            border.width: 1
                            border.color: ThemePriliv.rimSoft

                            Loader {
                                anchors.centerIn: parent
                                readonly property real srcAspect: (cardWrap.liveWindow && cardWrap.liveWindow.height > 10)
                                    ? (cardWrap.liveWindow.width / cardWrap.liveWindow.height) : 1.6
                                readonly property real boxAspect: (previewBox.height > 10)
                                    ? (previewBox.width / previewBox.height) : 1.6
                                width: srcAspect >= boxAspect ? previewBox.width : Math.round(previewBox.height * srcAspect)
                                height: srcAspect >= boxAspect ? Math.round(previewBox.width / srcAspect) : previewBox.height
                                active: previewBox.canLivePreview
                                sourceComponent: ShaderEffectSource {
                                    anchors.fill: parent
                                    sourceItem: cardWrap.liveWindow
                                    live: false
                                    hideSource: false
                                    smooth: true
                                    textureSize: Qt.size(480, 300)
                                    Component.onCompleted: scheduleUpdate()
                                }
                            }

                            // Кэшированный последний кадр (LastFrameCache) для свёрнутых и замороженных окон
                            Image {
                                visible: !previewBox.canLivePreview && previewBox.cachedThumb !== ""
                                anchors.fill: parent
                                source: visible ? previewBox.cachedThumb : ""
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                smooth: true
                                opacity: modelData.frozen ? 0.72 : 0.94
                            }

                            // Плашка заморозки поверх LastFrameCache
                            Rectangle {
                                visible: !!modelData.frozen && !previewBox.canLivePreview && previewBox.cachedThumb !== ""
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.margins: 8
                                height: 22
                                width: frzLbl.implicitWidth + 14
                                radius: 8
                                color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.82)
                                border.width: 1
                                border.color: ThemePriliv.rimColor
                                Text {
                                    id: frzLbl
                                    anchors.centerIn: parent
                                    text: "Заморожено · 0% CPU"
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 10
                                    font.weight: Font.DemiBold
                                    color: ThemePriliv.focus
                                }
                            }

                            Column {
                                visible: !previewBox.canLivePreview && previewBox.cachedThumb === ""
                                anchors.centerIn: parent
                                spacing: 6
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.icon || "apps"
                                    font.family: ThemePriliv.fontIcons
                                    font.pixelSize: 36
                                    font.variableAxes: ({ "FILL": 1 })
                                    color: cardWrap.accentColor
                                    opacity: 0.85
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: modelData.frozen ? "Заморожено (0% CPU)"
                                        : modelData.active ? "Активное окно" : "Нажмите, чтобы развернуть"
                                    font.family: ThemePriliv.fontBody
                                    font.pixelSize: 12
                                    color: ThemePriliv.textSecondary
                                }
                            }
                        }

                        // Нижняя панель действий: Split Left / Split Right / Floating (z: 10)
                        Item {
                            id: actionBar
                            z: 10
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.bottom: parent.bottom
                            anchors.leftMargin: 14
                            anchors.rightMargin: 14
                            anchors.bottomMargin: 12
                            height: 44

                            MouseArea {
                                anchors.fill: parent
                                preventStealing: true
                            }

                            Row {
                                anchors.fill: parent
                                spacing: 6
                                readonly property real btnW: Math.floor((width - 12) / 3)

                                Rectangle {
                                    width: parent.btnW
                                    height: 44
                                    radius: 13
                                    opacity: modelData.canSplit ? 1.0 : 0.45
                                    color: splitLTap.pressed && modelData.canSplit ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                    border.width: 1
                                    border.color: modelData.slot === "primary" ? ThemePriliv.accent : ThemePriliv.rimColor
                                    Row {
                                        anchors.centerIn: parent
                                        spacing: 4
                                        Text {
                                            text: recents.portrait ? "splitscreen_top" : "splitscreen_left"
                                            font.family: ThemePriliv.fontIcons; font.pixelSize: 17
                                            color: ThemePriliv.focus; anchors.verticalCenter: parent.verticalCenter
                                        }
                                        Text {
                                            text: recents.portrait ? "Сверху" : "Слева"
                                            font.family: ThemePriliv.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                            color: ThemePriliv.textPrimary; anchors.verticalCenter: parent.verticalCenter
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

                                Rectangle {
                                    width: parent.btnW
                                    height: 44
                                    radius: 13
                                    opacity: modelData.canSplit ? 1.0 : 0.45
                                    color: splitRTap.pressed && modelData.canSplit ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                    border.width: 1
                                    border.color: modelData.slot === "secondary" ? ThemePriliv.accent : ThemePriliv.rimColor
                                    Row {
                                        anchors.centerIn: parent
                                        spacing: 4
                                        Text {
                                            text: recents.portrait ? "splitscreen_bottom" : "splitscreen_right"
                                            font.family: ThemePriliv.fontIcons; font.pixelSize: 17
                                            color: ThemePriliv.focus; anchors.verticalCenter: parent.verticalCenter
                                        }
                                        Text {
                                            text: recents.portrait ? "Снизу" : "Справа"
                                            font.family: ThemePriliv.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                            color: ThemePriliv.textPrimary; anchors.verticalCenter: parent.verticalCenter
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

                                Rectangle {
                                    width: parent.btnW
                                    height: 44
                                    radius: 13
                                    color: floatTap.pressed ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                                    border.width: 1
                                    border.color: modelData.slot === "floating" ? ThemePriliv.accent : ThemePriliv.rimColor
                                    Row {
                                        anchors.centerIn: parent
                                        spacing: 4
                                        Text {
                                            text: "picture_in_picture_alt"
                                            font.family: ThemePriliv.fontIcons; font.pixelSize: 17
                                            color: ThemePriliv.accent; anchors.verticalCenter: parent.verticalCenter
                                        }
                                        Text {
                                            text: "Окно"
                                            font.family: ThemePriliv.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                                            color: ThemePriliv.textPrimary; anchors.verticalCenter: parent.verticalCenter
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
