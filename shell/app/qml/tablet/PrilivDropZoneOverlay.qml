// Стеклянный оверлей зон сброса Drag-to-Split (Лево / Право / Плавающее окно)
// при перетаскивании иконки приложения из дока поверх активной сцены.
import QtQuick
import Popka.Ui

Item {
    id: overlay
    property bool active: false
    property string dragTitle: ""
    property string hoveredZone: "" // "" | "left" | "right" | "float"
    property bool portrait: false

    visible: active

    function zoneAt(px, py) {
        if (py < ThemePriliv.statusBarHeight + 16 || py > height - 110)
            return ""
        if (portrait) {
            if (py < height * 0.36) return "left"
            if (py > height * 0.64) return "right"
            return "float"
        }
        if (px < width * 0.34) return "left"
        if (px > width * 0.66) return "right"
        return "float"
    }

    Rectangle {
        anchors.fill: parent
        color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.42)
    }

    // Левая / верхняя зона Split
    Rectangle {
        x: 20
        y: ThemePriliv.statusBarHeight + 20
        width: overlay.portrait ? (parent.width - 40) : Math.round((parent.width - 56) * 0.32)
        height: overlay.portrait ? Math.round((parent.height - 220) * 0.32) : (parent.height - ThemePriliv.statusBarHeight - 140)
        radius: 24
        color: overlay.hoveredZone === "left" ? ThemePriliv.accentSoft : ThemePriliv.withAlpha(ThemePriliv.surfaceBase, 0.68)
        border.width: overlay.hoveredZone === "left" ? 2.5 : 1.5
        border.color: overlay.hoveredZone === "left" ? ThemePriliv.accent : ThemePriliv.rimColor
        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: overlay.portrait ? "splitscreen_top" : "splitscreen_left"
                font.family: ThemePriliv.fontIcons; font.pixelSize: 40
                color: overlay.hoveredZone === "left" ? ThemePriliv.accent : ThemePriliv.focus
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: overlay.portrait ? "Split сверху" : "Split слева"
                font.family: ThemePriliv.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold
                color: ThemePriliv.textPrimary
            }
        }
    }

    // Центральная зона Плавающее / PiP
    Rectangle {
        anchors.horizontalCenter: parent.horizontalCenter
        y: overlay.portrait ? Math.round(parent.height * 0.39) : (ThemePriliv.statusBarHeight + 60)
        width: overlay.portrait ? (parent.width - 80) : Math.round((parent.width - 56) * 0.30)
        height: overlay.portrait ? Math.round((parent.height - 220) * 0.28) : (parent.height - ThemePriliv.statusBarHeight - 220)
        radius: 24
        color: overlay.hoveredZone === "float" ? ThemePriliv.focusSoft : ThemePriliv.withAlpha(ThemePriliv.surfaceBase, 0.68)
        border.width: overlay.hoveredZone === "float" ? 2.5 : 1.5
        border.color: overlay.hoveredZone === "float" ? ThemePriliv.focus : ThemePriliv.rimColor
        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "picture_in_picture_alt"
                font.family: ThemePriliv.fontIcons; font.pixelSize: 40
                color: overlay.hoveredZone === "float" ? ThemePriliv.focus : ThemePriliv.accent
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Плавающее окно"
                font.family: ThemePriliv.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold
                color: ThemePriliv.textPrimary
            }
            Text {
                visible: overlay.dragTitle !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                text: overlay.dragTitle
                font.family: ThemePriliv.fontBody; font.pixelSize: 13
                color: ThemePriliv.textSecondary
            }
        }
    }

    // Правая / нижняя зона Split
    Rectangle {
        x: overlay.portrait ? 20 : (parent.width - width - 20)
        y: overlay.portrait ? Math.round(parent.height * 0.68) : (ThemePriliv.statusBarHeight + 20)
        width: overlay.portrait ? (parent.width - 40) : Math.round((parent.width - 56) * 0.32)
        height: overlay.portrait ? Math.round((parent.height - 220) * 0.28) : (parent.height - ThemePriliv.statusBarHeight - 140)
        radius: 24
        color: overlay.hoveredZone === "right" ? ThemePriliv.accentSoft : ThemePriliv.withAlpha(ThemePriliv.surfaceBase, 0.68)
        border.width: overlay.hoveredZone === "right" ? 2.5 : 1.5
        border.color: overlay.hoveredZone === "right" ? ThemePriliv.accent : ThemePriliv.rimColor
        Column {
            anchors.centerIn: parent
            spacing: 8
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: overlay.portrait ? "splitscreen_bottom" : "splitscreen_right"
                font.family: ThemePriliv.fontIcons; font.pixelSize: 40
                color: overlay.hoveredZone === "right" ? ThemePriliv.accent : ThemePriliv.focus
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: overlay.portrait ? "Split снизу" : "Split справа"
                font.family: ThemePriliv.fontDisplay; font.pixelSize: 18; font.weight: Font.Bold
                color: ThemePriliv.textPrimary
            }
        }
    }
}
