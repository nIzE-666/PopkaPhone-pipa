// Единая обёртка сцены окна «Прилив 2.0» (UnifiedSceneSurface):
// - Унифицирует визуальное поведение QML, Web, Telegram, StreamTube, Waydroid и PopkaLink в слотах сцены,
// - Показывает компактную ручку-пилюлю сверху (тап -> меню быстрых действий, потянуть вниз >44 dp -> в Плавающее/PiP),
// - Создаёт одноразовый LiveResizeSnapshot (ShaderEffectSource { live: false }) строго на время перетаскивания
//   разделителя Split-Screen и уничтожает FBO сразу после завершения (0 мс накладных расходов в покое!).
import QtQuick
import Popka.Ui

Item {
    id: surface
    property string taskId: ""
    property string title: ""
    property bool active: false
    property bool splitActive: false
    property bool immersive: false
    property bool pinned: false
    property bool portrait: false
    property bool snapshotActive: false
    property bool showHandle: true
    property bool supportsSplit: true
    property bool supportsPip: false

    readonly property alias contentHost: contentHost

    signal focusedRequested(string taskId)
    signal splitRequested(string taskId, string side)
    signal floatRequested(string taskId, string mode)
    signal pinToggled(string taskId, bool pinned)
    signal profileRequested(string taskId)
    signal closeRequested(string taskId)
    signal menuOpened()

    property bool menuOpen: false
    property real frozenW: 0
    property real frozenH: 0
    onTaskIdChanged: menuOpen = false
    onSplitActiveChanged: menuOpen = false
    onActiveChanged: if (!active) menuOpen = false
    onMenuOpenChanged: if (menuOpen) menuOpened()
    onSnapshotActiveChanged: {
        if (snapshotActive) {
            frozenW = width
            frozenH = height
        } else {
            frozenW = 0
            frozenH = 0
        }
    }

    // Контейнер живого окна: во время перетаскивания Split-разделителя замораживаем размер,
    // чтобы Wayland-клиент не получал шторм configure (144 Гц) и не было двойного overdraw!
    Item {
        id: contentHost
        x: 0
        y: 0
        width: (surface.snapshotActive && surface.frozenW > 40) ? surface.frozenW : parent.width
        height: (surface.snapshotActive && surface.frozenH > 40) ? surface.frozenH : parent.height
        clip: true
    }

    // Одноразовый снапшот на время перетаскивания Split-разделителя (live: false -> 0 FBO в покое!)
    Loader {
        id: snapshotLoader
        anchors.fill: parent
        z: 3
        active: surface.snapshotActive && surface.width > 40 && surface.height > 40
        sourceComponent: ShaderEffectSource {
            anchors.fill: parent
            sourceItem: contentHost
            live: false
            hideSource: true
            smooth: true
            Component.onCompleted: scheduleUpdate()
        }
    }

    // Фокус кликом в Split-Screen (не перехватывает жесты/скролл приложения)
    TapHandler {
        enabled: surface.splitActive
        gesturePolicy: TapHandler.DragThreshold
        grabPermissions: PointerHandler.ApprovesTakeOverByAnything
        onPressedChanged: {
            if (pressed && surface.taskId !== "" && !surface.active)
                surface.focusedRequested(surface.taskId)
        }
    }

    // Активная рамка в Split-Screen
    Rectangle {
        visible: surface.splitActive
        anchors.fill: parent
        color: "transparent"
        border.width: surface.active ? 2 : 1
        border.color: surface.active ? ThemePriliv.accent : ThemePriliv.rimSoft
        z: 5
    }

    // Верхняя ручка-пилюля окна: показывается ТОЛЬКО в Split-Screen (где 2 окна делят экран)
    // и скрыта в Fullscreen (там меню окна вызывается 42 dp пилюлей StatusBar без перекрытия приложений)
    // и у PopkaLink (у него своя верхняя панель управления 2-м монитором).
    Item {
        id: handleZone
        visible: surface.showHandle && surface.splitActive && !surface.immersive
                 && surface.taskId !== "" && surface.taskId !== "popkalink"
        z: 16
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: 112
        height: 22

        Rectangle {
            anchors.centerIn: parent
            width: handleDrag.active ? 64 : 46
            height: 4.5
            radius: 2.25
            color: handleDrag.active || surface.menuOpen ? ThemePriliv.accent
                 : surface.active ? ThemePriliv.withAlpha(ThemePriliv.textPrimary, 0.52)
                 : ThemePriliv.withAlpha(ThemePriliv.textSecondary, 0.34)
            Behavior on width {
                enabled: !ThemePriliv.reducedMotion
                NumberAnimation { duration: 120 }
            }
        }

        TapHandler {
            onTapped: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(8)
                surface.menuOpen = !surface.menuOpen
            }
        }

        DragHandler {
            id: handleDrag
            target: null
            xAxis.enabled: false
            dragThreshold: 12
            property real startY: 0
            property real curDy: 0
            onActiveChanged: {
                if (active) {
                    startY = centroid.position.y
                    curDy = 0
                } else if (curDy > 44 && surface.taskId !== "") {
                    surface.menuOpen = false
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(14)
                    surface.floatRequested(surface.taskId, "freeform")
                }
            }
            onCentroidChanged: {
                if (active)
                    curDy = centroid.position.y - startY
            }
        }
    }

    // Стеклянное меню быстрых действий окна (под StatusBar в Fullscreen или под ручкой в Split)
    Item {
        visible: surface.menuOpen
        focus: surface.menuOpen
        anchors.fill: parent
        z: 25
        Keys.onEscapePressed: (ev) => {
            surface.menuOpen = false
            ev.accepted = true
        }

        MouseArea {
            anchors.fill: parent
            onClicked: surface.menuOpen = false
        }

        PrilivSurface {
            anchors.top: parent.top
            anchors.topMargin: surface.splitActive ? 24 : 10
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(parent.width - 24, actionRow.implicitWidth + 24)
            height: 56
            radius: 18
            fillColor: ThemePriliv.glassPanel
            borderColor: ThemePriliv.accentBorder
            elevated: true

            MouseArea { anchors.fill: parent }

            Row {
                id: actionRow
                anchors.centerIn: parent
                spacing: 6

                Repeater {
                    model: {
                        const out = []
                        if (surface.supportsSplit) {
                            out.push({ id: "left", icon: surface.portrait ? "splitscreen_top" : "splitscreen_left", label: surface.portrait ? "Сверху" : "Слева" })
                            out.push({ id: "right", icon: surface.portrait ? "splitscreen_bottom" : "splitscreen_right", label: surface.portrait ? "Снизу" : "Справа" })
                        }
                        out.push({ id: "float", icon: "picture_in_picture_alt", label: "Окно" })
                        if (surface.supportsPip || surface.taskId === "popkalink")
                            out.push({ id: "pip", icon: "pip", label: "PiP" })
                        out.push({ id: "pin", icon: "keep", label: surface.pinned ? "Открепить" : "В RAM", active: surface.pinned })
                        out.push({ id: "profile", icon: "tune", label: "Профиль" })
                        out.push({ id: "close", icon: "close", label: "", danger: true })
                        return out
                    }
                    delegate: Rectangle {
                        required property var modelData
                        height: 40
                        width: modelData.label !== "" ? (btnRow.implicitWidth + 18) : 40
                        radius: 12
                        color: actArea.pressed ? ThemePriliv.surfacePressed
                             : modelData.danger ? ThemePriliv.statusDangerSoft
                             : modelData.active ? ThemePriliv.accentSoft
                             : ThemePriliv.surfaceRaised
                        border.width: 1
                        border.color: modelData.danger ? ThemePriliv.statusDanger
                                    : modelData.active ? ThemePriliv.accent : ThemePriliv.rimSoft

                        Row {
                            id: btnRow
                            anchors.centerIn: parent
                            spacing: 5
                            Text {
                                text: modelData.icon
                                font.family: ThemePriliv.fontIcons
                                font.pixelSize: 18
                                color: modelData.danger ? ThemePriliv.statusDanger
                                     : modelData.active ? ThemePriliv.accent : ThemePriliv.focus
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                visible: modelData.label !== ""
                                text: modelData.label
                                font.family: ThemePriliv.fontBody
                                font.pixelSize: 12
                                font.weight: Font.DemiBold
                                color: ThemePriliv.textPrimary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        MouseArea {
                            id: actArea
                            anchors.fill: parent
                            onClicked: {
                                surface.menuOpen = false
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                const act = modelData.id
                                if (act === "left")
                                    surface.splitRequested(surface.taskId, "primary")
                                else if (act === "right")
                                    surface.splitRequested(surface.taskId, "secondary")
                                else if (act === "float")
                                    surface.floatRequested(surface.taskId, "freeform")
                                else if (act === "pip")
                                    surface.floatRequested(surface.taskId, "pip")
                                else if (act === "pin")
                                    surface.pinToggled(surface.taskId, !surface.pinned)
                                else if (act === "profile")
                                    surface.profileRequested(surface.taskId)
                                else if (act === "close")
                                    surface.closeRequested(surface.taskId)
                            }
                        }
                    }
                }
            }
        }
    }
}
