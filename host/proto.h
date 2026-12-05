// PopkaLink — единый протокол Windows host (popkalink-host.exe) <-> pipa (naomi-display-rx).
// Полностью идентичен pipa-port/shell/display_rx/popkalink_proto.h.
#pragma once

#include <cstdint>
#include <cstring>

namespace popkalink {

constexpr uint16_t kUsbPort = 47201;
constexpr uint16_t kUdpPort = 47200;
constexpr uint16_t kCastHttpPort = 47205;
constexpr uint8_t kProtoVersion = 1;
constexpr uint8_t kEncMagic = 0xAE;
constexpr uint16_t kMaxChunkPayload = 1180;
constexpr uint32_t kMaxTcpMessage = 8 * 1024 * 1024;
constexpr int kFrameHistory = 64;

enum MsgType : uint8_t {
    Hello        = 0x01,
    Ping         = 0x02,
    Pong         = 0x03,
    Away         = 0x04,

    VideoChunk   = 0x10,
    Nack         = 0x11,
    Report       = 0x12,
    Recover      = 0x13,

    Cursor       = 0x18,
    Shape        = 0x19,
    ShapeNeed    = 0x1A,

    Touch        = 0x20,
    Key          = 0x21,
    Mouse        = 0x22,

    Audio        = 0x28,
    AudioStat    = 0x29,

    SwitchMode   = 0x30,
    Rotation     = 0x31,
    Telemetry    = 0x32,
    Brightness   = 0x33,
    Clipboard    = 0x34,

    MovieOpen    = 0x38,
    MovieTime    = 0x39,
    MovieStop    = 0x3A,
    MovieState   = 0x3B,

    PairStart    = 0x50,
    PairCommit   = 0x51,
    PairReveal   = 0x52,
    PairConfirm  = 0x53,
    PairDone     = 0x54,
    AuthHello    = 0x58,
    AuthReply    = 0x59,
};

enum VideoFlags : uint8_t {
    VideoKeyFrame  = 1 << 0,
    VideoLtrFrame  = 1 << 1,
    VideoCodecHevc = 1 << 2,
    VideoFullRange = 1 << 3,
};

inline uint16_t rd16(const uint8_t *p) { return uint16_t(p[0]) | (uint16_t(p[1]) << 8); }
inline uint32_t rd32(const uint8_t *p) {
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
}
inline uint64_t rd64(const uint8_t *p) { return uint64_t(rd32(p)) | (uint64_t(rd32(p + 4)) << 32); }
inline float rdF32(const uint8_t *p) {
    uint32_t u = rd32(p);
    float f = 0.0f;
    std::memcpy(&f, &u, 4);
    return f;
}
inline void wr16(uint8_t *p, uint16_t v) { p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); }
inline void wr32(uint8_t *p, uint32_t v) {
    p[0] = uint8_t(v); p[1] = uint8_t(v >> 8); p[2] = uint8_t(v >> 16); p[3] = uint8_t(v >> 24);
}
inline void wr64(uint8_t *p, uint64_t v) { wr32(p, uint32_t(v)); wr32(p + 4, uint32_t(v >> 32)); }
inline void wrF32(uint8_t *p, float v) {
    uint32_t u = 0;
    std::memcpy(&u, &v, 4);
    wr32(p, u);
}

inline uint64_t fnv1a64(const uint8_t *data, size_t len) {
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; ++i) {
        h ^= data[i];
        h *= 1099511628211ULL;
    }
    return h;
}

} // namespace popkalink
