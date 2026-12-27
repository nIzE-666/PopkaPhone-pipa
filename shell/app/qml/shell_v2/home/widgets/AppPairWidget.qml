// Solaris Monolith AppPairWidget (HomeCanvas):
// Launches a configured 2-app Split View pair in 1 tap; persists selection via naomiWidgets.setWidgetConfig().
import QtQuick
import Popka.Design

MonolithSurface {
    id: card
    property string widgetId: ""
    property var widgetConfig: ({})
    property date now: new Date()
    property bool editMode: false

    signal launchPairRequested(string primaryId, string secondaryId)

    fillColor: Tokens.surface1
    rimColor: Tokens.rim
    rimHighlightColor: Tokens.rimHighlight
    cornerRadius: Tokens.rMd
    hairlineWidth: Tokens.hairline

    readonly property var presets: [
        { primaryId: "web", secondaryId: "telegram", title: "Браузер + Telegram" },
        { primaryId: "web", secondaryId: "files", title: "Браузер + Файлы" },
        { primaryId: "term", secondaryId: "files", title: "Терминал + Файлы" },
        { primaryId: "web", secondaryId: "deepseek", title: "Браузер + DeepSeek" }
    ]

    readonly property string primaryId: {
        if (widgetConfig && widgetConfig.primaryAppId)
            return String(widgetConfig.primaryAppId)
        if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.appPairs && naomiWM.appPairs.length > 0)
            return String(naomiWM.appPairs[0].primaryAppId || "web")
        return "web"
    }
    readonly property string secondaryId: {
        if (widgetConfig && widgetConfig.secondaryAppId)
            return String(widgetConfig.secondaryAppId)
        if (typeof naomiWM !== "undefined" && naomiWM && naomiWM.appPairs && naomiWM.appPairs.length > 0)
            return String(naomiWM.appPairs[0].secondaryAppId || "telegram")
        return "telegram"
    }

    function labelFor(appId) {
        switch (appId) {
        case "web": return "Браузер"
        case "telegram": return "Telegram"
        case "files": return "Файлы"
        case "term": return "Терминал"
        case "deepseek": return "DeepSeek"
        case "claude": return "Claude"
        case "streamtube": return "Stream Tube"
        case "popkalink": return "PopkaLink"
        default: return appId
        }
    }

    function cyclePreset() {
        if (typeof naomiWidgets === "undefined" || !naomiWidgets || widgetId === "")
            return
        let idx = presets.findIndex(p => p.primaryId === primaryId && p.secondaryId === secondaryId)
        idx = (idx + 1) % presets.length
        const next = presets[idx]
        naomiWidgets.setWidgetConfig(widgetId, {
            primaryAppId: next.primaryId,
            secondaryAppId: next.secondaryId
        })
    }

    Item {
        anchors.fill: parent
        anchors.margins: 16

        Item {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: 26

            Text {
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                text: "ПАРА ОКОН"
                font.family: Tokens.fontMono
                font.pixelSize: 10
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                color: Tokens.textMuted
            }

            MonolithButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                width: 32
                height: 26
                radius: Tokens.rXs
                icon: "swap_horiz"
                onClicked: card.cyclePreset()
            }
        }

        Text {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            anchors.verticalCenterOffset: -4
            elide: Text.ElideRight
            text: card.labelFor(card.primaryId) + " + " + card.labelFor(card.secondaryId)
            font.family: Tokens.fontBody
            font.pixelSize: 15
            font.weight: Font.Bold
            color: Tokens.textPrimary
        }

        MonolithButton {
            anchors.left: parent.left
            anchors.bottom: parent.bottom
            height: 36
            accent: true
            icon: "splitscreen_left"
            text: "Открыть Split"
            enabled: !card.editMode
            onClicked: card.launchPairRequested(card.primaryId, card.secondaryId)
        }
    }
}
