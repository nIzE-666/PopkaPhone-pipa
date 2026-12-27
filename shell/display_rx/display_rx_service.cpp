#include "display_rx_service.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <algorithm>
#include <chrono>
#include <cstring>

Q_DECLARE_LOGGING_CATEGORY(lcDisplayRx)

namespace popkalink {

uint64_t DisplayRxService::nowNs()
{
    return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                        std::chrono::steady_clock::now().time_since_epoch())
                        .count());
}

uint64_t DisplayRxService::nowMs()
{
    return nowNs() / 1000000ULL;
}

DisplayRxService::DisplayRxService(QObject *parent)
    : QObject(parent)
{
    const QString cfg = QStandardPaths::writableLocation(QStandardPaths::ConfigLocation)
                        + QStringLiteral("/naomi/popkalink_keys.json");
    m_crypto.loadOrCreateIdentity(cfg);

    connect(&m_tcpServer, &QTcpServer::newConnection, this, &DisplayRxService::onUsbNewConnection);
    connect(&m_udpSocket, &QUdpSocket::readyRead, this, &DisplayRxService::onUdpReadyRead);

    connect(&m_decoder, &DisplayDecoder::formatChanged, this, &DisplayRxService::statsChanged);
    connect(&m_decoder, &DisplayDecoder::decoderError, this, [this](const QString &err) {
        qCWarning(lcDisplayRx, "ошибка декодера: %s", qPrintable(err));
        if (m_movieActive) {
            m_movieActive = false;
            m_streamConfigured = false;
            emit stateChanged();
            return;
        }
        m_streamConfigured = false;
        m_waitingKey = true;
        const uint64_t now = nowMs();
        if (connected() && !m_decoderRestartPending && (now - m_lastDecoderRestartMs >= 1000)) {
            m_lastDecoderRestartMs = now;
            m_decoderRestartPending = true;
            QTimer::singleShot(200, this, [this] {
                m_decoderRestartPending = false;
                if (!m_active || m_movieActive || !connected())
                    return;
                resetStreamCounters();
                m_waitingKey = true;
                m_lastStartAttemptMs = nowMs();
                m_streamConfigured = m_decoder.startStream(m_streamHevc, m_streamFullRange);
                sendRecover(true);
            });
        }
    });
    connect(&m_decoder, &DisplayDecoder::movieStateChanged, this, [this](int state, qint64 mediaUs, const QString &text) {
        QByteArray b;
        const QByteArray u8 = text.toUtf8();
        b.resize(4 + 1 + 8 + u8.size());
        auto *p = reinterpret_cast<uint8_t *>(b.data());
        wr32(p, m_movieSid);
        p[4] = uint8_t(state);
        wr64(p + 5, uint64_t(mediaUs));
        if (!u8.isEmpty())
            std::memcpy(p + 13, u8.constData(), size_t(u8.size()));
        sendPacket(MovieState, b);
    });

    // Статистика FPS, RTT и таймаут неактивного Wi-Fi маршрута
    m_statsTimer.setInterval(1000);
    connect(&m_statsTimer, &QTimer::timeout, this, [this] {
        m_fps = double(m_framesInWindow);
        m_framesInWindow = 0;
        if (m_chunksRecv + m_chunksNacked > 0)
            m_lossPercent = 100.0 * double(m_chunksNacked) / double(m_chunksRecv + m_chunksNacked);
        else
            m_lossPercent = 0.0;
        m_chunksRecv = 0;
        m_chunksNacked = 0;

        if (m_udpConnected && (nowMs() - m_lastUdpRxMs > 5000)) {
            m_udpConnected = false;
            m_crypto.resetSession();
            m_statusText = m_usbClient ? QStringLiteral("Подключено по USB (adb)") : QStringLiteral("Ожидание ПК…");
            if (!connected()) {
                m_decoder.stop();
                m_streamConfigured = false;
                m_decoderRestartPending = false;
                m_lastStartAttemptMs = 0;
                m_movieActive = false;
                m_hostSleeping = false;
                resetStreamCounters();
            }
            emit stateChanged();
        }
        // Шлём Ping отдельно по КАЖДОМУ активному маршруту (USB и Wi-Fi), чтобы в режиме USB+Wi-Fi
        // Wi-Fi keepalive не умирал по 6-секундному таймауту хоста.
        if (m_usbClient && m_usbClient->state() == QAbstractSocket::ConnectedState) {
            QByteArray b(8, Qt::Uninitialized);
            wr64(reinterpret_cast<uint8_t *>(b.data()), nowNs());
            sendPacket(Ping, b, true);
        }
        if (m_udpConnected) {
            QByteArray b(8, Qt::Uninitialized);
            wr64(reinterpret_cast<uint8_t *>(b.data()), nowNs());
            sendPacket(Ping, b, false);
        }
        emit statsChanged();
    });

    // Быстрый таймер выборочного NACK (раз в 8 мс — мгновенный дозапрос пропавших Wi-Fi чанков!)
    m_nackTimer.setInterval(8);
    connect(&m_nackTimer, &QTimer::timeout, this, &DisplayRxService::checkStalledFrames);
}

DisplayRxService::~DisplayRxService()
{
    stop();
}

void DisplayRxService::start()
{
    if (m_active)
        return;
    // USB-маршрут: слушаем строго 127.0.0.1:47201 (Windows подключается через `adb forward tcp:47201 tcp:47201`)
    if (!m_tcpServer.isListening()) {
        if (!m_tcpServer.listen(QHostAddress::LocalHost, kUsbPort))
            qCWarning(lcDisplayRx, "не удалось открыть USB TCP 127.0.0.1:%u", kUsbPort);
    }
    // Wi-Fi-маршрут: UDP 47200 (только после X25519/AES-256-GCM)
    if (m_udpSocket.state() != QAbstractSocket::BoundState) {
        if (!m_udpSocket.bind(QHostAddress::AnyIPv4, kUdpPort, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint))
            qCWarning(lcDisplayRx, "не удалось открыть Wi-Fi UDP :%u", kUdpPort);
    }

    m_active = true;
    m_statusText = QStringLiteral("Ожидание ПК (USB adb :47201 / Wi-Fi UDP :47200)…");
    m_statsTimer.start();
    m_nackTimer.start();
    if (m_audioEnabled)
        m_audio.start(48000, 2);
    emit stateChanged();
}

void DisplayRxService::resetStreamCounters()
{
    m_lastDecodedFrameId = 0;
    m_confirmedLtrId = 0;
    m_waitingKey = false;
    m_lastRecoverMs = 0;
    m_assemblies.clear();
}

void DisplayRxService::stop()
{
    if (!m_active)
        return;
    m_active = false;
    m_statsTimer.stop();
    m_nackTimer.stop();
    m_audio.stop();
    m_decoder.stop();
    resetStreamCounters();
    m_streamConfigured = false;
    m_decoderRestartPending = false;
    m_lastStartAttemptMs = 0;
    m_hostSleeping = false;
    m_movieActive = false;

    if (m_usbClient) {
        m_usbClient->disconnect(this);
        m_usbClient->disconnectFromHost();
        m_usbClient->deleteLater();
        m_usbClient = nullptr;
    }
    m_usbRxBuf.clear();
    m_tcpServer.close();
    m_udpSocket.close();
    m_udpConnected = false;
    m_crypto.resetSession();
    m_statusText = QStringLiteral("Отключено");
    emit stateChanged();
    emit statsChanged();
}

void DisplayRxService::setCursorOverlay(QObject *item)
{
    auto *overlay = qobject_cast<CursorOverlayItem *>(item);
    if (m_cursor == overlay)
        return;
    if (m_cursor)
        disconnect(m_cursor, nullptr, this, nullptr);
    m_cursor = overlay;
    if (m_cursor) {
        connect(m_cursor, &CursorOverlayItem::shapeMissing, this, [this](quint64 id) {
            QByteArray b(8, Qt::Uninitialized);
            wr64(reinterpret_cast<uint8_t *>(b.data()), id);
            sendPacket(ShapeNeed, b);
        });
    }
}

void DisplayRxService::setAudioEnabled(bool on)
{
    if (m_audioEnabled == on)
        return;
    m_audioEnabled = on;
    if (m_active) {
        if (on) m_audio.start(48000, 2);
        else m_audio.stop();
    }
    emit audioEnabledChanged();
}

void DisplayRxService::setViewOpen(bool open)
{
    if (m_viewOpen == open)
        return;
    m_viewOpen = open;
    emit viewOpenChanged();
}

void DisplayRxService::sendSwitchMode(int mode)
{
    if (!connected())
        return;
    QByteArray b(1, char(mode & 0xFF));
    sendPacket(SwitchMode, b);
}

QString DisplayRxService::transportLabel() const
{
    if (m_usbClient && m_udpConnected) return QStringLiteral("USB + Wi-Fi");
    if (m_usbClient) return QStringLiteral("USB (adb)");
    if (m_udpConnected) return QStringLiteral("Wi-Fi UDP");
    return QStringLiteral("Нет связи");
}

void DisplayRxService::onUsbNewConnection()
{
    while (QTcpSocket *sock = m_tcpServer.nextPendingConnection()) {
        if (m_usbClient) {
            // Отключаем сигналы старого сокета до disconnectFromHost, чтобы его onUsbDisconnected не убил новый!
            m_usbClient->disconnect(this);
            m_usbClient->disconnectFromHost();
            m_usbClient->deleteLater();
        }
        m_usbClient = sock;
        m_usbClient->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_usbRxBuf.clear();
        m_decoderRestartPending = false;
        m_lastStartAttemptMs = 0;
        resetStreamCounters();
        connect(m_usbClient, &QTcpSocket::readyRead, this, &DisplayRxService::onUsbReadyRead);
        connect(m_usbClient, &QTcpSocket::disconnected, this, &DisplayRxService::onUsbDisconnected);
        m_lastUsbRxMs = nowMs();
        m_statusText = QStringLiteral("Подключено по USB (adb)");
        qCInfo(lcDisplayRx, "USB-хост подключился по 127.0.0.1:%u", kUsbPort);
        sendHelloReply();
        emit stateChanged();
    }
}

void DisplayRxService::onUsbDisconnected()
{
    if (sender() && sender() != m_usbClient)
        return;
    if (m_usbClient) {
        m_usbClient->disconnect(this);
        m_usbClient->deleteLater();
        m_usbClient = nullptr;
    }
    m_usbRxBuf.clear();
    m_statusText = m_udpConnected ? QStringLiteral("Подключено по Wi-Fi UDP")
                                  : QStringLiteral("Ожидание ПК…");
    if (!connected()) {
        m_decoder.stop();
        m_streamConfigured = false;
        m_decoderRestartPending = false;
        m_lastStartAttemptMs = 0;
        m_movieActive = false;
        m_hostSleeping = false;
        resetStreamCounters();
    } else if (m_udpConnected) {
        // Бесшовный failover на Wi-Fi: немедленно запрашиваем свежий IDR.
        sendRecover(true);
    }
    emit stateChanged();
}

void DisplayRxService::onUsbReadyRead()
{
    if (!m_usbClient)
        return;
    m_usbRxBuf.append(m_usbClient->readAll());
    m_lastUsbRxMs = nowMs();

    // Фрейминг: [u32 len LE][u8 type][body...]
    while (m_usbRxBuf.size() >= 4) {
        const uint32_t len = rd32(reinterpret_cast<const uint8_t *>(m_usbRxBuf.constData()));
        if (len < 1 || len > kMaxTcpMessage) {
            qCWarning(lcDisplayRx, "битая длина TCP-пакета: %u", len);
            m_usbClient->abort();
            return;
        }
        if (uint32_t(m_usbRxBuf.size()) < 4 + len)
            break;
        const auto *raw = reinterpret_cast<const uint8_t *>(m_usbRxBuf.constData() + 4);
        const uint8_t type = raw[0];
        handleMessage(type, raw + 1, size_t(len - 1), true);
        m_usbRxBuf.remove(0, int(4 + len));
    }
}

void DisplayRxService::onUdpReadyRead()
{
    while (m_udpSocket.hasPendingDatagrams()) {
        QByteArray dgram;
        dgram.resize(int(m_udpSocket.pendingDatagramSize()));
        QHostAddress sender;
        quint16 port = 0;
        const qint64 n = m_udpSocket.readDatagram(dgram.data(), dgram.size(), &sender, &port);
        if (n < 1)
            continue;
        dgram.truncate(int(n));
        const uint8_t first = uint8_t(dgram[0]);

        // Зашифрованный пакет AES-256-GCM
        if (first == kEncMagic) {
            QByteArray plain;
            if (!m_crypto.decryptPacket(dgram, plain) || plain.isEmpty())
                continue;
            m_udpPeerAddr = sender;
            m_udpPeerPort = port;
            m_lastUdpRxMs = nowMs();
            if (!m_udpConnected) {
                m_udpConnected = true;
                m_statusText = m_usbClient ? QStringLiteral("USB + Wi-Fi (AES-256-GCM)")
                                           : QStringLiteral("Wi-Fi UDP (AES-256-GCM)");
                emit stateChanged();
            }
            const auto *raw = reinterpret_cast<const uint8_t *>(plain.constData());
            handleMessage(raw[0], raw + 1, size_t(plain.size() - 1), false, sender, port);
            continue;
        }

        // Открытые управляющие пакеты разрешены ТОЛЬКО для пейринга/аутентификации (0x50..0x5F)
        if (first >= 0x50 && first <= 0x5F) {
            handleMessage(first, reinterpret_cast<const uint8_t *>(dgram.constData() + 1),
                          size_t(dgram.size() - 1), false, sender, port);
        }
    }
}

void DisplayRxService::confirmPairing(bool accept)
{
    if (m_pairingCode.isEmpty())
        return;
    QByteArray reply(1, accept ? char(1) : char(0));
    if (m_pendingPeerPort != 0)
        sendUdpPlain(PairConfirm, reply, m_pendingPeerAddr, m_pendingPeerPort);
    if (accept && m_pendingPeerStatic.size() == 32 && m_pendingPeerEph.size() == 32) {
        m_crypto.trustPeer(m_pendingPeerStatic, m_pairingPeerName);
        if (m_crypto.finalizeSession(m_pendingPeerStatic, m_pendingPeerEph, false)) {
            m_udpPeerAddr = m_pendingPeerAddr;
            m_udpPeerPort = m_pendingPeerPort;
            m_udpConnected = true;
            m_lastUdpRxMs = nowMs();
            resetStreamCounters();
            m_statusText = QStringLiteral("Wi-Fi сопряжён · ") + m_pairingPeerName;
            const QByteArray mac = m_crypto.computePairDoneMac(m_pendingPeerStatic, m_pendingPeerEph, m_pendingPairCommit);
            m_crypto.clearEphemeral();
            QByteArray donePkt(1, char(1));
            donePkt.append(mac);
            sendUdpPlain(PairDone, donePkt, m_pendingPeerAddr, m_pendingPeerPort);
            // Дублируем PairDone через 120 мс на случай потери UDP-пакета на Wi-Fi.
            const QHostAddress addrCopy = m_pendingPeerAddr;
            const uint16_t portCopy = m_pendingPeerPort;
            QTimer::singleShot(120, this, [this, donePkt, addrCopy, portCopy] {
                if (m_active && m_udpConnected)
                    sendUdpPlain(PairDone, donePkt, addrCopy, portCopy);
            });
            sendHelloReply();
            emit stateChanged();
        }
    }
    m_pairingCode.clear();
    m_pairingPeerName.clear();
    m_pendingPeerStatic.clear();
    m_pendingPeerEph.clear();
    m_pendingPairCommit.clear();
    emit pairingChanged();
}

void DisplayRxService::handleMessage(uint8_t type, const uint8_t *body, size_t len, bool viaUsb,
                                     const QHostAddress &udpSender, uint16_t udpPort)
{
    switch (type) {
    case PairStart: {
        if (len < 64) return;
        const uint64_t now = nowMs();
        // Защита от TOCTOU-подмены во время открытого диалога сопряжения.
        if (!m_pairingCode.isEmpty() && (now - m_pairingStartedMs < 30000) && udpSender != m_pendingPeerAddr) {
            qCWarning(lcDisplayRx, "игнорируем сторонний PairStart пока активен диалог сопряжения");
            return;
        }
        m_pendingPeerStatic = QByteArray(reinterpret_cast<const char *>(body), 32);
        m_pendingPeerEph = QByteArray(reinterpret_cast<const char *>(body + 32), 32);
        m_pairingPeerName = len > 64 ? QString::fromUtf8(reinterpret_cast<const char *>(body + 64), int(len - 64))
                                     : QStringLiteral("Windows PC");
        m_pendingPeerAddr = udpSender;
        m_pendingPeerPort = udpPort;

        QString code;
        QByteArray commit;
        const QByteArray myEph = m_crypto.beginPairing(m_pendingPeerStatic, m_pendingPeerEph, &code, &commit);
        if (myEph.size() == 32 && commit.size() == 32) {
            m_pairingCode = code;
            m_pairingStartedMs = now;
            m_pendingPairCommit = commit;
            QByteArray out = m_crypto.staticPublicKey() + myEph + commit;
            sendUdpPlain(PairCommit, out, udpSender, udpPort);
            emit pairingChanged();
        }
        return;
    }
    case AuthHello: {
        // Аутентифицированный AuthHello: [peerStatic(32)][peerEph(32)][mac(16)]
        if (len < 80) {
            qCWarning(lcDisplayRx, "отклонён неподписанный AuthHello (%zu байт)", len);
            return;
        }
        const QByteArray peerStatic(reinterpret_cast<const char *>(body), 32);
        const QByteArray peerEph(reinterpret_cast<const char *>(body + 32), 32);
        const uint8_t *rxMac = body + 64;
        if (!m_crypto.isPeerTrusted(peerStatic)) {
            qCInfo(lcDisplayRx, "незнакомый Wi-Fi пир — требуется пейринг");
            return;
        }
        const QByteArray expectedMac = m_crypto.computeAuthHelloMac(peerStatic, peerEph);
        if (expectedMac.size() != 16
            || !CryptoSession::constantTimeEqual(reinterpret_cast<const uint8_t *>(expectedMac.constData()), rxMac, 16)) {
            qCWarning(lcDisplayRx, "поддельный MAC в AuthHello — сессия не сброшена");
            return;
        }
        // Защита от replay-атаки AuthHello: отклоняем повторно присланный peerEph и не сбрасываем
        // живую Wi-Fi сессию пакетом с чужого IP, пока она активно получает валидный трафик.
        if (m_seenAuthEphs.contains(peerEph)) {
            qCWarning(lcDisplayRx, "отклонён повторный AuthHello (replay peerEph)");
            return;
        }
        const uint64_t now = nowMs();
        if (m_udpConnected && (now - m_lastUdpRxMs < 5000) && udpSender != m_udpPeerAddr) {
            qCWarning(lcDisplayRx, "отклонён AuthHello с чужого IP при живой Wi-Fi сессии");
            return;
        }
        m_seenAuthEphs.append(peerEph);
        while (m_seenAuthEphs.size() > 64)
            m_seenAuthEphs.removeFirst();

        QByteArray myEph;
        m_crypto.resetSession();
        if (m_crypto.finalizeSession(peerStatic, peerEph, false, &myEph)) {
            m_udpPeerAddr = udpSender;
            m_udpPeerPort = udpPort;
            m_udpConnected = true;
            m_lastUdpRxMs = now;
            if (!m_usbClient)
                resetStreamCounters();
            const QByteArray tag = m_crypto.computeAuthReplyMac(peerStatic, peerEph, myEph);
            m_crypto.clearEphemeral();
            sendUdpPlain(AuthReply, m_crypto.staticPublicKey() + myEph + tag, udpSender, udpPort);
            m_statusText = m_usbClient ? QStringLiteral("USB + Wi-Fi (AES-256-GCM)")
                                       : QStringLiteral("Wi-Fi UDP (AES-256-GCM)");
            sendHelloReply();
            emit stateChanged();
        }
        return;
    }
    case Hello: {
        const QJsonObject obj = QJsonDocument::fromJson(QByteArray(reinterpret_cast<const char *>(body), int(len))).object();
        const QString codec = obj.value(QStringLiteral("codec")).toString(QStringLiteral("hevc")).toLower();
        const bool hevc = (codec == QLatin1String("hevc") || codec == QLatin1String("h265"));
        const bool fullRange = obj.value(QStringLiteral("fullRange")).toBool(false);
        const int w = obj.value(QStringLiteral("width")).toInt(0);
        const int h = obj.value(QStringLiteral("height")).toInt(0);
        if (!m_movieActive && w > 0 && h > 0
            && (!m_streamConfigured || m_streamHevc != hevc || m_streamFullRange != fullRange)) {
            m_streamHevc = hevc;
            m_streamFullRange = fullRange;
            m_streamConfigured = m_decoder.startStream(hevc, fullRange);
            resetStreamCounters();
        }
        const QString hostName = obj.value(QStringLiteral("name")).toString(QStringLiteral("Windows"));
        m_statusText = hostName + QStringLiteral(" · ") + transportLabel();
        m_hostSleeping = false;
        emit stateChanged();
        emit statsChanged();
        return;
    }
    case Ping: {
        if (len < 8) return;
        QByteArray out(16, Qt::Uninitialized);
        std::memcpy(out.data(), body, 8);
        wr64(reinterpret_cast<uint8_t *>(out.data() + 8), nowNs());
        sendPacket(Pong, out, viaUsb);
        return;
    }
    case Pong: {
        if (len < 8) return;
        const uint64_t txNs = rd64(body);
        const uint64_t now = nowNs();
        if (now >= txNs) {
            const double sampleMs = double(now - txNs) / 1e6;
            m_rttMs = m_rttMs <= 0.01 ? sampleMs : (m_rttMs * 0.75 + sampleMs * 0.25);
        }
        return;
    }
    case Away: {
        if (len < 1) return;
        const bool sleeping = body[0] != 0;
        if (m_hostSleeping != sleeping) {
            m_hostSleeping = sleeping;
            emit stateChanged();
        }
        return;
    }
    case VideoChunk:
        if (!m_movieActive)
            handleVideoChunk(body, len, viaUsb);
        return;
    case Cursor: {
        if (len < 18 || !m_cursor) return;
        const float x = rdF32(body + 0);
        const float y = rdF32(body + 4);
        const uint64_t shapeId = rd64(body + 8);
        const bool vis = body[16] != 0;
        const bool localOwner = body[17] != 0;
        m_cursor->updatePosition(x, y, shapeId, vis, localOwner, nowNs());
        return;
    }
    case Shape: {
        if (len < 17 || !m_cursor) return;
        const uint64_t shapeId = rd64(body + 0);
        const uint16_t w = rd16(body + 8);
        const uint16_t h = rd16(body + 10);
        const int16_t hotX = int16_t(rd16(body + 12));
        const int16_t hotY = int16_t(rd16(body + 14));
        const bool isRgba = body[16] != 0;
        if (len >= 17 + size_t(w) * size_t(h) * 4)
            m_cursor->setShape(shapeId, w, h, hotX, hotY, body + 17, isRgba);
        return;
    }
    case Audio: {
        if (!m_audioEnabled || len < 18) return;
        const uint32_t rate = rd32(body + 12);
        const uint8_t ch = body[16];
        const uint8_t fmt = body[17];
        if (fmt == 1 && ch >= 1 && ch <= 2 && rate >= 8000 && rate <= 96000)
            m_audio.pushPcmS16Bytes(body + 18, len - 18, rate, ch);
        return;
    }
    case SwitchMode: {
        if (len < 1) return;
        emit switchModeRequested(int(body[0]));
        return;
    }
    case Brightness: {
        if (len < 2) return;
        emit brightnessRequested(int(body[0]), body[1] != 0);
        return;
    }
    case Clipboard: {
        if (len < 2) return;
        const QString text = QString::fromUtf8(reinterpret_cast<const char *>(body + 1), int(len - 1));
        emit clipboardReceived(text);
        return;
    }
    case Mouse: {
        if (len < 14) return;
        const int kind = body[0];
        const int buttons = body[1];
        const float x = rdF32(body + 2);
        const float y = rdF32(body + 6);
        const int wx = int16_t(rd16(body + 10));
        const int wy = int16_t(rd16(body + 12));
        emit sharedMouseEvent(kind, buttons, x, y, wx, wy);
        return;
    }
    case Key: {
        if (len < 13) return;
        const bool down = body[0] != 0;
        const int key = int(rd32(body + 1));
        const int mods = int(rd32(body + 9));
        const QString txt = len > 13 ? QString::fromUtf8(reinterpret_cast<const char *>(body + 13), int(len - 13)) : QString();
        emit sharedKeyEvent(down, key, mods, txt);
        return;
    }
    case MovieOpen: {
        if (len < 25) return;
        m_movieSid = rd32(body + 0);
        const int64_t mediaUs = int64_t(rd64(body + 4));
        const int32_t rateMilli = int32_t(rd32(body + 12));
        const bool localAudio = body[24] != 0;
        const QString url = QString::fromUtf8(reinterpret_cast<const char *>(body + 25), int(len - 25));
        m_streamConfigured = false; // startMovieUrl() stops the live stream pipeline even if it returns false
        m_movieActive = m_decoder.startMovieUrl(url, localAudio, mediaUs);
        if (m_movieActive) {
            if (rateMilli == 0)
                m_decoder.setMovieTimeline(mediaUs, 0);
            emit switchModeRequested(1);
        }
        emit stateChanged();
        return;
    }
    case MovieTime: {
        if (len < 24 || !m_movieActive) return;
        const uint32_t sid = rd32(body + 0);
        if (sid != m_movieSid) return;
        const int64_t mediaUs = int64_t(rd64(body + 4));
        const int32_t rateMilli = int32_t(rd32(body + 12));
        m_decoder.setMovieTimeline(mediaUs, rateMilli);
        return;
    }
    case MovieStop: {
        if (!m_movieActive) return;
        m_movieActive = false;
        m_streamConfigured = m_decoder.startStream(m_streamHevc, m_streamFullRange);
        sendRecover(true);
        emit stateChanged();
        return;
    }
    default:
        break;
    }
}

void DisplayRxService::handleVideoChunk(const uint8_t *body, size_t len, bool viaUsb)
{
    if (len < 17)
        return;
    const uint32_t frameId = rd32(body + 0);
    const uint16_t idx = rd16(body + 4);
    const uint16_t cnt = rd16(body + 6);
    const uint64_t capUs = rd64(body + 8);
    const uint8_t flags = body[16];
    const uint8_t *payload = body + 17;
    const size_t payloadLen = len - 17;

    if (cnt == 0 || cnt > 2048 || idx >= cnt || payloadLen == 0)
        return;
    // Если хост перезапустился (IDR с frameId <= 2), сбрасываем счётчик новой сессии!
    if ((flags & VideoKeyFrame) && frameId <= 2 && m_lastDecodedFrameId > 2)
        resetStreamCounters();
    if (frameId <= m_lastDecodedFrameId && (m_lastDecodedFrameId - frameId) < 100000)
        return; // дубль по второму маршруту (USB + Wi-Fi одновременно)

    ++m_chunksRecv;
    const bool isKey = (flags & VideoKeyFrame) != 0;

    // Быстрый путь для USB TCP (надёжный упорядоченный транспорт) или keyframe из 1 чанка.
    if (cnt == 1) {
        QByteArray au(reinterpret_cast<const char *>(payload), int(payloadLen));
        if (viaUsb || isKey) {
            if (isKey) m_waitingKey = false;
            deliverFrame(frameId, capUs, flags, au);
            drainBufferedFrames();
            return;
        }
        if (m_waitingKey) {
            const uint64_t now = nowMs();
            if (now - m_lastRecoverMs >= 250) {
                m_lastRecoverMs = now;
                sendRecover(true);
            }
            return;
        }
        // На Wi-Fi UDP проверяем, нет ли незавершённого более раннего кадра.
        sendGapNacksBefore(frameId);
        bool hasOlderIncomplete = false;
        for (auto it = m_assemblies.cbegin(); it != m_assemblies.cend(); ++it) {
            if (it.key() < frameId && !it.value().complete) {
                hasOlderIncomplete = true;
                break;
            }
        }
        if (hasOlderIncomplete) {
            if (m_assemblies.size() < 32) {
                auto &a = m_assemblies[frameId];
                a.frameId = frameId;
                a.chunkCount = 1;
                a.received = 1;
                a.captureUs = capUs;
                a.firstSeenMs = nowMs();
                a.flags = flags;
                a.complete = true;
                a.assembled = std::move(au);
            }
            return;
        }
        if (m_lastDecodedFrameId > 0 && frameId > m_lastDecodedFrameId + 1) {
            // Предыдущий кадр пропал целиком (не дошёл ни один фрагмент) — не скармливаем битый P-кадр!
            m_waitingKey = true;
            m_assemblies.clear();
            const uint64_t now = nowMs();
            if (now - m_lastRecoverMs >= 250) {
                m_lastRecoverMs = now;
                sendRecover(true);
            }
            return;
        }
        deliverFrame(frameId, capUs, flags, au);
        drainBufferedFrames();
        return;
    }

    if (!viaUsb)
        sendGapNacksBefore(frameId);

    if (!m_assemblies.contains(frameId) && m_assemblies.size() >= 32) {
        // Вытесняем самый старый незавершённый кадр и запрашиваем IDR.
        m_assemblies.erase(m_assemblies.begin());
        m_waitingKey = true;
        const uint64_t now = nowMs();
        if (now - m_lastRecoverMs >= 250) {
            m_lastRecoverMs = now;
            sendRecover(true);
        }
    }

    auto &a = m_assemblies[frameId];
    if (a.chunkCount == 0) {
        a.frameId = frameId;
        a.chunkCount = cnt;
        a.captureUs = capUs;
        a.firstSeenMs = nowMs();
        a.flags = flags;
        a.chunks.resize(cnt);
        a.have.assign(cnt, false);
    }
    if (a.complete || a.chunkCount != cnt || a.have[idx])
        return;

    a.chunks[idx] = QByteArray(reinterpret_cast<const char *>(payload), int(payloadLen));
    a.have[idx] = true;
    ++a.received;

    if (a.received == a.chunkCount) {
        size_t total = 0;
        for (const auto &c : a.chunks) total += size_t(c.size());
        QByteArray au;
        au.reserve(int(total));
        for (const auto &c : a.chunks) au.append(c);
        const uint64_t ts = a.captureUs;
        const uint8_t fl = a.flags;
        a.chunks.clear();
        a.have.clear();
        a.complete = true;
        a.assembled = std::move(au);

        if (viaUsb || isKey) {
            if (isKey) m_waitingKey = false;
            QByteArray ready = std::move(a.assembled);
            m_assemblies.remove(frameId);
            deliverFrame(frameId, ts, fl, ready);
            drainBufferedFrames();
            return;
        }
        if (m_waitingKey) {
            m_assemblies.remove(frameId);
            const uint64_t now = nowMs();
            if (now - m_lastRecoverMs >= 250) {
                m_lastRecoverMs = now;
                sendRecover(true);
            }
            return;
        }
        drainBufferedFrames();
    } else if (!viaUsb && m_assemblies.size() > 16) {
        checkStalledFrames();
    }
}

void DisplayRxService::sendGapNacksBefore(uint32_t newerFrameId)
{
    const uint64_t now = nowMs();
    for (auto it = m_assemblies.begin(); it != m_assemblies.end(); ++it) {
        if (it.key() >= newerFrameId)
            break;
        auto &a = it.value();
        if (a.complete || a.nackCount >= 3)
            continue;
        if (a.lastNackMs != 0 && (now - a.lastNackMs) < 12)
            continue;
        std::vector<std::pair<uint16_t, uint16_t>> ranges;
        uint16_t i = 0;
        while (i < a.chunkCount && ranges.size() < 64) {
            if (!a.have[i]) {
                const uint16_t start = i;
                while (i < a.chunkCount && !a.have[i]) ++i;
                ranges.emplace_back(start, uint16_t(i - start));
                m_chunksNacked += uint64_t(i - start);
            } else {
                ++i;
            }
        }
        if (!ranges.empty()) {
            sendNack(a.frameId, ranges);
            a.lastNackMs = now;
            ++a.nackCount;
        }
    }
}

void DisplayRxService::drainBufferedFrames()
{
    while (!m_assemblies.isEmpty()) {
        auto it = m_assemblies.begin();
        const uint32_t fid = it.key();
        auto &a = it.value();
        if (fid <= m_lastDecodedFrameId && (m_lastDecodedFrameId - fid) < 100000) {
            m_assemblies.erase(it);
            continue;
        }
        if (!a.complete)
            break; // ждём NACK для самого раннего неполного кадра!
        const bool isKey = (a.flags & VideoKeyFrame) != 0;
        if (!isKey && m_waitingKey) {
            m_assemblies.erase(it);
            continue;
        }
        if (!isKey && m_lastDecodedFrameId > 0 && fid > m_lastDecodedFrameId + 1) {
            // Полный пропуск кадра между m_lastDecodedFrameId и fid — не скармливаем P-кадр без опоры.
            m_waitingKey = true;
            m_assemblies.erase(it);
            const uint64_t now = nowMs();
            if (now - m_lastRecoverMs >= 250) {
                m_lastRecoverMs = now;
                sendRecover(true);
            }
            continue;
        }
        if (isKey)
            m_waitingKey = false;
        const uint64_t ts = a.captureUs;
        const uint8_t fl = a.flags;
        QByteArray au = std::move(a.assembled);
        m_assemblies.erase(it);
        deliverFrame(fid, ts, fl, au);
    }
}

void DisplayRxService::deliverFrame(uint32_t frameId, uint64_t captureUs, uint8_t flags, const QByteArray &au)
{
    if (m_decoderRestartPending)
        return;
    const bool hevc = (flags & VideoCodecHevc) != 0;
    const bool fullRange = (flags & VideoFullRange) != 0;
    const bool key = (flags & VideoKeyFrame) != 0;
    if (!m_streamConfigured || m_streamHevc != hevc || m_streamFullRange != fullRange) {
        const uint64_t now = nowMs();
        if (!m_streamConfigured && m_lastStartAttemptMs != 0 && (now - m_lastStartAttemptMs) < 1000)
            return;
        m_streamHevc = hevc;
        m_streamFullRange = fullRange;
        m_lastStartAttemptMs = now;
        m_streamConfigured = m_decoder.startStream(hevc, fullRange);
        if (!m_streamConfigured)
            return;
    }

    const uint64_t t0 = nowNs();
    const bool ok = m_decoder.pushAccessUnit(reinterpret_cast<const uint8_t *>(au.constData()),
                                             size_t(au.size()), captureUs, key);
    const uint16_t pushUs = uint16_t(std::min<uint64_t>(65535, (nowNs() - t0) / 1000));
    if (ok) {
        m_lastDecodedFrameId = frameId;
        if (key || (flags & VideoLtrFrame))
            m_confirmedLtrId = frameId;
        ++m_framesInWindow;
        // Сбрасываем более старые несобранные кадры
        for (auto it = m_assemblies.begin(); it != m_assemblies.end();) {
            if (it.key() <= frameId) it = m_assemblies.erase(it);
            else ++it;
        }
        const uint64_t now = nowMs();
        if (key || now - m_lastReportMs >= 250) {
            m_lastReportMs = now;
            sendReport(frameId, pushUs);
        }
    }
}

void DisplayRxService::checkStalledFrames()
{
    if (m_assemblies.isEmpty())
        return;
    const uint64_t now = nowMs();
    bool needRecover = false;

    for (auto it = m_assemblies.begin(); it != m_assemblies.end();) {
        auto &a = it.value();
        if (a.complete) {
            ++it;
            continue;
        }
        const uint64_t age = now >= a.firstSeenMs ? (now - a.firstSeenMs) : 0;
        if (age >= 55) {
            // Кадр невосстановимо потерян — переходим в ожидание IDR, не скармливая битые P-кадры!
            it = m_assemblies.erase(it);
            m_waitingKey = true;
            needRecover = true;
        } else if (age >= 12 && a.nackCount < 3 && (a.lastNackMs == 0 || (now - a.lastNackMs) >= 15)) {
            std::vector<std::pair<uint16_t, uint16_t>> ranges;
            uint16_t i = 0;
            while (i < a.chunkCount && ranges.size() < 64) {
                if (!a.have[i]) {
                    const uint16_t start = i;
                    while (i < a.chunkCount && !a.have[i]) ++i;
                    ranges.emplace_back(start, uint16_t(i - start));
                    m_chunksNacked += uint64_t(i - start);
                } else {
                    ++i;
                }
            }
            if (!ranges.empty()) {
                sendNack(a.frameId, ranges);
                a.lastNackMs = now;
                ++a.nackCount;
            }
            ++it;
        } else {
            ++it;
        }
    }
    if (needRecover) {
        // Удаляем зависимые P-кадры, буферизованные после потерянного кадра; keyframe (если успел прийти) сохраняем.
        for (auto it = m_assemblies.begin(); it != m_assemblies.end();) {
            if (it.value().complete && !(it.value().flags & VideoKeyFrame))
                it = m_assemblies.erase(it);
            else
                ++it;
        }
        drainBufferedFrames();
        if (m_waitingKey && (now - m_lastRecoverMs >= 200)) {
            m_lastRecoverMs = now;
            sendRecover(true);
        }
    }
}

void DisplayRxService::sendPacket(uint8_t type, const QByteArray &body, bool preferUsb)
{
    QByteArray plain(1 + body.size(), Qt::Uninitialized);
    plain[0] = char(type);
    if (!body.isEmpty())
        std::memcpy(plain.data() + 1, body.constData(), size_t(body.size()));

    if (preferUsb && m_usbClient && m_usbClient->state() == QAbstractSocket::ConnectedState) {
        QByteArray framed(4 + plain.size(), Qt::Uninitialized);
        wr32(reinterpret_cast<uint8_t *>(framed.data()), uint32_t(plain.size()));
        std::memcpy(framed.data() + 4, plain.constData(), size_t(plain.size()));
        m_usbClient->write(framed);
        return;
    }
    if (m_udpConnected && m_crypto.hasSession() && m_udpPeerPort != 0) {
        const QByteArray enc = m_crypto.encryptPacket(plain);
        if (!enc.isEmpty())
            m_udpSocket.writeDatagram(enc, m_udpPeerAddr, m_udpPeerPort);
    }
}

void DisplayRxService::sendUdpPlain(uint8_t type, const QByteArray &body, const QHostAddress &addr, uint16_t port)
{
    QByteArray pkt(1 + body.size(), Qt::Uninitialized);
    pkt[0] = char(type);
    if (!body.isEmpty())
        std::memcpy(pkt.data() + 1, body.constData(), size_t(body.size()));
    m_udpSocket.writeDatagram(pkt, addr, port);
}

void DisplayRxService::sendHelloReply()
{
    QJsonObject obj;
    obj.insert(QStringLiteral("role"), QStringLiteral("tablet"));
    obj.insert(QStringLiteral("name"), QStringLiteral("Xiaomi Pad 6 (PopkaPhone)"));
    obj.insert(QStringLiteral("width"), 2880);
    obj.insert(QStringLiteral("height"), 1800);
    obj.insert(QStringLiteral("fps"), 120);
    obj.insert(QStringLiteral("codecs"), QStringLiteral("hevc,h264"));
    obj.insert(QStringLiteral("audio"), m_audioEnabled);
    obj.insert(QStringLiteral("proto"), int(kProtoVersion));
    sendPacket(Hello, QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void DisplayRxService::sendNack(uint32_t frameId, const std::vector<std::pair<uint16_t, uint16_t>> &ranges)
{
    QByteArray b(6 + int(ranges.size()) * 4, Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    wr32(p + 0, frameId);
    wr16(p + 4, uint16_t(ranges.size()));
    for (size_t i = 0; i < ranges.size(); ++i) {
        wr16(p + 6 + i * 4, ranges[i].first);
        wr16(p + 8 + i * 4, ranges[i].second);
    }
    sendPacket(Nack, b, false);
}

void DisplayRxService::sendReport(uint32_t decodedId, uint16_t decodeUs)
{
    QByteArray b(12, Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    wr32(p + 0, decodedId);
    wr32(p + 4, m_confirmedLtrId);
    wr16(p + 8, decodeUs);
    wr16(p + 10, uint16_t(std::clamp(m_lossPercent * 10.0, 0.0, 1000.0)));
    sendPacket(Report, b);
}

void DisplayRxService::sendRecover(bool forceIdr)
{
    QByteArray b(5, Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    wr32(p + 0, m_confirmedLtrId);
    p[4] = forceIdr ? 1 : 0;
    sendPacket(Recover, b);
}

void DisplayRxService::sendTouch(int phase, int pointerId, float x, float y, float dx, float dy)
{
    if (!connected())
        return;
    if (m_cursor && (phase == 0 || phase == 5))
        m_cursor->snapNow();
    QByteArray b(18, Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    p[0] = uint8_t(phase);
    p[1] = uint8_t(pointerId);
    wrF32(p + 2, x);
    wrF32(p + 6, y);
    wrF32(p + 10, dx);
    wrF32(p + 14, dy);
    sendPacket(Touch, b);
}

void DisplayRxService::sendKey(bool down, int qtKey, int mods, const QString &text)
{
    if (!connected())
        return;
    const QByteArray u8 = text.toUtf8();
    QByteArray b(13 + u8.size(), Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    p[0] = down ? 1 : 0;
    wr32(p + 1, uint32_t(qtKey));
    wr32(p + 5, 0);
    wr32(p + 9, uint32_t(mods));
    if (!u8.isEmpty())
        std::memcpy(p + 13, u8.constData(), size_t(u8.size()));
    sendPacket(Key, b);
}

void DisplayRxService::sendRotation(int degrees, int logicalW, int logicalH)
{
    if (!connected())
        return;
    QByteArray b(6, Qt::Uninitialized);
    auto *p = reinterpret_cast<uint8_t *>(b.data());
    wr16(p + 0, uint16_t(degrees));
    wr16(p + 2, uint16_t(logicalW));
    wr16(p + 4, uint16_t(logicalH));
    sendPacket(Rotation, b);
}

void DisplayRxService::sendTelemetry(int batteryPct, bool charging, double skinTempC, double cpuTempC,
                                     int brightnessPct, int refreshHz, int rotationDeg)
{
    if (!connected())
        return;
    QJsonObject obj;
    obj.insert(QStringLiteral("battery"), batteryPct);
    obj.insert(QStringLiteral("charging"), charging);
    obj.insert(QStringLiteral("skinTempC"), skinTempC);
    obj.insert(QStringLiteral("cpuTempC"), cpuTempC);
    obj.insert(QStringLiteral("brightness"), brightnessPct);
    obj.insert(QStringLiteral("hz"), refreshHz);
    obj.insert(QStringLiteral("rotation"), rotationDeg);
    sendPacket(Telemetry, QJsonDocument(obj).toJson(QJsonDocument::Compact));
}

void DisplayRxService::sendClipboard(const QString &text)
{
    if (!connected())
        return;
    const QByteArray u8 = text.toUtf8();
    QByteArray b(1 + u8.size(), Qt::Uninitialized);
    b[0] = char(1); // tablet -> host
    if (!u8.isEmpty())
        std::memcpy(b.data() + 1, u8.constData(), size_t(u8.size()));
    sendPacket(Clipboard, b);
}

void DisplayRxService::requestKeyFrame()
{
    if (connected())
        sendRecover(true);
}

} // namespace popkalink
