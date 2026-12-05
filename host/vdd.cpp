#include "vdd.h"

#include <initguid.h>
#include <setupapi.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

namespace popkalink {

namespace {

// Parsec Virtual Display Adapter device interface GUID ({00b41627-04c4-429e-a26e-0265cf50c8fa})
DEFINE_GUID(kParsecVddGuid, 0x00b41627, 0x04c4, 0x429e, 0xa2, 0x6e, 0x02, 0x65, 0xcf, 0x50, 0xc8, 0xfa);

constexpr uint32_t kIoctlAdd     = 0x0022e004;
constexpr uint32_t kIoctlRemove  = 0x0022a008;
constexpr uint32_t kIoctlUpdate  = 0x0022a00c;

} // namespace

VirtualDisplay::~VirtualDisplay() {
    detach();
}

bool VirtualDisplay::openDriver() {
    if (m_handle != INVALID_HANDLE_VALUE)
        return true;

    HDEVINFO devs = SetupDiGetClassDevsW(&kParsecVddGuid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (devs == INVALID_HANDLE_VALUE)
        return false;

    SP_DEVICE_INTERFACE_DATA ifData{};
    ifData.cbSize = sizeof(ifData);
    bool opened = false;
    for (DWORD i = 0; SetupDiEnumDeviceInterfaces(devs, nullptr, &kParsecVddGuid, i, &ifData); ++i) {
        DWORD reqSize = 0;
        SetupDiGetDeviceInterfaceDetailW(devs, &ifData, nullptr, 0, &reqSize, nullptr);
        if (reqSize == 0) continue;
        std::vector<uint8_t> buf(reqSize);
        auto *detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W *>(buf.data());
        detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
        if (SetupDiGetDeviceInterfaceDetailW(devs, &ifData, detail, reqSize, nullptr, nullptr)) {
            HANDLE h = CreateFileW(detail->DevicePath, GENERIC_READ | GENERIC_WRITE,
                                   FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                                   FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OVERLAPPED, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                m_handle = h;
                opened = true;
                break;
            }
        }
    }
    SetupDiDestroyDeviceInfoList(devs);
    return opened;
}

bool VirtualDisplay::ioctl(uint32_t code, const void *inBuf, uint32_t inLen, void *outBuf, uint32_t outLen) {
    if (m_handle == INVALID_HANDLE_VALUE)
        return false;
    OVERLAPPED ov{};
    ov.hEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (!ov.hEvent) return false;

    DWORD ret = 0;
    BOOL ok = DeviceIoControl(m_handle, code, const_cast<void *>(inBuf), inLen, outBuf, outLen, &ret, &ov);
    if (!ok && GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(ov.hEvent, 2000) == WAIT_OBJECT_0) {
            ok = GetOverlappedResult(m_handle, &ov, &ret, FALSE);
        } else {
            CancelIo(m_handle);
            // Ждём завершения отменённого IRP до освобождения стековых ov/ret!
            GetOverlappedResult(m_handle, &ov, &ret, TRUE);
            ok = FALSE;
        }
    }
    CloseHandle(ov.hEvent);
    return ok != FALSE;
}

bool VirtualDisplay::attach(int reqWidth, int reqHeight, int reqHz) {
    detach();
    if (openDriver()) {
        uint8_t inBuf[32] = {};
        uint32_t outIdx = 0;
        if (ioctl(kIoctlAdd, inBuf, sizeof(inBuf), &outIdx, sizeof(outIdx))) {
            m_displayIdx = int(outIdx);
            m_running.store(true);
            m_keepAlive = std::thread([this] { updateLoop(); });

            // Ждём появления виртуального дисплея в Windows Display Manager (до 2.5 с)
            for (int attempt = 0; attempt < 25; ++attempt) {
                Sleep(100);
                if (findVirtualOrSecondaryMonitor(m_monitor) && m_monitor.isVirtual) {
                    setMode(reqWidth, reqHeight, reqHz, 0);
                    findVirtualOrSecondaryMonitor(m_monitor);
                    return true;
                }
            }
        }
        // Не оставляем Parsec VDD активным при откате на физический монитор!
        detach();
    }

    // Безопасный fallback: если Parsec VDD недоступен или отказал — берём существующий 2-й или основной монитор
    if (!findVirtualOrSecondaryMonitor(m_monitor))
        m_monitor = primaryMonitor();
    return m_monitor.width > 0 && m_monitor.height > 0;
}

void VirtualDisplay::detach() {
    m_running.store(false);
    if (m_keepAlive.joinable())
        m_keepAlive.join();
    if (m_handle != INVALID_HANDLE_VALUE) {
        if (m_displayIdx >= 0) {
            uint8_t inBuf[32] = {};
            // Parsec VDD IOCTL_REMOVE ожидает 16-битный индекс дисплея в BIG-ENDIAN!
            inBuf[0] = uint8_t((m_displayIdx >> 8) & 0xFF);
            inBuf[1] = uint8_t(m_displayIdx & 0xFF);
            ioctl(kIoctlRemove, inBuf, sizeof(inBuf), nullptr, 0);
            uint8_t ping[32] = {};
            ioctl(kIoctlUpdate, ping, sizeof(ping), nullptr, 0);
            m_displayIdx = -1;
        }
        CloseHandle(m_handle);
        m_handle = INVALID_HANDLE_VALUE;
    }
}

void VirtualDisplay::updateLoop() {
    uint8_t ping[32] = {};
    while (m_running.load(std::memory_order_relaxed)) {
        ioctl(kIoctlUpdate, ping, sizeof(ping), nullptr, 0);
        for (int i = 0; i < 10 && m_running.load(std::memory_order_relaxed); ++i)
            Sleep(10);
    }
}

bool VirtualDisplay::setMode(int width, int height, int hz, int rotationDeg) {
    if (m_monitor.deviceName.empty())
        return false;

    DEVMODEW dm{};
    dm.dmSize = sizeof(dm);
    if (!EnumDisplaySettingsW(m_monitor.deviceName.c_str(), ENUM_CURRENT_SETTINGS, &dm))
        return false;

    DWORD orient = DMDO_DEFAULT;
    if (rotationDeg == 90) orient = DMDO_90;
    else if (rotationDeg == 180) orient = DMDO_180;
    else if (rotationDeg == 270) orient = DMDO_270;

    // Подбираем ближайший поддерживаемый драйвером режим (учитывая, что Parsec VDD перечисляет режимы
    // в альбомном виде W>H, а в портрете ширина и высота меняются местами).
    const int reqLong = std::max(width, height);
    const int reqShort = std::min(width, height);
    DEVMODEW best{};
    bool foundBest = false;
    int bestScore = 1 << 30;
    DEVMODEW cand{};
    cand.dmSize = sizeof(cand);
    for (DWORD i = 0; EnumDisplaySettingsW(m_monitor.deviceName.c_str(), i, &cand); ++i) {
        const int cw = int(cand.dmPelsWidth);
        const int ch = int(cand.dmPelsHeight);
        const int directErr = std::abs(cw - width) + std::abs(ch - height);
        const int swappedErr = std::abs(std::max(cw, ch) - reqLong) + std::abs(std::min(cw, ch) - reqShort);
        int score = std::min(directErr, swappedErr) * 4
                  + std::abs(int(cand.dmDisplayFrequency) - hz) * 20;
        if (score < bestScore) {
            bestScore = score;
            best = cand;
            foundBest = true;
        }
    }

    if (foundBest) {
        dm.dmPelsWidth = best.dmPelsWidth;
        dm.dmPelsHeight = best.dmPelsHeight;
        dm.dmDisplayFrequency = best.dmDisplayFrequency;
    } else {
        dm.dmPelsWidth = DWORD(width);
        dm.dmPelsHeight = DWORD(height);
        dm.dmDisplayFrequency = DWORD(hz);
    }
    if (orient == DMDO_90 || orient == DMDO_270) {
        if (dm.dmPelsWidth > dm.dmPelsHeight)
            std::swap(dm.dmPelsWidth, dm.dmPelsHeight);
    } else if (width < height) {
        // Прямой портретный режим (DMDO_DEFAULT с width < height) для корректного DXGI захвата
        if (dm.dmPelsWidth > dm.dmPelsHeight)
            std::swap(dm.dmPelsWidth, dm.dmPelsHeight);
    } else {
        if (dm.dmPelsHeight > dm.dmPelsWidth)
            std::swap(dm.dmPelsWidth, dm.dmPelsHeight);
    }
    dm.dmDisplayOrientation = orient;
    dm.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY | DM_DISPLAYORIENTATION;

    LONG r = ChangeDisplaySettingsExW(m_monitor.deviceName.c_str(), &dm, nullptr, CDS_UPDATEREGISTRY, nullptr);
    if (r == DISP_CHANGE_SUCCESSFUL) {
        DEVMODEW cur{};
        cur.dmSize = sizeof(cur);
        if (EnumDisplaySettingsW(m_monitor.deviceName.c_str(), ENUM_CURRENT_SETTINGS, &cur)) {
            m_monitor.width = int(cur.dmPelsWidth);
            m_monitor.height = int(cur.dmPelsHeight);
            m_monitor.hz = int(cur.dmDisplayFrequency);
            m_monitor.rect = {cur.dmPosition.x, cur.dmPosition.y,
                              cur.dmPosition.x + LONG(cur.dmPelsWidth), cur.dmPosition.y + LONG(cur.dmPelsHeight)};
        } else {
            m_monitor.width = int(dm.dmPelsWidth);
            m_monitor.height = int(dm.dmPelsHeight);
            m_monitor.hz = int(dm.dmDisplayFrequency);
            m_monitor.rect.right = m_monitor.rect.left + m_monitor.width;
            m_monitor.rect.bottom = m_monitor.rect.top + m_monitor.height;
        }
        return true;
    }
    return false;
}

bool VirtualDisplay::findVirtualOrSecondaryMonitor(MonitorInfo &out) {
    MonitorInfo secondary{};
    bool hasSecondary = false;

    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
        if (!(dd.StateFlags & DISPLAY_DEVICE_ACTIVE))
            continue;
        DEVMODEW dm{};
        dm.dmSize = sizeof(dm);
        if (!EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm))
            continue;

        MonitorInfo m;
        m.deviceName = dd.DeviceName;
        m.rect = {dm.dmPosition.x, dm.dmPosition.y,
                  dm.dmPosition.x + LONG(dm.dmPelsWidth), dm.dmPosition.y + LONG(dm.dmPelsHeight)};
        m.width = int(dm.dmPelsWidth);
        m.height = int(dm.dmPelsHeight);
        m.hz = int(dm.dmDisplayFrequency);

        std::wstring desc(dd.DeviceString);
        bool isVirt = desc.find(L"Parsec") != std::wstring::npos
                   || desc.find(L"Virtual") != std::wstring::npos
                   || desc.find(L"SlothMon") != std::wstring::npos;
        m.isVirtual = isVirt;

        if (isVirt) {
            out = m;
            return true;
        }
        if (!(dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) && !hasSecondary) {
            secondary = m;
            hasSecondary = true;
        }
    }
    if (hasSecondary) {
        out = secondary;
        return true;
    }
    return false;
}

MonitorInfo VirtualDisplay::primaryMonitor() {
    MonitorInfo m;
    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof(dd);
    for (DWORD i = 0; EnumDisplayDevicesW(nullptr, i, &dd, 0); ++i) {
        if ((dd.StateFlags & DISPLAY_DEVICE_ACTIVE) && (dd.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE)) {
            DEVMODEW dm{};
            dm.dmSize = sizeof(dm);
            if (EnumDisplaySettingsW(dd.DeviceName, ENUM_CURRENT_SETTINGS, &dm)) {
                m.deviceName = dd.DeviceName;
                m.rect = {dm.dmPosition.x, dm.dmPosition.y,
                          dm.dmPosition.x + LONG(dm.dmPelsWidth), dm.dmPosition.y + LONG(dm.dmPelsHeight)};
                m.width = int(dm.dmPelsWidth);
                m.height = int(dm.dmPelsHeight);
                m.hz = int(dm.dmDisplayFrequency);
                break;
            }
        }
    }
    return m;
}

} // namespace popkalink
