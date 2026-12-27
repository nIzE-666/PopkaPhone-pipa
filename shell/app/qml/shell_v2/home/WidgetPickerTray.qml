// Solaris Monolith WidgetPickerTray (HomeCanvas edit mode):
// Bottom tray listing the 6 statically whitelisted Solaris widgets with default grid spans.
// Uses pure Rectangle chips inside Repeater (zero MonolithSurface/ShaderEffect in Repeater delegates).
import QtQuick
import Popka.Design

Item {
    id: tray
    property bool open: false
    property string statusHint: ""

    signal doneRequested()

    visible: open
    height: 82

    Timer {
        id: hintTimer
        interval: 2200
        onTriggered: tray.statusHint = ""
    }

    readonly property var catalog: [
        { type: "clock",     name: "Часы",      span: "4×2", icon: "schedule" },
        { type: "media",     name: "Медиа",     span: "4×2", icon: "music_note" },
        { type: "popkalink", name: "PopkaLink", span: "4×2", icon: "desktop_windows" },
        { type: "battery",   name: "Батарея",   span: "2×2", icon: "battery_full" },
        { type: "notes",     name: "Заметки",   span: "4×3", icon: "edit_note" },
        { type: "app_pair",  name: "Пара окон", span: "4×2", icon: "splitscreen_left" }
    ]

    MonolithSurface {
        anchors.fill: parent
        fillColor: Tokens.surface1
        rimColor: Tokens.accentBorder
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline
    }

    MouseArea { anchors.fill: parent }

    Row {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 14
        spacing: 10

        Flickable {
            width: Math.max(120, parent.width - doneBtn.width - 10)
            height: parent.height
            contentWidth: chipsRow.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            boundsBehavior: Flickable.StopAtBounds
            flickDeceleration: Tokens.flickDecel
            maximumFlickVelocity: Tokens.flickMaxVelocity
            clip: true

            Row {
                id: chipsRow
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                Repeater {
                    model: tray.catalog
                    delegate: Rectangle {
                        required property var modelData
                        height: 48
                        width: chipRow.implicitWidth + 22
                        radius: Tokens.rSm
                        color: chipTap.pressed ? Tokens.surface3 : Tokens.surface2
                        border.width: 1
                        border.color: chipTap.pressed ? Tokens.accent : Tokens.rim

                        Row {
                            id: chipRow
                            anchors.centerIn: parent
                            spacing: 7

                            Text {
                                text: modelData.icon
                                font.family: Tokens.fontIcons
                                font.pixelSize: 18
                                color: Tokens.accent
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: "+ " + modelData.name
                                font.family: Tokens.fontBody
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                                color: Tokens.textPrimary
                                anchors.verticalCenter: parent.verticalCenter
                            }
                            Text {
                                text: modelData.span
                                font.family: Tokens.fontMono
                                font.pixelSize: 10
                                color: Tokens.textMuted
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }

                        TapHandler {
                            id: chipTap
                            onTapped: {
                                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                                    naomiHaptics.tap(10)
                                if (typeof naomiWidgets !== "undefined" && naomiWidgets) {
                                    const id = naomiWidgets.addWidget(modelData.type)
                                    if (!id) {
                                        tray.statusHint = "Нет свободного места или достигнут лимит (16)"
                                        hintTimer.restart()
                                    } else {
                                        tray.statusHint = ""
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        MonolithButton {
            id: doneBtn
            anchors.verticalCenter: parent.verticalCenter
            height: 48
            accent: true
            text: "Готово"
            onClicked: tray.doneRequested()
        }
    }

    // Transient feedback pill if grid is full
    Rectangle {
        visible: tray.statusHint !== ""
        anchors.bottom: parent.top
        anchors.bottomMargin: 8
        anchors.horizontalCenter: parent.horizontalCenter
        height: 30
        width: hintLbl.implicitWidth + 24
        radius: 15
        color: Tokens.surface2
        border.width: 1
        border.color: Tokens.warn

        Text {
            id: hintLbl
            anchors.centerIn: parent
            text: tray.statusHint
            font.family: Tokens.fontBody
            font.pixelSize: 12
            font.weight: Font.Medium
            color: Tokens.textPrimary
        }
    }
}
