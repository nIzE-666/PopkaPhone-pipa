#include "transport.h"

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace popkalink {

DualTransport::DualTransport() {
    WSADATA wsa{};
    WSAStartup(MAKEWORD(2, 2), &wsa);
}

DualTransport::~DualTransport() {
    stop();
    WSACleanup();
}

std::string DualTransport::activeRoute() const {
    if (isUsbConnected() && isUdpConnected()) return "USB+WiFi";
    if (isUsbConnected()) return "USB";
    if (isUdpConnected()) return "WiFi";
    return "disconnected";
}

bool DualTransport::start(const std::string &wifiHost, const std::string &adbPath, const std::string &keysPath,
                          MsgHandler onMsg, PairCodeHandler onPairCode, StateHandler onState) {
    stop();
    m_wifiHost = wifiHost;
    m_adbPath = adbPath.empty() ? "C:\\adb\\adb.exe" : adbPath;
    m_onMsg = std::move(onMsg);
    m_onPairCode = std::move(onPairCode);
    m_onState = std::move(onState);
    m_crypto.loadOrCreateIdentity(keysPath);

    m_running.store(true);
    m_usbThread = std::thread([this] { usbLoop(); });
    if (!m_wifiHost.empty())
        m_udpThread = std::thread([this] { udpLoop(); });
    return true;
}

void DualTransport::notifyState() {
    if (m_onState)
        m_onState(isConnected(), activeRoute());
}

void DualTransport::stop() {
    if (!m_running.exchange(false))
        return;
    {
        std::lock_guard<std::mutex> g(m_usbSendMutex);
        if (m_usbSock != INVALID_SOCKET) { closesocket(m_usbSock); m_usbSock = INVALID_SOCKET; }
    }
    {
        std::lock_guard<std::mutex> g(m_udpSendMutex);
        if (m_udpSock != INVALID_SOCKET) { closesocket(m_udpSock); m_udpSock = INVALID_SOCKET; }
    }
    if (m_usbThread.joinable()) m_usbThread.join();
    if (m_udpThread.joinable()) m_udpThread.join();
    m_usbConnected.store(false);
    m_udpConnected.store(false);
}

void DualTransport::triggerPairing() {
    m_pairRequested.store(true);
}

bool DualTransport::setupAdbForward() {
    std::string cmd = "\"" + m_adbPath + "\" forward tcp:47201 tcp:47201";
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessA(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        // Пробуем adb из PATH
        std::string fallback = "adb forward tcp:47201 tcp:47201";
        if (!CreateProcessA(nullptr, fallback.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
            return false;
    }
    // Прерываемое ожидание до 8 с, чтобы stop() не зависал при выходе приложения.
    DWORD waited = 0;
    while (waited < 8000) {
        DWORD w = WaitForSingleObject(pi.hProcess, 100);
        if (w == WAIT_OBJECT_0) break;
        if (!m_running.load(std::memory_order_relaxed)) {
            TerminateProcess(pi.hProcess, 1);
            break;
        }
        waited += 100;
    }
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
    return code == 0;
}

void DualTransport::usbLoop() {
    while (m_running.load(std::memory_order_relaxed)) {
        setupAdbForward();
        if (!m_running.load(std::memory_order_relaxed)) break;

        SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (s == INVALID_SOCKET) { Sleep(500); continue; }
        int one = 1;
        setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char *>(&one), sizeof(one));
        int bufSz = 1024 * 1024;
        setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&bufSz), sizeof(bufSz));
        DWORD sndTimeout = 1500;
        setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char *>(&sndTimeout), sizeof(sndTimeout));

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(kUsbPort);
        inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

        if (connect(s, reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) != 0) {
            closesocket(s);
            for (int i = 0; i < 15 && m_running.load(); ++i) Sleep(100);
            continue;
        }

        {
            std::lock_guard<std::mutex> g(m_usbSendMutex);
            m_usbSock = s;
        }
        m_usbConnected.store(true);
        notifyState();

        std::vector<uint8_t> rx;
        uint8_t tmp[16384];
        while (m_running.load(std::memory_order_relaxed)) {
            int n = recv(s, reinterpret_cast<char *>(tmp), sizeof(tmp), 0);
            if (n <= 0) break;
            rx.insert(rx.end(), tmp, tmp + n);
            size_t off = 0;
            bool framingError = false;
            while (rx.size() - off >= 4) {
                uint32_t len = rd32(rx.data() + off);
                if (len < 1 || len > kMaxTcpMessage) { framingError = true; break; }
                if (rx.size() - off < 4 + len) break;
                uint8_t type = rx[off + 4];
                if (type == Nack) {
                    handleNack(rx.data() + off + 5, len - 1);
                } else if (m_onMsg) {
                    std::lock_guard<std::mutex> mg(m_msgMutex);
                    m_onMsg(type, rx.data() + off + 5, len - 1);
                }
                off += 4 + len;
            }
            if (framingError) break;
            if (off > 0) rx.erase(rx.begin(), rx.begin() + ptrdiff_t(off));
        }

        m_usbConnected.store(false);
        {
            std::lock_guard<std::mutex> g(m_usbSendMutex);
            if (m_usbSock == s) {
                m_usbSock = INVALID_SOCKET;
                closesocket(s);
            }
        }
        notifyState();
        for (int i = 0; i < 10 && m_running.load(); ++i) Sleep(100);
    }
}

void DualTransport::sendAuthHello() {
    if (!m_crypto.hasTrustedPeer()) return;
    auto eph = m_crypto.beginHandshake();
    auto myStatic = m_crypto.staticPub();
    auto peerStatic = m_crypto.trustedPeerPub();
    auto mac = m_crypto.computeAuthHelloMac(peerStatic, eph);
    std::vector<uint8_t> body(80);
    std::memcpy(body.data(), myStatic.data(), 32);
    std::memcpy(body.data() + 32, eph.data(), 32);
    std::memcpy(body.data() + 64, mac.data(), 16);
    sendUdpPlain(AuthHello, body.data(), body.size());
}

void DualTransport::udpLoop() {
    SOCKET s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (s == INVALID_SOCKET) return;

    // Обязательный bind к INADDR_ANY:0 — иначе recvfrom() до первого sendto() крутит 100% CPU с WSAEINVAL!
    sockaddr_in local{};
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = INADDR_ANY;
    local.sin_port = 0;
    if (bind(s, reinterpret_cast<sockaddr *>(&local), sizeof(local)) != 0) {
        closesocket(s);
        return;
    }

    int bufSz = 2 * 1024 * 1024;
    setsockopt(s, SOL_SOCKET, SO_SNDBUF, reinterpret_cast<const char *>(&bufSz), sizeof(bufSz));
    setsockopt(s, SOL_SOCKET, SO_RCVBUF, reinterpret_cast<const char *>(&bufSz), sizeof(bufSz));
    DWORD timeoutMs = 150;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char *>(&timeoutMs), sizeof(timeoutMs));

    std::memset(&m_udpPeer, 0, sizeof(m_udpPeer));
    m_udpPeer.sin_family = AF_INET;
    m_udpPeer.sin_port = htons(kUdpPort);
    inet_pton(AF_INET, m_wifiHost.c_str(), &m_udpPeer.sin_addr);

    {
        std::lock_guard<std::mutex> g(m_udpSendMutex);
        m_udpSock = s;
    }

    uint64_t lastAuthMs = 0;
    uint8_t buf[65536];
    while (m_running.load(std::memory_order_relaxed)) {
        uint64_t now = GetTickCount64();

        // Таймаут неактивной Wi-Fi сессии (6 с без пакетов от планшета) -> чистый реконнект.
        if (m_udpConnected.load() && m_lastUdpRxMs > 0 && now - m_lastUdpRxMs > 6000) {
            m_udpConnected.store(false);
            m_crypto.resetSession();
            notifyState();
        }
        // Таймаут незавершённого пейринга (60 с).
        if (m_pairingActive && now - m_pairingStartMs > 60000) {
            m_pairingActive = false;
            m_pendingCommitValid = false;
        }

        if (m_pairRequested.exchange(false)) {
            auto eph = m_crypto.beginPairingHandshake();
            auto myStatic = m_crypto.staticPub();
            m_pairingActive = true;
            m_pairingStartMs = now;
            m_pendingCommitValid = false;
            const std::string hostName = "popkalink-win";
            std::vector<uint8_t> body(64 + hostName.size());
            std::memcpy(body.data(), myStatic.data(), 32);
            std::memcpy(body.data() + 32, eph.data(), 32);
            std::memcpy(body.data() + 64, hostName.data(), hostName.size());
            sendUdpPlain(PairStart, body.data(), body.size());
        } else if (!m_pairingActive && !m_udpConnected.load() && m_crypto.hasTrustedPeer() && now - lastAuthMs > 1500) {
            lastAuthMs = now;
            sendAuthHello();
        }

        sockaddr_in from{};
        int fromLen = sizeof(from);
        int n = recvfrom(s, reinterpret_cast<char *>(buf), sizeof(buf), 0,
                         reinterpret_cast<sockaddr *>(&from), &fromLen);
        if (n <= 0) {
            int err = WSAGetLastError();
            if (err != WSAETIMEDOUT && err != WSAECONNRESET)
                Sleep(20);
            continue;
        }

        uint8_t first = buf[0];
        if (first == kEncMagic) {
            std::vector<uint8_t> plain;
            if (!m_crypto.decryptPacket(buf, size_t(n), plain) || plain.empty())
                continue;
            m_lastUdpRxMs = GetTickCount64();
            uint8_t type = plain[0];
            if (type == Nack) {
                handleNack(plain.data() + 1, plain.size() - 1);
            } else if (m_onMsg) {
                std::lock_guard<std::mutex> mg(m_msgMutex);
                m_onMsg(type, plain.data() + 1, plain.size() - 1);
            }
            continue;
        }

        // Открытые пакеты рукопожатия принимаем только с настроенного IP планшета!
        if (from.sin_addr.s_addr != m_udpPeer.sin_addr.s_addr)
            continue;

        if (first == PairCommit && m_pairingActive && n >= 1 + 96) {
            std::array<uint8_t, 32> peerStatic{}, peerEph{};
            std::memcpy(peerStatic.data(), buf + 1, 32);
            std::memcpy(peerEph.data(), buf + 33, 32);
            auto expectedCommit = m_crypto.computePairCommit(peerStatic, peerEph);
            if (!WinCryptoSession::constantTimeEqual(expectedCommit.data(), buf + 65, 32))
                continue;
            m_pendingPeerStatic = peerStatic;
            m_pendingPeerEph = peerEph;
            m_pendingCommit = expectedCommit;
            m_pendingCommitValid = true;
            std::string code = m_crypto.computeSixDigitCode(m_pendingPeerStatic, m_pendingPeerEph);
            if (m_onPairCode) m_onPairCode(code);
        } else if (first == PairConfirm && m_pairingActive && n >= 2 && buf[1] == 0) {
            // Планшет отклонил сопряжение — немедленно завершаем режим пейринга.
            m_pairingActive = false;
            m_pendingCommitValid = false;
        } else if (first == PairDone && m_pairingActive && m_pendingCommitValid && n >= 1 + 17 && buf[1] == 1) {
            if (!m_crypto.verifyPairDoneMac(m_pendingPeerStatic, m_pendingPeerEph, m_pendingCommit, buf + 2))
                continue;
            m_pairingActive = false;
            m_pendingCommitValid = false;
            m_crypto.setTrustedPeer(m_pendingPeerStatic);
            if (m_crypto.finalizePairingInitiator(m_pendingPeerStatic, m_pendingPeerEph)) {
                m_lastUdpRxMs = GetTickCount64();
                m_udpConnected.store(true);
                notifyState();
            }
        } else if (first == AuthReply && !m_pairingActive && !m_udpConnected.load()
                   && m_crypto.awaitingAuthReply() && n >= 1 + 80) {
            std::array<uint8_t, 32> peerStatic{}, peerEph{};
            std::memcpy(peerStatic.data(), buf + 1, 32);
            std::memcpy(peerEph.data(), buf + 33, 32);
            if (m_crypto.hasTrustedPeer() && peerStatic == m_crypto.trustedPeerPub()
                && m_crypto.verifyAuthReplyMac(peerStatic, peerEph, buf + 65)) {
                if (m_crypto.finalizeInitiator(peerStatic, peerEph)) {
                    m_lastUdpRxMs = GetTickCount64();
                    m_udpConnected.store(true);
                    notifyState();
                }
            }
        }
    }

    m_udpConnected.store(false);
    {
        std::lock_guard<std::mutex> g(m_udpSendMutex);
        if (m_udpSock == s) {
            m_udpSock = INVALID_SOCKET;
            closesocket(s);
        }
    }
    notifyState();
}

bool DualTransport::sendTcpRaw(const uint8_t *plain, size_t len) {
    std::lock_guard<std::mutex> g(m_usbSendMutex);
    if (m_usbSock == INVALID_SOCKET) return false;
    auto sendAll = [&](const uint8_t *ptr, size_t total) -> bool {
        size_t sent = 0;
        while (sent < total) {
            int n = send(m_usbSock, reinterpret_cast<const char *>(ptr + sent), int(total - sent), 0);
            if (n <= 0) return false;
            sent += size_t(n);
        }
        return true;
    };
    uint8_t hdr[4];
    wr32(hdr, uint32_t(len));
    if (!sendAll(hdr, 4) || !sendAll(plain, len)) {
        // При частичной отправке немедленно рвём TCP-сокет, чтобы не рассинхронизировать фрейминг!
        shutdown(m_usbSock, SD_BOTH);
        m_usbConnected.store(false);
        return false;
    }
    return true;
}

void DualTransport::sendUdpPlain(uint8_t type, const uint8_t *body, size_t len) {
    std::vector<uint8_t> pkt(1 + len);
    pkt[0] = type;
    if (len > 0 && body) std::memcpy(pkt.data() + 1, body, len);
    std::lock_guard<std::mutex> g(m_udpSendMutex);
    if (m_udpSock != INVALID_SOCKET)
        sendto(m_udpSock, reinterpret_cast<const char *>(pkt.data()), int(pkt.size()), 0,
               reinterpret_cast<const sockaddr *>(&m_udpPeer), sizeof(m_udpPeer));
}

void DualTransport::sendUdpEncrypted(const uint8_t *plain, size_t len) {
    std::lock_guard<std::mutex> g(m_udpSendMutex);
    if (m_udpSock == INVALID_SOCKET || !m_crypto.ready()) return;
    auto enc = m_crypto.encryptPacket(plain, len);
    if (!enc.empty())
        sendto(m_udpSock, reinterpret_cast<const char *>(enc.data()), int(enc.size()), 0,
               reinterpret_cast<const sockaddr *>(&m_udpPeer), sizeof(m_udpPeer));
}

void DualTransport::sendControl(uint8_t type, const uint8_t *body, size_t len) {
    std::vector<uint8_t> plain(1 + len);
    plain[0] = type;
    if (len > 0 && body) std::memcpy(plain.data() + 1, body, len);
    if (isUsbConnected() && sendTcpRaw(plain.data(), plain.size()))
        return;
    if (isUdpConnected())
        sendUdpEncrypted(plain.data(), plain.size());
}

void DualTransport::sendVideoFrame(uint32_t frameId, uint64_t captureUs, uint8_t flags,
                                   const uint8_t *data, size_t len) {
    if (!data || len == 0) return;

    // 1. По USB (adb forward TCP) шлём весь кадр одним куском — ноль потерь, минимальный оверхед!
    if (isUsbConnected()) {
        std::vector<uint8_t> pkt(1 + 17 + len);
        pkt[0] = VideoChunk;
        wr32(pkt.data() + 1, frameId);
        wr16(pkt.data() + 5, 0);
        wr16(pkt.data() + 7, 1);
        wr64(pkt.data() + 9, captureUs);
        pkt[17] = flags;
        std::memcpy(pkt.data() + 18, data, len);
        if (sendTcpRaw(pkt.data(), pkt.size()))
            return;
    }

    // 2. По Wi-Fi UDP режем на чанки по 1180 Б + сохраняем в 64-кадровый буфер для NACK-переотправки!
    if (!isUdpConnected()) return;
    const uint16_t cnt = uint16_t((len + kMaxChunkPayload - 1) / kMaxChunkPayload);
    CachedFrame cf;
    cf.frameId = frameId;
    cf.chunks.reserve(cnt);

    for (uint16_t i = 0; i < cnt; ++i) {
        const size_t off = size_t(i) * kMaxChunkPayload;
        const size_t n = std::min<size_t>(kMaxChunkPayload, len - off);
        std::vector<uint8_t> pkt(1 + 17 + n);
        pkt[0] = VideoChunk;
        wr32(pkt.data() + 1, frameId);
        wr16(pkt.data() + 5, i);
        wr16(pkt.data() + 7, cnt);
        wr64(pkt.data() + 9, captureUs);
        pkt[17] = flags;
        std::memcpy(pkt.data() + 18, data + off, n);
        sendUdpEncrypted(pkt.data(), pkt.size());
        cf.chunks.push_back(std::move(pkt));
    }

    std::lock_guard<std::mutex> g(m_histMutex);
    m_frameHist.push_back(std::move(cf));
    while (int(m_frameHist.size()) > kFrameHistory)
        m_frameHist.pop_front();
}

void DualTransport::handleNack(const uint8_t *body, size_t len) {
    if (len < 6) return;
    const uint32_t frameId = rd32(body + 0);
    const uint16_t rcnt = std::min<uint16_t>(rd16(body + 4), 64);
    if (len < 6 + size_t(rcnt) * 4) return;

    std::vector<std::vector<uint8_t>> toResend;
    constexpr size_t kMaxResendPerNack = 64;
    {
        std::lock_guard<std::mutex> g(m_histMutex);
        for (const auto &f : m_frameHist) {
            if (f.frameId != frameId) continue;
            std::vector<bool> seen(f.chunks.size(), false);
            for (uint16_t r = 0; r < rcnt && toResend.size() < kMaxResendPerNack; ++r) {
                uint16_t start = rd16(body + 6 + r * 4);
                uint16_t count = rd16(body + 8 + r * 4);
                for (uint16_t k = 0; k < count && toResend.size() < kMaxResendPerNack; ++k) {
                    size_t idx = size_t(start) + k;
                    if (idx < f.chunks.size() && !seen[idx]) {
                        seen[idx] = true;
                        toResend.push_back(f.chunks[idx]);
                    }
                }
            }
            break;
        }
    }
    for (const auto &pkt : toResend)
        sendUdpEncrypted(pkt.data(), pkt.size());
}

} // namespace popkalink
