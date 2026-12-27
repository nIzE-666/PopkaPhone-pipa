// Парящий нижний док «Прилив 2.0»:
// Основные приложения, сохранённые App Pairs (двойная иконка 1-тап Split-Screen),
// компактный переключатель 3 Быстрых Сцен (Workspaces 1·2·3), экспорт координат иконок
// для RK4 Morph-to-Icon и перетаскивание вверх (Drag-to-Split).
import QtQuick
import Popka.Ui

Item {
    id: dock
    property bool portrait: false
    property Item sceneItem: null
    property real revealProgress: 1.0
    property string activeTaskId: ""
    property int taskCount: 0
    property bool drawerOpen: false
    property bool recentsOpen: false
    property var openStates: ({})   // id -> 0 | 0.5 | 1.0
    property var appPairs: []       // naomiWM.appPairs
    property int activeWorkspace: 0
    property var workspaces: []     // naomiWM.workspaceSummaries

    signal drawerClicked()
    signal recentsClicked()
    signal appClicked(string appId)
    signal appLongPressed(string appId)
    signal appDragStarted(string appId, string title)
    signal appDragMoved(real sceneX, real sceneY)
    signal appDragEnded(string appId, real sceneX, real sceneY)
    signal appPairClicked(var pair)
    signal appPairRemoved(string pairId)
    signal workspaceSelected(int index)

    property int rectRefreshRev: 0
    onXChanged: ++rectRefreshRev
    onWidthChanged: ++rectRefreshRev
    onPortraitChanged: Qt.callLater(() => { ++rectRefreshRev })

    readonly property var items: {
        const all = [
            { id: "drawer", title: "Все приложения", icon: "apps", tint: "#B7A7FF", special: "drawer" },
            { id: "files", title: "Файлы", icon: "folder", tint: "#9CDBFF" },
            { id: "web", title: "Браузер", icon: "public", tint: "#7DE0B7" },
            { id: "telegram", title: "Telegram", icon: "send", tint: "#7BCBFF" },
            { id: "streamtube", title: "Stream Tube", icon: "smart_display", tint: "#FF9CAB" },
            { id: "camera", title: "Камера", icon: "photo_camera", tint: "#FFD28B" },
            { id: "settings", title: "Настройки", icon: "tune", tint: "#AFBDD8" },
            { id: "recents", title: "Недавние", icon: "view_carousel", tint: "#B7A7FF", special: "recents" }
        ]
        if (portrait)
            return all.filter(i => i.id !== "camera")
        return all
    }

    implicitWidth: Math.min(parent ? parent.width - 28 : 960, Math.max(540, row.implicitWidth + 32))
    implicitHeight: ThemePriliv.dockHeight

    PrilivSurface {
        anchors.fill: parent
        radius: ThemePriliv.radiusDock
        fillColor: ThemePriliv.glassDock
        elevated: true
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: dock.portrait ? 7 : 10

        Repeater {
            model: dock.items
            delegate: Item {
                id: tileHost
                required property var modelData
                width: tile.implicitWidth
                height: tile.implicitHeight

                function reportRect() {
                    if (!modelData || modelData.special || typeof naomiWM === "undefined" || !naomiWM || width <= 0 || !dock.sceneItem)
                        return
                    const pt = tileHost.mapToItem(dock.sceneItem, 0, 0)
                    const revealOff = (1.0 - Math.max(0, Math.min(1, dock.revealProgress))) * 124.0
                    naomiWM.registerDockIconRect(modelData.id, Qt.rect(pt.x, pt.y - revealOff, width, height))
                }
                Component.onCompleted: Qt.callLater(reportRect)
                onXChanged: reportRect()
                Connections {
                    target: dock
                    function onRectRefreshRevChanged() { tileHost.reportRect() }
                }

                AppIconTile {
                    id: tile
                    title: modelData.title
                    icon: modelData.icon
                    tint: modelData.tint
                    iconBoxSize: dock.portrait ? 52 : 56
                    showLabel: false
                    openState: modelData.special === "recents" ? (dock.taskCount > 0 ? 0.6 : 0)
                             : (dock.openStates[modelData.id] || 0)
                    activeApp: (modelData.special === "drawer" && dock.drawerOpen)
                            || (modelData.special === "recents" && dock.recentsOpen)
                            || (!modelData.special && dock.activeTaskId === modelData.id)

                    onActivated: {
                        if (modelData.special === "drawer")
                            dock.drawerClicked()
                        else if (modelData.special === "recents")
                            dock.recentsClicked()
                        else
                            dock.appClicked(modelData.id)
                    }
                    onLongPressed: {
                        if (!modelData.special)
                            dock.appLongPressed(modelData.id)
                    }
                }

                // Перетаскивание иконки вверх из дока -> Drag-to-Split / Floating!
                DragHandler {
                    enabled: !modelData.special
                    target: null
                    dragThreshold: 22
                    property bool engaged: false
                    onActiveChanged: {
                        if (active) {
                            engaged = true
                            dock.appDragStarted(modelData.id, modelData.title)
                        } else if (engaged) {
                            engaged = false
                            const p = tileHost.mapToItem(dock.sceneItem, centroid.position.x, centroid.position.y)
                            dock.appDragEnded(modelData.id, p.x, p.y)
                        }
                    }
                    onCentroidChanged: {
                        if (active && engaged) {
                            const p = tileHost.mapToItem(dock.sceneItem, centroid.position.x, centroid.position.y)
                            dock.appDragMoved(p.x, p.y)
                        }
                    }
                }
            }
        }

        // Разделитель перед сохранёнными App Pairs (доступны и в портрете 900 dp!)
        Rectangle {
            visible: dock.appPairs && dock.appPairs.length > 0
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 36
            color: ThemePriliv.rimSoft
        }

        // Сохранённые пары приложений (1 тап -> сразу Split-Screen, долгое нажатие -> удалить)
        Repeater {
            model: (dock.appPairs || []).slice(0, dock.portrait ? 1 : 2)
            delegate: Rectangle {
                required property var modelData
                anchors.verticalCenter: parent.verticalCenter
                width: dock.portrait ? 60 : 68
                height: dock.portrait ? 50 : 54
                radius: 17
                scale: pairTap.pressed ? 0.94 : 1.0
                color: pairTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: ThemePriliv.accentBorder
                Behavior on scale {
                    enabled: !ThemePriliv.reducedMotion
                    NumberAnimation { duration: 90 }
                }

                Row {
                    anchors.centerIn: parent
                    spacing: 4
                    Text {
                        text: modelData.primaryIcon || "apps"
                        font.family: ThemePriliv.fontIcons; font.pixelSize: 21
                        color: modelData.primaryAccent || ThemePriliv.accent
                    }
                    Rectangle {
                        width: 1; height: 22
                        anchors.verticalCenter: parent.verticalCenter
                        color: ThemePriliv.rimColor
                    }
                    Text {
                        text: modelData.secondaryIcon || "apps"
                        font.family: ThemePriliv.fontIcons; font.pixelSize: 21
                        color: modelData.secondaryAccent || ThemePriliv.focus
                    }
                }

                TapHandler {
                    id: pairTap
                    onTapped: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(12)
                        dock.appPairClicked(modelData)
                    }
                    onLongPressed: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(16)
                        dock.appPairRemoved(modelData.id)
                    }
                }
            }
        }

        // Компактный переключатель 3 Быстрых Сцен (Workspaces 1·2·3) — доступен и в портрете!
        Rectangle {
            visible: dock.workspaces && dock.workspaces.length >= 3
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 36
            color: ThemePriliv.rimSoft
        }

        Row {
            visible: dock.workspaces && dock.workspaces.length >= 3
            anchors.verticalCenter: parent.verticalCenter
            spacing: dock.portrait ? 3 : 4
            Repeater {
                model: dock.workspaces || []
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool cur: modelData.index === dock.activeWorkspace
                    width: dock.portrait ? 26 : 28; height: 42; radius: 11
                    color: cur ? ThemePriliv.accent
                         : wsTap.pressed ? ThemePriliv.surfacePressed
                         : modelData.occupied ? ThemePriliv.surfaceRaised : "transparent"
                    border.width: 1
                    border.color: cur ? ThemePriliv.accent : (modelData.occupied ? ThemePriliv.rimColor : ThemePriliv.rimSoft)

                    Column {
                        anchors.centerIn: parent
                        spacing: 2
                        Text {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: String(modelData.index + 1)
                            font.family: ThemePriliv.fontMono
                            font.pixelSize: 12
                            font.weight: Font.Bold
                            color: cur ? ThemePriliv.accentText : ThemePriliv.textPrimary
                        }
                        Rectangle {
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: modelData.split ? 10 : 5
                            height: 3; radius: 1.5
                            visible: !!modelData.occupied
                            color: cur ? ThemePriliv.accentText : ThemePriliv.statusActive
                        }
                    }

                    TapHandler {
                        id: wsTap
                        onTapped: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(8)
                            dock.workspaceSelected(modelData.index)
                        }
                    }
                }
            }
        }
    }
}
