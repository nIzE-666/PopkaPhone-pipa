// Живая капсула в центре StatusBar «Прилив 2.0» (LiveActivityCapsule):
// Объединяет активные фоновые события с авто-приоритетом:
//   1. Голосовая диктовка Parakeet STT (живой уровень + стоп в 1 тап)
//   2. Активный 2-й монитор PopkaLink (FPS + фокус в 1 тап)
//   3. Играющий медиаплеер MPRIS (название трека + поповер управления без выхода из приложения)
//   4. Активный VPN / Screen OCR
// Горизонтальный свайп переключает между активными событиями.
import QtQuick
import Popka.Ui

Item {
    id: pill
    property bool popoverOpen: false
    property int manualIndex: 0
    property real maxWidth: 300

    signal openPopkaLinkRequested()
    signal openVpnRequested()
    signal togglePopoverRequested()
    signal closePopoverRequested()

    readonly property bool voiceActive: naomiKeyboard !== null
        && (naomiKeyboard.voiceState === "listening" || naomiKeyboard.voiceState === "processing")
    readonly property bool rxConnected: typeof naomiDisplayRx !== "undefined" && naomiDisplayRx && naomiDisplayRx.connected
    readonly property bool mediaActive: naomiTabletBridge !== null && naomiTabletBridge.hasMedia
    readonly property bool mediaPlaying: naomiTabletBridge !== null && naomiTabletBridge.mediaPlaying
    readonly property bool vpnActive: naomiSystemTools !== null && naomiSystemTools.vpnActiveProfile !== ""
    readonly property bool ocrActive: naomiSystemTools !== null && naomiSystemTools.ocrBusy

    onVoiceActiveChanged: if (voiceActive) manualIndex = 0
    onOcrActiveChanged: if (ocrActive) manualIndex = 0
    onCurrentChanged: if (popoverOpen && (!current || current.id !== "media")) closePopoverRequested()

    readonly property var activities: {
        const list = []
        if (voiceActive) {
            list.push({
                id: "voice",
                icon: "mic",
                color: naomiKeyboard.voiceState === "processing" ? ThemePriliv.statusActive : ThemePriliv.statusDanger,
                text: naomiKeyboard.voiceState === "processing" ? "Распознаю речь…" : "Диктовка RU/EN"
            })
        }
        if (ocrActive) {
            list.push({
                id: "ocr",
                icon: "document_scanner",
                color: ThemePriliv.focus,
                text: "Распознавание текста…"
            })
        }
        if (rxConnected) {
            list.push({
                id: "popkalink",
                icon: "desktop_windows",
                color: ThemePriliv.statusActive,
                text: "PopkaLink · " + Math.round(naomiDisplayRx.fps) + " Гц"
            })
        }
        if (mediaActive) {
            const title = naomiTabletBridge.mediaTitle || naomiTabletBridge.mediaPlayerName || "Медиа"
            list.push({
                id: "media",
                icon: mediaPlaying ? "graphic_eq" : "music_note",
                color: mediaPlaying ? ThemePriliv.accent : ThemePriliv.textSecondary,
                text: title
            })
        }
        if (vpnActive) {
            list.push({
                id: "vpn",
                icon: "vpn_key",
                color: ThemePriliv.statusActive,
                text: "VPN · " + naomiSystemTools.vpnActiveProfile
            })
        }
        return list
    }

    readonly property bool hasAny: activities.length > 0
    readonly property var current: hasAny ? activities[manualIndex % activities.length] : null

    visible: hasAny
    height: 38
    width: hasAny ? Math.min(maxWidth, Math.max(96, pillRow.implicitWidth + 24)) : 0

    Behavior on width {
        enabled: !ThemePriliv.reducedMotion
        NumberAnimation { duration: 180; easing.type: Easing.OutCubic }
    }

    Rectangle {
        anchors.fill: parent
        radius: 19
        scale: pillTap.pressed ? 0.96 : 1.0
        color: pillTap.pressed ? ThemePriliv.surfacePressed
             : pill.popoverOpen ? ThemePriliv.accentSoft
             : ThemePriliv.withAlpha(ThemePriliv.surfaceRaised, 0.90)
        border.width: 1
        border.color: pill.popoverOpen ? ThemePriliv.accent
                    : (pill.current ? ThemePriliv.withAlpha(pill.current.color, 0.65) : ThemePriliv.rimColor)

        Behavior on scale {
            enabled: !ThemePriliv.reducedMotion
            NumberAnimation { duration: 90 }
        }

        Row {
            id: pillRow
            anchors.centerIn: parent
            spacing: 7

            // Живая пульсирующая точка для диктовки или играющего трека
            Rectangle {
                visible: pill.current !== null && (pill.current.id === "voice" || (pill.current.id === "media" && pill.mediaPlaying))
                width: 7; height: 7; radius: 3.5
                anchors.verticalCenter: parent.verticalCenter
                color: pill.current ? pill.current.color : ThemePriliv.accent
            }

            Text {
                text: pill.current ? pill.current.icon : "apps"
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 17
                color: pill.current ? pill.current.color : ThemePriliv.accent
                anchors.verticalCenter: parent.verticalCenter
            }

            Text {
                width: Math.min(Math.max(44, pill.maxWidth - 76), implicitWidth)
                elide: Text.ElideRight
                text: pill.current ? pill.current.text : ""
                font.family: ThemePriliv.fontBody
                font.pixelSize: 13
                font.weight: Font.DemiBold
                color: ThemePriliv.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }

            // Точки-индикаторы, если одновременно >1 активности
            Text {
                visible: pill.activities.length > 1
                text: (pill.manualIndex % pill.activities.length + 1) + "/" + pill.activities.length
                font.family: ThemePriliv.fontMono
                font.pixelSize: 10
                color: ThemePriliv.textMuted
                anchors.verticalCenter: parent.verticalCenter
            }
        }

        TapHandler {
            id: pillTap
            onTapped: {
                if (!pill.current) return
                if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                    naomiHaptics.tap(10)
                if (pill.current.id === "voice" && naomiKeyboard) {
                    naomiKeyboard.stopVoice()
                } else if (pill.current.id === "popkalink") {
                    pill.openPopkaLinkRequested()
                } else if (pill.current.id === "vpn") {
                    pill.openVpnRequested()
                } else if (pill.current.id === "media") {
                    pill.togglePopoverRequested()
                }
            }
        }

        DragHandler {
            target: null
            yAxis.enabled: false
            dragThreshold: 8
            onActiveChanged: {
                if (!active && pill.activities.length > 1
                        && Math.abs(centroid.position.x - centroid.pressPosition.x) > 22) {
                    const dir = centroid.position.x < centroid.pressPosition.x ? 1 : -1
                    pill.manualIndex = (pill.manualIndex + dir + pill.activities.length) % pill.activities.length
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(8)
                }
            }
        }
    }
}
