// НаомиФон Mirror — окно с рабочим столом телефона или его экраном (docs/STREAM.md, «Окно на Mac»; docs/DESKTOP.md).
// Electron: renderer.js ведёт трансляцию и ввод, здесь — окно и меню. На Mac AWDL выключен, пока окно открыто.
//   tools/mirror        — запустить из репозитория (Electron — mirror/node_modules: npm install)
//   tools/mirror_win.py — запуск через ADB или Wi-Fi (docs/WINDOWS-MIRROR.md)
//   mirror/build.sh     — NaomiPhone Mirror.app со своим значком, в /Applications
// Для проверок: NAOMI_MIRROR_SHOT=файл.png — снимок окна раз в 2 с; NAOMI_MIRROR_HUD=1 — цифры сразу и в журнал
// (ELECTRON_ENABLE_LOGGING=1); NAOMI_MIRROR_INPUT=файл.json — сценарий ввода: окно подаёт в страницу события
// ([{wait: мс, event: {...}}], как webContents.sendInputEvent) каждый раз, когда файл меняется, — тот же путь, что
// у мыши и клавиатуры; ещё — размер окна и полный экран (windowSize, fullscreen: форма стола). NAOMI_MIRROR_TRACE=файл.csv — времена каждого кадра (renderer.js, «Плавность по Wi-Fi»);
// NAOMI_MIRROR_DUMP=файл.h264 — принятый поток (разбор качества: ffmpeg -debug qp, docs/STREAM.md, «Качество»).
let electron = null;
try { electron = require('electron'); } catch {}
const { app, BrowserWindow, Menu, Tray, clipboard, dialog, ipcMain, nativeImage, screen } =
  typeof electron === 'object' && electron !== null ? electron : {};
const fs = require('fs');
const path = require('path');
const { execFile, execFileSync } = require('child_process');
const { accelerators } = require('./keyboard');
const { PopkaLinkController } = require('./popkalink');
const popkaLink = new PopkaLinkController();
let tray = null;
const IS_MAC = process.platform === 'darwin';
const IS_WINDOWS = process.platform === 'win32';
const SHORTCUTS = accelerators(IS_MAC);

if (app && IS_WINDOWS) {
  // Аппаратное декодирование и zero-copy вывод без троттлинга рендерера для минимальной задержки по USB.
  app.commandLine.appendSwitch('enable-zero-copy');
  app.commandLine.appendSwitch('enable-gpu-rasterization');
  app.commandLine.appendSwitch('ignore-gpu-blocklist');
  app.commandLine.appendSwitch('disable-renderer-backgrounding');
  app.commandLine.appendSwitch('disable-background-timer-throttling');
}

// AWDL (docs/STREAM.md, «Плавность по Wi-Fi»): радио AirDrop, Handoff, AirPlay раз в полсекунды уводит Wi-Fi Mac с
// канала роутера на 90–190 мс — главная причина рывков трансляции по Wi-Fi. Пока окно открыто, AWDL выключен, и раз
// в 2 с — проверка: macOS включает его сама (просят AirDrop, Handoff…) — снова выключить. Закрыли окно — включить
// обратно: AirDrop и Handoff снова работают. Права — одно разрешение sudo без пароля ровно на эти две команды,
// пользователь ставит его сам (/etc/sudoers.d/naomiphone-awdl, там же в STREAM.md); без него окно работает как раньше.
const awdl = {
  allowed: IS_MAC,
  timer: null,
  set(up, sync) {
    if (!this.allowed) return;
    const args = ['-n', '/sbin/ifconfig', 'awdl0', up ? 'up' : 'down'];
    if (sync) {
      try { execFileSync('/usr/bin/sudo', args); } catch {}
      return;
    }
    execFile('/usr/bin/sudo', args, (e) => {
      if (!e) return;
      this.allowed = false;   // разрешения нет — больше не пробовать
      this.stop();
      console.log('AWDL: нет разрешения sudo (docs/STREAM.md) — остаётся как есть');
    });
  },
  check() {
    if (!this.allowed) {
      this.stop();
      return;
    }
    execFile('/sbin/ifconfig', ['awdl0'], (e, out) => {
      if (!e && /status: active/.test(out)) {
        console.log('AWDL: включился — выключаю');
        this.set(false);
      }
    });
  },
  start() {
    if (!this.allowed || this.timer) return;
    this.check();
    this.timer = setInterval(() => this.check(), 2000);
  },
  stop() {
    if (this.timer) {
      clearInterval(this.timer);
      this.timer = null;
    }
  },
};

// Окно — то, что смотрим: рабочий стол (docs/DESKTOP.md) — 1280 × 720 точек, точка в точку со столом; экран телефона
// 720 × 1560 — 360 × 780 точек (на Retina с двойной плотностью — пиксель в пиксель). На Windows учитываем
// display.scaleFactor, чтобы режим «1:1 пиксел-в-пиксел» попадал строго в физические пиксели монитора (100/125/150/200%).
const CHROME_WIN = 64, CHROME_OTHER = 32;   // место под рамку, заголовок и меню окна (DIP)
const VIEW = { desktop: { w: 1280, h: 720 }, phone: { w: 360, h: 780 } };

const PRESET_SHARPNESS = { ultra: 0.30, sharp120: 0.45, esports: 0.65 };
const VALID_PRESETS = new Set(['ultra', 'sharp120', 'esports']);
const VALID_SHARPNESS = [0, 0.30, 0.45, 0.65];
const VALID_WINDOW_MODES = new Set(['fit', '1:1', 'fullscreen']);

function defaultPrefs() {
  return {
    preset: 'sharp120',
    hevc10: 'auto',
    sharpness: PRESET_SHARPNESS.sharp120,
    windowMode: 'fit',
  };
}

function sanitizePrefs(raw) {
  const base = defaultPrefs();
  if (!raw || typeof raw !== 'object') return base;
  const preset = VALID_PRESETS.has(raw.preset) ? raw.preset : base.preset;
  const hevc10 = raw.hevc10 === 'off' ? 'off' : 'auto';
  const rawSharp = Number(raw.sharpness);
  const sharpness = Number.isFinite(rawSharp)
    ? VALID_SHARPNESS.reduce((best, v) => (Math.abs(v - rawSharp) < Math.abs(best - rawSharp) ? v : best), PRESET_SHARPNESS[preset])
    : PRESET_SHARPNESS[preset];
  const windowMode = VALID_WINDOW_MODES.has(raw.windowMode) ? raw.windowMode : base.windowMode;
  return { preset, hevc10, sharpness, windowMode };
}

let prefs = defaultPrefs();
function prefsPath() {
  return app ? path.join(app.getPath('userData'), 'prefs.json') : null;
}
function loadPrefs() {
  try {
    const file = prefsPath();
    if (file && fs.existsSync(file)) {
      prefs = sanitizePrefs(JSON.parse(fs.readFileSync(file, 'utf8')));
      return prefs;
    }
  } catch {}
  prefs = defaultPrefs();
  return prefs;
}
function savePrefs() {
  try {
    const file = prefsPath();
    if (!file) return;
    fs.mkdirSync(path.dirname(file), { recursive: true });
    fs.writeFileSync(file, JSON.stringify(prefs, null, 2));
  } catch {}
}

function resolveDisplay(winOrDisplay) {
  if (winOrDisplay && typeof winOrDisplay === 'object' && winOrDisplay.workAreaSize) {
    return winOrDisplay;
  }
  if (screen) {
    try {
      if (winOrDisplay && typeof winOrDisplay.isDestroyed === 'function' && !winOrDisplay.isDestroyed()) {
        return screen.getDisplayMatching(winOrDisplay.getBounds());
      }
    } catch {}
    try {
      return screen.getPrimaryDisplay();
    } catch {}
  }
  return { workAreaSize: { width: 1920, height: 1032 }, scaleFactor: 1, displayFrequency: 60 };
}

function fitSize(mode, frame, winOrDisplay = null, windowMode = 'fit', options = {}) {
  const isWin = options.isWindows ?? IS_WINDOWS;
  const disp = resolveDisplay(winOrDisplay);
  const area = disp.workAreaSize || { width: 1920, height: 1032 };
  const sf = disp.scaleFactor > 0 ? disp.scaleFactor : 1;
  let chromeH = options.chromeHeight ?? (isWin ? CHROME_WIN : CHROME_OTHER);
  let chromeW = options.chromeWidth ?? 16;
  if (winOrDisplay && typeof winOrDisplay.isDestroyed === 'function' && !winOrDisplay.isDestroyed()
      && typeof winOrDisplay.getBounds === 'function' && typeof winOrDisplay.getContentBounds === 'function') {
    try {
      const b = winOrDisplay.getBounds();
      const c = winOrDisplay.getContentBounds();
      const dh = b.height - c.height;
      const dw = b.width - c.width;
      if (dh >= 24 && dh <= 160) chromeH = dh;
      if (dw >= 0 && dw <= 64) chromeW = dw;
    } catch {}
  }
  const maxW = Math.max(180, area.width - chromeW);
  const maxH = Math.max(180, area.height - chromeH - 8);

  if (isWin && frame?.width > 0 && frame?.height > 0) {
    const dipW = frame.width / sf;
    const dipH = frame.height / sf;
    if (windowMode === '1:1') {
      // Строгое попадание 1:1 в физические пиксели монитора; если кадр крупнее монитора (напр. 2880×1800 на 1080p),
      // пробуем целочисленный 2:1 суперсэмплинг, иначе пропорционально вписываем в рабочую область.
      if (dipW <= maxW && dipH <= maxH) {
        return { width: Math.round(dipW), height: Math.round(dipH) };
      }
      if (frame.width >= 2400 && dipW / 2 <= maxW && dipH / 2 <= maxH) {
        return { width: Math.round(dipW / 2), height: Math.round(dipH / 2) };
      }
    }
    const k = Math.min(1, maxW / dipW, maxH / dipH);
    return { width: Math.round(dipW * k), height: Math.round(dipH * k) };
  }

  const v = VIEW[mode] || VIEW.desktop;
  const k = Math.min(1, maxW / v.w, maxH / v.h);
  return { width: Math.round(v.w * k), height: Math.round(v.h * k) };
}

function displayHz(win) {
  return resolveDisplay(win).displayFrequency || 60;
}

function displayScale(win) {
  return resolveDisplay(win).scaleFactor || 1;
}

function windowIcon() {
  const png = path.join(__dirname, 'icon.png');
  if (!IS_WINDOWS) return png;
  const ico = nativeImage.createFromPath(path.join(__dirname, 'icon.ico'));
  return ico.isEmpty() ? png : ico;
}

const winState = {
  mode: 'desktop',
  frame: null,
  lastNonFsMode: 'fit',
};

function notifyPrefs(win) {
  if (win && !win.isDestroyed()) win.webContents.send('prefs', { ...prefs });
}

function updatePrefs(win, patch) {
  prefs = sanitizePrefs({ ...prefs, ...patch });
  if (prefs.windowMode !== 'fullscreen') winState.lastNonFsMode = prefs.windowMode;
  savePrefs();
  if (win && !win.isDestroyed()) {
    setMenu(win);
    notifyPrefs(win);
  }
}

function applyWindowMode(win, targetMode) {
  if (!win || win.isDestroyed()) return;
  updatePrefs(win, { windowMode: targetMode });
  if (targetMode === 'fullscreen') {
    if (!win.isFullScreen()) win.setFullScreen(true);
    return;
  }
  const applySize = () => {
    if (win.isDestroyed() || win.isFullScreen()) return;
    if (win.isMaximized()) win.unmaximize();
    const { width, height } = fitSize(winState.mode, winState.frame, win, targetMode);
    win.setContentSize(width, height);
  };
  if (win.isFullScreen()) {
    win.once('leave-full-screen', applySize);
    win.setFullScreen(false);
  } else {
    applySize();
  }
}

function createWindow() {
  const { width, height } = fitSize('desktop', null, null, prefs.windowMode);
  const win = new BrowserWindow({
    width,
    height,
    useContentSize: true,
    minWidth: 180,
    minHeight: 180,
    title: IS_WINDOWS ? 'PopkaPhone Mirror' : 'PopkaPhone',
    backgroundColor: '#000000',
    ...(IS_WINDOWS ? { icon: windowIcon(), autoHideMenuBar: false } : {}),
    webPreferences: {
      // страница своя, из репозитория: ей нужен Node (ssh, файлы ключей)
      nodeIntegration: true,
      contextIsolation: false,
      backgroundThrottling: false,
    },
  });
  if (IS_WINDOWS) win.on('page-title-updated', (event) => event.preventDefault());
  if (IS_WINDOWS && prefs.windowMode === 'fullscreen') win.setFullScreen(true);
  win.loadFile(path.join(__dirname, 'index.html'));
  // телефон сказал, что теперь идёт (Hello): окно — под него
  // заголовок: что смотрим и по чему идёт (кабель или Wi-Fi — окно переходит само, docs/STREAM.md)
  let shown = 'desktop', way = '';
  const name = IS_WINDOWS ? 'PopkaPhone Mirror' : 'PopkaPhone';
  const title = () => {
    if (win.isDestroyed()) return;
    win.setTitle(name + (shown === 'phone' ? '' : ' — рабочий стол')
      + (way === 'кабель' ? ' · по кабелю' : way ? ' · по Wi-Fi' : ''));
  };
  const onFit = (_e, mode, frame) => {
    if (win.isDestroyed()) return;
    const modeChanged = winState.mode !== mode;
    shown = mode;
    winState.mode = mode;
    winState.frame = frame || null;
    title();
    if (modeChanged) setMenu(win);
    if (win.isFullScreen()) return;
    if (IS_WINDOWS && prefs.windowMode === '1:1') {
      if (win.isMaximized()) win.unmaximize();
      const { width: w, height: h } = fitSize(mode, frame, win, '1:1');
      win.setContentSize(w, h);
    } else if (!win.isMaximized()) {
      const { width: w, height: h } = fitSize(mode, frame, win, prefs.windowMode);
      win.setContentSize(w, h);
    }
  };
  const onVia = (_e, v) => {
    if (win.isDestroyed()) return;
    way = v;
    title();
  };
  const onHudState = (_e, on) => {
    winState.hud = !!on;
    if (!win.isDestroyed()) setMenu(win);
  };
  ipcMain.on('fit', onFit);
  ipcMain.on('via', onVia);
  ipcMain.on('hud-state', onHudState);
  win.on('closed', () => {
    ipcMain.removeListener('fit', onFit);
    ipcMain.removeListener('via', onVia);
    ipcMain.removeListener('hud-state', onHudState);
    clearTimeout(dpiRefitTimer);
  });
  win.on('enter-full-screen', () => {
    if (prefs.windowMode !== 'fullscreen') {
      winState.lastNonFsMode = prefs.windowMode;
      updatePrefs(win, { windowMode: 'fullscreen' });
    }
  });
  win.on('leave-full-screen', () => {
    if (prefs.windowMode === 'fullscreen') {
      updatePrefs(win, { windowMode: winState.lastNonFsMode || 'fit' });
    }
  });
  let lastHz = displayHz(win);
  let lastScale = displayScale(win);
  let dpiRefitTimer = null;
  const checkDisplay = () => {
    if (win.isDestroyed()) return;
    const hz = displayHz(win);
    if (hz !== lastHz) {
      lastHz = hz;
      win.webContents.send('screen-hz', hz);
    }
    const sf = displayScale(win);
    if (sf !== lastScale) {
      lastScale = sf;
      if (IS_WINDOWS && prefs.windowMode === '1:1' && !win.isFullScreen() && winState.frame) {
        clearTimeout(dpiRefitTimer);
        dpiRefitTimer = setTimeout(() => {
          if (win.isDestroyed() || win.isFullScreen() || prefs.windowMode !== '1:1' || !winState.frame) return;
          if (win.isMaximized()) win.unmaximize();
          const { width: w, height: h } = fitSize(winState.mode, winState.frame, win, '1:1');
          win.setContentSize(w, h);
        }, 150);
      }
    }
  };
  win.on('moved', checkDisplay);
  win.on('resized', checkDisplay);
  return win;
}

if (ipcMain) {
  // Текст локального буфера — странице (у неё модуля clipboard нет).
  ipcMain.handle('clipboard-text', () => clipboard.readText());
  // где хранить обои заставки (docs/SCREENS.md), частота экрана и сохранённые настройки — странице
  ipcMain.on('user-data', (e) => { e.returnValue = app.getPath('userData'); });
  ipcMain.on('screen-hz', (e) => { e.returnValue = displayHz(BrowserWindow.fromWebContents(e.sender) || mainWin); });
  ipcMain.on('prefs', (e) => { e.returnValue = { ...prefs }; });
}

function updateTrayTooltip() {
  if (!tray) return;
  const st = popkaLink.state;
  const tel = st.telemetry;
  tray.setToolTip(tel
    ? `PopkaLink · pipa ${tel.battery ?? '?'}%${tel.charging ? '⚡' : ''} · ${tel.hz ?? '?'} Гц · ${st.route}`
    : `PopkaLink · ${st.running ? st.route : 'готов'}`);
}

function setMenu(win) {
  if (!win || win.isDestroyed()) return;
  const show = (mode) => { if (win && !win.isDestroyed()) win.webContents.send('mode', mode); };
  const view = {
    label: 'Вид',
    submenu: [
      { label: 'Рабочий стол', type: 'radio', checked: winState.mode !== 'phone',
        accelerator: SHORTCUTS.desktop, registerAccelerator: IS_MAC, click: () => show('desktop') },
      { label: IS_WINDOWS ? 'Экран планшета' : 'Экран телефона', type: 'radio', checked: winState.mode === 'phone',
        accelerator: SHORTCUTS.phone, registerAccelerator: IS_MAC, click: () => show('phone') },
      { type: 'separator' },
    ],
  };
  if (IS_MAC) {
    view.submenu.push({ role: 'reload', label: 'Переподключить' }, { role: 'toggleDevTools' });
    Menu.setApplicationMenu(Menu.buildFromTemplate([{ role: 'appMenu' }, view, { role: 'windowMenu' }]));
    return;
  }
  const selectPreset = (preset) => updatePrefs(win, { preset, sharpness: PRESET_SHARPNESS[preset] });
  const sharpChecked = (v) => Math.abs(prefs.sharpness - v) < 0.01;
  // Сочетания обрабатывает renderer, который знает режим экрана и различает AltGr и Ctrl+Alt.
  view.submenu.push(
    {
      label: 'Качество (USB)',
      submenu: [
        { label: 'Ультра-чёткость (2880×1800 @ 60 к/с)', type: 'radio', checked: prefs.preset === 'ultra',
          click: () => selectPreset('ultra') },
        { label: 'Чёткий 120 Гц (2160×1350 @ 120 к/с)', type: 'radio', checked: prefs.preset === 'sharp120',
          click: () => selectPreset('sharp120') },
        { label: 'Киберспорт 10 мс (1440×900 @ 120 к/с)', type: 'radio', checked: prefs.preset === 'esports',
          click: () => selectPreset('esports') },
      ],
    },
    {
      label: '10-bit HEVC (Main 10)',
      submenu: [
        { label: 'Авто', type: 'radio', checked: prefs.hevc10 === 'auto',
          click: () => updatePrefs(win, { hevc10: 'auto' }) },
        { label: 'Выкл', type: 'radio', checked: prefs.hevc10 === 'off',
          click: () => updatePrefs(win, { hevc10: 'off' }) },
      ],
    },
    {
      label: 'Резкость FidelityFX CAS',
      submenu: [
        { label: 'Выкл (0.0)', type: 'radio', checked: sharpChecked(0),
          click: () => updatePrefs(win, { sharpness: 0 }) },
        { label: 'Мягкая (0.30)', type: 'radio', checked: sharpChecked(0.30),
          click: () => updatePrefs(win, { sharpness: 0.30 }) },
        { label: 'Средняя (0.45)', type: 'radio', checked: sharpChecked(0.45),
          click: () => updatePrefs(win, { sharpness: 0.45 }) },
        { label: 'Чёткая (0.65)', type: 'radio', checked: sharpChecked(0.65),
          click: () => updatePrefs(win, { sharpness: 0.65 }) },
      ],
    },
    {
      label: 'Режим окна',
      submenu: [
        { label: 'Вписать в окно', type: 'radio', checked: prefs.windowMode === 'fit',
          click: () => applyWindowMode(win, 'fit') },
        { label: '1:1 пиксел-в-пиксел', type: 'radio', checked: prefs.windowMode === '1:1',
          click: () => applyWindowMode(win, '1:1') },
        { label: 'Полный экран', type: 'radio', checked: prefs.windowMode === 'fullscreen',
          click: () => applyWindowMode(win, 'fullscreen') },
      ],
    },
    { type: 'separator' },
    { label: 'Статистика', type: 'checkbox', checked: !!winState.hud, accelerator: SHORTCUTS.hud, registerAccelerator: false,
      click: () => win.webContents.send('toggle-hud') },
    { label: 'Переподключить', click: () => win.webContents.reload() },
    { label: 'Инструменты разработчика', click: () => win.webContents.toggleDevTools() },
  );
  const buildPopkaLinkItems = () => {
    const st = popkaLink.state;
    const tel = st.telemetry;
    const telText = tel
      ? `pipa: ${tel.battery ?? '?'}%${tel.charging ? '⚡' : ''} · ${tel.hz ?? '?'} Гц · яркость ${tel.brightness ?? '?'}%`
      : (st.connected ? `Связь: ${st.route}` : 'pipa: ожидание подключения');
    return [
      { label: telText, enabled: false },
      { type: 'separator' },
      {
        label: st.secondDisplay && st.running ? 'Выключить 2-й монитор (Win+Alt+P)' : 'Включить pipa как 2-й монитор (Win+Alt+P)',
        type: 'checkbox',
        checked: st.running && st.secondDisplay,
        enabled: popkaLink.available(),
        click: () => popkaLink.toggleSecondDisplay(),
      },
      {
        label: 'Звук Windows → 4 динамика pipa',
        type: 'checkbox',
        checked: st.audio,
        enabled: popkaLink.available(),
        click: () => popkaLink.setAudio(!st.audio),
      },
      {
        label: 'Общая мышь и клавиатура (край экрана)',
        submenu: [
          { label: 'Выкл', type: 'radio', checked: st.edge === 'none', click: () => popkaLink.setEdge('none') },
          { label: 'Правый край монитора', type: 'radio', checked: st.edge === 'right', click: () => popkaLink.setEdge('right') },
          { label: 'Левый край монитора', type: 'radio', checked: st.edge === 'left', click: () => popkaLink.setEdge('left') },
          { label: 'Верхний край монитора', type: 'radio', checked: st.edge === 'top', click: () => popkaLink.setEdge('top') },
          { label: 'Нижний край монитора', type: 'radio', checked: st.edge === 'bottom', click: () => popkaLink.setEdge('bottom') },
        ],
      },
      {
        label: 'Яркость экрана pipa',
        submenu: [25, 50, 75, 100].map((pct) => {
          const activePct = st.brightness != null
            ? st.brightness
            : (tel && typeof tel.brightness === 'number' ? Math.round(tel.brightness / 25) * 25 : null);
          return {
            label: `${pct}%`,
            type: 'radio',
            checked: activePct === pct,
            enabled: st.running,
            click: () => popkaLink.setBrightness(pct),
          };
        }),
      },
      { type: 'separator' },
      {
        label: 'Прямой каст видеофайла на pipa (PopkaTV)…',
        enabled: popkaLink.available(),
        click: async () => {
          const res = await dialog.showOpenDialog(win, {
            title: 'Выберите видео для прямого воспроизведения на pipa',
            filters: [{ name: 'Видео', extensions: ['mp4', 'mkv', 'webm', 'mov'] }],
            properties: ['openFile'],
          });
          if (!res.canceled && res.filePaths[0]) popkaLink.castFile(res.filePaths[0]);
        },
      },
      {
        label: 'Остановить каст видео',
        enabled: st.running,
        click: () => popkaLink.castStop(),
      },
      { type: 'separator' },
      {
        label: 'Сопряжение по Wi-Fi (6-значный код)',
        enabled: popkaLink.available(),
        click: () => popkaLink.triggerPairing(),
      },
      {
        label: 'Остановить службу PopkaLink',
        enabled: st.running,
        click: () => popkaLink.stop(),
      },
    ];
  };

  const popkaMenu = { label: 'PopkaLink', submenu: buildPopkaLinkItems() };
  const help = {
    label: 'Справка',
    submenu: [{
      label: 'Сочетания клавиш',
      click: () => dialog.showMessageBox(win, {
        title: 'PopkaPhone Mirror & PopkaLink',
        message: 'Сочетания клавиш',
        detail: [
          'Win+Alt+P — переключить pipa: 2-й монитор Windows ↔ PopkaPhone OS',
          SHORTCUTS.desktop + ' / ' + SHORTCUTS.phone + ' — рабочий стол / экран устройства',
          SHORTCUTS.hud + ' — статистика кадра и связи',
          'Ctrl+V — вставить текст из локального буфера',
          'Ctrl+C/A/Z/X — команды рабочего стола',
          'Esc / Alt+↑ / Alt+↓ — назад / домой / шторка на экране устройства',
          'Alt+↑ / Alt+← / Alt+→ / Alt+Backspace / Enter / Ctrl+H — команды «Файлов»',
          'Shift+Alt+3 / Shift+Alt+4 — снимок рабочего стола / области',
        ].join('\n'),
      }),
    }],
  };
  Menu.setApplicationMenu(Menu.buildFromTemplate([view, popkaMenu, help]));
  if (IS_WINDOWS && Tray) {
    if (!tray) {
      tray = new Tray(windowIcon());
      tray.on('double-click', () => {
        if (win && !win.isDestroyed()) { win.show(); win.focus(); }
      });
    }
    updateTrayTooltip();
    tray.setContextMenu(Menu.buildFromTemplate([
      { label: 'Показать окно зеркала pipa', click: () => { if (win && !win.isDestroyed()) { win.show(); win.focus(); } } },
      { type: 'separator' },
      ...buildPopkaLinkItems(),
      { type: 'separator' },
      { label: 'Выход', click: () => app.quit() },
    ]));
  }
}

let mainWin = null;
if (app) {
  if (IS_WINDOWS && !app.requestSingleInstanceLock()) {
    app.quit();
  } else {
    if (IS_WINDOWS) {
      app.on('second-instance', () => {
        if (!mainWin || mainWin.isDestroyed()) return;
        if (mainWin.isMinimized()) mainWin.restore();
        mainWin.show();
        mainWin.focus();
      });
    }

    app.whenReady().then(() => {
      if (IS_WINDOWS) app.setAppUserModelId('com.popka.naomiphone.mirror');
      loadPrefs();
      winState.lastNonFsMode = prefs.windowMode === 'fullscreen' ? 'fit' : prefs.windowMode;
      awdl.start();
      const win = createWindow();
      mainWin = win;
      win.on('closed', () => { if (mainWin === win) mainWin = null; });
      setMenu(win);
      popkaLink.on('change', () => { if (mainWin && !mainWin.isDestroyed()) setMenu(mainWin); });
      popkaLink.on('telemetry', () => { updateTrayTooltip(); });
      popkaLink.on('pair-code', (code) => {
        if (mainWin && !mainWin.isDestroyed()) {
          dialog.showMessageBox(mainWin, {
            title: 'Сопряжение PopkaLink (Wi-Fi)',
            message: `Код сопряжения: ${code}`,
            detail: 'Сравните эти 6 цифр на экране планшета Xiaomi Pad 6 и нажмите «Подтвердить» на планшете.',
          });
        }
      });
      const shot = process.env.NAOMI_MIRROR_SHOT;
      if (shot) {
        const shotTimer = setInterval(() => {
          if (win.isDestroyed()) { clearInterval(shotTimer); return; }
          win.webContents.capturePage().then((img) => fs.writeFileSync(shot, img.toPNG())).catch(() => {});
        }, 2000);
      }
      const script = process.env.NAOMI_MIRROR_INPUT;
      let played = '';
      if (script) {
        const scriptTimer = setInterval(() => {
          if (win.isDestroyed()) { clearInterval(scriptTimer); return; }
          let text = '';
          try { text = fs.readFileSync(script, 'utf8'); } catch { return; }
          if (!text || text === played) return;
          played = text;
          let steps;
          try { steps = JSON.parse(text); } catch { return; }
          let at = 0;
          for (const step of steps) {
            at += step.wait || 0;
            const e = step.event;
            setTimeout(() => {
              if (win.isDestroyed()) return;
              if (e.type === 'windowSize') win.setContentSize(e.width, e.height);
              else if (e.type === 'fullscreen') win.setFullScreen(!!e.on);
              else win.webContents.sendInputEvent(e);
            }, at);
          }
        }, 200);
      }
    });
  }

  let quittingCleanly = false;
  app.on('window-all-closed', () => app.quit());
  app.on('will-quit', (event) => {
    awdl.stop();
    awdl.set(true, true);
    if ((popkaLink.proc || popkaLink._stoppingPromise) && !quittingCleanly) {
      event.preventDefault();
      quittingCleanly = true;
      popkaLink.stop().finally(() => {
        if (tray) { try { tray.destroy(); } catch {} tray = null; }
        app.exit(0);
      });
    } else if (tray) {
      try { tray.destroy(); } catch {}
      tray = null;
    }
  });
}

module.exports = { fitSize, PRESET_SHARPNESS, defaultPrefs, sanitizePrefs };
