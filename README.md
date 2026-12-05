# PopkaPhone for Xiaomi Pad 6 (`pipa`)

**English** · [Русский](README.ru.md)

[![CI](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml/badge.svg)](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nIzE-666/PopkaPhone-pipa?include_prereleases&label=Release)](https://github.com/nIzE-666/PopkaPhone-pipa/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Device: Xiaomi Pad 6 (pipa)](https://img.shields.io/badge/Device-Xiaomi%20Pad%206%20(pipa)-blue)](docs/PIPA.md)
[![OS: Ubuntu Touch 26.04 Halium 13](https://img.shields.io/badge/Base-Ubuntu%20Touch%2026.04%20%2F%20Halium%2013-orange)](docs/PIPA-INSTALL.en.md)

**A native Qt 6 / Wayland tablet Linux desktop (**Priliv** shell), Android-grade real-time touch & HWC2 compositor, PopkaLink Windows 11 second-display & audio suite, 2.8K / 120 Hz reverse mirror, and dual-camera stack for the Xiaomi Pad 6 (`pipa`, Qualcomm Snapdragon 870 / `SM8250`) — dual-booting Ubuntu Touch 26.04 LTS (Halium 13) on slot `_b` without wiping Android on slot `_a`.**

> Derived from [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone) (originally built for Google Pixel 5 / `redfin`, MIT) and expanded by **+54,699 / −2,453 lines across 318 files** (`v0.4.0-pipa`) into a daily-usable 11″ Linux tablet desktop and two-way Windows 11 companion ecosystem.

![PopkaPhone v0.4.0-pipa on Xiaomi Pad 6: Priliv tablet shell with Control Center, live telemetry dashboard, and floating glass dock at 2880x1800](docs/img/pipa-menu.jpg)

<sub>Captured live on a Xiaomi Pad 6 (`pipa`) running PopkaPhone `v0.4.0-pipa` on Ubuntu Touch 26.04 (Halium 13) at native 2880×1800 resolution: **Priliv** dark twilight glass shell, live telemetry cards (charge, board temp, VRR profile, Home/Away firewall, storage), Control Center (`Wi-Fi`, `Bluetooth`, `VPN`, `Home/Away Mode`, `Balance 120→30 Hz`, `PopkaLink`, brightness/volume sliders, one-tap One UI slot switch), and floating dock.</sub>

---

## Live Screenshots (`v0.4.0-pipa` — Priliv Shell)

![PopkaPhone Priliv Home Dashboard on Xiaomi Pad 6 at 2880x1800](docs/img/pipa-desktop.jpg)

<sub>**Priliv Home Dashboard:** minimal twilight wallpaper, large clock, live battery/board-temperature/VRR status card, network & storage summary, and floating glass dock (`App Drawer`, `Files`, `Web`, `Telegram`, `Media`, `Camera`, `Settings`, `Recents`).</sub>

| Modular Settings — Display, Audio & 7-Mode HWC2 VRR | PopkaLink — Windows 11 2nd Display, Audio & Mirror |
|---|---|
| ![Priliv Modular Settings: Display, 4 speakers, Night Filter, and 30-144 Hz HWC2 VRR chips](docs/img/pipa-settings.jpg) | ![Priliv PopkaLink Settings: Windows 2nd Display, 48 kHz 4-speaker audio, live win-mirror stream, and shared clipboard](docs/img/pipa-popkalink.jpg) |
| <sub>7-section tablet Settings: `2880×1800` brightness + auto-brightness, 4-speaker volume, hardware CTM Night Filter, all 7 HWC2 VRR modes (`30 / 48 / 50 / 60 / 90 / 120 / 144 Hz`), and 4-way rotation.</sub> | <sub>Unified PC link controls: PopkaLink Windows 2nd monitor (`USB adb :47201` / `Wi-Fi UDP :47200`), 48 kHz PC audio to quad speakers, live `pipa → PC (win-mirror)` indicator, and shared clipboard.</sub> |

---

## Why This Project Exists & Community Value

Mainline Linux on modern Qualcomm tablets (`SM8250` / `kona`) still lacks reliable camera, hardware video encode/decode, high-refresh display composition, and power management for everyday use. Meanwhile, Halium-based mobile Linux images provide vendor kernel and Android HAL access, but ship with phone-oriented shells not designed for 11″ 2880×1800 multi-window desktop workflows.

**`PopkaPhone-pipa` bridges that gap as an open MIT reference implementation:**
- **Android-grade real-time touch & `SM8250` HWC2 pipeline:** `SCHED_FIFO 15` `EvdevTouchReader` (`0.1 px` precision, `EVIOCGRAB` tap-to-wake), palm rejection, VSync touch resampling, `LSQ2` velocity + `SplineOverScroller` + RK4 interruptible springs, `24.8` subpixel `125 Hz` Wayland fling scroll, direct `libhybris` HWC2 linear `CLIENT`-target rendering (`1800×2880` rotated in scene space), 7-mode HWC2 VRR (`30–144 Hz`), UBWC compression, hardware Night Filter CTM, and real `HWC2_POWER_MODE_OFF` screen suspend.
- **Two-way Windows 11 ↔ Linux tablet ecosystem (`PopkaLink` & `win-mirror`):** use the 11″ 2.8K tablet as a hardware-decoded, X25519 + AES-256-GCM encrypted **2nd Windows 11 display** with 48 kHz quad-speaker audio and seamless edge-crossing mouse/keyboard — or mirror PopkaPhone to Windows at up to `2880×1800` / `2160×1350 @ 120 fps` over USB ADB or Wi-Fi UDP NACK.
- **Standalone `libhybris` dual-camera architecture without Lomiri:** `shell/apps/camera/` (`naomi-camera`) drives Android Camera HAL (`libcamera.so.1`) via an offscreen null-platform EGL Pbuffer (`HYBRIS_EGLPLATFORM=null`) alongside `cameraservice-trust-stored`, supporting both rear (13 MP) and front (8 MP) sensors, zoom, tap-to-focus, torch, and `ffmpeg` H.264 video recording.
- **Non-destructive A/B dual-boot & native on-device builds:** runs Ubuntu Touch in an ext4 container on `/data` using slot `_b` while leaving Android intact on slot `_a`, with verified Boot Control 1.1/1.2 switching from both Linux (`naomi-pipa-slot-switch`) and Android (`tablet/boot-switch`) and `-O3 -mtune=cortex-a77` native builds on the Snapdragon 870.

---

## What Changed vs. Upstream `PopaSpinka/PopkaPhone`

Upstream `PopkaPhone` (commit `25c1d6b`) targeted Google Pixel 5 (`redfin`, Snapdragon 765G, 90 Hz OLED, Ubuntu Touch 24.04) with a phone home screen and external Raspberry Pi / macOS desktop streaming. `PopkaPhone-pipa` transforms it into a self-contained 11″ tablet OS and Windows companion platform:

| Subsystem | Upstream `PopkaPhone` (Pixel 5) | `PopkaPhone-pipa` `v0.4.0-pipa` (Xiaomi Pad 6) |
|---|---|---|
| **Target hardware & OS** | Google Pixel 5 (`redfin`, SM7250), Ubuntu Touch 24.04, full wipe | Xiaomi Pad 6 (`pipa`, SM8250), Ubuntu Touch 26.04 LTS (Halium 13), non-destructive A/B dual-boot on `_b` |
| **Tablet Shell & UX (`Priliv`)** | Phone portrait shell + external 1280×720 desktop | New **Priliv** dark twilight glass tablet shell (`TabletShell.qml`, `Popka.Ui`, fallback `NAOMI_SHELL_MODE=legacy`): Home dashboard, floating glass dock, Control Center, 7 modular Settings pages, Split-Screen + Floating PiP (`TabletWindowManager` with per-app `cgroup.freeze`), Recents, `.desktop` App Drawer, offline RU+EN voice dictation + 3 keyboard themes (`Amber`/`Neon`/`Stealth`), BT PIN/passkey UI, auto-brightness, gamepad auto-mode |
| **RT Touch & HWC2 Compositor** | Standard Qt touch input, 60/90 Hz OLED | `shell/touch/` RT pipeline (`EvdevTouchReader` `SCHED_FIFO 15` `0.1 px`, `EVIOCGRAB` tap-to-wake, `PalmRejector`, VSync `TouchResampler`, `LSQ2` velocity, `SplineOverScroller`, `24.8` subpixel `125 Hz` Wayland fling), `SpringEngine` RK4 springs, 7-mode HWC2 VRR (`30/48/50/60/90/120/144 Hz`, adaptive `120→30 Hz`), UBWC, hardware Night Filter CTM, real `HWC2_POWER_MODE_OFF` |
| **PopkaLink (Windows 2nd Display & Audio)** | Not implemented | Native Windows 11 host (`host/`): Parsec VDD virtual display (zero ghost monitors), DXGI + async MF HW HEVC/H.264, WASAPI 48 kHz audio to 4 speakers, edge-crossing mouse/keyboard + `Win+Alt+P`, X25519 + AES-256-GCM Auth v2 HMAC, PopkaTV local/YouTube cast (`chrome-cast/`); tablet Qualcomm HW HEVC receiver (`shell/display_rx/`) over USB (`adb :47201`) & Wi-Fi UDP (`:47200`) |
| **Reverse Mirror (`pipa → PC`)** | macOS Electron viewer only | Cross-platform Windows 11 & macOS Electron client (`mirror/`, `tools/mirror_win.py`): Kona Venus `2880×1800` / `2160×1350 @ 120 fps` Full Range HEVC/H.264, Catmull-Rom + FidelityFX CAS + IGN WebGL2 renderer (HiDPI 1:1 & 10-bit HEVC), USB ADB + SSH TCP + optional Wi-Fi UDP (`:8480`) selective NACK with auto-fallback |
| **Native Camera** | Not implemented | C++/QML `naomi-camera` (`shell/apps/camera/`): rear 13 MP + front 8 MP via `libhybris` `libcamera.so.1`, zoom, tap-to-focus, flash/torch, MP4 recording (`ffmpeg`), headless `--snap`/`--torch` CLI |
| **SM8250 Power, Thermals & Tuning** | Pixel SM7250 `policy0/6/7`, Google charger nodes | Auto-discovered `policy*` tuned `ondemand` (`300/710/845 MHz` idle), cpuset & IRQ affinity (`KGSL→CPU1`, `MDSS→CPU2`, `NVT-ts→CPU3`), UFS 3.1 `auto_hibern8`+`clkgate`, Adreno 650 `force_no_nap=0`, `quiet_therm` skin thermal governor (`39/42/45 °C`), `Эконом / Баланс / Максимум` profiles, dynamic `wake_lock`/opt-in `deep` sleep, 4 GB `zstd` ZRAM, 80% `night_charging` cap |
| **Travel Security & VPN** | None | Home/Away/Auto `iptables`/`ip6tables` firewall (`device/pipa-mode`, home-LAN UDP `8480`/`47200`), NM SSID auto-switch + Wi-Fi scan MAC randomization, and DNS-leak-free TUN VPN (`device/pipa-vpn`, DoH + NTP bypass) |
| **Companion Ecosystem** | None | Optional self-hosted Telegram Control Hub (`extras/tg-bot/`, 21 commands, `/mode`, `/term`, `/cam`, `/clip`, LAN DLNA server) & zero-dependency Windows LAN PC Agent (`extras/pc-agent/pc_agent.py`) |
| **Automated Tests & CI** | Manual device benchmarks | **108 Python & C++ harness unit tests** (`tools/tests/`) + **13 Node Mirror tests** (`mirror/tests/`) running automatically on Linux & Windows in GitHub Actions CI |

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
        HWC["HWC2 Display HAL (1800x2880, 7-mode VRR 30-144 Hz, UBWC, CTM)"]
        CAM["Camera HAL (libcamera.so.1 + cameraservice-trust-stored)"]
        VENUS["Venus V4L2 Encoder (/dev/video33) + Qualcomm HW HEVC Decoder"]
        BOOTCTL["Boot Control 1.1/1.2 + Audio / Power / Sensors"]
    end

    SLOTB --> HAL

    subgraph CORE["PopkaPhone Core Services"]
        PREP["device/shell-prepare (SM8250 ondemand, IRQ affinity, 4 GB zstd ZRAM)"]
        NAOMID["naomid (D-Bus daemon: perf profiles, quiet_therm, 80% charge cap, Wi-Fi/BT, slot-switch)"]
        SHELL["naomi-shell (Qt 6 + QtWayland, Priliv UI, SCHED_FIFO 15 RT Touch, TabletWindowManager, DisplayReceiver)"]
    end

    HAL --> NAOMID
    HAL --> SHELL
    PREP --> SLOTB

    subgraph APPS["Wayland Apps & Two-Way Companion Stack"]
        NATIVE["naomi-web · naomi-term · naomi-camera (13MP/8MP) · naomi-game · Linux .desktop apps · Waydroid"]
        LINK["PopkaLink Host on Windows 11 (Parsec VDD 2nd Display, WASAPI 48 kHz, Shared Input, PopkaTV, X25519/AES-GCM)"]
        MIRROR["win-mirror on Windows 11 / macOS (2.8K / 120 Hz WebGL2 CAS, USB ADB / SSH / Wi-Fi UDP NACK)"]
        COMP["Optional: Telegram Control Hub (extras/tg-bot) + Windows LAN PC Agent (extras/pc-agent)"]
    end

    SHELL --> NATIVE
    LINK <-->|"USB adb :47201 / Wi-Fi UDP :47200"| SHELL
    VENUS -->|"USB ADB / SSH / Wi-Fi UDP :8480"| MIRROR
    NAOMID --> COMP
```

---

## Hardware Support Matrix (Xiaomi Pad 6 `pipa`)

Verified live on Ubuntu Touch 26.04 LTS (`utnext/arm64/android9plus/daily`), Halium 13 (`thespider2/ubuntu-touch-xiaomi-pipa` v0.2.0, kernel 4.19 `aymanrgab/linux-android-xiaomi-pipa`), vendor Android 13:

| Component | Status | Notes |
|---|---|---|
| 11″ IPS Display (`2880×1800`) | Working | Native HWC2 `CLIENT` target, 7-mode VRR (`30/48/50/60/90/120/144 Hz`, adaptive `120→30 Hz`), UBWC, hardware Night Filter CTM, real `HWC2_POWER_MODE_OFF`, auto-brightness + `4-0011` backlight |
| Touchscreen, Gestures & Rotation | Working | `SCHED_FIFO 15` `EvdevTouchReader` (`0.1 px`, palm rejection, VSync resampling, tap-to-wake with `EVIOCGRAB`), `125 Hz` subpixel Wayland fling, `sensorfwd` 4-way auto-rotate + lock |
| GPU Adreno 650 (EGL/GLES3) | Working | Hardware-accelerated Priliv shell, `naomi-web`, Waydroid, and video playback (`force_no_nap=0`, `150 MHz` idle) |
| CPU Snapdragon 870 (`SM8250`) | Working | Tuned `ondemand` (`300/710/845 MHz` idle), IRQ affinity (`KGSL/MDSS/NVT-ts`), `quiet_therm` skin governor (`39/42/45 °C`), 4 GB `zstd` ZRAM, dynamic `wake_lock` & opt-in `deep` sleep |
| Quad Speakers (Aqstic WCD938x) | Working | PulseAudio Droid HAL at 48 kHz (`avoid-resampling=yes`) + live WASAPI Windows audio streaming via PopkaLink |
| Wi-Fi (`wlp1s0`) & Bluetooth | Working | NetworkManager `wlp1s0` (Home/Away firewall + MAC scan randomization), BlueZ keyboards, mice, audio, gamepads, and interactive PIN/passkey pairing UI |
| Rear 13 MP & Front 8 MP Cameras | Working | `naomi-camera` via `libhybris` `libcamera.so.1` + `cameraservice-trust-stored`; JPEG capture, zoom, autofocus, flash/torch, MP4 recording (`ffmpeg`) |
| Battery & 80% Charge Limit | Working | Live telemetry via `naomid` + hardware `night_charging` 80% cap in Settings → Battery |
| A/B Dual-Boot (`_a` ↔ `_b`) | Working | Non-destructive switch from Priliv Control Center (`naomi-pipa-slot-switch`) and Android app/QS tile (`tablet/boot-switch`) |
| Waydroid (Android 13) | Working | Runs windowed inside `naomi-shell` with 10-minute idle auto-stop |
| Hardware Video Encode & Decode | Working | Kona Venus `/dev/video33` 2.8K / 120 fps HEVC/H.264 encode (`pipa → win-mirror`) + Qualcomm GStreamer HW HEVC decode (`amcviddec`) for PopkaLink Windows 2nd Display |
| USB-C DP-Alt External Display | Partial | `card0-DP-1` connection detection and laptop auto-mode implemented; full multi-head DRM output is on the roadmap |

---

## Quick Start & Recovery

Read the complete step-by-step guides (including mandatory slot `_a` backup, Ubuntu Touch `_b` base setup, `devroot` native build, camera activation, PopkaLink / Windows Mirror setup, and fastboot recovery):

- **English:** **[docs/PIPA-INSTALL.en.md](docs/PIPA-INSTALL.en.md)**
- **Русский:** **[docs/PIPA-INSTALL.md](docs/PIPA-INSTALL.md)**
- **Hardware & Architecture Audit (`SM8250` / HWC2 / Venus):** **[docs/PIPA.md](docs/PIPA.md)**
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
ln -sfn /home/phablet/naomi/build-pipa-<SHA> /home/phablet/naomi/build
sudo sh /home/phablet/naomi/src/pipa-<SHA>/device/install-shell.sh install
sudo systemctl mask lightdm.service
sudo systemctl enable --now naomid.service naomi-shell.service
```

> **Shell mode rollback:** Priliv is the default tablet shell (`NAOMI_SHELL_MODE=tablet`). Set `NAOMI_SHELL_MODE=legacy` in the `naomi-shell` environment to fall back to the classic desktop shell at any time.

**Emergency rollback to Android (slot `_a`):**

```sh
fastboot set_active a
fastboot reboot
```

---

## Testing & Continuous Integration

Host-side Python unit tests, C++ unit harnesses (for display geometry, RT touch & subpixel fling math, keyboard logic, WebAuth UA filtering, and stream framing), and Electron Mirror tests run automatically in **[GitHub Actions CI](.github/workflows/ci.yml)** on both Linux and Windows:

```sh
# Install optional bot test dependencies (required for extras/tg-bot test suite)
python3 -m pip install -r extras/tg-bot/requirements.txt

# Run all 108 Python & C++ harness unit tests
python3 -m unittest discover -s tools/tests -v

# Run all 13 Windows/macOS Mirror tests (Node.js 20+)
node --test mirror/tests/keyboard.test.js mirror/tests/stream.test.js
```

> Full Qt 6 / `libhybris` / HWC2 binary compilation targets `arm64` Ubuntu Touch `devroot` on the device because it links against Halium vendor headers and UBports Qt 6.10.2 private APIs.

---

## Repository Layout

| Path | Description |
|---|---|
| `shell/` | Qt 6 / C++ / QML tablet OS shell: **Priliv UI (`app/qml/tablet/`, `ui/Popka/Ui/`)**, **RT touch pipeline (`touch/`)**, **RK4 springs & window/rotation animators (`compositor/`)**, **PopkaLink second-display & audio receiver (`display_rx/`)**, HWC2 VRR backend (`display/`), hardware daemon (`naomid/`), browser (`apps/web/`), terminal (`term/`), **native dual-camera (`apps/camera/`)**, libretro launcher (`apps/game/`), keyboard & offline RU/EN voice (`input/`), Venus stream (`stream/`), device profile (`device_profile.cpp`) |
| `host/` | Native Windows 11 **PopkaLink Host** (C++20 / Win32): Parsec VDD virtual display, DXGI + async MF HW HEVC/H.264 encoder, WASAPI 48 kHz audio sender, edge-crossing mouse/keyboard + `Win+Alt+P`, X25519 + AES-256-GCM Auth v2 HMAC, local `CastServer` |
| `mirror/` | Electron Mirror client for Windows 11 & macOS (`build-win.ps1`, 2.8K/120 Hz WebCodecs + WebGL2 CAS renderer, Wi-Fi UDP NACK, `mirror/tests/`) |
| `chrome-cast/` | **PopkaTV** browser extension for one-click YouTube & web video casting to PopkaPhone |
| `device/` | On-device scripts & configs: `shell-prepare` (SM8250 `ondemand`, IRQ affinity & 4 GB ZRAM), `install-shell.sh`, `devroot.sh`, `pipa-mode` + `pipa-firewall.service` + `95-pipa-mode` + `zz-pipa-security.conf` (Home/Away/Auto firewall + home-LAN UDP `8480`/`47200` + MAC randomization), `pipa-vpn` (DNS-leak-free TUN VPN), `91-pipa-audio-jack.rules`, `naomi-camera`, `naomi-pipa-slot-switch`, `naomi-telegram`, `naomi-deepseek` |
| `tablet/boot-switch/` | Minimal Android app & Quick Settings tile to reboot safely from Android (`_a`) into Ubuntu Touch (`_b`) |
| `extras/tg-bot/` | Optional self-hosted Telegram Control Hub (`aiogram 3`, 21 commands, `/mode`, `/term`, `/cam`, `/clip`, LAN DLNA server) |
| `extras/pc-agent/` | Optional zero-dependency Windows LAN PC companion agent (`pc_agent.py`, RFC1918 guard + token auth) |
| `tools/` | Host CLI tools (`pipa.py`, `mirror_win.py`) and 108 automated Python & C++ harness tests (`tools/tests/`) |
| `docs/` | Installation guides (`PIPA-INSTALL.en.md`, `PIPA-INSTALL.md`), deep SM8250 audit (`PIPA.md`), Windows Mirror guide (`WINDOWS-MIRROR.md`), and upstream technical notes |

---

## Roadmap & Contributing

- See **[ROADMAP.md](ROADMAP.md)** for upcoming milestones (audio-in-video camera muxing, mainline/USB-C external display output, automated `arm64` build packaging, and generalization to other `SM8250` tablets).
- See **[CHANGELOG.md](CHANGELOG.md)** for full release history (`v0.1.0-pipa` → `v0.4.0-pipa`).
- See **[CONTRIBUTING.md](CONTRIBUTING.md)** for development workflow, testing requirements, privacy rules, and PR guidelines.

---

## License & Attribution

- Project code is licensed under the **[MIT License](LICENSE)** (`Copyright (c) 2026 Popka` and `Copyright (c) 2026 nIzE-666`).
- Upstream foundation: **[PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone)** (MIT).
- Ubuntu Touch base port for Xiaomi Pad 6: **[thespider2/ubuntu-touch-xiaomi-pipa](https://github.com/thespider2/ubuntu-touch-xiaomi-pipa)** and kernel **[aymanrgab/linux-android-xiaomi-pipa](https://github.com/aymanrgab/linux-android-xiaomi-pipa)**.
- Full third-party notices and component licenses: **[THIRD-PARTY.md](THIRD-PARTY.md)**. No proprietary firmware images, ROMs, fonts, or personal credentials are stored in this repository.
