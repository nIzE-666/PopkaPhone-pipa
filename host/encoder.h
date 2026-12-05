// Аппаратный видеокодер PopkaLink на Windows (Media Foundation Hardware MFT: NVIDIA NVENC / AMD AMF):
//   - HEVC (H.265) с автоматическим откатом на H.264 HW / H.264 SW,
//   - режим ультра-малой задержки (CODECAPI_AVLowLatencyMode, B-frames = 0),
//   - мгновенный принудительный IDR по запросу Recover с планшета.
#pragma once

#include <mfapi.h>
#include <mfidl.h>
#include <mftransform.h>
#include <strmif.h>

#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

namespace popkalink {

struct EncodedPacket {
    std::vector<uint8_t> data;
    uint64_t ptsUs = 0;
    bool keyFrame = false;
    bool isHevc = false;
};

class WinHwEncoder {
public:
    WinHwEncoder() = default;
    ~WinHwEncoder();

    bool open(int width, int height, int fps, int bitrateBps, bool preferHevc, bool fullRange = false);
    void close();
    void requestKeyFrame();

    bool encodeNv12(const uint8_t *nv12, size_t nv12Size, uint64_t ptsUs, EncodedPacket &out);

    bool isHevc() const { return m_isHevc.load(std::memory_order_relaxed); }
    std::string name() const { return m_name; }

private:
    bool tryOpenCodec(const GUID &subtype, bool hardwareOnly, int width, int height, int fps, int bitrateBps, bool fullRange);
    void drainAsyncEvents(bool waitOnce);

    IMFTransform *m_mft = nullptr;
    ICodecAPI *m_codecApi = nullptr;
    IMFMediaEventGenerator *m_evGen = nullptr;
    IMFShutdown *m_shutdown = nullptr;
    bool m_mfStarted = false;
    bool m_isAsync = false;
    int m_needInputs = 0;
    int m_haveOutputs = 0;
    std::atomic<bool> m_isHevc{false};
    bool m_forceKey = true;
    int m_width = 0;
    int m_height = 0;
    int m_fps = 60;
    DWORD m_outBufSize = 0;
    bool m_mftProvidesSamples = false;
    std::string m_name;
};

} // namespace popkalink
