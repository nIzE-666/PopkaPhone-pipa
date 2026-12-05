// Раздел «Внешний вид и обои» — галерея обоев, формат часов/даты, анимации и терминал.
import QtQuick
import Popka.Ui

Column {
    id: page
    property var sw
    width: parent ? parent.width : 640
    spacing: 18

    readonly property string currentWall: naomiFiles.wallpaper
    readonly property var wallTiles: {
        const out = [{ kind: "dark", path: "", title: "Горизонт Прилив", sub: "Ночной градиент" }]
        for (const p of (naomiFiles.wallpapers || [])) {
            const name = p.substring(p.lastIndexOf("/") + 1)
            out.push({ kind: "file", path: p, title: name.replace(/\.[^.]*$/, ""), sub: "Из коллекции" })
        }
        out.push({ kind: "files", path: "", title: "Выбрать из «Файлов»…", sub: "Открыть Изображения" })
        return out
    }

    // ---------- 1. Обои ----------
    SettingsCard {
        width: page.width
        icon: "wallpaper"
        iconColor: ThemePriliv.accent
        title: "Обои рабочего стола"
        subtitle: "Выбранный фон мягко приглушается ради читаемости текста"

        Grid {
            width: parent.width
            columns: page.width >= 560 ? 3 : 2
            columnSpacing: 12
            rowSpacing: 12
            readonly property real tileW: Math.floor((width - columnSpacing * (columns - 1)) / columns)

            Repeater {
                model: page.wallTiles
                delegate: Rectangle {
                    required property var modelData
                    readonly property bool selected: modelData.kind === "file"
                                                   ? page.currentWall === modelData.path
                                                   : (modelData.kind === "dark" && page.currentWall === "")
                    width: parent.tileW
                    height: Math.round(width * 0.62) + 46
                    radius: 18
                    color: selected ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised
                    border.width: selected ? 2 : 1
                    border.color: selected ? ThemePriliv.accent : ThemePriliv.rimColor
                    clip: true

                    Item {
                        id: preview
                        anchors.left: parent.left; anchors.right: parent.right; anchors.top: parent.top
                        height: parent.height - 46

                        Rectangle {
                            anchors.fill: parent
                            visible: modelData.kind !== "file"
                            gradient: Gradient {
                                GradientStop { position: 0.0; color: modelData.kind === "dark" ? ThemePriliv.bgNight : ThemePriliv.surfaceBase }
                                GradientStop { position: 0.65; color: modelData.kind === "dark" ? ThemePriliv.bgDeep : ThemePriliv.surfaceRaised }
                                GradientStop { position: 1.0; color: modelData.kind === "dark" ? ThemePriliv.horizon : ThemePriliv.surfaceBase }
                            }
                        }

                        Image {
                            anchors.fill: parent
                            visible: modelData.kind === "file"
                            source: modelData.kind === "file" ? ("file://" + modelData.path) : ""
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 360
                            asynchronous: true
                        }

                        Text {
                            visible: modelData.kind === "files"
                            anchors.centerIn: parent
                            text: "add_photo_alternate"
                            font.family: ThemePriliv.fontIcons
                            font.pixelSize: 34
                            color: ThemePriliv.focus
                        }

                        Rectangle {
                            visible: selected
                            anchors.right: parent.right; anchors.top: parent.top
                            anchors.margins: 8
                            width: 26; height: 26; radius: 13
                            color: ThemePriliv.accent
                            Text {
                                anchors.centerIn: parent
                                text: "check"
                                font.family: ThemePriliv.fontIcons
                                font.pixelSize: 17
                                color: ThemePriliv.accentText
                            }
                        }
                    }

                    Text {
                        anchors.left: parent.left; anchors.right: parent.right
                        anchors.top: preview.bottom; anchors.bottom: parent.bottom
                        anchors.leftMargin: 12; anchors.rightMargin: 12
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                        text: modelData.title
                        font.family: ThemePriliv.fontBody
                        font.pixelSize: 13
                        font.weight: selected ? Font.Bold : Font.Medium
                        color: selected ? ThemePriliv.accent : ThemePriliv.textPrimary
                    }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: {
                            if (modelData.kind === "files") {
                                if (page.sw && page.sw.desk)
                                    page.sw.desk.openFiles(naomiFiles.home + "/Pictures")
                            } else if (!selected) {
                                naomiFiles.setWallpaper(modelData.path)
                            }
                        }
                    }
                }
            }
        }
    }

    // ---------- 2. Часы, дата и движение ----------
    SettingsCard {
        width: page.width
        icon: "schedule"
        iconColor: ThemePriliv.focus
        title: "Часы, дата и анимации"
        subtitle: "Верхняя строка состояния и физика пружин «Прилив»"

        SettingsRow {
            width: parent.width
            title: "24-часовой формат времени"
            subtitle: page.sw.ui.clock24h ? "Например: 19:30" : "Например: 7:30 PM"
            PrilivSwitch {
                checked: page.sw.ui.clock24h
                onToggled: (v) => { page.sw.ui.clock24h = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Показывать секунды"
            subtitle: "Обновляет часы каждую секунду при включённом экране"
            PrilivSwitch {
                checked: page.sw.ui.clockSeconds
                onToggled: (v) => { page.sw.ui.clockSeconds = v }
            }
        }

        Text {
            text: "Формат даты в панели"
            font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Medium
            color: ThemePriliv.textSecondary
        }

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: [
                    { v: 1, t: "ВТ 24 НОЯ" },
                    { v: 2, t: "24.11" },
                    { v: 3, t: "TUE 24" },
                    { v: 0, t: "Скрыть" }
                ]
                PrilivChip {
                    required property var modelData
                    text: modelData.t
                    active: page.sw.ui.dateFormat === modelData.v
                    onClicked: page.sw.ui.dateFormat = modelData.v
                }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Уменьшить анимации"
            subtitle: "Отключает длинные пружины для максимальной резкости"
            PrilivSwitch {
                checked: page.sw.ui.reducedMotion
                onToggled: (v) => { page.sw.ui.reducedMotion = v }
            }
        }
    }

    // ---------- 3. Терминал ----------
    SettingsCard {
        width: page.width
        icon: "terminal"
        iconColor: ThemePriliv.statusActive
        title: "Терминал"
        subtitle: "Размер шрифта и сенсорная панель спецклавиш"

        SettingsRow {
            width: parent.width
            title: "Размер шрифта терминала"
            subtitle: "Комфортный масштаб моноширинного шрифта"
            PrilivStepper {
                value: page.sw.term.fontSize
                from: 10; to: 26; step: 1; unit: "px"
                onMoved: (v) => { page.sw.term.fontSize = v }
            }
        }

        SettingsRow {
            divider: true
            width: parent.width
            title: "Сенсорная панель спецклавиш (Esc, Tab, Ctrl)"
            subtitle: "Показ строки вспомогательных клавиш над клавиатурой"
        }

        Flow {
            width: parent.width
            spacing: 8
            Repeater {
                model: [
                    { v: 0, t: "Авто" },
                    { v: 1, t: "Всегда" },
                    { v: 2, t: "Скрыть" }
                ]
                PrilivChip {
                    required property var modelData
                    text: modelData.t
                    active: page.sw.ui.extraKeysMode === modelData.v
                    onClicked: page.sw.ui.extraKeysMode = modelData.v
                }
            }
        }
    }
}
