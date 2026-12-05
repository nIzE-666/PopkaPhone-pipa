// Управление нативным Windows-хостом PopkaLink (host/popkalink-host.exe):
// Второй монитор Windows (Parsec VDD + DXGI + HW HEVC), общая мышь/клавиатура за край экрана,
// WASAPI-звук на 4 динамика pipa, Wi-Fi X25519 пейринг и прямой каст видео (PopkaTV).
const { spawn } = require('child_process');
const EventEmitter = require('events');
const fs = require('fs');
const path = require('path');

class PopkaLinkController extends EventEmitter {
  constructor() {
    super();
    this.proc = null;
    this._stoppingPromise = null;
    this.buf = '';
    this.sharedOnly = false;
    this._ready = false;
    this._pendingReadyCmds = [];
    this._pendingConnectCmds = [];
    this.state = {
      running: false,
      connected: false,
      route: 'disconnected',
      secondDisplay: false,
      virtualDisplay: false,
      audio: false,
      edge: 'none',
      sharedInputActive: false,
      encoder: '',
      codec: '',
      width: 2160,
      height: 1350,
      hz: 60,
      pairCode: '',
      brightness: null,
      telemetry: null,
    };
  }

  exePath() {
    if (process.resourcesPath) {
      const packaged = path.join(process.resourcesPath, 'host', 'popkalink-host.exe');
      if (fs.existsSync(packaged)) return packaged;
    }
    return path.resolve(__dirname, '..', 'host', 'popkalink-host.exe');
  }

  defaultWifiHost() {
    if (process.env.NAOMI_MIRROR_HOST) return process.env.NAOMI_MIRROR_HOST;
    const roots = [process.env.NAOMI_MIRROR_ROOT, path.resolve(__dirname, '..')].filter(Boolean);
    for (const root of roots) {
      try {
        const text = fs.readFileSync(path.join(root, 'private', 'device.json'), 'utf8').replace(/^\uFEFF/, '');
        const ip = JSON.parse(text).wifi_ip;
        if (typeof ip === 'string' && ip.trim()) return ip.trim();
      } catch {}
    }
    return '192.168.1.100';
  }

  available() {
    return process.platform === 'win32' && fs.existsSync(this.exePath());
  }

  start(opts = {}) {
    if (!this.available()) return false;
    if (this._stoppingPromise) {
      this._stoppingPromise.then(() => this.start(opts));
      return true;
    }
    if (this.proc) return false;
    const wifi = opts.wifiHost || this.defaultWifiHost();
    const args = ['--wifi', wifi];
    if (process.env.NAOMI_ADB) args.push('--adb', process.env.NAOMI_ADB);
    if (opts.width) args.push('--width', String(opts.width));
    if (opts.height) args.push('--height', String(opts.height));
    if (opts.fps) args.push('--fps', String(opts.fps));
    if (opts.audio) args.push('--audio');
    if (opts.edge && opts.edge !== 'none') args.push('--edge', opts.edge);
    if (opts.sharedOnly) args.push('--shared-only');

    this.sharedOnly = !!opts.sharedOnly;
    this._ready = false;
    this.state.running = true;
    this.state.secondDisplay = !opts.sharedOnly;
    this.state.audio = !!opts.audio;
    this.state.edge = opts.edge || 'none';
    this.buf = '';

    const proc = spawn(this.exePath(), args, { windowsHide: true, stdio: ['pipe', 'pipe', 'pipe'] });
    this.proc = proc;

    const cleanup = () => {
      if (this.proc === proc) {
        this.proc = null;
        this.sharedOnly = false;
        this._ready = false;
        this._pendingReadyCmds = [];
        this._pendingConnectCmds = [];
        this.state.running = false;
        this.state.connected = false;
        this.state.secondDisplay = false;
        this.state.sharedInputActive = false;
        this.state.route = 'disconnected';
        this.emit('change', this.state);
      }
    };

    proc.on('error', (err) => {
      console.error('[popkalink-host] spawn/proc error:', err.message);
      cleanup();
    });
    if (proc.stdin) proc.stdin.on('error', () => {});
    proc.stdout.setEncoding('utf8');
    proc.stdout.on('data', (chunk) => {
      this.buf += chunk;
      let nl;
      while ((nl = this.buf.indexOf('\n')) >= 0) {
        const line = this.buf.slice(0, nl).trim();
        this.buf = this.buf.slice(nl + 1);
        if (line) this._handleEvent(line);
      }
    });
    proc.stderr.setEncoding('utf8');
    proc.stderr.on('data', (d) => console.error('[popkalink-host]', d.trim()));
    proc.on('exit', cleanup);
    this.emit('change', this.state);
    return true;
  }

  stop() {
    if (this._stoppingPromise) return this._stoppingPromise;
    const p = this.proc;
    if (!p) return Promise.resolve();
    this.proc = null;
    this.sharedOnly = false;
    this._ready = false;
    this._pendingReadyCmds = [];
    this._pendingConnectCmds = [];
    this.state.running = false;
    this.state.connected = false;
    this.state.secondDisplay = false;
    this.state.sharedInputActive = false;
    this.state.route = 'disconnected';
    this.emit('change', this.state);

    const stopPromise = new Promise((resolve) => {
      let done = false;
      const finish = () => {
        if (done) return;
        done = true;
        clearTimeout(killTimer);
        resolve();
      };
      p.once('exit', finish);
      p.once('error', finish);
      const killTimer = setTimeout(() => {
        try { p.kill(); } catch {}
        finish();
      }, 1500);
      try {
        if (p.stdin && !p.stdin.destroyed) {
          p.stdin.write('quit\n');
          p.stdin.end();
        }
      } catch {}
    }).finally(() => {
      if (this._stoppingPromise === stopPromise) this._stoppingPromise = null;
    });
    this._stoppingPromise = stopPromise;
    return stopPromise;
  }

  sendCmd(cmd) {
    if (this.proc && this.proc.stdin && !this.proc.stdin.destroyed && this.proc.stdin.writable) {
      try { this.proc.stdin.write(cmd + '\n'); } catch {}
    }
  }

  toggleSecondDisplay() {
    if (!this.proc) {
      this.start({ audio: this.state.audio, edge: this.state.edge });
      return;
    }
    if (this.sharedOnly) {
      const opts = { audio: this.state.audio, edge: this.state.edge };
      this.stop().then(() => this.start(opts));
      return;
    }
    this.state.secondDisplay = !this.state.secondDisplay;
    this.sendCmd(this.state.secondDisplay ? 'mode:display' : 'mode:tablet');
    this.emit('change', this.state);
  }

  setAudio(on) {
    this.state.audio = !!on;
    if (!this.proc && this.state.audio) {
      this.start({ sharedOnly: true, audio: true, edge: this.state.edge });
      return;
    }
    if (this.proc) this.sendCmd(on ? 'audio:on' : 'audio:off');
    this.emit('change', this.state);
  }

  setEdge(edge) {
    this.state.edge = edge || 'none';
    if (!this.proc && this.state.edge !== 'none') {
      this.start({ sharedOnly: true, edge: this.state.edge, audio: this.state.audio });
      return;
    }
    if (this.proc) this.sendCmd('edge:' + this.state.edge);
    this.emit('change', this.state);
  }

  triggerPairing() {
    const wasRunning = !!this.proc;
    if (wasRunning && this._ready) {
      this.sendCmd('pair');
      return;
    }
    this._pendingReadyCmds.push('pair');
    if (!wasRunning) this.start({ sharedOnly: true, audio: this.state.audio, edge: this.state.edge });
  }

  setBrightness(pct) {
    const clamped = Math.max(1, Math.min(100, Math.round(pct)));
    this.state.brightness = clamped;
    if (this.proc) this.sendCmd('brightness:' + clamped);
    this.emit('change', this.state);
  }

  castFile(filePath) {
    if (!filePath) return;
    const wasRunning = !!this.proc;
    if (wasRunning && this.state.connected) {
      this.sendCmd('castfile:' + filePath);
      return;
    }
    this._pendingConnectCmds.push('castfile:' + filePath);
    if (!wasRunning) this.start({ sharedOnly: true, audio: this.state.audio, edge: this.state.edge });
  }

  castStop() {
    if (this.proc) this.sendCmd('caststop');
  }

  _flushReadyCmds() {
    while (this._pendingReadyCmds.length) this.sendCmd(this._pendingReadyCmds.shift());
  }

  _flushConnectCmds() {
    while (this._pendingConnectCmds.length) this.sendCmd(this._pendingConnectCmds.shift());
  }

  _handleEvent(line) {
    let ev;
    try { ev = JSON.parse(line); } catch { return; }
    if (ev.event === 'ready') {
      this._ready = true;
      this.state.virtualDisplay = !!ev.virtualDisplay;
      this.state.width = ev.width || this.state.width;
      this.state.height = ev.height || this.state.height;
      this.state.hz = ev.hz || this.state.hz;
      this._flushReadyCmds();
    } else if (ev.event === 'connected') {
      this._ready = true;
      this.state.connected = true;
      this.state.route = ev.route || 'USB';
      this._flushReadyCmds();
      this._flushConnectCmds();
    } else if (ev.event === 'disconnected') {
      this.state.connected = false;
      this.state.route = 'disconnected';
      this.state.sharedInputActive = false;
    } else if (ev.event === 'encoder') {
      this.state.encoder = ev.name || '';
      this.state.codec = ev.codec || '';
    } else if (ev.event === 'mode') {
      this.state.secondDisplay = !!ev.secondDisplay;
    } else if (ev.event === 'shared_input') {
      this.state.sharedInputActive = !!ev.active;
    } else if (ev.event === 'pair_code') {
      this.state.pairCode = ev.code || '';
      this.emit('pair-code', this.state.pairCode);
    } else if (ev.event === 'telemetry' && ev.data) {
      this.state.telemetry = ev.data;
      this.emit('telemetry', this.state);
      return;
    }
    this.emit('change', this.state);
  }
}

module.exports = { PopkaLinkController };
