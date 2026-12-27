// Solaris Monolith AndroidLaunchOverlay (shell_v2/overlays z:40/9):
// Displays live Waydroid app launch status from naomiAndroid.launchingPackages (backed by F0592 TTL).
// Native Popka.Design + MonolithSurface, zero Naomi.Ui / desktop imports, zero idle animations.
import QtQuick
import Popka.Design

Item {
    id: pill
    objectName: "androidLaunchOverlay"

    property var packages: (typeof naomiAndroid !== "undefined" && naomiAndroid !== null
                            && naomiAndroid.launchingPackages)
                           ? naomiAndroid.launchingPackages : []
    property bool starting: typeof naomiAndroid !== "undefined" && naomiAndroid !== null
                            && naomiAndroid.state !== "on"

    function friendlyName(pkg) {
        const s = String(pkg || "")
        if (s === "com.android.vending") return "Google Play"
        if (s === "com.android.settings") return "Настройки Android"
        if (typeof naomiAndroid !== "undefined" && naomiAndroid && naomiAndroid.apps) {
            const apps = naomiAndroid.apps
            for (let i = 0; i < apps.length; ++i) {
                if (apps[i] && apps[i].pkg === s && apps[i].name)
                    return String(apps[i].name)
            }
        }
        return s
    }

    readonly property var displayNames: {
        const list = packages || []
        const out = []
        for (let i = 0; i < list.length; ++i)
            out.push(friendlyName(list[i]))
        return out
    }

    readonly property bool active: displayNames.length > 0
    visible: active
    width: 312
    height: 68

    MonolithSurface {
        anchors.fill: parent
        fillColor: Tokens.surface1
        rimColor: Tokens.ok
        rimHighlightColor: Tokens.rimHighlight
        cornerRadius: Tokens.rMd
        hairlineWidth: Tokens.hairline
    }

    Column {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 12
        spacing: 6

        Item {
            width: parent.width
            height: 18

            Row {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6
                Text {
                    text: "android"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 16
                    color: Tokens.ok
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: "WAYDROID"
                    font.family: Tokens.fontMono
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                    color: Tokens.textSecondary
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            Text {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: pill.starting ? "ЗАПУСК КОНТЕЙНЕРА" : "ОТКРЫВАЕТСЯ"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                color: Tokens.ok
            }
        }

        Text {
            objectName: "androidLaunchNamesText"
            width: parent.width
            elide: Text.ElideRight
            text: pill.displayNames.join(", ")
            font.family: Tokens.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Tokens.textPrimary
        }
    }
}
