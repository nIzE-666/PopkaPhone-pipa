// Ползунок уровня «Прилив» (высота 56 dp): крупный значок, заливка, читаемый табличный процент.
// Во время движения отдаёт предварительное значение (moved) с троттлингом, при отпускании — committed.
import QtQuick

Item {
    id: slider
    property string icon: "brightness_6"
    property string label: ""
    property real value: 0.5          // 0.0 .. 1.0
    property bool muted: false
    property bool interactive: true
    property color fillColor: muted ? ThemePriliv.rimColor : ThemePriliv.accent
    signal moved(real newValue)
    signal committed(real finalValue)
    signal iconClicked()

    implicitWidth: 384
    implicitHeight: ThemePriliv.tapPrimary // 56 dp

    property bool dragging: false
    property real liveValue: value
    onValueChanged: if (!dragging) liveValue = Math.max(0, Math.min(1, value))
    readonly property real shown: dragging ? liveValue : Math.max(0, Math.min(1, value))

    // Ограничитель частоты отправки команд на D-Bus/backlight во время свайпа
    property real pendingEmit: -1
    Timer {
        id: throttle
        interval: 32
        onTriggered: {
            if (slider.pendingEmit >= 0) {
                const v = slider.pendingEmit
                slider.pendingEmit = -1
                slider.moved(v)
            }
        }
    }

    function updateFromX(mx) {
        const leftEdge = iconBtn.width + 8
        const rightEdge = Math.max(leftEdge + 1, track.width - 8)
        const v = Math.max(0, Math.min(1, (mx - leftEdge) / (rightEdge - leftEdge)))
        liveValue = v
        pendingEmit = v
        if (!throttle.running)
            throttle.start()
    }

    Rectangle {
        id: track
        anchors.fill: parent
        radius: 20
        color: ThemePriliv.surfaceRaised
        border.width: 1
        border.color: slider.dragging ? ThemePriliv.focus : ThemePriliv.rimColor
        clip: true

        // Залитая часть шкалы (минимум height = 56 dp, чтобы пилюля иконки была аккуратной)
        Rectangle {
            id: fillRect
            x: 0
            y: 0
            width: Math.max(height, Math.round(track.width * slider.shown))
            height: track.height
            radius: 20
            color: slider.fillColor
            opacity: slider.muted ? 0.45 : 0.92
        }

        // Кнопка-иконка слева (например, MUTE для звука или автояркость)
        Item {
            id: iconBtn
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 48
            height: 48
            z: 2

            Rectangle {
                anchors.fill: parent
                radius: 16
                color: ThemePriliv.accentText
                opacity: iconTap.pressed ? 0.16 : 0.0
            }

            Text {
                anchors.centerIn: parent
                text: slider.icon
                font.family: ThemePriliv.fontIcons
                font.pixelSize: 22
                font.variableAxes: ({ "FILL": 1, "wght": 400 })
                // Иконка всегда лежит внутри залитой пилюли fillRect (width >= height),
                // поэтому при !muted всегда используем контрастный тёмный accentText (даже на 0%!).
                color: slider.muted ? ThemePriliv.textPrimary : ThemePriliv.accentText
            }

            MouseArea {
                id: iconTap
                anchors.fill: parent
                enabled: slider.interactive
                onClicked: {
                    if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                        naomiHaptics.tap(10)
                    slider.iconClicked()
                }
            }
        }

        // Подпись с отступом от 56 dp пилюли и геометрическим переключением контраста
        Text {
            id: labelText
            visible: slider.label !== ""
            anchors.left: iconBtn.right
            anchors.leftMargin: 12
            anchors.right: pctText.left
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: slider.label
            font.family: ThemePriliv.fontBody
            font.pixelSize: 14
            font.weight: Font.Medium
            color: !slider.muted && fillRect.width > (x + Math.min(width, implicitWidth) * 0.45)
                   ? ThemePriliv.accentText : ThemePriliv.textPrimary
            z: 2
        }

        // Крупный табличный процент справа
        Text {
            id: pctText
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(slider.shown * 100) + "%"
            font.family: ThemePriliv.fontBody
            font.pixelSize: 16
            font.weight: Font.Bold
            color: !slider.muted && fillRect.width > (x + width * 0.35)
                   ? ThemePriliv.accentText : ThemePriliv.textPrimary
            z: 2
        }

        // Область перетаскивания (справа от иконки; левый край дорожки соответствует честным 0%)
        MouseArea {
            anchors.left: iconBtn.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            enabled: slider.interactive
            preventStealing: true
            onPressed: (e) => {
                slider.dragging = true
                slider.updateFromX(e.x + iconBtn.width + 4)
            }
            onPositionChanged: (e) => {
                if (slider.dragging)
                    slider.updateFromX(e.x + iconBtn.width + 4)
            }
            onReleased: {
                if (!slider.dragging)
                    return
                throttle.stop()
                slider.pendingEmit = -1
                slider.dragging = false
                slider.committed(slider.liveValue)
            }
            onCanceled: {
                throttle.stop()
                slider.pendingEmit = -1
                slider.dragging = false
            }
        }
    }
}
