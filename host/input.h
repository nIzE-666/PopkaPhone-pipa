// Ввод PopkaLink на Windows:
//   1) Tablet -> Windows: инъекция тача (тап, драг, ПКМ, 2-пальцевый скролл) и клавиш в координаты виртуального дисплея.
//   2) Windows -> Tablet: общая мышь/клавиатура при уходе за край монитора (Edge-Crossing) + глобальный хоткей Win+Alt+P
//      для мгновенного переключения pipa между PopkaPhone OS и 2-м монитором Windows + буфер обмена.
#pragma once

#include <windows.h>

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace popkalink {

class WinInputEngine {
public:
    enum class Edge { None = 0, Right = 1, Left = 2, Top = 3, Bottom = 4 };

    struct Callbacks {
        std::function<void()> onToggleModeHotkey;
        std::function<void(int kind, int buttons, float x, float y, int wx, int wy)> onSharedMouse;
        std::function<void(bool down, uint32_t qtKey, uint32_t mods, const std::string &text)> onSharedKey;
        std::function<void(bool active)> onSharedFocusChanged;
    };

    WinInputEngine();
    ~WinInputEngine();

    void setTargetMonitorRect(RECT rect);
    void setEdgeCrossing(Edge edge, bool enabled);
    void onDisconnected();
    void startHooks(Callbacks cb);
    void stopHooks();

    // Ввод с планшета -> виртуальный монитор Windows
    void injectTouch(uint8_t phase, float normX, float normY, float dx, float dy);
    void injectKeyFromQt(bool down, uint32_t qtKey, uint32_t qtMods, const std::string &utf8Text);

    static std::string getClipboardUtf8();
    static void setClipboardUtf8(const std::string &utf8);

private:
    struct HookEvent {
        enum Kind { ToggleMode, Focus, Mouse, Key } kind = Focus;
        bool flag = false;
        int mouseKind = 0;
        int buttons = 0;
        float x = 0.0f;
        float y = 0.0f;
        int wx = 0;
        int wy = 0;
        uint32_t qtKey = 0;
        uint32_t mods = 0;
        std::string text;
    };

    void hookThreadLoop();
    void dispatchThreadLoop();
    void enqueueEvent(HookEvent ev);
    void requestReleaseCapture();
    void releaseCapturedState();
    void resetTrackedMods();
    void updateTrackedMod(DWORD vk, bool down);
    static LRESULT CALLBACK mouseHookProc(int code, WPARAM wParam, LPARAM lParam);
    static LRESULT CALLBACK keyHookProc(int code, WPARAM wParam, LPARAM lParam);
    static uint32_t vkToQtKey(DWORD vk);

    std::mutex m_rectMutex;
    RECT m_targetRect{0, 0, 1920, 1080};
    std::mutex m_touchMutex;
    bool m_touchDown = false;

    std::atomic<bool> m_running{false};
    std::atomic<int> m_edge{0};
    std::atomic<bool> m_sharedEnabled{false};
    std::atomic<bool> m_sharedCaptured{false};
    float m_tabletX = 0.5f;
    float m_tabletY = 0.5f;
    int m_tabletButtons = 0;
    POINT m_anchorPt{960, 540};
    bool m_modLShift = false;
    bool m_modRShift = false;
    bool m_modLCtrl = false;
    bool m_modRCtrl = false;
    bool m_modLAlt = false;
    bool m_modRAlt = false;
    bool m_modLWin = false;
    bool m_modRWin = false;

    Callbacks m_cb;
    std::thread m_hookThread;
    std::thread m_dispatchThread;
    std::atomic<DWORD> m_hookThreadId{0};
    HANDLE m_hookReadyEvent = nullptr;

    std::mutex m_evMutex;
    std::condition_variable m_evCv;
    std::deque<HookEvent> m_evQueue;

    static WinInputEngine *s_instance;
};

} // namespace popkalink
