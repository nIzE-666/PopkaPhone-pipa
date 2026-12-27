# PopkaPhone for Xiaomi Pad 6 (`pipa`)

**English** · [Русский](README.ru.md)

[![CI](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml/badge.svg)](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nIzE-666/PopkaPhone-pipa?include_prereleases&label=Release)](https://github.com/nIzE-666/PopkaPhone-pipa/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Device: Xiaomi Pad 6 (pipa)](https://img.shields.io/badge/Device-Xiaomi%20Pad%206%20(pipa)-blue)](docs/PIPA.md)
[![OS: Ubuntu Touch 26.04 Halium 13](https://img.shields.io/badge/Base-Ubuntu%20Touch%2026.04%20%2F%20Halium%2013-orange)](docs/PIPA-INSTALL.en.md)

**A native Qt 6 / Wayland tablet Linux OS (**Solaris Monolith** default shell with rolling 60-second Boot-Crash Sentinel), Android-grade real-time touch & 144 Hz HWC2 compositor, modular dual-orientation widget HomeCanvas, Smart Split / PiP / Workspaces multitasking, AppSpaceSheet & DropShelf, Offline Screen Lens OCR, PopkaLink Windows 11 second-display & audio suite, 2.8K / 120 Hz reverse mirror, and GPU dual-camera stack for the Xiaomi Pad 6 (`pipa`, Qualcomm Snapdragon 870 / `SM8250`) — dual-booting Ubuntu Touch 26.04 LTS (Halium 13) on slot `_b` without wiping Android on slot `_a`.**

> Derived from [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone) (originally built for Google Pixel 5 / `redfin`, MIT) and expanded by **+88,000 lines across 448 files** (`v0.6.0-pipa`) into a fluid, daily-usable 11″ Linux tablet OS and two-way Windows 11 companion ecosystem.

![PopkaPhone v0.6.0-pipa on Xiaomi Pad 6: Solaris Monolith Day theme with modular widgets and Right Control Panel (VRR 48-144 Hz, VPN, PopkaLink, Parakeet STT, brightness & volume bars) at 2880x1800](docs/img/pipa-menu.jpg)

<sub>Captured live on a Xiaomi Pad 6 (`pipa`) running PopkaPhone `v0.6.0-pipa` (**Solaris Monolith**) on Ubuntu Touch 26.04 (Halium 13) at native 2880×1800 resolution: **Day** editorial polarity (`#EFEAE2`), modular `12×7` widget canvas (Clock, MPRIS Media, PopkaLink, Battery 42 °C / 144 Hz, Notes, 1-tap `Browser + Telegram` App Pair), and corner-triggered **Right Control Panel** (`Wi-Fi`, `Bluetooth`, `VPN`, `PopkaLink`, `Night/Day Theme`, `Parakeet STT RU/EN`, `pipa-mode`, `Power Profile`, `Night Warmth`, `Auto-Rotate`, `48–144 Hz` VRR selector, `Telegram Proxy`, and full-height brightness/volume bars).</sub>

---

## Live Screenshots (`v0.6.0-pipa` — Solaris Monolith)

![PopkaPhone Solaris Monolith Night HomeCanvas with 6 live widgets on Xiaomi Pad 6 at 2880x1800](docs/img/pipa-desktop.jpg)

<sub>**Solaris Monolith Night Polarity (`#0E1014`):** C++ `MonolithSurface` G2 squircle geometry with `monolith_rim` + `monolith_bg` RHI shaders, 6 live widgets (`Clock`, `MPRIS Media`, `PopkaLink`, `Battery & VRR`, `Notes`, `App Pair`), 30 Hz idle VRR (`0.0%` GPU, `0%` background Wayland SHM CPU burn), and instant `AppSpaceSheet` pill at the bottom edge.</sub>

| Day Editorial Polarity (`#EFEAE2`) + 6 Widgets | Night Control Panel & 7-Mode HWC2 VRR |
|---|---|
| ![Solaris Monolith Day theme with 6 modular widgets on Xiaomi Pad 6](docs/img/pipa-solaris-day.jpg) | ![Solaris Monolith Night Control Panel with VRR 48-144 Hz selector and vertical brightness/volume sliders](docs/img/pipa-solaris-control-night.jpg) |
| <sub>Warm paper-tone **Day** polarity (`#EFEAE2`) with high-contrast typography, automatic daylight warmth clamp, and matching `"solaris-light"` 33-key keyboard palette.</sub> | <sub>Accessible via `TopRight` or opt-in `BottomRight` diagonal corner swipe: instant toggles for Wi-Fi, BT, VPN, PopkaLink, Parakeet STT, `pipa-mode`, VRR (`48–144 Hz`), screenshot/OCR, Settings, and Power / One UI reboot menu.</sub> |

| `AppSpaceSheet` — Search, Calc, `> cmd` & App Grid | Native `SolarisSettingsSheet` (7 Sections) |
|---|---|
| ![Solaris Monolith AppSpaceSheet with universal search, category filters, Linux & Waydroid app grid](docs/img/pipa-spotlight.jpg) | ![Solaris Monolith native 7-section Settings sheet showing Display, Sound, 7-mode VRR 48-144 Hz and orientation](docs/img/pipa-settings.jpg) |
| <sub>Universal launcher & search sheet (`Super+Space` or bottom swipe): apps, open windows, files, math evaluator, `> shell` commands, category chips (`All / Recent / Linux / Waydroid`), pinned row, and long-press Split/Pin actions.</sub> | <sub>100% native `Popka.Design` 7-section Settings (`Network & VPN`, `Display & Sound`, `PopkaLink`, `Appearance`, `Battery`, `Input & Gestures`, `System`): Night/Day polarity, optional `LockScreen`, corner gestures, VRR, charge limits, and Per-App Scene Profiles.</sub> |

| `LeftContextPanel` — Notifications & DropShelf | Modular `12×7` / `7×12` Widget Editor |
|---|---|
| ![Solaris Monolith LeftContextPanel with Notifications, Do Not Disturb and DropShelf PC sync](docs/img/pipa-solaris-context.jpg) | ![Solaris Monolith HomeCanvas Edit Mode with WidgetPickerTray for 6 built-in widget types](docs/img/pipa-solaris-edit.jpg) |
| <sub>Triggered from `TopLeft` or `BottomLeft` corner swipe: grouped notifications with DND toggle + persistent multimedia **DropShelf** (async thumbnails, 64 MB quota, 1-tap PC pull/push sync).</sub> | <sub>Independent `12×7` landscape and `7×12` portrait grids (up to 16 widgets) with greedy portrait packing, collision-free drag/resize, atomic `0600` JSON + `.bak` recovery, and bottom `WidgetPickerTray`.</sub> |

---

## Why This Project Exists & Community Value

Mainline Linux on modern Qualcomm tablets (`SM8250` / `kona`) still lacks reliable camera, hardware video encode/decode, high-refresh display composition, and power management for everyday use. Meanwhile, Halium-based mobile Linux images provide vendor kernel and Android HAL access, but ship with phone-oriented shells not designed for 11″ 2880×1800 multi-window desktop workflows.

**`PopkaPhone-pipa` bridges that gap as an open MIT reference implementation:**
- **Solaris Monolith tablet shell (`shell/app/qml/shell_v2/`, `Popka.Design`) with Boot-Crash Sentinel:** default `pipa` tablet shell featuring Night (`#0E1014`) & Day (`#EFEAE2`) polarities, C++ `MonolithSurface` G2 squircle renderer (`QSGGeometryNode`) + RHI shaders (`monolith_rim`, `monolith_bg`, `nv12_rounded`), dual-orientation widget `HomeCanvas`, corner-ergonomic panels (`TopLeft`/`TopRight` `32%` zones keeping browser tab center 100% clear + opt-in bottom-corner diagonal gestures), `AppSpaceSheet`, native 7-section `SolarisSettingsSheet`, optional privacy-redacted `LockScreen`, read-only `org.naomi.DeskTest /probe ShellState()` SRE telemetry, and rolling 60-second **Boot-Crash Sentinel** (`solaris → tablet → legacy`).
- **Android-grade real-time touch & 144 Hz `SM8250` HWC2 compositor:** `SCHED_FIFO 15` `EvdevTouchReader` pinned to Gold **CPU 4** alongside `NVT-ts` IRQ (`0.1 px` precision, `EVIOCGRAB` tap-to-wake, 4-frame `EdgeDeferRing`), `PalmRejector`, VSync-locked `TouchResampler`, `LSQ2` velocity + `SplineOverScroller` + RK4 interruptible springs, `24.8` subpixel `125 Hz` Wayland fling scroll, `QSGRenderThread` at `nice -8` on Gold/Prime (`CPU 4–7`) with `EGL_CONTEXT_PRIORITY_HIGH_IMG`, persistent RHI shader cache, **hidden Wayland surface frame-callback throttling & buffer locking** (cutting hidden SHM apps from `88–92%` → `0%` CPU and idle GPU from `55.7%` → `0.0%`), **zero-allocation double-buffered 20.7 MB `ShmRhiTexture` upload slabs** (`guiPolishSyncMs` `8.2–9.3 ms` → `0.36–2.60 ms`), Early-Z `cutToOutline`, 7-mode HWC2 VRR (`30–144 Hz`), UBWC compression, hardware Night Filter CTM, and zero-burn `HWC2_POWER_MODE_OFF` standby.
- **Tablet multitasking & productivity:** Smart Split (`35:65 / 50:50 / 65:35`) with live resize snapshots, 1-tap & warm-resume **App Pairs**, **3 Workspaces (`1 · 2 · 3`)**, aspect-locked Floating PiP with corner snap & resize, Pin-in-RAM, contextual Predictive Back, `PerAppSceneProfile` (auto-matching late Wayland `app_id`/`title`), `xdg_activation_v1`, `DropShelf`, offline `Screen Lens OCR`, and docked/floating 3D Keyboard (`solaris-light` / `priliv`) + offline RU/EN Parakeet voice.
- **Two-way Windows 11 ↔ Linux tablet ecosystem (`PopkaLink` & `win-mirror`):** use the 11″ 2.8K tablet as a hardware-decoded, triple-buffered NV12, X25519 + AES-256-GCM encrypted **2nd Windows 11 display** with 48 kHz quad-speaker audio and seamless edge-crossing mouse/keyboard — or mirror PopkaPhone to Windows at up to `2880×1800` / `2160×1350 @ 120 fps` over USB ADB or AES-128-GCM Wi-Fi UDP NACK.
- **Standalone `libhybris` GPU dual-camera without Lomiri:** `shell/apps/camera/` (`naomi-camera`) drives Android Camera HAL (`libcamera.so.1`) via an offscreen null-platform EGL Pbuffer (`HYBRIS_EGLPLATFORM=null`) alongside `cameraservice-trust-stored` with persistent `CameraRhiTexture` zero-reallocation rendering, rear 13 MP + mirrored front 8 MP capture, zoom, tap-to-focus, torch, and `ffmpeg` H.264 video recording.
- **Non-destructive A/B dual-boot & native on-device builds:** runs Ubuntu Touch in an ext4 container on `/data` using slot `_b` while leaving Android intact on slot `_a`, with verified Boot Control 1.1/1.2 switching from both Linux (`naomi-pipa-slot-switch`) and Android (`tablet/boot-switch`) and `-O3 -mtune=cortex-a77` native builds on the Snapdragon 870.

---

## Measured Live Performance (`v0.6.0-pipa` on `pipa`)

Measured directly on Xiaomi Pad 6 (`pipa`, `2880×1800`, Ubuntu Touch 26.04) via `org.naomi.DeskTest /probe ShellState()` and `tools/tests/bench_solaris_144hz.py`:

| Metric | Before (`v0.5.0` / pre-perf) | After (`v0.6.0-pipa`) |
|---|---|---|
| Hidden Wayland SHM app (`telegram-desktop`, `keepAwake`) CPU at Home | `87.8–91.5%` | **`0%`** (`0` ticks / 2 s) |
| Adreno 650 GPU busy at Home (with live background Telegram) | `55.7%` | **`0.0%`** |
| Panel VRR at Home (with live background Telegram) | Locked `144 Hz` | **`30.0 Hz` idle** |
| Active Split View `guiPolishSyncMs` (2880×1800 SHM uploads) | `8.18–9.32 ms` | **`0.36–2.60 ms`** (`renderThread: 0.31 ms`) |
| `AppSpaceSheet` animation gate (`bench_solaris_144hz.py`) | — | **`144.0 Hz`**, `sync+render = 0.175 ms`, **`0` drops** |
| 5-cycle open/close memory GC drift | — | **`+0.61 MB`** (`227.68 → 228.29 MB`), `objects: 2 → 2` |

---

## What Changed vs. Upstream `PopaSpinka/PopkaPhone`

Upstream `PopkaPhone` (commit `25c1d6b`) targeted Google Pixel 5 (`redfin`, Snapdragon 765G, 90 Hz OLED, Ubuntu Touch 24.04) with a phone home screen and external Raspberry Pi / macOS desktop streaming. `PopkaPhone-pipa` transforms it into a self-contained 11″ tablet OS and Windows companion platform:

| Subsystem | Upstream `PopkaPhone` (Pixel 5) | `PopkaPhone-pipa` `v0.6.0-pipa` (Xiaomi Pad 6) |
|---|---|---|
| **Target hardware & OS** | Google Pixel 5 (`redfin`, SM7250), Ubuntu Touch 24.04, full wipe | Xiaomi Pad 6 (`pipa`, SM8250), Ubuntu Touch 26.04 LTS (Halium 13), non-destructive A/B dual-boot on `_b` |
| **Tablet Shell (`Solaris Monolith`)** | Phone portrait shell + external 1280×720 desktop | **Solaris Monolith** default shell (`shell_v2/SolarisShell.qml`, `Popka.Design`, C++ `MonolithSurface` + RHI shaders, Night & Day polarities, modular `12×7`/`7×12` 6-widget HomeCanvas, corner panels, `AppSpaceSheet`, 7-section `SolarisSettingsSheet`, optional `LockScreen`, rolling 60 s **Boot-Crash Sentinel** `solaris → tablet → legacy`, `ShellState()` SRE telemetry) + Smart Split (`35/50/65`), App Pairs, 3 Workspaces, Floating PiP, Pin-in-RAM, `PerAppSceneProfile`, `DropShelf`, offline `Screen Lens OCR`, 3D Keyboard + offline RU/EN voice, `xdg_activation_v1`, Waydroid LXC auto-freeze |
| **RT Touch, GPU & HWC2 Compositor** | Standard Qt touch input, 60/90 Hz OLED | `EvdevTouch` (`SCHED_FIFO 15` pinned to Gold **CPU 4**, `0.1 px`, `EVIOCGRAB` tap-to-wake, 4-frame `EdgeDeferRing`, `PalmRejector`, VSync `TouchResampler`, `LSQ2` + `SplineOverScroller`, `125 Hz` `24.8` Wayland fling), `QSGRenderThread` (`nice -8`, Gold/Prime `CPU 4–7`, `EGL_CONTEXT_PRIORITY_HIGH_IMG`, RHI shader cache), hidden Wayland frame-callback throttling + `bufferLocked`, double-buffered persistent `ShmRhiTexture` upload slabs, Early-Z `cutToOutline`, 7-mode HWC2 VRR (`30–144 Hz`), UBWC, hardware Night Filter CTM, zero-burn `HWC2_POWER_MODE_OFF` |
| **PopkaLink (Windows 2nd Display & Audio)** | Not implemented | Native Windows 11 host (`host/`): dynamic Parsec VDD virtual display (zero ghost monitors), DXGI + async MF HW HEVC/H.264, WASAPI 48 kHz audio to 4 speakers, edge-crossing mouse/keyboard + `Win+Alt+P`, X25519 + AES-256-GCM Auth v2 HMAC, PopkaTV (`chrome-cast/` MV3); tablet Qualcomm HW HEVC triple-buffered NV12 receiver (`shell/display_rx/`) over USB (`adb :47201`) & Wi-Fi UDP (`:47200`, gap-NACK) |
| **Reverse Mirror (`pipa → PC`)** | macOS Electron viewer only | Cross-platform Windows 11 & macOS Electron client (`mirror/`, `tools/mirror_win.py`): Kona Venus `2880×1800` / `2160×1350 @ 120 fps` Full Range HEVC/H.264, Catmull-Rom + FidelityFX CAS + IGN WebGL2 renderer (HiDPI 1:1 & 10-bit HEVC), USB ADB + SSH TCP + AES-128-GCM Wi-Fi UDP (`:8480`) selective gap-NACK with auto-fallback |
| **Native GPU Camera** | Not implemented | C++/QML `naomi-camera` (`shell/apps/camera/`): rear 13 MP + mirrored front 8 MP via `libhybris` `libcamera.so.1`, persistent `CameraRhiTexture` GPU viewfinder, zoom, tap-to-focus, flash/torch, MP4 recording (`ffmpeg`), headless `--snap`/`--torch` CLI |
| **SM8250 Power, Thermals & Tuning** | Pixel SM7250 `policy0/6/7`, Google charger nodes | Auto-discovered `policy*` tuned `ondemand` (`300/710/845 MHz` idle), cpuset & IRQ affinity (`KGSL→CPU1`, `MDSS→CPU2`, `NVT-ts→CPU4`, `WLAN_CE→CPU0–3`), UFS 3.1 `auto_hibern8`+`clkgate`, Adreno 650 `force_no_nap=0`, `quiet_therm` skin thermal governor (`39/42/45 °C`), `Эконом / Баланс / Максимум` profiles, dynamic `wake_lock`/opt-in `deep` sleep, 4 GB `zstd` ZRAM, 80% `night_charging` cap |
| **Travel Security & VPN** | None | Home/Away/Auto `iptables`/`ip6tables` firewall (`device/pipa-mode`, home-LAN UDP `8480`/`47200`), NM SSID auto-switch + Wi-Fi scan MAC randomization, and DNS-leak-free TUN VPN (`device/pipa-vpn`, DoH + NTP bypass) |
| **Companion Ecosystem** | None | Optional self-hosted Telegram Control Hub (`extras/tg-bot/`, 21 commands, `/pair` lockout, `/mode`, `/term`, `/cam`, `/clip`, LAN DLNA server) & zero-dependency HMAC-SHA256 signed Windows LAN PC Agent (`extras/pc-agent/pc_agent.py`) |
| **Automated Tests & CI** | Manual device benchmarks | **86 Python & C++ harness tests** (`tools/tests/`) + **15 Node Mirror tests** (`mirror/tests/`) in GitHub Actions CI + **31 native ARM64 QtTest/QuickTest tests** (`shell/tests/`) & on-device `bench_solaris_144hz.py` |

---

## System Architecture

```mermaid
flowchart TD
    BL["Unlocked Bootloader (A/B Slots)"]
    SLOTA["Slot _a: Stock / Custom Android (untouched)"]
    SLOTB["Slot _b: Ubuntu Touch 26.04 LTS (Halium 13, Kernel 4.19 SM8250)"]
    BL --> SLOTA
    BL --> SLOTB

    subgraph HAL["Android Vendor Container (LXC) + libhybris"]
        HWC["HWC2 Display HAL (1800x2880, 7-mode VRR 30-144 Hz, UBWC, CTM, zero-burn OFF)"]
        CAM["Camera HAL (libcamera.so.1 + cameraservice-trust-stored)"]
        VENUS["Venus V4L2 Encoder (/dev/video33) + Qualcomm HW HEVC Decoder"]
        BOOTCTL["Boot Control 1.1/1.2 + Audio / Power / Sensors"]
    end

    SLOTB --> HAL

    subgraph CORE["PopkaPhone Core Services"]
        PREP["device/shell-prepare (SM8250 ondemand, cpuset & IRQ affinity, 4 GB zstd ZRAM)"]
        NAOMID["naomid (D-Bus daemon: perf profiles, quiet_therm, 80% charge cap, Wi-Fi/BT, slot-switch)"]
        SHELL["naomi-shell (Qt 6 + QtWayland, Solaris Monolith default + Boot-Crash Sentinel, MonolithSurface G2 RHI, EvdevTouch CPU4 FIFO15, hidden-surface throttling, SHM slabs, PerAppProfiles, xdg-activation-v1)"]
    end

    HAL --> NAOMID
    HAL --> SHELL
    PREP --> SLOTB

    subgraph APPS["Wayland Apps, Productivity & Two-Way Companion Stack"]
        NATIVE["naomi-web · naomi-term (kinetic fling) · naomi-camera (GPU RHI) · naomi-game · Linux .desktop · Waydroid (auto-freeze)"]
        PROD["HomeCanvas 6 Widgets · AppSpaceSheet · DropShelf · LockScreen · Offline Screen Lens OCR · 3D Keyboard"]
        LINK["PopkaLink Host on Windows 11 (Parsec VDD 2nd Display, WASAPI 48 kHz, Shared Input, PopkaTV, X25519/AES-GCM)"]
        MIRROR["win-mirror on Windows 11 / macOS (2.8K / 120 Hz WebGL2 CAS, USB ADB / SSH / AES-GCM Wi-Fi UDP NACK)"]
        COMP["Optional: Telegram Control Hub (extras/tg-bot) + HMAC-SHA256 Windows LAN PC Agent (extras/pc-agent)"]
    end

    SHELL --> NATIVE
    SHELL --> PROD
    LINK <-->|"USB adb :47201 / Wi-Fi UDP :47200"| SHELL
    VENUS -->|"USB ADB / SSH / Wi-Fi UDP :8480"| MIRROR
    NAOMID --> COMP
```

---

## Hardware Support Matrix (Xiaomi Pad 6 `pipa`)

Verified live on Ubuntu Touch 26.04 LTS (`utnext/arm64/android9plus/daily`), Halium 13 (`thespider2/ubuntu-touch-xiaomi-pipa` v0.2.0, kernel 4.19 `aymanrgab/linux-android-xiaomi-pipa`), vendor Android 13:

| Component | Status | Notes |
|---|---|---|
| 11″ IPS Display (`2880×1800`) | Working | Native HWC2 `CLIENT` target, 7-mode VRR (`30/48/50/60/90/120/144 Hz`, adaptive `144→30 Hz` + persisted base Hz & per-app Hz override), UBWC, hardware Night Filter CTM (with daylight clamp), zero-burn `HWC2_POWER_MODE_OFF`, auto-brightness + `4-0011` backlight |
| Touchscreen, Gestures & Rotation | Working | `EvdevTouch` `SCHED_FIFO 15` pinned to Gold **CPU 4** (`0.1 px`, 4-frame `EdgeDeferRing`, `PalmRejector`, VSync `TouchResampler`, `EVIOCGRAB` tap-to-wake), `TopLeft`/`TopRight` + opt-in bottom-corner gestures, `125 Hz` subpixel Wayland fling + per-app scroll multiplier, Predictive Back, `sensorfwd` 4-way auto-rotate + lock |
| GPU Adreno 650 (EGL/GLES3) | Working | `QSGRenderThread` (`nice -8`, Gold/Prime `CPU 4–7`, `EGL_CONTEXT_PRIORITY_HIGH_IMG`), persistent RHI shader cache, custom `monolith_rim`/`monolith_bg`/`nv12_rounded` `.qsb` shaders, double-buffered zero-alloc `ShmRhiTexture` slabs, hidden-surface throttling (`0.0%` idle GPU), Early-Z `cutToOutline`, `force_no_nap=0` (`150 MHz` idle) |
| CPU Snapdragon 870 (`SM8250`) | Working | Tuned `ondemand` (`300/710/845 MHz` idle), cpuset & IRQ affinity (`KGSL/MDSS/NVT-ts/WLAN_CE`), `quiet_therm` skin governor (`39/42/45 °C`), 4 GB `zstd` ZRAM, dynamic `wake_lock` & opt-in `deep` sleep |
| Quad Speakers (Aqstic WCD938x) | Working | PulseAudio Droid HAL at 48 kHz (`avoid-resampling=yes`) + live WASAPI Windows audio streaming via PopkaLink |
| Wi-Fi (`wlp1s0`) & Bluetooth | Working | NetworkManager `wlp1s0` (Home/Away firewall + MAC scan randomization), BlueZ keyboards, mice, audio, gamepads, and interactive 4-arg PIN/passkey pairing UI |
| Rear 13 MP & Front 8 MP Cameras | Working | `naomi-camera` via `libhybris` `libcamera.so.1` + `cameraservice-trust-stored`; persistent GPU `CameraRhiTexture` viewfinder, mirrored front selfies, zoom, autofocus, flash/torch, MP4 recording (`ffmpeg`) |
| Battery & 80% Charge Limit | Working | Live telemetry via `naomid` (signed `currentMa` normalized) + hardware `night_charging` 80% cap in Settings → Battery |
| A/B Dual-Boot (`_a` ↔ `_b`) | Working | Non-destructive switch from Solaris Power Menu (`naomi-pipa-slot-switch`) and Android app/QS tile (`tablet/boot-switch`) |
| Waydroid (Android 13) | Working | Windowed inside `naomi-shell` with debounced geometry resize, serialized background LXC freeze/unfreeze + 10-minute idle auto-stop |
| Hardware Video Encode & Decode | Working | Kona Venus `/dev/video33` 2.8K / 120 fps HEVC/H.264 encode (`pipa → win-mirror`) + Qualcomm GStreamer HW HEVC triple-buffered NV12 decode (`amcviddec`) for PopkaLink Windows 2nd Display |
| USB-C DP-Alt External Display | Partial | `card0-DP-1` connection detection and laptop auto-mode implemented; full multi-head DRM output is on the roadmap |

---

## Quick Start & Recovery

Read the complete step-by-step guides (including mandatory slot `_a` backup, Ubuntu Touch `_b` base setup, `devroot` native build, camera activation, PopkaLink / Windows Mirror setup, and fastboot recovery):

- **English:** **[docs/PIPA-INSTALL.en.md](docs/PIPA-INSTALL.en.md)**
- **Русский:** **[docs/PIPA-INSTALL.md](docs/PIPA-INSTALL.md)**
- **Hardware, Solaris Monolith & Architecture Reference:** **[docs/PIPA.md](docs/PIPA.md)** · **[docs/designs/solaris-monolith-ui-rewrite.md](docs/designs/solaris-monolith-ui-rewrite.md)**
- **Windows 11 Mirror & PopkaLink Guide:** **[docs/WINDOWS-MIRROR.md](docs/WINDOWS-MIRROR.md)**

Summary of the native build & install flow once Ubuntu Touch 26.04 is running on slot `_b` with SSH access:

```sh
# 1. Verify device model (pipa), OS (Ubuntu Touch 26.04 arm64), and active slot (_b)
python3 tools/pipa.py check --ssh <TABLET_IP>

# 2. Stage source tarball and build natively on the Snapdragon 870 (-O3 -mtune=cortex-a77, ~2-3 min)
python3 tools/pipa.py stage --ssh <TABLET_IP>
# (First time only on tablet: sudo sh ~/naomi/src/pipa-<SHA>/device/devroot.sh create && ... packages)
python3 tools/pipa.py build --ssh <TABLET_IP> --jobs 4
```

Then on the tablet:

```sh
ln -sfnT /home/phablet/naomi/build-pipa-<SHA> /home/phablet/naomi/build
sudo sh /home/phablet/naomi/src/pipa-<SHA>/device/install-shell.sh install
sudo systemctl mask lightdm.service
sudo systemctl enable --now naomid.service naomi-shell.service
```

> **Shell mode & automatic rollback:** **Solaris Monolith** (`NAOMI_SHELL_MODE=solaris`) is the default tablet shell out of the box, protected by the rolling 60-second **Boot-Crash Sentinel** (`2` unclean exits → `tablet`, `≥3` → `legacy`). You can explicitly pin `NAOMI_SHELL_MODE=tablet` (Priliv 2.0) or `NAOMI_SHELL_MODE=legacy` (classic desktop) in `~/naomi/shell.env` at any time.

**Emergency rollback to Android (slot `_a`):**

```sh
fastboot set_active a
fastboot reboot
```

---

## Testing & Continuous Integration

Host-side Python unit tests, C++ unit harnesses (for display geometry, RT touch & subpixel fling math, keyboard logic, WebAuth UA filtering, and Solaris static architectural isolation), and Electron Mirror tests run automatically in **[GitHub Actions CI](.github/workflows/ci.yml)** on both Linux and Windows:

```sh
# Install optional bot test dependencies (required for extras/tg-bot test suite)
python3 -m pip install -r extras/tg-bot/requirements.txt

# Run all 86 Python, C++ harness & Solaris isolation tests
python3 -m unittest discover -s tools/tests -v

# Run all 15 Windows/macOS Mirror tests (Node.js 20+)
node --test mirror/tests/keyboard.test.js mirror/tests/stream.test.js

# On-device ARM64 QtTest + QuickTest (31 tests inside devroot: -DNAOMI_BUILD_TESTS=ON)
#   ctest --output-on-failure -V
# On-device 144 Hz Solaris Monolith live benchmark gate:
python3 tools/tests/bench_solaris_144hz.py --ssh <TABLET_IP>
```

> Full Qt 6 / `libhybris` / HWC2 binary compilation targets `arm64` Ubuntu Touch `devroot` on the device because it links against Halium vendor headers and UBports Qt 6.10.2 private APIs.

---

## Repository Layout

| Path | Description |
|---|---|
| `shell/` | Qt 6 / C++ / QML tablet OS shell: **Solaris Monolith default UI (`app/qml/shell_v2/`, `ui/Popka/Design/`, `app/shaders/monolith_rim.*`)**, Priliv 2.0 fallback (`app/qml/tablet/`, `ui/Popka/Ui/`), **RT touch pipeline (`touch/`)**, **MonolithSurface / WidgetLayout / AppCatalog / SolarisSettings / Smart Split / Workspaces / Per-App Profiles / OmniSearch / DropShelf (`compositor/`)**, **`xdg_activation_v1` (`app/xdg_activation.*`)**, **PopkaLink second-display & triple-buffered NV12 receiver (`display_rx/`)**, HWC2 VRR backend (`display/`), hardware daemon (`naomid/`), browser (`apps/web/`), kinetic terminal (`term/`), **native GPU dual-camera (`apps/camera/`)**, libretro launcher (`apps/game/`), 3D keyboard & offline RU/EN voice (`input/`), Venus stream (`stream/`), native ARM64 QtTest/QuickTest suite (`tests/`) |
| `host/` | Native Windows 11 **PopkaLink Host** (C++20 / Win32): dynamic Parsec VDD virtual display, DXGI + async MF HW HEVC/H.264 encoder, WASAPI 48 kHz audio sender, edge-crossing mouse/keyboard + `Win+Alt+P`, X25519 + AES-256-GCM Auth v2 HMAC, local `CastServer` |
| `mirror/` | Electron Mirror client for Windows 11 & macOS (`build-win.ps1`, 2.8K/120 Hz WebCodecs + WebGL2 CAS renderer, AES-128-GCM Wi-Fi UDP NACK, `mirror/tests/`) |
| `chrome-cast/` | **PopkaTV** MV3 browser extension for one-click YouTube & web video casting to PopkaPhone |
| `device/` | On-device scripts & configs: `shell-prepare` (SM8250 `ondemand`, cpuset/IRQ affinity & 4 GB ZRAM), `install-shell.sh`, `devroot.sh`, `pipa-mode` + `pipa-firewall.service` + `95-pipa-mode` + `zz-pipa-security.conf` (Home/Away/Auto firewall + home-LAN UDP `8480`/`47200` + MAC randomization), `pipa-vpn` (DNS-leak-free TUN VPN), `91-pipa-audio-jack.rules`, `naomi-camera`, `naomi-pipa-slot-switch`, `naomi-telegram`, `naomi-deepseek` |
| `tablet/boot-switch/` | Minimal Android app & Quick Settings tile to reboot safely from Android (`_a`) into Ubuntu Touch (`_b`) |
| `extras/tg-bot/` | Optional self-hosted Telegram Control Hub (`aiogram 3`, 21 commands, `/pair` lockout, `/mode`, `/term`, `/cam`, `/clip`, LAN DLNA server) |
| `extras/pc-agent/` | Optional zero-dependency HMAC-SHA256 signed Windows LAN PC companion agent (`pc_agent.py`, RFC1918 guard) |
| `tools/` | Host CLI tools (`pipa.py`, `mirror_win.py`), 86 automated Python/C++ tests, and `bench_solaris_144hz.py` (`tools/tests/`) |
| `docs/` | Installation guides (`PIPA-INSTALL.en.md`, `PIPA-INSTALL.md`), deep SM8250 & Solaris reference (`PIPA.md`, `designs/solaris-monolith-ui-rewrite.md`), Windows Mirror guide (`WINDOWS-MIRROR.md`), and live screenshots (`docs/img/`) |

---

## Roadmap & Contributing

- See **[ROADMAP.md](ROADMAP.md)** for completed milestones and upcoming Solaris Phase 2 / external display / packaging plans.
- See **[CHANGELOG.md](CHANGELOG.md)** for full release history (`v0.1.0-pipa` → `v0.6.0-pipa`).
- See **[CONTRIBUTING.md](CONTRIBUTING.md)** for development workflow, testing requirements, privacy rules, and PR guidelines.

---

## License & Attribution

- Project code is licensed under the **[MIT License](LICENSE)** (`Copyright (c) 2026 Popka` and `Copyright (c) 2026 nIzE-666`).
- Upstream foundation: **[PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone)** (MIT).
- Ubuntu Touch base port for Xiaomi Pad 6: **[thespider2/ubuntu-touch-xiaomi-pipa](https://github.com/thespider2/ubuntu-touch-xiaomi-pipa)** and kernel **[aymanrgab/linux-android-xiaomi-pipa](https://github.com/aymanrgab/linux-android-xiaomi-pipa)**.
- Full third-party notices and component licenses: **[THIRD-PARTY.md](THIRD-PARTY.md)**. No proprietary firmware images, ROMs, fonts, or personal credentials are stored in this repository.
