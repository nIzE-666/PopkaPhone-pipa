import unittest
from pathlib import Path

from tools.tests.test_tablet_keyboard import check_balanced_delimiters

ROOT = Path(__file__).resolve().parents[2]


class TabletTouchPipelineTest(unittest.TestCase):
    def test_touch_pipeline_delivers_all_transitions_and_pending_moves(self):
        src = (ROOT / "shell/touch/touch_pipeline.cpp").read_text(encoding="utf-8")
        self.assertIn("void TouchPipeline::drainEvdevRing(bool fromVsync)", src)
        self.assertIn("m_hasPendingMove", src)
        self.assertIn("m_pendingMoveFrame", src)
        self.assertIn("m_qtSlotActive", src)
        self.assertIn("QEventPoint::State::Stationary", src)
        self.assertIn("m_lastInjectedTsMs", src)
        # Ensure the old move-starving `if (drainedAny) processEvdevFrame(sampled` bug never returns
        self.assertNotIn("if (drainedAny)\n            processEvdevFrame(sampled", src)

    def test_resampler_clears_edge_flags_and_clamps_timestamps(self):
        src = (ROOT / "shell/touch/touch_resampler.cpp").read_text(encoding="utf-8")
        self.assertIn("slot.down = false;", src)
        self.assertIn("slot.up = false;", src)
        self.assertIn("aheadNs > 0 && aheadNs <= kMaxExtrapolationNs", src)

    def test_palm_rejector_calibrated_for_nvt_touchscreen(self):
        hdr = (ROOT / "shell/touch/palm_rejector.h").read_text(encoding="utf-8")
        cpp = (ROOT / "shell/touch/palm_rejector.cpp").read_text(encoding="utf-8")
        self.assertIn("maxTouchMajor = 120.0f;", hdr)
        self.assertIn("growthMinMajor = 80.0f;", hdr)
        self.assertIn("rawActiveFingers >= 2", cpp)
        self.assertIn("pread(m_palmSensorFd", cpp)

    def test_gesture_recognizer_does_not_steal_home_dock_or_statusbar_taps(self):
        hdr = (ROOT / "shell/touch/gesture_recognizer.h").read_text(encoding="utf-8")
        cpp = (ROOT / "shell/touch/gesture_recognizer.cpp").read_text(encoding="utf-8")
        self.assertIn("kSlopDp = 14.0f;", hdr)
        self.assertIn("kTopShadeZoneDp = 20.0f;", hdr)
        self.assertIn("kEdgeBackZoneDp = 18.0f;", hdr)
        self.assertIn("if ((m_hasActiveWindow || m_overlayOpen || m_recentsOpen)", cpp)

    def test_tablet_qml_balance_and_fixes(self):
        for rel in (
            "shell/app/qml/tablet/TabletShell.qml",
            "shell/app/qml/tablet/StatusBar.qml",
            "shell/app/qml/tablet/SplitStage.qml",
            "shell/app/qml/tablet/FloatingDock.qml",
            "shell/app/qml/tablet/QuickSettingsPanel.qml",
            "shell/app/qml/tablet/NotificationsPanel.qml",
            "shell/app/qml/tablet/AppDrawer.qml",
            "shell/app/qml/tablet/RecentsView.qml",
            "shell/app/qml/tablet/HomeDashboard.qml",
            "shell/app/qml/tablet/UnifiedSceneSurface.qml",
            "shell/app/qml/tablet/SplitDividerPopover.qml",
            "shell/app/qml/tablet/PrilivDropZoneOverlay.qml",
            "shell/app/qml/tablet/LiveActivityCapsule.qml",
            "shell/app/qml/tablet/DropShelf.qml",
            "shell/app/qml/tablet/OmniSpotlight.qml",
            "shell/app/qml/tablet/SecondDisplayView.qml",
            "shell/app/qml/tablet/TabletSettingsWindow.qml",
            "shell/app/qml/tablet/settings/SystemSettingsPage.qml",
            "shell/app/qml/desktop/ShotSelect.qml",
            "shell/app/qml/desktop/files/FileIcon.qml",
            "shell/ui/Naomi/Ui/Keyboard.qml",
            "shell/ui/Naomi/Ui/KeyboardPanel.qml",
        ):
            with self.subTest(file=rel):
                txt = (ROOT / rel).read_text(encoding="utf-8")
                self.assertTrue(check_balanced_delimiters(txt), f"Unbalanced delimiters in {rel}")

        surface = (ROOT / "shell/app/qml/tablet/UnifiedSceneSurface.qml").read_text(encoding="utf-8")
        self.assertIn("enabled: surface.splitActive", surface)

        bar = (ROOT / "shell/app/qml/tablet/StatusBar.qml").read_text(encoding="utf-8")
        self.assertIn("visible: naomiKeyboard !== null", bar)
        self.assertIn("compactBar", bar)

        shell = (ROOT / "shell/app/qml/tablet/TabletShell.qml").read_text(encoding="utf-8")
        self.assertIn('appId: "streamtube"', shell)
        self.assertNotIn('appId: "streamtube", title: title || "Stream Tube", icon: "smart_display", accent: "#FF9CAB", kind: "linux", nativeTouch: true', shell)
        self.assertNotIn('lower.includes("stream")', shell)
        self.assertIn("refreshLateProfile", shell)
        self.assertIn("windowThumbnails", shell)
        self.assertIn("takeTempOcr", shell)


if __name__ == "__main__":
    unittest.main()
