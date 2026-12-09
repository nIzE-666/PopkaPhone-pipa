import unittest
from pathlib import Path

from tools.tests.test_tablet_keyboard import check_balanced_delimiters

ROOT = Path(__file__).resolve().parents[2]


class TabletOptimizationsTest(unittest.TestCase):
    def test_shell_prepare_has_pipa_post_boot_and_zram(self):
        script = (ROOT / "device/shell-prepare").read_text(encoding="utf-8")
        self.assertNotIn("\r\n", script)
        self.assertIn("pipa_post_boot()", script)
        self.assertIn("lpm_levels/parameters/sleep_disabled N", script)
        self.assertIn("/proc/sys/kernel/sched_boost 0", script)
        self.assertIn("scaling_governor\" ondemand", script)
        self.assertIn("auto_hibern8\" 5000", script)
        self.assertIn("clkgate_enable\" 1", script)
        self.assertIn("kgsl-3d0/force_no_nap 0", script)
        self.assertIn("max_freq\" 14236", script)
        self.assertIn("max_freq\" 10437", script)
        self.assertIn("input_boost_freq \"0:1324800 4:1478400 7:0\"", script)
        self.assertIn("fq_codel", script)
        self.assertIn("/dev/zram0", script)
        self.assertIn("zstd", script)
        self.assertIn("read_ahead_kb", script)

    def test_power_thermal_and_display_efficiency_wiring(self):
        dp_cpp = (ROOT / "shell/device_profile.cpp").read_text(encoding="utf-8")
        self.assertIn("quiet_therm", dp_cpp)
        hwc_cpp = (ROOT / "shell/display/naomi_hwc.cpp").read_text(encoding="utf-8")
        self.assertIn("m_idleTimer", hwc_cpp)
        self.assertIn("setColorWarmth", hwc_cpp)
        self.assertIn("NAOMI_PIPA_UBWC", hwc_cpp)
        pwr_cpp = (ROOT / "shell/app/power.cpp").read_text(encoding="utf-8")
        self.assertIn("profile.displayPowerOff", pwr_cpp)
        main_cpp = (ROOT / "shell/app/main.cpp").read_text(encoding="utf-8")
        self.assertIn("power.displayOn()", main_cpp)
        self.assertIn("SetDisplayOn", main_cpp)
        bar_qml = (ROOT / "shell/app/qml/desktop/DeskBar.qml").read_text(encoding="utf-8")
        self.assertIn("running: naomiPower.displayOn", bar_qml)
        perf_cpp = (ROOT / "shell/naomid/perf.cpp").read_text(encoding="utf-8")
        for sym in ("SetProfile", "SetStayAwake", "SetDeepSuspend", "SetDisplayOn", "BoostInteraction", "applyInteractionFloors", "pollThermal", "tryDeepSuspend"):
            self.assertIn(sym, perf_cpp)
        desk_cpp = (ROOT / "shell/app/desktop_screen.cpp").read_text(encoding="utf-8")
        self.assertIn("afterSynchronizing", desk_cpp)
        self.assertIn("sendFrameCallbacks", desk_cpp)
        inst_sh = (ROOT / "device/install-shell.sh").read_text(encoding="utf-8")
        self.assertIn("nfcd.service ofono.service", inst_sh)
        self.assertIn("NAOMI_WEB_NO_SPARE=1", inst_sh)

    def test_naomid_fixes_audio_destructor_and_wireless_autodetect(self):
        audio_h = (ROOT / "shell/naomid/audio.h").read_text(encoding="utf-8")
        audio_cpp = (ROOT / "shell/naomid/audio.cpp").read_text(encoding="utf-8")
        self.assertIn("~Audio() override;", audio_h)
        self.assertIn("Audio::~Audio()", audio_cpp)
        self.assertIn("m_events.disconnect(this);", audio_cpp)

        charge_cpp = (ROOT / "shell/naomid/charge.cpp").read_text(encoding="utf-8")
        wifi_cpp = (ROOT / "shell/naomid/wifi.cpp").read_text(encoding="utf-8")
        self.assertIn("pluggedChanged", charge_cpp)
        self.assertIn("Wifi::setPlugged", wifi_cpp)
        self.assertNotIn('const QString dev = QStringLiteral("wlan0");', charge_cpp)

    def test_hwc_idle_hysteresis_and_present_timer_filter(self):
        hwc_cpp = (ROOT / "shell/display/naomi_hwc.cpp").read_text(encoding="utf-8")
        self.assertIn("void NaomiHwcIntegration::boostFromTouch()", hwc_cpp)
        self.assertIn("++m_busyStreak >= 1", hwc_cpp)
        self.assertIn("on_vsync_received", hwc_cpp)
        pt_cpp = (ROOT / "shell/display/present_timer.cpp").read_text(encoding="utf-8")
        self.assertIn("s.fps <= 2 && m_drops == m_loggedDrops", pt_cpp)

    def test_waydroid_idle_auto_stop_and_clipboard_screenshot(self):
        aa_cpp = (ROOT / "shell/app/android_apps.cpp").read_text(encoding="utf-8")
        self.assertIn("m_idleStopTimer", aa_cpp)
        self.assertIn("NAOMI_ANDROID_IDLE_STOP_SEC", aa_cpp)

        shot_cpp = (ROOT / "shell/app/desk_shot.cpp").read_text(encoding="utf-8")
        self.assertIn("QGuiApplication::clipboard()", shot_cpp)
        self.assertIn("cb->setImage(full)", shot_cpp)

    def test_terminal_wayland_touch_scroll_extra_keys_and_zoom(self):
        term_main = (ROOT / "shell/term/main.cpp").read_text(encoding="utf-8")
        self.assertIn('setenv("WAYLAND_DISPLAY", "wayland-naomi", 1);', term_main)

        tv_cpp = (ROOT / "shell/app/term_view.cpp").read_text(encoding="utf-8")
        self.assertIn("setAcceptTouchEvents(true);", tv_cpp)
        self.assertIn("void TermView::touchEvent(", tv_cpp)
        self.assertIn('shortcut(QStringLiteral("zoom")', tv_cpp)

        tw_qml = (ROOT / "shell/app/qml/desktop/term/TermWindow.qml").read_text(encoding="utf-8")
        self.assertTrue(check_balanced_delimiters(tw_qml))
        self.assertIn("extraKeys", tw_qml)
        self.assertIn("snapHalf(", tw_qml)
        self.assertIn("setZoom(", tw_qml)

    def test_split_screen_linux_launcher_settings_and_qml_balance(self):
        files = [
            "shell/app/qml/desktop/BarItem.qml",
            "shell/app/qml/desktop/ClipboardPopover.qml",
            "shell/app/qml/desktop/Glyph.qml",
            "shell/app/qml/desktop/WinButton.qml",
            "shell/app/qml/desktop/DeskBar.qml",
            "shell/app/qml/desktop/DeskWindow.qml",
            "shell/app/qml/desktop/Desktop.qml",
            "shell/app/qml/desktop/NMenu.qml",
            "shell/app/qml/desktop/game/GameWindow.qml",
            "shell/app/qml/desktop/web/WebWindow.qml",
            "shell/app/qml/desktop/files/FilesWindow.qml",
            "shell/app/qml/desktop/settings/NavScale.qml",
            "shell/app/qml/desktop/settings/InterfacePage.qml",
            "shell/app/qml/desktop/settings/SystemPage.qml",
            "shell/app/qml/desktop/settings/TabletScreenPage.qml",
            "shell/app/qml/desktop/settings/SettingsWindow.qml",
            "shell/app/qml/desktop/BatteryPopover.qml",
            "shell/apps/web/qml/Main.qml",
            "shell/apps/web/qml/Page.qml",
        ]
        for rel in files:
            with self.subTest(file=rel):
                txt = (ROOT / rel).read_text(encoding="utf-8")
                self.assertTrue(check_balanced_delimiters(txt), f"Unbalanced delimiters in {rel}")

        nav = (ROOT / "shell/app/qml/desktop/settings/NavScale.qml").read_text(encoding="utf-8")
        self.assertNotIn('"battery"', nav.split("tabletItems", 1)[1].split("return tabletItems", 1)[0])

        nmenu = (ROOT / "shell/app/qml/desktop/NMenu.qml").read_text(encoding="utf-8")
        self.assertIn("linuxModule", nmenu)
        self.assertIn("filteredLinuxApps", nmenu)

        deskbar = (ROOT / "shell/app/qml/desktop/DeskBar.qml").read_text(encoding="utf-8")
        self.assertIn("signal screenshotClicked()", deskbar)
        self.assertIn('kind: "camera"', deskbar)
        self.assertIn("signal clipClicked()", deskbar)
        self.assertIn("onLongPressed:", deskbar)
        self.assertIn("screen_lock_rotation", deskbar)

        files_win = (ROOT / "shell/app/qml/desktop/files/FilesWindow.qml").read_text(encoding="utf-8")
        self.assertIn("openTerminalAt", files_win)

    def test_wave5_pip_clipboard_sync_and_laptop_mode(self):
        st_h = (ROOT / "shell/app/system_tools.h").read_text(encoding="utf-8")
        st_cpp = (ROOT / "shell/app/system_tools.cpp").read_text(encoding="utf-8")
        for sym in ("clipboardHistory", "pullPcClipboard", "pushPcClipboard", "hardwareKeyboard", "externalDisplay"):
            self.assertIn(sym, st_h)
            self.assertIn(sym, st_cpp)

        desk = (ROOT / "shell/app/qml/desktop/Desktop.qml").read_text(encoding="utf-8")
        self.assertIn("property int pinZ:", desk)
        self.assertIn("w.pinned ? ++pinZ : ++topZ", desk)
        self.assertIn("ClipboardPopover {", desk)

        for rel in (
            "shell/app/qml/desktop/DeskWindow.qml",
            "shell/app/qml/desktop/web/WebWindow.qml",
            "shell/app/qml/desktop/term/TermWindow.qml",
            "shell/app/qml/desktop/game/GameWindow.qml",
        ):
            txt = (ROOT / rel).read_text(encoding="utf-8")
            self.assertIn("property bool pinned: false", txt, rel)
            self.assertIn('glyph: "pin"', txt, rel)

        tw = (ROOT / "shell/app/qml/desktop/term/TermWindow.qml").read_text(encoding="utf-8")
        self.assertIn("naomiSystemTools.hardwareKeyboard", tw)
        self.assertIn("extraKeysShown", tw)

    def test_wave6_clock24h_and_pro_settings_pages(self):
        bar = (ROOT / "shell/app/qml/desktop/DeskBar.qml").read_text(encoding="utf-8")
        self.assertIn("property bool clock24h: true", bar)
        self.assertIn("property bool clockSeconds: false", bar)
        self.assertIn("property int dateFormat: 1", bar)

        desk = (ROOT / "shell/app/qml/desktop/Desktop.qml").read_text(encoding="utf-8")
        self.assertIn("id: uiSettings", desk)
        self.assertIn("property bool clock24h: true", desk)
        self.assertIn("uiSettings.nightFilter", desk)

        nav = (ROOT / "shell/app/qml/desktop/settings/NavScale.qml").read_text(encoding="utf-8")
        self.assertIn('"interface"', nav)
        self.assertIn('"system"', nav)
        # Mouse should no longer be excluded on tablet
        self.assertNotIn('"mouse"', nav.split("tabletItems =", 1)[1].split("return tabletItems", 1)[0])

        st_h = (ROOT / "shell/app/system_tools.h").read_text(encoding="utf-8")
        st_cpp = (ROOT / "shell/app/system_tools.cpp").read_text(encoding="utf-8")
        for sym in ("powerProfile", "setPowerProfile", "services", "toggleService", "cleanJournal", "setTimezone", "syncTime"):
            self.assertIn(sym, st_h)
            self.assertIn(sym, st_cpp)

    def test_wave0_screen_off_gate_vrr_resampler_shm_and_priorities(self):
        hwc_cpp = (ROOT / "shell/display/naomi_hwc.cpp").read_text(encoding="utf-8")
        self.assertIn("m_renderWhileOff", hwc_cpp)
        self.assertIn("applyConfigLockedPrePresent", hwc_cpp)
        self.assertIn("m_sessionVerified", hwc_cpp)

        desk_cpp = (ROOT / "shell/app/desktop_screen.cpp").read_text(encoding="utf-8")
        self.assertIn("setPipelineCacheSaveFile", desk_cpp)
        self.assertIn("pthread_setaffinity_np", desk_cpp)
        self.assertIn("m_displayActive", desk_cpp)
        self.assertIn("EGL_CONTEXT_PRIORITY_HIGH_IMG", desk_cpp)

        resampler = (ROOT / "shell/touch/touch_resampler.cpp").read_text(encoding="utf-8")
        self.assertIn("frameVsyncNs", resampler)
        self.assertIn("clampedAheadNs", resampler)

        pipe_cpp = (ROOT / "shell/touch/touch_pipeline.cpp").read_text(encoding="utf-8")
        self.assertIn("QWindowSystemInterface::SynchronousDelivery", pipe_cpp)
        self.assertIn("lastInjectedTimestampNs", pipe_cpp)

        surf_cpp = (ROOT / "shell/app/web_surface.cpp").read_text(encoding="utf-8")
        self.assertIn("ShmRhiTexture", surf_cpp)
        self.assertIn("QWaylandSurface::damaged", surf_cpp)
        self.assertIn("PointerShimNoFling", surf_cpp)

        cut_cpp = (ROOT / "shell/app/outline_cut.cpp").read_text(encoding="utf-8")
        self.assertIn("unitSuperellipse", cut_cpp)
        self.assertIn("CutCacheKey", cut_cpp)
        self.assertIn("opaqueMat", cut_cpp)

        inst_sh = (ROOT / "device/install-shell.sh").read_text(encoding="utf-8")
        self.assertIn("LimitNICE=-10", inst_sh)

        prep = (ROOT / "device/shell-prepare").read_text(encoding="utf-8")
        self.assertIn("WLAN_CE_*", prep)
        self.assertIn("/dev/cpuset/system-background/cgroup.procs", prep)

        shell_qml = (ROOT / "shell/app/qml/tablet/TabletShell.qml").read_text(encoding="utf-8")
        self.assertIn("property int tabletTouchScrollPercent: 100", shell_qml)
        self.assertIn('touchMode: "pointer-no-fling", scrollMultiplier: 0.30', shell_qml)
        self.assertIn("naomiProfiles.profileFor", shell_qml)
        self.assertIn("occludedByFullscreen", shell_qml)

        prof_cpp = (ROOT / "shell/compositor/app_scene_profile.cpp").read_text(encoding="utf-8")
        self.assertIn('QStringLiteral("deepseek")', prof_cpp)
        self.assertIn('QStringLiteral("streamtube")', prof_cpp)
        self.assertIn('QStringLiteral("pointer-no-fling"), 0.30', prof_cpp)

    def test_waves_1_to_3_priliv2_architecture_and_features(self):
        # Wave 1: EdgeDeferRing, Predictive Back 2.0, Keyboard 2.0, TermView fling, async SystemTools, GPU FileIcon
        pipe_h = (ROOT / "shell/touch/touch_pipeline.h").read_text(encoding="utf-8")
        pipe_cpp = (ROOT / "shell/touch/touch_pipeline.cpp").read_text(encoding="utf-8")
        self.assertIn("kEdgeDeferCap = 4", pipe_h)
        self.assertIn("flushEdgeDefer()", pipe_cpp)
        self.assertIn("clearEdgeDefer()", pipe_cpp)

        gest_h = (ROOT / "shell/touch/gesture_recognizer.h").read_text(encoding="utf-8")
        self.assertIn("backDragUpdated", gest_h)
        self.assertIn("threeFingerWorkspaceSwipe", gest_h)

        kb_cpp = (ROOT / "shell/input/keyboard_context.cpp").read_text(encoding="utf-8")
        self.assertIn("inputItemTransform", kb_cpp)
        desk_cpp = (ROOT / "shell/app/desktop_screen.cpp").read_text(encoding="utf-8")
        self.assertIn("mapRectFromWindow", desk_cpp)

        kb_qml = (ROOT / "shell/ui/Naomi/Ui/Keyboard.qml").read_text(encoding="utf-8")
        self.assertIn("floatingMode", kb_qml)
        self.assertIn("barDragDelta", kb_qml)
        self.assertIn("dragReferenceItem", kb_qml)

        evdev_cpp = (ROOT / "shell/touch/evdev_touch_reader.cpp").read_text(encoding="utf-8")
        self.assertIn("EvdevTouch", evdev_cpp)
        self.assertIn("CPU_SET(4, &cpuset)", evdev_cpp)

        term_cpp = (ROOT / "shell/app/term_view.cpp").read_text(encoding="utf-8")
        self.assertIn("m_scroller.fling", term_cpp)
        self.assertIn("TouchPipeline::notifyInteraction()", term_cpp)
        self.assertIn("stopFling()", term_cpp)

        st_cpp = (ROOT / "shell/app/system_tools.cpp").read_text(encoding="utf-8")
        self.assertIn("m_linuxAppsStamp", st_cpp)
        self.assertIn("runScreenOcr", st_cpp)
        self.assertIn("localSendBin", st_cpp)

        file_icon = (ROOT / "shell/app/qml/desktop/files/FileIcon.qml").read_text(encoding="utf-8")
        self.assertNotIn("Shape.CurveRenderer", file_icon)

        # Wave 2: Smart Split 35/50/65, App Pairs, PiP, Pin-in-RAM, XdgActivationV1, Waydroid LXC auto-freeze
        wm_cpp = (ROOT / "shell/compositor/tablet_window_manager.cpp").read_text(encoding="utf-8")
        self.assertIn("snapped = 0.35", wm_cpp)
        self.assertIn("saveCurrentAppPair", wm_cpp)
        self.assertIn("setTaskPinned", wm_cpp)
        self.assertIn("switchWorkspace", wm_cpp)
        self.assertIn("m_ribbonOrder", wm_cpp)
        self.assertIn("dockIconRectForTask", wm_cpp)
        self.assertIn("updateTaskProfile", wm_cpp)

        act_cpp = (ROOT / "shell/app/xdg_activation.cpp").read_text(encoding="utf-8")
        self.assertIn('"xdg_activation_v1"', act_cpp)
        self.assertIn("activationRequested", act_cpp)
        self.assertIn("teardownGlobal", act_cpp)
        self.assertIn("kTokenErrorAlreadyConstructed", act_cpp)

        and_cpp = (ROOT / "shell/app/android_apps.cpp").read_text(encoding="utf-8")
        self.assertIn("m_bgFreezeTimer", and_cpp)
        self.assertIn("m_bgFrozen", and_cpp)
        self.assertIn("unfreezeSyncForStop", and_cpp)

        # Wave 3: LiveActivityCapsule, DropShelf, OmniSpotlight, GPU CameraViewfinder, Zero-alloc NV12 ring buffer
        drop_cpp = (ROOT / "shell/compositor/drop_shelf_model.cpp").read_text(encoding="utf-8")
        self.assertIn("drop_shelf.json", drop_cpp)
        self.assertIn("enforceCacheQuota", drop_cpp)

        omni_cpp = (ROOT / "shell/compositor/omni_search_model.cpp").read_text(encoding="utf-8")
        self.assertIn("evaluateMath", omni_cpp)
        self.assertIn("refreshFileIndex", omni_cpp)
        self.assertIn("action:ocr", omni_cpp)

        cam_h = (ROOT / "shell/apps/camera/camera_viewfinder.h").read_text(encoding="utf-8")
        cam_cpp = (ROOT / "shell/apps/camera/camera_viewfinder.cpp").read_text(encoding="utf-8")
        self.assertIn("public QQuickItem", cam_h)
        self.assertNotIn("QQuickPaintedItem", cam_h)
        self.assertIn("uvForTransform", cam_cpp)
        self.assertIn("CameraRhiTexture", cam_cpp)

        dec_cpp = (ROOT / "shell/display_rx/display_decoder.cpp").read_text(encoding="utf-8")
        self.assertIn("m_staging[3]", dec_cpp)


if __name__ == "__main__":
    unittest.main()
