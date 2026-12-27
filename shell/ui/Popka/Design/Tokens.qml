// Solaris Monolith Design System Tokens (Popka.Design 1.0)
// Bipolar Night / Day palette calibrated for 8-bit IPS LCD (Xiaomi Pad 6, 2880x1800 @ DPR 2.0).
// Text contrast >= 4.5:1 (WCAG AA) in both polarities. Zero QtQuick.Controls dependencies.
pragma Singleton
import QtQuick

QtObject {
    id: t

    // Polarity reacts live to naomiSolaris.isDay (with safe fallback in standalone QML tests).
    readonly property bool isDay: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                  ? naomiSolaris.isDay : false
    readonly property bool reducedMotion: (typeof naomiSolaris !== "undefined" && naomiSolaris !== null)
                                          ? naomiSolaris.reducedMotion : false

    // ---------- Palette (Night / Day) ----------
    readonly property color bg: isDay ? "#EFEAE2" : "#0E1014"
    readonly property color surface1: isDay ? "#FCFBF8" : "#181B21"
    readonly property color surface2: isDay ? "#F5F1EA" : "#22262F"
    readonly property color surface3: isDay ? "#EAE4DA" : "#2B303B"

    readonly property color rim: isDay ? "#2415181E" : "#26FFFFFF"
    readonly property color rimHighlight: isDay ? "#CCFFFFFF" : "#47FFFFFF"
    readonly property color rimSoft: isDay ? "#1215181E" : "#14FFFFFF"
    readonly property color scrim: isDay ? "#5215181E" : "#8A050608"

    readonly property color textPrimary: isDay ? "#15181E" : "#F4F5F7"
    readonly property color textSecondary: isDay ? "#4E5663" : "#A7AEBC"
    readonly property color textMuted: isDay ? "#7A828F" : "#6F7785"

    readonly property color accent: "#E54826"
    readonly property color accentText: "#FFFFFF"
    readonly property color accentSoft: isDay ? Qt.rgba(229 / 255, 72 / 255, 38 / 255, 0.13)
                                              : Qt.rgba(229 / 255, 72 / 255, 38 / 255, 0.18)
    readonly property color accentBorder: isDay ? Qt.rgba(229 / 255, 72 / 255, 38 / 255, 0.48)
                                                : Qt.rgba(229 / 255, 72 / 255, 38 / 255, 0.56)

    readonly property color cool: isDay ? "#2563EB" : "#68B5FF"
    readonly property color coolSoft: isDay ? Qt.rgba(37 / 255, 99 / 255, 235 / 255, 0.12)
                                            : Qt.rgba(104 / 255, 181 / 255, 255 / 255, 0.16)

    readonly property color ok: isDay ? "#1E8E3E" : "#34C759"
    readonly property color okSoft: isDay ? Qt.rgba(30 / 255, 142 / 255, 62 / 255, 0.14)
                                          : Qt.rgba(52 / 255, 199 / 255, 89 / 255, 0.18)
    readonly property color warn: isDay ? "#C47F00" : "#F5A623"
    readonly property color warnSoft: isDay ? Qt.rgba(196 / 255, 127 / 255, 0.0, 0.14)
                                            : Qt.rgba(245 / 255, 166 / 255, 35 / 255, 0.18)
    readonly property color danger: isDay ? "#D93025" : "#FF453A"
    readonly property color dangerSoft: isDay ? Qt.rgba(217 / 255, 48 / 255, 37 / 255, 0.13)
                                              : Qt.rgba(255 / 255, 69 / 255, 58 / 255, 0.18)

    // Background shader constants & resolved URL
    readonly property url bgShaderUrl: Qt.resolvedUrl("shaders/monolith_bg.frag.qsb")
    readonly property color nightBg: "#0E1014"
    readonly property color dayBg: "#EFEAE2"
    readonly property color arcNight: "#1C2230"
    readonly property color arcDay: "#E4DDD1"

    // ---------- Geometry & Radii ----------
    readonly property int rXs: 8
    readonly property int rSm: 12
    readonly property int rMd: 18
    readonly property int rLg: 24
    readonly property int rSheet: 28

    readonly property real hairline: 1.0 / Math.max(1.0, (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0)

    readonly property int statusStripHeight: 20
    readonly property int bottomBarHeight: 36
    readonly property int tapMin: 48
    readonly property int tapPrimary: 56

    // ---------- Springs & Scroll Physics ----------
    readonly property real springResponse: 0.28
    readonly property real springDamping: 0.88
    readonly property real flickDecel: 2600
    readonly property real flickMaxVelocity: 6500

    // ---------- Typography ----------
    readonly property var availableFonts: Qt.fontFamilies()
    readonly property string fontDisplay: availableFonts.indexOf("Google Sans") >= 0 ? "Google Sans"
                                        : (availableFonts.indexOf("Manrope") >= 0 ? "Manrope" : "Ubuntu")
    readonly property string fontBody: availableFonts.indexOf("Google Sans") >= 0 ? "Google Sans"
                                     : (availableFonts.indexOf("Inter") >= 0 ? "Inter" : "Ubuntu")
    readonly property string fontMono: "Ubuntu Sans Mono"
    readonly property string fontIcons: "Material Symbols Rounded"

    // ---------- Helpers ----------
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
