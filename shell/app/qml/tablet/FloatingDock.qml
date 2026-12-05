// Парящий нижний док «Прилив» (~656×84 dp, 24 dp от нижней кромки).
// Порядок: Все приложения, Файлы, Браузер, Telegram, Stream Tube, Камера, Настройки, Недавние.
// В портрете автоматически сжимает отступы, сохраняя сенсорные цели >= 48 dp.
import QtQuick
import Popka.Ui

Item {
    id: dock
    property bool portrait: false
    property string activeTaskId: ""
    property int taskCount: 0
    property bool drawerOpen: false
    property bool recentsOpen: false
    property var openStates: ({})   // id -> 0 | 0.5 | 1.0

    signal drawerClicked()
    signal recentsClicked()
    signal appClicked(string appId)
    signal appLongPressed(string appId)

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
        // В портрете (900 dp) показываем 7 основных целей (Камера остаётся в каталоге)
        if (portrait)
            return all.filter(i => i.id !== "camera")
        return all
    }

    implicitWidth: Math.min(parent ? parent.width - 32 : 656, Math.max(540, row.implicitWidth + 36))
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
        spacing: dock.portrait ? 8 : 10

        Repeater {
            model: dock.items
            delegate: AppIconTile {
                required property var modelData
                title: modelData.title
                icon: modelData.icon
                tint: modelData.tint
                iconBoxSize: dock.portrait ? 54 : 56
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
        }
    }
}
