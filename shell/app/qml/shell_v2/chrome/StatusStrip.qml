// Solaris Monolith StatusStrip (shell_v2/chrome z:30):
// Whisper-thin 20 dp borderless status strip. Leaves the center 36% free of edge gesture delay.
// Left zone opens LeftContextPanel; right zone opens RightControlPanel.
import QtQuick
import Popka.Design

Item {
    id: strip
    height: Tokens.statusStripHeight
    property date now: new Date()
    property bool immersive: false
    property string activeTitle: ""

    signal leftPanelRequested()
    signal rightPanelRequested()
    signal centerClicked()

    visible: !immersive

    readonly property bool clock24h: (typeof naomiSolaris !== "undefined" && naomiSolaris) ? naomiSolaris.clock24h : true
    readonly property int unreadCount: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge) ? naomiTabletBridge.unreadCount : 0
    readonly property bool phoneOk: typeof naomiPhone !== "undefined" && naomiPhone !== null && naomiPhone.available
    readonly property int batteryPct: phoneOk && naomiPhone.battery ? Math.round(naomiPhone.battery.percent || 0) : 0
    readonly property bool charging: phoneOk && naomiPhone.battery && !!naomiPhone.battery.charging
    readonly property bool wifiConnected: phoneOk && naomiPhone.wifi && naomiPhone.wifi.state === "connected"
    readonly property bool vpnActive: typeof naomiSystemTools !== "undefined" && naomiSystemTools && naomiSystemTools.vpnActive
    readonly property int refreshHz: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? Math.round(naomiDisplay.refreshHz || 120) : 120

    readonly property bool hasMedia: typeof naomiTabletBridge !== "undefined" && naomiTabletBridge && naomiTabletBridge.hasMedia
    readonly property bool mediaPlaying: hasMedia && naomiTabletBridge.mediaPlaying
    readonly property bool rxConnected: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.connected
    readonly property bool voiceActive: typeof naomiKeyboard !== "undefined" && naomiKeyboard
                                        && (naomiKeyboard.voiceState === "listening" || naomiKeyboard.voiceState === "processing")

    function shortDateRu(d) {
        const days = ["ВС", "ПН", "ВТ", "СР", "ЧТ", "ПТ", "СБ"]
        const months = ["ЯНВ", "ФЕВ", "МАР", "АПР", "МАЙ", "ИЮН", "ИЮЛ", "АВГ", "СЕН", "ОКТ", "НОЯ", "ДЕК"]
        return days[d.getDay()] + " " + d.getDate() + " " + months[d.getMonth()]
    }

    // Left corner cluster (time + date + unread accent dot)
    Item {
        anchors.left: parent.left
        anchors.leftMargin: 14
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.min(parent.width * 0.30, leftRow.implicitWidth + 12)

        Row {
            id: leftRow
            anchors.verticalCenter: parent.verticalCenter
            spacing: 7

            Text {
                text: Qt.formatTime(strip.now, strip.clock24h ? "HH:mm" : "h:mm ap")
                font.family: Tokens.fontMono
                font.pixelSize: 11
                font.weight: Font.Bold
                color: Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: strip.shortDateRu(strip.now)
                font.family: Tokens.fontMono
                font.pixelSize: 10
                color: Tokens.textMuted
                anchors.verticalCenter: parent.verticalCenter
            }

            Rectangle {
                visible: strip.unreadCount > 0
                width: 6
                height: 6
                radius: 3
                color: Tokens.accent
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        TapHandler {
            onTapped: strip.leftPanelRequested()
        }
    }

    // Free center 36% zone: live activity or active window title (zero EdgePending delay)
    Item {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.min(parent.width * 0.34, centerRow.implicitWidth + 16)
        visible: strip.voiceActive || strip.rxConnected || strip.hasMedia || strip.activeTitle !== ""

        Row {
            id: centerRow
            anchors.centerIn: parent
            spacing: 6

            Rectangle {
                visible: strip.voiceActive || strip.mediaPlaying || strip.rxConnected
                width: 5
                height: 5
                radius: 2.5
                anchors.verticalCenter: parent.verticalCenter
                color: strip.voiceActive ? Tokens.danger
                     : strip.rxConnected ? Tokens.cool : Tokens.ok
            }

            Text {
                width: Math.min(strip.width * 0.30, implicitWidth)
                elide: Text.ElideRight
                text: strip.voiceActive ? "Диктовка Parakeet STT…"
                    : strip.rxConnected ? ("PopkaLink · " + Math.round(naomiDisplayRx.fps || 120) + " FPS")
                    : strip.hasMedia ? (naomiTabletBridge.mediaTitle || "Медиа")
                    : strip.activeTitle
                font.family: Tokens.fontBody
                font.pixelSize: 11
                font.weight: Font.DemiBold
                color: Tokens.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        TapHandler {
            onTapped: strip.centerClicked()
        }
    }

    // Right corner cluster (VRR Hz + VPN + Wi-Fi + Battery %)
    Item {
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: Math.min(parent.width * 0.30, rightRow.implicitWidth + 12)

        Row {
            id: rightRow
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            Text {
                text: strip.refreshHz + "Hz"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                color: Tokens.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                visible: strip.vpnActive
                text: "vpn_key"
                font.family: Tokens.fontIcons
                font.pixelSize: 12
                color: Tokens.ok
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                text: strip.wifiConnected ? "wifi" : "wifi_off"
                font.family: Tokens.fontIcons
                font.pixelSize: 13
                color: strip.wifiConnected ? Tokens.textSecondary : Tokens.textMuted
                anchors.verticalCenter: parent.verticalCenter
            }

            Row {
                spacing: 2
                anchors.verticalCenter: parent.verticalCenter
                Text {
                    visible: strip.charging
                    text: "bolt"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 12
                    color: Tokens.ok
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: strip.batteryPct + "%"
                    font.family: Tokens.fontMono
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    color: strip.batteryPct <= 15 && !strip.charging ? Tokens.danger : Tokens.textPrimary
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
        }

        TapHandler {
            onTapped: strip.rightPanelRequested()
        }
    }
}
