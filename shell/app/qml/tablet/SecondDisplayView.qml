// Полноэкранный приёмник второго монитора Windows (PopkaLink / PopkaDisplay-Win) в «Приливе»:
//   - Zero-copy аппаратный вывод NV12 (DisplayVideoPlane -> nv12.frag.qsb) на 120 Гц,
//   - Отдельный аппаратный слой курсора (CursorOverlayItem) поверх видео без задержки,
//   - Мультитач -> Windows (тап = ЛКМ, удержание = ПКМ, 1 палец перетаскивание, 2 пальца = скролл),
//   - Заставка с часами при сне ПК (Away), прямое воспроизведение видео (PopkaTV / MovieOpen),
//   - Выдвижная мини-панель управления (выход в PopkaPhone, звук, клавиатура, сброс IDR, HUD задержки).
import QtQuick
import Popka.Ui
import Naomi.DisplayRx

Item {
    id: view
    property bool open: false
    property bool tabletHosted: false
    property bool active: true
    property bool minimized: false
    property bool closing: false
    property bool maximized: true
    property Item area
    property date now: new Date()
    property bool clock24h: true

    signal activated()
    signal closed()
    signal exitRequested()
    signal keyboardRequested()

    function takeFocus() { forceActiveFocus() }
    function close() {
        if (closing) return
        closing = true
        exitRequested()
        Qt.callLater(() => closed())
    }

    visible: tabletHosted ? !minimized : open
    focus: tabletHosted ? (active && !minimized) : open
    onOpenChanged: {
        if (open)
            Qt.callLater(() => view.forceActiveFocus())
        else
            barVisible = false
    }
    onActiveChanged: {
        if (tabletHosted && active && !minimized)
            Qt.callLater(() => view.forceActiveFocus())
    }

    property bool hudVisible: false
    property bool barVisible: false
    Timer { id: barHideTimer; interval: 4500; onTriggered: view.barVisible = false }

    function showBar() {
        barVisible = true
        barHideTimer.restart()
    }

    // Привязываем отдельный слой курсора к сервису naomiDisplayRx
    Component.onCompleted: {
        if (typeof naomiDisplayRx !== "undefined" && naomiDisplayRx)
            naomiDisplayRx.setCursorOverlay(cursorOverlay)
    }

    // Черная подложка экрана + перехватчик кликов (чтобы касания не утекали в приложения под 2-м монитором)
    Rectangle {
        anchors.fill: parent
        color: "#000000"
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {
                if (naomiDisplayRx && naomiDisplayRx.hostSleeping) {
                    naomiDisplayRx.sendKey(true, Qt.Key_Shift, 0, "")
                    naomiDisplayRx.sendKey(false, Qt.Key_Shift, 0, "")
                }
            }
        }
    }

    // Невидимые провайдеры плоскостей NV12 (zero-copy QRhiTexture R8 + RG8)
    DisplayVideoPlane {
        id: yPlane
        decoder: naomiDisplayRx ? naomiDisplayRx.decoder : null
        plane: 0
        width: 1; height: 1; opacity: 0
    }
    DisplayVideoPlane {
        id: uvPlane
        decoder: naomiDisplayRx ? naomiDisplayRx.decoder : null
        plane: 1
        width: 1; height: 1; opacity: 0
    }

    // Расчёт вписанного прямоугольника видео (aspect-fit 1:1 без искажения)
    readonly property int srcW: naomiDisplayRx && naomiDisplayRx.videoWidth > 0 ? naomiDisplayRx.videoWidth : 1920
    readonly property int srcH: naomiDisplayRx && naomiDisplayRx.videoHeight > 0 ? naomiDisplayRx.videoHeight : 1200
    readonly property real fitScale: Math.min(width / Math.max(1, srcW), height / Math.max(1, srcH))
    readonly property real videoW: Math.round(srcW * fitScale)
    readonly property real videoH: Math.round(srcH * fitScale)
    readonly property real videoX: Math.round((width - videoW) / 2)
    readonly property real videoY: Math.round((height - videoH) / 2)

    // Видеоповерхность Windows / PopkaTV
    Item {
        id: videoBox
        x: view.videoX
        y: view.videoY
        width: view.videoW
        height: view.videoH
        visible: naomiDisplayRx && naomiDisplayRx.decoder && naomiDisplayRx.decoder.hasFrame && !naomiDisplayRx.hostSleeping

        ShaderEffect {
            anchors.fill: parent
            property variant luma: yPlane
            property variant chroma: uvPlane
            property matrix4x4 colorMatrix: naomiDisplayRx && naomiDisplayRx.decoder
                                            ? naomiDisplayRx.decoder.colorMatrix : Qt.matrix4x4()
            fragmentShader: Qt.resolvedUrl("../desktop/preview/shaders/nv12.frag.qsb")
        }

        // Отдельный аппаратный слой курсора (обновляется до 1000 Гц мимо декодера!)
        CursorOverlay {
            id: cursorOverlay
            anchors.fill: parent
            z: 5
            cursorScale: view.fitScale
            visible: !naomiDisplayRx || !naomiDisplayRx.movieActive
        }

        // Мультитач -> Windows (1 палец: тап/драг/ПКМ по удержанию; 2 пальца: скролл; 3 пальца: панель)
        MultiPointTouchArea {
            id: touchArea
            anchors.fill: parent
            z: 2
            maximumTouchPoints: 3
            property var activePts: ({})
            property int primaryId: -1
            property bool lmbDown: false
            property real lastScrollY: 0
            property real lastScrollX: 0
            property bool twoFingerScroll: false
            property bool threeFingerActive: false
            property bool pendingTap: false
            property real downX: 0
            property real downY: 0
            property bool longPressed: false

            function activeIds() { return Object.keys(activePts) }

            Timer {
                id: rmbTimer
                interval: 480
                onTriggered: {
                    if (!touchArea.twoFingerScroll && !touchArea.threeFingerActive
                        && (touchArea.pendingTap || touchArea.lmbDown) && naomiDisplayRx) {
                        touchArea.longPressed = true
                        touchArea.pendingTap = false
                        // Если ЛКМ ещё не нажималась (pendingTap), не шлём cancel/LEFTUP -> ноль ложного левого клика!
                        if (touchArea.lmbDown) {
                            touchArea.lmbDown = false
                            naomiDisplayRx.sendTouch(3, 0, touchArea.downX, touchArea.downY, 0, 0)
                        }
                        if (typeof naomiHaptics !== "undefined" && naomiHaptics)
                            naomiHaptics.tap(16)
                        naomiDisplayRx.sendTouch(5, 0, touchArea.downX, touchArea.downY, 0, 0)
                    }
                }
            }

            onPressed: (pts) => {
                if (!naomiDisplayRx) return
                for (let i = 0; i < pts.length; ++i) {
                    const p = pts[i]
                    activePts[String(p.pointId)] = { x: p.x, y: p.y }
                }
                const ids = activeIds()
                if (ids.length >= 3) {
                    rmbTimer.stop()
                    pendingTap = false
                    if (lmbDown) {
                        lmbDown = false
                        naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0)
                    }
                    twoFingerScroll = false
                    threeFingerActive = true
                    view.showBar()
                    return
                }
                if (ids.length === 2) {
                    rmbTimer.stop()
                    pendingTap = false
                    if (lmbDown) {
                        lmbDown = false
                        naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0)
                    }
                    if (!threeFingerActive) {
                        twoFingerScroll = true
                        const a = activePts[ids[0]], b = activePts[ids[1]]
                        lastScrollX = (a.x + b.x) * 0.5
                        lastScrollY = (a.y + b.y) * 0.5
                    }
                    return
                }
                if (ids.length === 1 && !twoFingerScroll && !threeFingerActive) {
                    const p0 = activePts[ids[0]]
                    primaryId = Number(ids[0])
                    longPressed = false
                    const nx = Math.max(0, Math.min(1, p0.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, p0.y / Math.max(1, height)))
                    downX = nx; downY = ny
                    // Откладываем LEFTDOWN до сдвига >10 dp (drag) или отпускания (tap),
                    // чтобы 2-пальцевый скролл, 3-пальцевое меню и ПКМ не вызывали ложный левый клик!
                    pendingTap = true
                    lmbDown = false
                    rmbTimer.restart()
                    naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                }
            }

            onUpdated: (pts) => {
                if (!naomiDisplayRx) return
                for (let i = 0; i < pts.length; ++i) {
                    const p = pts[i]
                    activePts[String(p.pointId)] = { x: p.x, y: p.y }
                }
                const ids = activeIds()
                if (threeFingerActive || ids.length >= 3) {
                    return
                }
                if (ids.length === 2) {
                    rmbTimer.stop()
                    pendingTap = false
                    if (lmbDown) {
                        lmbDown = false
                        naomiDisplayRx.sendTouch(3, 0, downX, downY, 0, 0)
                    }
                    const a = activePts[ids[0]], b = activePts[ids[1]]
                    const cx = (a.x + b.x) * 0.5
                    const cy = (a.y + b.y) * 0.5
                    if (!twoFingerScroll) {
                        twoFingerScroll = true
                        lastScrollX = cx; lastScrollY = cy
                        return
                    }
                    const dx = (cx - lastScrollX) / Math.max(1, width)
                    const dy = (cy - lastScrollY) / Math.max(1, height)
                    lastScrollX = cx; lastScrollY = cy
                    const nx = Math.max(0, Math.min(1, cx / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, cy / Math.max(1, height)))
                    naomiDisplayRx.sendTouch(4, 0, nx, ny, dx, dy)
                    return
                }
                if (!twoFingerScroll && (pendingTap || lmbDown) && ids.length === 1) {
                    const p0 = activePts[ids[0]]
                    const nx = Math.max(0, Math.min(1, p0.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, p0.y / Math.max(1, height)))
                    const dist = Math.hypot((nx - downX) * width, (ny - downY) * height)
                    if (pendingTap && dist > 10) {
                        rmbTimer.stop()
                        pendingTap = false
                        lmbDown = true
                        naomiDisplayRx.sendTouch(0, 0, downX, downY, 0, 0)
                        naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                    } else if (lmbDown) {
                        naomiDisplayRx.sendTouch(1, 0, nx, ny, 0, 0)
                    }
                }
            }

            onReleased: (pts) => {
                rmbTimer.stop()
                let lastPos = null
                for (let i = 0; i < pts.length; ++i) {
                    const p = pts[i]
                    lastPos = { x: p.x, y: p.y }
                    delete activePts[String(p.pointId)]
                }
                const remaining = activeIds().length
                if (!naomiDisplayRx) {
                    if (remaining === 0) {
                        twoFingerScroll = false
                        threeFingerActive = false
                        pendingTap = false
                        lmbDown = false
                        longPressed = false
                        primaryId = -1
                    }
                    return
                }
                if (twoFingerScroll || threeFingerActive) {
                    if (remaining === 0) {
                        twoFingerScroll = false
                        threeFingerActive = false
                        pendingTap = false
                        primaryId = -1
                    }
                    return
                }
                if (pendingTap && !longPressed && remaining === 0 && lastPos) {
                    pendingTap = false
                    const nx = Math.max(0, Math.min(1, lastPos.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, lastPos.y / Math.max(1, height)))
                    naomiDisplayRx.sendTouch(0, 0, nx, ny, 0, 0)
                    naomiDisplayRx.sendTouch(2, 0, nx, ny, 0, 0)
                } else if (lmbDown && !longPressed && remaining === 0 && lastPos) {
                    lmbDown = false
                    const nx = Math.max(0, Math.min(1, lastPos.x / Math.max(1, width)))
                    const ny = Math.max(0, Math.min(1, lastPos.y / Math.max(1, height)))
                    naomiDisplayRx.sendTouch(2, 0, nx, ny, 0, 0)
                }
                if (remaining === 0) {
                    pendingTap = false
                    lmbDown = false
                    longPressed = false
                    primaryId = -1
                }
            }

            onCanceled: {
                rmbTimer.stop()
                activePts = ({})
                twoFingerScroll = false
                threeFingerActive = false
                pendingTap = false
                longPressed = false
                primaryId = -1
                if (lmbDown && naomiDisplayRx)
                    naomiDisplayRx.sendTouch(3, 0, 0, 0, 0, 0)
                lmbDown = false
            }
        }
    }

    // ---------- Экран ожидания / сна ПК (часы в стиле Прилив) ----------
    Item {
        anchors.fill: parent
        visible: !videoBox.visible

        Rectangle {
            anchors.fill: parent
            gradient: Gradient {
                GradientStop { position: 0.0; color: ThemePriliv.bgNight }
                GradientStop { position: 0.65; color: ThemePriliv.bgDeep }
                GradientStop { position: 1.0; color: ThemePriliv.bgNight }
            }
        }

        Column {
            anchors.centerIn: parent
            spacing: 16

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: Qt.formatTime(view.now, view.clock24h ? "HH:mm" : "h:mm ap")
                font.family: ThemePriliv.fontDisplay
                font.pixelSize: 96
                font.weight: Font.Light
                color: ThemePriliv.textPrimary
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: naomiDisplayRx && naomiDisplayRx.hostSleeping
                      ? "ПК спит · коснитесь экрана или нажмите клавишу"
                      : (naomiDisplayRx ? naomiDisplayRx.statusText : "Ожидание подключения PopkaLink…")
                font.family: ThemePriliv.fontBody
                font.pixelSize: 16
                color: ThemePriliv.textSecondary
            }

            // Карточка подтверждения 6-значного кода пейринга (если пришёл запрос Wi-Fi)
            PrilivSurface {
                visible: naomiDisplayRx && naomiDisplayRx.pairingCode !== ""
                anchors.horizontalCenter: parent.horizontalCenter
                width: 420
                height: 150
                radius: 22
                fillColor: ThemePriliv.glassPanel
                borderColor: ThemePriliv.accent
                elevated: true

                Column {
                    anchors.centerIn: parent
                    spacing: 10
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: "Запрос сопряжения · " + (naomiDisplayRx ? naomiDisplayRx.pairingPeerName : "")
                        font.family: ThemePriliv.fontBody; font.pixelSize: 14
                        color: ThemePriliv.textSecondary
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: naomiDisplayRx ? naomiDisplayRx.pairingCode : ""
                        font.family: ThemePriliv.fontMono; font.pixelSize: 32; font.weight: Font.Bold
                        color: ThemePriliv.accent
                    }
                    Row {
                        anchors.horizontalCenter: parent.horizontalCenter
                        spacing: 12
                        Rectangle {
                            width: 144; height: 44; radius: 14
                            scale: pairOkArea.pressed ? 0.96 : 1.0
                            color: pairOkArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.accent
                            Text {
                                anchors.centerIn: parent; text: "Подтвердить"
                                font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Bold
                                color: ThemePriliv.accentText
                            }
                            MouseArea { id: pairOkArea; anchors.fill: parent; onClicked: naomiDisplayRx.confirmPairing(true) }
                        }
                        Rectangle {
                            width: 124; height: 44; radius: 14
                            scale: pairNoArea.pressed ? 0.96 : 1.0
                            color: pairNoArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.statusDangerSoft
                            border.width: 1; border.color: ThemePriliv.statusDanger
                            Text {
                                anchors.centerIn: parent; text: "Отклонить"
                                font.family: ThemePriliv.fontBody; font.pixelSize: 14; font.weight: Font.Bold
                                color: ThemePriliv.statusDanger
                            }
                            MouseArea { id: pairNoArea; anchors.fill: parent; onClicked: naomiDisplayRx.confirmPairing(false) }
                        }
                    }
                }
            }

            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 220; height: 48; radius: 16
                color: exitIdleArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimColor
                Text {
                    anchors.centerIn: parent
                    text: "Вернуться в PopkaPhone"
                    font.family: ThemePriliv.fontBody; font.pixelSize: 15; font.weight: Font.DemiBold
                    color: ThemePriliv.textPrimary
                }
                MouseArea {
                    id: exitIdleArea
                    anchors.fill: parent
                    onClicked: view.exitRequested()
                }
            }
        }
    }

    // ---------- Верхняя зона касания для вызова плавающей панели управления ----------
    MouseArea {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        width: 240
        height: 24
        z: 20
        onClicked: view.showBar()
    }

    // Тонкая метка вызова панели сверху
    Rectangle {
        visible: !view.barVisible && videoBox.visible
        anchors.top: parent.top; anchors.topMargin: 6
        anchors.horizontalCenter: parent.horizontalCenter
        width: 64; height: 4; radius: 2
        color: ThemePriliv.withAlpha(ThemePriliv.textPrimary, 0.35)
        z: 19
    }

    // Плавающая мини-панель управления 2-м монитором
    PrilivSurface {
        id: topBar
        visible: view.barVisible
        z: 30
        anchors.top: parent.top; anchors.topMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: barRow.implicitWidth + 28
        height: 62
        radius: 20
        fillColor: ThemePriliv.glassPanel
        borderColor: ThemePriliv.rimColor
        elevated: true

        Row {
            id: barRow
            anchors.centerIn: parent
            spacing: 10

            // Выход обратно в PopkaPhone OS
            Rectangle {
                height: 44; width: 148; radius: 14
                scale: tbExitArea.pressed ? 0.96 : 1.0
                color: tbExitArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.accent
                Row {
                    anchors.centerIn: parent; spacing: 6
                    Text { text: "tablet"; font.family: ThemePriliv.fontIcons; font.pixelSize: 18; color: ThemePriliv.accentText; anchors.verticalCenter: parent.verticalCenter }
                    Text { text: "В PopkaPhone"; font.family: ThemePriliv.fontBody; font.pixelSize: 13; font.weight: Font.Bold; color: ThemePriliv.accentText; anchors.verticalCenter: parent.verticalCenter }
                }
                MouseArea { id: tbExitArea; anchors.fill: parent; onClicked: { view.barVisible = false; view.exitRequested() } }
            }

            // Экранная клавиатура
            Rectangle {
                height: 44; width: 46; radius: 14
                scale: tbKbdArea.pressed ? 0.95 : 1.0
                color: tbKbdArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimSoft
                Text { anchors.centerIn: parent; text: "keyboard"; font.family: ThemePriliv.fontIcons; font.pixelSize: 20; color: ThemePriliv.textPrimary }
                MouseArea { id: tbKbdArea; anchors.fill: parent; onClicked: { barHideTimer.restart(); view.keyboardRequested() } }
            }

            // Звук с Windows
            Rectangle {
                height: 44; width: 46; radius: 14
                scale: tbAudioArea.pressed ? 0.95 : 1.0
                color: tbAudioArea.pressed ? ThemePriliv.surfacePressed
                     : (naomiDisplayRx && naomiDisplayRx.audioEnabled ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised)
                border.width: 1; border.color: naomiDisplayRx && naomiDisplayRx.audioEnabled ? ThemePriliv.accent : ThemePriliv.rimSoft
                Text {
                    anchors.centerIn: parent
                    text: naomiDisplayRx && naomiDisplayRx.audioEnabled ? "volume_up" : "volume_off"
                    font.family: ThemePriliv.fontIcons; font.pixelSize: 20
                    color: naomiDisplayRx && naomiDisplayRx.audioEnabled ? ThemePriliv.accent : ThemePriliv.textSecondary
                }
                MouseArea { id: tbAudioArea; anchors.fill: parent; onClicked: { barHideTimer.restart(); if (naomiDisplayRx) naomiDisplayRx.audioEnabled = !naomiDisplayRx.audioEnabled } }
            }

            // Запросить ключевой кадр (IDR)
            Rectangle {
                height: 44; width: 46; radius: 14
                scale: tbIdrArea.pressed ? 0.95 : 1.0
                color: tbIdrArea.pressed ? ThemePriliv.surfacePressed : ThemePriliv.surfaceRaised
                border.width: 1; border.color: ThemePriliv.rimSoft
                Text { anchors.centerIn: parent; text: "refresh"; font.family: ThemePriliv.fontIcons; font.pixelSize: 20; color: ThemePriliv.focus }
                MouseArea { id: tbIdrArea; anchors.fill: parent; onClicked: { barHideTimer.restart(); if (naomiDisplayRx) naomiDisplayRx.requestKeyFrame() } }
            }

            // HUD статистики
            Rectangle {
                height: 44; width: 46; radius: 14
                scale: tbHudArea.pressed ? 0.95 : 1.0
                color: tbHudArea.pressed ? ThemePriliv.surfacePressed
                     : (view.hudVisible ? ThemePriliv.accentSoft : ThemePriliv.surfaceRaised)
                border.width: 1; border.color: view.hudVisible ? ThemePriliv.accent : ThemePriliv.rimSoft
                Text { anchors.centerIn: parent; text: "monitoring"; font.family: ThemePriliv.fontIcons; font.pixelSize: 20; color: view.hudVisible ? ThemePriliv.accent : ThemePriliv.textSecondary }
                MouseArea { id: tbHudArea; anchors.fill: parent; onClicked: { barHideTimer.restart(); view.hudVisible = !view.hudVisible } }
            }
        }
    }

    // Компактный HUD телеметрии потока (в углу)
    Rectangle {
        visible: view.hudVisible && naomiDisplayRx
        z: 25
        anchors.left: parent.left; anchors.top: parent.top
        anchors.margins: 14
        width: hudLbl.implicitWidth + 24
        height: 32
        radius: 10
        color: ThemePriliv.withAlpha(ThemePriliv.bgNight, 0.78)
        border.width: 1; border.color: ThemePriliv.rimSoft
        Text {
            id: hudLbl
            anchors.centerIn: parent
            text: naomiDisplayRx
                  ? (naomiDisplayRx.transportLabel + " · " + naomiDisplayRx.codecName + " "
                     + naomiDisplayRx.videoWidth + "×" + naomiDisplayRx.videoHeight
                     + " · " + Math.round(naomiDisplayRx.fps) + " fps · "
                     + naomiDisplayRx.rttMs.toFixed(1) + " ms · потери " + naomiDisplayRx.lossPercent.toFixed(1) + "%")
                  : ""
            font.family: ThemePriliv.fontMono; font.pixelSize: 12
            color: ThemePriliv.statusActive
        }
    }

    // Клавиатурный ввод -> Windows
    Keys.onPressed: (e) => {
        if (naomiDisplayRx && (view.open || (view.tabletHosted && view.active && !view.minimized))) {
            naomiDisplayRx.sendKey(true, e.key, e.modifiers, e.text)
            e.accepted = true
        }
    }
    Keys.onReleased: (e) => {
        if (naomiDisplayRx && (view.open || (view.tabletHosted && view.active && !view.minimized))) {
            naomiDisplayRx.sendKey(false, e.key, e.modifiers, "")
            e.accepted = true
        }
    }
}
