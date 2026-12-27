# PopkaPhone OS (pipa) — Solaris Monolith UI/UX Rewrite

*   **Author:** nIzE-666
*   **Status:** Proposed
*   **Date:** 2026-12-27

--------------------------------------------------------------------------------

## Overview

Этот документ описывает модульное переписывание QML-слоя и UI-контроллеров планшетной оболочки `naomi-shell` для PopkaPhone OS на Xiaomi Pad 6 (`pipa`: 11" 8-битный IPS LCD `2880×1800` при DPR `2,0`, `1440×900 dp` ландшафт / `900×1440 dp` портрет, 7 аппаратных режимов VRR `30–144 Гц`, из которых `48–144 Гц` доступны для выбора пользователем, Adreno 650, 6 ГБ RAM / 5,4 ГиБ Linux, Qt 6.10 QML + RHI, Wayland + Waydroid + PopkaLink).

Направление **Solaris Monolith** объединяет планшетную многооконность (`Split View`, плавающее окно `Freeform`/`PiP` с парковкой к краю, `3 Workspaces`) со светлой и тёмной темами (**День / Ночь**), рассчитанными на 8-битный IPS LCD и удержание 11" планшета двумя руками (подключение аппаратной клавиатуры — редкий сценарий). Главный экран (`HomeCanvas`) отображает только пользовательские виджеты без сетки иконок приложений; каталог приложений и поиск (`OmniSearchModel`) вынесены в нижний лист `AppSpaceSheet`; системные панели разведены по краям (`LeftContextPanel`: уведомления, плеер MPRIS, `DropShelf`; `RightControlPanel`: вертикальные ползунки яркости/громкости и сетка системных переключателей) с двойным вызовом из суженных верхних (`32%`) и свободных нижних (`48×48 dp`) углов без конфликта с `Edge Back`.

Архитектурно переписывание устраняет монолит `TabletShell.qml` (2 984 строки), ветвление по 4 несовместимым схемам окон в `SplitStage.qml`, потерю жестов при откате в десктопный `legacy` и ключевые дефекты текущего планшетного UI (`F0216`, `F0305`, `F0569`, `F0570`, `F0579`, `F0582`, `F0585`, `F0592–F0597`, `F0619`, `F0622`), сохраняя существующее C++ ядро композитора и ввод без переписывания.

### Глоссарий и системный контекст

*   **`naomi-shell` / `eglfs_naomi`:** основная оболочка и Wayland-композитор PopkaPhone OS поверх кастомного QPA-драйвера HWC2 (`shell/display/naomi_hwc.cpp`) с буферами libhybris. Запускается systemd-юнитом `naomi-shell.service` (`StartLimitIntervalSec=60`, `StartLimitBurst=4`; в `device/install-shell.sh` на `pipa` нет директивы `OnFailure=naomi-safe.service`, поэтому 4 падения за 60 с оставляют экран чёрным).
*   **`naomid`:** системный D-Bus демон оборудования (`org.naomi.Phone`), обслуживающий батарею, заряд, Wi-Fi, Bluetooth (BlueZ), аудио, датчики освещённости/ориентации, тепловой/энергетический профиль (`Perf`) и смену A/B-слота загрузки.
*   **`PopkaLink` (`DisplayRxService`, `win-mirror`, `extras/pc-agent`):** подсистема приёма видеопотока NV12 (до 120 к/с) с Windows-хоста (второй экран планшета) с обратной передачей мультитача/указателя и синхронизацией буфера обмена (текст до 32 КБ).
*   **`DropShelf` (`DropShelfModel`):** системная полка-буфер в `LeftContextPanel` (до 12 элементов: пути файлов, текст, ссылки), поддерживающая перетаскивание из файлового менеджера и закрепление.
*   **Вспомогательные утилиты и сервисы `pipa`:** `pipa-mode` (переключатель профиля устройства/режима сети), `pipa-tg-proxy` (локальный прокси Telegram), `Parakeet STT` (`naomi-voice-stt`, офлайн голосовой ввод RU+EN), `Screen Lens OCR` (выделение области экрана с распознаванием текста), перезагрузка в Android / One UI (`naomiSystemTools.bootAndroid()`, смена слота `_b` → `_a` через `naomid` и `bootctl`).
*   **Внутренние C++ примитивы композитора:**
    *   `WebSurface` (`shell/app/web_surface.{h,cpp}`) — общий C++ элемент Qt Quick для отображения Wayland `xdg_toplevel` поверхностей (Linux-программы, Telegram, Stream Tube, Camera, DeepSeek, Claude, игры). Флаг `WebSurface.opaque` задаётся до привязки `shellSurface`, чтобы `OutlineCut` настроил непрозрачный материал узла текстуры.
    *   `WebLink` / `TermLink` — локальные сокет-мосты к процессам браузера `naomi-web` (`shell/apps/web/`) и терминала (`shell/term/`).
    *   `StreamInput` (`shell/stream/stream_input.cpp`) — маршрутизатор клавиатурного и указательного ввода; проверяет динамические QML-свойства `commandKeys` (строго на элементе с фокусом `focus`, `line 393`), а также `androidKeys`, `gameKeys`, `naomiInput`, `textCommit` (вверх по цепочке `parentItem()`, `lines 392–415, 603–605`).
    *   `AndroidMove` (`shell/app/android_move.{h,cpp}`) — координатор асинхронного изменения размера окна Waydroid через `naomid Android.ResizeTask` (`130–400 мс`).
    *   `PadKeys` (`naomiPadKeys`), `AppSceneProfile` — маппинг клавиш геймпада на целевой `QQuickItem` и профили частоты/декораций для приложений.
    *   `DeskProbe` (`org.naomi.DeskTest /probe`) — D-Bus интерфейс SRE-диагностики (`Sample()`, `Trace()`, `Gc()`, `Scene()`). Метод `Sample()` уже переписан на lock-free async-signal-safe обход `ucontext_t` (`shell/app/desk_probe.cpp:136-185`, исходный дедлок `F0172` закрыт).
*   **Термины тач-конвейера (`shell/touch/gesture_recognizer.{h,cpp}`):** `LSQ2` (метод наименьших квадратов 2-го порядка для оценки скорости жеста), `Zero-Snap Interrupt` (подхват пружины в полёте без скачка), `EdgePending` (буферизация касания у кромки до определения направления свайпа или отпускания пальца), `HomeDrag` / `RecentsHold` / `QuickSwitchArc` (нижние жесты поверх окон: домой / пауза в обзор / свайп по горизонтали между последними приложениями), `ShadeLeft` / `ControlCenterRight` (состояния вытягивания левой/правой панели), `SmartBack` (упорядоченная обработка возврата: 1. скрыть клавиатуру → 2. закрыть оверлей → 3. передать `Back` активному окну → 4. вернуться на главный экран).
*   **Соответствие существующих QML-глобалов C++ сервисам (`shell/app/main.cpp`):** `naomiDisplay` (`DisplayStats`), `naomiPower` (`Power`), `naomiPhone` (`PhoneClient`), `naomiSystemTools` (`SystemTools`), `naomiApps` (`AppLauncher`), `naomiAndroid` (`AndroidApps`), `naomiGames` (`GameLibrary`), `naomiPadKeys` (`PadKeys`), `naomiKeyboard` (`KeyboardContext`), `naomiStream` (`StreamService`), `naomiDisplayRx` (`DisplayRxService`), `naomiDesk` (`DesktopScreen`), `naomiWM` (`TabletWindowManager`), `naomiGesture` (`SystemGestureRecognizer`), `naomiSprings` (`SpringEngine`), `naomiRotation` (`RotationAnimator`), `naomiProfiles` (`AppSceneProfile`), `naomiTabletBridge` (`TabletStatusBridge`), `naomiOmniSearch` (`OmniSearchModel`), `naomiDropShelf` (`DropShelfModel`), `naomiShot` (`DeskShot`).

--------------------------------------------------------------------------------

## The Problem

1.  **Фиксированный главный экран и конфликтующая верхняя кромка:** `HomeDashboard.qml` жёстко закрепляет часы, карточку системной телеметрии и верхнюю полосу состояния; пользователь не может убрать их или собрать свой набор виджетов. В `shell/touch/gesture_recognizer.cpp:175-177` вся верхняя грань разделена 50/50 под `TopLeft`/`TopRight`, из-за чего касания по центру верхней кромки (вкладки браузера и элементы верхней полосы) перехватываются в `EdgePending`, а на 11" планшете в двухручном хвате дотягиваться до верхних углов неудобно.
2.  **Только тёмная тема и квантование градиентов на 8-битном IPS LCD:** `ThemePriliv.qml` и `DeskStyle.qml` задают только тёмно-синюю палитру (`#0C1426` / `#182642`), что ухудшает читаемость при дневном освещении; фоновые градиенты без дитеринга дают ступенчатость на 8-битной матрице.
3.  **Монолитный `TabletShell.qml` и 4 несовместимых контракта окон:** `TabletShell.qml` (2 984 строки) смешивает отслеживание PID, запуск Waydroid, агрегацию каталога приложений, жесты, маршрутизацию уведомлений и чтение 8 `.conf`-файлов, а `SplitStage.qml` (872 строки) ветвится через `hasOwnProperty` и динамический `Qt.binding` в `syncSlots()`. Это порождает регрессии:
    *   `F0570` — клик по уведомлению в `NotificationsPanel` удаляет запись до доставки payload в обработчик;
    *   `F0582` — накопление динамических `Qt.binding` при переключении слотов `SplitStage`;
    *   `F0585` — искажение пропорций снапшотов окон в обзоре при портретной ориентации и Split `35/65`;
    *   `F0569` — несинхронный подъём оверлеев при появлении клавиатуры `naomiKeyboard.insetHeight`;
    *   `F0579` — хрупкая JS-эвристика статуса VPN в QML;
    *   `F0592` — зависание флага запуска Waydroid при обрыве сессии;
    *   `F0593` — `pendingGoHome` не отменяется при активации задачи;
    *   `F0594` — ложное сопоставление нового окна при одновременных запусках;
    *   `F0595`/`F0597` — коллизии и утечки записей `taskId` при закрытии/перезапуске окон;
    *   `F0596` — коллизия отложенного слота `pendingSplitApp` при параллельном запуске приложений;
    *   `F0619` — выход за границы массива `keys[h.key]` в `Keyboard.qml` при мультитач-смене раскладки;
    *   `F0622` — залипание `KeyboardPanel.shown > 0` при `open = false` поверх прерванного свайпа;
    *   `F0216` — отсутствие ключей `minUpper`/`backend` в `PhoneClient::m_charge` до первого ответа `naomid`;
    *   `F0305` — безусловный сдвиг сцены на `m_imeInsetHeight * 0.45` в `TabletWindowManager::recomputeImePan()` даже когда курсор выше клавиатуры;
    *   `F0188`/`F0189` — риск use-after-free при неверном порядке разрушения контроллеров и `QQmlApplicationEngine` в `main.cpp`.
4.  **3 несогласованные системы токенов и жёсткая связь с `desktop/`:** текущий `tablet/` зависит от `DeskStyle.qml`, `Naomi.Ui/Theme.qml` и `ThemePriliv.qml` и напрямую импортирует 35 активных файлов `shell/app/qml/desktop/`.
5.  **Отсутствие отката после кадра 0 и единого снимка состояния оболочки:** `DesktopScreen::loadScene()` откатывает лишь синхронные ошибки компиляции корня QML и сразу переводит планшет в десктопный `legacy` без тач-жестов. Падение в рантайме после первого кадра не перехватывается, а 4 падения за 60 с приводят к остановке `naomi-shell.service` без восстановления.

Для решения этих проблем миграция разбита на 3 этапа: **Фаза 0** (C++ фундамент, жесты, 3-ступенчатый откат, диагностика), **Фаза 1** (подфазы **1A** и **1B**: дизайн-система `Popka.Design`, изолированное дерево `shell/app/qml/shell_v2/`, карантин `shell_v2/adapters/` без правок `desktop/`, автотесты и 144 Гц гейт) и **Фаза 2** (переписывание встроенных окон и списание `desktop/`/`tablet/`/`Popka.Ui`). Настоящий документ специфицирует **Фазу 0 и Фазу 1 (1A + 1B)**; Фаза 2 оформляется отдельной спецификацией.

--------------------------------------------------------------------------------

## Goals & Non-Goals

### Goals

*   **G1 — Бюджет 120–144 Гц на Adreno 650 и автономность IPS LCD:** удержать целевые пороги фреймтайма, простоя, памяти и термального профиля, зафиксированные в разделе `Non-Functional Requirements`.
*   **G2 — Двухполярная дизайн-система `Popka.Design` (Ночь / День):** единый модуль `shell/ui/Popka/Design/` с палитрами Ночь (`#0E1014`, IPS-контраст без синего оттенка) и День (`#EFEAE2`), контрастом текста `>= 4,5:1` (WCAG AA), 8-битным IGN-дитерингом фона (`monolith_bg.frag`, `blending: false`) и дневной палитрой `"solaris-light"` для экранной клавиатуры без перезаписи `keyboard.ini`.
*   **G3 — Холст виджетов, отдельный лист приложений и двусторонняя эргономика панелей:**
    *   `HomeCanvas` — холст с 0 иконок приложений и 6 встроенными виджетами (`Часы`, `Медиа`, `PopkaLink`, `Батарея`, `Заметки` с модальным редактором, `Пара приложений`), раздельными сетками для ландшафта (`12×7`) и портрета (`7×12`) и атомарным сохранением через `QSaveFile`.
    *   `AppSpaceSheet` — нижний лист с верхним рядом закреплённых/недавних и сохранённой Split-парой, категориями, сеткой `AppIcon.qml` и поиском `OmniSearchModel`.
    *   `LeftContextPanel` (уведомления + MPRIS + `DropShelf`) и `RightControlPanel` (вертикальные ползунки яркости/громкости + сетка переключателей) с вызовом из верхних (`32%`) и опциональных нижних (`48×48 dp`) углов без задержки на центральных `36%` верхнего края и без конфликта с `Edge Back` и клавиатурой.
*   **G4 — Многооконный и функциональный паритет:** перенос в `shell_v2/` рабочих режимов `Split View` (`35/50/65`, вертикальный Split в портрете `900×1440`), плавающего окна (`Freeform` со свободным ресайзом углов или `System PiP` с парковкой к краю в язычок `28×96 dp`), `3 Workspaces`, `RecentsOverlay`, `PopkaLink` (`SecondDisplayHost` без `desktop/`), `Waydroid`, `ShotSelectV2` + `Screen Lens OCR`, `VolumeOsdV2`, `PowerMenuDialog` (с нативным диалогом перезагрузки в Android / One UI), опционального `LockScreen` (переключатель в настройках) и 7-раздельных настроек `SolarisSettingsSheet`.
*   **G5 — Чистая модульность, безопасность отката и устранение регрессий:**
    *   Единый контракт `ShellWindowHost` (`0` вызовов `hasOwnProperty` и `0` динамических `Qt.binding` в `WorkspaceStage.qml`);
    *   3 новых C++ компонента (`WidgetLayoutController`, `AppCatalogController` и тонкий `SolarisSettings` в `naomi-compositor`, с 0 инклюдов `shell/app/` и 100% покрытием `ctest`) + точечные фиксы в существующих C++ синглтонах (без дублирования D-Bus, без `QProcess` и без циклических CMake-зависимостей);
    *   Нативные хосты в `shell_v2/hosts/` для Wayland, Waydroid и PopkaLink + карантин `shell_v2/adapters/` с **нулевым `git diff` в `shell/app/qml/desktop/`**;
    *   3-ступенчатый откат `solaris → tablet → legacy` с rolling 60-с `Boot-Crash Sentinel`;
    *   Устранение `F0216`, `F0305`, `F0569`, `F0570`, `F0579`, `F0582`, `F0585`, `F0592–F0597`, `F0619`, `F0622` и 3-уровневая проверка (C++ `QtTest`/`ctest`, статический/headless QML-контур, замеры 144 Гц на `pipa`).

### Non-Goals

*   **NG1 — Переписывание C++ ядра ОС и композитора:** `eglfs_naomi`, `TouchPipeline`, `SpringEngine`, `DisplayRxService`, `AppLauncher`, `naomid`, `StreamService` и ядро `TabletWindowManager` переиспользуются без переписывания (вносятся только точечные исправления из `Detailed Implementation Plan`).
*   **NG2 — Переписывание встроенных окон и списание `desktop/`/`tablet/`/`Popka.Ui` в Фазе 1:** нативное переписывание `FilesV2`, `KeyboardV2`, `TermV2`, `PreviewV2`, `WebChromeV2`, вынос `sudo`-вызовов в `naomid` и удаление `desktop/`, `tablet/`, `Popka.Ui` вынесены в Фазу 2.
*   **NG3 — C++ `AppIconProvider` в Фазе 1:** асинхронный `QQuickAsyncImageProvider` (альфа-кроп, OKLCH/WCAG-подложка, кэш PNG и зависимость `libqt6svg6`) отложен в Фазу 2 (в Фазе 1 используется `AppIcon.qml` на базе `Popka.Ui/AppIconTile.qml`).
*   **NG4 — Синхронизация темы сторонних клиентов и системные порталы в Фазе 1:** D-Bus сервис `org.freedesktop.portal.Settings`, протокол смены темы в `WebLink`/`naomi-web`, авторежим `themePolarity: "auto"`, `QWaylandXdgDecorationManagerV1` и Wayland `xdg_wm_base.ping`/`pong` ANR отложены в Фазу 2. В Фазе 1 карантинные `legacy_adapter`-окна сохраняют тёмный хром `DeskStyle`.
*   **NG5 — Тяжёлый live-блюр, расширение `win-mirror` и неподдерживаемые форм-факторы:** live Gaussian/Kawase blur поверх 120–144 Гц контента, прямая пересылка файлов на Windows (`PopkaLink Edge Portal`), телефонные режимы Pixel 5 (`redfin`), `Stage Edge Strip`, боковые панельные жесты по центру граней и настольная плотность `Tokens.densityScale` с подсказкой клавиши `Super`.

## Open Questions

Открытых вопросов нет; принятые архитектурные решения зафиксированы в `Technical Plan` и `Alternatives Considered`.

--------------------------------------------------------------------------------

## Critical User Journeys (CUJs)

### CUJ 1: Пробуждение и настройка `HomeCanvas` с виджетом «Заметки»

*   **Given:** Планшет `pipa` в режиме `NAOMI_SHELL_MODE=solaris`, тема `День` (`#EFEAE2`), на `HomeCanvas` 0 виджетов, в `SolarisSettings` включён опциональный `lockScreenEnabled = true` (в Фазе 1B; при `false` планшет пробуждается сразу на `HomeCanvas`).
*   **When:** Пользователь пробуждает экран, видит `LockScreen` (`z:60`, часы, активный трек MPRIS, заголовки уведомлений без приватного `body`, все системные жесты в `SystemGestureRecognizer` отключены), свайпает вверх (`>= 120 dp`), попадает на пустой `HomeCanvas` (0 иконок), делает долгое нажатие по холсту (или касается кнопки `+` в правом нижнем углу холста), добавляет виджеты «Часы» (`4×2`) и «Заметки» (`4×3`), касается «Заметок» для редактирования текста, вводит заметку с экранной клавиатуры, закрывает редактор и поворачивает планшет в портрет (`900×1440 dp`).
*   **Then:**
    *   `NoteEditorSheet` открывается модально в слое `SystemOverlays` (`z:40`, изолирован от `TabletWindowManager::imePanOffset`) и привязывается `1:1` над `naomiKeyboard.insetHeight`, используя `Flickable` + `TextEdit` (`QtQuick`, без зависимости от `QtQuick.Controls`).
    *   Экранная клавиатура (`LegacyKeyboardAdapter` + `styleOverride: "solaris-light"`) отображается в светлой палитре без изменения `~/.config/naomi/keyboard.ini`; баги `F0619` и `F0622` не воспроизводятся.
    *   Текст и координаты сохраняются атомарно через `QSaveFile` в `~/.config/naomi/solaris/{notes.json,widgets.json}` (права `0600`).
    *   При повороте в портрет виджеты раскладываются в отдельной сетке `7×12` без наложений и возвращаются на исходные места в ландшафте `12×7`.
    *   В покое на `HomeCanvas` нет активных QML-анимаций (`framesInIdle <= 1` за 5 с, `CPU < 0,5%`).

### CUJ 2: Поиск и запуск приложений из `AppSpaceSheet`

*   **Given:** Пользователь находится на `HomeCanvas` (в ландшафте `1440×900` или портрете `900×1440`), установлено `>= 40` приложений Linux/Waydroid/встроенных.
*   **When:** Пользователь свайпает вверх от нижней полосы `BottomGestureBar` (или касается нижней пилюли), листает `AppSpaceSheet` при 144 Гц, вводит в поиск `2+2*10` или название приложения, а затем запускает приложение касанием (или долгим нажатием выбирает запуск в `Split View` / `Freeform`).
*   **Then:**
    *   `AppSpaceSheet` открывается без промежуточного режима; верхний ряд показывает до 4 закреплённых/недавних приложений и сохранённую Split-пару.
    *   При открытии экранной клавиатуры лист поднимается `1:1` над `naomiKeyboard.insetHeight` (`F0569`).
    *   Прокрутка `>= 40` плиток `AppIcon.qml` и фильтрация `AppCatalogController` (`QSortFilterProxyModel`) идут без пропущенных кадров на 144 Гц (`p95 <= 6,94 мс`, `0` пересозданий делегатов).
    *   `naomiOmniSearch.resultsModel` выдаёт математический результат (`kind: "calc"`) или отфильтрованный список приложений; запуск проходит через `AppCatalogController::launchApp(appId, targetSlot)` и `TabletWindowManager` с точным `launchToken` (`F0594`, `F0596`).

### CUJ 3: Двусторонние панели из верхних и нижних углов без конфликта с `Edge Back` и клавиатурой

*   **Given:** Открыт браузер `naomi-web` (`LegacyWebAdapter`) или `Files` (`LegacyFilesAdapter`); на фоне играет MPRIS-трек и пришло уведомление от Telegram.
*   **When:** Пользователь касается вкладок по центру верхнего края, делает свайп от левого края по центру (`Edge Back`), затем тянет левую и правую панели диагонально от нижних углов (`48×48 dp`) и сверху от углов (`32%`), нажимает на уведомление в `LeftContextPanel`, а в `RightControlPanel` регулирует яркость, переключает `Ночь ↔ День` и выбирает частоту VRR (`48–144 Гц`).
*   **Then:**
    *   Центральные `36%` верхнего края не попадают в `EdgePending` (0 мс задержки на вкладках браузера).
    *   `Edge Back` в средней зоне `y ∈ [64 .. H - 56]` не перехватывает панельные жесты; при открытой экранной клавиатуре нижние углы автоматически отключаются.
    *   Смена `Ночь ↔ День` плавно перекрашивает `monolith_bg.frag` через `uThemeMix` (`150 мс`, `0` FBO), атомарно обновляет `Tokens`, включает `"solaris-light"` на клавиатуре и временно обнуляет `DisplayStats::nightWarmth` днём (с восстановлением прежнего значения при возврате в Ночь).
    *   Клик по уведомлению в `LeftContextPanel` сначала передаёт payload в обработчик активации задачи и только затем вызывает `dismissNotification(id)` (`F0570`); список уведомлений ограничен `max 45%` высоты панели, не вытесняя `DropShelf`.

### CUJ 4: Многооконность (`Split View`, `Freeform` / `PiP` с парковкой к краю, `3 Workspaces`)

*   **Given:** Открыт `naomi-web` на Рабочем пространстве 1, Telegram запущен в фоне, к планшету подключён Windows-хост по PopkaLink (120 к/с NV12).
*   **When:** Пользователь переводит Telegram в `Split View` рядом с браузером, перетаскивает разделитель `50/50 → 65/35`, открывает `PopkaLink` в `System PiP` (`60 Гц`), затем переключает плавающий слот на третье окно в `Floating Freeform`, тянет его угол для изменения размера, паркует плавающее окно к правому краю в язычок `28×96 dp`, возвращает его касанием и переключается на Рабочее пространство 2 (с открытым Waydroid).
*   **Then:**
    *   Во время перетаскивания Split-разделителя и угла `Floating Freeform` активен `liveResizing = true` (`0` Wayland `configure` во время движения, ровно `1` финальный `configure` при отпускании — в том числе для `LegacyWebAdapter` через `stableArea`).
    *   `PopkaLink` в `slotRole === "pip"` применяет `DisplayStats` PiP-приоритет `60 Гц` (не сбрасываемый сменой глобальной частоты или сменой фокуса окна) и рисует G2-скруглённые углы в `nv12_rounded.frag` без промежуточного FBO.
    *   Припаркованное плавающее окно (`floatingDockedEdge != 0`) регистрирует зону исключения в `SystemGestureRecognizer`, поэтому касание и свайп с язычка `28×96 dp` не вызывают `Edge Back`.
    *   В портрете `900×1440 dp` Split View автоматически перестраивается в вертикальный (`верх/низ`).
    *   Waydroid обрезает `DecorCaptionView` (`hiddenPx = 64`), сбрасывает флаг запуска по TTL `90 с` и при падении сессии (`F0592`), удерживает снапшот при асинхронном ресайзе (`mover.resizing`, до `600 мс`) и принимает ввод через свойства `StreamInput`.

### CUJ 5: Полноэкранный `immersiveMode` и обработка сбоев окон (ANR Waydroid / краш)

*   **Given:** Пользователь смотрит полноэкранное видео в Stream Tube или работает в полноэкранном `PopkaLink` (`immersive == true`), а в другом окне Waydroid перестаёт отвечать или Linux-процесс завершается аварийно.
*   **When:** Пользователь случайно задевает верхний или нижний угол экрана; затем срабатывает 12-секундный QML-таймер зависания в `AndroidSurfaceHost` или `AppLauncher::exited` с ненулевым кодом.
*   **Then:**
    *   В `immersiveMode` первый свайп из любой краевой/угловой зоны показывает полупрозрачный индикатор `ImmersiveGuardPill` на `2 с`, и только повторный свайп открывает панель; в полноэкранном `PopkaLink` `suppressThreeFinger = true` отключает глобальный 3-пальцевый скриншот.
    *   `ShellWindowHost` эмитит `stuckDetected(taskId)` / `exited(taskId, exitCode)` в `WorkspaceStage`, который выставляет `unresponsive = true` на задаче/хосте, показывает неблокирующий баннер («Перезапустить» / «Закрыть»), снимает `cgroup.freeze` и очищает слот без зависших записей (`F0595`/`F0597`).

### CUJ 6: Аварийный откат `solaris → tablet → legacy` и SRE-диагностика

*   **Given:** На устройстве включён `NAOMI_SHELL_MODE=solaris`; в обновлении QML/шейдера возникает ошибка загрузки или падение процесса.
*   **When:** `naomi-shell` стартует с битым `SolarisShell.qml` или падает 2 раза в скользящем окне `60 с`, либо инженер снимает снимок состояния по SSH.
*   **Then:**
    *   При синхронной ошибке загрузки `SolarisShell.qml` или при `crashes == 2` в окне `60 с` оболочка автоматически запускается в `tablet` (`TabletShell.qml`), сохраняя `TouchPipeline`, `TabletWindowManager` и клавиатуру, и выводит уведомление через `TabletStatusBridge::pushNotification`. При `crashes >= 3` в окне `60 с` (или отказе `tablet`) срабатывает третья ступень — `legacy` (`Desktop.qml`), чьи конфиги `~/.config/naomi/desktop/*.conf` остались обратно совместимыми и рабочими.
    *   При повреждении `~/.config/naomi/solaris/{widgets.json,notes.json}` контроллер сначала пытается восстановиться из `.bak`, а при отказе переименовывает битый файл в `.corrupt` и деградирует в пустой `HomeCanvas`.
    *   Вызов `org.naomi.DeskTest /probe ShellState()` возвращает JSON-снимок состояния оболочки (без секретов и текстов заметок), а `Sample()` работает без дедлока (`desk_probe.cpp:136-185`).

--------------------------------------------------------------------------------

## Technical Plan (Architecture)

### 1. Слоистая архитектура и границы CMake

Новая оболочка строится в изолированном дереве `shell/app/qml/shell_v2/` и модуле дизайн-системы `shell/ui/Popka/Design/`. Чтобы исключить циклические зависимости CMake и обеспечить прямое unit-тестирование всех 3 новых контроллеров в `naomi-solaris-tests` (без линковки исполняемого файла `naomi-shell`), все 3 новых контроллера и `MonolithSurface` делаются самодостаточными и размещаются в `naomi-compositor` (с 0 инклюдов `shell/app/`, по паттерну callback-хуков `TabletWindowManager::LifecycleHooks`):

*   **`naomi-compositor` (`shell/compositor/`, независимая статическая библиотека, только публичный `Qt6::{Core,Gui,Qml,Quick,DBus}`, без `Qt6::QuickPrivate` и без инклюдов `shell/app/`):**
    *   существующие `TabletWindowManager`, `TabletStatusBridge`, `OmniSearchModel`, `DropShelfModel`, `SpringEngine`, `RotationAnimator`, `AppSceneProfile`;
    *   новые самодостаточные компоненты: `g2_squircle.h`, `MonolithSurface` (Scene Graph `QSGGeometryNode`), `WidgetLayoutController` (сетки `12×7`/`7×12`, `widgets.json`/`notes.json`), `AppCatalogController` (чистая агрегация 4 источников + `QAbstractListModel`/`QSortFilterProxyModel` + подача в `OmniSearchModel` + сигналы запуска), `SolarisSettings` (6 JSON-ключей в `solaris/shell.conf` + реактивный `activeShellMode` + `rootBackdropColor`, без прямой ссылки на `DisplayStats`).
*   **`naomi-shell` (`shell/app/`, исполняемый файл, линкующий `naomi-compositor`):**
    *   существующие сервисы `DisplayStats`, `Power`, `PhoneClient`, `SystemTools`, `AppLauncher`, `AndroidApps`, `GameLibrary`, `DisplayRxService`, `DesktopScreen`, `DeskProbe`, `WebLink`, `TermLink`, `KeyboardContext`;
    *   связка в `main.cpp` (~40 строк wiring: передаёт списки `SystemTools::linuxApps`/`AndroidApps::apps`/`GameLibrary` в `AppCatalogController`, подписывается на `AppCatalogController::externalLaunchRequested`, связывает `SolarisSettings::isDayChanged` с `DisplayStats::setDaylightClamp` и датчики `PhoneClient` с `Power`/`RotationAnimator` строго в режиме `solaris`).

```text
+---------------------------------------------------------------------------------+
|  Hardware & OS Layer (existing, untouched core)                                 |
|  eglfs_naomi HWC2 (30..144 Hz) | evdev TouchPipeline | naomid D-Bus | Wayland   |
+----------------------------------------+----------------------------------------+
                                         |
                                         v
+---------------------------------------------------------------------------------+
|  naomi-compositor (shell/compositor/, static lib, 0 shell/app headers)          |
|  TabletWindowManager (sole task/slot/workspace owner, F0593-F0597, F0305)       |
|  TabletStatusBridge | OmniSearchModel (+QALM) | DropShelfModel | SpringEngine   |
|  [NEW] WidgetLayoutController (12x7 / 7x12, QSaveFile widgets/notes)            |
|  [NEW] AppCatalogController (10 flagship + linux/android/games + QALM/proxy)    |
|  [NEW] SolarisSettings (6 keys in solaris/shell.conf + activeShellMode)         |
|  [NEW] MonolithSurface (QSGGeometryNode, per-vertex RGBA) + g2_squircle.h       |
+----------------------------------------+----------------------------------------+
                                         | linked by naomi-shell & naomi-solaris-tests
                                         v
+---------------------------------------------------------------------------------+
|  naomi-shell (shell/app/, executable)                                           |
|  DisplayStats (+VRR arbitration, daylight clamp, m_nightWarmth) | Power         |
|  PhoneClient (+BT 4-arg pairing, F0216, sensorsMirror) | SystemTools (+vpnAct)  |
|  AndroidApps (+F0592 TTL/reset, launchingCount, seen) | DesktopScreen (+timings)|
|  DeskProbe (+ShellState callback) | main.cpp (wiring for solaris mode only)     |
+----------------------------------------+----------------------------------------+
                                         | QML Context / Registered Types
                                         v
+---------------------------------------------------------------------------------+
|  Popka.Design (shell/ui/Popka/Design/)  +  shell_v2 (shell/app/qml/shell_v2/)   |
|  Tokens.qml (Night/Day, bgShaderUrl) | monolith_bg.frag.qsb | AppIcon | Controls|
|  SolarisShell.qml (composition root)                                            |
|   |-- z:0   BackgroundLayer (inline Item + monolith_bg.frag, blending: false)   |
|   |-- z:10  HomeCanvas (6 widgets, 0 app icons, editMode)                       |
|   |-- z:20  WorkspaceStage + WindowFactory (ShellWindowHost: hosts + adapters)  |
|   |-- z:30  SystemChrome (inline Item: StatusStrip + BottomGestureBar)          |
|   |-- z:40  SystemOverlays (inline Item: AppSpaceSheet, LeftContextPanel,       |
|   |         RightControlPanel, RecentsOverlay, NoteEditorSheet,                 |
|   |         LegacyPreviewAdapter, SolarisSettingsSheet / LegacySettingsAdapter, |
|   |         ShotSelectV2, ShotThumbV2, OcrResultCard, VolumeOsdV2,              |
|   |         AndroidLaunchOverlay, RotateHintPill, ImmersiveGuardPill,           |
|   |         PowerMenuDialog)                                                    |
|   |-- z:50  LegacyKeyboardAdapter (Naomi.Ui/KeyboardPanel + styleOverride)      |
|   |-- z:55  SoftwareNightFilter (Rectangle, active only if !hardwareNightFilter)|
|   +-- z:60  LockScreen (optional, Phase 1B) + DiagnosticHud                     |
+---------------------------------------------------------------------------------+
```

### 2. Три режима оболочки, Rolling Boot-Crash Sentinel и жизненный цикл старта

*   **Единый выбор режима (`NAOMI_SHELL_MODE=solaris|tablet|legacy`):**
    *   На время разработки Фаз 0, 1A и 1B значением по умолчанию на `pipa` остаётся `tablet` (переключение в `solaris` через `/home/phablet/naomi/shell.env`; неизвестные значения логируются с предупреждением и приводятся к `tablet`).
    *   `DesktopScreen::setFallbackQml(QString)` заменяется на `setFallbackChain(QList<ShellEntry>)` (`{modeName, qmlPath}`):
        *   `solaris`: `solaris (qml/shell_v2/SolarisShell.qml)` → `tablet (qml/tablet/TabletShell.qml)` → `legacy (qml/desktop/Desktop.qml)`;
        *   `tablet`: `tablet` → `legacy`;
        *   `legacy`: одноэлементная цепочка `[legacy]`.
    *   **Исключение `ReferenceError` в `Main.qml:23`:** `DesktopScreen` конструируется в `main.cpp:358` *после* `engine.load(Main.qml)` (`main.cpp:260`), поэтому реактивный `Q_PROPERTY(QString activeShellMode ...)` живёт на **`SolarisSettings` (`naomiSolaris`)**, который регистрируется в `QQmlContext` **до** `engine.load(Main.qml)`. На старте `solarisSettings.setActiveShellMode(targetMode)` получает выбранный (или пониженный sentinel-ом) режим, а после создания `DesktopScreen` сигнал `desktop.activeShellModeChanged` синхронизирует `solarisSettings.setActiveShellMode(...)`.
*   **Rolling 60-с Boot-Crash Sentinel (выполняется в начале `main()` до `engine.load(Main.qml)`):**
    *   Хранит JSON `{"cleanExit": bool, "startMs": int64, "crashes": [epochMs, ...]}` через `QSaveFile` в `qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/naomi-solaris-boot.state"`.
    *   Если запрошен `solaris`: читает файл; если `cleanExit == false`, добавляет `startMs` в `crashes` и удаляет записи старше `60 000 мс` (синхронно с `StartLimitIntervalSec=60` systemd).
    *   Порядок проверки порогов: если `crashes.size() >= 3` → понизить до `legacy`; иначе если `crashes.size() == 2` → понизить до `tablet` (не очищая массив `crashes`, чтобы на 3-м краше сработала 3-я ступень).
    *   Записывает `{"cleanExit": false, "startMs": now, "crashes": ...}` перед загрузкой QML. В обработчиках штатного выхода (`UnixSignals::terminate`, рестарт с кодом `75`, `QGuiApplication::aboutToQuit`) подключается запись `cleanExit = true` (исключая ложные откаты при `systemctl restart naomi-shell`).
    *   После загрузки сцены отката отправляет уведомление через существующий `TabletStatusBridge::pushNotification(...)` с указанием режима и причины отката.
*   **Полярный фон `Main.qml:23` и согласование `TouchPipeline` при откате `solaris → tablet`:**
    *   В `shell/app/qml/Main.qml:23` цвет корневого `Window` задаётся 3-ветвевой формулой поверх уже зарегистрированного `naomiSolaris`: `color: naomiSolaris.activeShellMode === "legacy" ? Theme.canvas : (naomiSolaris.activeShellMode === "tablet" ? "#0C1426" : naomiSolaris.rootBackdropColor)`.
    *   Сразу после `desktop.showNative()` в `main.cpp:419` условие `if (tabletShellMode && !desktop.usedFallback())` заменяется на **`if (desktop.activeShellMode() != QLatin1String("legacy"))`**, а `else`-ветка включает `keyboard->setManualOnly(true)`; контекстное свойство `naomiShellMode` обновляется фактическим `desktop.activeShellMode()`. Тем самым откат `solaris → tablet` полностью сохраняет `TouchPipeline`, `LifecycleHooks` и клавиатуру.
    *   Подписка датчиков `PhoneClient::sensorsMirror()` в C++ (`main.cpp`) и вызов `DisplayStats::setDaylightClamp(...)` активируются **только при `desktop.activeShellMode() == "solaris"`**, исключая гонки с `TabletShell.qml:266-284` и `Desktop.qml:25-32`.

### 3. Модульный C++ слой (3 новых компонента в `naomi-compositor` + точечные фиксы синглтонов)

Все 3 новых C++ компонента инстанцируются в `main.cpp` **после** существующих сервисов и **до** `QQmlApplicationEngine` (исключая UAF `F0188`/`F0189`), и регистрируются как контекстные свойства (`naomiAppCatalog`, `naomiWidgets`, `naomiSolaris`).

| Компонент (C++ / `naomi-compositor`) | Владение состоянием (без split-brain) | Ключевые контракты и модели данных |
| :--- | :--- | :--- |
| **`WidgetLayoutController`** | Единственный владелец раскладок `HomeCanvas` и текста «Заметок». | Двойная сетка `12×7` (ландшафт) и `7×12` (портрет) с раздельными координатами `(col, row, colSpan, rowSpan)` и greedy-packer при первом появлении виджета в новой ориентации. Статический белый список 6 виджетов (`clock`, `media`, `popkalink`, `battery`, `notes`, `app_pair`). Атомарная запись (`QSaveFile`, `0600`) в `storageDir/{widgets.json,notes.json}` (`schemaVersion: 1`, восстановление из `.bak` до `.corrupt`). Лимиты: `maxWidgets = 16`, `maxNoteChars = 32768`; флаг `suspended`. |
| **`AppCatalogController`** | Агрегирует 10 канонических встроенных/флагманских записей (`files`, `web`, `term`, `camera`, `telegram`, `streamtube`, `deepseek`, `claude`, `popkalink`, `settings`), Google Play / Android Settings (при Waydroid) и динамические списки `linuxApps`/`androidApps`/`games` (поступают через сеттеры из `main.cpp`). Напрямую обновляет `OmniSearchModel::setAppsCatalog()`. | Дедупликация по `appId.toLower()` с приоритетом `builtin > linux > android > game` (скрытие дубликата `org.telegram.messenger*` в `all` без поиска). Экспортирует `Q_PROPERTY` `catalogModel` (`QAbstractListModel`), `filteredModel` (`QSortFilterProxyModel`), `pinnedAndRecent`, `Q_INVOKABLE` `togglePin`, `resolveAppId`, `launchApp(appId, targetSlot)` (выдаёт `launchToken` в `TabletWindowManager` и эмитит `builtinLaunchRequested` / `externalLaunchRequested`). |
| **`SolarisSettings`** | Хранит строго 6 параметров оболочки Solaris (`~/.config/naomi/solaris/shell.conf`, JSON через `QSaveFile`, `0600`) и реактивный `activeShellMode`. Не держит указатель на `DisplayStats` и не модифицирует `desktop/*.conf`. | Свойства: `themePolarity ("dark"\|"light")`, `bottomCornerPanels (true)`, `lockScreenEnabled (false)`, `reducedMotion (false)`, `clock24h (true)`, `diagnosticHud (false, переопределяется NAOMI_HUD=1)`, `activeShellMode`, `isDay`, `rootBackdropColor` (`#0E1014` / `#EFEAE2`), `storageDir` для тестов. |

**Точечные доработки существующих C++ синглтонов (Фаза 0 — чинят все 3 режима оболочки):**

*   **`TabletWindowManager` (`naomi-compositor`):** остаётся единственным владельцем `m_tasks`, `m_workspaces[3]`, `floatingDockedEdge` и `m_appPairs`. Исправляет `F0305` в `recomputeImePan()`, добавляет `Q_PROPERTY(bool pendingGoHome ...)` (сброс в `activateTask()`, `F0593`), уникальные `taskId` через `Q_INVOKABLE allocateTaskId(kind, key)` (`F0595`/`F0597`), таблицу `registerPendingLaunch` / `consumePendingLaunchSlot(appId, pid)` с TTL `8 с` (`F0594`/`F0596`), флаг `unresponsive` в `Task`/`tasks()` и счётчик `waylandConfigureCount`.
*   **`AndroidApps` (`naomi-shell`):** исправляет `F0592` непосредственно внутри класса — добавляет таймер TTL `90 с` на `m_launchedAt`, очистку в приватном `sessionGone()`, `Q_PROPERTY(int launchingCount)` / `Q_PROPERTY(QStringList launchingPackages)`, `Q_INVOKABLE markWindowShown(pkg)` и хранение `bool seen() const` (`m_seen`).
*   **`PhoneClient` (`naomi-shell`):** исправляет `F0216` (`{"minUpper", 50}` и `{"backend", "none"}` в `m_charge`), добавляет `BusMirror *sensorsMirror() const`, и переносит 4-аргументную стейт-машину BlueZ-паринга (`Bluetooth::Pairing(address, name, code, mode)` → `btPairingActive`, `btPairingAddress`, `btPairingDevice`, `btPairingPin`, `btPairingMode`, `confirmBtPairing(bool)`).
*   **`SystemTools` (`naomi-shell`):** экспортирует `Q_PROPERTY(bool vpnActive READ vpnActive NOTIFY changed)` по формуле `!m_activeProfile.isEmpty() || isVpnStatusActive(m_status)` (убирает JS-эвристику `F0579` в `shell_v2`).
*   **`DisplayStats` (`naomi-shell`):** реализует единый арбитраж VRR (`PopkaLink PiP 60 Гц` > `thermalCap` > `appProfileHz` > `baseRefreshHz` без затирания `display/refreshHz`), экспортирует `appOverrideHz` и `selectableRefreshRates` (`hz >= 48`, исключая `30 Гц` `m_idleHz` из `naomi_hwc.h:162`), хранит `m_nightWarmth` (персистится в `QSettings("naomi","shell")` `display/nightWarmth`) и добавляет идемпотентный `setDaylightClamp(bool on)` с `m_daylightClamped` и `m_savedNightWarmth`.
*   **`TabletStatusBridge` (`naomi-compositor`):** дочитывает MPRIS `mpris:artUrl`, `mpris:length`, `Position` (`mediaArtUrl`, `mediaLengthUs`, `mediaPositionUs`, сброс при исчезновении плеера); расширяет `handleDbusNotify`/`pushNotification` сохранением `"appIcon"` рядом с фактическими ключами `"id"`, `"app"`, `"title"`, `"body"`, `"urgency"`, `"timestamp"`, `"timeText"`.
*   **`OmniSearchModel` (`naomi-compositor`):** добавляет `Q_PROPERTY(QAbstractListModel *resultsModel READ resultsModel CONSTANT)` с инкрементальным обновлением и всеми фактическими ролями (`kind`, `title`, `subtitle`, `icon`, `accent`, `canSplit`, `payload`, `appType`, `appId`, `app`, `pkg`, `game`), сохраняя `QVariantList results` для `tablet`/`legacy`. `DropShelfModel` (`<= 12` элементов, ключи `"type"`, `"filePath"`, `"payload"`, `"thumb"`, `"source"`, `"ts"`) остаётся на `QVariantList`.

### 4. Конвейер жестов (`SystemGestureRecognizer`) без конфликтов

Изменения локализованы в `shell/touch/gesture_recognizer.{h,cpp}` и полностью сохраняют `TouchPipeline` (`NG1` — без внедрения `TouchCancel`):

```text
+------------ 32% ------------+------- 36% -------+------------ 32% ------------+
| TopLeft (y <= 20 dp)        |  FREE CENTER ZONE | TopRight (y <= 20 dp)       |
| -> LeftContextPanel         |  (Tabs / Pill)    | -> RightControlPanel        |
+-----------------------------+-------------------+-----------------------------+
| L-Edge (excl. docked spine) |                   | R-Edge (excl. docked spine) |
| x <= 18 dp                  |   App / Canvas    |         x >= W - 18 dp      |
| y in [64 .. H - 56]         |                   |         y in [64 .. H - 56] |
| -> Edge Back                |                   |         -> Edge Back        |
+---------------+-------------+-------------------+-------------+---------------+
| BottomLeft    |       Bottom Strip (48 .. W - 48)*            | BottomRight   |
| 48x48 dp      |       y >= H - 24 dp (apps/overlays only)     | 48x48 dp      |
| L-bezel 24 dp |       up: HomeDrag / RecentsHold              | L-bezel 24 dp |
| diag inward ->|       horiz: QuickSwitchArc                   | <- diag inward|
| LeftPanel**   |       (on HomeCanvas: BottomGestureBar QML)   | RightPanel**  |
+---------------+-----------------------------------------------+---------------+
*  When !bottomCornersEnabled (tablet mode), Bottom Strip stays full-width [0..W].
** BottomLeft / BottomRight active only when bottomCornersEnabled &&
   !m_keyboardVisible && !m_overlayOpen && !m_lockScreenActive;
   when m_lockScreenActive == true, classifyEdge() immediately returns EdgeZone::None.
```

*   **Защита `LockScreen`:** при `m_lockScreenActive == true` `classifyEdge()` **первой строкой возвращает `EdgeZone::None`**, а 3-пальцевый скриншот блокируется — ни `EdgeZone::Bottom` (`HomeDrag`), ни `Edge Back`, ни панели не перехватывают жест разблокировки вверх (`>= 120 dp`).
*   **Сужение `TopLeft` / `TopRight` (`gesture_recognizer.cpp:175-177`):** угловые зоны `x <= 0.32 * W` и `x >= 0.68 * W` освобождают центральные `36%` верхнего края от `EdgePending`.
*   **Нижние дублёры `BottomLeft` / `BottomRight` без перекрытия с `Bottom` и клавиатурой:**
    *   При `m_bottomCornersEnabled`: `EdgeZone::Bottom` ограничен строгим интервалом `x > 48.0f && x < m_widthDp - 48.0f`, а `BottomLeft`/`BottomRight` занимают L-кромку `24 dp` внутри `48×48 dp` (`x <= 48.0f && y >= m_heightDp - 48.0f` с `x <= 24.0f || y >= m_heightDp - 24.0f`, симметрично справа). При `!m_bottomCornersEnabled` (`tablet`) `EdgeZone::Bottom` сохраняет полную ширину.
    *   Нижние углы автоматически отключаются при `m_keyboardVisible || m_overlayOpen || m_lockScreenActive`. В состоянии `EdgePending` для `BottomLeft`/`BottomRight` при сдвиге `hypot(dx, dy) > 14.0f` вне диагонального конуса (`inward <= 0 || -dy <= 0 || ratio < 0.45f || ratio > 2.2f`) выполняется немедленный ранний переход в `PassToClient` (без ожидания 180 мс).
    *   Вводится `ShadeOrigin { Top, Bottom }`: при входе из нижнего угла `inward = (Left ? dx : -dx)`, `inwardVel = (Left ? vel.vx : -vel.vx)`, `pull = hypot(max(0, inward), max(0, -dy))`, `progress = clamp(pull / 260.0f, 0, 1)`, `diagVel = (inwardVel - vel.vy) * 0.7071f`, а `emit shadeFinished(side, open, m_shadeOrigin == ShadeOrigin::Bottom ? qreal(diagVel) : qreal(vel.vy))` передаёт положительную скорость открытия в пружину.
*   **Защита припаркованного окна, `immersiveMode` и `PopkaLink`:**
    *   `setEdgeExclusionBand(int side, float yMinDp, float yMaxDp)` (`side`: `-1` левый край, `+1` правый, `0` очистка всех; передача `yMinDp >= yMaxDp` очищает край) исключает язычок `28×96 dp` из `EdgeZone::Left`/`Right`.
    *   В `checkImmersiveGuard()` обрабатываются `BottomLeft`/`BottomRight` (`"bottom-left"`/`"bottom-right"`).
    *   `suppressThreeFinger` (полноэкранный `PopkaLink`) отключает оба 3-пальцевых условия в `processFrame()`.
*   **Вызов `AppSpaceSheet` на `HomeCanvas`:** при `!m_hasActiveWindow && !m_overlayOpen` `classifyEdge()` возвращает `EdgeZone::None`; свайп вверх и тап обрабатывает QML-компонент `BottomGestureBar.qml` (`x ∈ (48 .. W - 48)`).

### 5. Единый контракт окна `ShellWindowHost`, `WindowFactory` и карантин `shell_v2/adapters/`

`WorkspaceStage.qml` управляет только экземплярами `ShellWindowHost` (`0` `hasOwnProperty`, `0` динамических `Qt.binding` в `syncSlots()` — геометрия привязана через `anchors.fill: parent`, устраняя `F0582`). Создание и уничтожение хостов по событиям C++ (`naomiApps.deskWindow`, `naomiAndroid.window`, `naomiApps.exited`, `naomiWM.closeTaskRequested`, `naomiWM.psiEvictionNotice`, `naomiDisplayRx.switchModeRequested`, `naomiGames.gamepadsChanged`, `naomiAppCatalog.builtinLaunchRequested`) централизовано в `shell_v2/stage/WindowFactory.qml`.

#### Контракт `shell_v2/stage/ShellWindowHost.qml`

*   **Входные свойства (Stage → Host):** `required string taskId`, `required string appId`, `required string windowKind` (`"wayland"|"android"|"popkalink"|"legacy_adapter"`), `bool active`, `bool hosted`, `string slotRole` (`"none"|"fullscreen"|"split_primary"|"split_secondary"|"freeform"|"pip"`), `bool liveResizing`, `bool unresponsive`, `real cornerRadius`, `QtObject shellBridge`.
*   **Динамические свойства для `StreamInput` (`shell/stream/stream_input.cpp:392-415,603-605`):** `commandKeys` объявляется непосредственно на дочернем фокусируемом элементе (`TermView`/`WebSurface`/`AndroidSurface`), которому `ShellWindowHost::takeFocus()` передаёт Qt-фокус (`stream_input.cpp:393` проверяет `commandKeys` строго на `focus`); `androidKeys`, `gameKeys`, `naomiInput`, `textCommit` объявляются на хосте/surface-контейнере.
*   **Выходные свойства (Host → Stage, readonly):** `bool ready`, `bool immersive`, `bool prefersChromeless`, `bool supportsSplit`, `bool supportsPip`, `real naturalAspect`, `Item snapshotSource`, `Item rawSurfaceItem`.
*   **Методы:** `takeFocus()`, `requestClose(bool force)`, `bool handleBack()`, `applySceneProfile(var profile)`, `bool canAcceptDrop()`, `bool handleFileDrop(point localPt, var paths)`, `openDeepLink(var payload)`.
*   **Сигналы (Host → Stage):** `activated(string taskId)`, `readyChanged()`, `closeCompleted(string taskId)`, `exited(string taskId, int exitCode)`, `titleChanged(string taskId, string title)`, `immersiveChanged(string taskId, bool immersive)`, `stuckDetected(string taskId)`.

#### Распределение хостов и адаптеров в Фазе 1 (`0 diff` в `shell/app/qml/desktop/`)

1.  **Нативные оконные хосты (`shell_v2/hosts/`, 0 импортов `desktop/`):**
    *   `WaylandSurfaceHost.qml`: напрямую поверх C++ `WebSurface` для всех Linux/Wayland-приложений (Telegram, Stream Tube, Camera, DeepSeek, Claude, игры). Выставляет `WebSurface.opaque` до `shellSurface`, задаёт свойства указателя/тача `WebSurface`, вызывает `naomiPadKeys.setTarget(rawSurfaceItem, gamePath, system)`, блокирует `fit()`/`sendMaximized()` пока `liveResizing === true` и инкрементирует `naomiWM.incrementConfigureCount()` при реальном `configure`.
    *   `AndroidSurfaceHost.qml`: напрямую поверх `AndroidSurface` + `AndroidMove` (обрезка `DecorCaptionView` `hiddenPx = 64`, начальный `toplevel.sendMaximized(sizePx)`, `PointHandler` для фокуса, `naomiAndroid.wheel`, вызовы `mover.setPreview(...)`/`mover.commitResize()` и удержание `liveResizing`-снапшота до `mover.resizing == false` с таймаутом `600 мс`, 12-с QML `Timer` для `stuckDetected(taskId)`). Глобальные вызовы `naomiAndroid.setSeen(anyVisible)` и `naomiAndroid.setWindows(anyOpen)` агрегируются в `WorkspaceStage.qml`.
    *   `SecondDisplayHost.qml`: однократная адаптация `tablet/SecondDisplayView.qml` под `Popka.Design/Tokens` + `DisplayVideoPlane` (zero-copy `QSGTextureProvider`) + QML `ShaderEffect` с `nv12_rounded.frag.qsb` и `blending: cornerRadiusPx > 0.0` (полноэкранные 120 к/с идут без блендинга; в PiP выставляется `DisplayStats::setPipRefreshOverride(60)`). Повторная переработка `SecondDisplayV2` в Фазе 2 не требуется.
2.  **Карантинные оконные адаптеры (`shell_v2/adapters/`, реализуют `ShellWindowHost`, `0 diff` в `desktop/`):**
    *   `LegacyWebAdapter.qml` (`WebWindow` + замороженный `Item stableArea` + вызов `naomiWM.incrementConfigureCount()` при коммите `stableArea` + `WebState` + оверлей `WebMenu`/`WebBookmarks` через `shellBridge` + обработчики `naomiWeb`);
    *   `LegacyFilesAdapter.qml` (`FilesWindow` + `Item deskProxy` с полным контрактом D&D/Preview/Term + перевод координат в корневой `SolarisShell` через `mapToItem` для открытия `LeftContextPanel` при `globalX <= 24 dp` и сброса файлов в `naomiDropShelf.addFiles(paths)`);
    *   `LegacyTermAdapter.qml` (`TermWindow` + замороженный `Item stableArea` + `TermState` + `textMenu` + `pendingTermCommand`; фокус передаётся в `TermView` для `commandKeys`).
    *   На время Фазы 1 тёмный хром `DeskStyle` (`#0C1426`) внутри этих 3 адаптеров является принятым компромиссом до Фазы 2.
3.  **Карантинные неоконные адаптеры (`shell_v2/adapters/`, НЕ наследуют `ShellWindowHost`):**
    *   `LegacySettingsAdapter.qml` (`z:40`, временная обёртка Фазы 1A поверх `tablet/TabletSettingsWindow.qml`, получает `cfg`/`screen`/`pad`/`touch`/`ui`/`term` из `LegacyDesktopSettings` и `desk`-колбэки из `shellBridge`; удаляется в Фазе 1B);
    *   `LegacyPreviewAdapter.qml` (`z:40`, модальный light-box поверх `PreviewWindow.qml` с `Item deskProxy` и реальными `width`/`height`);
    *   `LegacyKeyboardAdapter.qml` (`z:50`, поверх `Naomi.Ui/KeyboardPanel.qml` с `styleOverride: Tokens.isDay ? "solaris-light" : ""`, передачей `naomiKeyboard.setRect(...)` с учётом поворота и `naomiKeyboard.setInsetHeight(panel.effectiveInsetHeight)`);
    *   `LegacyDesktopSettings.qml` (активен только в `SolarisShell`: держит 6 `QtCore.Settings` групп `mouse`/`trackpad`/`screen`/`interface`/`term`/`gamepad` для `naomiStream.{mouse,trackpad,screen}`, `naomiKeyboard.suppressAutoShow`, Фазы 1A `LegacySettingsAdapter` и раздела `input` в `SolarisSettingsSheet`; изменения в `input` сохраняются в тех же обратно-совместимых INI-ключах `desktop/{mouse,trackpad,gamepad}.conf`, что и в `TabletShell.qml`).
4.  **`liveResizing` и снапшоты `RecentsOverlay`:**
    *   Во время `liveResizing === true` `ShellWindowHost` активирует эфемерный `Loader { active: host.liveResizing }` с `ShaderEffectSource { live: false; hideSource: true }` и `textureSize` `0,5×` физических пикселей (`<= 5,1 МБ`, освобождается при отпускании).
    *   Снапшоты карточек `RecentsOverlay` захватываются асинхронно `grabToImage` (в реальных пропорциях `width/height`, `F0585`) при переключении от видимого окна до скрытия в `hiddenPool`, с иконкой-заглушкой при отсутствии кэша.

### 6. Рендер-конвейер Adreno 650 @ 144 Гц и `Popka.Design`

*   **`shell/ui/Popka/Design/Tokens.qml` (`pragma Singleton`):** единый синглтон двух полярностей:
    *   **Ночь:** `bg: "#0E1014"`, `surface1: "#181B21"`, `surface2: "#22262F"`, `surface3: "#2B303B"`, `rim: "#26FFFFFF"`, `rimHighlight: "#47FFFFFF"`, `rimSoft: "#14FFFFFF"`, `scrim: "#8A050608"`, `textPrimary: "#F4F5F7"`, `textSecondary: "#A7AEBC"`, `textMuted: "#6F7785"`, `accent: "#E54826"`, `ok: "#34C759"`, `warn: "#F5A623"`, `danger: "#FF453A"`.
    *   **День:** `bg: "#EFEAE2"`, `surface1: "#FCFBF8"`, `surface2: "#F5F1EA"`, `surface3: "#EAE4DA"`, `rim: "#2415181E"`, `rimHighlight: "#CCFFFFFF"`, `rimSoft: "#1215181E"`, `scrim: "#5215181E"`, `textPrimary: "#15181E"`, `textSecondary: "#4E5663"`, `textMuted: "#7A828F"`, `accent: "#E54826"`, `ok: "#1E8E3E"`, `warn: "#C47F00"`, `danger: "#D93025"`.
    *   **Общие токены:** `rXs: 8`, `rSm: 12`, `rMd: 18`, `rLg: 24`, `rSheet: 28`, пружины (`springResponse: 0.28`, `springDamping: 0.88`), `hairline: 1.0 / Math.max(1.0, (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0)`, `readonly property url bgShaderUrl: Qt.resolvedUrl("shaders/monolith_bg.frag.qsb")`.
*   **Фоновый шейдер `monolith_bg.frag`:** `ShaderEffect` с обязательным **`blending: false`**, pure-float IGN-дитерингом (`±0,5/255`), радиальным градиентом и интерполяцией `uThemeMix` (`duration: (naomiSolaris.reducedMotion || naomiPhone.perf.thermalLevel >= 2) ? 0 : 150`, **0 байт crossfade-FBO**).
*   **C++ `MonolithSurface` (`QQuickItem` + `QSGGeometryNode` в `naomi-compositor`):**
    *   Используется для 5–12 крупных контейнеров (виджеты `HomeCanvas`, `AppSpaceSheet`, панели, `NoteEditorSheet`); делегаты скроллируемых списков строятся на нативных батчащихся `Rectangle`.
    *   Геометрия G2-суперэллипса (`|x|^5 + |y|^5 = 1`) вынесена в общий заголовок `shell/compositor/g2_squircle.h` и переиспользуется в `MonolithSurface`, `outline_cut.cpp` и `desktop_screen.cpp`.
    *   Строит 2 узла без широкой теневой полосы: (1) непрозрачное выпуклое G2-ядро (`fillColor.alpha == 255`, **оба** материала `setMaterial(&blendedCore)` и `setOpaqueMaterial(&opaqueCore)` с отдельными `QSGMaterialType*`), (2) тонкое внешнее кольцо `1–2 px` (сглаживание краёв + верхний блик с premultiplied alpha).
    *   Цвета упакованы в компактные вершины `struct MonolithVertex { float x, y; uint8_t r, g, b, a; }` (12 Б/вершина, `layout(location=0) vec2 aPos; layout(location=1) vec4 aColor`), так что `QSGMaterial::compare() == 0` и `QSGBatchRenderer` сводит все `MonolithSurface` в **2 draw calls** (1 opaque Early-Z + 1 blended rim). Панели анимируются сдвигом/масштабом при `opacity: 1.0`.
*   **Целевой расчётный бюджет кадра Adreno 650 (подлежит проверке на устройстве в `bench_solaris_144hz.py`):** `monolith_bg.frag` (оценка `~0,15 мс`) + батч `MonolithSurface` (оценка `~0,30–0,45 мс`) + батч нативных `Rectangle`/текста (оценка `~0,20 мс`) — суммарно целевой бюджет `< 1,0 мс` при `2880×1800 @ 144 Гц` (окно кадра `6,94 мс`).

### 7. Композиция слоёв `SolarisShell.qml` и паритет

*   **`HomeCanvas` (`z:10`):** сетка `12×7` / `7×12` поверх `naomiWidgets`, 6 виджетов (`ClockWidget`, `MediaWidget`, `PopkaLinkWidget`, `BatteryWidget`, `NotesWidget`, `AppPairWidget`), каждый в `Loader` error-boundary; режим редактирования по долгому нажатию (перетаскивание, ресайз за нижний-правый угол, удаление `×`, выход тапом по пустому полю или `SmartBack`); кнопка `+` на пустом холсте открывает `WidgetPickerTray`; при `stageMode != "home"` выставляется `naomiWidgets.suspended = true`.
*   **`WorkspaceStage` (`z:20`):** Fullscreen, Split View (`35/50/65`, вертикальный в портрете `900×1440`), один активный плавающий слот (`Freeform` с 4 углами ресайза `36×36 dp` или `System PiP`; оба режима поддерживают парковку `floatingDockedEdge != 0` к левому/правому краю в язычок `28×96 dp`), 3 Workspaces, `1:1` IME-подъём по `naomiKeyboard.insetHeight`.
*   **`SystemChrome` (`z:30`, внутренний слой `SolarisShell.qml`):** `StatusStrip` (`20 dp` без фона в свободных центральных `36%`) и `BottomGestureBar` (центральная полоса `x ∈ (48 .. W - 48), height: 36 dp`).
*   **`SystemOverlays` (`z:40`, внутренний слой `SolarisShell.qml`, снизу вверх по внутреннему `z`):** `1: AppSpaceSheet`, `2: RecentsOverlay`, `3: LeftContextPanel / RightControlPanel`, `4: SolarisSettingsSheet (или LegacySettingsAdapter в 1A)`, `5: NoteEditorSheet`, `6: LegacyPreviewAdapter`, `7: WebBookmarksOverlay`, `8: ShotSelectV2 / ShotThumbV2 / OcrResultCard`, `9: VolumeOsdV2 / AndroidLaunchOverlay / RotateHintPill / ImmersiveGuardPill`, `10: PowerMenuDialog` (с нативным диалогом подтверждения перезагрузки в Android / One UI).
*   **`LegacyKeyboardAdapter` (`z:50`)**, **`SoftwareNightFilter` (`z:55`, активен только при `!naomiDisplay.hardwareNightFilter && naomiDisplay.effectiveNightWarmth > 0`)** и **`LockScreen` + `DiagnosticHud` (`z:60`):**
    *   Опциональный `LockScreen` (Фаза 1B, `naomiSolaris.lockScreenEnabled`, по умолчанию `false`): активируется при `naomiPower.displayOn: false → true`, выставляет `naomiGesture.lockScreenActive = true`, скрывает `body` уведомлений до разблокировки, снимается свайпом вверх `>= 120 dp` или скоростью `vy < -450 dp/с`. Режим AOD (`dozing`) на IPS LCD не используется (`docs/PIPA.md`).

### 8. Диагностика и наблюдаемость (SRE)

*   **`DeskProbe::ShellState()` (`org.naomi.DeskTest /probe`):** read-only D-Bus метод на GUI-потоке через callback `std::function<QJsonObject()>` из `main.cpp` (без изменения сигнатуры конструктора `DeskProbe`, без паролей и текстов заметок):
    *   `{shellMode, fallbackReason, themePolarity, orientation, gesture{state, immersiveMode, bottomCornersEnabled, lockScreenActive}, wm{stageMode, workspace, primary, secondary, floating, floatingMode, floatingDockedEdge, frozenPids, waylandConfigureCount}, hosts[{taskId, appId, kind, ready, hosted, active, unresponsive, pid, rect}], android{state, seen, asleep, frozen, launchingCount}, display{refreshHz, baseRefreshHz, appOverrideHz, fps, p95Ms, drops, guiPolishSyncMs, renderThreadMs, framesInIdle, activeAnimations}, widgets{count, suspended}, lastErrors[]}` (кольцевой буфер `lastErrors` до 32 записей; `hosts[]` и `activeAnimations` читаются с корня `SolarisShell` через `desktop.rootItem()`).
*   **CPU фазовые тайминги в `DesktopScreen::showNative()`:** `beforeSynchronizing`, `afterSynchronizing`, `beforeRendering`, `afterRendering` (`Qt::DirectConnection` на `QSGRenderThread`) с потокобезопасной публикацией `PhaseTimingSnapshot` и `Q_PROPERTY` (`guiPolishSyncMs`, `renderThreadMs`, `framesInIdle`) на `DesktopScreen` (подсчёт `framesInIdle` в скользящем 5-с окне при отсутствии касаний/ввода). Сырой `GL_EXT_disjoint_timer_query` **не используется** (опора на `DisplayStats` present-fence, lock-free `DeskProbe::Sample()` и `/sys/class/kgsl/kgsl-3d0/gpubusy`).
*   **Структурированное логирование и HUD:** `Q_LOGGING_CATEGORY`: `naomi.shell.v2.{host,widgets,controllers,shaders,fallback}`; `DiagnosticHud` (`NAOMI_HUD=1` как override в `SolarisSettings::diagnosticHud()`).

--------------------------------------------------------------------------------

## Alternatives Considered

### Alternative A: Визуальные направления Aether Glass, Obsidian Aero и Kinetic Liquid

*   **Pros:** Aether Glass использует 1/4-res live Kawase blur для полупрозрачного стекла; Obsidian Aero минимизирует заполнение за счёт строго тёмной палитры; Kinetic Liquid расширяет `shell/ui/Naomi/Ui/shaders/morph.frag` в деформируемый SDF-док.
*   **Cons:** 1/4-res live-блюр Aether Glass на `2880×1800` поверх 120–144 Гц контента добавляет многопроходный FBO-рендеринг и снижает контраст текста над светлыми веб-страницами; Obsidian Aero не поддерживает дневную полярность для бликующего IPS LCD; Kinetic Liquid требует постоянной синхронизации деформируемых SDF-форм и хитбоксов касания.
*   **Reason for Rejection:** Отклонено по техническому и эргономическому компромиссу: для 8-битного IPS LCD в дневном и ночном использовании требуется двухполярная непрозрачная палитра с аппаратным Early-Z (Solaris Monolith), тогда как отдельные приёмы (G2-суперэллипс и пружины `SpringValue`) перенесены без live-блюра.

### Alternative B: Наследование `HomeDashboard.qml` или постоянная сетка иконок (iPadOS SpringBoard)

*   **Pros:** Минимальный объём правок QML при сохранении `HomeDashboard.qml`; сетка иконок на Home даёт запуск приложений в 1 касание без открытия дополнительного листа.
*   **Cons:** Сохранение `HomeDashboard.qml` оставляет фиксированные часы, телеметрию и массивную верхнюю полосу без настраиваемого холста; постоянная сетка иконок на главном экране перегружает пространство и подчёркивает разнородность иконок Linux/Waydroid/Windows.
*   **Reason for Rejection:** Отклонено по продуктовым требованиям: главный экран должен оставаться чистым настраиваемым холстом виджетов, а частые приложения и Split-пары доступны в верхнем ряду `AppSpaceSheet`.

### Alternative C: 6 новых C++ контроллеров-фасадов vs 3 самодостаточных контроллера в `naomi-compositor`

*   **Pros:** Единообразный «фасадный» слой в QML, скрывающий существующие сервисы `naomiPhone`/`naomiPower`/`naomiDisplay`/`naomiWM`.
*   **Cons:** Все аппаратные и D-Bus сервисы уже реализованы в C++. Дублирование их в `NetworkController` и `SystemPowerController` создаёт параллельный QML API и двойной каскад сигналов `BusMirror`; отдельный `TaskSurfaceController` поверх `TabletWindowManager` порождает split-brain по задачам; размещение контроллеров со ссылками на `shell/app/` внутри `naomi-compositor` создаёт циклическую зависимость CMake.
*   **Reason for Rejection:** Отклонено по критерию простоты и тестируемости: 3 самодостаточных контроллера в `naomi-compositor` (`WidgetLayoutController`, `AppCatalogController`, `SolarisSettings`) + точечные фиксы в существующих синглтонах решают все задачи без дублирования состояния и собираются напрямую в `naomi-solaris-tests`.

### Alternative D: Единая монолитная Фаза 1 (~55 файлов разом) vs подфазы 1A и 1B

*   **Pros:** Отсутствие временной обёртки `LegacySettingsAdapter` поверх `TabletSettingsWindow.qml`.
*   **Cons:** Переписывание с нуля 7-раздельных Настроек, `ShotSelectV2` и `LockScreen` одновременно с ядром оболочки откладывает первый замер 144 Гц на `pipa` на недели и увеличивает риск регрессий.
*   **Reason for Rejection:** Отклонено в пользу подфаз **1A** (ядро Solaris + временная обёртка работающего `TabletSettingsWindow.qml` вне `desktop/` → ранний 144 Гц гейт) и **1B** (`SolarisSettingsSheet`, опциональный `LockScreen`, `ShotSelectV2`, `PowerMenuDialog`, документация).

### Alternative E: Полноэкранный `ShaderEffect` / `OpacityMask` для карточек vs C++ `MonolithSurface` (`QSGGeometryNode`)

*   **Pros:** Чисто QML-реализация без C++ `QSGGeometryNode` (меньше C++ кода).
*   **Cons:** `OpacityMask` и `layer.enabled: true` создают offscreen FBO на каждый контейнер, кратно увеличивая расход VRAM и пропускной способности памяти Adreno 650; фрагментный SDF-шейдер на всей площади карточки отключает аппаратный Early-Z из-за `blending: true`.
*   **Reason for Rejection:** Отклонено по бюджету GPU/VRAM: `MonolithSurface` с per-vertex RGBA и непрозрачным G2-ядром сводит все крупные контейнеры в 2 draw calls без offscreen FBO.

### Alternative F: Встроенное `TextEdit` внутри виджета «Заметки» vs модальный `NoteEditorSheet`

*   **Pros:** Редактирование текста непосредственно внутри карточки на `HomeCanvas`.
*   **Cons:** При появлении экранной клавиатуры (`304 dp`) виджет в нижней половине сетки перекрывается и требует сложного скролла всей сетки и координации с `TabletWindowManager::imePanOffset`.
*   **Reason for Rejection:** Отклонено по надёжности IME: модальный `NoteEditorSheet` в слое `z:40` изолирован от `imePanOffset` и привязывается `1:1` над `naomiKeyboard.insetHeight` в обеих ориентациях.

### Alternative G: Вызов боковых панелей по центру граней vs верхние (`32%`) + нижние (`48×48 dp`) углы

*   **Pros:** Небольшая дистанция свайпа с боковых сторон.
*   **Cons:** Прямой конфликт с `Edge Back` и горизонтальными свайпами приложений (Telegram, галереи, браузер).
*   **Reason for Rejection:** Отклонено из-за конфликта жестов: сужение верхних углов до `32%` освобождает центр верхней кромки, а опциональные нижние углы `48×48 dp` (отключаемые при клавиатуре, оверлеях и блокировке) дают доступ большими пальцами без конфликта с `Edge Back` и `EdgeZone::Bottom`.

### Alternative H: C++ `AppIconProvider` в Фазе 1 vs `AppIcon.qml` (на базе `Popka.Ui/AppIconTile.qml`)

*   **Pros:** Единая цветовая нормализация иконок через OKLCH/WCAG и кэширование альфа-кропа.
*   **Cons:** Требует проверки зависимости `libqt6svg6` в `device/install-shell.sh`, реализации дискового кэша `/userdata/naomi/cache/icons_v2/` и асинхронной очереди `QThreadPool` в Фазе 1.
*   **Reason for Rejection:** Отложено в Фазу 2 (`NG3`): переиспользование `AppIconTile.qml` (`Rectangle` + `1 px` контур + центрированный `Image` 68%, `0` шейдеров) закрывает визуальный контур без задержки Фазы 1A.

### Alternative I: Карантин всех 8 типов окон в `adapters/` vs нативные хосты для Wayland/Waydroid/PopkaLink

*   **Pros:** Быстрая обёртка `desktop/game/GameWindow.qml` и `desktop/android/AndroidWindow.qml`.
*   **Cons:** Сохраняет зависимость от `DeskWindow.qml`, `DeskStyle.qml` и `Naomi.Ui` на основном потоке приложений, блокируя унификацию `ShellWindowHost`.
*   **Reason for Rejection:** Отклонено по техническим причинам: `WaylandSurfaceHost`, `AndroidSurfaceHost` и `SecondDisplayHost` строятся напрямую поверх готовых C++ примитивов (`WebSurface`, `AndroidSurface`, `DisplayVideoPlane`), сразу выводя все окна Wayland, Waydroid и PopkaLink из-под `desktop/`.

--------------------------------------------------------------------------------

## Risks & Mitigations

| Риск / предел | Режим отказа / последствие | Митигация |
| :--- | :--- | :--- |
| **Сбой загрузки QML / краш после кадра 0 на `pipa`** | 4 падения за 60 с упираются в `StartLimitBurst=4` systemd (`install-shell.sh` без `OnFailure=naomi-safe.service`) → чёрный экран. | Rolling 60-с sentinel в начале `main()` до `engine.load(Main.qml)` (2 краша → `tablet`, 3 краша → `legacy`), запись `cleanExit = true` на `SIGTERM`, `NAOMI_SHELL_MODE=tablet` по умолчанию до прохождения всех гейтов. |
| **Отказ компиляции/загрузки `.qsb` на Adreno GLES** | Несовпадение версий GLSL или отсутствие `.qsb` даёт чёрный/битый контейнер в `MonolithSurface` или `monolith_bg.frag`. | Проверка `Qt6::qsb` с `--glsl "100 es,120,150"` (и `--batchable` для `.vert`) на сборке; при ошибке загрузки `.qsb` `MonolithSurface` перестраивает геометрию под `Point2D` + `QSGFlatColorMaterial` и удаляет `rimNode` с записью в `naomi.shell.v2.shaders`. |
| **Перегрев SM8250 / просадка FPS при 144 Гц** | `BoostInteraction` (`main.cpp:400-416`) поднимает GPU/CPU, вызывая троттлинг при длительной нагрузке. | Единый арбитраж VRR в `DisplayStats`: `PopkaLink PiP 60 Гц` > `thermalCap` (`thermalLevel >= 2 → 90 Гц`, `>= 3 → 60 Гц`) > `appProfileHz` > `baseRefreshHz`; при `thermalLevel >= 2` отключается анимация `uThemeMix`; `0` live-блюра и `0` crossfade-FBO. |
| **Давление на 6 ГБ RAM / zram (`5,4 ГиБ` Linux)** | Одновременный браузер, Waydroid, `liveResizing` FBO и снапшоты `RecentsOverlay` вызывают своппинг и OOM. | `liveResizing` FBO создаётся в эфемерном `Loader` размером `0,5×` (`<= 5,1 МБ`) и уничтожается при отпускании; снапшоты ограничены размером карточки и сбрасываются по `PSI`/закрытию задачи; гейт `RSS < 280 МБ`, дрейф `< 10 МБ`. |
| **Гонка состояния между `solaris`, `tablet` и `legacy`** | `TabletShell.qml` и `Desktop.qml` шлют `sensors.Watch` (`Desktop.qml:29` шлёт `[[]]`) и читают/пишут `desktop/*.conf`. | C++ подписка датчиков в `main.cpp`, `DisplayStats::setDaylightClamp` и `LegacyDesktopSettings.qml` активируются строго при `activeShellMode == "solaris"`; `SolarisSettings` хранит данные отдельно в `~/.config/naomi/solaris/`. |
| **Приватность и злоупотребление ресурсами (`LockScreen`, JSON, `DeskProbe`)** | Перехват свайпа разблокировки или открытие панелей поверх `LockScreen`; многомегабайтная вставка в `notes.json`; утечка данных через `sessionBus`. | При `lockScreenActive == true` `classifyEdge()` сразу возвращает `EdgeZone::None`, `LockScreen` скрывает `body` уведомлений; квоты `maxWidgets = 16`, `maxNoteChars = 32768`, права `0600`; `DeskProbe::ShellState()` строго read-only без паролей и текстов заметок. |
| **Дрейф карантина `adapters/` и тёмный хром в теме `День`** | Случайные правки в `shell/app/qml/desktop/` ломают `legacy`; тёмные заголовки `DeskStyle` у 3 адаптеров контрастируют с дневной темой. | Автоматический статический тест `test_solaris_isolation.py` проверяет `0 diff` в `shell/app/qml/desktop/**` и отсутствие импортов `(?:\.\./)+desktop` и `Naomi.Ui` вне `adapters/`; тёмный хром 3 оконных адаптеров явно зафиксирован до Фазы 2. |

--------------------------------------------------------------------------------

## Non-Functional Requirements

*   **Performance & Thermal Budget (канонические пороги для `pipa`):**
    *   Целевой фреймтайм: `p95 <= 6,94 мс` при `144 Гц` и `<= 8,33 мс` при `120 Гц`; `0` пропущенных кадров при прокрутке `AppSpaceSheet` (`>= 40` приложений); `<= 1` пропущенного кадра на переход открытия `LeftContextPanel`/`RightControlPanel` поверх 120 Гц контента.
    *   Простой `HomeCanvas` (0 и 6 виджетов, Ночь и День): `activeAnimations == 0`, `framesInIdle <= 1` за `5 с`, `CPU < 0,5%`.
    *   Многооконный ресайз: `0` Wayland `configure` во время перетаскивания Split-разделителя или угла `Freeform`, ровно `1` финальный `configure` при отпускании.
    *   Память: `naomi-shell` `RSS < 280 МБ`, дрейф `rssAfterTrimMb < 10 МБ` (разница между базовым RSS после `DeskProbe::Gc()` до цикла и после 20 циклов открытия/закрытия панелей, оверлеев и поворотов).
    *   Термальный профиль: арбитраж VRR (`PopkaLink PiP 60 Гц` > `thermalLevel >= 2 → 90 Гц / >= 3 → 60 Гц` > `appProfileHz` > `baseRefreshHz`) + отключение анимации `uThemeMix` при `thermalLevel >= 2`.
*   **Rollout, Compatibility & Rollback Safety:**
    *   Дефолт Фаз 0, 1A и 1B — `tablet`; перевод дефолта на `solaris` выполняется отдельным коммитом после прохождения всех 3 уровней верификации (`QtTest`/`ctest`, статический/headless QML-контур, замеры 144 Гц на `pipa`).
    *   3-ступенчатая цепочка `solaris → tablet → legacy` + rolling 60-с sentinel (`crashes >= 3 → legacy`, `crashes == 2 → tablet`); нулевой `git diff` в `shell/app/qml/desktop/**` и полная обратная совместимость `~/.config/naomi/desktop/*.conf`.
*   **Security & Robustness:**
    *   Статический белый список из 6 типов виджетов в `WidgetLayoutController`; квоты `maxWidgets = 16`, `maxNoteChars = 32768`, права `0600` на `~/.config/naomi/solaris/*`.
    *   `0` новых `sudo`/`QProcess`-вызовов; `DeskProbe::ShellState()` строго read-only без паролей и текстов заметок.

--------------------------------------------------------------------------------

## Additional Resources

*   [docs/PIPA.md](../PIPA.md) — актуальная документация порта Xiaomi Pad 6 (`pipa`): конфигурация, HWC2/VRR, сборка через `tools/pipa.py`, One UI dual-boot и риски запуска.
*   [docs/SHELL.md](../SHELL.md) — базовая архитектура `naomi-shell` и Wayland-композитора (исходная документация ветки `redfin` / Pixel 5).
*   [docs/DISPLAY.md](../DISPLAY.md) — HWC2, VRR и рендеринг дисплея.
*   [docs/KEYBOARD.md](../KEYBOARD.md) — экранная клавиатура `Naomi.Ui`.

## Future Improvements

*   **Фаза 2 — Полное списание `desktop/`, `tablet/` и `Popka.Ui`:** нативное переписывание оставшихся встроенных окон (`FilesV2`, `KeyboardV2`, `TermV2`, `PreviewV2`, `WebChromeV2`) на `Popka.Design`, синхронизация темы с `WebLink`/`naomi-web`, D-Bus бэкенд `org.freedesktop.portal.Settings`, режим `themePolarity: "auto"`, опциональный `QWaylandXdgDecorationManagerV1` (по профилю `AppSceneProfile`), Wayland `xdg_wm_base.ping`/`pong` ANR, удаление `shell_v2/adapters/`, `desktop/`, `tablet/`, `Popka.Ui` и вывод из эксплуатации `NAOMI_SHELL_MODE=legacy`.
*   **Фаза 2 — C++ `AppIconProvider`:** асинхронная нормализация иконок на `QThreadPool` (альфа-кроп, OKLCH/WCAG-подложка, кэш в `/userdata/naomi/cache/icons_v2/`, добавление `libqt6svg6` в `device/install-shell.sh`).
*   **Фаза 2 — Вынос `sudo` в `naomid` и `LockScreen` PIN:** перенос вызовов `vpn`, `pipa-mode`, `pipa-tg-proxy` в асинхронные D-Bus-методы `naomid`; добавление PIN/PAM для `LockScreen` и `OnFailure`-фолбэка в `device/install-shell.sh`.
*   **Фаза 2+ — `PopkaLink Edge Portal` и настольная плотность:** расширение протокола `win-mirror` для пересылки файлов на Windows и адаптивная плотность `Tokens.densityScale` при подключении аппаратной клавиатуры.

--------------------------------------------------------------------------------

## Detailed Implementation Plan

План разбит на последовательные, независимо собираемые и тестируемые этапы: **Фаза 0** (C++ фундамент, жесты, 3-ступенчатый откат, диагностика, шейдеры `shell/app/shaders/`, CMake-тесты; дефолт на `pipa` — `tablet`), **подфаза 1A** (`Popka.Design`, ядро `shell_v2/`, `HomeCanvas`, `WorkspaceStage`, нативные хосты, карантинные адаптеры включая временный `LegacySettingsAdapter`, `AppSpaceSheet`, `LeftContextPanel`, `RightControlPanel`, `RecentsOverlay`, ранний 144 Гц гейт) и **подфаза 1B** (`SolarisSettingsSheet` на 7 разделов, опциональный `LockScreen`, `ShotSelectV2`/`ShotThumbV2`/`OcrResultCard`, системные оверлеи, `PowerMenuDialog`, документация). Фаза 2 оформляется отдельной спецификацией после стабилизации подфазы 1B.

### Target Files to Create/Modify

#### Фаза 0 — Инфраструктурный фундамент, C++ компоненты, жесты, RHI-примитивы и тесты

##### 1. `shell/compositor/g2_squircle.h` (Create)

*   **Type / Scope:** Shared C++ Geometry Header (`naomi-compositor`).
*   **Proposed Changes:** Вынести общую inline-функцию `naomi::compositor::buildG2SuperellipseCorner(int segments = 17)` (контур `|x|^5 + |y|^5 = 1`) и вспомогательную триангуляцию сквиркла для переиспользования в `MonolithSurface`, `shell/app/outline_cut.cpp` и `shell/app/desktop_screen.cpp`.

##### 2. `shell/compositor/monolith_surface.h`, `shell/compositor/monolith_surface.cpp`, `shell/app/shaders/monolith_rim.vert`, `shell/app/shaders/monolith_rim.frag` (Create)

*   **Type / Scope:** C++ Scene Graph Item + RHI Shaders (`naomi-compositor` + `naomi-shell-qml`).
*   **Proposed Changes:**
    *   Реализовать `MonolithSurface : public QQuickItem` (строго на публичном `Qt6::Quick`, без `Qt6::QuickPrivate`) со свойствами `QColor fillColor`, `QColor rimColor`, `QColor rimHighlightColor`, `qreal cornerRadius`, `qreal hairlineWidth`. Инвариант: `fillColor.alpha() == 255` (при меньшем значении принудительно выставлять `alpha = 255` с предупреждением в `naomi.shell.v2.shaders`). В конструкторе вызывать `setFlag(ItemHasContents)` и `setClip(true)` (прямоугольный scissor для дочерних QML-элементов внутри отступов).
    *   При `width() <= 0 || height() <= 0` возвращать `nullptr` из `updatePaintNode()`; при `cornerRadius <= 0` строить прямоугольный контур без скругления.
    *   Задать компактную вершинную структуру `struct MonolithVertex { float x, y; uint8_t r, g, b, a; };` (12 Б/вершина; `AttributeSet`: `location 0` = `vec2 aPos`, `location 1` = `vec4 aColor` normalized unsigned byte) без неиспользуемых полей. Цвета верхней кромки (`rimColor ↔ rimHighlightColor` по координате `y` ребра) интерполировать на CPU при генерации вершин кольца.
    *   Задать 3 различных `QSGMaterialType*` (`opaqueCore`, `blendedCore`, `blendedRim`) с `compare() == 0` внутри типа (общий батч `QSGBatchRenderer`: 1 draw call для всех opaque-ядер + 1 draw call для всех `1–2 px` AA/highlight колец; широкая теневая полоса не строится). На узле ядра выставлять **оба** материала (`setMaterial(&blendedCore)` и `setOpaqueMaterial(&opaqueCore)` по образцу `outline_cut.cpp:130-146`). Кэшировать вершины по ключу `(w, h, r, dpr, hairlineWidth, fillColor, rimColor, rimHighlightColor)`.
    *   Загружать шейдеры из `qEnvironmentVariable("NAOMI_SHADER_DIR", QCoreApplication::applicationDirPath() + "/shaders") + "/monolith_rim.{vert,frag}.qsb"`. При ошибке загрузки `.qsb` перестраивать геометрию узла ядра под `QSGGeometry::defaultAttributes_Point2D()` + `QSGFlatColorMaterial` (`setColor(fillColor)`), удалять дочерний `rimNode` и писать предупреждение в `naomi.shell.v2.shaders`.
    *   В `monolith_rim.vert` (`--batchable`, `std140`: `mat4 qt_Matrix; float qt_Opacity;`) передавать `vColor = aColor`; в `monolith_rim.frag` выводить premultiplied alpha: `fragColor = vec4(vColor.rgb * vColor.a, vColor.a) * qt_Opacity;` (исключает светлые ореолы на AA-кромке в Qt Quick RHI).
    *   Вести постоянный статический счётчик активных экземпляров `MonolithSurface` в сцене (логировать `qCWarning(lcShaders)` при `> 16` одновременных экземплярах, без `#ifndef NDEBUG`).

##### 3. `shell/app/shaders/nv12_rounded.frag` (Create)

*   **Type / Scope:** RHI Fragment Shader (GLSL 440, `naomi-shell-qml`).
*   **Proposed Changes:** Создать отдельный файл (не трогая `shell/app/qml/desktop/preview/shaders/nv12.frag`), расширив `std140` блок `buf` полями `vec2 sizePx; float cornerRadiusPx;` (после `mat4 qt_Matrix; float qt_Opacity; mat4 colorMatrix;`). При `cornerRadiusPx <= 0.0` выполнять ранний выход без расчёта SDF; при `cornerRadiusPx > 0.0` считать в угловом квадранте `sizePx` G2-суперэллипс `pow(abs(q.x), 5.0) + pow(abs(q.y), 5.0)` с `1 px` premultiplied alpha сглаживанием.

##### 4. `shell/CMakeLists.txt` (Modify)

*   **Type / Scope:** Root Build Configuration (`CMake`).
*   **Proposed Changes:** Добавить `option(NAOMI_BUILD_TESTS "Build Solaris unit and QML tests" OFF)`. При `NAOMI_BUILD_TESTS=ON` вызвать `enable_testing()`, `find_package(Qt6 6.5 REQUIRED COMPONENTS Test QuickTest)` и `add_subdirectory(tests)`.

##### 5. `shell/compositor/CMakeLists.txt` (Modify)

*   **Type / Scope:** Build Configuration (`naomi-compositor` static library).
*   **Proposed Changes:** Добавить в `add_library(naomi-compositor STATIC ...)` все самодостаточные единицы (0 инклюдов `shell/app/`, без `Qt6::QuickPrivate`): `g2_squircle.h`, `monolith_surface.{h,cpp}`, `widget_layout_controller.{h,cpp}`, `app_catalog_controller.{h,cpp}`, `solaris_settings.{h,cpp}`.

##### 6. `shell/app/CMakeLists.txt` (Modify)

*   **Type / Scope:** Build Configuration (`naomi-shell` + `naomi-shell-qml`).
*   **Proposed Changes:** В `add_custom_target(naomi-shell-qml ALL ...)` (вслед за существующей компиляцией `outline.{vert,frag}` и `solid.frag` в `$<TARGET_FILE_DIR:naomi-shell>/shaders/`) добавить вызовы `$<TARGET_FILE:Qt6::qsb>` с `--glsl "100 es,120,150"` для:
    *   `${CMAKE_CURRENT_SOURCE_DIR}/shaders/nv12_rounded.frag` → `$<TARGET_FILE_DIR:naomi-shell>/shaders/nv12_rounded.frag.qsb`;
    *   `${CMAKE_CURRENT_SOURCE_DIR}/shaders/monolith_rim.vert` (`--batchable`) → `$<TARGET_FILE_DIR:naomi-shell>/shaders/monolith_rim.vert.qsb`;
    *   `${CMAKE_CURRENT_SOURCE_DIR}/shaders/monolith_rim.frag` → `$<TARGET_FILE_DIR:naomi-shell>/shaders/monolith_rim.frag.qsb`.
    Сохранить сборку `qml/desktop/preview/shaders/nv12.frag.qsb` без изменений.

##### 7. `shell/app/outline_cut.cpp` (Modify)

*   **Type / Scope:** C++ Wayland Surface Clipper (`naomi-shell`).
*   **Proposed Changes:** Заменить локальную `unitSuperellipse()` (`outline_cut.cpp:150-179`) на вызов общей `naomi::compositor::buildG2SuperellipseCorner()` из `shell/compositor/g2_squircle.h`.

##### 8. `shell/app/desktop_screen.h` и `shell/app/desktop_screen.cpp` (Modify)

*   **Type / Scope:** C++ Scene Host (`naomi-shell`).
*   **Proposed Changes:**
    *   Заменить `setFallbackQml(QString)` на `setFallbackChain(QList<ShellEntry>)` (`struct ShellEntry { QString modeName; QString qmlPath; }`), добавить `Q_PROPERTY(QString activeShellMode READ activeShellMode NOTIFY activeShellModeChanged)`, `QString fallbackReason() const` и `QQuickItem *rootItem() const` (возвращает корневой `m_root` для `DeskProbe::ShellState()`).
    *   Заменить локальную `unitCorner()` (`desktop_screen.cpp:290-335`) на `naomi::compositor::buildG2SuperellipseCorner()` из `g2_squircle.h`.
    *   В `showNative()` подключить `beforeSynchronizing`, `afterSynchronizing`, `beforeRendering`, `afterRendering` (`Qt::DirectConnection` на `QSGRenderThread`) для расчёта `guiPolishSyncMs`, `renderThreadMs` и `framesInIdle` (число кадров в скользящем 5-с окне без входящих событий касания/мыши/клавиш), публиковать потокобезопасный `PhaseTimingSnapshot` и экспортировать `Q_PROPERTY(double guiPolishSyncMs ...)`, `Q_PROPERTY(double renderThreadMs ...)`, `Q_PROPERTY(int framesInIdle ...)` (с обновлением по 1-с таймеру при включённом HUD или по запросу `ShellState()`). Не добавлять `GL_EXT_disjoint_timer_query`.
    *   Зарегистрировать категории логирования `naomi.shell.v2.{host,widgets,controllers,shaders,fallback}` и вызывать колбэк ошибки при неуспешной загрузке сцены в `loadScene()`.

##### 9. `shell/app/main.cpp` (Modify)

*   **Type / Scope:** C++ Composition Root (`naomi-shell`).
*   **Proposed Changes:**
    *   В начале `main()` (строго до `engine.load(Main.qml)`) разобрать `NAOMI_SHELL_MODE` (`solaris|tablet|legacy`; дефолт `tablet`; неизвестное значение логировать и приводить к `tablet`) и проверить rolling 60-с sentinel в `qEnvironmentVariable("XDG_RUNTIME_DIR", "/tmp") + "/naomi-solaris-boot.state"` (`QSaveFile`): если `crashes >= 3` → понизить до `legacy`; иначе если `crashes == 2` → понизить до `tablet` (не очищая `crashes`). Подключить запись `cleanExit = true` на `UnixSignals::terminate`, рестарт с кодом `75` и `QGuiApplication::aboutToQuit`.
    *   Инстанцировать `WidgetLayoutController`, `AppCatalogController` (передав `&omniSearch`, `&windowManager`), `SolarisSettings` строго после существующих сервисов и до `QQmlApplicationEngine`; вызвать `solarisSettings.setActiveShellMode(targetMode)`, зарегистрировать контекстные свойства `naomiWidgets`, `naomiAppCatalog`, `naomiSolaris` и QML-тип `qmlRegisterType<MonolithSurface>("Popka.Design", 1, 0, "MonolithSurface")`.
    *   Подключить подачу списков в `AppCatalogController` (`setLinuxApps`, `setAndroidApps`, `setGames`) от `SystemTools::changed`, `AndroidApps::changed`, `GameLibrary::changed`; подключить `TabletWindowManager::tasksChanged` → `omniSearch.setOpenTasks(windowManager.tasks())`; подключить `AppCatalogController::externalLaunchRequested` к запуску Linux/Android/Game/CLI (`desktop.scale()`, `resolveStreamTubeBin()`, `apps.launch`/`run`, `android.launch`, `games.command`, передача CLI-команды терминалу при `terminal == true`).
    *   После `engine.load(Main.qml)` настроить `desktop.setFallbackChain(...)` (`solaris → tablet → legacy`, `tablet → legacy`, `[legacy]`), связать `desktop.activeShellModeChanged` → `solarisSettings.setActiveShellMode(...)`, и сохранить указатель `auto *probe = new DeskProbe(&desktop, &web, &desktop)` (`main.cpp:351`), подключив `QQmlEngine::warnings` и ошибки `desktop` к `probe->recordShellError(...)`, а также `probe->setShellStateProvider(...)` (без изменения сигнатуры конструктора `DeskProbe`).
    *   Сразу после `desktop.showNative()`: заменить условие `main.cpp:419` (`if (tabletShellMode && !desktop.usedFallback())`) на **`if (desktop.activeShellMode() != QLatin1String("legacy"))`**, в `else`-ветке выставить `keyboard->setManualOnly(true)`, и обновить `ctx->setContextProperty("naomiShellMode", desktop.activeShellMode())` (также согласовать `keyboard->initAutoShow` на `main.cpp:107`).
    *   Строго при `desktop.activeShellMode() == QLatin1String("solaris")`:
        1. Однократно применить `stats.setDaylightClamp(solarisSettings.isDay())` и подключить `solarisSettings.isDayChanged` → `stats.setDaylightClamp(isDay)`.
        2. Подключить динамическое обновление `phone.sensorsMirror()->call(QStringLiteral("Watch"), QVariantList{QVariant(watchList)})` при `phone.availableChanged`, `power.displayOnChanged`, `power.autoBrightnessChanged` (подписываться на `"light"` только при `displayOn && autoBrightness`, и на `"orientation"` при `displayOn`), а на `QQmlPropertyMap::valueChanged` — проброс `"light"` → `power.setAmbientLux(...)` и `"orientation"` → `autoRotate` (420 мс debounce) / `rotationAnimator.suggestOrientation(...)`.
        3. Подключить `phone.perfMirror()` (`thermalLevel`) → `stats.setThermalCapHz(level >= 3 ? 60 : (level >= 2 ? 90 : 0))`.
    *   При произошедшем откате отправить `tabletBridge.pushNotification(...)`.

##### 10. `shell/app/qml/Main.qml` (Modify)

*   **Type / Scope:** QML Wayland Compositor Root (`naomi-shell`).
*   **Proposed Changes:** На строке `23` заменить фиксированный цвет окна `#0C1426` на 3-ветвевую привязку к уже зарегистрированному `naomiSolaris`: `color: naomiSolaris.activeShellMode === "legacy" ? Theme.canvas : (naomiSolaris.activeShellMode === "tablet" ? "#0C1426" : naomiSolaris.rootBackdropColor)`.

##### 11. `shell/touch/gesture_recognizer.h` и `shell/touch/gesture_recognizer.cpp` (Modify)

*   **Type / Scope:** C++ Touch Gesture FSM (`naomi-touch`).
*   **Proposed Changes:**
    *   Добавить `Q_PROPERTY(bool bottomCornersEnabled)` (по умолчанию `false` в `tablet`, привязывается `SolarisShell.qml` к `naomiSolaris.bottomCornerPanels`), `Q_PROPERTY(bool suppressThreeFinger)` и `Q_PROPERTY(bool lockScreenActive)`.
    *   В `classifyEdge()`: первой строкой при `m_lockScreenActive` немедленно возвращать `EdgeZone::None` (разблокировка `LockScreen` свайпом вверх не перехватывается `HomeDrag` или `Edge Back`).
    *   В `classifyEdge()` (`gesture_recognizer.cpp:175-177`) сузить `TopLeft`/`TopRight` (`y <= 20.0f`) до `x <= m_widthDp * 0.32f` и `x >= m_widthDp * 0.68f`, освободив центральные `36%`.
    *   Для `EdgeZone::Bottom` (`y >= m_heightDp - 24.0f`): при `m_bottomCornersEnabled && !m_keyboardVisible && !m_overlayOpen` сузить до строгого интервала `x > 48.0f && x < m_widthDp - 48.0f` и добавить `EdgeZone::BottomLeft` / `EdgeZone::BottomRight` как L-кромку `24 dp` внутри углов `48×48 dp` (`(x <= 24.0f || y >= m_heightDp - 24.0f)` при `x <= 48.0f && y >= m_heightDp - 48.0f`, симметрично справа); при `!m_bottomCornersEnabled` сохранить полную ширину `EdgeZone::Bottom`.
    *   В `EdgePending` для `BottomLeft`/`BottomRight`: при `hypot(dx, dy) > 14.0f` проверять диагональный конус (`inward > 14.0f && -dy > 14.0f && 0.45f <= inward / (-dy) && inward / (-dy) <= 2.2f`, где `inward = dx` слева и `-dx` справа); при попадании — переводить в `ShadeLeft`/`ControlCenterRight` с `m_shadeOrigin = ShadeOrigin::Bottom`, при непопадании — немедленно отпускать в `PassToClient` без ожидания 180 мс.
    *   В `ShadeLeft`/`ControlCenterRight` при `m_shadeOrigin == ShadeOrigin::Bottom`: считать `inwardVel = (Left ? vel.vx : -vel.vx)`, `pull = hypot(max(0.0f, inward), max(0.0f, -dy))`, `progress = clamp(pull / 260.0f, 0.0f, 1.0f)`, `diagVel = (inwardVel - vel.vy) * 0.7071f`, решение `open = (diagVel > 420.0f) || (diagVel > -300.0f && pull >= 90.0f)`, и вызывать `emit shadeFinished(side, open, qreal(diagVel))`.
    *   Добавить `BottomLeft`/`BottomRight` в `checkImmersiveGuard()` (`"bottom-left"` / `"bottom-right"`).
    *   Добавить `&& !m_suppressThreeFinger && !m_lockScreenActive` в оба условия 3-пальцевых жестов (`gesture_recognizer.cpp:278, 285`).
    *   Добавить `Q_INVOKABLE void setEdgeExclusionBand(int side, float yMinDp, float yMaxDp)` (`side`: `-1` левый край, `+1` правый, `0` очистка всех; `yMinDp >= yMaxDp` очищает указанный край), проверяемую перед `EdgeZone::Left`/`Right`.

##### 12. `shell/compositor/tablet_window_manager.h` и `shell/compositor/tablet_window_manager.cpp` (Modify)

*   **Type / Scope:** C++ Window Manager (`naomi-compositor`).
*   **Proposed Changes:**
    *   Исправить `F0305` в `recomputeImePan()`: вычислять смещение из реального перекрытия `m_cursorRect.bottom() - (m_stageH - m_imeInsetHeight)` (возвращать `0.0`, если курсор выше клавиатуры, убрав безусловный подъём на `m_imeInsetHeight * 0.45`).
    *   Добавить `Q_PROPERTY(bool pendingGoHome READ pendingGoHome WRITE setPendingGoHome NOTIFY pendingGoHomeChanged)` и сбрасывать его в `false` внутри `activateTask()` (`F0593`).
    *   Добавить `Q_INVOKABLE QString allocateTaskId(const QString &kind, const QString &key)` (генерирует уникальные `xdg:<key>`, `android:<pkg>#<seq>`, `game:<id>`, `win:<id>`, `builtin:<name>` — `F0595`/`F0597`).
    *   Добавить атомарную очередь отложенных слотов: `Q_INVOKABLE QString registerPendingLaunch(const QString &appId, const QString &targetSlot)` (TTL `8 с`) и `Q_INVOKABLE QString consumePendingLaunchSlot(const QString &appId, qint64 pid)` (совпадение по `appId` с приоритетом самой свежей неистёкшей записи — устраняет `F0594` и `F0596`/`pendingSplitApp`).
    *   Добавить поле `bool unresponsive = false` в `Task` (экспортировать ключ `"unresponsive"` в `tasks()`), `Q_INVOKABLE void setTaskUnresponsive(const QString &taskId, bool flag)`, `Q_PROPERTY(quint64 waylandConfigureCount READ waylandConfigureCount NOTIFY waylandConfigureCountChanged)` и `Q_INVOKABLE void incrementConfigureCount()`. Сохранить существующее `floatingDockedEdge` (`-1|0|+1`).

##### 13. `shell/app/android_apps.h` и `shell/app/android_apps.cpp` (Modify)

*   **Type / Scope:** C++ Waydroid Lifecycle Manager (`naomi-shell`).
*   **Proposed Changes:** Исправить `F0592` непосредственно в `AndroidApps`: добавить таймер TTL `90 с` на записи `m_launchedAt`, очистку в приватном `sessionGone()`, `Q_PROPERTY(int launchingCount READ launchingCount NOTIFY launchingChanged)`, `Q_PROPERTY(QStringList launchingPackages READ launchingPackages NOTIFY launchingChanged)`, `Q_INVOKABLE void markWindowShown(const QString &pkg)` (удаляет `pkg` из `m_launchedAt`), а также хранить `bool m_seen = false` в `setSeen()` и экспортировать геттер `bool seen() const` для `ShellState()`.

##### 14. `shell/app/phone_client.h` и `shell/app/phone_client.cpp` (Modify)

*   **Type / Scope:** C++ Hardware Mirror (`naomi-shell`).
*   **Proposed Changes:**
    *   Исправить `F0216`: добавить `{"minUpper", 50}` и `{"backend", QStringLiteral("none")}` в инициализатор `m_charge` (`phone_client.cpp:142`).
    *   Добавить типизированные C++ геттеры `BusMirror *sensorsMirror() const` и `BusMirror *perfMirror() const` для вызовов из `main.cpp`.
    *   Добавить полную 4-аргументную стейт-машину BlueZ-паринга поверх `m_bluetooth->busSignal("Pairing")` (`address`, `name`, `code`, `mode ∈ {"confirm", "display", "cancel"}`): свойства `Q_PROPERTY` `btPairingActive`, `btPairingAddress`, `btPairingDevice`, `btPairingPin`, `btPairingMode` и `Q_INVOKABLE void confirmBtPairing(bool accept)` (вызывает `m_bluetooth->call("ConfirmPairing", {accept})` и очищает состояние; при `mode == "cancel"` или пустом `mode` также очищает состояние).

##### 15. `shell/app/system_tools.h` и `shell/app/system_tools.cpp` (Modify)

*   **Type / Scope:** C++ System Utilities (`naomi-shell`).
*   **Proposed Changes:** Экспортировать `Q_PROPERTY(bool vpnActive READ vpnActive NOTIFY changed)` по формуле `!m_activeProfile.isEmpty() || isVpnStatusActive(m_status)`, чтобы `shell_v2` отказался от JS-эвристики `F0579`.

##### 16. `shell/app/display_stats.h` и `shell/app/display_stats.cpp` (Modify)

*   **Type / Scope:** C++ Display & VRR Controller (`naomi-shell`).
*   **Proposed Changes:**
    *   Реализовать единый арбитраж VRR поверх уже существующего `baseRefreshHz` (`display_stats.h:19-20`): добавить раздельные слоты `m_pipOverrideHz` (`Q_INVOKABLE void setPipRefreshOverride(int hz)`), `m_thermalCapHz` (`void setThermalCapHz(int hz)`) и `m_appOverrideHz` (`setAppRefreshOverride(int hz)`). Итоговая частота вычисляется функцией `recomputeEffectiveRefresh()`: `Pip (60 Гц)` > `min(appOverride || base, thermalCap)` > `appOverride` > `baseRefreshHz`. В `setRefresh(int hz)` обновлять и сохранять `m_baseRefreshHz` в `display/refreshHz`, не сбрасывая `m_pipOverrideHz` и `m_thermalCapHz`. Экспортировать `Q_PROPERTY(int appOverrideHz READ appOverrideHz NOTIFY changed)` и `Q_PROPERTY(QVariantList selectableRefreshRates READ selectableRefreshRates NOTIFY changed)` (фильтр `hz >= 48` поверх `refreshRates`, исключая `30 Гц` `m_idleHz` из `naomi_hwc.h:162`).
    *   Хранить `qreal m_nightWarmth` (персистится в `QSettings("naomi", "shell")` ключ `display/nightWarmth`), `qreal m_savedNightWarmth = 0.0`, `bool m_daylightClamped = false`; экспортировать `Q_PROPERTY(qreal effectiveNightWarmth READ effectiveNightWarmth NOTIFY changed)`. Добавить идемпотентный `void setDaylightClamp(bool on)`: `if (m_daylightClamped == on) return; m_daylightClamped = on;`; при `on == true` сохранять `m_savedNightWarmth = m_nightWarmth` и применять `0.0` (аппаратно при `hardwareNightFilter` и программно через `effectiveNightWarmth`), при `on == false` восстанавливать `m_savedNightWarmth`.

##### 17. `shell/compositor/tablet_status_bridge.h` и `shell/compositor/tablet_status_bridge.cpp` (Modify)

*   **Type / Scope:** C++ Status Bridge (`naomi-compositor`).
*   **Proposed Changes:** Дочитать MPRIS `mpris:artUrl`, `mpris:length`, `Position` (`Q_PROPERTY(QString mediaArtUrl ...)`, `Q_PROPERTY(qint64 mediaLengthUs ...)`, `Q_PROPERTY(qint64 mediaPositionUs ...)` с `NOTIFY mediaChanged`, обнуляемые при исчезновении плеера); расширить `handleDbusNotify` и `pushNotification` параметром `const QString &appIcon = {}` (убрав `Q_UNUSED(appIcon)` на `tablet_status_bridge.cpp:54`) и сохранять `"appIcon"` рядом с фактическими ключами `"id"`, `"app"`, `"title"`, `"body"`, `"urgency"`, `"timestamp"`, `"timeText"`.

##### 18. `shell/compositor/omni_search_model.h` и `shell/compositor/omni_search_model.cpp` (Modify)

*   **Type / Scope:** C++ Search Model (`naomi-compositor`).
*   **Proposed Changes:** Добавить `Q_PROPERTY(QAbstractListModel *resultsModel READ resultsModel CONSTANT)` с инкрементальным обновлением (`beginInsertRows`/`dataChanged`/`beginRemoveRows`) и полным набором фактических ролей (`kind: "cmd"|"calc"|"task"|"app"|"action"|"file"`, `title`, `subtitle`, `icon`, `accent`, `canSplit`, `payload`, `appType`, `appId`, `app`, `pkg`, `game`), сохранив `QVariantList results` для `tablet`/`legacy`.

##### 19. `shell/app/desk_probe.h` и `shell/app/desk_probe.cpp` (Modify)

*   **Type / Scope:** C++ SRE Observability (`org.naomi.DeskTest /probe`).
*   **Proposed Changes:** Добавить `void setShellStateProvider(std::function<QJsonObject()> provider)` и `void recordShellError(const QString &msg)` (кольцевой буфер на 32 записи); добавить read-only слот `Q_SCRIPTABLE QString ShellState()`, вызывающий провайдер на GUI-потоке и возвращающий JSON-снимок без секретов и текстов заметок.

##### 20. `shell/ui/Naomi/Ui/Keyboard.qml` и `shell/ui/Naomi/Ui/KeyboardPanel.qml` (Modify)

*   **Type / Scope:** Shared Virtual Keyboard (`Naomi.Ui`).
*   **Proposed Changes:**
    *   В `Keyboard.qml`:
        *   Исправить `F0619`: добавить проверку `h.key >= 0 && h.key < keys.length` во всех 4 точках обращения (`lines 444, 480, 510, 566`) и проверку `>= 0` результата `findIndex` (`line 460`).
        *   Добавить неперсистентное свойство `property string styleOverride: ""` (активная палитра: `palettes[styleOverride !== "" ? styleOverride : style] ?? (tablet ? palettes.priliv : palettes.amber)`, не записывается в `keyboard.ini`).
        *   Добавить палитру `"solaris-light"` в `palettes` (не меняя `styleOrder` и 4 тёмные палитры) со всеми 33 ключами: `name: "Solaris Day"`, `dot: "#E54826"`, `deckTop: "#EFEAE2"`, `deckBot: "#E5DFD5"`, `deckLine: "#D2CBC0"`, `keyTop: "#FCFBF8"`, `keyBot: "#F5F1EA"`, `keyLip: "#D8D2C8"`, `keyBevel: "#FFFFFFFF"`, `fnTop: "#E8E2D8"`, `fnBot: "#DED7CC"`, `fnLip: "#C8C0B4"`, `downBg: "#F7D9D0"`, `downBorder: "#E54826"`, `enterBg: "#E54826"`, `enterDown: "#CC3B1C"`, `enterFg: "#FFFFFF"`, `accent: "#E54826"`, `accentSoft: "#22E54826"`, `accentBorder: "#78E54826"`, `pillBg: "#FCFBF8"`, `pillDown: "#E8E2D8"`, `pillBorder: "#D2CBC0"`, `voiceActive: "#D93025"`, `voiceDown: "#B8251C"`, `voiceFg: "#FFFFFF"`, `voiceSoft: "#22D93025"`, `voiceBorder: "#88D93025"`, `voiceProc: "#1E8E3E"`, `voiceProcSoft: "#221E8E3E"`, `fg: "#15181E"`, `fgSub: "#4E5663"`, `hint: "#7A828F"`.
    *   В `KeyboardPanel.qml`:
        *   Пробросить `property alias styleOverride: kb.styleOverride`.
        *   Исправить `F0622` (`line 72`, `onOpenChanged`): при `!open` сбрасывать `dragging = false` и вызывать `animateTo(0)` при условии `!(settle.running && settle.target === 0)` (сохраняя инерционную пружину свайпа закрытия `release(vy)`).

##### 21. `shell/compositor/widget_layout_controller.h` и `shell/compositor/widget_layout_controller.cpp` (Create)

*   **Type / Scope:** C++ Controller (`naomi-compositor`, 0 зависимостей от `shell/app/`).
*   **Proposed Changes:**
    *   Реализовать статический белый список 6 виджетов `(defaultColSpan×defaultRowSpan, minColSpan×minRowSpan)`: `clock` (`4×2`, min `3×2`), `media` (`4×2`, min `3×2`), `popkalink` (`4×2`, min `3×2`), `battery` (`2×2`, min `2×2`), `notes` (`4×3`, min `3×2`), `app_pair` (`4×2`, min `3×1`).
    *   Реализовать двойную сетку (`12×7` ландшафт, `7×12` портрет), проверку коллизий, детерминированный greedy-packer (построчный обход сверху вниз слева направо с клампингом `colSpan <= 7` в портрете; не поместившиеся получают `placed: false`).
    *   Определить JSON-схемы (`QSaveFile`, права `0600`, каталог `storageDir`, по умолчанию `~/.config/naomi/solaris`, с `setStorageDir(path)` для тестов):
        *   `widgets.json`: `{"schemaVersion": 1, "items": [{"id": "w_1", "type": "notes", "landscape": {"col": 0, "row": 0, "colSpan": 4, "rowSpan": 3}, "portrait": {"col": 0, "row": 0, "colSpan": 4, "rowSpan": 3}, "config": {}}]}`.
        *   `notes.json`: `{"schemaVersion": 1, "notes": {"w_1": "Текст заметки..."}}` (`maxNoteChars = 32768`, `maxWidgets = 16`, debounce `400 мс` + `flushNotes()`).
    *   Восстановление при повреждении (для обоих файлов): при ошибке JSON сначала читать `<file>.bak`; если и `.bak` повреждён/отсутствует, переименовать исходный файл в `<file>.corrupt` и инициализировать пустое состояние.
    *   Экспортировать `Q_PROPERTY(QVariantList items READ items NOTIFY layoutChanged)` (элементы: `{id, type, col, row, colSpan, rowSpan, placed, config}` для активной `orientation`), `Q_PROPERTY(QString orientation ...)` (`"landscape"|"portrait"`), `Q_PROPERTY(bool suspended ...)` и `Q_INVOKABLE` API: `QString addWidget(type)` (возвращает `""` при квоте `>= 16` или нехватке места), `bool removeWidget(id)`, `bool moveWidget(id, col, row)`, `bool resizeWidget(id, colSpan, rowSpan)`, `bool setWidgetConfig(id, QVariantMap config)`, `QString noteText(id)`, `void setNoteText(id, text)`, `void flushNotes()`.

##### 22. `shell/compositor/app_catalog_controller.h` и `shell/compositor/app_catalog_controller.cpp` (Create)

*   **Type / Scope:** C++ Controller (`naomi-compositor`, 0 зависимостей от `shell/app/`).
*   **Proposed Changes:**
    *   Зафиксировать 10 канонических встроенных/флагманских записей (1:1 с `AppDrawer.qml:37-58`): `files`, `web`, `term`, `camera`, `telegram`, `streamtube`, `deepseek`, `claude`, `popkalink`, `settings`; при `androidInstalled == true` добавлять `com.android.vending` (Google Play) и `com.android.settings` (Настройки Android) поверх отфильтрованного `kHidden`, и скрывать дубликат `org.telegram.messenger*` в категории `all` при пустом поиске.
    *   Принимать внешние списки через `setLinuxApps(QVariantList)`, `setAndroidApps(bool installed, QVariantList)`, `setGames(QVariantList)` (с дедупликацией по `appId.toLower()`, приоритет `builtin > linux > android > game`), автоматически вызывать `OmniSearchModel::setAppsCatalog(...)`.
    *   Экспортировать `Q_PROPERTY(QAbstractListModel *catalogModel READ catalogModel CONSTANT)` (роли: `key`, `type`, `appId`, `pkg`, `category`, `title`, `subtitle`, `icon`, `image`, `tint`, `pinned`, `canSplit`), `Q_PROPERTY(QAbstractListModel *filteredModel READ filteredModel CONSTANT)` (`QSortFilterProxyModel` с `Q_PROPERTY(QString category ...)` `all|recent|linux|android` и `Q_PROPERTY(QString searchQuery ...)`), `Q_PROPERTY(QVariantList pinnedAndRecent READ pinnedAndRecent NOTIFY pinnedChanged)` (схема элемента: `{entryKind: "app"|"pair", appId, primaryId, secondaryId, title, icon, image}` — до 4 закреплённых/недавних из `storageDir/pinned.json` `0600` + первая пара из `TabletWindowManager::appPairs`), `setStorageDir(path)` для тестов.
    *   Экспортировать `Q_INVOKABLE`: `void togglePin(const QString &appId)`, `QString resolveAppId(const QString &appName) const` (для кликов по уведомлениям `F0570`), `void launchApp(const QString &appId, const QString &targetSlot = "fullscreen")` (активирует/сплитит уже открытую задачу в `TabletWindowManager`, иначе регистрирует `registerPendingLaunch(appId, targetSlot)` и эмитит `builtinLaunchRequested(appId, targetSlot)` для `files|term|settings|popkalink` либо `externalLaunchRequested(QVariantMap entry, QString targetSlot)` для остальных).

##### 23. `shell/compositor/solaris_settings.h` и `shell/compositor/solaris_settings.cpp` (Create)

*   **Type / Scope:** C++ Settings Controller (`naomi-compositor`, 0 зависимостей от `shell/app/`).
*   **Proposed Changes:**
    *   Хранить 6 ключей в `storageDir/shell.conf` (по умолчанию `~/.config/naomi/solaris/shell.conf`, `setStorageDir(path)` для тестов) в формате JSON (`{"schemaVersion": 1, "themePolarity": "dark", "bottomCornerPanels": true, "lockScreenEnabled": false, "reducedMotion": false, "clock24h": true, "diagnosticHud": false}`) через `QSaveFile` (`0600`, восстановление из `.bak`). Не держать указатель на `DisplayStats` и не модифицировать `desktop/*.conf`.
    *   Экспортировать `Q_PROPERTY` для всех 6 параметров (`diagnosticHud` возвращает `true`, если `qEnvironmentVariable("NAOMI_HUD") == "1"`), `Q_PROPERTY(QString activeShellMode READ activeShellMode WRITE setActiveShellMode NOTIFY activeShellModeChanged)`, `isDay` (`themePolarity == "light"`) и `rootBackdropColor` (`isDay ? "#EFEAE2" : "#0E1014"`).

##### 24. `device/devroot.sh` (Modify)

*   **Type / Scope:** Devroot Packaging (`device/devroot.sh`).
*   **Proposed Changes:** Добавить `qml6-module-qttest` в список `PACKAGES` (`devroot.sh:18-22`) для запуска `import QtTest` внутри devroot на `pipa`.

##### 25. `shell/tests/CMakeLists.txt` и `shell/tests/tst_solaris_controllers.cpp` (Create)

*   **Type / Scope:** CMake `Qt6::Test` / `ctest` Unit Tests (`NAOMI_BUILD_TESTS=ON`, а также поддерживает standalone-конфигурацию `cmake -B build-tests shell/tests` без `libhybris`).
*   **Proposed Changes:** Создать CMake-таргет `naomi-solaris-tests` (`CMAKE_AUTOMOC ON`, линкующий `naomi-compositor`, `naomi-touch`, `Qt6::Test`) с unit-тестами (используя `QTemporaryDir` + `setStorageDir`):
    *   `WidgetLayoutController` (коллизии, `12×7 ↔ 7×12`, greedy-packer при `colSpan > 7` и переполнении, `addWidget` при квоте `16`, `setWidgetConfig`, `.bak` и `.corrupt` для `widgets.json` и `notes.json`, `maxNoteChars = 32768`);
    *   `SystemGestureRecognizer` (`m_lockScreenActive → EdgeZone::None`, `32%` верхние углы, `36%` центр, `BottomLeft`/`BottomRight` `48×48 dp` с `ShadeOrigin::Bottom`, `diagVel` в `shadeFinished`, ранний `EdgePending → PassToClient`, сохранение полной ширины `Bottom` при `!bottomCornersEnabled`, `setEdgeExclusionBand`, `suppressThreeFinger`, `checkImmersiveGuard`);
    *   `TabletWindowManager` (`F0305` `recomputeImePan`, `F0593` `pendingGoHome`, `F0594`/`F0596` `registerPendingLaunch`/`consumePendingLaunchSlot`, `F0595`/`F0597` `allocateTaskId`, `setTaskUnresponsive`, `waylandConfigureCount`);
    *   `OmniSearchModel::resultsModel` (инкрементальные обновления, роли `calc`/`action`/`accent`/`canSplit`/`payload`);
    *   `SolarisSettings` (JSON `QSaveFile`, `0600`, `activeShellMode`, `NAOMI_HUD=1`, `rootBackdropColor`) и `AppCatalogController` (10 флагманских записей, дедупликация, `togglePin`, `resolveAppId`, фильтрация `100` приложений за `< 5 мс`).

---

#### Подфаза 1A — Дизайн-система `Popka.Design`, ядро `shell_v2/` и ранний 144 Гц гейт

##### 26. `shell/CMakeLists.txt` (Modify)

*   **Type / Scope:** Build Configuration (`naomi-ui-qml`).
*   **Proposed Changes:** В `add_custom_target(naomi-ui-qml ALL ...)` сразу **после** `copy_directory ${CMAKE_SOURCE_DIR}/ui ${CMAKE_BINARY_DIR}/qml` добавить вызов `$<TARGET_FILE:Qt6::qsb> --glsl "100 es,120,150" -o ${CMAKE_BINARY_DIR}/qml/Popka/Design/shaders/monolith_bg.frag.qsb ${CMAKE_SOURCE_DIR}/ui/Popka/Design/shaders/monolith_bg.frag`.

##### 27. `shell/ui/Popka/Design/qmldir`, `Tokens.qml`, `AppIcon.qml`, `MonolithButton.qml`, `MonolithSlider.qml`, `MonolithSwitch.qml`, `shaders/monolith_bg.frag` (Create)

*   **Type / Scope:** QML Design System Module (`Popka.Design 1.0`, явный список 7 файлов).
*   **Proposed Changes:**
    *   `qmldir`: `module Popka.Design`, `singleton Tokens 1.0 Tokens.qml`, `AppIcon 1.0 AppIcon.qml`, `MonolithButton 1.0 MonolithButton.qml`, `MonolithSlider 1.0 MonolithSlider.qml`, `MonolithSwitch 1.0 MonolithSwitch.qml`.
    *   `Tokens.qml`: `pragma Singleton`, полная таблица токенов Ночь/День из Раздела 6 (`bg`, `surface1/2/3`, `rim`, `rimHighlight`, `rimSoft`, `scrim`, `text*`, `accent`, `ok/warn/danger`, `rXs..rSheet`, `springResponse/Damping`, `hairline` с null-guard `naomiDesk`, `readonly property url bgShaderUrl: Qt.resolvedUrl("shaders/monolith_bg.frag.qsb")`).
    *   `shaders/monolith_bg.frag`: GLSL 440, `std140` (`qt_Matrix`, `qt_Opacity`, `uResolution`, `uThemeMix`, `uNightBg`, `uDayBg`, `uArcNight`, `uArcDay`, `uArcCenter`, `uArcRadius`), значения по умолчанию `uArcNight = #1C2230`, `uArcDay = #E4DDD1`, `uArcCenter = vec2(0.5, 1.15)`, `uArcRadius = 0.85`, pure-float IGN-дитеринг `±0,5/255`.
    *   `AppIcon.qml`: адаптация `Popka.Ui/AppIconTile.qml` (`Rectangle` + `1 px` кромка + `Image` 68% + fallback на Material Symbols, `0` шейдеров).
    *   `MonolithButton.qml` (`text`, `icon`, `checked`, `accent`, `enabled`, `clicked()`), `MonolithSwitch.qml` (`checked`, `toggled(bool)`), `MonolithSlider.qml` (адаптация `Popka.Ui/LevelSlider.qml` с троттлингом 32 мс на D-Bus и добавлением `property bool vertical: false` — вертикальный расчёт `1.0 - y / height`, заливка снизу вверх и нижняя иконка/подпись для `RightControlPanel`, горизонтальный режим для `SolarisSettingsSheet`).

##### 28. `shell/app/qml/shell_v2/SolarisShell.qml` (Create)

*   **Type / Scope:** QML Shell Composition Root (`NAOMI_SHELL_MODE=solaris`).
*   **Proposed Changes:** Создать корневой компонент со слоями `z:0` `BackgroundLayer` (`ShaderEffect { blending: false; fragmentShader: Tokens.bgShaderUrl; }` с `NumberAnimation on uThemeMix { duration: (naomiSolaris.reducedMotion || naomiPhone.perf.thermalLevel >= 2) ? 0 : 150 }`), `z:10` `HomeCanvas`, `z:20` `WorkspaceStage` + `WindowFactory`, `z:30` `SystemChrome`, `z:40` `SystemOverlays`, `z:50` `LegacyKeyboardAdapter`, `z:55` `SoftwareNightFilter` (`Rectangle`, видим только при `!naomiDisplay.hardwareNightFilter && naomiDisplay.effectiveNightWarmth > 0`), `z:60` контейнер для `LockScreen`/`DiagnosticHud`. Инстанцировать `LegacyDesktopSettings`, `shellBridge` (открытие Preview, `LeftContextPanel` для D&D, `LegacySettingsAdapter`, `WebBookmarksOverlay`, `NoteEditorSheet`), экспортировать `function hostSnapshots()` и `property int activeAnimations` (для `ShellState()`), подключить маршрутизацию сигналов `naomiGesture` (`BottomLeft`/`BottomRight`, `SmartBack`), `naomiShot.*`, `naomiPower.volumeKey`, `naomiStream.*`. Запретить импорты `desktop/` и `Naomi.Ui`.

##### 29. `shell/app/qml/shell_v2/home/HomeCanvas.qml`, `WidgetPickerTray.qml`, `NoteEditorSheet.qml`, `widgets/ClockWidget.qml`, `widgets/MediaWidget.qml`, `widgets/PopkaLinkWidget.qml`, `widgets/BatteryWidget.qml`, `widgets/NotesWidget.qml`, `widgets/AppPairWidget.qml` (Create)

*   **Type / Scope:** QML Home Widget Canvas (`z:10` / `z:40`, явный список 9 файлов).
*   **Proposed Changes:**
    *   `HomeCanvas.qml`: двойная сетка `12×7` / `7×12` на `naomiWidgets`, обёртка `Loader` error-boundary на каждый виджет, кнопка `+` на пустом холсте, режим редактирования по долгому нажатию (`editMode`: перетаскивание → `moveWidget`, нижний-правый угол → `resizeWidget`, кнопка `×` → `removeWidget`, тап вне виджета / `SmartBack` → выход), привязка `naomiWidgets.suspended: naomiWM.stageMode !== "home"`.
    *   `WidgetPickerTray.qml`: нижний выдвижной лоток выбора из 6 типов виджетов с предпросмотром `(colSpan×rowSpan)` и вызовом `naomiWidgets.addWidget(type)`.
    *   `NoteEditorSheet.qml`: модальный лист на `MonolithSurface` (`z:40`), привязанный `1:1` над `naomiKeyboard.insetHeight`, с `Flickable` + `TextEdit` (`QtQuick`, без `QtQuick.Controls`/`TextArea`), обрезкой `onTextChanged: if (text.length > 32768) text = text.slice(0, 32768)` и вызовом `naomiWidgets.setNoteText` / `flushNotes()`.
    *   6 виджетов (`ClockWidget`..`AppPairWidget`): карточки на `MonolithSurface` без секундных перерисовок в простое (`AppPairWidget` использует `naomiWidgets.setWidgetConfig` и запускает пару через `naomiAppCatalog`).

##### 30. `shell/app/qml/shell_v2/stage/ShellWindowHost.qml`, `SplitDivider.qml`, `WorkspaceStage.qml`, `WindowFactory.qml` (Create)

*   **Type / Scope:** QML Window Stage & Lifecycle Factory (`z:20`, явный список 4 файлов).
*   **Proposed Changes:**
    *   `ShellWindowHost.qml`: базовый контракт (Раздел 5) с эфемерным `Loader { active: host.liveResizing }` для `0,5×` `ShaderEffectSource { live: false; hideSource: true }` (паттерн `UnifiedSceneSurface.qml:63-75`).
    *   `SplitDivider.qml`: перетаскиваемый разделитель с магнитными точками `35/50/65`, вертикальной ориентацией в портрете `900×1440`, кнопками обмена слотов и сохранения Split-пары.
    *   `WorkspaceStage.qml`: слоты Fullscreen / Split / 1 плавающий слот (`Freeform` с 4 углами ресайза `36×36 dp` или `System PiP`; парковка `floatingDockedEdge != 0` к левому/правому краю в язычок `28×96 dp` действует для всего плавающего слота и обновляет `naomiGesture.setEdgeExclusionBand`), `hiddenPool`, глобальная агрегация `naomiAndroid.setSeen()` / `setWindows()`, плоский словарь `taskId → host`, `1:1` `naomiKeyboard.insetHeight`, баннер ANR/crash, `0` `hasOwnProperty` и `0` динамических `Qt.binding`.
    *   `WindowFactory.qml`: подписки на `naomiApps.deskWindow`, `naomiAndroid.window`, `naomiApps.exited`, `naomiWM.closeTaskRequested`, `naomiWM.psiEvictionNotice`, `naomiDisplayRx.switchModeRequested`, `naomiGames.gamepadsChanged`, `naomiAppCatalog.builtinLaunchRequested`; выделение `taskId` через `naomiWM.allocateTaskId(...)`, выбор слота через `naomiWM.consumePendingLaunchSlot(...)`, инстанцирование и уничтожение хостов/адаптеров.

##### 31. `shell/app/qml/shell_v2/hosts/WaylandSurfaceHost.qml`, `AndroidSurfaceHost.qml`, `SecondDisplayHost.qml` (Create)

*   **Type / Scope:** QML Native Window Hosts (0 импортов `desktop/`, явный список 3 файлов).
*   **Proposed Changes:**
    *   `WaylandSurfaceHost.qml`: поверх `WebSurface` (`opaque` до `shellSurface`, `pointerFrames`/`touchToPointer`/`touchMode`/`touchScrollSpeed`, `onPointerPressed`/`hapticRequested`, `naomiPadKeys.setTarget(rawSurfaceItem, gamePath, system)`, блокировка `fit()` при `liveResizing === true` и инкремент `naomiWM.incrementConfigureCount()`).
    *   `AndroidSurfaceHost.qml`: поверх `AndroidSurface` + `AndroidMove` (`hiddenPx = 64`, начальный `toplevel.sendMaximized(sizePx)`, `PointHandler` для фокуса, `naomiAndroid.wheel`, вызовы `mover.setPreview(...)`/`mover.commitResize()` и удержание `liveResizing`-снапшота до `mover.resizing == false` с таймаутом `600 мс`, 12-с QML `Timer` для `stuckDetected(taskId)` и вызов `naomiAndroid.markWindowShown(pkg)` при `ready`).
    *   `SecondDisplayHost.qml`: однократная адаптация `tablet/SecondDisplayView.qml` под `Tokens` + `DisplayVideoPlane` + `ShaderEffect { readonly property real scalePx: (typeof naomiDesk !== "undefined" && naomiDesk) ? naomiDesk.pixelScale : 2.0; blending: cornerRadiusPx > 0.0; property vector2d sizePx: Qt.vector2d(width * scalePx, height * scalePx); property real cornerRadiusPx: host.cornerRadius * scalePx; fragmentShader: Qt.resolvedUrl("../../../shaders/nv12_rounded.frag.qsb") }`, вызов `naomiDisplay.setPipRefreshOverride(60)` в `slotRole === "pip"` (и `0` при выходе из PiP), `suppressThreeFinger = true` в Fullscreen.

##### 32. `shell/app/qml/shell_v2/adapters/LegacyWebAdapter.qml`, `LegacyFilesAdapter.qml`, `LegacyTermAdapter.qml`, `LegacySettingsAdapter.qml`, `LegacyPreviewAdapter.qml`, `LegacyKeyboardAdapter.qml`, `LegacyDesktopSettings.qml` (Create — единственная зона импортов `desktop/` и `Naomi.Ui`)

*   **Type / Scope:** QML Quarantine Adapters (`0 diff` в `shell/app/qml/desktop/`, явный список 7 файлов).
*   **Proposed Changes:**
    *   Оконные адаптеры (наследуют `ShellWindowHost`, `z:20`):
        *   `LegacyWebAdapter.qml`: оборачивает `WebWindow`, держит `Item stableArea` (обновление только при `!host.liveResizing` с вызовом `naomiWM.incrementConfigureCount()`), `WebState`, неклипированный `WebMenu`/`WebBookmarks` через `shellBridge` и обработчики `naomiWeb` (`fullscreenChanged`, `contextMenu`, `fieldRequested`, `openRequested`, `downloadActivated`);
        *   `LegacyFilesAdapter.qml`: оборачивает `FilesWindow`, передаёт `Item deskProxy` (`dragPaths`, `dragStart`, `dragMove`, `dragEnd`, `openPreview`, `togglePreview`, `previewFollow`, `openTerminalAt`, `openWindow`), переводит координаты `dragMove`/`dragEnd` в корневой `SolarisShell` через `mapToItem` до проверки `globalX <= 24` для `shellBridge.openLeftPanelForDrop()` и вызывает `naomiDropShelf.addFiles(paths)` при сбросе;
        *   `LegacyTermAdapter.qml`: оборачивает `TermWindow`, держит `Item stableArea`, `TermState`, `textMenu`, `pendingTermCommand`; `takeFocus()` передаёт фокус прямо в `TermView` для `commandKeys`.
    *   Неоконные адаптеры (НЕ наследуют `ShellWindowHost`):
        *   `LegacySettingsAdapter.qml` (`z:40`, временная обёртка Фазы 1A над `tablet/TabletSettingsWindow.qml`, получает `cfg`/`screen`/`pad`/`touch`/`ui`/`term` из `LegacyDesktopSettings` и `desk`-колбэки из `shellBridge`; удаляется в подфазе 1B);
        *   `LegacyPreviewAdapter.qml` (`z:40`, `PreviewWindow` + `Item deskProxy` с реальными `width`/`height`);
        *   `LegacyKeyboardAdapter.qml` (`z:50`, `Naomi.Ui/KeyboardPanel` + `styleOverride: Tokens.isDay ? "solaris-light" : ""` + передача `naomiKeyboard.setRect(...)` с учётом поворота и `naomiKeyboard.setInsetHeight(panel.effectiveInsetHeight)`);
        *   `LegacyDesktopSettings.qml`: 6 `QtCore.Settings` групп (`cfg` = `mouse.conf`, `touch` = `trackpad.conf`, `screen` = `screen.conf`, `ui` = `interface.conf`, `term` = `term.conf`, `pad` = `gamepad.conf`), биндинги в `naomiStream.{mouse,trackpad,screen}` и `naomiKeyboard.suppressAutoShow`.

##### 33. `shell/app/qml/shell_v2/chrome/StatusStrip.qml`, `BottomGestureBar.qml` (Create)

*   **Type / Scope:** QML System Chrome (`z:30`, явный список 2 файлов).
*   **Proposed Changes:** Создать `StatusStrip.qml` (`20 dp` без фона, часы/батарея/статусы в свободных центральных `36%`) и `BottomGestureBar.qml` (`x ∈ (48 .. W - 48), height: 36 dp`, пилюля и свайп вверх для открытия `AppSpaceSheet` на `HomeCanvas`).

##### 34. `shell/app/qml/shell_v2/overlays/AppSpaceSheet.qml`, `LeftContextPanel.qml`, `RightControlPanel.qml`, `RecentsOverlay.qml` (Create)

*   **Type / Scope:** QML Core Overlays (`z:40`, явный список 4 файлов).
*   **Proposed Changes:**
    *   `AppSpaceSheet.qml`: лист на `MonolithSurface`, `1:1` над `naomiKeyboard.insetHeight` (`F0569`), верхний ряд `naomiAppCatalog.pinnedAndRecent` (клик запускает приложение/пару, долгое нажатие — `naomiAppCatalog.togglePin`), фильтры категорий (`all|recent|linux|android`), `GridView` из `AppIcon.qml` (`0` `ShaderEffect`/`MonolithSurface` в делегатах), поле поиска и `ListView` на `naomiOmniSearch.resultsModel` (с ролями `accent`/`canSplit`), долгое нажатие для запуска в `Split`/`Freeform`.
    *   `LeftContextPanel.qml`: якорение в нижних `55%`, сворачиваемые уведомления (`max 45%` высоты в обеих ориентациях; чтение фактических ключей `title`/`body`/`timeText`/`app`/`appIcon`; клик вызывает `naomiAppCatalog.resolveAppId(notif.app)` и передаёт payload в обработчик **до** `dismissNotification(id)` — `F0570`), живой MPRIS с обложкой и прогрессом, полка `DropShelf` (ключи `type`/`filePath`).
    *   `RightControlPanel.qml`: вертикальные ползунки яркости/громкости на `MonolithSlider { vertical: true }`, сетка переключателей `1×1`/`2×1` (`naomiPhone`, `naomiSystemTools`, `naomiDisplay.selectableRefreshRates` `>= 48 Гц`, `Parakeet STT`, `nightWarmth`, `Ночь/День`, долгое нажатие открывает раздел Настроек), кнопки Настроек, Скриншота, Питания.
    *   `RecentsOverlay.qml`: переключатель 3 Workspaces, карточки на `naomiWM`, отложенный асинхронный снапшот в реальных пропорциях (`F0585`), кнопка «Сохранить пару».

##### 35. `shell/tests/CMakeLists.txt` (Modify), `shell/tests/tst_solaris_qml_main.cpp`, `shell/tests/qml/tst_solaris_shell.qml`, `tools/tests/test_solaris_isolation.py`, `tools/tests/bench_solaris_144hz.py` (Create)

*   **Type / Scope:** Automated Verification Suite (QML Runner + Static Lint + On-Device 144 Гц Gate).
*   **Proposed Changes:**
    *   В `shell/tests/CMakeLists.txt` добавить таргет `tst_solaris_qml` (`shell/tests/tst_solaris_qml_main.cpp` на `QUICK_TEST_MAIN_WITH_SETUP`, регистрирует `MonolithSurface`, `SpringValue` и мок-глобалы `naomiSolaris`/`naomiWidgets`/`naomiAppCatalog`/`naomiOmniSearch`/`naomiWM`/`naomiDesk`/`naomiPhone`) + `shell/tests/qml/tst_solaris_shell.qml` (размещён внутри `shell/`, поэтому автоматически попадает в архив `tools/pipa.py`): тесты `F0570`, `F0582`, `F0585`, `F0619`, `F0622`, `F0569`, портрет `900×1440`, `NoteEditorSheet` (лимит `32768`), error-boundary при битом виджете.
    *   `tools/tests/test_solaris_isolation.py`: при запуске через `unittest` читает `SOLARIS_BASE_REF` (с авто-фолбэком `git merge-base HEAD main` / `HEAD~1`, если `origin/upgrade/pipa-v0.6` отсутствует), а при прямом CLI-запуске принимает `--base-ref`; проверяет 4 инварианта: (1) `0` импортов `regex:(?:\.\./)+desktop` и модуля `Naomi.Ui` вне `shell_v2/adapters/`, (2) `0` `MonolithSurface` и `ShaderEffect` внутри делегатов `ListView`/`GridView` и внутри `Repeater` вне `shell_v2/home/HomeCanvas.qml` (с рекурсивной проверкой вынесенных компонентов-делегатов), (3) `0` вызовов `hasOwnProperty` и динамических `Qt.binding` в `WorkspaceStage.qml`, (4) `0` изменений в `shell/app/qml/desktop/**` относительно `BASE_REF`.
    *   `tools/tests/bench_solaris_144hz.py`: запускается с ПК (`--ssh <host>`) или локально (`--local`), прогоняет 6 сценариев на `pipa` через `DeskProbe::ShellState()`, `Trace()`, `Gc()`, `Sample()` и `/sys/class/kgsl/kgsl-3d0/gpubusy`, выполняет `systemctl reset-failed naomi-shell` до и после сценария 6 и подаёт синтетические свайпы через `uinput`/evdev, откалиброванный под `2880×1800` `pipa` (не используя `device/touchinject.py` от Pixel 5).

---

#### Подфаза 1B — Нативные настройки, паритетные оверлеи, опциональный `LockScreen` и документация

##### 36. `shell/app/qml/shell_v2/overlays/SolarisSettingsSheet.qml` (Create) и `shell/app/qml/shell_v2/adapters/LegacySettingsAdapter.qml` (Delete)

*   **Type / Scope:** QML Settings Overlay (`z:40`, открывается из `AppSpaceSheet` и `RightControlPanel`).
*   **Proposed Changes:** Реализовать 7 разделов (1:1 с `TabletSettingsWindow.qml:63-71`): `network` (Wi-Fi, 4-аргументный BlueZ-паринг `confirm|display` через `PhoneClient`, VPN через `SystemTools::vpnActive`, `pipa-mode`, `pipa-tg-proxy`), `screen` (яркость, автояркость, VRR `selectableRefreshRates`, поворот, `nightWarmth`, звук), `popkalink` (2-й экран, зеркало, буфер), `appearance` (Ночь/День, `bottomCornerPanels`, `lockScreenEnabled`, `reducedMotion`, `clock24h`, виджеты), `battery` (заряд, лимиты с `minUpper`/`backend`, здоровье, профиль питания), `input` (клавиатура, мышь/трекпад/геймпад через `LegacyDesktopSettings` с обратно-совместимой записью INI), `system` (SM8250, `AppSceneProfile`, `diagnosticHud`, сброс). Удалить временный `LegacySettingsAdapter.qml`.

##### 37. `shell/app/qml/shell_v2/overlays/LockScreen.qml`, `ShotSelectV2.qml`, `ShotThumbV2.qml`, `OcrResultCard.qml`, `VolumeOsdV2.qml`, `AndroidLaunchOverlay.qml`, `RotateHintPill.qml`, `ImmersiveGuardPill.qml`, `PowerMenuDialog.qml`, `DiagnosticHud.qml` (Create)

*   **Type / Scope:** QML Parity Overlays (`z:40` / `z:60`, явный список 10 файлов).
*   **Proposed Changes:**
    *   `LockScreen.qml` (`z:60`, активен при `naomiSolaris.lockScreenEnabled === true` и пробуждении `displayOn: false → true`): часы, MPRIS, заголовки уведомлений (`title` без `body`), выставляет `naomiGesture.lockScreenActive = true`, разблокировка свайпом вверх `>= 120 dp` или скоростью `vy < -450 dp/с`.
    *   `ShotSelectV2.qml` (`z:40/8`, выделение области по `naomiShot.selectRequested`), `ShotThumbV2.qml` (`z:40/8`, миниатюра `image://deskshot/N` с кнопкой OCR), `OcrResultCard.qml` (`z:40/8`, результат `Screen Lens OCR` с копированием в буфер).
    *   `VolumeOsdV2.qml` (`z:40/9`, отклик на `naomiPower.volumeKey`/`naomiPhone.audio`), `AndroidLaunchOverlay.qml` (`z:40/9`, индикатор `naomiAndroid.launchingPackages`), `RotateHintPill.qml` (`z:40/9`, кнопка поворота по `naomiRotation.suggestedOrientation`), `ImmersiveGuardPill.qml` (`z:40/9`, баннер `naomiGesture.immersiveHintVisible`).
    *   `PowerMenuDialog.qml` (`z:40/10`, меню «Выключить» / «Перезагрузить» / «Перезагрузить в Android (One UI)» с нативным модальным подтверждением на `Popka.Design` и прямым вызовом `naomiSystemTools.bootAndroid()` — без импорта `desktop/BootAndroidDialog.qml`).
    *   `DiagnosticHud.qml` (`z:60`, видим при `naomiSolaris.diagnosticHud`): отображает `naomiDisplay.{fps,p95Ms,drops,refreshHz}`, `naomiDesk.{guiPolishSyncMs,renderThreadMs,framesInIdle}` и `naomiGesture.stateName`.

##### 38. `shell/app/qml/shell_v2/SolarisShell.qml` (Modify)

*   **Type / Scope:** QML Shell Composition Root (подфаза 1B wiring).
*   **Proposed Changes:** Заменить `LegacySettingsAdapter` на `SolarisSettingsSheet` в `SystemOverlays` (`z:40`), подключить 10 оверлеев из п. 37 в их слои `z:40` (по внутреннему порядку `8..10`) и `z:60` (`LockScreen`, `DiagnosticHud`), и привязать `naomiGesture.lockScreenActive` к `lockScreen.active`.

##### 39. `docs/PIPA.md` и `docs/SHELL.md` (Modify)

*   **Type / Scope:** Project Documentation (не затрагивать `docs/TABLET.md`, относящийся к Android-клиенту Galaxy Tab S5e + Pi).
*   **Proposed Changes:** В `docs/PIPA.md` (и с краткой отсылкой в `docs/SHELL.md`) задокументировать 3-режимный `NAOMI_SHELL_MODE=solaris|tablet|legacy`, rolling 60-с `Boot-Crash Sentinel`, пути `~/.config/naomi/solaris/`, карту угловых жестов и схему `org.naomi.DeskTest /probe ShellState()`.

---

### Verification Plan

*   **Гейт Фазы 0 (независимая сборка и C++ тесты; дефолт `tablet` не затронут):**
    *   Обновление пакетов devroot (однократно): `sudo sh "$SRC/device/devroot.sh" packages` (устанавливает `qml6-module-qttest`).
    *   Сборка на `pipa` с ПК: `py -3 tools/pipa.py build --ssh <host> --jobs 2` (`0` ошибок C++, `0` ошибок `Qt6::qsb` для `nv12_rounded.frag`, `monolith_rim.{vert,frag}`, `0` циклических зависимостей `naomi-compositor`).
    *   C++ unit-тесты (в devroot на `pipa` через `devroot.sh user`, либо standalone `cmake -B build-tests shell/tests` на хосте с Qt6):
        `cmake -B build-tests shell -DNAOMI_BUILD_TESTS=ON && cmake --build build-tests --target naomi-solaris-tests && ctest --test-dir build-tests --output-on-failure`
        и `python3 -m unittest tools/tests/test_tablet_touch_pipeline.py` — 100% pass.
    *   Регрессионный smoke-тест на `pipa`: запуск с дефолтным `NAOMI_SHELL_MODE=tablet` (фон `Main.qml` остался `#0C1426`, `sensors.Watch` не конфликтует, `nv12.frag.qsb` работает в `SecondDisplayView` и `PreviewWindow`).
*   **Гейт подфазы 1A (ранняя проверка ядра Solaris и 144 Гц на `pipa`):**
    *   Сборка на `pipa` с ПК: `py -3 tools/pipa.py build --ssh <host> --jobs 2` (`0` ошибок `Qt6::qsb` для `monolith_bg.frag`).
    *   Статический линтер изоляции (на ПК): `python3 -m unittest tools/tests/test_solaris_isolation.py` (или `python3 tools/tests/test_solaris_isolation.py --base-ref <ref>`) — 100% pass (`0` импортов `(?:\.\./)+desktop` и `Naomi.Ui` вне `adapters/`, `0` `MonolithSurface`/`ShaderEffect` в делегатах `ListView`/`GridView` и `Repeater` вне `HomeCanvas.qml`, `0` `hasOwnProperty`/`Qt.binding` в `WorkspaceStage`, `0` diff в `shell/app/qml/desktop/**`).
    *   Headless QML-тесты (в devroot на `pipa` в том же каталоге `build-tests`):
        `cmake --build build-tests --target tst_solaris_qml naomi-ui-qml naomi-shell-qml && QT_QPA_PLATFORM=offscreen NAOMI_SHADER_DIR=$PWD/build-tests/app/shaders ./build-tests/tests/tst_solaris_qml -input shell/tests/qml/tst_solaris_shell.qml -import build-tests/qml -import build-tests/app/qml` — 100% pass.
    *   On-Device 120/144 Гц E2E & Rollback Gate (запуск с ПК: `py -3 tools/tests/bench_solaris_144hz.py --ssh <host>` — 6 сценариев):
        1. Простой `HomeCanvas` (0 и 6 виджетов, Ночь и День): `ShellState().display.activeAnimations == 0`, `framesInIdle <= 1` за `5 с`, `CPU < 0,5%`.
        2. Прокрутка `AppSpaceSheet` (`>= 40` приложений) @ `144 Гц`: `drops == 0`, `p95 <= 6,94 мс`, `guiPolishSyncMs + renderThreadMs < 3,0 мс`.
        3. Открытие `LeftContextPanel` / `RightControlPanel` (верхние и нижние углы) поверх `naomi-web` / `PopkaLink` 120 Гц: `drops <= 1` на переход, `p95 <= 8,33 мс`.
        4. Перетаскивание Split-разделителя (`35↔50↔65`) и угла `Floating Freeform` (вкл. `naomi-web`): `waylandConfigureCount` дельта `== 0` во время движения, `== 1` при отпускании.
        5. Память (`DeskProbe::Gc()` до и после 20 циклов оверлеев/поворотов): дрейф `rssAfterTrimMb < 10 МБ`, суммарный `RSS < 280 МБ`.
        6. Аварийный откат (`systemctl reset-failed naomi-shell` до/после): инъекция битого `SolarisShell.qml` и 2 нештатных падения в окне `60 с` → `ShellState().shellMode == "tablet"` и подтверждённый переход `ShellState().gesture.state != "idle"` при uinput-свайпе; 3-е падение и `NAOMI_SHELL_MODE=legacy` стартуют `Desktop.qml` с рабочими `~/.config/naomi/desktop/*.conf`.
*   **Гейт подфазы 1B (полный паритет перед переключением дефолта на `solaris`):**
    *   Повторный прогон `test_solaris_isolation.py`, `tst_solaris_qml` и `bench_solaris_144hz.py --ssh <host>` после замены `LegacySettingsAdapter` на `SolarisSettingsSheet` и добавления `LockScreen` + паритетных оверлеев.
    *   Проверка приватности `LockScreen`: при `lockScreenEnabled == true` угловые/краевые uinput-свайпы оставляют `ShellState().gesture.state == "idle"`, `body` уведомлений скрыт до разблокировки, свайп вверх `>= 120 dp` снимает блокировку; проверка `ShotSelectV2` + `Screen Lens OCR` и диалога перезагрузки в One UI.
