// Двойной транспорт PopkaLink на Windows:
//   - USB: авто `adb forward tcp:47201 tcp:47201` + TCP 127.0.0.1:47201 (строго без CDC-NCM!),
//   - Wi-Fi: UDP порт 47200 с X25519 + AES-256-GCM, 6-значным пейрингом, чанкингом 1180 Б и 64-кадровым NACK-буфером,
//   - Бесшовный failover USB <-> Wi-Fi на лету.
#pragma once

#include "crypto.h"
#include "proto.h"

#include <winsock2.h>
#include <ws2tcpip.h>

#include <atomic>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace popkalink {

class DualTransport {
public:
    using MsgHandler = std::function<void(uint8_t type, const uint8_t *body, size_t len)>;
    using PairCodeHandler = std::function<void(const std::string &sixDigitCode)>;
    using StateHandler = std::function<void(bool connected, const std::string &route)>;

    DualTransport();
    ~DualTransport();

    bool start(const std::string &wifiHost, const std::string &adbPath, const std::string &keysPath,
               MsgHandler onMsg, PairCodeHandler onPairCode, StateHandler onState = {});
    void stop();

    void triggerPairing();
    bool isUsbConnected() const { return m_usbConnected.load(std::memory_order_relaxed); }
    bool isUdpConnected() const { return m_udpConnected.load(std::memory_order_relaxed); }
    bool isConnected() const { return isUsbConnected() || isUdpConnected(); }
    std::string activeRoute() const;

    void sendControl(uint8_t type, const uint8_t *body, size_t len);
    void sendVideoFrame(uint32_t frameId, uint64_t captureUs, uint8_t flags,
                        const uint8_t *data, size_t len);

private:
    struct CachedFrame {
        uint32_t frameId = 0;
        std::vector<std::vector<uint8_t>> chunks; // уже собранные полезные тела VideoChunk (без байта типа)
    };

    void usbLoop();
    void udpLoop();
    bool setupAdbForward();
    bool sendTcpRaw(const uint8_t *plain, size_t len);
    void sendUdpEncrypted(const uint8_t *plain, size_t len);
    void sendUdpPlain(uint8_t type, const uint8_t *body, size_t len);
    void handleNack(const uint8_t *body, size_t len);
    void sendAuthHello();
    void notifyState();

    std::string m_wifiHost;
    std::string m_adbPath;
    WinCryptoSession m_crypto;
    MsgHandler m_onMsg;
    PairCodeHandler m_onPairCode;
    StateHandler m_onState;

    std::atomic<bool> m_running{false};
    std::atomic<bool> m_usbConnected{false};
    std::atomic<bool> m_udpConnected{false};
    std::atomic<bool> m_pairRequested{false};
    bool m_pairingActive = false;
    uint64_t m_pairingStartMs = 0;
    bool m_pendingCommitValid = false;
    std::array<uint8_t, 32> m_pendingCommit{};
    uint64_t m_lastUdpRxMs = 0;

    SOCKET m_usbSock = INVALID_SOCKET;
    SOCKET m_udpSock = INVALID_SOCKET;
    sockaddr_in m_udpPeer{};
    std::mutex m_usbSendMutex;
    std::mutex m_udpSendMutex;
    std::mutex m_msgMutex;

    std::mutex m_histMutex;
    std::deque<CachedFrame> m_frameHist;

    std::array<uint8_t, 32> m_pendingPeerStatic{};
    std::array<uint8_t, 32> m_pendingPeerEph{};

    std::thread m_usbThread;
    std::thread m_udpThread;
};

} // namespace popkalink
