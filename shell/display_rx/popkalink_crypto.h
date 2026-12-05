// PopkaLink криптография (OpenSSL 3.0): X25519 статический+эфемерный ECDH -> HKDF-SHA256 -> AES-256-GCM
// с окном защиты от повторов на 1024 пакета и 6-значным commit-reveal пейрингом.
#pragma once

#include <QByteArray>
#include <QSet>
#include <QString>

#include <array>
#include <cstdint>

namespace popkalink {

class CryptoSession
{
public:
    CryptoSession();
    ~CryptoSession();

    bool loadOrCreateIdentity(const QString &configPath);
    QByteArray staticPublicKey() const { return m_staticPub; }
    bool isPeerTrusted(const QByteArray &peerStaticPub) const;
    void trustPeer(const QByteArray &peerStaticPub, const QString &name);

    // Пейринг: генерирует эфемерный ключ и 6-значный код проверки из (hostPub || tabletPub || ephA || ephB)
    QByteArray beginPairing(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                            QString *outSixDigitCode, QByteArray *outCommitHash);
    bool finalizeSession(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                         bool initiator, QByteArray *outMyEphPub = nullptr);

    bool hasSession() const { return m_ready; }
    void resetSession();
    void clearEphemeral();

    // Формат шифропакета: [0xAE][u64 seq LE][ciphertext][u8[16] tag]
    QByteArray encryptPacket(const QByteArray &plain);
    bool decryptPacket(const QByteArray &wire, QByteArray &plainOut);

    static QByteArray sha256(const QByteArray &data);
    static QByteArray hmacSha256(const QByteArray &key, const QByteArray &data);
    static bool constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t n);
    static QByteArray hkdfSha256(const QByteArray &ikm, const QByteArray &salt,
                                 const QByteArray &info, size_t outLen);
    static bool generateX25519(QByteArray &privOut, QByteArray &pubOut);
    static QByteArray x25519Shared(const QByteArray &myPriv, const QByteArray &peerPub);

    QByteArray computeAuthHelloMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub) const;
    QByteArray computeAuthReplyMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                   const QByteArray &myEphPub) const;
    QByteArray computePairDoneMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                  const QByteArray &commitHash) const;

private:
    bool saveConfig() const;
    bool checkAndAdvanceReplay(uint64_t seq);

    QString m_configPath;
    QByteArray m_staticPriv; // 32 bytes
    QByteArray m_staticPub;  // 32 bytes
    QSet<QByteArray> m_trustedPeers;

    QByteArray m_myEphPriv;
    QByteArray m_myEphPub;

    bool m_ready = false;
    std::array<uint8_t, 32> m_txKey{};
    std::array<uint8_t, 32> m_rxKey{};
    std::array<uint8_t, 4> m_txNoncePrefix{};
    std::array<uint8_t, 4> m_rxNoncePrefix{};
    uint64_t m_txSeq = 1;

    // 1024-пакетное скользящее окно защиты от повторов
    uint64_t m_rxMaxSeq = 0;
    std::array<uint64_t, 16> m_replayBitmap{};
};

} // namespace popkalink
