// Плитка управления «Прилив» (>= 56 dp): бинарный или многосостояний переключатель
// с подтверждённым статусом, состоянием ожидания, ошибкой и опциональной стрелкой раскрытия.
import QtQuick

Item {
    id: tile
    property string icon: ""
    property string title: ""
    property string subtitle: ""
    property bool active: false
    property bool busy: false
    property bool warning: false
    property bool danger: false
    property bool unavailable: false
    property bool expandable: false
    property bool expanded: false
    signal activated()
    signal detailsRequested()

    implicitWidth: 184
    implicitHeight: 74
    opacity: unavailable ? 0.55 : 1.0
    scale: (tileTap.pressed || chevTap.pressed) ? 0.97 : 1.0
    Behavior on scale {
        enabled: !ThemePriliv.reducedMotion
        NumberAnimation { duration: 110; easing.type: Easing.OutCubic }
    }

    readonly property color bgColor: {
        if (danger) return tileTap.pressed ? ThemePriliv.withAlpha(ThemePriliv.statusDanger, 0.34) : ThemePriliv.statusDangerSoft
        if (warning) return tileTap.pressed ? ThemePriliv.withAlpha(ThemePriliv.statusWarn, 0.28) : ThemePriliv.statusWarnSoft
        if (active) return tileTap.pressed ? "#C8BBFF" : ThemePriliv.accent
        return tileTap.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
    }
    readonly property color fgPrimary: active && !danger && !warning ? ThemePriliv.accentText : ThemePriliv.textPrimary
    readonly property color fgSecondary: active && !danger && !warning ? Qt.rgba(24 / 255, 19 / 255, 52 / 255, 0.78)
                                       : danger ? ThemePriliv.statusDanger
                                       : warning ? ThemePriliv.statusWarn
                                       : ThemePriliv.textSecondary
    readonly property color edgeColor: {
        if (danger) return ThemePriliv.statusDanger
        if (warning) return ThemePriliv.statusWarn
        if (active) return "#D4CAFF"
        if (expanded) return ThemePriliv.focus
        return ThemePriliv.rimColor
    }

    Rectangle {
        anchors.fill: parent
        radius: ThemePriliv.radiusTile
        color: tile.bgColor
        border.width: 1
        border.color: tile.edgeColor
        Behavior on color {
            enabled: !ThemePriliv.reducedMotion
            ColorAnimation { duration: 140 }
        }
    }

    // Ведущая иконка (56 dp зона тапа слева)
    Item {
        id: iconArea
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 36
        height: 36

        Rectangle {
            anchors.fill: parent
            radius: 12
            color: tile.danger ? Qt.rgba(255 / 255, 156 / 255, 171 / 255, 0.16)
                 : tile.warning ? Qt.rgba(255 / 255, 210 / 255, 139 / 255, 0.16)
                 : tile.active ? Qt.rgba(24 / 255, 19 / 255, 52 / 255, 0.14)
                 : Qt.rgba(156 / 255, 219 / 255, 255 / 255, 0.10)
        }

        Text {
            anchors.centerIn: parent
            text: tile.icon
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 22
            font.variableAxes: ({ "FILL": (tile.active || tile.warning) ? 1 : 0, "wght": 400 })
            color: tile.danger ? ThemePriliv.statusDanger
                 : tile.warning ? ThemePriliv.statusWarn
                 : tile.active ? ThemePriliv.accentText
                 : ThemePriliv.focus
        }
    }

    // Заголовок и подтверждённое состояние
    Column {
        anchors.left: iconArea.right
        anchors.leftMargin: 10
        anchors.right: tile.expandable ? chevronBtn.left : parent.right
        anchors.rightMargin: tile.expandable ? 4 : 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2

        Text {
            width: parent.width
            text: tile.title
            elide: Text.ElideRight
            font.family: ThemePriliv.fontBody
            font.pixelSize: 15
            font.weight: Font.DemiBold
            color: tile.fgPrimary
        }

        Text {
            width: parent.width
            visible: text !== ""
            text: tile.busy ? "Выполняем…" : tile.subtitle
            elide: Text.ElideRight
            font.family: ThemePriliv.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: tile.fgSecondary
        }
    }

    // Главный обработчик нажатия (не перекрывает chevronBtn — нажатие на стрелку не переключает тумблер!)
    MouseArea {
        id: tileTap
        anchors.left: parent.left
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: tile.expandable ? chevronBtn.left : parent.right
        enabled: !tile.unavailable
        onClicked: {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(10)
            tile.activated()
        }
        onPressAndHold: {
            if (tile.expandable) {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(14)
                tile.detailsRequested()
            }
        }
    }

    // Отдельная цель >= 48 dp для раскрытия списка (Wi-Fi сети, BT устройства, VPN профили)
    Item {
        id: chevronBtn
        visible: tile.expandable
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 48

        Rectangle {
            anchors.fill: parent
            anchors.margins: 4
            radius: 14
            color: tile.fgPrimary
            opacity: chevTap.pressed ? 0.14 : 0.0
        }

        Rectangle {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: 28
            color: tile.active && !tile.warning && !tile.danger ? Qt.rgba(24 / 255, 19 / 255, 52 / 255, 0.22) : ThemePriliv.rimSoft
        }

        Text {
            anchors.centerIn: parent
            text: tile.expanded ? "expand_less" : "chevron_right"
            font.family: ThemePriliv.fontIcons
            font.pixelSize: 22
            color: tile.fgPrimary
        }

        MouseArea {
            id: chevTap
            anchors.fill: parent
            enabled: tile.expandable && !tile.unavailable
            onClicked: {
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(8)
                tile.detailsRequested()
            }
        }
    }
}
