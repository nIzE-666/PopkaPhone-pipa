// Матовая поверхность «Прилив» с тонкой кромкой 1 dp (#536784) и мягкой тенью.
// Построена на плотной тонировке без тяжёлого live-размытия для честных 120/144 Гц на Adreno 650.
import QtQuick

Item {
    id: root
    property real radius: ThemePriliv.radiusCard
    property bool raised: false
    property bool elevated: false
    property color fillColor: raised ? ThemePriliv.glassCardHigh : ThemePriliv.glassCard
    property color borderColor: ThemePriliv.rimColor
    property real borderWidth: 1
    property bool topGlow: true

    // Одна мягкая тень для дока и быстрых настроек (дёшево для Scene Graph)
    Rectangle {
        visible: root.elevated
        x: 0
        y: 8
        width: parent.width
        height: parent.height
        radius: root.radius + 2
        color: ThemePriliv.shadowColor
        opacity: 0.72
    }

    Rectangle {
        id: card
        anchors.fill: parent
        radius: root.radius
        color: root.fillColor
        border.width: root.borderWidth
        border.color: root.borderColor

        // Едва заметный световой блик по верхней кромке («свет под матовым стеклом»)
        Rectangle {
            visible: root.topGlow
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.radius * 0.75
            anchors.rightMargin: root.radius * 0.75
            y: 1
            height: 1
            color: ThemePriliv.rimBright
            opacity: 0.55
        }
    }
}
