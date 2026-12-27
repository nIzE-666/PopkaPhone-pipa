// Solaris Monolith DiagnosticHud (shell_v2/overlays z:60):
// Read-only SRE telemetry overlay enabled via naomiSolaris.diagnosticHud (or NAOMI_HUD=1).
// Displays display FPS/p95/drops/VRR, CPU phase timings (guiPolishSyncMs/renderThreadMs/framesInIdle),
// gesture state, Wayland configure counter, and activeAnimations.
import QtQuick
import Popka.Design

Rectangle {
    id: hud
    property int activeAnimations: 0

    visible: typeof naomiSolaris !== "undefined" && naomiSolaris !== null && naomiSolaris.diagnosticHud
    width: hudCol.implicitWidth + 20
    height: hudCol.implicitHeight + 16
    radius: Tokens.rXs
    color: Tokens.withAlpha(Tokens.surface1, 0.90)
    border.width: 1
    border.color: Tokens.accentBorder

    readonly property double fpsVal: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.fps : 0
    readonly property double p95Val: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.p95Ms : 0
    readonly property int dropsVal: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? naomiDisplay.drops : 0
    readonly property int hzVal: (typeof naomiDisplay !== "undefined" && naomiDisplay) ? Math.round(naomiDisplay.refreshHz) : 0
    readonly property double syncMs: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.guiPolishSyncMs : 0
    readonly property double renderMs: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.renderThreadMs : 0
    readonly property int idleFrames: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.framesInIdle : 0
    readonly property string gestureState: (typeof naomiGesture !== "undefined" && naomiGesture) ? naomiGesture.stateName : "idle"
    readonly property int cfgCount: (typeof naomiWM !== "undefined" && naomiWM) ? naomiWM.waylandConfigureCount : 0

    Column {
        id: hudCol
        anchors.centerIn: parent
        spacing: 2

        Text {
            text: "SOLARIS HUD · " + hud.hzVal + "Hz · " + hud.fpsVal.toFixed(1) + " fps · p95 " + hud.p95Val.toFixed(2) + "ms · drops " + hud.dropsVal
            font.family: Tokens.fontMono
            font.pixelSize: 11
            font.weight: Font.Bold
            color: hud.dropsVal > 0 ? Tokens.warn : Tokens.ok
        }

        Text {
            text: "sync " + hud.syncMs.toFixed(2) + "ms · render " + hud.renderMs.toFixed(2)
                  + "ms · idle5s " + hud.idleFrames + " · anim " + hud.activeAnimations
                  + " · cfg " + hud.cfgCount + " · g:" + hud.gestureState
            font.family: Tokens.fontMono
            font.pixelSize: 10
            color: Tokens.textSecondary
        }
    }
}
