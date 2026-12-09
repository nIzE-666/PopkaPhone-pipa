// Дизайн-система Popka.Ui — Концепт №1 «Прилив» (Xiaomi Pad 6, 1440×900 / 900×1440 dp).
// Точные семантические токены, палитра ночного горизонта, матовое стекло с 1 dp кромкой,
// цели касания >= 48 dp (основные 56 dp) и доступный контраст >= 4.5:1.
pragma Singleton
import QtQuick

QtObject {
    id: t

    // ---------- Палитра «Прилив» ----------
    readonly property color bgNight: "#0C1426"
    readonly property color bgDeep: "#131F3D"
    readonly property color horizon: "#31587A"

    readonly property color surfaceBase: "#182642"
    readonly property color surfaceRaised: "#243554"
    readonly property color surfacePressed: "#2D436A"
    readonly property color rimColor: "#536784"
    readonly property color rimSoft: Qt.rgba(83 / 255, 103 / 255, 132 / 255, 0.48)
    readonly property color rimBright: Qt.rgba(156 / 255, 219 / 255, 255 / 255, 0.35)
    readonly property color shadowColor: Qt.rgba(4 / 255, 9 / 255, 20 / 255, 0.45)

    readonly property color accent: "#B7A7FF"
    readonly property color accentText: "#181334"
    readonly property color accentSoft: Qt.rgba(183 / 255, 167 / 255, 255 / 255, 0.20)
    readonly property color accentBorder: Qt.rgba(183 / 255, 167 / 255, 255 / 255, 0.52)
    readonly property color focus: "#9CDBFF"
    readonly property color focusSoft: Qt.rgba(156 / 255, 219 / 255, 255 / 255, 0.18)

    readonly property color textPrimary: "#F3F6FF"
    readonly property color textSecondary: "#AFBDD8"
    readonly property color textMuted: "#8496B8"

    readonly property color statusActive: "#7DE0B7"
    readonly property color statusActiveSoft: Qt.rgba(125 / 255, 224 / 255, 183 / 255, 0.18)
    readonly property color statusWarn: "#FFD28B"
    readonly property color statusWarnSoft: Qt.rgba(255 / 255, 210 / 255, 139 / 255, 0.18)
    readonly property color statusDanger: "#FF9CAB"
    readonly property color statusDangerSoft: Qt.rgba(255 / 255, 156 / 255, 171 / 255, 0.20)

    // Полупрозрачные заливки поверхностей (высокая непрозрачность за текстом — контраст >= 4.5:1)
    readonly property color glassCard: Qt.rgba(24 / 255, 38 / 255, 66 / 255, 0.90)
    readonly property color glassCardHigh: Qt.rgba(36 / 255, 53 / 255, 84 / 255, 0.93)
    readonly property color glassDock: Qt.rgba(24 / 255, 38 / 255, 66 / 255, 0.88)
    readonly property color glassPanel: Qt.rgba(20 / 255, 32 / 255, 58 / 255, 0.94)
    readonly property color scrim: Qt.rgba(7 / 255, 12 / 255, 24 / 255, 0.56)

    // ---------- Типографика (на pipa установлен Google Sans; Manrope/Inter используются при наличии) ----------
    readonly property var availableFonts: Qt.fontFamilies()
    readonly property string fontDisplay: availableFonts.indexOf("Google Sans") >= 0 ? "Google Sans"
                                        : (availableFonts.indexOf("Manrope") >= 0 ? "Manrope" : "Ubuntu")
    readonly property string fontBody: availableFonts.indexOf("Google Sans") >= 0 ? "Google Sans"
                                     : (availableFonts.indexOf("Inter") >= 0 ? "Inter" : "Ubuntu")
    readonly property string fontMono: "Ubuntu Sans Mono"
    readonly property string fontIcons: "Material Symbols Rounded"

    readonly property int clockSize: 104
    readonly property int clockPortraitSize: 84
    readonly property int titleSize: 28
    readonly property int headingSize: 20
    readonly property int bodySize: 16
    readonly property int captionSize: 14
    readonly property int microSize: 12

    // ---------- Сетка и мерки (12 колонок × 90 dp, поля 48 dp, шаг 8 dp) ----------
    readonly property int gridUnit: 8
    readonly property int marginOuter: 48
    readonly property int marginPortrait: 28
    readonly property int gutter: 24
    readonly property int padCard: 24
    readonly property int statusBarHeight: 56
    readonly property int dockHeight: 84
    readonly property int dockBottomMargin: 24
    readonly property int quickPanelWidth: 432
    readonly property int quickPanelPortraitWidth: 520

    readonly property int radiusCard: 24
    readonly property int radiusDock: 32
    readonly property int radiusTile: 20
    readonly property int radiusPill: 16

    readonly property int tapMin: 48
    readonly property int tapPrimary: 56
    readonly property int tapGap: 8

    // ---------- Движение ----------
    property bool reducedMotion: false
    readonly property int motionEnterMs: reducedMotion ? 1 : 220
    readonly property int motionExitMs: reducedMotion ? 1 : 170
    readonly property real springResponse: 0.28
    readonly property real springDamping: 0.92
    readonly property real homeSpringResponse: 0.30
    readonly property real homeSpringDamping: 0.86
    // Плавный инерционный скролл уровня Android 14/15 для всех Flickable / GridView / ListView
    readonly property real flickDecel: 2600
    readonly property real flickMaxVelocity: 6500

    // ---------- Хелперы ----------
    function withAlpha(c, a) {
        return Qt.rgba(c.r, c.g, c.b, a)
    }

    function profileLabel(id) {
        if (id === "eco") return "Эконом"
        if (id === "performance") return "Максимум"
        return "Баланс"
    }

    function wifiSummary(wifi) {
        if (!wifi) return "Нет данных"
        if (!wifi.enabled) return "Выкл"
        if (wifi.state === "connected") return wifi.ssid || "Подключено"
        if (wifi.state === "connecting") return "Подключаем…"
        return "Не подключено"
    }

    function btSummary(bt) {
        if (!bt) return "Нет данных"
        if (!bt.powered) return "Выкл"
        const devs = bt.devices || []
        const conn = devs.filter(d => d.connected)
        if (conn.length === 1) return conn[0].name || "Подключено"
        if (conn.length > 1) return conn.length + " устр."
        return "Вкл"
    }
}
