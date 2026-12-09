// Стеклянное меню разделителя Smart Split-Screen:
// Обмен половин, пресеты 35:65 / 50:50 / 65:35 и сохранение App Pair в док.
import QtQuick
import Popka.Ui

Item {
    id: pop
    property bool open: false
    property real currentRatio: 0.5

    signal closeRequested()
    signal swapRequested()
    signal ratioSelected(real ratio)
    signal savePairRequested()

    visible: open
    focus: open
    Keys.onEscapePressed: (ev) => {
        pop.closeRequested()
        ev.accepted = true
    }

    MouseArea {
        anchors.fill: parent
        onClicked: pop.closeRequested()
    }

    PrilivSurface {
        anchors.centerIn: parent
        width: popRow.implicitWidth + 28
        height: 60
        radius: 20
        fillColor: ThemePriliv.glassPanel
        borderColor: ThemePriliv.accent
        elevated: true

        MouseArea { anchors.fill: parent }

        Row {
            id: popRow
            anchors.centerIn: parent
            spacing: 8

            // Обмен окон
            Rectangle {
                height: 42; width: 46; radius: 13
                color: swapArea.pressed ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "swap_horiz"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 22
                    color: ThemePriliv.focus
                }
                MouseArea {
                    id: swapArea
                    anchors.fill: parent
                    onClicked: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                        pop.swapRequested()
                        pop.closeRequested()
                    }
                }
            }

            // Пресеты пропорций 35:65, 50:50, 65:35
            Repeater {
                model: [
                    { r: 0.35, label: "35:65" },
                    { r: 0.50, label: "50:50" },
                    { r: 0.65, label: "65:35" }
                ]
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool sel: Math.abs(pop.currentRatio - modelData.r) < 0.04
                    height: 42; width: 64; radius: 13
                    color: sel ? ThemePriliv.accent
                         : rArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                    border.width: 1; border.color: sel ? ThemePriliv.accent : ThemePriliv.rimColor
                    Text {
                        anchors.centerIn: parent
                        text: modelData.label
                        font.family: ThemePriliv.fontMono; font.pixelSize: 13; font.weight: Font.Bold
                        color: sel ? ThemePriliv.accentText : ThemePriliv.textPrimary
                    }
                    MouseArea {
                        id: rArea
                        anchors.fill: parent
                        onClicked: {
                            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                naomiHaptics.tap(10)
                            pop.ratioSelected(modelData.r)
                            pop.closeRequested()
                        }
                    }
                }
            }

            // Сохранить пару в док (App Pair)
            Rectangle {
                height: 42; width: saveRow.implicitWidth + 22; radius: 13
                color: saveArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.accentSoft
                border.width: 1; border.color: ThemePriliv.accent
                Row {
                    id: saveRow
                    anchors.centerIn: parent
                    spacing: 5
                    Text {
                        text: "star"
                        font.family: ThemePriliv.fontIcons; font.pixelSize: 18
                        color: ThemePriliv.accent
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    Text {
                        text: "В док"
                        font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Bold
                        color: ThemePriliv.textPrimary
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }
                MouseArea {
                    id: saveArea
                    anchors.fill: parent
                    onClicked: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(14)
                        pop.savePairRequested()
                        pop.closeRequested()
                    }
                }
            }
        }
    }
}
