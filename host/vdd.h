// Управление установленным драйвером Parsec Virtual Display Adapter (ROOT\DISPLAY\0000):
// программное подключение/отключение виртуального 2-го монитора Windows, смена разрешения/Гц/поворота,
// фоновый keep-alive (100 мс) и автоматическое чистое отключение при выходе.
#pragma once

#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <windows.h>

namespace popkalink {

struct MonitorInfo {
    std::wstring deviceName;
    RECT rect{};
    int width = 0;
    int height = 0;
    int hz = 60;
    bool isVirtual = false;
};

class VirtualDisplay {
public:
    VirtualDisplay() = default;
    ~VirtualDisplay();

    bool attach(int reqWidth, int reqHeight, int reqHz);
    void detach();
    bool setMode(int width, int height, int hz, int rotationDeg = 0);

    bool isVirtualActive() const { return m_handle != INVALID_HANDLE_VALUE && m_displayIdx >= 0; }
    MonitorInfo targetMonitor() const { return m_monitor; }
    static bool findVirtualOrSecondaryMonitor(MonitorInfo &out);
    static MonitorInfo primaryMonitor();

private:
    bool openDriver();
    void updateLoop();
    bool ioctl(uint32_t code, const void *inBuf, uint32_t inLen, void *outBuf, uint32_t outLen);

    HANDLE m_handle = INVALID_HANDLE_VALUE;
    int m_displayIdx = -1;
    std::atomic<bool> m_running{false};
    std::thread m_keepAlive;
    MonitorInfo m_monitor;
};

} // namespace popkalink
