# PopkaPhone для Xiaomi Pad 6 (`pipa`)

[English](README.md) · **Русский**

[![CI](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml/badge.svg)](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nIzE-666/PopkaPhone-pipa?include_prereleases&label=Release)](https://github.com/nIzE-666/PopkaPhone-pipa/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Device: Xiaomi Pad 6 (pipa)](https://img.shields.io/badge/Device-Xiaomi%20Pad%206%20(pipa)-blue)](docs/PIPA.md)
[![OS: Ubuntu Touch 26.04 Halium 13](https://img.shields.io/badge/Base-Ubuntu%20Touch%2026.04%20%2F%20Halium%2013-orange)](docs/PIPA-INSTALL.md)

**Полноценная планшетная ОС Linux (Ubuntu Touch 26.04 LTS / Halium 13 + оболочка «Прилив» на Qt 6 / Wayland), реалтайм-тач и HWC2-композитор, второй монитор и звук с Windows 11 (`PopkaLink`), зеркалирование 2.8K / 120 Гц и нативная двойная камера для Xiaomi Pad 6 (`pipa`, Snapdragon 870 / `SM8250`) с dual-boot на слоте `_b` без удаления Android на слоте `_a`.**

> Форк и глубокий планшетный порт проекта [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone) (MIT, исходно для Pixel 5) — **+54 699 / −2 453 строк в 318 файлах** (релиз `v0.4.0-pipa`): оболочка «Прилив» на 11″ 2880×1800, 7 режимов HWC2 VRR (`30–144 Гц`), RT-тач и флинги `125 Гц`, PopkaLink (второй экран Windows 11 + звук на 4 динамика + общие мышь/клавиатура + PopkaTV), `win-mirror` 2.8K/120 Гц + Wi-Fi UDP NACK, нативные камеры и тюнинг `SM8250`.

![PopkaPhone v0.4.0-pipa на Xiaomi Pad 6: оболочка «Прилив», Центр управления, живая телеметрия и стеклянный док в 2880x1800](docs/img/pipa-menu.jpg)

<sub>Живой снимок экрана Xiaomi Pad 6 (`pipa`) под управлением PopkaPhone `v0.4.0-pipa` в нативном разрешении 2880×1800: оболочка **«Прилив»**, карточки живой телеметрии (заряд, температура платы, VRR-профиль, режим безопасности, свободное место), Центр управления (`Wi-Fi`, `Bluetooth`, `VPN`, `Режим Дома/Дороги`, `Баланс 120→30 Гц`, `PopkaLink`, яркость/громкость, переключение в One UI в 1 тап) и плавающий док.</sub>

---

## Живые скриншоты (`v0.4.0-pipa` — оболочка «Прилив»)

![Домашний экран оболочки «Прилив» на Xiaomi Pad 6 в 2880x1800](docs/img/pipa-desktop.jpg)

<sub>**Домашний экран «Прилив»:** сумеречный градиент, крупные часы, карточка заряда/температуры платы/частоты экрана, статус сети и накопителя, плавающий стеклянный док (`Приложения`, `Файлы`, `Браузер`, `Telegram`, `Медиа`, `Камера`, `Настройки`, `Недавние`).</sub>

| Модульные Настройки — Экран, звук и 7 режимов HWC2 VRR | PopkaLink — 2-й монитор Windows 11, звук и зеркало |
|---|---|
| ![Настройки «Прилив»: экран 2880x1800, 4 динамика, ночной фильтр и чипы VRR 30–144 Гц](docs/img/pipa-settings.jpg) | ![Настройки PopkaLink: второй монитор Windows, звук 48 кГц на 4 динамика, live-трансляция win-mirror и общий буфер](docs/img/pipa-popkalink.jpg) |
| <sub>7 разделов настроек: яркость + автояркость, 4 динамика, аппаратный CTM-фильтр ночи, все 7 аппаратных режимов HWC2 VRR (`30 / 48 / 50 / 60 / 90 / 120 / 144 Гц`) и поворот экрана.</sub> | <sub>Единый центр связи с ПК: приёмник 2-го монитора Windows (`USB adb :47201` / `Wi-Fi UDP :47200`), звук ПК 48 кГц на 4 динамика, живой индикатор `pipa → ПК (win-mirror)` и общий буфер обмена.</sub> |

---

## Возможности

### 1. Оболочка «Прилив», RT-тач и композитор (`shell/touch/`, `shell/compositor/`, `shell/app/qml/tablet/`, `shell/ui/Popka/Ui/`)
- **Планшетный интерфейс «Прилив» (`TabletShell.qml`, `Popka.Ui`):** тёмное сумеречное стекло на 11″ `2880×1800` (`DPR 2.0`), плавающий док, Центр управления, 7 модульных разделов Настроек, карусель недавних окон, `.desktop`-меню Linux-приложений и мгновенный откат на классическую оболочку через `NAOMI_SHELL_MODE=legacy`.
- **Многозадачность и физика движения:** `TabletWindowManager` со Split-Screen 50/50, плавающим PiP поверх окон и заморозкой фоновых приложений через `cgroup.freeze`; прерываемые RK4-пружины `SpringEngine` и плавная анимация поворота `RotationAnimator`.
- **Реалтайм-тач Android-уровня (`shell/touch/`):** выделенный поток `EvdevTouchReader` (`SCHED_FIFO 15`, точность `0,1 px`, отсечение стилуса, tap-to-wake с `EVIOCGRAB`), `PalmRejector`, VSync `TouchResampler`, `LSQ2` `VelocityTracker`, `SplineOverScroller` и `ClientTouchRouter` с субпиксельной `24.8` инерционной прокруткой `125 Гц` для Wayland-приложений.
- **Клавиатура, голос, датчики и устройства:** офлайн-голосовой ввод RU+EN, 3 темы экранной клавиатуры (`Amber` / `Neon` / `Stealth`), диалог подтверждения PIN/passkey Bluetooth, автояркость по датчику освещённости и автозапуск/закрытие игрового режима при подключении геймпада.
- **Приложения:** браузер `naomi-web` (Qt WebEngine, тёмная/светлая тема), терминал `naomi-term` с панелью спецклавиш и виброоткликом, Waydroid (Android 13 с автоостановкой через 10 мин простоя), `wlfreerdp` и любые Linux `.desktop`-приложения.

### 2. PopkaLink: второй монитор Windows 11, звук, общий ввод и PopkaTV (`host/`, `shell/display_rx/`, `chrome-cast/`)
- **Нативный Windows 11 хост (`host/`, C++20):** виртуальный дисплей Parsec VDD (без «призрачных» мониторов после отключения), захват DXGI Desktop Duplication (+ GDI fallback) и асинхронное аппаратное кодирование Media Foundation HEVC/H.264.
- **Приёмник на планшете (`shell/display_rx/`, `SecondDisplayView.qml`):** аппаратный декодер Qualcomm GStreamer (`amcviddec-omxqcomvideodecoderhevc`), транспорт по USB (`adb forward :47201`) и Wi-Fi UDP (`:47200`, выборочный NACK), отдельный курсор и 1/2/3-пальцевые тач-жесты.
- **Звук ПК на 4 динамика планшета:** системный звук Windows через WASAPI loopback (48 кГц) в PulseAudio `pipa` с автоматическим восстановлением частоты дискретизации.
- **Общие мышь/клавиатура и безопасность:** бесшовный перенос курсора за край экрана ПК + горячая клавиша `Win+Alt+P`, шифрование канала `X25519 + AES-256-GCM` и взаимная аутентификация Auth v2 HMAC-SHA256.
- **PopkaTV (`chrome-cast/` + `CastServer`):** отправка локального видео и роликов YouTube из браузера ПК на экран планшета в один клик.

### 3. Зеркалирование `pipa → ПК` в 2.8K / 120 Гц + Wi-Fi UDP NACK (`shell/stream/`, `mirror/`)
- **2.8K / 120 Гц через Kona Venus (`/dev/video33`):** профили `2880×1800`, `2160×1350 @ 120 fps` и `1440×900`, Full Range цвет, рендерер WebGL2 с Catmull-Rom + FidelityFX CAS + IGN dithering, честный HiDPI 1:1 и 10-bit HEVC (`RGBA16F`).
- **Гибкий транспорт (`docs/WINDOWS-MIRROR.md`):** USB (`adb forward`), SSH-туннель (`ssh -W`) и опциональный **Wi-Fi UDP (`:8480`)** с 64-кадровым кольцевым буфером, выборочным NACK (12 мс / 70 мс) и автоматическим откатом на SSH TCP.
- **Плавный ввод и общий буфер:** полноценная передача `wl_keyboard` + `text-input-v3` (включая сторонние Linux Wayland-приложения и `Ctrl`+пунктуацию) и двусторонняя синхронизация буфера обмена.

### 4. Система, ядро SM8250, автономность и безопасность (`device/`, `shell/naomid/`)
- **Dual-boot без потери Android:** Ubuntu Touch 26.04 LTS (Halium 13) работает на слоте `_b` (ext4-контейнер на `/data`), Android на слоте `_a` полностью сохраняется. Переключение систем в 1 тап — из Центра управления (`naomi-pipa-slot-switch`) и через Android-приложение/плитку `PopkaPhone-Boot-Switch` (`tablet/boot-switch/`).
- **Тюнинг Snapdragon 870 (`SM8250`):** настроенный `ondemand` (`300 / 710 / 845 МГц` в простое), привязка IRQ и cpuset (`KGSL → CPU1`, `MDSS → CPU2`, `NVT-ts → CPU3`), UFS 3.1 `auto_hibern8` + `clkgate`, GPU `force_no_nap=0` (150 МГц в простое), терморегулятор корпуса `quiet_therm` (`39 / 42 / 45 °C`), профили `Эконом (60 Гц) / Баланс (120→30 Гц) / Максимум (144 Гц)`, сборка `-O3 -mtune=cortex-a77`.
- **Адаптивный дисплей, память и настоящий сон:** 7 аппаратных режимов HWC2 VRR (`30–144 Гц`, автоснижение `120 → 30 Гц` в простое), UBWC, аппаратная матрица ночного фильтра CTM, реальное отключение панели `HWC2_POWER_MODE_OFF`, 4 ГБ ZRAM (`zstd`), аппаратный лимит заряда 80% (`night_charging`), динамический `wake_lock` и опциональный глубокий сон (`deep`).
- **Режим «Дома / Вне дома / Авто» и VPN без утечки DNS (`device/pipa-mode`, `device/pipa-vpn`):** фаервол `iptables`/`ip6tables` (`PIPA_IN`/`PIPA_IN6`) до старта сети с домашними правилами для SSH/DLNA и UDP `8480`/`47200`, автопереключение по SSID (`95-pipa-mode`), рандомизация MAC при сканировании Wi-Fi (`zz-pipa-security.conf`) и системный TUN VPN с DoH (`127.0.0.1:1053`) и обходом для NTP (UDP/123).

### 5. Нативное приложение «Камера» (`shell/apps/camera/` → `naomi-camera`)
- Прямая работа с Android Camera HAL на Halium 13 через `libhybris` (`libcamera.so.1`) и `cameraservice-trust-stored` с внеэкранным EGL Pbuffer (`HYBRIS_EGLPLATFORM=null`):
  - **Задняя 13 МП (`4208×3120`)** — фото, зум, автофокус по тапу, вспышка (`Выкл / Авто / Вкл / Фонарик`).
  - **Фронтальная 8 МП (`3264×2448`)** — фото, зеркалирование, зум.
- **Запись видео MP4 (H.264)** через `ffmpeg`, таймер 3 с / 10 с, выбор разрешения, CLI-режим `--snap back|front` и `--torch`.

### 6. Дополнения экосистемы (`extras/`)
- **Telegram-бот центр управления (`extras/tg-bot/`):** опциональный self-hosted бот (`aiogram 3`, 21 команда, защита по `OWNER_ID` через `/pair`, `/mode`, `/term`, `/cam`, `/clip`, локальный DLNA-сервер для ТВ, управление ПК).
- **Windows ПК-агент (`extras/pc-agent/pc_agent.py`):** лёгкий локальный HTTP-агент без сторонних зависимостей (только подсети RFC1918 + заголовок `X-Pipa-Token`).

---

## Установка и восстановление

- **Пошаговая инструкция на русском:** **[docs/PIPA-INSTALL.md](docs/PIPA-INSTALL.md)**
- **English Installation Guide:** **[docs/PIPA-INSTALL.en.md](docs/PIPA-INSTALL.en.md)**
- **Технический разбор железа `pipa`:** **[docs/PIPA.md](docs/PIPA.md)**
- **Windows 11 Mirror и PopkaLink:** **[docs/WINDOWS-MIRROR.md](docs/WINDOWS-MIRROR.md)**

Экстренный возврат в Android (слот `_a`):

```sh
fastboot set_active a
fastboot reboot
```

---

## Тесты и CI

В **[GitHub Actions](.github/workflows/ci.yml)** автоматически прогоняются **108 Python/C++ unit-тестов** (`tools/tests/`) и **13 Node-тестов Mirror** (`mirror/tests/`) на Linux и Windows:

```sh
python3 -m pip install -r extras/tg-bot/requirements.txt
python3 -m unittest discover -s tools/tests -v
node --test mirror/tests/keyboard.test.js mirror/tests/stream.test.js
```

---

## Структура репозитория

| Папка | Назначение |
|---|---|
| `shell/` | Qt 6 / C++ / QML оболочка **«Прилив»** (`app/qml/tablet/`, `ui/Popka/Ui/`), RT-тач (`touch/`), пружины и менеджер окон (`compositor/`), приёмник 2-го монитора PopkaLink (`display_rx/`), HWC2 VRR (`display/`), демон `naomid/`, браузер, терминал, **нативная камера (`apps/camera/`)**, клавиатура и голос (`input/`), Venus-стример (`stream/`) |
| `host/` | Нативный Windows 11 хост **PopkaLink** (C++20): Parsec VDD, DXGI + MF HW HEVC/H.264, WASAPI 48 кГц, общие мышь/клавиатура, X25519 + AES-256-GCM, `CastServer` |
| `mirror/` | Electron-клиент зеркалирования для Windows 11 и macOS (2.8K / 120 Гц WebCodecs + WebGL2 CAS, Wi-Fi UDP NACK, `mirror/tests/`) |
| `chrome-cast/` | Расширение **PopkaTV** для отправки видео и YouTube с ПК на планшет |
| `device/` | Скрипты и конфиги для планшета (`shell-prepare`, `install-shell.sh`, `devroot.sh`, `pipa-mode`, `pipa-vpn`, `naomi-pipa-slot-switch`) |
| `tablet/boot-switch/` | Android-приложение и плитка быстрой перезагрузки из Android (`_a`) в Ubuntu Touch (`_b`) |
| `extras/` | Опциональные `tg-bot/` (Telegram-центр управления) и `pc-agent/` (Windows LAN-агент) |
| `tools/` | Утилиты сборки/развёртывания (`pipa.py`, `mirror_win.py`) и 108 автотестов (`tools/tests/`) |
| `docs/` | Инструкции по установке, аудит железа `SM8250`, руководство Windows Mirror и скриншоты |

---

## Дорожная карта, вклад и лицензия

- **[ROADMAP.md](ROADMAP.md)** — дальнейшее развитие порта.
- **[CHANGELOG.md](CHANGELOG.md)** — полная история релизов (`v0.1.0-pipa` → `v0.4.0-pipa`).
- **[CONTRIBUTING.md](CONTRIBUTING.md)** — как участвовать в разработке.
- Лицензия — **[MIT](LICENSE)** (основа — [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone), порт Ubuntu Touch — [thespider2/ubuntu-touch-xiaomi-pipa](https://github.com/thespider2/ubuntu-touch-xiaomi-pipa)). Сторонние компоненты перечислены в **[THIRD-PARTY.md](THIRD-PARTY.md)**.
