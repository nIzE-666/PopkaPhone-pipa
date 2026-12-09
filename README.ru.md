# PopkaPhone для Xiaomi Pad 6 (`pipa`)

[English](README.md) · **Русский**

[![CI](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml/badge.svg)](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nIzE-666/PopkaPhone-pipa?include_prereleases&label=Release)](https://github.com/nIzE-666/PopkaPhone-pipa/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Device: Xiaomi Pad 6 (pipa)](https://img.shields.io/badge/Device-Xiaomi%20Pad%206%20(pipa)-blue)](docs/PIPA.md)
[![OS: Ubuntu Touch 26.04 Halium 13](https://img.shields.io/badge/Base-Ubuntu%20Touch%2026.04%20%2F%20Halium%2013-orange)](docs/PIPA-INSTALL.md)

**Полноценная планшетная ОС Linux (Ubuntu Touch 26.04 LTS / Halium 13 + оболочка «Прилив 2.0» на Qt 6 / Wayland), реалтайм-тач и HWC2-композитор, умная многозадачность (Split 35/50/65, PiP, 3 Сцены), OmniSpotlight, Полка обмена, офлайн Screen Lens OCR, второй монитор и звук с Windows 11 (`PopkaLink`), зеркалирование 2.8K / 120 Гц и нативная GPU-камера для Xiaomi Pad 6 (`pipa`, Snapdragon 870 / `SM8250`) с dual-boot на слоте `_b` без удаления Android на слоте `_a`.**

> Форк и глубокий планшетный порт проекта [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone) (MIT, исходно для Pixel 5) — **+64 581 / −1 884 строк в 351 файлах** (релиз `v0.5.0-pipa` «Прилив 2.0»): единая сцена окон и профили приложений, 7 режимов HWC2 VRR (`30–144 Гц`), RT-тач на Gold CPU 4 и флинги `125 Гц`, OmniSpotlight + DropShelf + Screen Lens OCR, PopkaLink (второй экран Windows 11 + звук 48 кГц на 4 динамика + общие мышь/клавиатура + PopkaTV), `win-mirror` 2.8K/120 Гц + AES-GCM Wi-Fi UDP NACK, нативные камеры и тюнинг `SM8250`.

![PopkaPhone v0.5.0-pipa на Xiaomi Pad 6: оболочка «Прилив 2.0», Центр управления с Screen OCR, живая телеметрия и стеклянный док с 3 Сценами в 2880x1800](docs/img/pipa-menu.jpg)

<sub>Живой снимок экрана Xiaomi Pad 6 (`pipa`) под управлением PopkaPhone `v0.5.0-pipa` в нативном разрешении 2880×1800: оболочка **«Прилив 2.0»**, карточки телеметрии (заряд, 32 °C платы, VRR-профиль, фаервол, свободное место), строка поиска OmniSpotlight, Центр управления (`Wi-Fi`, `Bluetooth`, `VPN`, `Режим Дома/Дороги`, `Баланс 120→30 Гц`, `PopkaLink`, яркость/громкость, кнопки `Screen OCR` и `Снимок области`, переключение в One UI в 1 тап) и плавающий док с переключателем 3 Сцен (`1 · 2 · 3`).</sub>

---

## Живые скриншоты (`v0.5.0-pipa` — «Прилив 2.0»)

![Домашний экран оболочки «Прилив 2.0» на Xiaomi Pad 6 в 2880x1800](docs/img/pipa-desktop.jpg)

<sub>**Домашний экран «Прилив 2.0»:** сумеречное стекло, крупные часы, карточка заряда/температуры/частоты, статус сети и накопителя, строка быстрого поиска OmniSpotlight и плавающий док с 3 Быстрыми Сценами (`1 · 2 · 3`) и App Pairs.</sub>

| OmniSpotlight + 3D-клавиатура «Прилив 2.0» | Недавние / Exposé 2.0 и 3 Быстрые Сцены |
|---|---|
| ![OmniSpotlight с фильтрами категорий и автоподстройкой над 3D-клавиатурой Прилив](docs/img/pipa-spotlight.jpg) | ![Недавние 2.0 с живыми превью окон LastFrameCache, 3 Сценами, Закреплением в RAM и кнопками Split/Окно](docs/img/pipa-recents.jpg) |
| <sub>Глобальный поиск (`Super+Space` / строка состояния): приложения, открытые окна, файлы, калькулятор, `> команды`, фильтры категорий, запуск в `Split` в 1 тап и динамическая высота над 3D-клавиатурой.</sub> | <sub>Сетка карточек с живыми снимками свёрнутых окон (`LastFrameCache`), 3 Сцены (`Сцена 1 / 2 / 3`), кнопка закрепления в RAM (защита от `cgroup.freeze` и PSI) и быстрый перевод в Split/Плавающее окно.</sub> |

| Профили приложений («Прилив 2.0») | PopkaLink — 2-й монитор Windows 11, звук и зеркало |
|---|---|
| ![Профили приложений Прилив 2.0: режим касаний, VRR Гц, множитель скролла 20-250% и Keep Awake](docs/img/pipa-profiles.jpg) | ![Настройки PopkaLink: второй монитор Windows, звук 48 кГц на 4 динамика, live-трансляция win-mirror и общий буфер](docs/img/pipa-popkalink.jpg) |
| <sub>Индивидуальные профили с прямым переходом из меню активного окна: режим касаний (нативный / указатель / без инерции), целевая частота VRR (`60 / 120 / 144 Гц`), множитель скорости скролла (`20%–250%`) и `Keep Awake`.</sub> | <sub>Единый центр связи с ПК: приёмник 2-го монитора Windows (`USB adb :47201` / `Wi-Fi UDP :47200`), звук ПК 48 кГц на 4 динамика, трансляция `pipa → ПК (win-mirror)` и общий буфер обмена.</sub> |

---

## Возможности

### 1. Оболочка «Прилив 2.0», единая сцена окон и продуктивность (`shell/compositor/`, `shell/app/qml/tablet/`, `shell/ui/Popka/Ui/`)
- **Единая сцена окон (`UnifiedSceneSurface.qml`, `StatusBar.qml`):** единый чистый вид для встроенных, Linux Wayland, Android Waydroid и PopkaLink окон; пилюля активного окна в строке состояния (тап — меню `Слева / Справа / Окно / В RAM / Профиль / Закрыть`, свайп вниз — перевод в плавающее окно); мгновенный откат на классическую оболочку через `NAOMI_SHELL_MODE=legacy`.
- **Умная многозадачность (`TabletWindowManager`, `SplitStage.qml`, `RecentsView.qml`):** Smart Split `35:65 / 50:50 / 65:35` со снапшотом живого ресайза, Drag-to-Split перетаскиванием иконок из дока, сохранённые **App Pairs** (1 тап), **3 Быстрые Сцены (Workspaces `1 · 2 · 3`)** с переключением свайпом 3 пальцами, **Плавающее окно / PiP** с магнитными углами, масштабированием щипком и кнопками плеера, **Закрепление в RAM** (иммунитет от `cgroup.freeze` и PSI), живые превью `LastFrameCache` в «Недавних» и протокол Wayland `xdg_activation_v1`.
- **Профили приложений (`AppSceneProfileRegistry`):** автоматическое распознавание (включая поздние `app_id`/`title`) и живая настройка режима тача (`auto / native / pointer / pointer-no-fling`), множителя скорости скролла (`20%–250%`), частоты VRR (`60 / 120 / 144 Гц`), стратегии IME и защиты от заморозки.
- **Инструменты продуктивности:** **OmniSpotlight** (`Super+Space`, приложения, окна, файлы, калькулятор, `> команды`), **Полка обмена (DropShelf)** с миниатюрами, квотой 64 МБ и синхронизацией с ПК, динамическая пилюля **LiveActivityCapsule**, офлайн **Screen Lens OCR** в 1 тап из Центра управления (прокручиваемая карточка с выделением текста), **3D-клавиатура 2.0** (пристыкованная + плавающая с магнитным краем + офлайн-голос RU/EN) и кинетический флинг в терминале `naomi-term`.
- **Приложения и Android:** браузер `naomi-web`, терминал `naomi-term`, Waydroid (Android 13 с сериализованной автозаморозкой LXC в фоне и автоостановкой через 10 мин простоя), `LocalSend`, `wlfreerdp` и любые Linux `.desktop`-приложения.

### 2. RT-тач, композитор GPU и HWC2 VRR (`shell/touch/`, `shell/display/`, `shell/app/`)
- **Реалтайм-тач Android-уровня:** `EvdevTouch` (`SCHED_FIFO 15`, жёсткая привязка к Gold **CPU 4** вместе с прерыванием `NVT-ts`, точность `0,1 px`, 4-кадровый `EdgeDeferRing`, tap-to-wake с `EVIOCGRAB`), `PalmRejector`, VSync-синхронный `TouchResampler`, `LSQ2` `VelocityTracker`, `SplineOverScroller`, контекстный **Predictive Back 2.0** и `ClientTouchRouter` с субпиксельной `24.8` прокруткой `125 Гц` для Wayland-приложений.
- **Ускорение рендера Adreno 650:** `QSGRenderThread` с `nice -8` на Gold/Prime (`CPU 4–7`) и `EGL_CONTEXT_PRIORITY_HIGH_IMG`, дисковый кэш шейдеров RHI (`naomi_rhi.qsbcache`), постоянные `ShmRhiTexture` с инкрементальной загрузкой dirty-областей (без пересоздания 20 МБ текстур на кадр) и Early-Z обрезка окон в `outline_cut.cpp`.
- **Дисплей и нулевой расход при погашенном экране:** 7 аппаратных режимов HWC2 VRR (`30 / 48 / 50 / 60 / 90 / 120 / 144 Гц`, автоснижение `120 → 30 Гц` в простое с запоминанием базовой частоты), UBWC, аппаратный ночной фильтр CTM, реальное отключение панели `HWC2_POWER_MODE_OFF` с полным гейтингом рендера в простое (0% расхода GPU при выключенном экране).

### 3. PopkaLink: второй монитор Windows 11, звук, общий ввод и PopkaTV (`host/`, `shell/display_rx/`, `chrome-cast/`)
- **Нативный Windows 11 хост (`host/`, C++20):** динамический виртуальный дисплей Parsec VDD (без «призрачных» мониторов), захват DXGI Desktop Duplication (+ GDI fallback) и асинхронное аппаратное кодирование Media Foundation HEVC/H.264.
- **Приёмник на планшете (`shell/display_rx/`, `SecondDisplayView.qml`):** аппаратный декодер Qualcomm GStreamer (`amcviddec`) с тройной кольцевой буферизацией NV12, транспорт по USB (`adb forward :47201`) и Wi-Fi UDP (`:47200`, gap-NACK и переупорядочивание кадров), отдельный HiDPI-курсор и тач-жесты.
- **Звук ПК на 4 динамика, общий ввод и криптография:** системный звук Windows через WASAPI loopback (48 кГц с ресемплингом и отслеживанием смены устройства), бесшовный перенос курсора за край экрана + `Win+Alt+P`, `X25519 + AES-256-GCM` Auth v2 HMAC с защитой от replay и обнулением ключей, плюс расширение **PopkaTV** (`chrome-cast/` MV3).

### 4. Зеркалирование `pipa → ПК` в 2.8K / 120 Гц + AES-GCM Wi-Fi UDP NACK (`shell/stream/`, `mirror/`)
- **2.8K / 120 Гц через Kona Venus (`/dev/video33`):** профили `2880×1800`, `2160×1350 @ 120 fps` и `1440×900`, Full Range, WebGL2 рендерер Catmull-Rom + FidelityFX CAS + IGN, честный HiDPI 1:1 и 10-bit HEVC (`RGBA16F`).
- **Гибкий шифрованный транспорт (`docs/WINDOWS-MIRROR.md`):** USB (`adb forward`), SSH-туннель (`ssh -W`) и опциональный **Wi-Fi UDP (`:8480`)** с шифрованием AES-128-GCM (`NE`) + HMAC (`NA`), выборочным gap-NACK и автооткатом на SSH TCP.

### 5. Система SM8250, автономность, безопасность и нативная камера (`device/`, `shell/naomid/`, `shell/apps/camera/`)
- **Dual-boot без потери Android:** Ubuntu Touch 26.04 LTS (Halium 13) на слоте `_b`, Android на `_a` не тронут; переключение в 1 тап из Центра управления (`naomi-pipa-slot-switch`) и из Android (`tablet/boot-switch/`).
- **Тюнинг Snapdragon 870 (`SM8250`):** настроенный `ondemand` (`300 / 710 / 845 МГц` в простое), cpuset и IRQ-разводка (`KGSL → CPU1`, `MDSS → CPU2`, `NVT-ts → CPU4`, `WLAN_CE → CPU0–3`), UFS 3.1 `auto_hibern8` + `clkgate`, Adreno 650 `force_no_nap=0`, терморегулятор `quiet_therm` (`39 / 42 / 45 °C`), 4 ГБ `zstd` ZRAM, лимит заряда 80% (`night_charging`), динамический `wake_lock` и глубокий сон `deep`.
- **Режим «Дома / Вне дома / Авто» и VPN без утечки DNS (`device/pipa-mode`, `device/pipa-vpn`):** фаервол `iptables`/`ip6tables` (`PIPA_IN`/`PIPA_IN6`) с домашними правилами для SSH/DLNA и UDP `8480`/`47200`, автопереключение по SSID, рандомизация MAC и TUN VPN с DoH (`127.0.0.1:1053`).
- **Нативная GPU-камера (`shell/apps/camera/` → `naomi-camera`):** задняя 13 МП + зеркалированная фронтальная 8 МП через `libhybris` (`libcamera.so.1`) с постоянной `CameraRhiTexture`, зумом, тап-фокусом, вспышкой/фонариком, записью MP4 (`ffmpeg`) и CLI `--snap`/`--torch`.
- **Опциональные компаньоны (`extras/`):** Telegram Control Hub (`extras/tg-bot/`, 21 команда, защита `/pair`, DLNA) и Windows LAN ПК-агент (`extras/pc-agent/pc_agent.py`, подпись HMAC-SHA256 + RFC1918 guard).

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

В **[GitHub Actions](.github/workflows/ci.yml)** автоматически прогоняются **110 Python/C++ unit-тестов** (`tools/tests/`) и **15 Node-тестов Mirror** (`mirror/tests/`) на Linux и Windows:

```sh
python3 -m pip install -r extras/tg-bot/requirements.txt
python3 -m unittest discover -s tools/tests -v
node --test mirror/tests/keyboard.test.js mirror/tests/stream.test.js
```

---

## Структура репозитория

| Папка | Назначение |
|---|---|
| `shell/` | Qt 6 / C++ / QML оболочка **«Прилив 2.0»** (`app/qml/tablet/`, `ui/Popka/Ui/`), RT-тач (`touch/`), Smart Split / Workspaces / Профили / OmniSpotlight / DropShelf (`compositor/`), `xdg_activation_v1`, приёмник 2-го монитора PopkaLink (`display_rx/`), HWC2 VRR (`display/`), демон `naomid/`, браузер, терминал, **нативная GPU-камера (`apps/camera/`)**, 3D-клавиатура и голос (`input/`), Venus-стример (`stream/`) |
| `host/` | Нативный Windows 11 хост **PopkaLink** (C++20): Parsec VDD, DXGI + MF HW HEVC/H.264, WASAPI 48 кГц, общие мышь/клавиатура, X25519 + AES-256-GCM, `CastServer` |
| `mirror/` | Electron-клиент зеркалирования для Windows 11 и macOS (2.8K / 120 Гц WebCodecs + WebGL2 CAS, AES-128-GCM Wi-Fi UDP NACK, `mirror/tests/`) |
| `chrome-cast/` | Расширение **PopkaTV** (MV3) для отправки видео и YouTube с ПК на планшет |
| `device/` | Скрипты и конфиги для планшета (`shell-prepare`, `install-shell.sh`, `devroot.sh`, `pipa-mode`, `pipa-vpn`, `naomi-pipa-slot-switch`) |
| `tablet/boot-switch/` | Android-приложение и плитка быстрой перезагрузки из Android (`_a`) в Ubuntu Touch (`_b`) |
| `extras/` | Опциональные `tg-bot/` (Telegram-центр управления) и `pc-agent/` (HMAC-SHA256 Windows LAN-агент) |
| `tools/` | Утилиты сборки/развёртывания (`pipa.py`, `mirror_win.py`) и 110 автотестов (`tools/tests/`) |
| `docs/` | Инструкции по установке, аудит железа `SM8250`, руководство Windows Mirror и живые скриншоты (`docs/img/`) |

---

## Дорожная карта, вклад и лицензия

- **[ROADMAP.md](ROADMAP.md)** — дальнейшее развитие порта.
- **[CHANGELOG.md](CHANGELOG.md)** — полная история релизов (`v0.1.0-pipa` → `v0.5.0-pipa`).
- **[CONTRIBUTING.md](CONTRIBUTING.md)** — как участвовать в разработке.
- Лицензия — **[MIT](LICENSE)** (основа — [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone), порт Ubuntu Touch — [thespider2/ubuntu-touch-xiaomi-pipa](https://github.com/thespider2/ubuntu-touch-xiaomi-pipa)). Сторонние компоненты перечислены в **[THIRD-PARTY.md](THIRD-PARTY.md)**.
