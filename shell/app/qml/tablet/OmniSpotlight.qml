// Универсальный быстрый поиск «Прилив 2.0» (OmniSpotlight):
// Вызывается свайпом вниз по рабочему столу, кнопкой поиска в StatusBar или Super+Space.
// Ищет за < 5 мс: приложения (+ запуск сразу в Split), открытые окна, локальные файлы,
// системные переключатели (144 Гц, VPN, Ночной фильтр, PopkaLink), калькулятор и `> команды`.
import QtQuick
import Popka.Ui

Item {
    id: spot
    property bool open: false
    property bool portrait: false
    property int currentIndex: 0
    property string kindFilter: "all" // all | task | app | file | action
    property bool autoOpenedKb: false

    signal closeRequested()
    signal activateResult(var item, bool inSplit)

    readonly property var rawResults: naomiOmniSearch ? naomiOmniSearch.results : []
    readonly property var filteredResults: {
        const list = rawResults || []
        if (kindFilter === "all")
            return list
        return list.filter(it => it.kind === kindFilter || it.kind === "calc" || it.kind === "cmd")
    }
    onFilteredResultsChanged: {
        if (currentIndex >= filteredResults.length)
            currentIndex = Math.max(0, filteredResults.length - 1)
    }

    function actionIsActive(item) {
        if (!item || item.kind !== "action") return false
        const p = item.payload || ""
        if (p === "hz:144") return naomiDisplay && naomiDisplay.baseRefreshHz === 144
        if (p === "hz:120") return naomiDisplay && naomiDisplay.baseRefreshHz === 120
        if (p === "hz:60") return naomiDisplay && naomiDisplay.baseRefreshHz === 60
        if (p.startsWith("profile:")) {
            const prof = (naomiPhone && naomiPhone.available && naomiPhone.perf.profile)
                         ? naomiPhone.perf.profile : (naomiSystemTools ? naomiSystemTools.powerProfile : "")
            return p === ("profile:" + prof)
        }
        return false
    }

    visible: open
    focus: open

    onOpenChanged: {
        if (open) {
            kindFilter = "all"
            currentIndex = 0
            if (naomiOmniSearch) {
                naomiOmniSearch.query = ""
                naomiOmniSearch.refreshFileIndex()
            }
            searchField.text = ""
            Qt.callLater(() => {
                searchField.forceActiveFocus()
                if (typeof naomiKeyboard !== "undefined" && naomiKeyboard
                        && !(typeof naomiSystemTools !== "undefined" && naomiSystemTools && naomiSystemTools.hardwareKeyboard)) {
                    if (!naomiKeyboard.visible) {
                        spot.autoOpenedKb = true
                        naomiKeyboard.showManual()
                    }
                }
            })
        } else {
            searchField.focus = false
            if (autoOpenedKb && typeof naomiKeyboard !== "undefined" && naomiKeyboard && naomiKeyboard.visible)
                Qt.inputMethod.hide()
            autoOpenedKb = false
        }
    }

    Keys.onEscapePressed: spot.closeRequested()

    // Затемнение фона
    Rectangle {
        anchors.fill: parent
        color: ThemePriliv.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: spot.closeRequested()
        }
    }

    readonly property real imeInset: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.imeInsetHeight : 0

    PrilivSurface {
        id: box
        anchors.horizontalCenter: parent.horizontalCenter
        y: ThemePriliv.statusBarHeight + (spot.imeInset > 10 ? 14 : 32)
        width: spot.portrait ? (parent.width - 36) : Math.min(720, parent.width - 80)
        height: Math.min(Math.max(180, parent.height - y - spot.imeInset - 18),
                         128 + Math.min(480, Math.max(88, resList.contentHeight + 16)))
        radius: 26
        fillColor: ThemePriliv.glassPanel
        borderColor: ThemePriliv.accentBorder
        elevated: true

        MouseArea { anchors.fill: parent }

        // Поле ввода запроса
        Row {
            id: inputRow
            x: 18; y: 16
            width: parent.width - 36
            height: 54
            spacing: 10

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "search"
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 26
                color: ThemePriliv.accent
            }

            TextInput {
                id: searchField
                width: parent.width - 134
                height: parent.height
                verticalAlignment: TextInput.AlignVCenter
                font.family: ThemePriliv.fontBody
                font.pixelSize: 18
                color: ThemePriliv.textPrimary
                selectionColor: ThemePriliv.accentSoft
                selectedTextColor: ThemePriliv.textPrimary
                clip: true
                onTextChanged: {
                    spot.currentIndex = 0
                    if (naomiOmniSearch) naomiOmniSearch.query = text
                }
                Keys.onDownPressed: (ev) => {
                    if (spot.filteredResults.length > 0) {
                        spot.currentIndex = (spot.currentIndex + 1) % spot.filteredResults.length
                        resList.positionViewAtIndex(spot.currentIndex, ListView.Contain)
                    }
                    ev.accepted = true
                }
                Keys.onUpPressed: (ev) => {
                    if (spot.filteredResults.length > 0) {
                        spot.currentIndex = (spot.currentIndex - 1 + spot.filteredResults.length) % spot.filteredResults.length
                        resList.positionViewAtIndex(spot.currentIndex, ListView.Contain)
                    }
                    ev.accepted = true
                }
                onAccepted: {
                    const list = spot.filteredResults
                    if (list.length > 0) {
                        const idx = Math.max(0, Math.min(list.length - 1, spot.currentIndex))
                        spot.activateResult(list[idx], false)
                    }
                }

                Text {
                    visible: !searchField.text
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Приложения, файлы, 144 Гц, 2880/1800, > команда…"
                    font: searchField.font
                    color: ThemePriliv.textMuted
                    elide: Text.ElideRight
                    width: parent.width
                }
            }

            // Вызов клавиатуры
            Rectangle {
                width: 44; height: 44; radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: kbdArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimSoft
                Text {
                    anchors.centerIn: parent
                    text: "keyboard"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 21
                    color: ThemePriliv.focus
                }
                MouseArea {
                    id: kbdArea; anchors.fill: parent
                    onClicked: {
                        searchField.forceActiveFocus()
                        if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                            naomiKeyboard.toggle()
                        else
                            Qt.inputMethod.show()
                    }
                }
            }

            // Закрыть
            Rectangle {
                width: 44; height: 44; radius: 14
                anchors.verticalCenter: parent.verticalCenter
                color: closeArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimSoft
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 21
                    color: ThemePriliv.textSecondary
                }
                MouseArea {
                    id: closeArea; anchors.fill: parent
                    onClicked: spot.closeRequested()
                }
            }
        }

        Rectangle {
            x: 18; y: 76
            width: parent.width - 36
            height: 1
            color: ThemePriliv.rimSoft
        }

        // Быстрые чипы фильтрации категорий
        Flickable {
            id: filterFlick
            x: 16; y: 82
            width: parent.width - 32
            height: 36
            contentWidth: filterRow.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Row {
                id: filterRow
                spacing: 6
                Repeater {
                    model: [
                        { id: "all", label: "Все" },
                        { id: "task", label: "Окна" },
                        { id: "app", label: "Приложения" },
                        { id: "action", label: "Система" },
                        { id: "file", label: "Файлы" }
                    ]
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool sel: spot.kindFilter === modelData.id
                        height: 32
                        width: fLbl.implicitWidth + 22
                        radius: 11
                        color: sel ? ThemePriliv.accent : (fArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised)
                        border.width: 1
                        border.color: sel ? ThemePriliv.accent : ThemePriliv.rimSoft
                        Text {
                            id: fLbl
                            anchors.centerIn: parent
                            text: modelData.label
                            font.family: ThemePriliv.fontBody; font.pixelSize: 12; font.weight: Font.DemiBold
                            color: sel ? ThemePriliv.accentText : ThemePriliv.textSecondary
                        }
                        MouseArea {
                            id: fArea
                            anchors.fill: parent
                            onClicked: { spot.kindFilter = modelData.id; spot.currentIndex = 0 }
                        }
                    }
                }
            }
        }

        ListView {
            id: resList
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            anchors.topMargin: 124
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.bottomMargin: 12
            spacing: 6
            clip: true
            flickDeceleration: ThemePriliv.flickDecel
            maximumFlickVelocity: ThemePriliv.flickMaxVelocity
            pixelAligned: true
            boundsBehavior: Flickable.StopAtBounds
            model: spot.filteredResults

            delegate: Rectangle {
                required property var modelData
                required property int index
                readonly property bool isSelected: index === spot.currentIndex
                readonly property bool isLiveActive: spot.actionIsActive(modelData)
                width: resList.width
                height: 58
                radius: 15
                color: rowArea.pressed ? ThemePriliv.surfacePressed
                     : isSelected ? ThemePriliv.withAlpha(ThemePriliv.accent, 0.14)
                     : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: isSelected ? ThemePriliv.accent : ThemePriliv.rimSoft

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    onClicked: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                        spot.activateResult(modelData, false)
                    }
                }

                Rectangle {
                    id: badge
                    x: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40; radius: 12
                    color: ThemePriliv.withAlpha(modelData.accent || ThemePriliv.accent, 0.20)
                    Text {
                        anchors.centerIn: parent
                        text: modelData.icon || "apps"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 21
                        color: modelData.accent || ThemePriliv.accent
                    }
                }

                Column {
                    anchors.left: badge.right
                    anchors.leftMargin: 12
                    anchors.right: splitBtn.visible ? splitBtn.left : parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 1
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: modelData.title || ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: modelData.subtitle || ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 12
                        color: ThemePriliv.textSecondary
                    }
                }

                // Живой бейдж «Активно» для текущих системных параметров (144 Гц, профиль)
                Rectangle {
                    visible: isLiveActive && !splitBtn.visible
                    anchors.right: parent.right
                    anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: 26
                    width: actBadgeLbl.implicitWidth + 16
                    radius: 9
                    color: ThemePriliv.statusActiveSoft
                    border.width: 1; border.color: ThemePriliv.statusActive
                    Text {
                        id: actBadgeLbl
                        anchors.centerIn: parent
                        text: "Активно"
                        font.family: ThemePriliv.fontBody; font.pixelSize: 11; font.weight: Font.Bold
                        color: ThemePriliv.statusActive
                    }
                }

                // Кнопка «В Split» прямо из строки результата поиска!
                Rectangle {
                    id: splitBtn
                    visible: !!modelData.canSplit
                    z: 5
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    height: 38
                    width: 82
                    radius: 11
                    color: spArea.pressed ? ThemePriliv.accent : ThemePriliv.surfaceBase
                    border.width: 1; border.color: ThemePriliv.rimColor
                    Row {
                        anchors.centerIn: parent; spacing: 4
                        Text {
                            text: "splitscreen_right"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 16
                            color: spArea.pressed ? ThemePriliv.accentText : ThemePriliv.focus
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: "Split"
                            font.family: ThemePriliv.fontBody; font.pixelSize: 12; font.weight: Font.Bold
                            color: spArea.pressed ? ThemePriliv.accentText : ThemePriliv.textPrimary
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                    MouseArea {
                        id: spArea
                        anchors.fill: parent
                        onClicked: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            spot.activateResult(modelData, true)
                        }
                    }
                }
            }
        }
    }
}
