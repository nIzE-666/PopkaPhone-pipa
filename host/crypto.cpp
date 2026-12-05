#include "crypto.h"
#include "proto.h"

#include <windows.h>
#include <aclapi.h>
#include <bcrypt.h>
#include <sddl.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace popkalink {

namespace {

// RFC 7748 Curve25519 (TweetNaCl-style portable constant-time 64-bit Montgomery ladder)
using gf = int64_t[16];

void set25519(gf r, const gf a) { for (int i = 0; i < 16; ++i) r[i] = a[i]; }
void car25519(gf o) {
    for (int i = 0; i < 16; ++i) {
        o[i] += (1LL << 16);
        int64_t c = o[i] >> 16;
        o[(i + 1) * (i < 15)] += c - 1 + 37 * (c - 1) * (i == 15);
        o[i] -= c << 16;
    }
}
void sel25519(gf p, gf q, int b) {
    int64_t c = ~(b - 1);
    for (int i = 0; i < 16; ++i) {
        int64_t t = c & (p[i] ^ q[i]);
        p[i] ^= t;
        q[i] ^= t;
    }
}
void pack25519(uint8_t o[32], const gf n) {
    gf m, t;
    for (int i = 0; i < 16; ++i) t[i] = n[i];
    car25519(t); car25519(t); car25519(t);
    for (int j = 0; j < 2; ++j) {
        m[0] = t[0] - 0xffed;
        for (int i = 1; i < 15; ++i) {
            m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
            m[i - 1] &= 0xffff;
        }
        m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
        int b = int((m[15] >> 16) & 1);
        m[14] &= 0xffff;
        sel25519(t, m, 1 - b);
    }
    for (int i = 0; i < 16; ++i) {
        o[2 * i] = uint8_t(t[i] & 0xff);
        o[2 * i + 1] = uint8_t(t[i] >> 8);
    }
}
void unpack25519(gf o, const uint8_t n[32]) {
    for (int i = 0; i < 16; ++i) o[i] = n[2 * i] + (int64_t(n[2 * i + 1]) << 8);
    o[15] &= 0x7fff;
}
void A(gf o, const gf a, const gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] + b[i]; }
void Z(gf o, const gf a, const gf b) { for (int i = 0; i < 16; ++i) o[i] = a[i] - b[i]; }
void M(gf o, const gf a, const gf b) {
    int64_t t[31] = {};
    for (int i = 0; i < 16; ++i)
        for (int j = 0; j < 16; ++j)
            t[i + j] += a[i] * b[j];
    for (int i = 0; i < 15; ++i) t[i] += 38 * t[i + 16];
    for (int i = 0; i < 16; ++i) o[i] = t[i];
    car25519(o); car25519(o);
}
void S(gf o, const gf a) { M(o, a, a); }
void inv25519(gf o, const gf i) {
    gf c;
    set25519(c, i);
    for (int a = 253; a >= 0; --a) {
        S(c, c);
        if (a != 2 && a != 4) M(c, c, i);
    }
    set25519(o, c);
}

std::array<uint8_t, 32> hmacSha256(const uint8_t *key, size_t keyLen, const uint8_t *msg, size_t msgLen) {
    std::array<uint8_t, 32> out{};
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, BCRYPT_ALG_HANDLE_HMAC_FLAG) == 0) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, const_cast<PUCHAR>(key), ULONG(keyLen), 0) == 0) {
            BCryptHashData(hHash, const_cast<PUCHAR>(msg), ULONG(msgLen), 0);
            BCryptFinishHash(hHash, out.data(), 32, 0);
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return out;
}

std::string toHex(const uint8_t *p, size_t n) {
    static const char *kHex = "0123456789abcdef";
    std::string s(n * 2, '0');
    for (size_t i = 0; i < n; ++i) {
        s[i * 2] = kHex[p[i] >> 4];
        s[i * 2 + 1] = kHex[p[i] & 0xf];
    }
    return s;
}

bool fromHex(const std::string &hex, uint8_t *out, size_t n) {
    if (hex.size() != n * 2) return false;
    auto val = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    for (size_t i = 0; i < n; ++i) {
        int hi = val(hex[i * 2]), lo = val(hex[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = uint8_t((hi << 4) | lo);
    }
    return true;
}

} // namespace

void WinCryptoSession::x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]) {
    static const gf k121665 = {0xdb41, 1};
    uint8_t z[32];
    std::memcpy(z, scalar, 32);
    z[0] &= 248;
    z[31] = (z[31] & 127) | 64;

    gf x, a = {1}, b = {}, c = {}, d = {1}, e, f;
    unpack25519(x, point);
    set25519(b, x);

    for (int i = 254; i >= 0; --i) {
        int r = (z[i >> 3] >> (i & 7)) & 1;
        sel25519(a, b, r);
        sel25519(c, d, r);
        A(e, a, c);
        Z(a, a, c);
        A(c, b, d);
        Z(b, b, d);
        S(d, e);
        S(f, a);
        M(a, c, a);
        M(c, b, e);
        A(e, a, c);
        Z(a, a, c);
        S(b, a);
        Z(c, d, f);
        M(a, c, k121665);
        A(a, a, d);
        M(c, c, a);
        M(a, d, f);
        M(d, b, x);
        S(b, e);
        sel25519(a, b, r);
        sel25519(c, d, r);
    }
    inv25519(c, c);
    M(a, a, c);
    pack25519(out, a);
}

void WinCryptoSession::x25519Base(uint8_t out[32], const uint8_t scalar[32]) {
    static const uint8_t kBase[32] = {9};
    x25519(out, scalar, kBase);
}

bool WinCryptoSession::randomBytes(uint8_t *dst, size_t len) {
    return BCryptGenRandom(nullptr, dst, ULONG(len), BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
}

bool WinCryptoSession::constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t n) {
    if (!a || !b) return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < n; ++i)
        diff |= uint8_t(a[i] ^ b[i]);
    return diff == 0;
}

std::array<uint8_t, 32> WinCryptoSession::sha256(const uint8_t *data, size_t len) {
    std::array<uint8_t, 32> out{};
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    BCRYPT_HASH_HANDLE hHash = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_SHA256_ALGORITHM, nullptr, 0) == 0) {
        if (BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0) == 0) {
            BCryptHashData(hHash, const_cast<PUCHAR>(data), ULONG(len), 0);
            BCryptFinishHash(hHash, out.data(), 32, 0);
            BCryptDestroyHash(hHash);
        }
        BCryptCloseAlgorithmProvider(hAlg, 0);
    }
    return out;
}

std::vector<uint8_t> WinCryptoSession::hkdfSha256(const std::vector<uint8_t> &ikm,
                                                  const std::vector<uint8_t> &salt,
                                                  const std::string &info, size_t outLen) {
    std::vector<uint8_t> realSalt = salt.empty() ? std::vector<uint8_t>(32, 0) : salt;
    auto prk = hmacSha256(realSalt.data(), realSalt.size(), ikm.data(), ikm.size());
    std::vector<uint8_t> okm;
    okm.reserve(outLen + 32);
    std::vector<uint8_t> prev;
    uint8_t ctr = 1;
    while (okm.size() < outLen) {
        std::vector<uint8_t> msg = prev;
        msg.insert(msg.end(), info.begin(), info.end());
        msg.push_back(ctr++);
        auto blk = hmacSha256(prk.data(), prk.size(), msg.data(), msg.size());
        prev.assign(blk.begin(), blk.end());
        okm.insert(okm.end(), blk.begin(), blk.end());
    }
    okm.resize(outLen);
    return okm;
}

WinCryptoSession::WinCryptoSession() {
    BCRYPT_ALG_HANDLE hAlg = nullptr;
    if (BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_AES_ALGORITHM, nullptr, 0) == 0) {
        BCryptSetProperty(hAlg, BCRYPT_CHAINING_MODE,
                          reinterpret_cast<PUCHAR>(const_cast<wchar_t *>(BCRYPT_CHAIN_MODE_GCM)),
                          ULONG(sizeof(BCRYPT_CHAIN_MODE_GCM)), 0);
        m_aesAlg = hAlg;
    }
}

WinCryptoSession::~WinCryptoSession() {
    resetSession();
    SecureZeroMemory(m_staticPriv.data(), m_staticPriv.size());
    SecureZeroMemory(m_staticPub.data(), m_staticPub.size());
    if (m_aesAlg) {
        BCryptCloseAlgorithmProvider(static_cast<BCRYPT_ALG_HANDLE>(m_aesAlg), 0);
        m_aesAlg = nullptr;
    }
}

bool WinCryptoSession::loadOrCreateIdentity(const std::string &path) {
    std::lock_guard<std::mutex> g(m_mutex);
    m_path = path;
    std::ifstream in(path);
    std::string line, privHex, pubHex, peerHex;
    while (std::getline(in, line)) {
        if (line.rfind("priv=", 0) == 0) privHex = line.substr(5);
        else if (line.rfind("pub=", 0) == 0) pubHex = line.substr(4);
        else if (line.rfind("peer=", 0) == 0) peerHex = line.substr(5);
    }
    bool ok = fromHex(privHex, m_staticPriv.data(), 32) && fromHex(pubHex, m_staticPub.data(), 32);
    if (!ok) {
        if (!randomBytes(m_staticPriv.data(), 32)) return false;
        x25519Base(m_staticPub.data(), m_staticPriv.data());
        saveIdentityLocked();
    }
    m_hasPeer = fromHex(peerHex, m_trustedPeer.data(), 32);
    return true;
}

std::array<uint8_t, 32> WinCryptoSession::staticPub() const {
    std::lock_guard<std::mutex> g(m_mutex);
    return m_staticPub;
}

bool WinCryptoSession::hasTrustedPeer() const {
    std::lock_guard<std::mutex> g(m_mutex);
    return m_hasPeer;
}

std::array<uint8_t, 32> WinCryptoSession::trustedPeerPub() const {
    std::lock_guard<std::mutex> g(m_mutex);
    return m_trustedPeer;
}

bool WinCryptoSession::ready() const {
    std::lock_guard<std::mutex> g(m_mutex);
    return m_ready;
}

bool WinCryptoSession::saveIdentityLocked() const {
    if (m_path.empty()) return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(m_path).parent_path(), ec);
    {
        std::ofstream out(m_path, std::ios::trunc);
        if (!out) return false;
        out << "priv=" << toHex(m_staticPriv.data(), 32) << "\n";
        out << "pub=" << toHex(m_staticPub.data(), 32) << "\n";
        if (m_hasPeer)
            out << "peer=" << toHex(m_trustedPeer.data(), 32) << "\n";
    }
    // Restrict ACL of keys.conf strictly to owner + SYSTEM on Windows.
    PSECURITY_DESCRIPTOR sd = nullptr;
    if (ConvertStringSecurityDescriptorToSecurityDescriptorA(
            "D:P(A;;GA;;;OW)(A;;GA;;;SY)", SDDL_REVISION_1, &sd, nullptr) && sd) {
        BOOL daclPresent = FALSE, daclDefaulted = FALSE;
        PACL dacl = nullptr;
        if (GetSecurityDescriptorDacl(sd, &daclPresent, &dacl, &daclDefaulted) && daclPresent && dacl) {
            SetNamedSecurityInfoA(const_cast<char *>(m_path.c_str()), SE_FILE_OBJECT,
                                  DACL_SECURITY_INFORMATION | PROTECTED_DACL_SECURITY_INFORMATION,
                                  nullptr, nullptr, dacl, nullptr);
        }
        LocalFree(sd);
    }
    return true;
}

void WinCryptoSession::setTrustedPeer(const std::array<uint8_t, 32> &pub) {
    std::lock_guard<std::mutex> g(m_mutex);
    m_trustedPeer = pub;
    m_hasPeer = true;
    saveIdentityLocked();
}

std::array<uint8_t, 32> WinCryptoSession::beginHandshake() {
    std::lock_guard<std::mutex> g(m_mutex);
    randomBytes(m_ephPriv.data(), 32);
    x25519Base(m_ephPub.data(), m_ephPriv.data());
    m_awaitingAuthReply = true;
    return m_ephPub;
}

bool WinCryptoSession::awaitingAuthReply() const {
    std::lock_guard<std::mutex> g(m_mutex);
    return m_awaitingAuthReply;
}

std::array<uint8_t, 32> WinCryptoSession::beginPairingHandshake() {
    std::lock_guard<std::mutex> g(m_mutex);
    randomBytes(m_pairEphPriv.data(), 32);
    x25519Base(m_pairEphPub.data(), m_pairEphPriv.data());
    return m_pairEphPub;
}

std::array<uint8_t, 32> WinCryptoSession::computePairCommit(const std::array<uint8_t, 32> &peerStatic,
                                                            const std::array<uint8_t, 32> &peerEph) const {
    std::lock_guard<std::mutex> g(m_mutex);
    std::vector<uint8_t> t;
    const char *lbl = "PopkaLink-Pair-v1";
    t.insert(t.end(), lbl, lbl + std::strlen(lbl));
    t.insert(t.end(), m_staticPub.begin(), m_staticPub.end());
    t.insert(t.end(), peerStatic.begin(), peerStatic.end());
    t.insert(t.end(), m_pairEphPub.begin(), m_pairEphPub.end());
    t.insert(t.end(), peerEph.begin(), peerEph.end());
    return sha256(t.data(), t.size());
}

std::string WinCryptoSession::computeSixDigitCode(const std::array<uint8_t, 32> &peerStatic,
                                                  const std::array<uint8_t, 32> &peerEph) const {
    auto dig = computePairCommit(peerStatic, peerEph);
    uint32_t code = rd32(dig.data()) % 1000000u;
    char buf[16];
    std::snprintf(buf, sizeof(buf), "%06u", code);
    return std::string(buf);
}

std::array<uint8_t, 16> WinCryptoSession::computeAuthHelloMac(const std::array<uint8_t, 32> &peerStatic,
                                                              const std::array<uint8_t, 32> &myEph) const {
    std::lock_guard<std::mutex> g(m_mutex);
    uint8_t ssStatic[32];
    x25519(ssStatic, m_staticPriv.data(), peerStatic.data());
    std::vector<uint8_t> msg;
    const char *lbl = "PopkaLink-AuthHello-v2";
    msg.insert(msg.end(), lbl, lbl + std::strlen(lbl));
    msg.insert(msg.end(), m_staticPub.begin(), m_staticPub.end());
    msg.insert(msg.end(), peerStatic.begin(), peerStatic.end());
    msg.insert(msg.end(), myEph.begin(), myEph.end());
    auto full = hmacSha256(ssStatic, 32, msg.data(), msg.size());
    std::array<uint8_t, 16> tag{};
    std::memcpy(tag.data(), full.data(), 16);
    return tag;
}

bool WinCryptoSession::verifyAuthReplyMac(const std::array<uint8_t, 32> &peerStatic,
                                          const std::array<uint8_t, 32> &peerEph,
                                          const uint8_t tag[16]) const {
    std::lock_guard<std::mutex> g(m_mutex);
    uint8_t ss[64];
    x25519(ss, m_staticPriv.data(), peerStatic.data());
    x25519(ss + 32, m_ephPriv.data(), peerEph.data());
    std::vector<uint8_t> msg;
    const char *lbl = "PopkaLink-AuthReply-v2";
    msg.insert(msg.end(), lbl, lbl + std::strlen(lbl));
    msg.insert(msg.end(), m_staticPub.begin(), m_staticPub.end());
    msg.insert(msg.end(), peerStatic.begin(), peerStatic.end());
    msg.insert(msg.end(), m_ephPub.begin(), m_ephPub.end());
    msg.insert(msg.end(), peerEph.begin(), peerEph.end());
    auto full = hmacSha256(ss, 64, msg.data(), msg.size());
    return constantTimeEqual(full.data(), tag, 16);
}

bool WinCryptoSession::verifyPairDoneMac(const std::array<uint8_t, 32> &peerStatic,
                                         const std::array<uint8_t, 32> &peerEph,
                                         const std::array<uint8_t, 32> &commit,
                                         const uint8_t tag[16]) const {
    std::lock_guard<std::mutex> g(m_mutex);
    uint8_t ss[64];
    x25519(ss, m_staticPriv.data(), peerStatic.data());
    x25519(ss + 32, m_pairEphPriv.data(), peerEph.data());
    std::vector<uint8_t> msg;
    const char *lbl = "PopkaLink-PairDone-v2";
    msg.insert(msg.end(), lbl, lbl + std::strlen(lbl));
    msg.insert(msg.end(), commit.begin(), commit.end());
    auto full = hmacSha256(ss, 64, msg.data(), msg.size());
    return constantTimeEqual(full.data(), tag, 16);
}

bool WinCryptoSession::finalizeInitiator(const std::array<uint8_t, 32> &peerStatic,
                                         const std::array<uint8_t, 32> &peerEph) {
    std::lock_guard<std::mutex> g(m_mutex);
    if (!m_awaitingAuthReply)
        return false;
    const bool ok = finalizeInitiatorLocked(peerStatic, peerEph, m_ephPriv, m_ephPub);
    if (ok) {
        m_awaitingAuthReply = false;
        SecureZeroMemory(m_ephPriv.data(), m_ephPriv.size());
        SecureZeroMemory(m_ephPub.data(), m_ephPub.size());
    }
    return ok;
}

bool WinCryptoSession::finalizePairingInitiator(const std::array<uint8_t, 32> &peerStatic,
                                                const std::array<uint8_t, 32> &peerEph) {
    std::lock_guard<std::mutex> g(m_mutex);
    const bool ok = finalizeInitiatorLocked(peerStatic, peerEph, m_pairEphPriv, m_pairEphPub);
    if (ok) {
        m_awaitingAuthReply = false;
        SecureZeroMemory(m_pairEphPriv.data(), m_pairEphPriv.size());
        SecureZeroMemory(m_pairEphPub.data(), m_pairEphPub.size());
    }
    return ok;
}

bool WinCryptoSession::finalizeInitiatorLocked(const std::array<uint8_t, 32> &peerStatic,
                                               const std::array<uint8_t, 32> &peerEph,
                                               const std::array<uint8_t, 32> &myEphPriv,
                                               const std::array<uint8_t, 32> &myEphPub) {
    resetSessionLocked();
    uint8_t ssStatic[32], ssEph[32];
    x25519(ssStatic, m_staticPriv.data(), peerStatic.data());
    x25519(ssEph, myEphPriv.data(), peerEph.data());

    // RFC 7748: отклоняем точки малого порядка, дающие нулевой общий секрет.
    uint8_t orStatic = 0, orEph = 0;
    for (int i = 0; i < 32; ++i) {
        orStatic |= ssStatic[i];
        orEph |= ssEph[i];
    }
    if (orStatic == 0 || orEph == 0)
        return false;

    std::vector<uint8_t> ikm(64);
    std::memcpy(ikm.data(), ssStatic, 32);
    std::memcpy(ikm.data() + 32, ssEph, 32);

    std::vector<uint8_t> salt;
    salt.insert(salt.end(), m_staticPub.begin(), m_staticPub.end());
    salt.insert(salt.end(), peerStatic.begin(), peerStatic.end());
    salt.insert(salt.end(), myEphPub.begin(), myEphPub.end());
    salt.insert(salt.end(), peerEph.begin(), peerEph.end());

    auto mat = hkdfSha256(ikm, salt, "PopkaLink-Keys-v1", 72);
    if (mat.size() != 72 || !m_aesAlg) return false;

    std::memcpy(m_txKey.data(), mat.data() + 0, 32);
    std::memcpy(m_rxKey.data(), mat.data() + 32, 32);
    std::memcpy(m_txPrefix.data(), mat.data() + 64, 4);
    std::memcpy(m_rxPrefix.data(), mat.data() + 68, 4);

    BCRYPT_KEY_HANDLE hTx = nullptr, hRx = nullptr;
    if (BCryptGenerateSymmetricKey(static_cast<BCRYPT_ALG_HANDLE>(m_aesAlg), &hTx, nullptr, 0,
                                   m_txKey.data(), 32, 0) != 0)
        return false;
    if (BCryptGenerateSymmetricKey(static_cast<BCRYPT_ALG_HANDLE>(m_aesAlg), &hRx, nullptr, 0,
                                   m_rxKey.data(), 32, 0) != 0) {
        BCryptDestroyKey(hTx);
        return false;
    }
    m_txKeyHandle = hTx;
    m_rxKeyHandle = hRx;
    m_txSeq = 1;
    m_rxMaxSeq = 0;
    m_replay.fill(0);
    m_ready = true;
    return true;
}

void WinCryptoSession::resetSession() {
    std::lock_guard<std::mutex> g(m_mutex);
    resetSessionLocked();
}

void WinCryptoSession::resetSessionLocked() {
    m_ready = false;
    if (m_txKeyHandle) { BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(m_txKeyHandle)); m_txKeyHandle = nullptr; }
    if (m_rxKeyHandle) { BCryptDestroyKey(static_cast<BCRYPT_KEY_HANDLE>(m_rxKeyHandle)); m_rxKeyHandle = nullptr; }
    SecureZeroMemory(m_txKey.data(), m_txKey.size());
    SecureZeroMemory(m_rxKey.data(), m_rxKey.size());
    SecureZeroMemory(m_txPrefix.data(), m_txPrefix.size());
    SecureZeroMemory(m_rxPrefix.data(), m_rxPrefix.size());
    m_rxMaxSeq = 0;
    m_replay.fill(0);
}

bool WinCryptoSession::checkAndAdvanceReplayLocked(uint64_t seq) {
    if (seq == 0) return false;
    if (seq > m_rxMaxSeq) {
        uint64_t shift = seq - m_rxMaxSeq;
        if (shift >= 1024) {
            m_replay.fill(0);
        } else {
            size_t ws = size_t(shift / 64);
            unsigned bs = unsigned(shift % 64);
            for (int i = 15; i >= 0; --i) {
                uint64_t v = 0;
                if (i >= int(ws)) {
                    v = m_replay[size_t(i) - ws] << bs;
                    if (bs > 0 && i > int(ws))
                        v |= m_replay[size_t(i) - ws - 1] >> (64 - bs);
                }
                m_replay[size_t(i)] = v;
            }
        }
        m_rxMaxSeq = seq;
        m_replay[0] |= 1ULL;
        return true;
    }
    uint64_t diff = m_rxMaxSeq - seq;
    if (diff >= 1024) return false;
    uint64_t mask = 1ULL << (diff % 64);
    if (m_replay[size_t(diff / 64)] & mask) return false;
    m_replay[size_t(diff / 64)] |= mask;
    return true;
}

std::vector<uint8_t> WinCryptoSession::encryptPacket(const uint8_t *plain, size_t len) {
    std::lock_guard<std::mutex> g(m_mutex);
    if (!m_ready || !m_txKeyHandle || !plain || len == 0) return {};
    uint64_t seq = m_txSeq++;
    uint8_t nonce[12];
    std::memcpy(nonce, m_txPrefix.data(), 4);
    wr64(nonce + 4, seq);

    std::vector<uint8_t> out(9 + len + 16);
    out[0] = kEncMagic;
    wr64(out.data() + 1, seq);

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce;
    info.cbNonce = 12;
    info.pbAuthData = out.data();
    info.cbAuthData = 9;
    info.pbTag = out.data() + 9 + len;
    info.cbTag = 16;

    ULONG written = 0;
    if (BCryptEncrypt(static_cast<BCRYPT_KEY_HANDLE>(m_txKeyHandle),
                      const_cast<PUCHAR>(plain), ULONG(len), &info, nullptr, 0,
                      out.data() + 9, ULONG(len), &written, 0) != 0) {
        return {};
    }
    return out;
}

bool WinCryptoSession::decryptPacket(const uint8_t *wire, size_t len, std::vector<uint8_t> &plainOut) {
    std::lock_guard<std::mutex> g(m_mutex);
    if (!m_ready || !m_rxKeyHandle || len < 9 + 1 + 16 || wire[0] != kEncMagic) return false;
    uint64_t seq = rd64(wire + 1);
    if (seq == 0 || (seq <= m_rxMaxSeq && (m_rxMaxSeq - seq) >= 1024)) return false;

    uint8_t nonce[12];
    std::memcpy(nonce, m_rxPrefix.data(), 4);
    wr64(nonce + 4, seq);

    size_t ctLen = len - 9 - 16;
    plainOut.resize(ctLen);

    BCRYPT_AUTHENTICATED_CIPHER_MODE_INFO info;
    BCRYPT_INIT_AUTH_MODE_INFO(info);
    info.pbNonce = nonce;
    info.cbNonce = 12;
    info.pbAuthData = const_cast<PUCHAR>(wire);
    info.cbAuthData = 9;
    info.pbTag = const_cast<PUCHAR>(wire + 9 + ctLen);
    info.cbTag = 16;

    ULONG written = 0;
    if (BCryptDecrypt(static_cast<BCRYPT_KEY_HANDLE>(m_rxKeyHandle),
                      const_cast<PUCHAR>(wire + 9), ULONG(ctLen), &info, nullptr, 0,
                      plainOut.data(), ULONG(ctLen), &written, 0) != 0) {
        plainOut.clear();
        return false;
    }
    plainOut.resize(written);
    return checkAndAdvanceReplayLocked(seq);
}

} // namespace popkalink
