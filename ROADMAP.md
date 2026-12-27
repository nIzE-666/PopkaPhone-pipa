# Roadmap — PopkaPhone for Xiaomi Pad 6 (`pipa`)

This roadmap outlines completed milestones and planned work for evolving `PopkaPhone-pipa` into a reusable, well-tested desktop Linux shell and hardware-enablement toolkit for `SM8250` / Halium 13 tablets.

## Completed in v0.6.0-pipa (Solaris Monolith)
- **Solaris Monolith default tablet shell (`shell/app/qml/shell_v2/`, `Popka.Design`):** editorial Night (`#0E1014`) & Day (`#EFEAE2`) polarities, C++ `MonolithSurface` G2 squircle renderer + `monolith_rim` / `monolith_bg` / `nv12_rounded` RHI shaders, dual-orientation `HomeCanvas` (`12×7` / `7×12`) with 6 live widgets (`Clock`, `Media`, `PopkaLink`, `Battery`, `Notes`, `App Pair`), corner-ergonomic `LeftContextPanel` & `RightControlPanel`, `AppSpaceSheet`, native 7-section `SolarisSettingsSheet`, optional privacy-redacted `LockScreen`, rolling 60-second **Boot-Crash Sentinel** (`solaris → tablet → legacy`), and read-only `org.naomi.DeskTest /probe ShellState()` SRE telemetry.
- **10× Wayland/SHM compositor performance overhaul:** hidden Wayland surface frame-callback throttling & buffer locking (background SHM apps `88–92% → 0%` CPU, idle GPU `55.7% → 0.0%`, VRR `144 → 30 Hz`), double-buffered persistent 20.7 MB `ShmRhiTexture` upload slabs (`guiPolishSyncMs` `8.2–9.3 ms → 0.36–2.60 ms`), zero 1 Hz idle wakeups, and cached shader probing.
- **Native ARM64 test suite & live 144 Hz gate (`shell/tests/`, `tools/tests/`):** `naomi-solaris-tests` (`14/14`), headless `tst_solaris_qml` (`17/17`), static architectural isolation linter (`test_solaris_isolation.py`), and on-device `bench_solaris_144hz.py`.

## Completed in v0.4.0 – v0.5.0-pipa (Priliv 2.0 & PopkaLink)
- **RT touch & HWC2 compositor:** `SCHED_FIFO 15` `EvdevTouch` pinned to Gold CPU 4, `PalmRejector`, VSync `TouchResampler`, `125 Hz` `24.8` subpixel Wayland fling, `QSGRenderThread` `nice -8` + `EGL_CONTEXT_PRIORITY_HIGH_IMG`, persistent RHI shader cache, 7-mode VRR (`30–144 Hz`), UBWC, hardware Night Filter CTM, and zero-burn `HWC2_POWER_MODE_OFF`.
- **Smart Multitasking & Productivity:** Smart Split `35/50/65`, Drag-to-Split, App Pairs, 3 Workspaces, aspect-locked Floating PiP, Pin-in-RAM, `PerAppSceneProfile`, `xdg_activation_v1`, `OmniSpotlight`, `DropShelf`, offline `Screen Lens OCR`, docked/floating 3D Keyboard 2.0 + offline RU/EN voice, GPU `CameraRhiTexture` dual camera, and serialized Waydroid LXC freeze.
- **Two-way Windows 11 companion (`PopkaLink` & `win-mirror`):** Parsec VDD 2nd Windows 11 display + 48 kHz WASAPI audio + edge-crossing mouse/keyboard + `X25519`/`AES-256-GCM` Auth v2 + `PopkaTV` (`chrome-cast/`), plus 2.8K / 120 Hz reverse `win-mirror` over USB ADB / SSH / AES-128-GCM Wi-Fi UDP NACK.

## Completed in v0.2.0 – v0.3.0-pipa (Power, Thermal & Security)
- **Power, thermal & standby overhaul:** auto-discovered `policy*` tuned `ondemand` (`300/710/845 MHz` idle), UFS 3.1 `auto_hibern8`+`clkgate`, GPU `force_no_nap=0`, `quiet_therm` skin thermal governor (`39/42/45 °C`), 4 GB `zstd` ZRAM, 80% `night_charging` cap, dynamic `wake_lock` & opt-in `deep` suspend.
- **Travel security & VPN:** Home/Away/Auto `iptables`/`ip6tables` firewall (`device/pipa-mode`), SSID auto-switch + MAC randomization, DNS-leak-free TUN VPN (`device/pipa-vpn`), and optional Telegram Control Hub (`extras/tg-bot/`) + HMAC-SHA256 Windows LAN PC Agent (`extras/pc-agent/`).

## Near-Term (Solaris Phase 2 & Media Polish)
- **Solaris Phase 2 — Full Retirement of Legacy Adapters:**
  - Native `Popka.Design` rewrites for remaining embedded window adapters (`FilesV2`, `KeyboardV2`, `TermV2`, `PreviewV2`, `WebChromeV2`) and `org.freedesktop.portal.Settings` theme sync for Linux Wayland apps.
  - Automatic `themePolarity: "auto"` (sunrise/sunset / ambient light) and Wayland `xdg_wm_base.ping`/`pong` ANR detection.
- **Camera UX & media pipeline (`shell/apps/camera/`):**
  - Mux PulseAudio microphone input into MP4 H.264 video recordings (`ffmpeg` audio+video pipeline) and embed EXIF orientation metadata on JPEG capture.
- **CI & static analysis:**
  - Add `qmllint` and C++ header/syntax checks in GitHub Actions where Qt 6 packages are available on `ubuntu-latest`.

## Mid-Term
- **External display over USB-C DP-Alt (`card0-DP-1`):**
  - Move beyond connection detection (`Laptop Auto-Mode`) to dual-display / extended desktop output over USB-C HDMI/DisplayPort adapters.
- **Packaging & onboarding:**
  - Prebuilt `arm64` Ubuntu Touch 26.04 release tarballs / `.deb` packages and unsigned Windows 11 Mirror zip artifacts with checksums on GitHub Releases.
  - Runtime English/Russian UI localization toggle inside `SolarisSettingsSheet` without rebuilding.
  - Optional mDNS / zero-conf discovery for LAN pairing between tablet and Windows Mirror / PC Agent.

## Long-Term
- **Multi-tablet `SM8250` / Halium 13 portability:**
  - Abstract `shell/device_profile.cpp`, backlight paths, HWC2 quirks, and `device/shell-prepare` into declarative device profiles for other Snapdragon 870 / Halium 13 tablets (e.g., Lenovo Xiaoxin Pad Pro, Xiaomi Pad 5 / `nabu`).
- **Upstream collaboration:**
  - Share reusable Halium 13 `libcamera.so.1` offscreen EGL patterns, HWC2 multi-refresh enumeration, and Qt 6 Wayland tablet ergonomics with the broader Ubuntu Touch / UBports and mobile Linux communities.
