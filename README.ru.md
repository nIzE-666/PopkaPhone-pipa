# PopkaPhone для Xiaomi Pad 6 (`pipa`)

[English](README.md) · **Русский**

[![CI](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml/badge.svg)](https://github.com/nIzE-666/PopkaPhone-pipa/actions/workflows/ci.yml)
[![Release](https://img.shields.io/github/v/release/nIzE-666/PopkaPhone-pipa?include_prereleases&label=Release)](https://github.com/nIzE-666/PopkaPhone-pipa/releases)
[![License: MIT](https://img.shields.io/badge/License-MIT-green.svg)](LICENSE)
[![Device: Xiaomi Pad 6 (pipa)](https://img.shields.io/badge/Device-Xiaomi%20Pad%206%20(pipa)-blue)](docs/PIPA.md)
[![OS: Ubuntu Touch 26.04 Halium 13](https://img.shields.io/badge/Base-Ubuntu%20Touch%2026.04%20%2F%20Halium%2013-orange)](docs/PIPA-INSTALL.md)

**Полноценная планшетная ОС Linux (Ubuntu Touch 26.04 LTS / Halium 13 + оболочка по умолчанию **Solaris Monolith** на Qt 6 / Wayland с Boot-Crash Sentinel), реалтайм-тач и 144 Гц HWC2-композитор, модульный рабочий стол с виджетами, умная многозадачность (Split 35/50/65, App Pairs, PiP, 3 Сцены), AppSpaceSheet и DropShelf, офлайн Screen Lens OCR, второй монитор и звук с Windows 11 (`PopkaLink`), зеркалирование 2.8K / 120 Гц и нативная GPU-камера для Xiaomi Pad 6 (`pipa`, Snapdragon 870 / `SM8250`) с dual-boot на слоте `_b` без удаления Android на слоте `_a`.**

> Форк и глубокий планшетный порт проекта [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone) (MIT, исходно для Pixel 5) — **+88 000 строк в 448 файлах** (релиз `v0.6.0-pipa` **«Solaris Monolith»**): полностью новая дизайн-система `Popka.Design` (Ночь/День) и C++ `MonolithSurface` G2-сквирклы с RHI-шейдерами, модульная сетка 6 виджетов, угловые панели управления и контекста, **10× оптимизация скрытых Wayland/SHM поверхностей (`0%` фонового CPU/GPU, `30 Гц` в простое)**, 7 режимов HWC2 VRR (`30–144 Гц`), RT-тач на Gold CPU 4, PopkaLink, `win-mirror` 2.8K/120 Гц, нативные камеры и тюнинг `SM8250`.

![PopkaPhone v0.6.0-pipa на Xiaomi Pad 6: дневная тема Solaris Monolith с 6 виджетами и правой панелью управления (VRR 48-144 Гц, VPN, PopkaLink, Parakeet STT, яркость и звук) в 2880x1800](docs/img/pipa-menu.jpg)

<sub>Живой снимок экрана Xiaomi Pad 6 (`pipa`) под управлением PopkaPhone `v0.6.0-pipa` (**Solaris Monolith**) в нативном разрешении 2880×1800: дневная полярность **День** (`#EFEAE2`), модульная сетка `12×7` (Часы, Медиа MPRIS, PopkaLink, Заряд 42 °C / 144 Гц, Заметки, App Pair «Браузер + Telegram» в 1 тап) и угловая **Правая панель управления** (`Wi-Fi`, `Bluetooth`, `VPN`, `PopkaLink`, `Тема Ночь/День`, `Parakeet STT RU/EN`, `pipa-mode`, `Питание`, `Тёплый свет`, `Поворот`, выбор частоты VRR `48–144 Гц`, `Telegram-прокси` и вертикальные шкалы яркости и громкости).</sub>

---

## Живые скриншоты (`v0.6.0-pipa` — Solaris Monolith)

![Ночной рабочий стол Solaris Monolith с 6 живыми виджетами на Xiaomi Pad 6 в 2880x1800](docs/img/pipa-desktop.jpg)

<sub>**Ночная полярность Solaris Monolith (`#0E1014`):** C++ рендерер `MonolithSurface` (G2-сквирклы + RHI-шейдеры `monolith_rim` и `monolith_bg`), 6 встроенных виджетов (`Время`, `Медиа MPRIS`, `PopkaLink`, `Заряд и VRR`, `Заметки`, `Пара окон`), 30 Гц в простое (`0,0%` GPU, `0%` CPU у скрытых Wayland-приложений) и нижняя капсула `Приложения`.</sub>

| Дневная тема (`#EFEAE2`) и 6 виджетов | Ночная панель управления и 7 режимов VRR |
|---|---|
| ![Дневная тема Solaris Monolith с 6 виджетами на Xiaomi Pad 6](docs/img/pipa-solaris-day.jpg) | ![Ночная правая панель управления Solaris Monolith с выбором VRR 48-144 Гц и вертикальными ползунками](docs/img/pipa-solaris-control-night.jpg) |
| <sub>Тёплая бумажная полярность **День** (`#EFEAE2`) с контрастной типографикой, дневным ограничением тёплого фильтра и светлой 33-клавишной клавиатурой `"solaris-light"`.</sub> | <sub>Открывается свайпом из правого верхнего или правого нижнего угла: Wi-Fi, Bluetooth, VPN, PopkaLink, Parakeet STT, `pipa-mode`, выбор VRR `48–144 Гц`, скриншот/OCR, Настройки и меню питания / перезагрузки в One UI.</sub> |

| `AppSpaceSheet` — поиск, калькулятор и сетка приложений | Нативные `SolarisSettingsSheet` (7 разделов) |
|---|---|
| ![AppSpaceSheet: универсальный поиск, фильтры категорий, Linux и Waydroid приложения](docs/img/pipa-spotlight.jpg) | ![Нативные 7-раздельные настройки Solaris Monolith: Экран и звук, VRR 48-144 Гц и ориентация](docs/img/pipa-settings.jpg) |
| <sub>Универсальный лаунчер (`Super+Space` или свайп снизу): приложения, открытые окна, файлы, калькулятор, `> команды`, фильтры (`Все / Недавние / Linux / Waydroid`), закреплённый ряд и быстрый Split по долгому нажатию.</sub> | <sub>Полностью нативные настройки на `Popka.Design` (7 разделов: `Сеть и VPN`, `Экран и звук`, `PopkaLink`, `Внешний вид`, `Батарея`, `Ввод и жесты`, `Система`): полярность Ночь/День, опциональный `LockScreen`, угловые жесты, VRR, лимит заряда и профили приложений.</sub> |

| `LeftContextPanel` — Уведомления и Полка обмена | Редактор модульной сетки `12×7` / `7×12` |
|---|---|
| ![Левая контекстная панель Solaris Monolith с уведомлениями, режимом Тихо и DropShelf](docs/img/pipa-solaris-context.jpg) | ![Режим редактирования HomeCanvas с нижней панелью выбора 6 виджетов](docs/img/pipa-solaris-edit.jpg) |
| <sub>Свайп из левого верхнего или левого нижнего угла: сгруппированные уведомления с кнопкой «Тихо» и постоянная мультимедийная **Полка обмена (DropShelf)** (превью, квота 64 МБ, синхронизация с ПК).</sub> | <sub>Раздельные сетки `12×7` (альбом) и `7×12` (портрет), до 16 виджетов, перетаскивание и ресайз без коллизий, атомарное сохранение `0600` JSON + резервное `.bak`-восстановление.</sub> |

---

## Замеры производительности на живом `pipa` (`v0.6.0-pipa`)

Реальные замеры на Xiaomi Pad 6 (`2880×1800`, Ubuntu Touch 26.04) через `org.naomi.DeskTest /probe ShellState()` и `tools/tests/bench_solaris_144hz.py`:

| Метрика | До (`v0.5.0` / до оптимизации) | После (`v0.6.0-pipa`) |
|---|---|---|
| CPU скрытого Wayland SHM-приложения (`telegram-desktop`, `keepAwake`) на `HomeCanvas` | `87,8–91,5%` | **`0%`** (`0` тиков за 2 с) |
| Загрузка GPU Adreno 650 на `HomeCanvas` (с живым Telegram в фоне) | `55,7%` | **`0,0%`** |
| Частота VRR панели на `HomeCanvas` (с Telegram в фоне) | Залочена `144 Гц` | **`30,0 Гц` idle** |
| `guiPolishSyncMs` в активном Split View (загрузка SHM 2880×1800) | `8,18–9,32 мс` | **`0,36–2,60 мс`** (`renderThread: 0,31 мс`) |
| Анимация `AppSpaceSheet` (`bench_solaris_144hz.py`) | — | **`144,0 Гц`**, `sync+render = 0,175 мс`, **`0` дропов** |
| Дрейф памяти за 5 циклов открытия/закрытия | — | **`+0,61 МБ`** (`227,68 → 228,29 МБ`), `objects: 2 → 2` |

---

## Возможности

### 1. Оболочка Solaris Monolith (по умолчанию), модульный HomeCanvas и Boot-Crash Sentinel (`shell/app/qml/shell_v2/`, `shell/ui/Popka/Design/`, `shell/compositor/`)
- **Главный интерфейс по умолчанию с безопасным откатом:** **Solaris Monolith** (`NAOMI_SHELL_MODE=solaris`) запускается «из коробки» и защищён скользящим 60-секундным **Boot-Crash Sentinel** (`$XDG_RUNTIME_DIR/naomi-solaris-boot.state`): 2 нештатных падения за 60 с автоматически откатывают в `tablet` (Прилив 2.0), ≥ 3 — в `legacy` (`Desktop.qml`). Любой режим можно закрепить вручную в `~/naomi/shell.env`.
- **Дизайн-система `Popka.Design` и C++ `MonolithSurface`:** G2-сквирклы (`g2_squircle.h`) на `QSGGeometryNode`, RHI-шейдеры `monolith_rim.{vert,frag}`, `monolith_bg.frag`, `nv12_rounded.frag`, переключение **Ночь (`#0E1014`) / День (`#EFEAE2`)** на лету и нулевые зависимости от `QtQuick.Controls`.
- **Модульный `HomeCanvas` и 6 виджетов (`WidgetLayoutController`):** независимые сетки `12×7` (альбом) и `7×12` (портрет), до 16 виджетов: **Часы**, **Медиа (MPRIS + обложки)**, **PopkaLink**, **Батарея (температура + живой VRR)**, **Заметки** (до 32 КБ + `NoteEditorSheet`) и **Пара окон** (запуск и мгновенный возврат уже открытых приложений в Split View).
- **Угловая эргономика и нативные оверлеи:** верхние углы `TopLeft`/`TopRight` сужены до `32%` (центральные `36%` свободны для вкладок браузера с задержкой 0 мс), опциональные нижние угловые жесты (`LeftContextPanel` + `RightControlPanel`), `AppSpaceSheet`, 7-раздельные `SolarisSettingsSheet`, опциональный экран блокировки `LockScreen` (скрытие текста уведомлений + блокировка краевых жестов), `ShotSelectV2` + `OcrResultCard` (офлайн Screen Lens OCR), `PowerMenuDialog` (подтверждение перезагрузки в One UI), `VolumeOsdV2` и светлая 33-клавишная клавиатура `"solaris-light"`.
- **Умная многозадачность и SRE-телеметрия:** Smart Split `35:65 / 50:50 / 65:35`, **3 Быстрые Сцены (`1 · 2 · 3`)**, aspect-locked **Floating PiP** и Freeform с клэмпом границ, **Закрепление в RAM**, профили приложений `AppSceneProfileRegistry`, протокол `xdg_activation_v1`, Waydroid LXC автозаморозка и read-only D-Bus метод `org.naomi.DeskTest /probe ShellState()`.

### 2. RT-тач, композитор GPU, 10× оптимизация Wayland/SHM и HWC2 VRR (`shell/touch/`, `shell/display/`, `shell/app/`)
- **Реалтайм-тач Android-уровня:** `EvdevTouch` (`SCHED_FIFO 15`, Gold **CPU 4** вместе с `NVT-ts` IRQ, точность `0,1 px`, 4-кадровый `EdgeDeferRing`, tap-to-wake с `EVIOCGRAB`), `PalmRejector`, VSync-синхронный `TouchResampler` (исправлен фазовый скачок и монотонные наносекунды), `LSQ2` + `SplineOverScroller`, контекстный Predictive Back и `ClientTouchRouter` с субпиксельной `24.8` прокруткой `125 Гц`.
- **Троттлинг скрытых поверхностей и постоянные SHM-буферы:** скрытые Wayland-окна не получают `frameStarted()` / `sendFrameCallbacks()`, отключают `redraw` и держат `bufferLocked` (`0%` фонового CPU/GPU), а `ShmRhiTexture::stageImage` переиспользует пару постоянных 20,7 МБ буферов `m_slabs[2]` без `mmap`/`munmap` на кадр.
- **Ускорение Adreno 650 и HWC2 VRR:** `QSGRenderThread` (`nice -8`, Gold/Prime `CPU 4–7`, `EGL_CONTEXT_PRIORITY_HIGH_IMG`), дисковый кэш шейдеров RHI (`naomi_rhi.qsbcache`), Early-Z `cutToOutline`, 7 аппаратных режимов VRR (`30 / 48 / 50 / 60 / 90 / 120 / 144 Гц`), UBWC, аппаратный ночной фильтр CTM (с дневным клэмпом) и нулевой расход в `HWC2_POWER_MODE_OFF`.

### 3. PopkaLink: второй монитор Windows 11, звук, общий ввод и PopkaTV (`host/`, `shell/display_rx/`, `chrome-cast/`)
- **Нативный Windows 11 хост (`host/`, C++20):** динамический виртуальный дисплей Parsec VDD (без «призрачных» мониторов), захват DXGI Desktop Duplication (+ GDI fallback) и асинхронное аппаратное кодирование Media Foundation HEVC/H.264.
- **Приёмник на планшете (`shell/display_rx/`, `SecondDisplayHost.qml`):** аппаратный декодер Qualcomm GStreamer (`amcviddec`) с тройной буферизацией NV12, транспорт по USB (`adb forward :47201`) и Wi-Fi UDP (`:47200`, gap-NACK), отдельный HiDPI-курсор и тач-жесты.
- **Звук ПК на 4 динамика, общий ввод и криптография:** системный звук Windows через WASAPI loopback (48 кГц), бесшовный перенос курсора за край экрана + `Win+Alt+P`, `X25519 + AES-256-GCM` Auth v2 HMAC и расширение **PopkaTV** (`chrome-cast/` MV3).

### 4. Зеркалирование `pipa → ПК` в 2.8K / 120 Гц + AES-GCM Wi-Fi UDP NACK (`shell/stream/`, `mirror/`)
- **2.8K / 120 Гц через Kona Venus (`/dev/video33`):** профили `2880×1800`, `2160×1350 @ 120 fps` и `1440×900`, Full Range, WebGL2 рендерер Catmull-Rom + FidelityFX CAS + IGN, честный HiDPI 1:1 и 10-bit HEVC (`RGBA16F`).
- **Гибкий шифрованный транспорт (`docs/WINDOWS-MIRROR.md`):** USB (`adb forward`), SSH-туннель (`ssh -W`) и опциональный **Wi-Fi UDP (`:8480`)** с шифрованием AES-128-GCM (`NE`) + HMAC (`NA`), выборочным gap-NACK и автооткатом на SSH TCP.

### 5. Система SM8250, автономность, безопасность и нативная камера (`device/`, `shell/naomid/`, `shell/apps/camera/`)
- **Dual-boot без потери Android:** Ubuntu Touch 26.04 LTS (Halium 13) на слоте `_b`, Android на `_a` не тронут; переключение в 1 тап из меню питания Solaris (`naomi-pipa-slot-switch`) и из Android (`tablet/boot-switch/`).
- **Тюнинг Snapdragon 870 (`SM8250`):** настроенный `ondemand` (`300 / 710 / 845 МГц` в простое), cpuset и IRQ-разводка (`KGSL → CPU1`, `MDSS → CPU2`, `NVT-ts → CPU4`, `WLAN_CE → CPU0–3`), UFS 3.1 `auto_hibern8` + `clkgate`, Adreno 650 `force_no_nap=0`, терморегулятор `quiet_therm` (`39 / 42 / 45 °C`), 4 ГБ `zstd` ZRAM, лимит заряда 80% (`night_charging`), динамический `wake_lock` и глубокий сон `deep`.
- **Режим «Дома / Вне дома / Авто» и VPN без утечки DNS (`device/pipa-mode`, `device/pipa-vpn`):** фаервол `iptables`/`ip6tables` (`PIPA_IN`/`PIPA_IN6`) с домашними правилами для SSH/DLNA и UDP `8480`/`47200`, автопереключение по SSID, рандомизация MAC и TUN VPN с DoH (`127.0.0.1:1053`).
- **Нативная GPU-камера (`shell/apps/camera/` → `naomi-camera`):** задняя 13 МП + зеркалированная фронтальная 8 МП через `libhybris` (`libcamera.so.1`) с постоянной `CameraRhiTexture`, зумом, тап-фокусом, вспышкой/фонариком, записью MP4 (`ffmpeg`) и CLI `--snap`/`--torch`.
- **Опциональные компаньоны (`extras/`):** Telegram Control Hub (`extras/tg-bot/`, 21 команда, защита `/pair`, DLNA) и Windows LAN ПК-агент (`extras/pc-agent/pc_agent.py`, подпись HMAC-SHA256 + RFC1918 guard).

---

## Установка и восстановление

- **Пошаговая инструкция на русском:** **[docs/PIPA-INSTALL.md](docs/PIPA-INSTALL.md)**
- **English Installation Guide:** **[docs/PIPA-INSTALL.en.md](docs/PIPA-INSTALL.en.md)**
- **Технический разбор железа `pipa` и Solaris Monolith:** **[docs/PIPA.md](docs/PIPA.md)** · **[docs/designs/solaris-monolith-ui-rewrite.md](docs/designs/solaris-monolith-ui-rewrite.md)**
- **Windows 11 Mirror и PopkaLink:** **[docs/WINDOWS-MIRROR.md](docs/WINDOWS-MIRROR.md)**

Экстренный возврат в Android (слот `_a`):

```sh
fastboot set_active a
fastboot reboot
```

---

## Тесты и CI

В **[GitHub Actions](.github/workflows/ci.yml)** автоматически прогоняются **86 Python/C++ unit-тестов и линтеров изоляции Solaris** (`tools/tests/`) и **15 Node-тестов Mirror** (`mirror/tests/`) на Linux и Windows, плюс на планшете прогоняются **31 нативный ARM64 QtTest/QuickTest** (`shell/tests/`) и живой 144 Гц бенчмарк `bench_solaris_144hz.py`:

```sh
python3 -m pip install -r extras/tg-bot/requirements.txt
python3 -m unittest discover -s tools/tests -v
node --test mirror/tests/keyboard.test.js mirror/tests/stream.test.js
python3 tools/tests/bench_solaris_144hz.py --ssh <TABLET_IP>
```

---

## Структура репозитория

| Папка | Назначение |
|---|---|
| `shell/` | Qt 6 / C++ / QML оболочка по умолчанию **Solaris Monolith** (`app/qml/shell_v2/`, `ui/Popka/Design/`, `app/shaders/monolith_rim.*`), резервный «Прилив 2.0» (`app/qml/tablet/`, `ui/Popka/Ui/`), RT-тач (`touch/`), `MonolithSurface` / виджеты / Smart Split / Workspaces / Профили / DropShelf (`compositor/`), `xdg_activation_v1`, приёмник 2-го монитора PopkaLink (`display_rx/`), HWC2 VRR (`display/`), демон `naomid/`, браузер, терминал, **нативная GPU-камера (`apps/camera/`)**, 3D-клавиатура и голос (`input/`), Venus-стример (`stream/`), нативные ARM64 тесты (`tests/`) |
| `host/` | Нативный Windows 11 хост **PopkaLink** (C++20): Parsec VDD, DXGI + MF HW HEVC/H.264, WASAPI 48 кГц, общие мышь/клавиатура, X25519 + AES-256-GCM, `CastServer` |
| `mirror/` | Electron-клиент зеркалирования для Windows 11 и macOS (2.8K / 120 Гц WebCodecs + WebGL2 CAS, AES-128-GCM Wi-Fi UDP NACK, `mirror/tests/`) |
| `chrome-cast/` | Расширение **PopkaTV** (MV3) для отправки видео и YouTube с ПК на планшет |
| `device/` | Скрипты и конфиги для планшета (`shell-prepare`, `install-shell.sh`, `devroot.sh`, `pipa-mode`, `pipa-vpn`, `naomi-pipa-slot-switch`) |
| `tablet/boot-switch/` | Android-приложение и плитка быстрой перезагрузки из Android (`_a`) в Ubuntu Touch (`_b`) |
| `extras/` | Опциональные `tg-bot/` (Telegram-центр управления) и `pc-agent/` (HMAC-SHA256 Windows LAN-агент) |
| `tools/` | Утилиты сборки/развёртывания (`pipa.py`, `mirror_win.py`), 86 автотестов и `bench_solaris_144hz.py` (`tools/tests/`) |
| `docs/` | Инструкции по установке, аудит железа `SM8250` и Solaris (`PIPA.md`, `designs/`), руководство Windows Mirror и живые скриншоты (`docs/img/`) |

---

## Дорожная карта, вклад и лицензия

- **[ROADMAP.md](ROADMAP.md)** — выполненные вехи и дальнейшее развитие порта.
- **[CHANGELOG.md](CHANGELOG.md)** — полная история релизов (`v0.1.0-pipa` → `v0.6.0-pipa`).
- **[CONTRIBUTING.md](CONTRIBUTING.md)** — как участвовать в разработке.
- Лицензия — **[MIT](LICENSE)** (основа — [PopaSpinka/PopkaPhone](https://github.com/PopaSpinka/PopkaPhone), порт Ubuntu Touch — [thespider2/ubuntu-touch-xiaomi-pipa](https://github.com/thespider2/ubuntu-touch-xiaomi-pipa)). Сторонние компоненты перечислены в **[THIRD-PARTY.md](THIRD-PARTY.md)**.
