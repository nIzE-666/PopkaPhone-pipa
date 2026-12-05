#include "encoder.h"

#include <codecapi.h>
#include <mferror.h>
#include <propvarutil.h>

#include <cstdio>
#include <cstring>

namespace popkalink {

WinHwEncoder::~WinHwEncoder() {
    close();
}

void WinHwEncoder::close() {
    if (m_mft) {
        m_mft->ProcessMessage(MFT_MESSAGE_NOTIFY_END_OF_STREAM, 0);
        m_mft->ProcessMessage(MFT_MESSAGE_COMMAND_FLUSH, 0);
    }
    if (m_shutdown) {
        m_shutdown->Shutdown();
        m_shutdown->Release();
        m_shutdown = nullptr;
    }
    if (m_evGen) { m_evGen->Release(); m_evGen = nullptr; }
    if (m_codecApi) { m_codecApi->Release(); m_codecApi = nullptr; }
    if (m_mft) { m_mft->Release(); m_mft = nullptr; }
    m_isAsync = false;
    m_needInputs = 0;
    m_haveOutputs = 0;
    if (m_mfStarted) { MFShutdown(); m_mfStarted = false; }
}

bool WinHwEncoder::open(int width, int height, int fps, int bitrateBps, bool preferHevc, bool fullRange) {
    close();
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_LITE)))
        return false;
    m_mfStarted = true;
    m_width = width;
    m_height = height;
    m_fps = fps;
    m_forceKey = true;

    // Порядок выбора: 1) HW HEVC (NVENC/AMF) -> 2) HW H.264 -> 3) SW H.264
    if (preferHevc && tryOpenCodec(MFVideoFormat_HEVC, true, width, height, fps, bitrateBps, fullRange)) {
        m_isHevc.store(true, std::memory_order_relaxed);
        return true;
    }
    if (tryOpenCodec(MFVideoFormat_H264, true, width, height, fps, bitrateBps, fullRange)) {
        m_isHevc.store(false, std::memory_order_relaxed);
        return true;
    }
    if (tryOpenCodec(MFVideoFormat_H264, false, width, height, fps, bitrateBps, fullRange)) {
        m_isHevc.store(false, std::memory_order_relaxed);
        return true;
    }
    close();
    return false;
}

bool WinHwEncoder::tryOpenCodec(const GUID &subtype, bool hardwareOnly, int width, int height, int fps, int bitrateBps, bool fullRange) {
    MFT_REGISTER_TYPE_INFO inInfo{MFMediaType_Video, MFVideoFormat_NV12};
    MFT_REGISTER_TYPE_INFO outInfo{MFMediaType_Video, subtype};
    UINT32 flags = MFT_ENUM_FLAG_SORTANDFILTER | (hardwareOnly ? MFT_ENUM_FLAG_HARDWARE : MFT_ENUM_FLAG_SYNCMFT);

    IMFActivate **acts = nullptr;
    UINT32 count = 0;
    if (FAILED(MFTEnumEx(MFT_CATEGORY_VIDEO_ENCODER, flags, &inInfo, &outInfo, &acts, &count)) || count == 0)
        return false;

    static const GUID kIidCodecApi = {0x901db4c7, 0x31ce, 0x41a2, {0x85, 0xdc, 0x8f, 0xa0, 0xbf, 0x41, 0xb8, 0xda}};
    static const GUID kIidEventGen = {0x2cd0bd52, 0xbcd5, 0x4b89, {0xb6, 0x2c, 0xea, 0xdc, 0x0c, 0x03, 0x1e, 0x7d}};
    static const GUID kIidShutdown = {0x97ec2ea4, 0x0e42, 0x4937, {0x97, 0xac, 0x9d, 0x6d, 0x32, 0x88, 0x24, 0xe1}};

    bool opened = false;
    for (UINT32 i = 0; i < count && !opened; ++i) {
        IMFTransform *mft = nullptr;
        if (FAILED(acts[i]->ActivateObject(__uuidof(IMFTransform), reinterpret_cast<void **>(&mft))) || !mft)
            continue;

        bool isAsync = false;
        IMFAttributes *attr = nullptr;
        if (SUCCEEDED(mft->GetAttributes(&attr)) && attr) {
            UINT32 asyncVal = 0;
            if (SUCCEEDED(attr->GetUINT32(MF_TRANSFORM_ASYNC, &asyncVal)) && asyncVal) {
                attr->SetUINT32(MF_TRANSFORM_ASYNC_UNLOCK, TRUE);
                isAsync = true;
            }
            attr->Release();
        }

        IMFMediaEventGenerator *evGen = nullptr;
        if (isAsync)
            mft->QueryInterface(kIidEventGen, reinterpret_cast<void **>(&evGen));
        IMFShutdown *shut = nullptr;
        mft->QueryInterface(kIidShutdown, reinterpret_cast<void **>(&shut));

        // Настройка ультра-малой задержки через ICodecAPI
        ICodecAPI *api = nullptr;
        if (SUCCEEDED(mft->QueryInterface(kIidCodecApi, reinterpret_cast<void **>(&api))) && api) {
            VARIANT v;
            VariantInit(&v); v.vt = VT_BOOL; v.boolVal = VARIANT_TRUE;
            api->SetValue(&CODECAPI_AVLowLatencyMode, &v);

            VariantInit(&v); v.vt = VT_UI4; v.ulVal = eAVEncCommonRateControlMode_LowDelayVBR;
            api->SetValue(&CODECAPI_AVEncCommonRateControlMode, &v);

            VariantInit(&v); v.vt = VT_UI4; v.ulVal = ULONG(bitrateBps);
            api->SetValue(&CODECAPI_AVEncCommonMeanBitRate, &v);

            VariantInit(&v); v.vt = VT_UI4; v.ulVal = 0;
            api->SetValue(&CODECAPI_AVEncMPVDefaultBPictureCount, &v);

            VariantInit(&v); v.vt = VT_UI4; v.ulVal = ULONG(fps * 4);
            api->SetValue(&CODECAPI_AVEncMPVGOPSize, &v);
        }

        const UINT32 nomRange = fullRange ? MFNominalRange_0_255 : MFNominalRange_16_235;

        // Выходной тип (HEVC или H.264)
        IMFMediaType *outType = nullptr;
        MFCreateMediaType(&outType);
        outType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        outType->SetGUID(MF_MT_SUBTYPE, subtype);
        outType->SetUINT32(MF_MT_AVG_BITRATE, UINT32(bitrateBps));
        outType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        outType->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        outType->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, nomRange);
        MFSetAttributeSize(outType, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
        MFSetAttributeRatio(outType, MF_MT_FRAME_RATE, UINT32(fps), 1);
        MFSetAttributeRatio(outType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        HRESULT hrOut = mft->SetOutputType(0, outType, 0);
        outType->Release();

        // Входной тип (NV12)
        IMFMediaType *inType = nullptr;
        MFCreateMediaType(&inType);
        inType->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video);
        inType->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_NV12);
        inType->SetUINT32(MF_MT_INTERLACE_MODE, MFVideoInterlace_Progressive);
        inType->SetUINT32(MF_MT_YUV_MATRIX, MFVideoTransferMatrix_BT709);
        inType->SetUINT32(MF_MT_VIDEO_NOMINAL_RANGE, nomRange);
        MFSetAttributeSize(inType, MF_MT_FRAME_SIZE, UINT32(width), UINT32(height));
        MFSetAttributeRatio(inType, MF_MT_FRAME_RATE, UINT32(fps), 1);
        MFSetAttributeRatio(inType, MF_MT_PIXEL_ASPECT_RATIO, 1, 1);

        HRESULT hrIn = SUCCEEDED(hrOut) ? mft->SetInputType(0, inType, 0) : E_FAIL;
        inType->Release();

        if (SUCCEEDED(hrOut) && SUCCEEDED(hrIn)) {
            MFT_OUTPUT_STREAM_INFO osi{};
            mft->GetOutputStreamInfo(0, &osi);
            m_outBufSize = osi.cbSize > 0 ? osi.cbSize : DWORD(width * height);
            m_mftProvidesSamples = (osi.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;

            mft->ProcessMessage(MFT_MESSAGE_NOTIFY_BEGIN_STREAMING, 0);
            mft->ProcessMessage(MFT_MESSAGE_NOTIFY_START_OF_STREAM, 0);

            WCHAR *fname = nullptr;
            UINT32 fnLen = 0;
            if (SUCCEEDED(acts[i]->GetAllocatedString(MFT_FRIENDLY_NAME_Attribute, &fname, &fnLen)) && fname) {
                char tmp[256] = {};
                WideCharToMultiByte(CP_UTF8, 0, fname, -1, tmp, sizeof(tmp) - 1, nullptr, nullptr);
                m_name = tmp;
                CoTaskMemFree(fname);
            } else {
                m_name = hardwareOnly ? "MF-HW" : "MF-SW";
            }

            m_mft = mft;
            m_codecApi = api;
            m_evGen = evGen;
            m_shutdown = shut;
            m_isAsync = isAsync && (evGen != nullptr);
            m_needInputs = 0;
            m_haveOutputs = 0;
            opened = true;
        } else {
            if (shut) { shut->Shutdown(); shut->Release(); }
            if (evGen) evGen->Release();
            if (api) api->Release();
            mft->Release();
            acts[i]->ShutdownObject();
        }
    }

    for (UINT32 i = 0; i < count; ++i)
        acts[i]->Release();
    CoTaskMemFree(acts);
    return opened;
}

void WinHwEncoder::drainAsyncEvents(bool waitOnce) {
    if (!m_isAsync || !m_evGen)
        return;
    const ULONGLONG deadline = waitOnce ? (GetTickCount64() + 200ULL) : 0ULL;
    bool gotAny = false;
    for (int step = 0; step < 32; ++step) {
        IMFMediaEvent *ev = nullptr;
        HRESULT hr = m_evGen->GetEvent(MF_EVENT_FLAG_NO_WAIT, &ev);
        if (hr == MF_E_NO_EVENTS_AVAILABLE) {
            if (waitOnce && !gotAny && GetTickCount64() < deadline) {
                Sleep(1);
                --step;
                continue;
            }
            break;
        }
        if (FAILED(hr) || !ev)
            break;
        gotAny = true;
        MediaEventType met = MEUnknown;
        ev->GetType(&met);
        ev->Release();
        if (met == METransformNeedInput)
            ++m_needInputs;
        else if (met == METransformHaveOutput)
            ++m_haveOutputs;
    }
}

void WinHwEncoder::requestKeyFrame() {
    m_forceKey = true;
}

bool WinHwEncoder::encodeNv12(const uint8_t *nv12, size_t nv12Size, uint64_t ptsUs, EncodedPacket &out) {
    out.data.clear();
    if (!m_mft || !nv12 || nv12Size == 0)
        return false;

    if (m_isAsync) {
        drainAsyncEvents(false);
        if (m_needInputs == 0 && m_haveOutputs == 0)
            drainAsyncEvents(true);
    }

    bool sentInput = false;
    if (!m_isAsync || m_needInputs > 0) {
        if (m_forceKey && m_codecApi) {
            VARIANT v;
            VariantInit(&v);
            v.vt = VT_UI4;
            v.ulVal = 1;
            m_codecApi->SetValue(&CODECAPI_AVEncVideoForceKeyFrame, &v);
        }

        IMFSample *inSample = nullptr;
        IMFMediaBuffer *inBuf = nullptr;
        if (FAILED(MFCreateSample(&inSample)) || FAILED(MFCreateMemoryBuffer(DWORD(nv12Size), &inBuf))) {
            if (inSample) inSample->Release();
            return false;
        }
        BYTE *dst = nullptr;
        if (SUCCEEDED(inBuf->Lock(&dst, nullptr, nullptr))) {
            std::memcpy(dst, nv12, nv12Size);
            inBuf->Unlock();
            inBuf->SetCurrentLength(DWORD(nv12Size));
        }
        inSample->AddBuffer(inBuf);
        inSample->SetSampleTime(LONGLONG(ptsUs) * 10LL); // 100-ns units
        inSample->SetSampleDuration(10000000LL / std::max(1, m_fps));
        inBuf->Release();

        HRESULT hr = m_mft->ProcessInput(0, inSample, 0);
        inSample->Release();
        if (SUCCEEDED(hr)) {
            sentInput = true;
            m_forceKey = false;
            if (m_isAsync && m_needInputs > 0)
                --m_needInputs;
        } else if (hr != MF_E_NOTACCEPTING) {
            return false;
        }
    }

    if (m_isAsync) {
        drainAsyncEvents(false);
        if (m_haveOutputs == 0 && sentInput)
            drainAsyncEvents(true);
        if (m_haveOutputs == 0)
            return false;
    }

    // Забираем готовый сжатый пакет (если есть)
    MFT_OUTPUT_DATA_BUFFER odb{};
    odb.dwStreamID = 0;
    IMFSample *outSample = nullptr;
    auto allocOutSample = [&]() -> bool {
        if (outSample) { outSample->Release(); outSample = nullptr; }
        odb.pSample = nullptr;
        if (m_mftProvidesSamples)
            return true;
        IMFMediaBuffer *ob = nullptr;
        const DWORD cap = std::max<DWORD>(m_outBufSize, 2u * 1024u * 1024u);
        if (FAILED(MFCreateSample(&outSample)) || !outSample || FAILED(MFCreateMemoryBuffer(cap, &ob)) || !ob) {
            if (ob) ob->Release();
            if (outSample) { outSample->Release(); outSample = nullptr; }
            return false;
        }
        outSample->AddBuffer(ob);
        ob->Release();
        odb.pSample = outSample;
        return true;
    };
    if (!allocOutSample())
        return false;

    DWORD status = 0;
    HRESULT hr = m_mft->ProcessOutput(0, 1, &odb, &status);
    if (hr == MF_E_TRANSFORM_STREAM_CHANGE) {
        if (odb.pEvents) { odb.pEvents->Release(); odb.pEvents = nullptr; }
        IMFMediaType *newType = nullptr;
        if (SUCCEEDED(m_mft->GetOutputAvailableType(0, 0, &newType)) && newType) {
            m_mft->SetOutputType(0, newType, 0);
            newType->Release();
        }
        MFT_OUTPUT_STREAM_INFO osi{};
        if (SUCCEEDED(m_mft->GetOutputStreamInfo(0, &osi))) {
            m_outBufSize = osi.cbSize;
            m_mftProvidesSamples = (osi.dwFlags & (MFT_OUTPUT_STREAM_PROVIDES_SAMPLES | MFT_OUTPUT_STREAM_CAN_PROVIDE_SAMPLES)) != 0;
        }
        if (allocOutSample())
            hr = m_mft->ProcessOutput(0, 1, &odb, &status);
    }
    if (m_isAsync && m_haveOutputs > 0)
        --m_haveOutputs;

    bool got = false;
    if (SUCCEEDED(hr) && odb.pSample) {
        LONGLONG sampleTime = 0;
        const uint64_t outPtsUs = SUCCEEDED(odb.pSample->GetSampleTime(&sampleTime)) && sampleTime >= 0
                                      ? uint64_t(sampleTime / 10LL)
                                      : ptsUs;
        IMFMediaBuffer *flat = nullptr;
        if (SUCCEEDED(odb.pSample->ConvertToContiguousBuffer(&flat)) && flat) {
            BYTE *src = nullptr;
            DWORD len = 0;
            if (SUCCEEDED(flat->Lock(&src, nullptr, &len)) && len > 0) {
                out.data.assign(src, src + len);
                out.ptsUs = outPtsUs;
                out.isHevc = m_isHevc.load(std::memory_order_relaxed);
                UINT32 clean = 0;
                out.keyFrame = SUCCEEDED(odb.pSample->GetUINT32(MFSampleExtension_CleanPoint, &clean)) && clean != 0;
                got = true;
                flat->Unlock();
            }
            flat->Release();
        }
        if (m_mftProvidesSamples)
            odb.pSample->Release();
    }
    if (outSample)
        outSample->Release();
    if (odb.pEvents)
        odb.pEvents->Release();
    return got;
}

} // namespace popkalink
