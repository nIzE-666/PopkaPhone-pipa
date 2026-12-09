// Полка быстрого переноса и мультимедийный буфер обмена «Прилив 2.0» (DropShelf):
// Хранит до 12 элементов (текст, ссылки, файлы, изображения) между любыми окнами и ПК.
// Открывается кнопкой полки в StatusBar или через OmniSpotlight.
import QtQuick
import Popka.Ui

Item {
    id: shelf
    property bool open: false
    property string toastText: ""

    signal closeRequested()
    signal openFileRequested(string path)
    signal openUrlRequested(string url)

    visible: open
    focus: open
    Keys.onEscapePressed: (ev) => {
        shelf.closeRequested()
        ev.accepted = true
    }

    Timer { id: toastTimer; interval: 2200; onTriggered: shelf.toastText = "" }
    function showToast(msg) {
        toastText = msg
        toastTimer.restart()
    }

    Connections {
        target: naomiSystemTools
        function onClipboardChanged() {
            if (shelf.open && naomiSystemTools.pcClipboardStatus !== "")
                shelf.showToast(naomiSystemTools.pcClipboardStatus)
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: shelf.closeRequested()
    }

    PrilivSurface {
        id: drawer
        anchors.right: parent.right
        anchors.rightMargin: 20
        anchors.top: parent.top
        anchors.topMargin: ThemePriliv.statusBarHeight + 12
        anchors.bottom: parent.bottom
        anchors.bottomMargin: ThemePriliv.dockHeight + ThemePriliv.dockBottomMargin + 16
        width: Math.min(390, parent.width - 40)
        radius: ThemePriliv.radiusCard
        fillColor: ThemePriliv.glassPanel
        borderColor: ThemePriliv.accentBorder
        elevated: true

        MouseArea { anchors.fill: parent }

        // Шапка полки
        Row {
            id: header
            x: 18; y: 16
            width: parent.width - 36
            height: 44
            spacing: 8

            Column {
                width: parent.width - 104
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    text: "Полка обмена"
                    font.family: ThemePriliv.fontDisplay
                    font.pixelSize: 19
                    font.weight: Font.Bold
                    color: ThemePriliv.textPrimary
                }
                Text {
                    text: shelf.toastText !== "" ? shelf.toastText
                        : (naomiDropShelf ? ("Элементов: " + naomiDropShelf.count + " / 12 · тап — копировать") : "")
                    font.family: ThemePriliv.fontBody
                    font.pixelSize: 12
                    color: shelf.toastText !== "" ? ThemePriliv.statusActive : ThemePriliv.textSecondary
                    elide: Text.ElideRight
                    width: parent.width
                }
            }

            // Очистить незакреплённые
            Rectangle {
                width: 44; height: 44; radius: 14
                color: clrArea.pressed ? ThemePriliv.statusDangerSoft : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "delete_sweep"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                    color: ThemePriliv.textPrimary
                }
                MouseArea {
                    id: clrArea
                    anchors.fill: parent
                    onClicked: {
                        if (naomiDropShelf) naomiDropShelf.clearUnpinned()
                        shelf.showToast("Очищено (закреплённые сохранены)")
                    }
                }
            }

            // Закрыть
            Rectangle {
                width: 44; height: 44; radius: 14
                color: clsArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "close"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                    color: ThemePriliv.textPrimary
                }
                MouseArea {
                    id: clsArea
                    anchors.fill: parent
                    onClicked: shelf.closeRequested()
                }
            }
        }

        // Кнопки синхронизации с ПК
        Row {
            id: pcRow
            x: 18
            y: header.y + header.height + 10
            width: parent.width - 36
            spacing: 8

            Rectangle {
                width: Math.floor((parent.width - 8) / 2)
                height: 40; radius: 12
                color: pullArea.pressed ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Row {
                    anchors.centerIn: parent; spacing: 6
                    Text { text: "download"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.focus; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "Забрать с ПК"; font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold; color: ThemePriliv.textPrimary; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea {
                    id: pullArea; anchors.fill: parent
                    onClicked: { naomiSystemTools.pullPcClipboard(); shelf.showToast("Запрос буфера ПК…") }
                }
            }

            Rectangle {
                width: Math.floor((parent.width - 8) / 2)
                height: 40; radius: 12
                color: pushArea.pressed ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Row {
                    anchors.centerIn: parent; spacing: 6
                    Text { text: "upload"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.accent; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "Отправить на ПК"; font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.DemiBold; color: ThemePriliv.textPrimary; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea {
                    id: pushArea; anchors.fill: parent
                    onClicked: { naomiSystemTools.pushPcClipboard(""); shelf.showToast("Отправка на ПК…") }
                }
            }
        }

        // Список элементов полки
        ListView {
            id: shelfList
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: pcRow.bottom
            anchors.bottom: parent.bottom
            anchors.margins: 16
            anchors.topMargin: 12
            spacing: 10
            clip: true
            flickDeceleration: ThemePriliv.flickDecel
            maximumFlickVelocity: ThemePriliv.flickMaxVelocity
            pixelAligned: true
            boundsBehavior: Flickable.StopAtBounds
            model: naomiDropShelf ? naomiDropShelf.items : []

            delegate: Rectangle {
                required property var modelData
                width: shelfList.width
                height: modelData.type === "image" ? 94 : 74
                radius: 16
                color: itemArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1
                border.color: modelData.pinned ? ThemePriliv.accent : ThemePriliv.rimSoft

                MouseArea {
                    id: itemArea
                    anchors.fill: parent
                    onClicked: {
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(10)
                        if (naomiDropShelf)
                            naomiDropShelf.copyToClipboard(modelData.id)
                        shelf.showToast("Скопировано в буфер")
                    }
                }

                // Превью или иконка типа
                Rectangle {
                    id: iconBox
                    x: 12
                    anchors.verticalCenter: parent.verticalCenter
                    width: modelData.type === "image" ? 68 : 44
                    height: modelData.type === "image" ? 68 : 44
                    radius: 12
                    color: ThemePriliv.bgDeep
                    border.width: 1
                    border.color: ThemePriliv.rimSoft
                    clip: true

                    Image {
                        visible: modelData.type === "image" && modelData.thumb !== ""
                        anchors.fill: parent
                        source: modelData.thumb || ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(136, 136)
                        asynchronous: true
                    }
                    Text {
                        visible: modelData.type !== "image"
                        anchors.centerIn: parent
                        text: modelData.type === "url" ? "link"
                            : modelData.type === "file" ? "description" : "notes"
                        font.family: ThemePriliv.fontIcons
                        font.pixelSize: 22
                        color: modelData.type === "url" ? ThemePriliv.statusActive : ThemePriliv.focus
                    }
                }

                Column {
                    anchors.left: iconBox.right
                    anchors.leftMargin: 10
                    anchors.right: itemBtns.left
                    anchors.rightMargin: 6
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: modelData.title || ""
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 14
                        font.weight: Font.DemiBold
                        color: ThemePriliv.textPrimary
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: modelData.source + " · " + (modelData.preview || "")
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 12
                        color: ThemePriliv.textSecondary
                    }
                }

                Row {
                    id: itemBtns
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6
                    z: 5

                    // Открыть URL или файл
                    Rectangle {
                        visible: modelData.type === "url" || modelData.type === "file" || modelData.type === "image"
                        width: 42; height: 42; radius: 12
                        color: openItemArea.pressed ? ThemePriliv.accentSoft : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "open_in_new"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: ThemePriliv.statusActive
                        }
                        MouseArea {
                            id: openItemArea
                            anchors.fill: parent
                            onClicked: {
                                shelf.closeRequested()
                                if (modelData.type === "url")
                                    shelf.openUrlRequested(modelData.payload)
                                else
                                    shelf.openFileRequested(modelData.filePath)
                            }
                        }
                    }

                    // Закрепить
                    Rectangle {
                        width: 42; height: 42; radius: 12
                        color: pinArea.pressed ? ThemePriliv.accentSoft : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "keep"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: modelData.pinned ? ThemePriliv.accent : ThemePriliv.textMuted
                        }
                        MouseArea {
                            id: pinArea
                            anchors.fill: parent
                            onClicked: if (naomiDropShelf) naomiDropShelf.togglePin(modelData.id)
                        }
                    }

                    // Удалить
                    Rectangle {
                        width: 42; height: 42; radius: 12
                        color: delArea.pressed ? ThemePriliv.statusDangerSoft : "transparent"
                        Text {
                            anchors.centerIn: parent
                            text: "close"
                            font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                            color: ThemePriliv.textSecondary
                        }
                        MouseArea {
                            id: delArea
                            anchors.fill: parent
                            onClicked: if (naomiDropShelf) naomiDropShelf.removeItem(modelData.id)
                        }
                    }
                }
            }

            Column {
                visible: !naomiDropShelf || naomiDropShelf.count === 0
                anchors.centerIn: parent
                spacing: 8
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "inventory_2"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 40
                    color: ThemePriliv.textMuted
                }
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Скопируйте текст, ссылку или картинку —\nони появятся здесь для быстрого переноса"
                    horizontalAlignment: Text.AlignHCenter
                    font.family: ThemePriliv.fontBody; font.pixelSize: 14
                    color: ThemePriliv.textSecondary
                }
            }
        }
    }
}
