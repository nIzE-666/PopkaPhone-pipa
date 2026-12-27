// Solaris Monolith PopkaLinkWidget (HomeCanvas):
// Displays Windows 2nd-screen receiver state (naomiDisplayRx) and launches PopkaLink in 1 tap.
import QtQuick
import Popka.Design

MonolithSurface {
    id: card
    property string widgetId: ""
    property var widgetConfig: ({})
    property date now: new Date()
    property bool editMode: false

    signal openPopkaLinkRequested()

    fillColor: Tokens.surface1
    rimColor: Tokens.rim
    rimHighlightColor: Tokens.rimHighlight
    cornerRadius: Tokens.rMd
    hairlineWidth: Tokens.hairline

    readonly property bool rxAvailable: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx !== null
    readonly property bool connected: rxAvailable && naomiDisplayRx.connected
    readonly property string badgeText: connected
        ? (Math.round(naomiDisplayRx.fps || 120) + " FPS")
        : "Готов"

    Item {
        anchors.fill: parent
        anchors.margins: 16

        Item {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 22

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "POPKALINK"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                color: Tokens.textMuted
            }

            Rectangle {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                height: 22
                width: badgeLbl.implicitWidth + 14
                radius: 11
                color: card.connected ? Tokens.coolSoft : Tokens.surface2
                border.width: 1
                border.color: card.connected ? Tokens.cool : Tokens.rim

                Text {
                    id: badgeLbl
                    anchors.centerIn: parent
                    text: card.badgeText
                    font.family: Tokens.fontMono
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    color: card.connected ? Tokens.cool : Tokens.textSecondary
                }
            }
        }

        Column {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -2
            spacing: 3

            Text {
                width: parent.width
                elide: Text.ElideRight
                text: card.connected ? ("Windows · " + (naomiDisplayRx.transportLabel || "NV12")) : "2-й экран Windows"
                font.family: Tokens.fontBody
                font.pixelSize: 15
                font.weight: Font.Bold
                color: Tokens.textPrimary
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: card.rxAvailable ? (naomiDisplayRx.statusText || "USB / Wi-Fi · NV12 zero-copy") : "Приёмник не активен"
                font.family: Tokens.fontBody
                font.pixelSize: 12
                color: Tokens.textSecondary
            }
        }

        MonolithButton {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 36
            icon: "desktop_windows"
            text: card.connected ? "Открыть экран ПК" : "Запустить PopkaLink"
            accent: card.connected
            enabled: !card.editMode
            onClicked: card.openPopkaLinkRequested()
        }
    }
}
