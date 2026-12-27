// Solaris Monolith LockScreen (shell_v2/overlays z:60):
// Optional toggleable lock screen controlled by naomiSolaris.lockScreenEnabled (default false).
// Activates on display wake (displayOn: false -> true) when lockScreenEnabled is true.
// Sets naomiGesture.lockScreenActive = visible so all edge/corner/3-finger gestures are disabled while locked.
// Displays clock, live MPRIS player, privacy-redacted notification headers (body is strictly hidden),
// and swipe-up unlock (>= 120 dp or vy < -450 dp/s). Zero idle animations; zero QtQuick.Controls.
import QtQuick
import Popka.Design

Item {
    id: lock
    objectName: "solarisLockScreen"

    property bool locked: false
    property date now: new Date()
    property bool portrait: width < height

    readonly property bool lockEnabled: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                        ? naomiSolaris.lockScreenEnabled : false
    readonly property bool clock24h: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                     ? naomiSolaris.clock24h : true
    readonly property bool active: locked && lockEnabled
    readonly property bool hasMedia: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge !== null)
                                     && naomiTabletBridge.hasMedia
    readonly property var notifications: (typeof naomiTabletBridge !== "undefined" && naomiTabletBridge !== null)
                                         ? (naomiTabletBridge.notifications || []) : []
    readonly property bool phoneOk: typeof naomiPhone !== "undefined" && naomiPhone !== null && naomiPhone.available

    signal unlocked()
    signal lockedNow()

    visible: active
    focus: active

    // Track displayOn transitions so wake (false -> true) activates lock screen when enabled.
    property bool _wasDisplayOn: (typeof naomiPower !== "undefined" && naomiPower !== null) ? naomiPower.displayOn : true
    property real dragOffsetY: 0
    property bool dragging: false
    property real _pressY: 0
    property double _pressTimeMs: 0

    readonly property int unlockDistanceDp: 120
    readonly property real unlockVelocityThreshold: -450.0
    readonly property real unlockProgress: Math.max(0.0, Math.min(1.0, -dragOffsetY / 220.0))
    readonly property bool animating: snapBackAnim.running

    function lockScreen() {
        if (!lockEnabled)
            return
        snapBackAnim.stop()
        dragging = false
        dragOffsetY = 0
        if (!locked) {
            locked = true
            lockedNow()
        }
    }

    function unlockScreen() {
        snapBackAnim.stop()
        dragging = false
        dragOffsetY = 0
        if (locked) {
            locked = false
            unlocked()
        }
    }

    // Evaluates swipe-up unlock threshold (distance >= 120 dp or upward velocity < -450 dp/s).
    function evaluateSwipeUnlock(distanceUpDp, velocityDpPerSec) {
        if (distanceUpDp >= unlockDistanceDp || velocityDpPerSec < unlockVelocityThreshold) {
            if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                naomiHaptics.tap(14)
            unlockScreen()
            return true
        }
        snapBackAnim.restart()
        return false
    }

    onLockEnabledChanged: {
        if (!lockEnabled && locked) {
            snapBackAnim.stop()
            dragging = false
            dragOffsetY = 0
            locked = false
        }
    }

    // Authoritative binding: disable all edge/corner/3-finger gestures whenever LockScreen is visible.
    Binding {
        target: typeof naomiGesture !== "undefined" ? naomiGesture : null
        property: "lockScreenActive"
        when: typeof naomiGesture !== "undefined" && naomiGesture !== null
        value: lock.visible
    }

    Connections {
        target: typeof naomiPower !== "undefined" ? naomiPower : null
        function onDisplayOnChanged() {
            const on = !!naomiPower.displayOn
            if (on && !lock._wasDisplayOn && lock.lockEnabled)
                lock.lockScreen()
            lock._wasDisplayOn = on
        }
    }

    NumberAnimation {
        id: snapBackAnim
        target: lock
        property: "dragOffsetY"
        to: 0
        duration: Tokens.reducedMotion ? 0 : 180
        easing.type: Easing.OutCubic
    }

    // Opaque bipolar monolith backdrop (prevents seeing underlying stage/windows while locked)
    Rectangle {
        anchors.fill: parent
        color: Tokens.bg
        opacity: Math.max(0.25, 1.0 - lock.unlockProgress * 0.72)
    }

    // Full-screen swipe-up unlock interaction area (behind interactive MPRIS controls)
    MouseArea {
        id: swipeArea
        objectName: "lockSwipeArea"
        anchors.fill: parent
        enabled: lock.active
        preventStealing: true
        onPressed: (m) => {
            snapBackAnim.stop()
            lock.dragging = true
            lock._pressY = m.y
            lock._pressTimeMs = Date.now()
            lock.dragOffsetY = 0
        }
        onPositionChanged: (m) => {
            if (!lock.dragging)
                return
            const dy = m.y - lock._pressY
            lock.dragOffsetY = Math.min(0, dy)
        }
        onReleased: (m) => {
            if (!lock.dragging)
                return
            lock.dragging = false
            const dy = m.y - lock._pressY
            const dtSec = Math.max(0.016, (Date.now() - lock._pressTimeMs) / 1000.0)
            const vy = dy / dtSec
            lock.evaluateSwipeUnlock(-dy, vy)
        }
        onCanceled: {
            lock.dragging = false
            snapBackAnim.restart()
        }
    }

    // Top status strip (lock badge + Wi-Fi + battery)
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: 16
        anchors.rightMargin: 24
        spacing: 12
        opacity: 1.0 - lock.unlockProgress

        Text {
            visible: lock.phoneOk && naomiPhone.wifi && naomiPhone.wifi.enabled
            text: (lock.phoneOk && naomiPhone.wifi && naomiPhone.wifi.state === "connected") ? "wifi" : "wifi_off"
            font.family: Tokens.fontIcons
            font.pixelSize: 16
            color: Tokens.textSecondary
            anchors.verticalCenter: parent.verticalCenter
        }

        Row {
            visible: lock.phoneOk && naomiPhone.battery !== null
            spacing: 4
            anchors.verticalCenter: parent.verticalCenter
            Text {
                text: (lock.phoneOk && naomiPhone.battery && naomiPhone.battery.charging)
                      ? "battery_charging_full" : "battery_full"
                font.family: Tokens.fontIcons
                font.pixelSize: 16
                color: (lock.phoneOk && naomiPhone.battery && naomiPhone.battery.charging)
                       ? Tokens.ok : Tokens.textSecondary
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                text: (lock.phoneOk && naomiPhone.battery) ? (naomiPhone.battery.percent + "%") : ""
                font.family: Tokens.fontMono
                font.pixelSize: 12
                font.weight: Font.DemiBold
                color: Tokens.textPrimary
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    // Center content column (translates up smoothly during swipe-up unlock)
    Column {
        id: centerCol
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.round((lock.portrait ? lock.height * 0.14 : lock.height * 0.12) + lock.dragOffsetY * 0.65)
        width: Math.min(520, lock.width - 48)
        spacing: 20
        opacity: Math.max(0.0, 1.0 - lock.unlockProgress * 0.9)

        // Lock badge + Clock + Date
        Column {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 6

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 36
                height: 36
                radius: 18
                color: Tokens.surface2
                border.width: 1
                border.color: Tokens.rim
                Text {
                    anchors.centerIn: parent
                    text: "lock"
                    font.family: Tokens.fontIcons
                    font.pixelSize: 18
                    color: Tokens.accent
                }
            }

            Text {
                objectName: "lockClockText"
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatTime(lock.now, lock.clock24h ? "HH:mm" : "h:mm ap")
                font.family: Tokens.fontDisplay
                font.pixelSize: lock.portrait ? 84 : 96
                font.weight: Font.ExtraLight
                font.letterSpacing: -3
                color: Tokens.textPrimary
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatDate(lock.now, "dddd, d MMMM")
                font.family: Tokens.fontBody
                font.pixelSize: 16
                font.weight: Font.Medium
                color: Tokens.textSecondary
            }
        }

        // Live MPRIS Player Card (interactive controls sit above swipeArea)
        Item {
            id: mediaWrapper
            visible: lock.hasMedia
            width: parent.width
            height: 86

            MonolithSurface {
                anchors.fill: parent
                fillColor: Tokens.surface1
                rimColor: Tokens.rim
                rimHighlightColor: Tokens.rimHighlight
                cornerRadius: Tokens.rMd
                hairlineWidth: Tokens.hairline
            }

            MouseArea { anchors.fill: parent }

            Row {
                anchors.fill: parent
                anchors.margins: 14
                spacing: 12

                Rectangle {
                    width: 56
                    height: 56
                    radius: Tokens.rSm
                    anchors.verticalCenter: parent.verticalCenter
                    color: Tokens.surface2
                    border.width: 1
                    border.color: Tokens.rimSoft
                    clip: true

                    Image {
                        id: artImg
                        anchors.fill: parent
                        visible: (naomiTabletBridge ? naomiTabletBridge.mediaArtUrl : "") !== ""
                                 && status === Image.Ready
                        source: naomiTabletBridge ? naomiTabletBridge.mediaArtUrl : ""
                        fillMode: Image.PreserveAspectCrop
                        sourceSize: Qt.size(112, 112)
                        asynchronous: true
                    }
                    Text {
                        visible: !artImg.visible
                        anchors.centerIn: parent
                        text: "music_note"
                        font.family: Tokens.fontIcons
                        font.pixelSize: 24
                        color: Tokens.accent
                    }
                }

                Column {
                    width: Math.max(80, parent.width - 210)
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2

                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: naomiTabletBridge ? (naomiTabletBridge.mediaTitle || "Медиаплеер") : ""
                        font.family: Tokens.fontBody
                        font.pixelSize: 15
                        font.weight: Font.Bold
                        color: Tokens.textPrimary
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: naomiTabletBridge ? (naomiTabletBridge.mediaArtist || naomiTabletBridge.mediaPlayerName || "MPRIS") : ""
                        font.family: Tokens.fontBody
                        font.pixelSize: 12
                        color: Tokens.textSecondary
                    }
                }

                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 6

                    Rectangle {
                        width: 40; height: 40; radius: Tokens.rSm
                        color: prevTap.pressed ? Tokens.surface3 : Tokens.surface2
                        border.width: 1; border.color: Tokens.rim
                        Text { anchors.centerIn: parent; text: "skip_previous"; font.family: Tokens.fontIcons; font.pixelSize: 20; color: Tokens.textPrimary }
                        TapHandler { id: prevTap; onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaPrevious() }
                    }
                    Rectangle {
                        width: 44; height: 44; radius: Tokens.rSm
                        color: Tokens.accent
                        Text {
                            anchors.centerIn: parent
                            text: (naomiTabletBridge && naomiTabletBridge.mediaPlaying) ? "pause" : "play_arrow"
                            font.family: Tokens.fontIcons; font.pixelSize: 22; color: Tokens.accentText
                        }
                        TapHandler { onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaPlayPause() }
                    }
                    Rectangle {
                        width: 40; height: 40; radius: Tokens.rSm
                        color: nextTap.pressed ? Tokens.surface3 : Tokens.surface2
                        border.width: 1; border.color: Tokens.rim
                        Text { anchors.centerIn: parent; text: "skip_next"; font.family: Tokens.fontIcons; font.pixelSize: 20; color: Tokens.textPrimary }
                        TapHandler { id: nextTap; onTapped: if (naomiTabletBridge) naomiTabletBridge.mediaNext() }
                    }
                }
            }
        }

        // Privacy-redacted notifications (shows app + title + time ONLY; body is strictly hidden!)
        Column {
            id: notifCol
            objectName: "lockNotificationsColumn"
            visible: lock.notifications.length > 0
            width: parent.width
            spacing: 8

            Repeater {
                model: lock.notifications.slice(0, 4)
                delegate: Rectangle {
                    required property var modelData
                    objectName: "lockNotifCard"
                    width: notifCol.width
                    height: 60
                    radius: Tokens.rSm
                    color: Tokens.surface1
                    border.width: 1
                    border.color: (modelData && modelData.urgency >= 2) ? Tokens.accentBorder : Tokens.rim

                    Row {
                        anchors.fill: parent
                        anchors.leftMargin: 14
                        anchors.rightMargin: 14
                        spacing: 12

                        Rectangle {
                            width: 34
                            height: 34
                            radius: Tokens.rXs
                            anchors.verticalCenter: parent.verticalCenter
                            color: Tokens.surface2
                            border.width: 1
                            border.color: Tokens.rimSoft
                            Text {
                                anchors.centerIn: parent
                                text: "notifications"
                                font.family: Tokens.fontIcons
                                font.pixelSize: 18
                                color: Tokens.accent
                            }
                        }

                        Column {
                            width: Math.max(80, parent.width - 110)
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 2

                            Text {
                                objectName: "lockNotifTitle"
                                width: parent.width
                                elide: Text.ElideRight
                                text: (modelData ? (modelData.app || "Система") : "Система")
                                      + (modelData && modelData.title ? (" · " + modelData.title) : "")
                                font.family: Tokens.fontBody
                                font.pixelSize: 13
                                font.weight: Font.Bold
                                color: Tokens.textPrimary
                            }
                            Text {
                                objectName: "lockNotifRedacted"
                                width: parent.width
                                elide: Text.ElideRight
                                text: "Содержимое скрыто на экране блокировки"
                                font.family: Tokens.fontBody
                                font.pixelSize: 11
                                color: Tokens.textMuted
                            }
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: (modelData && modelData.timeText) ? modelData.timeText : ""
                            font.family: Tokens.fontMono
                            font.pixelSize: 11
                            color: Tokens.textMuted
                        }
                    }
                }
            }

            Text {
                visible: lock.notifications.length > 4
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Ещё уведомлений: " + (lock.notifications.length - 4)
                font.family: Tokens.fontBody
                font.pixelSize: 12
                color: Tokens.textMuted
            }
        }
    }

    // Bottom swipe-up unlock affordance
    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 28
        spacing: 8
        opacity: Math.max(0.0, 1.0 - lock.unlockProgress * 1.4)

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "keyboard_arrow_up"
            font.family: Tokens.fontIcons
            font.pixelSize: 22
            color: Tokens.textSecondary
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "Смахните вверх, чтобы разблокировать"
            font.family: Tokens.fontBody
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Tokens.textSecondary
        }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 128
            height: 4
            radius: 2
            color: Tokens.textPrimary
            opacity: 0.55
        }
    }
}
