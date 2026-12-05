// Криптография PopkaLink на Windows: RFC 7748 X25519 + Windows CNG (SHA-256, HKDF-SHA256, AES-256-GCM)
// Полностью совместима байт-в-байт с OpenSSL 3.0 в pipa-port/shell/display_rx/popkalink_crypto.cpp.
#pragma once

#include <array>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace popkalink {

class WinCryptoSession
{
public:
    WinCryptoSession();
    ~WinCryptoSession();

    bool loadOrCreateIdentity(const std::string &path);
    std::array<uint8_t, 32> staticPub() const;
    bool hasTrustedPeer() const;
    std::array<uint8_t, 32> trustedPeerPub() const;
    void setTrustedPeer(const std::array<uint8_t, 32> &pub);

    std::array<uint8_t, 32> beginHandshake();
    std::array<uint8_t, 32> beginPairingHandshake();
    std::array<uint8_t, 32> computePairCommit(const std::array<uint8_t, 32> &peerStatic,
                                              const std::array<uint8_t, 32> &peerEph) const;
    std::string computeSixDigitCode(const std::array<uint8_t, 32> &peerStatic,
                                    const std::array<uint8_t, 32> &peerEph) const;
    std::array<uint8_t, 16> computeAuthHelloMac(const std::array<uint8_t, 32> &peerStatic,
                                                const std::array<uint8_t, 32> &myEph) const;
    bool verifyAuthReplyMac(const std::array<uint8_t, 32> &peerStatic,
                            const std::array<uint8_t, 32> &peerEph,
                            const uint8_t tag[16]) const;
    bool verifyPairDoneMac(const std::array<uint8_t, 32> &peerStatic,
                           const std::array<uint8_t, 32> &peerEph,
                           const std::array<uint8_t, 32> &commit,
                           const uint8_t tag[16]) const;
    bool finalizeInitiator(const std::array<uint8_t, 32> &peerStatic,
                           const std::array<uint8_t, 32> &peerEph);
    bool finalizePairingInitiator(const std::array<uint8_t, 32> &peerStatic,
                                  const std::array<uint8_t, 32> &peerEph);
    bool awaitingAuthReply() const;
    void resetSession();
    bool ready() const;

    std::vector<uint8_t> encryptPacket(const uint8_t *plain, size_t len);
    bool decryptPacket(const uint8_t *wire, size_t len, std::vector<uint8_t> &plainOut);

    static bool randomBytes(uint8_t *dst, size_t len);
    static bool constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t n);
    static void x25519(uint8_t out[32], const uint8_t scalar[32], const uint8_t point[32]);
    static void x25519Base(uint8_t out[32], const uint8_t scalar[32]);
    static std::array<uint8_t, 32> sha256(const uint8_t *data, size_t len);
    static std::vector<uint8_t> hkdfSha256(const std::vector<uint8_t> &ikm,
                                           const std::vector<uint8_t> &salt,
                                           const std::string &info, size_t outLen);

private:
    bool saveIdentityLocked() const;
    void resetSessionLocked();
    bool finalizeInitiatorLocked(const std::array<uint8_t, 32> &peerStatic,
                                 const std::array<uint8_t, 32> &peerEph,
                                 const std::array<uint8_t, 32> &myEphPriv,
                                 const std::array<uint8_t, 32> &myEphPub);
    bool checkAndAdvanceReplayLocked(uint64_t seq);

    mutable std::mutex m_mutex;
    std::string m_path;
    std::array<uint8_t, 32> m_staticPriv{};
    std::array<uint8_t, 32> m_staticPub{};
    bool m_hasPeer = false;
    std::array<uint8_t, 32> m_trustedPeer{};

    std::array<uint8_t, 32> m_ephPriv{};
    std::array<uint8_t, 32> m_ephPub{};
    std::array<uint8_t, 32> m_pairEphPriv{};
    std::array<uint8_t, 32> m_pairEphPub{};
    bool m_awaitingAuthReply = false;

    bool m_ready = false;
    std::array<uint8_t, 32> m_txKey{};
    std::array<uint8_t, 32> m_rxKey{};
    std::array<uint8_t, 4> m_txPrefix{};
    std::array<uint8_t, 4> m_rxPrefix{};
    uint64_t m_txSeq = 1;
    uint64_t m_rxMaxSeq = 0;
    std::array<uint64_t, 16> m_replay{};

    void *m_aesAlg = nullptr;
    void *m_txKeyHandle = nullptr;
    void *m_rxKeyHandle = nullptr;
};

} // namespace popkalink
