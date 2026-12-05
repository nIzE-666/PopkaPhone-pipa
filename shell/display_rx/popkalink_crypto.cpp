#include "popkalink_crypto.h"
#include "popkalink_proto.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>

#include <cstring>

namespace popkalink {

CryptoSession::CryptoSession() = default;

CryptoSession::~CryptoSession()
{
    resetSession();
    if (!m_staticPriv.isEmpty())
        OPENSSL_cleanse(m_staticPriv.data(), size_t(m_staticPriv.size()));
    m_staticPriv.clear();
}

bool CryptoSession::generateX25519(QByteArray &privOut, QByteArray &pubOut)
{
    EVP_PKEY_CTX *pctx = EVP_PKEY_CTX_new_id(EVP_PKEY_X25519, nullptr);
    if (!pctx)
        return false;
    EVP_PKEY *pkey = nullptr;
    bool ok = false;
    if (EVP_PKEY_keygen_init(pctx) == 1 && EVP_PKEY_keygen(pctx, &pkey) == 1 && pkey) {
        size_t privLen = 32, pubLen = 32;
        privOut.resize(32);
        pubOut.resize(32);
        if (EVP_PKEY_get_raw_private_key(pkey, reinterpret_cast<uint8_t *>(privOut.data()), &privLen) == 1
            && EVP_PKEY_get_raw_public_key(pkey, reinterpret_cast<uint8_t *>(pubOut.data()), &pubLen) == 1
            && privLen == 32 && pubLen == 32) {
            ok = true;
        }
    }
    if (pkey)
        EVP_PKEY_free(pkey);
    EVP_PKEY_CTX_free(pctx);
    return ok;
}

QByteArray CryptoSession::x25519Shared(const QByteArray &myPriv, const QByteArray &peerPub)
{
    if (myPriv.size() != 32 || peerPub.size() != 32)
        return {};
    EVP_PKEY *priv = EVP_PKEY_new_raw_private_key(
        EVP_PKEY_X25519, nullptr, reinterpret_cast<const uint8_t *>(myPriv.constData()), 32);
    EVP_PKEY *pub = EVP_PKEY_new_raw_public_key(
        EVP_PKEY_X25519, nullptr, reinterpret_cast<const uint8_t *>(peerPub.constData()), 32);
    QByteArray secret;
    if (priv && pub) {
        EVP_PKEY_CTX *ctx = EVP_PKEY_CTX_new(priv, nullptr);
        if (ctx) {
            size_t len = 32;
            secret.resize(32);
            if (EVP_PKEY_derive_init(ctx) != 1
                || EVP_PKEY_derive_set_peer(ctx, pub) != 1
                || EVP_PKEY_derive(ctx, reinterpret_cast<uint8_t *>(secret.data()), &len) != 1
                || len != 32) {
                secret.clear();
            } else {
                // RFC 7748: reject low-order points yielding an all-zero shared secret.
                uint8_t acc = 0;
                for (int i = 0; i < 32; ++i)
                    acc |= uint8_t(secret[i]);
                if (acc == 0) {
                    OPENSSL_cleanse(secret.data(), size_t(secret.size()));
                    secret.clear();
                }
            }
            EVP_PKEY_CTX_free(ctx);
        }
    }
    if (priv) EVP_PKEY_free(priv);
    if (pub) EVP_PKEY_free(pub);
    return secret;
}

QByteArray CryptoSession::sha256(const QByteArray &data)
{
    QByteArray out(SHA256_DIGEST_LENGTH, '\0');
    SHA256(reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()),
           reinterpret_cast<uint8_t *>(out.data()));
    return out;
}

QByteArray CryptoSession::hmacSha256(const QByteArray &key, const QByteArray &data)
{
    QByteArray out(32, '\0');
    unsigned int outLen = 0;
    HMAC(EVP_sha256(), key.constData(), key.size(),
         reinterpret_cast<const uint8_t *>(data.constData()), size_t(data.size()),
         reinterpret_cast<uint8_t *>(out.data()), &outLen);
    out.resize(int(outLen));
    return out;
}

bool CryptoSession::constantTimeEqual(const uint8_t *a, const uint8_t *b, size_t n)
{
    if (!a || !b)
        return false;
    uint8_t diff = 0;
    for (size_t i = 0; i < n; ++i)
        diff |= uint8_t(a[i] ^ b[i]);
    return diff == 0;
}

QByteArray CryptoSession::computeAuthHelloMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub) const
{
    const QByteArray ssStatic = x25519Shared(m_staticPriv, peerStaticPub);
    if (ssStatic.size() != 32)
        return {};
    const QByteArray msg = QByteArrayLiteral("PopkaLink-AuthHello-v2") + peerStaticPub + m_staticPub + peerEphPub;
    return hmacSha256(ssStatic, msg).left(16);
}

QByteArray CryptoSession::computeAuthReplyMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                              const QByteArray &myEphPub) const
{
    const QByteArray ssStatic = x25519Shared(m_staticPriv, peerStaticPub);
    const QByteArray ssEph = x25519Shared(m_myEphPriv, peerEphPub);
    if (ssStatic.size() != 32 || ssEph.size() != 32)
        return {};
    const QByteArray msg = QByteArrayLiteral("PopkaLink-AuthReply-v2") + peerStaticPub + m_staticPub + peerEphPub + myEphPub;
    return hmacSha256(ssStatic + ssEph, msg).left(16);
}

QByteArray CryptoSession::computePairDoneMac(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                             const QByteArray &commitHash) const
{
    const QByteArray ssStatic = x25519Shared(m_staticPriv, peerStaticPub);
    const QByteArray ssEph = x25519Shared(m_myEphPriv, peerEphPub);
    if (ssStatic.size() != 32 || ssEph.size() != 32)
        return {};
    const QByteArray msg = QByteArrayLiteral("PopkaLink-PairDone-v2") + commitHash;
    return hmacSha256(ssStatic + ssEph, msg).left(16);
}

QByteArray CryptoSession::hkdfSha256(const QByteArray &ikm, const QByteArray &salt,
                                     const QByteArray &info, size_t outLen)
{
    QByteArray realSalt = salt.isEmpty() ? QByteArray(32, '\0') : salt;
    uint8_t prk[32];
    unsigned int prkLen = 0;
    HMAC(EVP_sha256(), realSalt.constData(), realSalt.size(),
         reinterpret_cast<const uint8_t *>(ikm.constData()), size_t(ikm.size()), prk, &prkLen);

    QByteArray okm;
    okm.reserve(int(outLen));
    QByteArray prev;
    uint8_t counter = 1;
    while (size_t(okm.size()) < outLen) {
        QByteArray msg = prev + info + QByteArray(1, char(counter++));
        uint8_t block[32];
        unsigned int blen = 0;
        HMAC(EVP_sha256(), prk, int(prkLen),
             reinterpret_cast<const uint8_t *>(msg.constData()), size_t(msg.size()), block, &blen);
        prev = QByteArray(reinterpret_cast<const char *>(block), int(blen));
        okm.append(prev);
    }
    okm.truncate(int(outLen));
    return okm;
}

bool CryptoSession::loadOrCreateIdentity(const QString &configPath)
{
    m_configPath = configPath;
    m_trustedPeers.clear();
    QFile f(configPath);
    if (f.open(QIODevice::ReadOnly)) {
        const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
        const QByteArray priv = QByteArray::fromHex(obj.value(QStringLiteral("priv")).toString().toLatin1());
        const QByteArray pub = QByteArray::fromHex(obj.value(QStringLiteral("pub")).toString().toLatin1());
        if (priv.size() == 32 && pub.size() == 32) {
            m_staticPriv = priv;
            m_staticPub = pub;
        }
        const QJsonArray peers = obj.value(QStringLiteral("trusted")).toArray();
        for (const auto &v : peers) {
            const QByteArray p = QByteArray::fromHex(v.toObject().value(QStringLiteral("pub")).toString().toLatin1());
            if (p.size() == 32)
                m_trustedPeers.insert(p);
        }
    }
    if (m_staticPriv.size() != 32 || m_staticPub.size() != 32) {
        if (!generateX25519(m_staticPriv, m_staticPub))
            return false;
        saveConfig();
    }
    return true;
}

bool CryptoSession::saveConfig() const
{
    if (m_configPath.isEmpty())
        return false;
    QDir().mkpath(QFileInfo(m_configPath).absolutePath());
    QJsonArray peers;
    for (const QByteArray &p : m_trustedPeers) {
        QJsonObject po;
        po.insert(QStringLiteral("pub"), QString::fromLatin1(p.toHex()));
        peers.append(po);
    }
    QJsonObject obj;
    obj.insert(QStringLiteral("priv"), QString::fromLatin1(m_staticPriv.toHex()));
    obj.insert(QStringLiteral("pub"), QString::fromLatin1(m_staticPub.toHex()));
    obj.insert(QStringLiteral("trusted"), peers);

    QFile f(m_configPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    f.write(QJsonDocument(obj).toJson(QJsonDocument::Indented));
    return true;
}

bool CryptoSession::isPeerTrusted(const QByteArray &peerStaticPub) const
{
    return peerStaticPub.size() == 32 && m_trustedPeers.contains(peerStaticPub);
}

void CryptoSession::trustPeer(const QByteArray &peerStaticPub, const QString &)
{
    if (peerStaticPub.size() == 32) {
        m_trustedPeers.insert(peerStaticPub);
        saveConfig();
    }
}

QByteArray CryptoSession::beginPairing(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                       QString *outSixDigitCode, QByteArray *outCommitHash)
{
    if (!generateX25519(m_myEphPriv, m_myEphPub))
        return {};
    const QByteArray transcript = QByteArrayLiteral("PopkaLink-Pair-v1") + peerStaticPub + m_staticPub + peerEphPub + m_myEphPub;
    const QByteArray digest = sha256(transcript);
    if (outCommitHash)
        *outCommitHash = digest;
    if (outSixDigitCode) {
        const uint32_t code = rd32(reinterpret_cast<const uint8_t *>(digest.constData())) % 1000000u;
        *outSixDigitCode = QString::asprintf("%06u", code);
    }
    return m_myEphPub;
}

bool CryptoSession::finalizeSession(const QByteArray &peerStaticPub, const QByteArray &peerEphPub,
                                    bool initiator, QByteArray *outMyEphPub)
{
    if (m_myEphPriv.size() != 32 || m_myEphPub.size() != 32) {
        if (!generateX25519(m_myEphPriv, m_myEphPub))
            return false;
    }
    if (outMyEphPub)
        *outMyEphPub = m_myEphPub;

    const QByteArray ssStatic = x25519Shared(m_staticPriv, peerStaticPub);
    const QByteArray ssEph = x25519Shared(m_myEphPriv, peerEphPub);
    if (ssStatic.size() != 32 || ssEph.size() != 32)
        return false;

    const QByteArray ikm = ssStatic + ssEph;
    const QByteArray salt = initiator
        ? (m_staticPub + peerStaticPub + m_myEphPub + peerEphPub)
        : (peerStaticPub + m_staticPub + peerEphPub + m_myEphPub);

    const QByteArray keyMat = hkdfSha256(ikm, salt, QByteArrayLiteral("PopkaLink-Keys-v1"), 72);
    if (keyMat.size() != 72)
        return false;

    // 0..31: host->tablet key, 32..63: tablet->host key, 64..67: h2t nonce prefix, 68..71: t2h nonce prefix
    if (initiator) {
        std::memcpy(m_txKey.data(), keyMat.constData() + 0, 32);
        std::memcpy(m_rxKey.data(), keyMat.constData() + 32, 32);
        std::memcpy(m_txNoncePrefix.data(), keyMat.constData() + 64, 4);
        std::memcpy(m_rxNoncePrefix.data(), keyMat.constData() + 68, 4);
    } else {
        std::memcpy(m_rxKey.data(), keyMat.constData() + 0, 32);
        std::memcpy(m_txKey.data(), keyMat.constData() + 32, 32);
        std::memcpy(m_rxNoncePrefix.data(), keyMat.constData() + 64, 4);
        std::memcpy(m_txNoncePrefix.data(), keyMat.constData() + 68, 4);
    }

    m_txSeq = 1;
    m_rxMaxSeq = 0;
    m_replayBitmap.fill(0);
    m_ready = true;
    return true;
}

void CryptoSession::clearEphemeral()
{
    if (!m_myEphPriv.isEmpty())
        OPENSSL_cleanse(m_myEphPriv.data(), size_t(m_myEphPriv.size()));
    m_myEphPriv.clear();
    m_myEphPub.clear();
}

void CryptoSession::resetSession()
{
    m_ready = false;
    if (!m_myEphPriv.isEmpty())
        OPENSSL_cleanse(m_myEphPriv.data(), size_t(m_myEphPriv.size()));
    m_myEphPriv.clear();
    m_myEphPub.clear();
    OPENSSL_cleanse(m_txKey.data(), m_txKey.size());
    OPENSSL_cleanse(m_rxKey.data(), m_rxKey.size());
    m_rxMaxSeq = 0;
    m_replayBitmap.fill(0);
}

bool CryptoSession::checkAndAdvanceReplay(uint64_t seq)
{
    if (seq == 0)
        return false;
    if (seq > m_rxMaxSeq) {
        const uint64_t shift = seq - m_rxMaxSeq;
        if (shift >= 1024) {
            m_replayBitmap.fill(0);
        } else {
            // Сдвиг 1024-битного окна вправо на shift бит
            const size_t wordShift = size_t(shift / 64);
            const unsigned bitShift = unsigned(shift % 64);
            for (int i = 15; i >= 0; --i) {
                uint64_t v = 0;
                if (i >= int(wordShift)) {
                    v = m_replayBitmap[size_t(i) - wordShift] << bitShift;
                    if (bitShift > 0 && i > int(wordShift))
                        v |= m_replayBitmap[size_t(i) - wordShift - 1] >> (64 - bitShift);
                }
                m_replayBitmap[size_t(i)] = v;
            }
        }
        m_rxMaxSeq = seq;
        m_replayBitmap[0] |= 1ULL;
        return true;
    }
    const uint64_t diff = m_rxMaxSeq - seq;
    if (diff >= 1024)
        return false;
    const size_t word = size_t(diff / 64);
    const uint64_t mask = 1ULL << (diff % 64);
    if (m_replayBitmap[word] & mask)
        return false;
    m_replayBitmap[word] |= mask;
    return true;
}

QByteArray CryptoSession::encryptPacket(const QByteArray &plain)
{
    if (!m_ready || plain.isEmpty())
        return {};
    const uint64_t seq = m_txSeq++;
    uint8_t nonce[12];
    std::memcpy(nonce, m_txNoncePrefix.data(), 4);
    wr64(nonce + 4, seq);

    QByteArray out(1 + 8 + plain.size() + 16, Qt::Uninitialized);
    auto *dst = reinterpret_cast<uint8_t *>(out.data());
    dst[0] = kEncMagic;
    wr64(dst + 1, seq);

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int len = 0, finLen = 0;
    bool ok = ctx
        && EVP_EncryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1
        && EVP_EncryptInit_ex(ctx, nullptr, nullptr, m_txKey.data(), nonce) == 1
        && EVP_EncryptUpdate(ctx, nullptr, &len, dst, 9) == 1
        && EVP_EncryptUpdate(ctx, dst + 9, &len, reinterpret_cast<const uint8_t *>(plain.constData()), plain.size()) == 1
        && EVP_EncryptFinal_ex(ctx, dst + 9 + len, &finLen) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_GET_TAG, 16, dst + 9 + len + finLen) == 1;
    if (ctx)
        EVP_CIPHER_CTX_free(ctx);
    return ok ? out : QByteArray();
}

bool CryptoSession::decryptPacket(const QByteArray &wire, QByteArray &plainOut)
{
    if (!m_ready || wire.size() < 1 + 8 + 1 + 16)
        return false;
    const auto *src = reinterpret_cast<const uint8_t *>(wire.constData());
    if (src[0] != kEncMagic)
        return false;
    const uint64_t seq = rd64(src + 1);
    // Быстрая проверка границ до расшифровки (окно обновим только после успешной проверки GCM-тега!)
    if (seq == 0 || (seq <= m_rxMaxSeq && (m_rxMaxSeq - seq) >= 1024))
        return false;

    uint8_t nonce[12];
    std::memcpy(nonce, m_rxNoncePrefix.data(), 4);
    wr64(nonce + 4, seq);

    const int ctLen = wire.size() - 9 - 16;
    plainOut.resize(ctLen);

    EVP_CIPHER_CTX *ctx = EVP_CIPHER_CTX_new();
    int len = 0, finLen = 0;
    bool ok = ctx
        && EVP_DecryptInit_ex(ctx, EVP_aes_256_gcm(), nullptr, nullptr, nullptr) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_IVLEN, 12, nullptr) == 1
        && EVP_DecryptInit_ex(ctx, nullptr, nullptr, m_rxKey.data(), nonce) == 1
        && EVP_DecryptUpdate(ctx, nullptr, &len, src, 9) == 1
        && EVP_DecryptUpdate(ctx, reinterpret_cast<uint8_t *>(plainOut.data()), &len, src + 9, ctLen) == 1
        && EVP_CIPHER_CTX_ctrl(ctx, EVP_CTRL_GCM_SET_TAG, 16, const_cast<uint8_t *>(src + 9 + ctLen)) == 1
        && EVP_DecryptFinal_ex(ctx, reinterpret_cast<uint8_t *>(plainOut.data()) + len, &finLen) == 1;
    if (ctx)
        EVP_CIPHER_CTX_free(ctx);
    if (!ok) {
        plainOut.clear();
        return false;
    }
    plainOut.resize(len + finLen);
    return checkAndAdvanceReplay(seq);
}

} // namespace popkalink
