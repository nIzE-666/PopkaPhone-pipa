// PopkaLink — единый двунаправленный протокол (второй монитор Windows -> pipa,
// устойчивый Wi-Fi UDP/NACK, отдельный слой курсора, общая мышь/клавиатура, звук 48 кГц и прямой каст видео).
// Вдохновлён протоколом PKDS (PopaSpinka/PopkaDisplay, MIT).
//
// Транспорт:
//   - USB: TCP через `adb forward tcp:47201 tcp:47201`, фрейминг [u32 len LE][payload] (без CDC-NCM!).
//   - Wi-Fi: UDP порт 47200; открытые пакеты пейринга/рукопожатия (0x50..0x5F), остальные шифруются
//     [u8 magic=0xAE][u64 seq LE][ciphertext][u8[16] AES-256-GCM tag].
#pragma once

#include <cstdint>
#include <cstring>

namespace popkalink {

constexpr uint16_t kUsbPort = 47201;
constexpr uint16_t kUdpPort = 47200;
constexpr uint8_t kProtoVersion = 1;
constexpr uint8_t kEncMagic = 0xAE;
constexpr uint16_t kMaxChunkPayload = 1180; // безопасно ниже MTU 1500 с учётом UDP + AES-GCM
constexpr uint32_t kMaxTcpMessage = 8 * 1024 * 1024;
constexpr int kFrameHistory = 64;

enum MsgType : uint8_t {
    // --- Сеанс и синхронизация ---
    Hello        = 0x01, // JSON: role("host"|"tablet"), codec("hevc"|"h264"), width, height, fps, fullRange, bitDepth, audio, name
    Ping         = 0x02, // u64 tx_ns
    Pong         = 0x03, // u64 tx_ns, u64 peer_ns
    Away         = 0x04, // u8 sleeping (1 = хост спит / заставка с часами, 0 = активен)

    // --- Видео (чанки + NACK + LTR/IDR восстановление) ---
    VideoChunk   = 0x10, // u32 frame_id, u16 chunk_idx, u16 chunk_cnt, u64 capture_us, u8 flags(bit0=key, bit1=ltr, bit2=hevc), bytes...
    Nack         = 0x11, // u32 frame_id, u16 range_cnt, [u16 start, u16 count] * range_cnt
    Report       = 0x12, // u32 last_decoded_frame_id, u32 confirmed_ltr_id, u16 decode_us, u16 rx_loss_permille
    Recover      = 0x13, // u32 wanted_after_id, u8 force_idr (1 = обязательно IDR, 0 = можно LTR-дельту)

    // --- Отдельный курсорный слой (обходит очередь видео!) ---
    Cursor       = 0x18, // f32 x (0..1), f32 y (0..1), u64 shape_id (FNV-1a), u8 visible, u8 owner(0=host, 1=local)
    Shape        = 0x19, // u64 shape_id, u16 w, u16 h, i16 hot_x, i16 hot_y, u8 fmt(0=BGRA,1=RGBA), bytes[w*h*4]
    ShapeNeed    = 0x1A, // u64 shape_id

    // --- Ввод: планшет <-> Windows ---
    Touch        = 0x20, // u8 phase(0=down,1=move,2=up,3=cancel,4=scroll,5=rightclick), u8 pointer_id, f32 x, f32 y, f32 dx, f32 dy
    Key          = 0x21, // u8 down(1/0), u32 vk_or_qt_key, u32 scancode, u32 mods, utf8 text...
    Mouse        = 0x22, // u8 kind(0=abs,1=rel,2=button,3=wheel), u8 buttons, f32 x_or_dx, f32 y_or_dy, i16 wheel_x, i16 wheel_y

    // --- Аудио 48 кГц стерео (Windows -> pipa) ---
    Audio        = 0x28, // u32 seq, u64 pts_us, u32 sample_rate, u8 channels, u8 fmt(1=S16LE, 2=Opus), bytes...
    AudioStat    = 0x29, // u16 buffered_ms, i16 drift_ppm

    // --- Режимы, телеметрия, буфер обмена ---
    SwitchMode   = 0x30, // u8 mode (0=PopkaPhone OS, 1=Windows Second Display, 2=Shared Input Only)
    Rotation     = 0x31, // u16 degrees (0, 90, 180, 270), u16 logical_w, u16 logical_h
    Telemetry    = 0x32, // JSON: battery, charging, skinTempC, cpuTempC, brightness, hz, rotation
    Brightness   = 0x33, // u8 percent (1..100), u8 auto_mode (0/1)
    Clipboard    = 0x34, // u8 direction(0=host->tablet, 1=tablet->host), utf8 text...

    // --- Прямой каст видео без перекодирования (PopkaTV) ---
    MovieOpen    = 0x38, // u32 sid, i64 media_us, i32 rate_milli, u64 at_ns, u8 play_audio_local, utf8 url...
    MovieTime    = 0x39, // u32 sid, i64 media_us, i32 rate_milli, u64 at_ns
    MovieStop    = 0x3A, // u32 sid
    MovieState   = 0x3B, // u32 sid, u8 state(1=opening..8=stopped), i64 media_us, utf8 text...

    // --- Пейринг и рукопожатие X25519 + AES-256-GCM (всегда открытые, только 0x50..0x5F) ---
    PairStart    = 0x50, // u8[32] initiator_static_pub, u8[32] initiator_eph_pub, utf8 name...
    PairCommit   = 0x51, // u8[32] responder_static_pub, u8[32] responder_eph_pub, u8[32] sha256_commit
    PairReveal   = 0x52, // u8[32] nonce_or_confirm
    PairConfirm  = 0x53, // u8 ok (1 = подтверждено пользователем, 0 = отклонено)
    PairDone     = 0x54, // u8 ok
    AuthHello    = 0x58, // u8[32] static_pub, u8[32] eph_pub, u64 timestamp_s
    AuthReply    = 0x59, // u8[32] static_pub, u8[32] eph_pub, u8[16] verify_tag
};

enum VideoFlags : uint8_t {
    VideoKeyFrame = 1 << 0,
    VideoLtrFrame = 1 << 1,
    VideoCodecHevc = 1 << 2,
    VideoFullRange = 1 << 3,
};

// Little-endian helpers (ARM64 & x86_64)
inline uint16_t rd16(const uint8_t *p)
{
    return uint16_t(p[0]) | (uint16_t(p[1]) << 8);
}
inline uint32_t rd32(const uint8_t *p)
{
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t rd64(const uint8_t *p)
{
    return uint64_t(rd32(p)) | (uint64_t(rd32(p + 4)) << 32);
}
inline float rdF32(const uint8_t *p)
{
    uint32_t u = rd32(p);
    float f = 0.0f;
    std::memcpy(&f, &u, 4);
    return f;
}
inline void wr16(uint8_t *p, uint16_t v)
{
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
}
inline void wr32(uint8_t *p, uint32_t v)
{
    p[0] = uint8_t(v);
    p[1] = uint8_t(v >> 8);
    p[2] = uint8_t(v >> 16);
    p[3] = uint8_t(v >> 24);
}
inline void wr64(uint8_t *p, uint64_t v)
{
    wr32(p, uint32_t(v));
    wr32(p + 4, uint32_t(v >> 32));
}
inline void wrF32(uint8_t *p, float v)
{
    uint32_t u = 0;
    std::memcpy(&u, &v, 4);
    wr32(p, u);
}

inline uint64_t fnv1a64(const uint8_t *data, size_t len)
{
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace popkalink
