// Каталог всех приложений «Прилив» (поиск, категории: Все / Система / Linux / Android / Игры).
// Открывается из левой иконки дока или свайпом вверх с домашнего экрана.
import QtQuick
import Popka.Ui

Item {
    id: drawer
    property bool open: false
    property real reveal: 0          // 0..1 driven by SpringValue in TabletShell
    property bool portrait: false
    property var openStates: ({})    // id -> 0 | 0.5 | 1.0

    signal closeRequested()
    signal launchBuiltin(string appId)
    signal launchBuiltinSplit(string appId)
    signal launchLinuxApp(var app)
    signal launchLinuxAppSplit(var app)
    signal launchAndroidApp(string pkg)
    signal launchAndroidAppSplit(string pkg)
    signal launchGame(var game)

    property string query: ""
    property string category: "all"  // all | builtin | linux | android | games

    onOpenChanged: {
        if (open) {
            naomiSystemTools.refreshLinuxApps()
        } else {
            query = ""
            searchInput.text = ""
            searchInput.focus = false
        }
    }

    visible: reveal > 0.01
    opacity: Math.max(0, Math.min(1, reveal))

    readonly property var builtinEntries: [
        { key: "builtin:files", type: "builtin", appId: "files", category: "builtin",
          title: "Файлы", subtitle: "Проводник", icon: "folder", image: "", tint: "#9CDBFF" },
        { key: "builtin:web", type: "builtin", appId: "web", category: "builtin",
          title: "Браузер", subtitle: "Naomi Web", icon: "public", image: "", tint: "#7DE0B7" },
        { key: "builtin:term", type: "builtin", appId: "term", category: "builtin",
          title: "Терминал", subtitle: "Оболочка", icon: "terminal", image: "", tint: "#B7A7FF" },
        { key: "builtin:camera", type: "builtin", appId: "camera", category: "builtin",
          title: "Камера", subtitle: "Фото и видео", icon: "photo_camera", image: "", tint: "#FFD28B" },
        { key: "builtin:telegram", type: "builtin", appId: "telegram", category: "builtin",
          title: "Telegram", subtitle: "Мессенджер", icon: "send", image: "", tint: "#7BCBFF" },
        { key: "builtin:streamtube", type: "builtin", appId: "streamtube", category: "builtin",
          title: "Stream Tube", subtitle: "Видео", icon: "smart_display", image: "", tint: "#FF9CAB" },
        { key: "builtin:deepseek", type: "builtin", appId: "deepseek", category: "builtin",
          title: "DeepSeek", subtitle: "ИИ-помощник", icon: "auto_awesome", image: "", tint: "#9CDBFF" },
        { key: "builtin:claude", type: "builtin", appId: "claude", category: "builtin",
          title: "Claude", subtitle: "Рабочий стол", icon: "smart_toy", image: "", tint: "#D4B8FF" },
        { key: "builtin:popkalink", type: "builtin", appId: "popkalink", category: "builtin",
          title: "PopkaLink", subtitle: "2-й экран ПК", icon: "desktop_windows", image: "", tint: "#9CDBFF" },
        { key: "builtin:settings", type: "builtin", appId: "settings", category: "builtin",
          title: "Настройки", subtitle: "Система", icon: "tune", image: "", tint: "#AFBDD8" }
    ]

    readonly property var filteredEntries: {
        const list = []
        const q = drawer.query.trim().toLowerCase()
        const match = (name, sub) => {
            if (!q) return true
            return String(name || "").toLowerCase().includes(q)
                || String(sub || "").toLowerCase().includes(q)
        }

        if (drawer.category === "all" || drawer.category === "builtin") {
            for (const b of drawer.builtinEntries) {
                if (match(b.title, b.subtitle))
                    list.push(b)
            }
        }

        if (drawer.category === "all" || drawer.category === "linux") {
            const apps = naomiSystemTools.linuxApps || []
            for (const a of apps) {
                const name = a.name || a.id || "Linux"
                if (match(name, a.id || "")) {
                    list.push({
                        key: "linux:" + (a.id || name),
                        type: "linux",
                        app: a,
                        category: "linux",
                        title: name,
                        icon: a.terminal ? "terminal" : "apps",
                        image: a.icon ? String(a.icon) : "",
                        tint: "#9CDBFF"
                    })
                }
            }
        }

        if ((drawer.category === "all" || drawer.category === "android") && naomiAndroid.installed) {
            const aApps = naomiAndroid.apps || []
            const seenPkgs = {}
            for (const a of aApps) {
                const pkg = String(a.pkg || "")
                if (!pkg || seenPkgs[pkg])
                    continue
                seenPkgs[pkg] = true
                // В «Все» не дублируем Android Telegram поверх встроенного Telegram
                if (drawer.category === "all" && !q && pkg.indexOf("org.telegram.messenger") === 0)
                    continue
                if (match(a.name || pkg, pkg)) {
                    list.push({
                        key: "android:" + pkg,
                        type: "android",
                        pkg: pkg,
                        category: "android",
                        title: a.name || pkg,
                        icon: "android",
                        image: a.icon ? String(a.icon) : "",
                        tint: "#7DE0B7"
                    })
                }
            }
            if (!seenPkgs["com.android.vending"] && match("Google Play", "com.android.vending")) {
                list.push({
                    key: "android:com.android.vending",
                    type: "android",
                    pkg: "com.android.vending",
                    category: "android",
                    title: "Google Play",
                    icon: "shop",
                    image: "",
                    tint: "#7DE0B7"
                })
            }
            if (!seenPkgs["com.android.settings"] && match("Настройки Android", "com.android.settings")) {
                list.push({
                    key: "android:com.android.settings",
                    type: "android",
                    pkg: "com.android.settings",
                    category: "android",
                    title: "Android",
                    icon: "settings_applications",
                    image: "",
                    tint: "#AFBDD8"
                })
            }
        }

        if (drawer.category === "all" || drawer.category === "games") {
            const games = naomiGames.games || []
            for (const g of games) {
                if (match(g.name, g.label || g.system)) {
                    list.push({
                        key: "game:" + g.path,
                        type: "game",
                        game: g,
                        category: "games",
                        title: g.name,
                        icon: "sports_esports",
                        image: "",
                        tint: "#FFD28B"
                    })
                }
            }
        }

        return list
    }

    readonly property var categoryTabs: {
        const tabs = [
            { id: "all", label: "Все" },
            { id: "builtin", label: "Система" },
            { id: "linux", label: "Linux" }
        ]
        if (naomiAndroid.installed)
            tabs.push({ id: "android", label: "Android" })
        if (naomiGames.games && naomiGames.games.length > 0)
            tabs.push({ id: "games", label: "Игры" })
        return tabs
    }

    // Затемнение фона — тап закрывает каталог
    Rectangle {
        anchors.fill: parent
        color: ThemePriliv.scrim
        TapHandler {
            onTapped: drawer.closeRequested()
        }
    }

    // Основная карточка каталога
    Item {
        id: sheet
        anchors.horizontalCenter: parent.horizontalCenter
        y: ThemePriliv.statusBarHeight + 18 + (1 - drawer.reveal) * 44
        width: drawer.portrait ? (parent.width - 40) : Math.min(1120, parent.width - 96)
        height: Math.min(720, parent.height - ThemePriliv.statusBarHeight - 48)

        // Блокируем тап на подложке
        MouseArea { anchors.fill: parent }

        PrilivSurface {
            anchors.fill: parent
            radius: ThemePriliv.radiusCard
            fillColor: ThemePriliv.glassPanel
            elevated: true
        }

        // Верхняя полоса: поиск + обновить + закрыть
        Row {
            id: topRow
            x: 24; y: 22
            width: parent.width - 48
            height: 52
            spacing: 12

            Rectangle {
                width: parent.width - 120
                height: 52
                radius: 18
                color: ThemePriliv.surfaceRaised
                border.width: 1
                border.color: searchInput.activeFocus ? ThemePriliv.focus : ThemePriliv.rimColor

                Text {
                    id: searchIcon
                    x: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: "search"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 22
                    color: searchInput.activeFocus ? ThemePriliv.focus : ThemePriliv.textSecondary
                }

                TextInput {
                    id: searchInput
                    anchors.left: searchIcon.right
                    anchors.leftMargin: 10
                    anchors.right: clearBtn.visible ? clearBtn.left : kbdSearchBtn.left
                    anchors.rightMargin: 8
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom
                    verticalAlignment: TextInput.AlignVCenter
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 16
                    color: ThemePriliv.textPrimary
                    selectionColor: ThemePriliv.accentSoft
                    selectedTextColor: ThemePriliv.textPrimary
                    clip: true
                    onTextChanged: drawer.query = text
                    onActiveFocusChanged: {
                        if (activeFocus && naomiKeyboard && !(naomiSystemTools && naomiSystemTools.hardwareKeyboard))
                            naomiKeyboard.showManual()
                    }

                    Text {
                        visible: !searchInput.text
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Поиск приложений, Linux, Android…"
                        font: searchInput.font
                        color: ThemePriliv.textMuted
                    }
                }

                Rectangle {
                    id: clearBtn
                    visible: searchInput.text !== ""
                    anchors.right: kbdSearchBtn.left
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40; radius: 14
                    color: clearTap.pressed ? ThemePriliv.surfacePressed : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "close"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
                        color: ThemePriliv.textSecondary
                    }
                    TapHandler {
                        id: clearTap
                        onTapped: {
                            searchInput.text = ""
                            drawer.query = ""
                        }
                    }
                }

                Rectangle {
                    id: kbdSearchBtn
                    anchors.right: parent.right
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40; radius: 14
                    color: kbdSearchTap.pressed ? ThemePriliv.surfacePressed
                         : (typeof naomiKeyboard !== "undefined" && naomiKeyboard && naomiKeyboard.visible)
                           ? ThemePriliv.accentSoft : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: "keyboard"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 20
                        color: (typeof naomiKeyboard !== "undefined" && naomiKeyboard && naomiKeyboard.visible)
                               ? ThemePriliv.accent : ThemePriliv.focus
                    }
                    TapHandler {
                        id: kbdSearchTap
                        onTapped: {
                            searchInput.forceActiveFocus()
                            if (typeof naomiKeyboard !== "undefined" && naomiKeyboard)
                                naomiKeyboard.toggle()
                            else
                                Qt.inputMethod.show()
                        }
                    }
                }
            }

            // Обновить список .desktop программ
            Rectangle {
                width: 48; height: 52; radius: 16
                color: refTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "refresh"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 22
                    color: ThemePriliv.textPrimary
                }
                TapHandler {
                    id: refTap
                    onTapped: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                        naomiSystemTools.refreshLinuxApps(true)
                    }
                }
            }

            // Закрыть
            Rectangle {
                width: 48; height: 52; radius: 16
                color: closeTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 22
                    color: ThemePriliv.textPrimary
                }
                TapHandler {
                    id: closeTap
                    onTapped: drawer.closeRequested()
                }
            }
        }

        // Полоса категорий
        Flickable {
            id: catFlick
            x: 24
            y: topRow.y + topRow.height + 16
            width: parent.width - 48
            height: 44
            contentWidth: catRow.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: ThemePriliv.flickDecel
            maximumFlickVelocity: ThemePriliv.flickMaxVelocity
            pixelAligned: true
            clip: true

            Row {
                id: catRow
                spacing: 10
                Repeater {
                    model: drawer.categoryTabs
                    delegate: Rectangle {
                        required property var modelData
                        readonly property bool sel: drawer.category === modelData.id
                        height: 44
                        width: Math.max(88, catLbl.implicitWidth + 32)
                        radius: 16
                        color: sel ? ThemePriliv.accent
                             : catTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                        border.width: 1
                        border.color: sel ? ThemePriliv.accent : ThemePriliv.rimColor

                        Text {
                            id: catLbl
                            anchors.centerIn: parent
                            text: modelData.label
                            font.family: ThemePriliv.fontBody
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                            color: sel ? ThemePriliv.accentText : ThemePriliv.textPrimary
                        }

                        TapHandler {
                            id: catTap
                            onTapped: {
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(8)
                                drawer.category = modelData.id
                            }
                        }
                    }
                }
            }
        }

        // Сетка приложений
        GridView {
            id: grid
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: catFlick.bottom
            anchors.bottom: parent.bottom
            anchors.leftMargin: 20
            anchors.rightMargin: 20
            anchors.topMargin: 16
            anchors.bottomMargin: 20
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: ThemePriliv.flickDecel
            maximumFlickVelocity: ThemePriliv.flickMaxVelocity
            pixelAligned: true
            reuseItems: true
            cacheBuffer: 480
            readonly property int cols: Math.max(3, Math.floor(width / (drawer.portrait ? 120 : 132)))
            cellWidth: Math.floor(width / cols)
            cellHeight: 118
            model: drawer.filteredEntries

            delegate: Item {
                id: appDelegate
                required property var modelData
                width: grid.cellWidth
                height: grid.cellHeight
                GridView.onReused: {
                    appTile.scale = 1.0
                }

                AppIconTile {
                    id: appTile
                    anchors.centerIn: parent
                    width: Math.min(parent.width - 8, 120)
                    title: modelData.title
                    icon: modelData.icon
                    imageSource: modelData.image || ""
                    tint: modelData.tint || ThemePriliv.accent
                    iconBoxSize: 64
                    showLabel: true
                    openState: modelData.type === "builtin" ? (drawer.openStates[modelData.appId] || 0) : 0
                    onActivated: {
                        drawer.closeRequested()
                        if (modelData.type === "builtin")
                            drawer.launchBuiltin(modelData.appId)
                        else if (modelData.type === "linux")
                            drawer.launchLinuxApp(modelData.app)
                        else if (modelData.type === "android")
                            drawer.launchAndroidApp(modelData.pkg)
                        else if (modelData.type === "game")
                            drawer.launchGame(modelData.game)
                    }
                    onLongPressed: {
                        if (modelData.type === "builtin") {
                            drawer.closeRequested()
                            drawer.launchBuiltinSplit(modelData.appId)
                        } else if (modelData.type === "linux") {
                            drawer.closeRequested()
                            drawer.launchLinuxAppSplit(modelData.app)
                        } else if (modelData.type === "android") {
                            drawer.closeRequested()
                            drawer.launchAndroidAppSplit(modelData.pkg)
                        }
                    }
                }
            }

            // Пустое состояние поиска
            Column {
                visible: drawer.filteredEntries.length === 0
                anchors.centerIn: parent
                spacing: 10
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "search_off"
                    font.family: ThemePriliv.fontIcons
                    font.pixelSize: 40
                    color: ThemePriliv.textMuted
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: drawer.query.trim() !== ""
                          ? ("Ничего не найдено по запросу «" + drawer.query.trim() + "»")
                          : "В этой категории пока нет приложений"
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 16
                    color: ThemePriliv.textSecondary
                }
            }
        }
    }
}
