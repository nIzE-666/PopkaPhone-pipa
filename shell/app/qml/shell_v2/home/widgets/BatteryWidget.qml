// Solaris Monolith BatteryWidget (HomeCanvas):
// Compact 2x2+ power, charge limit, skin temperature, and active VRR display badge.
import QtQuick
import Popka.Design

MonolithSurface {
    id: card
    property string widgetId: ""
    property var widgetConfig: ({})
    property date now: new Date()
    property bool editMode: false

    fillColor: Tokens.surface1
    rimColor: Tokens.rim
    rimHighlightColor: Tokens.rimHighlight
    cornerRadius: Tokens.rMd
    hairlineWidth: Tokens.hairline

    readonly property bool phoneOk: typeof naomiPhone !== "undefined" && naomiPhone !== null && naomiPhone.available
    readonly property int pct: phoneOk ? Math.round(naomiPhone.battery.percent || 0) : 0
    readonly property bool charging: phoneOk && !!naomiPhone.battery.charging
    readonly property int chargeStop: phoneOk && naomiPhone.charge ? Math.round(naomiPhone.charge.stop || 0) : 0
    readonly property real tempC: phoneOk && naomiPhone.perf ? Number(naomiPhone.perf.skinTempC || 0) : 0
    readonly property int hz: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? Math.round(naomiDisplay.refreshHz || 120) : 120

    Item {
        anchors.fill: parent
        anchors.margins: 16

        Row {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            spacing: 6

            Text {
                text: "ЗАРЯД"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 0.9
                color: Tokens.textMuted
                anchors.verticalCenter: parent.verticalCenter
            }

            Rectangle {
                visible: card.chargeStop > 0 && card.chargeStop < 100
                height: 18
                width: limLbl.implicitWidth + 10
                radius: 9
                color: Tokens.accentSoft
                anchors.verticalCenter: parent.verticalCenter

                Text {
                    id: limLbl
                    anchors.centerIn: parent
                    text: card.chargeStop + "%"
                    font.family: Tokens.fontMono
                    font.pixelSize: 9
                    font.weight: Font.Bold
                    color: Tokens.accent
                }
            }
        }

        Row {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            Text {
                text: card.pct + "%"
                font.family: Tokens.fontDisplay
                font.pixelSize: Math.max(28, Math.min(44, Math.round(card.height * 0.28)))
                font.weight: Font.DemiBold
                color: card.pct <= 15 && !card.charging ? Tokens.danger : Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                visible: card.charging
                text: "bolt"
                font.family: Tokens.fontIcons
                font.pixelSize: 22
                color: Tokens.ok
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            elide: Text.ElideRight
            text: (card.tempC > 0 ? (Math.round(card.tempC) + "°C · ") : "") + card.hz + " Гц"
            font.family: Tokens.fontMono
            font.pixelSize: 11
            color: Tokens.textSecondary
        }
    }
}
