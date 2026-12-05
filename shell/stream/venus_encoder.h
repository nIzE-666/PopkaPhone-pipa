// НаомиФон — аппаратный видеокодер Qualcomm Venus через V4L2 (/dev/video/venus_enc), без Android.
// Особенности драйвера msm_vidc (docs/STREAM.md, «Видеокодер»): буферы — только USERPTR, и это номер dma-buf
// (planes[].reserved[0]), а не адрес; размеры кадра он знает только после выбора кодека; вход — NV12
// с выравниванием 512. Буферы выделяет вызывающий (gralloc_buffer.h): кодеру — только их fd.
// Поток вызовов: open → (выделить буферы по layout) → start → encode / poll → takePacket, takeFreeInput.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

class VenusEncoder
{
public:
    // Наибольшая «скорость работы» для кадра, к/с: драйвер считает нагрузку — блоков 16 × 16 в секунду при этой
    // скорости — и выше паспорта кодера не запускает («Invalid argument» на запуске): SM7250 — 1 958 400 MB/s
    // (до 240 к/с), SM8250 Kona (pipa) — 3 916 800 MB/s (до 480 к/с).
    static int maxOperatingRate(int width, int height);
    // То же, но с местом для декодеров (4K30). Видеокодек у устройства один, и запас его частоты делят все сеансы.
    static int sharedOperatingRate(int width, int height);

    struct Settings {
        int width = 720;
        int height = 1560;
        int fps = 90;
        int bitrate = 60'000'000;   // бит/с — цель; с потолком QP кадр, которому надо больше, её превышает
        // Нижний порог QP (0 — не задавать; >0 — V4L2_CID_MPEG_VIDEO_HEVC_MIN_QP)
        int minQp = 0;
        // Самое грубое квантование (QP), какое кодеру можно: выше — блоки, «квадратики». 22 — без них и на
        // резких сменах всего кадра (docs/STREAM.md, «Качество»); 0 — без потолка (как решит кодер — до 51)
        int maxQp = 22;
        // Сдвиг QP цветности (V4L2_CID_MPEG_VIDEO_H264_CHROMA_QP_INDEX_OFFSET, −12…0; −6 улучшает цветной текст)
        int chromaQpOffset = 0;
        bool hevc = false;
        bool fullRange = false;     // BT.709 Full Range (0…255) в VUI; false — Limited (16…235)
        bool hevc10Bit = false;     // 10-bit HEVC Main 10 (вход QP10 / P010); при отказе — автооткат на 8-bit NV12
        int operatingRate = -1;     // «скорость работы» (частоты кодера), к/с: −1 — как fps, 0 — наибольшая
        // режим малой задержки кодера (своя настройка Qualcomm). Сжатие быстрее (кадр стола 2400 × 1348 в трансляции:
        // 6,8 мс против 9,0), но кодер вдвое расточительнее — 35 Мбит/с вместо 16 на том же движении, и связь с
        // распаковкой у зрителя съедают выигрыш (docs/STREAM.md, «Кодер: честный замер»). Поэтому выключен
        bool lowLatency = false;
        std::vector<std::pair<uint32_t, int32_t>> extra;   // ещё настройки V4L2 (разведка: naomi-venc-bench --ctrl)
    };
    // раскладка входного кадра (NV12 или P010/QP10), как её требует кодер
    struct Layout {
        int stride = 0;       // байт в строке
        int yScan = 0;        // строк яркости (с выравниванием); с неё — цветность
        int uvScan = 0;
        size_t size = 0;      // байт в кадре
        bool p010 = false;    // true — 10-bit P010 (QP10), false — 8-bit NV12
    };
    struct Queues {
        Layout input;
        size_t inputExtra = 0;
        size_t packet = 0;
        size_t packetExtra = 0;
        unsigned inputs = 0, outputs = 0;
    };
    struct Buffer {
        int fd = -1;
        size_t size = 0;
        const void *map = nullptr;   // для выходных: вид для процессора
        int extraFd = -1;
        size_t extraSize = 0;
    };
    struct Packet {
        std::vector<uint8_t> data;   // H.264/HEVC Annex B
        int64_t timestampUs = 0;     // тот, что дан encode()
        bool key = false;            // по флагу кодера
    };

    ~VenusEncoder();
    bool open(const Settings &s);
    bool prepareQueues(unsigned inputs, unsigned outputs);
    const Queues &queues() const { return m_queues; }
    bool start(const std::vector<Buffer> &inputs, const std::vector<Buffer> &outputs);
    bool encode(int input, int64_t timestampUs);   // кадр готов в inputs[input]
    bool requestKeyFrame();
    // чистовой опорный кадр с временным понижением потолка QP (например, maxQp = 6) и восстановлением после кадра
    bool requestSharpKeyFrame(int maxQp = 6);
    void restoreMaxQp();
    // «скорость работы» на ходу (драйвер меняет частоты кодека сразу)
    bool setOperatingRate(int rate);
    bool setBitrate(int bitsPerSecond);
    bool is10Bit() const { return m_is10Bit; }
    bool isFullRange() const { return m_fullRange; }
    int pollFd() const { return m_fd; }
    bool takePacket(Packet &out);   // сжатый кадр, если готов (не ждёт)
    int takeFreeInput();            // вход, который кодер прочёл; −1 — нет
    void close();

    // реальная проба поддержки 10-bit HEVC Main 10 (QP10) драйвером /dev/video33 (кэшируется)
    static bool supportsHevc10();
    // начинается ли кадр с опорного (IDR) или параметров (SPS/PPS) — по самим NAL
    static bool hasKeyNal(const std::vector<uint8_t> &annexB, bool hevc);
    // раскладка NV12 кодера для кадра w × h (SM7250/Kona: строка и строки яркости кратны 512, цветности — 256);
    // open() сверяет её с тем, что сказал драйвер
    static Layout nv12Layout(int w, int h);
    // раскладка 10-bit P010 (QP10) Kona Venus для кадра w × h (строка кратна 256, yScan — 32, uvScan — 16, буфер — 4096)
    static Layout p010Layout(int w, int h);

private:
    bool openInternal(const Settings &s, bool use10Bit);
    bool setControl(uint32_t id, int32_t value, const char *name);
    bool setVendorControl(uint32_t id, int32_t value, const char *name);
    bool queueOutput(int index);

    int m_fd = -1;
    Queues m_queues;
    bool m_kona = false;
    bool m_hevc = false;
    bool m_is10Bit = false;
    bool m_fullRange = false;
    int m_minQp = 0;
    int m_maxQp = 0;
    bool m_sharpQpActive = false;
    bool m_sharpMinLowered = false;
    int m_sharpFramesLeft = 0;
    std::vector<Buffer> m_inputs, m_outputs;
    bool m_streaming = false;
};
