// DXGI Desktop Duplication (IDXGIOutputDuplication) + отдельное извлечение курсора (форма и позиция):
//   - захватывает виртуальный (или указанный) монитор с нулевой нагрузкой в простое,
//   - отдаёт отдельный CursorFrame (позиция 0..1, видимость, FNV-1a shape_id, растр BGRA),
//   - конвертирует BGRA -> NV12 (BT.709) для аппаратного кодера Media Foundation.
#pragma once

#include <d3d11.h>
#include <dxgi1_2.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace popkalink {

struct CursorState {
    bool updated = false;
    bool shapeChanged = false;
    bool visible = false;
    float normX = 0.0f;
    float normY = 0.0f;
    uint64_t shapeId = 0;
    uint16_t shapeW = 0;
    uint16_t shapeH = 0;
    int16_t hotX = 0;
    int16_t hotY = 0;
    std::vector<uint8_t> shapeBgra;
};

struct CapturedFrame {
    bool hasVideo = false;
    int width = 0;
    int height = 0;
    uint64_t captureUs = 0;
    std::vector<uint8_t> nv12; // width*height + width*(height/2)
    CursorState cursor;
};

class DxgiCapture {
public:
    DxgiCapture() = default;
    ~DxgiCapture();

    bool init(const std::wstring &deviceName);
    void shutdown();

    // timeoutMs: 8..16 мс (по частоте монитора). Возвращает false только при потере устройства (нужен re-init).
    bool acquire(uint32_t timeoutMs, CapturedFrame &out, bool fullRange);

    int width() const { return m_width.load(std::memory_order_relaxed); }
    int height() const { return m_height.load(std::memory_order_relaxed); }
    RECT desktopRect() const { return m_desktopRect; }

private:
    static void bgraToNv12(const uint8_t *bgra, int stride, int w, int h, bool fullRange, uint8_t *nv12);
    void convertPointerShape(const DXGI_OUTDUPL_POINTER_SHAPE_INFO &info,
                             const std::vector<uint8_t> &raw, CursorState &out);

    ID3D11Device *m_device = nullptr;
    ID3D11DeviceContext *m_ctx = nullptr;
    IDXGIOutputDuplication *m_dupl = nullptr;
    ID3D11Texture2D *m_staging = nullptr;

    // Fallback GDI capture (если DXGI недоступен: гибридный GPU / UAC / фоновая сессия)
    bool m_gdiMode = false;
    HDC m_screenDc = nullptr;
    HDC m_memDc = nullptr;
    HBITMAP m_dib = nullptr;
    HGDIOBJ m_oldDib = nullptr;
    uint8_t *m_dibBits = nullptr;

    std::atomic<int> m_width{0};
    std::atomic<int> m_height{0};
    std::wstring m_deviceName;
    RECT m_desktopRect{};
    uint64_t m_lastShapeId = 0;
    int16_t m_lastHotX = 0;
    int16_t m_lastHotY = 0;
    std::vector<uint8_t> m_shapeScratch;
};

} // namespace popkalink
