#include "input.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace popkalink {

WinInputEngine *WinInputEngine::s_instance = nullptr;

namespace {

void mapRectToAbsInput(const RECT &r, float nx, float ny, LONG &absX, LONG &absY) {
    int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
    int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
    int vw = std::max(2, GetSystemMetrics(SM_CXVIRTUALSCREEN));
    int vh = std::max(2, GetSystemMetrics(SM_CYVIRTUALSCREEN));

    const double spanW = double(std::max<LONG>(1, r.right - r.left - 1));
    const double spanH = double(std::max<LONG>(1, r.bottom - r.top - 1));
    double px = double(r.left) + std::clamp(double(nx), 0.0, 1.0) * spanW;
    double py = double(r.top)  + std::clamp(double(ny), 0.0, 1.0) * spanH;

    absX = LONG(std::lround(((px - vx) / double(vw - 1)) * 65535.0));
    absY = LONG(std::lround(((py - vy) / double(vh - 1)) * 65535.0));
}

WORD qtKeyToVk(uint32_t qk) {
    if (qk >= 0x41 && qk <= 0x5A) return WORD(qk);          // A..Z
    if (qk >= 0x30 && qk <= 0x39) return WORD(qk);          // 0..9
    if (qk == 0x20) return VK_SPACE;
    switch (qk) {
    case 0x01000000: return VK_ESCAPE;
    case 0x01000001: return VK_TAB;
    case 0x01000003: return VK_BACK;
    case 0x01000004: case 0x01000005: return VK_RETURN;
    case 0x01000006: return VK_INSERT;
    case 0x01000007: return VK_DELETE;
    case 0x01000009: return VK_SNAPSHOT;
    case 0x01000010: return VK_HOME;
    case 0x01000011: return VK_END;
    case 0x01000012: return VK_LEFT;
    case 0x01000013: return VK_UP;
    case 0x01000014: return VK_RIGHT;
    case 0x01000015: return VK_DOWN;
    case 0x01000016: return VK_PRIOR;
    case 0x01000017: return VK_NEXT;
    case 0x01000020: return VK_SHIFT;
    case 0x01000021: return VK_CONTROL;
    case 0x01000022: return VK_LWIN;
    case 0x01000023: return VK_MENU;
    case 0x01000024: return VK_CAPITAL;
    case 0x01000025: return VK_NUMLOCK;
    case 0x01000026: return VK_SCROLL;
    case ';': case ':': return VK_OEM_1;
    case '=': case '+': return VK_OEM_PLUS;
    case ',': case '<': return VK_OEM_COMMA;
    case '-': case '_': return VK_OEM_MINUS;
    case '.': case '>': return VK_OEM_PERIOD;
    case '/': case '?': return VK_OEM_2;
    case '`': case '~': return VK_OEM_3;
    case '[': case '{': return VK_OEM_4;
    case '\\': case '|': return VK_OEM_5;
    case ']': case '}': return VK_OEM_6;
    case '\'': case '"': return VK_OEM_7;
    default:
        if (qk >= 0x01000030 && qk <= 0x0100003B)
            return WORD(VK_F1 + (qk - 0x01000030));
        return 0;
    }
}

bool isExtendedVk(WORD vk) {
    switch (vk) {
    case VK_INSERT: case VK_DELETE: case VK_HOME: case VK_END:
    case VK_PRIOR: case VK_NEXT: case VK_LEFT: case VK_UP:
    case VK_RIGHT: case VK_DOWN: case VK_LWIN: case VK_RWIN:
    case VK_DIVIDE:
        return true;
    default:
        return false;
    }
}

} // namespace

uint32_t WinInputEngine::vkToQtKey(DWORD vk) {
    if (vk >= 'A' && vk <= 'Z') return vk;
    if (vk >= '0' && vk <= '9') return vk;
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return '0' + (vk - VK_NUMPAD0);
    if (vk == VK_SPACE) return 0x20;
    switch (vk) {
    case VK_ESCAPE: return 0x01000000;
    case VK_TAB:    return 0x01000001;
    case VK_BACK:   return 0x01000003;
    case VK_RETURN: return 0x01000004;
    case VK_INSERT: return 0x01000006;
    case VK_DELETE: return 0x01000007;
    case VK_SNAPSHOT: return 0x01000009;
    case VK_HOME:   return 0x01000010;
    case VK_END:    return 0x01000011;
    case VK_LEFT:   return 0x01000012;
    case VK_UP:     return 0x01000013;
    case VK_RIGHT:  return 0x01000014;
    case VK_DOWN:   return 0x01000015;
    case VK_PRIOR:  return 0x01000016;
    case VK_NEXT:   return 0x01000017;
    case VK_SHIFT: case VK_LSHIFT: case VK_RSHIFT: return 0x01000020;
    case VK_CONTROL: case VK_LCONTROL: case VK_RCONTROL: return 0x01000021;
    case VK_LWIN: case VK_RWIN: return 0x01000022;
    case VK_MENU: case VK_LMENU: case VK_RMENU: return 0x01000023;
    case VK_CAPITAL: return 0x01000024;
    case VK_NUMLOCK: return 0x01000025;
    case VK_SCROLL:  return 0x01000026;
    case VK_OEM_1:      return ';';
    case VK_OEM_PLUS:   return '=';
    case VK_OEM_COMMA:  return ',';
    case VK_OEM_MINUS:  return '-';
    case VK_OEM_PERIOD: return '.';
    case VK_OEM_2:      return '/';
    case VK_OEM_3:      return '`';
    case VK_OEM_4:      return '[';
    case VK_OEM_5:      return '\\';
    case VK_OEM_6:      return ']';
    case VK_OEM_7:      return '\'';
    case VK_MULTIPLY:   return '*';
    case VK_ADD:        return '+';
    case VK_SUBTRACT:   return '-';
    case VK_DECIMAL:    return '.';
    case VK_DIVIDE:     return '/';
    default:
        if (vk >= VK_F1 && vk <= VK_F12)
            return 0x01000030 + (vk - VK_F1);
        return 0;
    }
}

WinInputEngine::WinInputEngine() = default;

WinInputEngine::~WinInputEngine() {
    stopHooks();
}

void WinInputEngine::setTargetMonitorRect(RECT rect) {
    std::lock_guard<std::mutex> g(m_rectMutex);
    m_targetRect = rect;
}

void WinInputEngine::enqueueEvent(HookEvent ev) {
    {
        std::lock_guard<std::mutex> g(m_evMutex);
        if (m_evQueue.size() > 256)
            m_evQueue.pop_front();
        m_evQueue.push_back(std::move(ev));
    }
    m_evCv.notify_one();
}

static constexpr UINT kMsgReleaseCapture = WM_APP + 1;

void WinInputEngine::resetTrackedMods() {
    m_modLShift = m_modRShift = false;
    m_modLCtrl = m_modRCtrl = false;
    m_modLAlt = m_modRAlt = false;
    m_modLWin = m_modRWin = false;
}

void WinInputEngine::updateTrackedMod(DWORD vk, bool down) {
    switch (vk) {
    case VK_LSHIFT:   m_modLShift = down; break;
    case VK_RSHIFT:   m_modRShift = down; break;
    case VK_SHIFT:    m_modLShift = down; break;
    case VK_LCONTROL: m_modLCtrl = down; break;
    case VK_RCONTROL: m_modRCtrl = down; break;
    case VK_CONTROL:  m_modLCtrl = down; break;
    case VK_LMENU:    m_modLAlt = down; break;
    case VK_RMENU:    m_modRAlt = down; break;
    case VK_MENU:     m_modLAlt = down; break;
    case VK_LWIN:     m_modLWin = down; break;
    case VK_RWIN:     m_modRWin = down; break;
    default: break;
    }
}

void WinInputEngine::requestReleaseCapture() {
    DWORD tid = m_hookThreadId.load(std::memory_order_acquire);
    if (tid != 0 && tid != GetCurrentThreadId()) {
        if (!PostThreadMessageW(tid, kMsgReleaseCapture, 0, 0))
            m_sharedCaptured.store(false, std::memory_order_release);
    } else if (m_sharedCaptured.load(std::memory_order_acquire)) {
        releaseCapturedState();
    }
}

void WinInputEngine::releaseCapturedState() {
    m_sharedCaptured.store(false, std::memory_order_release);
    resetTrackedMods();
    if (m_tabletButtons != 0) {
        m_tabletButtons = 0;
        HookEvent m;
        m.kind = HookEvent::Mouse;
        m.mouseKind = 2;
        m.buttons = 0;
        m.x = m_tabletX;
        m.y = m_tabletY;
        enqueueEvent(std::move(m));
    }
    // Отпускаем зажатые модификаторы (например Ctrl от Ctrl+Esc), чтобы не залипли на планшете.
    for (uint32_t k : {0x01000020u /*Shift*/, 0x01000021u /*Ctrl*/, 0x01000023u /*Alt*/}) {
        HookEvent ke;
        ke.kind = HookEvent::Key;
        ke.flag = false;
        ke.qtKey = k;
        enqueueEvent(std::move(ke));
    }
    HookEvent f;
    f.kind = HookEvent::Focus;
    f.flag = false;
    enqueueEvent(std::move(f));
}

void WinInputEngine::setEdgeCrossing(Edge edge, bool enabled) {
    m_edge.store(int(edge), std::memory_order_relaxed);
    m_sharedEnabled.store(enabled, std::memory_order_relaxed);
    if (!enabled && m_sharedCaptured.load(std::memory_order_acquire))
        requestReleaseCapture();
}

void WinInputEngine::onDisconnected() {
    if (m_sharedCaptured.load(std::memory_order_acquire))
        requestReleaseCapture();
    bool needUp = false;
    {
        std::lock_guard<std::mutex> g(m_touchMutex);
        if (m_touchDown) {
            m_touchDown = false;
            needUp = true;
        }
    }
    if (needUp) {
        INPUT inp{};
        inp.type = INPUT_MOUSE;
        inp.mi.dwFlags = MOUSEEVENTF_LEFTUP;
        SendInput(1, &inp, sizeof(inp));
    }
}

void WinInputEngine::startHooks(Callbacks cb) {
    stopHooks();
    m_cb = std::move(cb);
    s_instance = this;
    m_hookReadyEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    m_running.store(true);
    m_dispatchThread = std::thread([this] { dispatchThreadLoop(); });
    m_hookThread = std::thread([this] { hookThreadLoop(); });
    if (m_hookReadyEvent)
        WaitForSingleObject(m_hookReadyEvent, 1000);
}

void WinInputEngine::stopHooks() {
    if (!m_running.exchange(false))
        return;
    for (int i = 0; i < 20; ++i) {
        DWORD tid = m_hookThreadId.load(std::memory_order_acquire);
        if (tid != 0 && PostThreadMessageW(tid, WM_QUIT, 0, 0))
            break;
        Sleep(10);
    }
    if (m_hookThread.joinable())
        m_hookThread.join();
    m_evCv.notify_all();
    if (m_dispatchThread.joinable())
        m_dispatchThread.join();
    if (m_hookReadyEvent) {
        CloseHandle(m_hookReadyEvent);
        m_hookReadyEvent = nullptr;
    }
    m_hookThreadId.store(0, std::memory_order_release);
    {
        std::lock_guard<std::mutex> g(m_evMutex);
        m_evQueue.clear();
    }
    if (s_instance == this)
        s_instance = nullptr;
}

void WinInputEngine::dispatchThreadLoop() {
    while (true) {
        HookEvent ev;
        {
            std::unique_lock<std::mutex> lk(m_evMutex);
            m_evCv.wait(lk, [this] { return !m_running.load() || !m_evQueue.empty(); });
            if (!m_running.load() && m_evQueue.empty())
                break;
            if (m_evQueue.empty())
                continue;
            ev = std::move(m_evQueue.front());
            m_evQueue.pop_front();
        }
        switch (ev.kind) {
        case HookEvent::ToggleMode:
            if (m_cb.onToggleModeHotkey) m_cb.onToggleModeHotkey();
            break;
        case HookEvent::Focus:
            if (m_cb.onSharedFocusChanged) m_cb.onSharedFocusChanged(ev.flag);
            break;
        case HookEvent::Mouse:
            if (m_cb.onSharedMouse) m_cb.onSharedMouse(ev.mouseKind, ev.buttons, ev.x, ev.y, ev.wx, ev.wy);
            break;
        case HookEvent::Key:
            if (m_cb.onSharedKey) m_cb.onSharedKey(ev.flag, ev.qtKey, ev.mods, ev.text);
            break;
        }
    }
}

void WinInputEngine::hookThreadLoop() {
    MSG peek{};
    PeekMessageW(&peek, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    m_hookThreadId.store(GetCurrentThreadId(), std::memory_order_release);
    if (m_hookReadyEvent)
        SetEvent(m_hookReadyEvent);

    // Глобальный хоткей Win+Alt+P — мгновенное переключение PopkaPhone OS <-> 2-й монитор Windows
    RegisterHotKey(nullptr, 1, MOD_WIN | MOD_ALT | MOD_NOREPEAT, 'P');
    HHOOK mHook = SetWindowsHookExW(WH_MOUSE_LL, mouseHookProc, GetModuleHandleW(nullptr), 0);
    HHOOK kHook = SetWindowsHookExW(WH_KEYBOARD_LL, keyHookProc, GetModuleHandleW(nullptr), 0);

    MSG msg;
    while (m_running.load(std::memory_order_relaxed) && GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == kMsgReleaseCapture) {
            if (m_sharedCaptured.load(std::memory_order_acquire))
                releaseCapturedState();
            continue;
        }
        if (msg.message == WM_HOTKEY && msg.wParam == 1) {
            if (m_sharedCaptured.load(std::memory_order_acquire))
                releaseCapturedState();
            HookEvent ev;
            ev.kind = HookEvent::ToggleMode;
            enqueueEvent(std::move(ev));
        }
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    if (mHook) UnhookWindowsHookEx(mHook);
    if (kHook) UnhookWindowsHookEx(kHook);
    UnregisterHotKey(nullptr, 1);
}

LRESULT CALLBACK WinInputEngine::mouseHookProc(int code, WPARAM wParam, LPARAM lParam) {
    WinInputEngine *self = s_instance;
    if (code >= 0 && self && self->m_sharedEnabled.load(std::memory_order_relaxed)) {
        const auto *ms = reinterpret_cast<const MSLLHOOKSTRUCT *>(lParam);
        if ((ms->flags & LLMHF_INJECTED) == 0) {
            const Edge edge = Edge(self->m_edge.load(std::memory_order_relaxed));
            const int vx = GetSystemMetrics(SM_XVIRTUALSCREEN);
            const int vy = GetSystemMetrics(SM_YVIRTUALSCREEN);
            const int vw = std::max(1, GetSystemMetrics(SM_CXVIRTUALSCREEN));
            const int vh = std::max(1, GetSystemMetrics(SM_CYVIRTUALSCREEN));

            if (!self->m_sharedCaptured.load(std::memory_order_relaxed)) {
                bool crossed = false;
                if (edge == Edge::Right && ms->pt.x >= vx + vw - 2) crossed = true;
                else if (edge == Edge::Left && ms->pt.x <= vx + 1) crossed = true;
                else if (edge == Edge::Top && ms->pt.y <= vy + 1) crossed = true;
                else if (edge == Edge::Bottom && ms->pt.y >= vy + vh - 2) crossed = true;

                if (crossed && wParam == WM_MOUSEMOVE) {
                    self->m_tabletButtons = 0;
                    // Снимаем начальное состояние модификаторов ДО включения поглощения в keyHookProc.
                    self->m_modLShift = (GetAsyncKeyState(VK_LSHIFT) & 0x8000) != 0;
                    self->m_modRShift = (GetAsyncKeyState(VK_RSHIFT) & 0x8000) != 0;
                    self->m_modLCtrl  = (GetAsyncKeyState(VK_LCONTROL) & 0x8000) != 0;
                    self->m_modRCtrl  = (GetAsyncKeyState(VK_RCONTROL) & 0x8000) != 0;
                    self->m_modLAlt   = (GetAsyncKeyState(VK_LMENU) & 0x8000) != 0;
                    self->m_modRAlt   = (GetAsyncKeyState(VK_RMENU) & 0x8000) != 0;
                    self->m_modLWin   = (GetAsyncKeyState(VK_LWIN) & 0x8000) != 0;
                    self->m_modRWin   = (GetAsyncKeyState(VK_RWIN) & 0x8000) != 0;
                    self->m_sharedCaptured.store(true, std::memory_order_release);
                    self->m_anchorPt = {vx + vw / 2, vy + vh / 2};
                    self->m_tabletX = (edge == Edge::Right) ? 0.02f : (edge == Edge::Left ? 0.98f : float(ms->pt.x - vx) / vw);
                    self->m_tabletY = std::clamp(float(ms->pt.y - vy) / vh, 0.02f, 0.98f);
                    if (!SetCursorPos(self->m_anchorPt.x, self->m_anchorPt.y)) {
                        // Elevated UIPI foreground window blocked SetCursorPos: anchor to actual cursor point.
                        POINT actual{};
                        if (GetCursorPos(&actual))
                            self->m_anchorPt = actual;
                    }
                    HookEvent f; f.kind = HookEvent::Focus; f.flag = true;
                    self->enqueueEvent(std::move(f));
                    HookEvent m; m.kind = HookEvent::Mouse; m.mouseKind = 0; m.buttons = 0; m.x = self->m_tabletX; m.y = self->m_tabletY;
                    self->enqueueEvent(std::move(m));
                    return 1;
                }
            } else {
                // В режиме общей мыши на PopkaPhone OS: перехватываем дельту и ставим в асинхронную очередь (без блокировки LL-хука!)
                if (wParam == WM_MOUSEMOVE) {
                    const LONG rawDx = ms->pt.x - self->m_anchorPt.x;
                    const LONG rawDy = ms->pt.y - self->m_anchorPt.y;
                    // Guard against UIPI / display-change cursor jump outliers.
                    if (std::abs(rawDx) > vw / 4 || std::abs(rawDy) > vh / 4) {
                        self->m_anchorPt = ms->pt;
                        return 1;
                    }
                    float dx = float(rawDx) / 1440.0f;
                    float dy = float(rawDy) / 900.0f;
                    float nx = self->m_tabletX + dx;
                    float ny = self->m_tabletY + dy;

                    bool returnToWin = (edge == Edge::Right && nx < -0.01f)
                                    || (edge == Edge::Left && nx > 1.01f)
                                    || (edge == Edge::Top && ny > 1.01f)
                                    || (edge == Edge::Bottom && ny < -0.01f);
                    if (returnToWin) {
                        int rx = (edge == Edge::Right) ? (vx + vw - 12) : (edge == Edge::Left ? vx + 12 : vx + vw / 2);
                        int ry = vy + int(std::clamp(self->m_tabletY, 0.02f, 0.98f) * vh);
                        SetCursorPos(rx, ry);
                        self->releaseCapturedState();
                        return 1;
                    }
                    self->m_tabletX = std::clamp(nx, 0.0f, 1.0f);
                    self->m_tabletY = std::clamp(ny, 0.0f, 1.0f);
                    HookEvent m; m.kind = HookEvent::Mouse; m.mouseKind = 0; m.buttons = self->m_tabletButtons;
                    m.x = self->m_tabletX; m.y = self->m_tabletY;
                    self->enqueueEvent(std::move(m));
                    return 1;
                }
                int btnDelta = 0;
                if (wParam == WM_LBUTTONDOWN) { self->m_tabletButtons |= 1; btnDelta = 1; }
                else if (wParam == WM_LBUTTONUP) { self->m_tabletButtons &= ~1; btnDelta = 1; }
                else if (wParam == WM_RBUTTONDOWN) { self->m_tabletButtons |= 2; btnDelta = 1; }
                else if (wParam == WM_RBUTTONUP) { self->m_tabletButtons &= ~2; btnDelta = 1; }
                else if (wParam == WM_MBUTTONDOWN) { self->m_tabletButtons |= 4; btnDelta = 1; }
                else if (wParam == WM_MBUTTONUP) { self->m_tabletButtons &= ~4; btnDelta = 1; }
                else if (wParam == WM_MOUSEWHEEL || wParam == WM_MOUSEHWHEEL) {
                    int delta = GET_WHEEL_DELTA_WPARAM(ms->mouseData);
                    HookEvent m; m.kind = HookEvent::Mouse; m.mouseKind = 3; m.buttons = self->m_tabletButtons;
                    m.x = self->m_tabletX; m.y = self->m_tabletY;
                    m.wx = (wParam == WM_MOUSEHWHEEL) ? delta : 0;
                    m.wy = (wParam == WM_MOUSEWHEEL) ? delta : 0;
                    self->enqueueEvent(std::move(m));
                    return 1;
                }
                if (btnDelta) {
                    HookEvent m; m.kind = HookEvent::Mouse; m.mouseKind = 2; m.buttons = self->m_tabletButtons;
                    m.x = self->m_tabletX; m.y = self->m_tabletY;
                    self->enqueueEvent(std::move(m));
                    return 1;
                }
            }
        }
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

LRESULT CALLBACK WinInputEngine::keyHookProc(int code, WPARAM wParam, LPARAM lParam) {
    WinInputEngine *self = s_instance;
    if (code >= 0 && self && self->m_sharedCaptured.load(std::memory_order_relaxed)) {
        const auto *ks = reinterpret_cast<const KBDLLHOOKSTRUCT *>(lParam);
        if ((ks->flags & LLKHF_INJECTED) != 0)
            return CallNextHookEx(nullptr, code, wParam, lParam);

        const bool down = (wParam == WM_KEYDOWN || wParam == WM_SYSKEYDOWN);
        // Поглощение клавиш (return 1) не даёт Windows обновлять GetAsyncKeyState — ведём свой трекер модификаторов!
        self->updateTrackedMod(ks->vkCode, down);
        const bool winDown   = self->m_modLWin || self->m_modRWin;
        const bool altDown   = self->m_modLAlt || self->m_modRAlt;
        const bool ctrlDown  = self->m_modLCtrl || self->m_modRCtrl;
        const bool shiftDown = self->m_modLShift || self->m_modRShift;

        // Прямая обработка Win+Alt+P внутри LL-хука (иначе хук проглатывал клавиши до RegisterHotKey!)
        if (down && ks->vkCode == 'P' && winDown && altDown) {
            self->releaseCapturedState();
            HookEvent ev;
            ev.kind = HookEvent::ToggleMode;
            self->enqueueEvent(std::move(ev));
            return 1;
        }
        // Аварийный выход из захвата по Ctrl+Escape
        if (down && ks->vkCode == VK_ESCAPE && ctrlDown) {
            self->releaseCapturedState();
            return 1;
        }

        uint32_t mods = 0;
        if (shiftDown) mods |= 0x02000000;   // Qt::ShiftModifier
        if (ctrlDown)  mods |= 0x04000000;   // Qt::ControlModifier
        if (altDown)   mods |= 0x08000000;   // Qt::AltModifier

        std::string utf8;
        if (down) {
            BYTE kbState[256] = {};
            if (shiftDown) {
                kbState[VK_SHIFT] = 0x80;
                if (self->m_modLShift) kbState[VK_LSHIFT] = 0x80;
                if (self->m_modRShift) kbState[VK_RSHIFT] = 0x80;
            }
            if (ctrlDown) {
                kbState[VK_CONTROL] = 0x80;
                if (self->m_modLCtrl) kbState[VK_LCONTROL] = 0x80;
                if (self->m_modRCtrl) kbState[VK_RCONTROL] = 0x80;
            }
            if (altDown) {
                kbState[VK_MENU] = 0x80;
                if (self->m_modLAlt) kbState[VK_LMENU] = 0x80;
                if (self->m_modRAlt) kbState[VK_RMENU] = 0x80;
            }
            if (GetKeyState(VK_CAPITAL) & 1) kbState[VK_CAPITAL] = 0x01;
            WCHAR wbuf[8] = {};
            int n = ToUnicode(ks->vkCode, ks->scanCode, kbState, wbuf, 8, 4 /* preserve dead keys */);
            if (n > 0) {
                char u8[32] = {};
                int u8len = WideCharToMultiByte(CP_UTF8, 0, wbuf, n, u8, sizeof(u8), nullptr, nullptr);
                if (u8len > 0) utf8.assign(u8, size_t(u8len));
            }
        }
        HookEvent ke;
        ke.kind = HookEvent::Key;
        ke.flag = down;
        ke.qtKey = vkToQtKey(ks->vkCode);
        ke.mods = mods;
        ke.text = std::move(utf8);
        self->enqueueEvent(std::move(ke));
        return 1;
    }
    return CallNextHookEx(nullptr, code, wParam, lParam);
}

void WinInputEngine::injectTouch(uint8_t phase, float normX, float normY, float dx, float dy) {
    std::lock_guard<std::mutex> touchLock(m_touchMutex);
    RECT r;
    {
        std::lock_guard<std::mutex> g(m_rectMutex);
        r = m_targetRect;
    }
    LONG absX = 0, absY = 0;
    mapRectToAbsInput(r, normX, normY, absX, absY);

    INPUT inp{};
    inp.type = INPUT_MOUSE;
    inp.mi.dx = absX;
    inp.mi.dy = absY;

    switch (phase) {
    case 0: // down -> move + LMB down
        inp.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE | MOUSEEVENTF_LEFTDOWN;
        m_touchDown = true;
        SendInput(1, &inp, sizeof(inp));
        break;
    case 1: // move
        inp.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE;
        SendInput(1, &inp, sizeof(inp));
        break;
    case 2: // up -> move + LMB up
    case 3: // cancel
        inp.mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE
                       | (m_touchDown ? MOUSEEVENTF_LEFTUP : 0);
        m_touchDown = false;
        SendInput(1, &inp, sizeof(inp));
        break;
    case 4: { // 2-finger scroll
        INPUT seq[3]{};
        int n = 0;
        seq[n].type = INPUT_MOUSE;
        seq[n].mi.dx = absX; seq[n].mi.dy = absY;
        seq[n].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE;
        ++n;
        int wy = int(std::lround(dy * 900.0f));
        if (wy != 0) {
            seq[n].type = INPUT_MOUSE;
            seq[n].mi.dwFlags = MOUSEEVENTF_WHEEL;
            seq[n].mi.mouseData = DWORD(wy);
            ++n;
        }
        int wx = int(std::lround(-dx * 900.0f));
        if (wx != 0) {
            seq[n].type = INPUT_MOUSE;
            seq[n].mi.dwFlags = MOUSEEVENTF_HWHEEL;
            seq[n].mi.mouseData = DWORD(wx);
            ++n;
        }
        SendInput(UINT(n), seq, sizeof(INPUT));
        break;
    }
    case 5: { // long-press -> RMB click (отпускаем ЛКМ, если держалась)
        INPUT seq[3]{};
        int n = 0;
        if (m_touchDown) {
            seq[n].type = INPUT_MOUSE;
            seq[n].mi.dwFlags = MOUSEEVENTF_LEFTUP;
            ++n;
            m_touchDown = false;
        }
        seq[n].type = INPUT_MOUSE;
        seq[n].mi.dx = absX; seq[n].mi.dy = absY;
        seq[n].mi.dwFlags = MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MOVE | MOUSEEVENTF_RIGHTDOWN;
        ++n;
        seq[n].type = INPUT_MOUSE;
        seq[n].mi.dwFlags = MOUSEEVENTF_RIGHTUP;
        ++n;
        SendInput(UINT(n), seq, sizeof(INPUT));
        break;
    }
    default:
        break;
    }
}

void WinInputEngine::injectKeyFromQt(bool down, uint32_t qtKey, uint32_t qtMods, const std::string &utf8Text) {
    const bool hasCtrl = (qtMods & 0x04000000u) != 0;
    const bool hasAlt  = (qtMods & 0x08000000u) != 0;
    const bool hasShift = (qtMods & 0x02000000u) != 0;
    WORD vk = qtKeyToVk(qtKey);
    const bool isControlSpecial = (vk == VK_RETURN || vk == VK_BACK || vk == VK_TAB || vk == VK_ESCAPE || vk == VK_DELETE);
    const bool isUnicodePrintable = !hasCtrl && !hasAlt && !utf8Text.empty() && !isControlSpecial
                                 && !(utf8Text.size() == 1 && uint8_t(utf8Text[0]) < 0x20);
    // Для печатных символов без Ctrl/Alt (кириллица, заглавные, знаки) используем KEYEVENTF_UNICODE.
    // При отпускании (down == false) не шлём лишний VK KEYUP, т.к. UNICODE уже послал DOWN+UP.
    if (isUnicodePrintable) {
        if (!down)
            return;
        int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8Text.data(), int(utf8Text.size()), nullptr, 0);
        if (wlen > 0) {
            std::wstring ws(size_t(wlen), L'\0');
            MultiByteToWideChar(CP_UTF8, 0, utf8Text.data(), int(utf8Text.size()), ws.data(), wlen);
            std::vector<INPUT> seq;
            seq.reserve(size_t(wlen) * 2);
            for (wchar_t ch : ws) {
                INPUT d{}; d.type = INPUT_KEYBOARD; d.ki.wScan = WORD(ch); d.ki.dwFlags = KEYEVENTF_UNICODE;
                INPUT u = d; u.ki.dwFlags = KEYEVENTF_UNICODE | KEYEVENTF_KEYUP;
                seq.push_back(d); seq.push_back(u);
            }
            SendInput(UINT(seq.size()), seq.data(), sizeof(INPUT));
            return;
        }
    }
    if (vk != 0) {
        std::vector<INPUT> seq;
        auto pushKey = [&](WORD k, bool isDown) {
            INPUT inp{};
            inp.type = INPUT_KEYBOARD;
            inp.ki.wVk = k;
            inp.ki.wScan = WORD(MapVirtualKeyW(k, MAPVK_VK_TO_VSC));
            inp.ki.dwFlags = (isDown ? 0 : KEYEVENTF_KEYUP) | (isExtendedVk(k) ? KEYEVENTF_EXTENDEDKEY : 0);
            seq.push_back(inp);
        };
        const bool isModKey = (vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || vk == VK_LWIN);
        if (down && !isModKey) {
            // Синтезируем модификатор только если он ещё не зажат (чтобы не ломать Alt+Tab и Ctrl+C/V!).
            const bool synthCtrl  = hasCtrl  && (GetAsyncKeyState(VK_CONTROL) & 0x8000) == 0;
            const bool synthAlt   = hasAlt   && (GetAsyncKeyState(VK_MENU)    & 0x8000) == 0;
            const bool synthShift = hasShift && (GetAsyncKeyState(VK_SHIFT)   & 0x8000) == 0;
            if (synthCtrl)  pushKey(VK_CONTROL, true);
            if (synthAlt)   pushKey(VK_MENU, true);
            if (synthShift) pushKey(VK_SHIFT, true);
            pushKey(vk, true);
            if (synthShift) pushKey(VK_SHIFT, false);
            if (synthAlt)   pushKey(VK_MENU, false);
            if (synthCtrl)  pushKey(VK_CONTROL, false);
        } else {
            pushKey(vk, down);
        }
        SendInput(UINT(seq.size()), seq.data(), sizeof(INPUT));
        return;
    }
}

std::string WinInputEngine::getClipboardUtf8() {
    std::string out;
    if (!OpenClipboard(nullptr)) return out;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    if (h) {
        const wchar_t *ws = static_cast<const wchar_t *>(GlobalLock(h));
        if (ws) {
            int n = WideCharToMultiByte(CP_UTF8, 0, ws, -1, nullptr, 0, nullptr, nullptr);
            if (n > 1) {
                out.resize(size_t(n - 1));
                WideCharToMultiByte(CP_UTF8, 0, ws, -1, out.data(), n, nullptr, nullptr);
            }
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return out;
}

void WinInputEngine::setClipboardUtf8(const std::string &utf8) {
    int wlen = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), nullptr, 0);
    if (wlen < 0) return;
    if (!OpenClipboard(nullptr)) return;
    EmptyClipboard();
    HGLOBAL hg = GlobalAlloc(GMEM_MOVEABLE, size_t(wlen + 1) * sizeof(wchar_t));
    if (hg) {
        auto *dst = static_cast<wchar_t *>(GlobalLock(hg));
        if (dst) {
            MultiByteToWideChar(CP_UTF8, 0, utf8.data(), int(utf8.size()), dst, wlen);
            dst[wlen] = L'\0';
            GlobalUnlock(hg);
            SetClipboardData(CF_UNICODETEXT, hg);
        } else {
            GlobalFree(hg);
        }
    }
    CloseClipboard();
}

} // namespace popkalink
