// Headless QtQuickTest suite for Solaris Monolith Phases 1A + 1B (QT_QPA_PLATFORM=offscreen).
// Covers regressions F0569, F0570, F0582, F0585, F0619, F0622, portrait 900x1440 layout,
// NoteEditorSheet 32768-char cap, HomeCanvas error-boundary, LockScreen privacy/gesture lock/unlock,
// SolarisSettingsSheet 7 sections & toggles, PowerMenuDialog, VolumeOsdV2, ShotSelectV2/OCR,
// parity overlays, and SolarisShell Phase 1B root load & idle invariants.
import QtQuick
import QtTest
import Popka.Design
import Naomi.Ui as Ui
import "../../app/qml/shell_v2"
import "../../app/qml/shell_v2/home"
import "../../app/qml/shell_v2/stage"
import "../../app/qml/shell_v2/overlays"
import "../../app/qml/shell_v2/adapters"

Item {
    id: testRoot
    width: 1440
    height: 900

    Component {
        id: dummyHostComp
        ShellWindowHost {
            windowKind: "wayland"
            _ready: true
            Rectangle {
                anchors.fill: parent
                color: Tokens.surface2
            }
        }
    }

    TestCase {
        name: "SolarisShellPhase1A"
        when: windowShown

        function cleanup() {
            naomiKeyboard.visible = false
            naomiKeyboard.setInsetHeight(0)
            naomiTabletBridge.clearNotifications()
            naomiWM.closeAllTasks()
            naomiSolaris.themePolarity = "dark"
            naomiSolaris.reducedMotion = false
            naomiSolaris.lockScreenEnabled = false
            naomiSolaris.bottomCornerPanels = true
            naomiSolaris.clock24h = true
            naomiSolaris.diagnosticHud = false
            naomiGesture.lockScreenActive = false
            naomiPower.displayOn = true
            naomiAndroid.launchingPackages = []
            naomiRotation.dismissSuggestion()
            naomiSystemTools.resetTestState()
        }

        function collectAllTexts(item, out) {
            if (!item)
                return
            if (typeof item.text === "string" && item.text.length > 0)
                out.push(item.text)
            const kids = item.children || []
            for (let i = 0; i < kids.length; ++i)
                collectAllTexts(kids[i], out)
        }

        // F0570: Notification click delivers full payload & resolved appId BEFORE dismissNotification removes it.
        function test_f0570_notification_payload_delivered_before_dismiss() {
            const nid = naomiTabletBridge.pushNotification("Telegram", "pipa-port", "Build passed", 1, 0, "")
            compare(naomiTabletBridge.notifications.length, 1)

            const panel = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/overlays/LeftContextPanel.qml"),
                                                testRoot, { width: 1440, height: 900, open: true, reveal: 1.0 })
            verify(panel !== null)

            let receivedPayload = null
            let receivedAppId = ""
            let listCountDuringHandler = -1

            panel.notificationActivated.connect(function(payload, appId) {
                receivedPayload = payload
                receivedAppId = appId
                listCountDuringHandler = naomiTabletBridge.notifications.length
            })

            panel.activateNotification(naomiTabletBridge.notifications[0])

            verify(receivedPayload !== null, "Notification payload must be delivered")
            compare(receivedPayload.id, nid)
            compare(receivedPayload.title, "pipa-port")
            compare(receivedPayload.body, "Build passed")
            compare(receivedAppId, "telegram")
            compare(listCountDuringHandler, 1, "Notification must NOT be dismissed before payload delivery (F0570)")
            compare(naomiTabletBridge.notifications.length, 0, "Notification must be dismissed after delivery")
        }

        // F0582: WorkspaceStage slot switching uses anchors.fill with zero dynamic Qt.binding leaks.
        function test_f0582_workspace_stage_slot_switching() {
            const stage = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/stage/WorkspaceStage.qml"),
                                                testRoot, { width: 1440, height: 900 })
            verify(stage !== null)

            const h1 = dummyHostComp.createObject(stage, { taskId: "t1", appId: "web", windowKind: "wayland" })
            const h2 = dummyHostComp.createObject(stage, { taskId: "t2", appId: "telegram", windowKind: "wayland" })
            verify(h1 !== null && h2 !== null)

            naomiWM.registerTask("t1", "web", "Web", "web", "public", "#7DE0B7", -1, 320, 280)
            naomiWM.registerTask("t2", "telegram", "Telegram", "linux", "send", "#7BCBFF", -1, 320, 280)
            stage.hostMap = { "t1": h1, "t2": h2 }
            stage.hostVersion = 1

            for (let i = 0; i < 10; ++i) {
                naomiWM.activateTask("t1")
                naomiWM.assignSplit("t2", "secondary")
                naomiWM.showHome()
                naomiWM.activateTask("t2")
            }

            naomiWM.activateTask("t1")
            naomiWM.assignSplit("t2", "secondary")
            wait(20)

            verify(h1.hosted && h2.hosted)
            compare(h1.slotRole, "split_primary")
            compare(h2.slotRole, "split_secondary")
            verify(h1.width > 200 && h2.width > 200)
            verify(Math.abs(h1.height - h2.height) <= 2)

            h1.destroy()
            h2.destroy()
        }

        // F0585: RecentsOverlay preserves true snapshot aspect ratio in portrait & Split 35/65.
        function test_f0585_recents_aspect_ratio_preserved() {
            const recents = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/overlays/RecentsOverlay.qml"),
                                                  testRoot, {
                                                      width: 900,
                                                      height: 1440,
                                                      portrait: true,
                                                      open: true,
                                                      reveal: 1.0,
                                                      tasks: [
                                                          { id: "t_split35", appId: "telegram", title: "Telegram", kind: "linux",
                                                            icon: "send", accent: "#7BCBFF", slot: "primary", canSplit: true,
                                                            pinned: false, frozen: false, active: true, unresponsive: false }
                                                      ],
                                                      windowThumbnails: { "t_split35": "" },
                                                      windowThumbAspects: { "t_split35": 0.56 }
                                                  })
            verify(recents !== null)
            wait(20)

            const frame = findChild(recents, "recentsPreviewFrame")
            verify(frame !== null, "recentsPreviewFrame must exist")
            const renderedAspect = frame.width / Math.max(1, frame.height)
            verify(Math.abs(renderedAspect - 0.56) < 0.04,
                   "Expected aspect ~0.56 for Split 35/65 portrait snapshot, got " + renderedAspect)
        }

        // F0569: AppSpaceSheet lifts 1:1 above naomiKeyboard.insetHeight.
        function test_f0569_app_space_lifts_above_keyboard() {
            const sheet = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/overlays/AppSpaceSheet.qml"),
                                                testRoot, { width: 1440, height: 900, open: true, reveal: 1.0 })
            verify(sheet !== null)

            const baselineBottom = sheet.sheetBottomY
            naomiKeyboard.visible = true
            naomiKeyboard.setInsetHeight(304)
            wait(20)

            verify(sheet.sheetBottomY <= 900 - 304,
                   "AppSpaceSheet bottom (" + sheet.sheetBottomY + ") must stay above keyboard inset (596)")
            verify(baselineBottom - sheet.sheetBottomY >= 290,
                   "AppSpaceSheet must lift 1:1 with keyboard inset")
        }

        // Portrait 900x1440: HomeCanvas switches to 7x12 grid and WorkspaceStage switches Split to vertical.
        function test_portrait_900x1440_layout() {
            naomiWidgets.orientation = "portrait"
            const canvas = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/home/HomeCanvas.qml"),
                                                 testRoot, { width: 900, height: 1440, portrait: true })
            verify(canvas !== null)
            compare(canvas.gridCols, 7)
            compare(canvas.gridRows, 12)

            const stage = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/stage/WorkspaceStage.qml"),
                                                testRoot, { width: 900, height: 1440, portrait: true })
            verify(stage !== null)
            const h1 = dummyHostComp.createObject(stage, { taskId: "p1", appId: "web", windowKind: "wayland" })
            const h2 = dummyHostComp.createObject(stage, { taskId: "p2", appId: "files", windowKind: "legacy_adapter" })
            naomiWM.registerTask("p1", "web", "Web", "web", "public", "#7DE0B7", -1, 320, 280)
            naomiWM.registerTask("p2", "files", "Files", "builtin", "folder", "#9CDBFF", -1, 320, 280)
            stage.hostMap = { "p1": h1, "p2": h2 }
            stage.hostVersion = 1
            naomiWM.activateTask("p1")
            naomiWM.assignSplit("p2", "secondary")
            wait(20)

            const primarySlot = findChild(stage, "primarySlot")
            const secondarySlot = findChild(stage, "secondarySlot")
            verify(primarySlot !== null && secondarySlot !== null)
            compare(primarySlot.width, 900)
            compare(secondarySlot.width, 900)
            verify(secondarySlot.y > primarySlot.y + primarySlot.height,
                   "Portrait Split View must stack secondarySlot vertically below primarySlot")

            h1.destroy()
            h2.destroy()
            naomiWidgets.orientation = "landscape"
        }

        // NoteEditorSheet: strictly QtQuick Flickable+TextEdit, enforces 32768-char cap & flushes to naomiWidgets.
        function test_note_editor_sheet_32768_cap() {
            const wid = naomiWidgets.addWidget("notes")
            verify(wid !== "")

            const editor = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/home/NoteEditorSheet.qml"),
                                                 testRoot, { width: 1440, height: 900 })
            verify(editor !== null)
            editor.openFor(wid)
            verify(editor.open)

            const big = "x".repeat(35000)
            editor.editorText = big
            compare(editor.editorText.length, 32768)

            editor.closeSheet()
            verify(!editor.open)
            compare(naomiWidgets.noteText(wid).length, 32768)
            naomiWidgets.removeWidget(wid)
        }

        // HomeCanvas error-boundary: broken/unknown widget shows fallback without crashing HomeCanvas.
        function test_home_canvas_error_boundary() {
            const canvas = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/home/HomeCanvas.qml"),
                                                 testRoot, {
                                                     width: 1440,
                                                     height: 900,
                                                     widgetItems: [
                                                         { id: "w_bad", type: "unknown_corrupt_type",
                                                           col: 0, row: 0, colSpan: 3, rowSpan: 2, placed: true, config: ({}) }
                                                     ]
                                                 })
            verify(canvas !== null)
            wait(20)
            const fallback = findChild(canvas, "widgetErrorFallback")
            verify(fallback !== null)
            verify(fallback.visible, "Unknown/broken widget must activate visible error-boundary fallback")

            // Clicking bottom-right "+" FAB must enter editMode and keep it open (no ancestor handler dismissal)
            const fab = findChild(canvas, "homeAddWidgetFab")
            verify(fab !== null && fab.visible)
            compare(canvas.editMode, false)
            mouseClick(fab)
            wait(15)
            compare(canvas.editMode, true, "Tapping + FAB must keep HomeCanvas editMode open")
        }

        // F0619 & F0622: Keyboard solaris-light palette + KeyboardPanel close clears dragging & shown.
        function test_f0619_and_f0622_keyboard_and_panel() {
            naomiKeyboard.visible = true
            const panel = createTemporaryObject(Qt.createComponent("../../ui/Naomi/Ui/KeyboardPanel.qml"),
                                                testRoot, { tablet: true, styleOverride: "solaris-light" })
            verify(panel !== null)
            compare(panel.styleOverride, "solaris-light")

            panel.shown = 1.0
            panel.dragTo(120)
            verify(panel.dragging)

            // F0622: closing naomiKeyboard while dragging must clear dragging and animate shown back to 0.
            naomiKeyboard.visible = false
            verify(!panel.dragging)
            tryCompare(panel, "shown", 0, 1200)
        }

        // Phase 1B: LockScreen activates on wake when lockScreenEnabled == true, sets naomiGesture.lockScreenActive,
        // strictly hides notification body text, and unlocks on swipe-up >= 120 dp.
        function test_phase1b_lock_screen_privacy_and_swipe_unlock() {
            naomiSolaris.reducedMotion = true
            naomiSolaris.lockScreenEnabled = true
            naomiTabletBridge.pushNotification("Bank", "Transfer Alert", "SECRET_OTP_99418", 2, 0, "")

            const lock = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/overlays/LockScreen.qml"),
                                               testRoot, { width: 1440, height: 900 })
            verify(lock !== null)
            compare(lock.visible, false)
            compare(naomiGesture.lockScreenActive, false)

            // Simulate display sleep -> wake transition
            naomiPower.displayOn = false
            wait(10)
            naomiPower.displayOn = true
            wait(20)

            compare(lock.visible, true, "LockScreen must activate on display wake when lockScreenEnabled is true")
            compare(naomiGesture.lockScreenActive, true, "naomiGesture.lockScreenActive must mirror LockScreen.visible")

            // Privacy redaction audit: notification title is shown, secret body must NEVER appear in any Text
            const allTexts = []
            collectAllTexts(lock, allTexts)
            const joined = allTexts.join(" | ")
            verify(joined.indexOf("Transfer Alert") >= 0, "Notification title should be visible on LockScreen")
            verify(joined.indexOf("SECRET_OTP_99418") < 0,
                   "Notification body MUST be privacy-redacted on LockScreen, found in: " + joined)

            // Short slow swipe (< 120 dp) must NOT unlock
            let unlockCount = 0
            lock.unlocked.connect(function() { ++unlockCount })
            verify(!lock.evaluateSwipeUnlock(60, -120))
            compare(lock.visible, true)
            compare(naomiGesture.lockScreenActive, true)
            compare(unlockCount, 0)

            // Pointer swipe-up >= 120 dp unlocks LockScreen and releases naomiGesture.lockScreenActive
            const swipeArea = findChild(lock, "lockSwipeArea")
            verify(swipeArea !== null)
            mousePress(swipeArea, 720, 760)
            mouseMove(swipeArea, 720, 560)
            mouseRelease(swipeArea, 720, 560)
            wait(20)

            compare(lock.visible, false, "Swipe-up >= 120 dp must unlock LockScreen")
            compare(naomiGesture.lockScreenActive, false, "Unlocking must clear naomiGesture.lockScreenActive")
            compare(unlockCount, 1)

            // Disabling lockScreenEnabled prevents wake lock
            naomiSolaris.lockScreenEnabled = false
            naomiPower.displayOn = false
            wait(10)
            naomiPower.displayOn = true
            wait(20)
            compare(lock.visible, false, "LockScreen must stay hidden when lockScreenEnabled is false")
            compare(naomiGesture.lockScreenActive, false)
        }

        // Phase 1B: SolarisSettingsSheet switches cleanly across all 7 sections and drives SolarisSettings toggles.
        function test_phase1b_settings_sheet_sections_and_toggles() {
            const legacyCfg = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/adapters/LegacyDesktopSettings.qml"), testRoot)
            verify(legacyCfg !== null)

            const sheet = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/SolarisSettingsSheet.qml"),
                testRoot, { width: 1440, height: 900, legacySettings: legacyCfg })
            verify(sheet !== null)

            const allSections = ["network", "screen", "popkalink", "appearance", "battery", "input", "system"]
            for (let i = 0; i < allSections.length; ++i) {
                sheet.openSection(allSections[i])
                wait(20)
                compare(sheet.open, true)
                compare(sheet.sectionId, allSections[i])
            }

            // Switch to appearance section & test Day/Night polarity and lockScreenEnabled toggles
            sheet.openSection("appearance")
            wait(20)
            const dayBtn = findChild(sheet, "themeDayBtn")
            const nightBtn = findChild(sheet, "themeNightBtn")
            const lockSw = findChild(sheet, "lockScreenSwitch")
            const cornersSw = findChild(sheet, "bottomCornersSwitch")
            verify(dayBtn !== null && nightBtn !== null && lockSw !== null && cornersSw !== null)

            mouseClick(dayBtn)
            wait(15)
            compare(naomiSolaris.themePolarity, "light")
            compare(Tokens.isDay, true)

            mouseClick(nightBtn)
            wait(15)
            compare(naomiSolaris.themePolarity, "dark")
            compare(Tokens.isDay, false)

            compare(naomiSolaris.lockScreenEnabled, false)
            mouseClick(lockSw)
            wait(15)
            compare(naomiSolaris.lockScreenEnabled, true)

            compare(naomiSolaris.bottomCornerPanels, true)
            mouseClick(cornersSw)
            wait(15)
            compare(naomiSolaris.bottomCornerPanels, false)

            // Switch to system section & test diagnosticHud toggle
            sheet.openSection("system")
            wait(20)
            const hudSw = findChild(sheet, "diagnosticHudSwitch")
            verify(hudSw !== null)
            compare(naomiSolaris.diagnosticHud, false)
            mouseClick(hudSw)
            wait(15)
            compare(naomiSolaris.diagnosticHud, true)

            sheet.close()
            compare(sheet.open, false)
        }

        // Phase 1B: PowerMenuDialog shows menu, enters native One UI confirm flow, and invokes naomiSystemTools.bootAndroid().
        function test_phase1b_power_menu_dialog() {
            const dlg = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/PowerMenuDialog.qml"),
                testRoot, { width: 1440, height: 900 })
            verify(dlg !== null)
            compare(dlg.visible, false)

            dlg.showMenu()
            wait(15)
            compare(dlg.visible, true)
            compare(dlg.confirmMode, "")

            const oneUiRow = findChild(dlg, "powerOneUiRow")
            verify(oneUiRow !== null)
            mouseClick(oneUiRow)
            wait(15)
            compare(dlg.confirmMode, "oneui")

            const confirmBtn = findChild(dlg, "powerConfirmBtn")
            verify(confirmBtn !== null)
            compare(naomiSystemTools.bootAndroidCalls, 0)
            mouseClick(confirmBtn)
            wait(15)
            compare(naomiSystemTools.bootAndroidCalls, 1)

            dlg.close()
            compare(dlg.visible, false)
        }

        // Phase 1B: VolumeOsdV2 supports volume, mute, level, message, and immediate hideNow().
        function test_phase1b_volume_osd_v2() {
            const osd = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/VolumeOsdV2.qml"),
                testRoot, { volume: 65, muted: false })
            verify(osd !== null)
            compare(osd.visible, false)

            osd.show()
            compare(osd.visible, true)
            compare(osd.headerTitle, "ГРОМКОСТЬ")
            compare(osd.headerValue, "65%")

            osd.muted = true
            compare(osd.headerValue, "БЕЗ ЗВУКА")

            osd.showLevel("ЯРКОСТЬ", 80)
            compare(osd.headerTitle, "ЯРКОСТЬ")
            compare(osd.headerValue, "80%")

            osd.showMessage("СКРИНШОТ", "НЕ ПОЛУЧИЛСЯ", "timeout")
            compare(osd.message, true)
            compare(osd.headerTitle, "СКРИНШОТ")
            compare(osd.line, "timeout")

            osd.hideNow()
            compare(osd.visible, false)
        }

        // Phase 1B: ShotSelectV2 (region + OCR drag), ShotThumbV2 (OCR action), and OcrResultCard.
        function test_phase1b_shot_select_thumb_and_ocr() {
            const sel = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/ShotSelectV2.qml"),
                testRoot, { width: 1440, height: 900 })
            verify(sel !== null)

            let shotRect = Qt.rect(0, 0, 0, 0)
            let ocrRect = Qt.rect(0, 0, 0, 0)
            sel.taken.connect(function(r) { shotRect = r })
            sel.takenOcr.connect(function(r) { ocrRect = r })

            sel.begin(false)
            compare(sel.selecting, true)
            mousePress(sel, 100, 120)
            mouseMove(sel, 320, 280)
            mouseRelease(sel, 320, 280)
            compare(sel.selecting, false)
            compare(shotRect.x, 100)
            compare(shotRect.y, 120)
            compare(shotRect.width, 220)
            compare(shotRect.height, 160)

            sel.begin(true)
            compare(sel.ocrMode, true)
            mousePress(sel, 60, 80)
            mouseMove(sel, 260, 220)
            mouseRelease(sel, 260, 220)
            compare(sel.selecting, false)
            compare(ocrRect.width, 200)
            compare(ocrRect.height, 140)

            const thumb = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/ShotThumbV2.qml"), testRoot)
            verify(thumb !== null)
            let ocrPath = ""
            thumb.ocrRequested.connect(function(p) { ocrPath = p })
            thumb.show("/tmp/test-shot.png", "", Qt.size(240, 150))
            compare(thumb.visible, true)
            const ocrBtn = findChild(thumb, "shotThumbOcrBtn")
            verify(ocrBtn !== null)
            mouseClick(ocrBtn)
            compare(ocrPath, "/tmp/test-shot.png")
            compare(thumb.visible, false)

            const ocrCard = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/OcrResultCard.qml"),
                testRoot, { width: 520 })
            verify(ocrCard !== null)
            compare(ocrCard.visible, false)
            naomiSystemTools.setOcrStateForTest(false, "Solaris OCR Text", "")
            wait(15)
            compare(ocrCard.visible, true)
            const ocrText = findChild(ocrCard, "ocrResultText")
            verify(ocrText !== null)
            compare(ocrText.text, "Solaris OCR Text")
            naomiSystemTools.clearOcrResult()
            wait(15)
            compare(ocrCard.visible, false)
        }

        // Phase 1B: AndroidLaunchOverlay, RotateHintPill, and ImmersiveGuardPill parity checks.
        function test_phase1b_status_and_hint_pills() {
            const androidPill = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/AndroidLaunchOverlay.qml"), testRoot)
            verify(androidPill !== null)
            compare(androidPill.visible, false)
            naomiAndroid.launchingPackages = ["com.android.vending"]
            wait(15)
            compare(androidPill.visible, true)
            const namesLbl = findChild(androidPill, "androidLaunchNamesText")
            verify(namesLbl !== null)
            compare(namesLbl.text, "Google Play")
            naomiAndroid.launchingPackages = []
            wait(15)
            compare(androidPill.visible, false)

            const rotPill = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/RotateHintPill.qml"), testRoot)
            verify(rotPill !== null)
            compare(rotPill.visible, false)
            naomiRotation.suggestOrientation(0)
            wait(15)
            compare(rotPill.visible, true)
            mouseClick(rotPill)
            wait(15)
            compare(naomiDisplay.sceneRotation, 0)
            compare(rotPill.visible, false)

            const guardPill = createTemporaryObject(
                Qt.createComponent("../../app/qml/shell_v2/overlays/ImmersiveGuardPill.qml"), testRoot)
            verify(guardPill !== null)
            compare(guardPill.visible, false)
        }

        // SolarisShell root loads cleanly with all Phase 1B overlays active, exposes hostSnapshots(),
        // and keeps activeAnimations === 0 at idle.
        function test_solaris_shell_root_and_idle_invariants() {
            naomiSolaris.reducedMotion = true
            const shell = createTemporaryObject(Qt.createComponent("../../app/qml/shell_v2/SolarisShell.qml"),
                                                testRoot, { width: 1440, height: 900 })
            verify(shell !== null)
            verify(typeof shell.hostSnapshots === "function")
            compare(shell.hostSnapshots().length, 0)

            // Verify all Phase 1B overlays are instantiated inside SolarisShell
            verify(findChild(shell, "solarisSettingsSheet") !== null)
            verify(findChild(shell, "solarisLockScreen") !== null)
            verify(findChild(shell, "shotSelectV2") !== null)
            verify(findChild(shell, "shotThumbV2") !== null)
            verify(findChild(shell, "ocrResultCard") !== null)
            verify(findChild(shell, "volumeOsdV2") !== null)
            verify(findChild(shell, "androidLaunchOverlay") !== null)
            verify(findChild(shell, "rotateHintPill") !== null)
            verify(findChild(shell, "immersiveGuardPill") !== null)
            verify(findChild(shell, "powerMenuDialog") !== null)

            wait(30)
            compare(shell.activeAnimations, 0, "SolarisShell must have 0 activeAnimations in idle state")
        }
    }
}
