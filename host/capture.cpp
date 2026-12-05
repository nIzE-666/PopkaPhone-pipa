#include "capture.h"
#include "proto.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>

namespace popkalink {

namespace {

uint64_t nowUs() {
    return uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count());
}

inline uint8_t clampU8(int v) {
    return uint8_t(v < 0 ? 0 : (v > 255 ? 255 : v));
}

} // namespace

DxgiCapture::~DxgiCapture() {
    shutdown();
}

void DxgiCapture::shutdown() {
    if (m_memDc && m_oldDib) { SelectObject(m_memDc, m_oldDib); m_oldDib = nullptr; }
    if (m_memDc) { DeleteDC(m_memDc); m_memDc = nullptr; }
    if (m_dib) { DeleteObject(m_dib); m_dib = nullptr; }
    if (m_screenDc) { ReleaseDC(nullptr, m_screenDc); m_screenDc = nullptr; }
    m_dibBits = nullptr;
    m_gdiMode = false;
    if (m_staging) { m_staging->Release(); m_staging = nullptr; }
    if (m_dupl) { m_dupl->Release(); m_dupl = nullptr; }
    if (m_ctx) { m_ctx->Release(); m_ctx = nullptr; }
    if (m_device) { m_device->Release(); m_device = nullptr; }
    m_width.store(0, std::memory_order_relaxed);
    m_height.store(0, std::memory_order_relaxed);
    m_deviceName.clear();
    m_lastHotX = 0;
    m_lastHotY = 0;
}

bool DxgiCapture::init(const std::wstring &deviceName) {
    shutdown();

    // Привязываемся к активному рабочему столу ввода (решает E_ACCESSDENIED в DXGI!)
    if (HDESK desk = OpenInputDesktop(0, FALSE, GENERIC_READ)) {
        SetThreadDesktop(desk);
        CloseDesktop(desk);
    }

    IDXGIFactory1 *factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory))))
        return false;

    IDXGIAdapter1 *foundAdapter = nullptr;
    IDXGIOutput1 *foundOutput = nullptr;
    DXGI_OUTPUT_DESC foundDesc{};

    for (UINT ai = 0;; ++ai) {
        IDXGIAdapter1 *adapter = nullptr;
        if (factory->EnumAdapters1(ai, &adapter) == DXGI_ERROR_NOT_FOUND)
            break;
        for (UINT oi = 0;; ++oi) {
            IDXGIOutput *out = nullptr;
            if (adapter->EnumOutputs(oi, &out) == DXGI_ERROR_NOT_FOUND)
                break;
            DXGI_OUTPUT_DESC desc{};
            out->GetDesc(&desc);
            bool match = deviceName.empty() || (deviceName == desc.DeviceName);
            if (match && desc.AttachedToDesktop) {
                IDXGIOutput1 *out1 = nullptr;
                if (SUCCEEDED(out->QueryInterface(__uuidof(IDXGIOutput1), reinterpret_cast<void **>(&out1)))) {
                    foundAdapter = adapter;
                    foundAdapter->AddRef();
                    foundOutput = out1;
                    foundDesc = desc;
                    out->Release();
                    break;
                }
            }
            out->Release();
        }
        adapter->Release();
        if (foundOutput) break;
    }
    factory->Release();
    if (!foundAdapter || !foundOutput) {
        if (foundAdapter) foundAdapter->Release();
        return false;
    }

    D3D_FEATURE_LEVEL fl = D3D_FEATURE_LEVEL_11_0;
    HRESULT hr = D3D11CreateDevice(foundAdapter, D3D_DRIVER_TYPE_UNKNOWN, nullptr, 0,
                                   nullptr, 0, D3D11_SDK_VERSION, &m_device, &fl, &m_ctx);
    foundAdapter->Release();
    if (FAILED(hr) || !m_device) {
        foundOutput->Release();
        return false;
    }

    m_desktopRect = foundDesc.DesktopCoordinates;
    m_deviceName = foundDesc.DeviceName;
    int w = int(m_desktopRect.right - m_desktopRect.left) & ~1;
    int h = int(m_desktopRect.bottom - m_desktopRect.top) & ~1;
    m_width.store(w, std::memory_order_relaxed);
    m_height.store(h, std::memory_order_relaxed);

    hr = foundOutput->DuplicateOutput(m_device, &m_dupl);
    foundOutput->Release();
    if (FAILED(hr) || !m_dupl) {
        std::fprintf(stderr, "dxgi: DuplicateOutput hr=0x%08lx — включаю резервный GDI BitBlt захват %dx%d\n",
                     (unsigned long)hr, w, h);
        if (m_ctx) { m_ctx->Release(); m_ctx = nullptr; }
        if (m_device) { m_device->Release(); m_device = nullptr; }
        if (w <= 0 || h <= 0)
            return false;
        m_screenDc = GetDC(nullptr);
        m_memDc = CreateCompatibleDC(m_screenDc);
        BITMAPINFO bi{};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h; // top-down BGRA
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        m_dib = CreateDIBSection(m_memDc, &bi, DIB_RGB_COLORS, reinterpret_cast<void **>(&m_dibBits), nullptr, 0);
        if (!m_screenDc || !m_memDc || !m_dib || !m_dibBits) {
            shutdown();
            return false;
        }
        m_oldDib = SelectObject(m_memDc, m_dib);
        m_gdiMode = true;
        return true;
    }

    // Берём реальные размеры текстуры дубликатора (защита от расхождения при повороте).
    DXGI_OUTDUPL_DESC duplDesc{};
    m_dupl->GetDesc(&duplDesc);
    if (duplDesc.ModeDesc.Width > 0 && duplDesc.ModeDesc.Height > 0) {
        w = int(duplDesc.ModeDesc.Width) & ~1;
        h = int(duplDesc.ModeDesc.Height) & ~1;
        m_width.store(w, std::memory_order_relaxed);
        m_height.store(h, std::memory_order_relaxed);
    }

    D3D11_TEXTURE2D_DESC td{};
    td.Width = UINT(w);
    td.Height = UINT(h);
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_STAGING;
    td.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(m_device->CreateTexture2D(&td, nullptr, &m_staging))) {
        shutdown();
        return false;
    }
    return true;
}

void DxgiCapture::convertPointerShape(const DXGI_OUTDUPL_POINTER_SHAPE_INFO &info,
                                      const std::vector<uint8_t> &raw, CursorState &out) {
    int w = int(info.Width);
    int h = int(info.Height);
    if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME)
        h /= 2;
    if (w <= 0 || h <= 0 || w > 256 || h > 256 || info.Pitch == 0)
        return;

    const size_t rowBytes = (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME)
                                ? size_t((w + 7) / 8)
                                : size_t(w) * 4;
    const size_t totalRows = (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME)
                                 ? size_t(h) * 2
                                 : size_t(h);
    if (size_t(info.Pitch) < rowBytes
        || raw.size() < (totalRows - 1) * size_t(info.Pitch) + rowBytes) {
        return;
    }

    out.shapeW = uint16_t(w);
    out.shapeH = uint16_t(h);
    out.hotX = int16_t(info.HotSpot.x);
    out.hotY = int16_t(info.HotSpot.y);
    m_lastHotX = out.hotX;
    m_lastHotY = out.hotY;
    out.shapeBgra.assign(size_t(w) * size_t(h) * 4, 0);

    if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_COLOR) {
        for (int y = 0; y < h; ++y) {
            const uint8_t *src = raw.data() + size_t(y) * info.Pitch;
            std::memcpy(out.shapeBgra.data() + size_t(y) * size_t(w) * 4, src, size_t(w) * 4);
        }
    } else if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MASKED_COLOR) {
        for (int y = 0; y < h; ++y) {
            const uint8_t *src = raw.data() + size_t(y) * info.Pitch;
            uint8_t *dst = out.shapeBgra.data() + size_t(y) * size_t(w) * 4;
            for (int x = 0; x < w; ++x) {
                const uint8_t b = src[x * 4 + 0];
                const uint8_t g = src[x * 4 + 1];
                const uint8_t r = src[x * 4 + 2];
                const uint8_t a = src[x * 4 + 3];
                if (a == 0xFF) {
                    if (r == 0 && g == 0 && b == 0) {
                        dst[x * 4 + 0] = 0; dst[x * 4 + 1] = 0; dst[x * 4 + 2] = 0; dst[x * 4 + 3] = 0;
                    } else {
                        // XOR-пиксель (например I-beam): делаем видимым контрастным
                        dst[x * 4 + 0] = 240; dst[x * 4 + 1] = 240; dst[x * 4 + 2] = 255; dst[x * 4 + 3] = 220;
                    }
                } else {
                    dst[x * 4 + 0] = b; dst[x * 4 + 1] = g; dst[x * 4 + 2] = r; dst[x * 4 + 3] = 0xFF;
                }
            }
        }
    } else if (info.Type == DXGI_OUTDUPL_POINTER_SHAPE_TYPE_MONOCHROME) {
        for (int y = 0; y < h; ++y) {
            const uint8_t *andRow = raw.data() + size_t(y) * info.Pitch;
            const uint8_t *xorRow = raw.data() + size_t(y + h) * info.Pitch;
            uint8_t *dst = out.shapeBgra.data() + size_t(y) * size_t(w) * 4;
            for (int x = 0; x < w; ++x) {
                uint8_t bit = uint8_t(0x80 >> (x & 7));
                bool aBit = (andRow[x >> 3] & bit) != 0;
                bool xBit = (xorRow[x >> 3] & bit) != 0;
                if (!aBit && !xBit) {
                    dst[x * 4 + 0] = 0; dst[x * 4 + 1] = 0; dst[x * 4 + 2] = 0; dst[x * 4 + 3] = 255;
                } else if (!aBit && xBit) {
                    dst[x * 4 + 0] = 255; dst[x * 4 + 1] = 255; dst[x * 4 + 2] = 255; dst[x * 4 + 3] = 255;
                } else if (aBit && xBit) {
                    // Инвертирующий курсор (I-beam) — рисуем контрастным белым с тёмной кромкой
                    dst[x * 4 + 0] = 240; dst[x * 4 + 1] = 240; dst[x * 4 + 2] = 255; dst[x * 4 + 3] = 220;
                }
            }
        }
    }
    out.shapeId = fnv1a64(out.shapeBgra.data(), out.shapeBgra.size());
    if (out.shapeId != m_lastShapeId) {
        m_lastShapeId = out.shapeId;
        out.shapeChanged = true;
    }
}

void DxgiCapture::bgraToNv12(const uint8_t *bgra, int stride, int w, int h, bool fullRange, uint8_t *nv12) {
    uint8_t *yPlane = nv12;
    uint8_t *uvPlane = nv12 + size_t(w) * size_t(h);

    // BT.709 целочисленная матрица (сдвиг >> 8)
    const int yr = fullRange ? 54 : 47;
    const int yg = fullRange ? 183 : 157;
    const int yb = fullRange ? 18 : 16;
    const int yOff = fullRange ? 0 : 16;

    const int ur = fullRange ? -29 : -26;
    const int ug = fullRange ? -99 : -87;
    const int ub = fullRange ? 128 : 112;

    const int vr = fullRange ? 128 : 112;
    const int vg = fullRange ? -116 : -102;
    const int vb = fullRange ? -12 : -10;

    for (int y = 0; y < h; y += 2) {
        const uint8_t *r0 = bgra + size_t(y) * size_t(stride);
        const uint8_t *r1 = bgra + size_t(y + 1) * size_t(stride);
        uint8_t *y0 = yPlane + size_t(y) * size_t(w);
        uint8_t *y1 = yPlane + size_t(y + 1) * size_t(w);
        uint8_t *uv = uvPlane + size_t(y / 2) * size_t(w);

        for (int x = 0; x < w; x += 2) {
            const uint8_t *p00 = r0 + x * 4;
            const uint8_t *p01 = p00 + 4;
            const uint8_t *p10 = r1 + x * 4;
            const uint8_t *p11 = p10 + 4;

            y0[x]     = clampU8(((yr * p00[2] + yg * p00[1] + yb * p00[0] + 128) >> 8) + yOff);
            y0[x + 1] = clampU8(((yr * p01[2] + yg * p01[1] + yb * p01[0] + 128) >> 8) + yOff);
            y1[x]     = clampU8(((yr * p10[2] + yg * p10[1] + yb * p10[0] + 128) >> 8) + yOff);
            y1[x + 1] = clampU8(((yr * p11[2] + yg * p11[1] + yb * p11[0] + 128) >> 8) + yOff);

            int bAvg = (int(p00[0]) + p01[0] + p10[0] + p11[0] + 2) >> 2;
            int gAvg = (int(p00[1]) + p01[1] + p10[1] + p11[1] + 2) >> 2;
            int rAvg = (int(p00[2]) + p01[2] + p10[2] + p11[2] + 2) >> 2;

            uv[x]     = clampU8(((ur * rAvg + ug * gAvg + ub * bAvg + 128) >> 8) + 128);
            uv[x + 1] = clampU8(((vr * rAvg + vg * gAvg + vb * bAvg + 128) >> 8) + 128);
        }
    }
}

bool DxgiCapture::acquire(uint32_t timeoutMs, CapturedFrame &out, bool fullRange) {
    out.hasVideo = false;
    out.cursor.updated = false;
    out.cursor.shapeChanged = false;

    const int curW = m_width.load(std::memory_order_relaxed);
    const int curH = m_height.load(std::memory_order_relaxed);

    if (m_gdiMode) {
        if (!m_screenDc || !m_memDc || !m_dibBits)
            return false;
        // Проверяем, не изменилось ли разрешение монитора (смена режима / пробуждение после сна ПК).
        if (!m_deviceName.empty()) {
            DEVMODEW dm{};
            dm.dmSize = sizeof(dm);
            if (EnumDisplaySettingsW(m_deviceName.c_str(), ENUM_CURRENT_SETTINGS, &dm)) {
                if (int(dm.dmPelsWidth) != curW || int(dm.dmPelsHeight) != curH)
                    return false;
            }
        }
        Sleep(std::max<uint32_t>(4, timeoutMs));
        if (BitBlt(m_memDc, 0, 0, curW, curH, m_screenDc,
                   m_desktopRect.left, m_desktopRect.top, SRCCOPY)) {
            out.width = curW;
            out.height = curH;
            out.captureUs = nowUs();
            out.nv12.resize(size_t(curW) * size_t(curH) * 3 / 2);
            bgraToNv12(m_dibBits, curW * 4, curW, curH, fullRange, out.nv12.data());
            out.hasVideo = true;
        }
        CURSORINFO ci{};
        ci.cbSize = sizeof(ci);
        if (GetCursorInfo(&ci)) {
            out.cursor.updated = true;
            out.cursor.visible = (ci.flags & CURSOR_SHOWING) != 0
                              && ci.ptScreenPos.x >= m_desktopRect.left && ci.ptScreenPos.x < m_desktopRect.right
                              && ci.ptScreenPos.y >= m_desktopRect.top  && ci.ptScreenPos.y < m_desktopRect.bottom;
            out.cursor.normX = std::clamp(float(ci.ptScreenPos.x - m_desktopRect.left) / std::max(1, curW), 0.0f, 1.0f);
            out.cursor.normY = std::clamp(float(ci.ptScreenPos.y - m_desktopRect.top) / std::max(1, curH), 0.0f, 1.0f);
            out.cursor.shapeId = 0;
        }
        return true;
    }

    if (!m_dupl)
        return false;

    DXGI_OUTDUPL_FRAME_INFO info{};
    IDXGIResource *res = nullptr;
    HRESULT hr = m_dupl->AcquireNextFrame(timeoutMs, &info, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT)
        return true;
    if (hr == DXGI_ERROR_ACCESS_LOST || FAILED(hr)) {
        if (res) res->Release();
        return false;
    }

    // 1. Отдельное обновление курсора (даже если видеокадр не менялся!)
    if (info.LastMouseUpdateTime.QuadPart != 0) {
        if (info.PointerShapeBufferSize > 0) {
            m_shapeScratch.resize(info.PointerShapeBufferSize);
            UINT req = 0;
            DXGI_OUTDUPL_POINTER_SHAPE_INFO sInfo{};
            if (SUCCEEDED(m_dupl->GetFramePointerShape(info.PointerShapeBufferSize,
                                                       m_shapeScratch.data(), &req, &sInfo))) {
                convertPointerShape(sInfo, m_shapeScratch, out.cursor);
            }
        }
        // DXGI PointerPosition — левый верхний угол растра курсора; добавляем hotX/hotY, чтобы на планшете
        // не происходило двойного вычитания hotspot (как в GDI GetCursorInfo).
        out.cursor.updated = true;
        out.cursor.visible = info.PointerPosition.Visible != FALSE;
        out.cursor.normX = std::clamp(float(info.PointerPosition.Position.x + m_lastHotX) / std::max(1, curW), 0.0f, 1.0f);
        out.cursor.normY = std::clamp(float(info.PointerPosition.Position.y + m_lastHotY) / std::max(1, curH), 0.0f, 1.0f);
        out.cursor.shapeId = m_lastShapeId;
    }

    // 2. Видеокадр (только если были реальные изменения на экране)
    if (info.LastPresentTime.QuadPart != 0 && res) {
        ID3D11Texture2D *tex = nullptr;
        if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void **>(&tex))) && tex) {
            D3D11_TEXTURE2D_DESC srcDesc{};
            tex->GetDesc(&srcDesc);
            if (int(srcDesc.Width) < curW || int(srcDesc.Height) < curH) {
                tex->Release();
                res->Release();
                m_dupl->ReleaseFrame();
                return false; // режим дисплея изменился — пересоздаём staging
            }
            D3D11_BOX box{0, 0, 0, UINT(curW), UINT(curH), 1};
            m_ctx->CopySubresourceRegion(m_staging, 0, 0, 0, 0, tex, 0, &box);
            tex->Release();

            D3D11_MAPPED_SUBRESOURCE mapped{};
            if (SUCCEEDED(m_ctx->Map(m_staging, 0, D3D11_MAP_READ, 0, &mapped))) {
                out.width = curW;
                out.height = curH;
                out.captureUs = nowUs();
                out.nv12.resize(size_t(curW) * size_t(curH) * 3 / 2);
                bgraToNv12(static_cast<const uint8_t *>(mapped.pData), int(mapped.RowPitch),
                           curW, curH, fullRange, out.nv12.data());
                m_ctx->Unmap(m_staging, 0);
                out.hasVideo = true;
            }
        }
    }

    if (res) res->Release();
    m_dupl->ReleaseFrame();
    return true;
}

} // namespace popkalink
