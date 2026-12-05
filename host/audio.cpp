#include "audio.h"

#include <windows.h>
#include <audioclient.h>
#include <mmdeviceapi.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

namespace popkalink {

namespace {
const GUID kSubTypeFloat = {0x00000003, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
const GUID kSubTypePcm   = {0x00000001, 0x0000, 0x0010, {0x80, 0x00, 0x00, 0xaa, 0x00, 0x38, 0x9b, 0x71}};
} // namespace

WasapiLoopback::~WasapiLoopback() {
    stop();
}

bool WasapiLoopback::start(AudioCallback cb) {
    stop();
    m_cb = std::move(cb);
    m_running.store(true);
    m_thread = std::thread([this] { loop(); });
    return true;
}

void WasapiLoopback::stop() {
    if (!m_running.exchange(false))
        return;
    if (m_thread.joinable())
        m_thread.join();
}

void WasapiLoopback::loop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);

    // Внешний цикл автовосстановления при смене аудиовыхода (подключение/отключение наушников, AUDCLNT_E_DEVICE_INVALIDATED).
    while (m_running.load(std::memory_order_relaxed)) {
        IMMDeviceEnumerator *enumerator = nullptr;
        IMMDevice *device = nullptr;
        IAudioClient *client = nullptr;
        IAudioCaptureClient *capture = nullptr;
        WAVEFORMATEX *pwfx = nullptr;

        auto cleanup = [&] {
            if (client) client->Stop();
            if (pwfx) CoTaskMemFree(pwfx);
            if (capture) capture->Release();
            if (client) client->Release();
            if (device) device->Release();
            if (enumerator) enumerator->Release();
        };

        bool ok = SUCCEEDED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL,
                                             __uuidof(IMMDeviceEnumerator), reinterpret_cast<void **>(&enumerator)))
               && SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &device))
               && SUCCEEDED(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, reinterpret_cast<void **>(&client)))
               && SUCCEEDED(client->GetMixFormat(&pwfx)) && pwfx != nullptr
               && SUCCEEDED(client->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_LOOPBACK, 200000, 0, pwfx, nullptr))
               && SUCCEEDED(client->GetService(__uuidof(IAudioCaptureClient), reinterpret_cast<void **>(&capture)))
               && SUCCEEDED(client->Start());

        if (!ok) {
            cleanup();
            for (int i = 0; i < 10 && m_running.load(std::memory_order_relaxed); ++i)
                Sleep(50);
            continue;
        }

        const uint32_t rate = pwfx->nSamplesPerSec;
        const uint16_t srcCh = std::max<uint16_t>(1, pwfx->nChannels);
        const uint16_t bits = pwfx->wBitsPerSample;
        bool isFloat = (pwfx->wFormatTag == WAVE_FORMAT_IEEE_FLOAT);
        bool isPcm = (pwfx->wFormatTag == WAVE_FORMAT_PCM);
        if (pwfx->wFormatTag == WAVE_FORMAT_EXTENSIBLE && pwfx->cbSize >= 22) {
            const auto *ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE *>(pwfx);
            isFloat = std::memcmp(&ext->SubFormat, &kSubTypeFloat, sizeof(GUID)) == 0;
            isPcm = std::memcmp(&ext->SubFormat, &kSubTypePcm, sizeof(GUID)) == 0;
        }

        std::vector<int16_t> outStereo;
        outStereo.reserve(4096);

        while (m_running.load(std::memory_order_relaxed)) {
            UINT32 pktLen = 0;
            if (FAILED(capture->GetNextPacketSize(&pktLen)))
                break;
            if (pktLen == 0) {
                Sleep(3);
                continue;
            }
            while (pktLen > 0 && m_running.load(std::memory_order_relaxed)) {
                BYTE *data = nullptr;
                UINT32 numFrames = 0;
                DWORD flags = 0;
                if (FAILED(capture->GetBuffer(&data, &numFrames, &flags, nullptr, nullptr)))
                    break;

                if (numFrames > 0 && !(flags & AUDCLNT_BUFFERFLAGS_SILENT)) {
                    outStereo.resize(size_t(numFrames) * 2);
                    int maxAbs = 0;
                    if (isFloat && bits == 32) {
                        const float *f = reinterpret_cast<const float *>(data);
                        for (UINT32 i = 0; i < numFrames; ++i) {
                            float l = f[i * srcCh];
                            float r = srcCh >= 2 ? f[i * srcCh + 1] : l;
                            int16_t sl = int16_t(std::clamp(l * 32767.0f, -32768.0f, 32767.0f));
                            int16_t sr = int16_t(std::clamp(r * 32767.0f, -32768.0f, 32767.0f));
                            outStereo[i * 2] = sl;
                            outStereo[i * 2 + 1] = sr;
                            maxAbs = std::max(maxAbs, std::max(std::abs(int(sl)), std::abs(int(sr))));
                        }
                    } else if (isPcm && bits == 32) {
                        const int32_t *s32 = reinterpret_cast<const int32_t *>(data);
                        for (UINT32 i = 0; i < numFrames; ++i) {
                            int16_t sl = int16_t(s32[i * srcCh] >> 16);
                            int16_t sr = int16_t((srcCh >= 2 ? s32[i * srcCh + 1] : s32[i * srcCh]) >> 16);
                            outStereo[i * 2] = sl;
                            outStereo[i * 2 + 1] = sr;
                            maxAbs = std::max(maxAbs, std::max(std::abs(int(sl)), std::abs(int(sr))));
                        }
                    } else if (isPcm && bits == 24) {
                        const uint8_t *p = data;
                        for (UINT32 i = 0; i < numFrames; ++i) {
                            const uint8_t *fl = p + (size_t(i) * srcCh) * 3;
                            const uint8_t *fr = srcCh >= 2 ? (fl + 3) : fl;
                            int16_t sl = int16_t((int(int8_t(fl[2])) << 8) | int(fl[1]));
                            int16_t sr = int16_t((int(int8_t(fr[2])) << 8) | int(fr[1]));
                            outStereo[i * 2] = sl;
                            outStereo[i * 2 + 1] = sr;
                            maxAbs = std::max(maxAbs, std::max(std::abs(int(sl)), std::abs(int(sr))));
                        }
                    } else {
                        const int16_t *s = reinterpret_cast<const int16_t *>(data);
                        for (UINT32 i = 0; i < numFrames; ++i) {
                            int16_t sl = s[i * srcCh];
                            int16_t sr = srcCh >= 2 ? s[i * srcCh + 1] : sl;
                            outStereo[i * 2] = sl;
                            outStereo[i * 2 + 1] = sr;
                            maxAbs = std::max(maxAbs, std::max(std::abs(int(sl)), std::abs(int(sr))));
                        }
                    }
                    // Детектор тишины: не гоняем пустые нули по Wi-Fi/USB
                    if (maxAbs > 16 && m_cb)
                        m_cb(outStereo.data(), numFrames, rate, 2);
                }
                capture->ReleaseBuffer(numFrames);
                if (FAILED(capture->GetNextPacketSize(&pktLen)))
                    break;
            }
        }

        cleanup();
        for (int i = 0; i < 10 && m_running.load(std::memory_order_relaxed); ++i)
            Sleep(50);
    }

    CoUninitialize();
}

} // namespace popkalink
