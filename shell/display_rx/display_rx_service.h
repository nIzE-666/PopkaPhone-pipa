// DisplayRxService (naomiDisplayRx) — сервис приёмника второго монитора Windows и экосистемы PopkaLink на pipa:
//   - USB TCP сервер (127.0.0.1:47201 — доступ через `adb forward tcp:47201 tcp:47201`, без CDC-NCM!),
//   - Wi-Fi UDP сокет (0.0.0.0:47200) с X25519 + AES-256-GCM шифрованием, 6-значным пейрингом и выборочным NACK,
//   - Автоматический бесшовный выбор USB / Wi-Fi,
//   - Отдельный слой курсора (CursorOverlayItem), тач/клавиатура -> Windows, звук -> 4 динамика (AudioPlayer),
//   - Прямой каст видео без перекодировки (MovieOpen / MovieTime / MovieStop),
//   - Общая мышь/клавиатура с Windows (SwitchMode: переключение PopkaPhone OS <-> 2-й монитор, инжекция ввода).
#pragma once

#include "audio_player.h"
#include "cursor_overlay.h"
#include "display_decoder.h"
#include "popkalink_crypto.h"
#include "popkalink_proto.h"

#include <QByteArray>
#include <QHostAddress>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>

#include <cstdint>
#include <vector>

namespace popkalink {

class DisplayRxService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool active READ active NOTIFY stateChanged)
    Q_PROPERTY(bool connected READ connected NOTIFY stateChanged)
    Q_PROPERTY(bool hostSleeping READ hostSleeping NOTIFY stateChanged)
    Q_PROPERTY(bool movieActive READ movieActive NOTIFY stateChanged)
    Q_PROPERTY(QString transportLabel READ transportLabel NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString codecName READ codecName NOTIFY statsChanged)
    Q_PROPERTY(int videoWidth READ videoWidth NOTIFY statsChanged)
    Q_PROPERTY(int videoHeight READ videoHeight NOTIFY statsChanged)
    Q_PROPERTY(double fps READ fps NOTIFY statsChanged)
    Q_PROPERTY(double rttMs READ rttMs NOTIFY statsChanged)
    Q_PROPERTY(double lossPercent READ lossPercent NOTIFY statsChanged)
    Q_PROPERTY(QString pairingCode READ pairingCode NOTIFY pairingChanged)
    Q_PROPERTY(QString pairingPeerName READ pairingPeerName NOTIFY pairingChanged)
    Q_PROPERTY(bool audioEnabled READ audioEnabled WRITE setAudioEnabled NOTIFY audioEnabledChanged)
    Q_PROPERTY(bool viewOpen READ viewOpen WRITE setViewOpen NOTIFY viewOpenChanged)
    Q_PROPERTY(QObject *decoder READ decoderObject CONSTANT)

public:
    explicit DisplayRxService(QObject *parent = nullptr);
    ~DisplayRxService() override;

    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setCursorOverlay(QObject *item);
    Q_INVOKABLE void confirmPairing(bool accept);

    // Ввод от планшета к Windows (в режиме 2-го монитора)
    Q_INVOKABLE void sendTouch(int phase, int pointerId, float x, float y, float dx = 0.0f, float dy = 0.0f);
    Q_INVOKABLE void sendKey(bool down, int qtKey, int mods, const QString &text = {});
    Q_INVOKABLE void sendRotation(int degrees, int logicalW, int logicalH);
    Q_INVOKABLE void sendTelemetry(int batteryPct, bool charging, double skinTempC, double cpuTempC,
                                   int brightnessPct, int refreshHz, int rotationDeg);
    Q_INVOKABLE void sendClipboard(const QString &text);
    Q_INVOKABLE void sendSwitchMode(int mode);
    Q_INVOKABLE void requestKeyFrame();

    bool active() const { return m_active; }
    bool connected() const { return m_usbClient != nullptr || m_udpConnected; }
    bool hostSleeping() const { return m_hostSleeping; }
    bool movieActive() const { return m_movieActive; }
    QString transportLabel() const;
    QString statusText() const { return m_statusText; }
    QString codecName() const { return m_decoder.codecName(); }
    int videoWidth() const { return m_decoder.videoWidth(); }
    int videoHeight() const { return m_decoder.videoHeight(); }
    double fps() const { return m_fps; }
    double rttMs() const { return m_rttMs; }
    double lossPercent() const { return m_lossPercent; }
    QString pairingCode() const { return m_pairingCode; }
    QString pairingPeerName() const { return m_pairingPeerName; }
    bool audioEnabled() const { return m_audioEnabled; }
    void setAudioEnabled(bool on);
    bool viewOpen() const { return m_viewOpen; }
    void setViewOpen(bool open);
    QObject *decoderObject() { return &m_decoder; }

signals:
    void stateChanged();
    void statsChanged();
    void pairingChanged();
    void audioEnabledChanged();
    void viewOpenChanged();
    // Сигналы оболочке (TabletShell.qml)
    void switchModeRequested(int mode);             // 0=PopkaPhone OS, 1=Windows 2-й монитор, 2=Общая мышь
    void brightnessRequested(int percent, bool autoMode);
    void clipboardReceived(const QString &text);
    void sharedMouseEvent(int kind, int buttons, float x, float y, int wheelX, int wheelY);
    void sharedKeyEvent(bool down, int key, int mods, const QString &text);

private:
    struct FrameAssembly {
        uint32_t frameId = 0;
        uint16_t chunkCount = 0;
        uint16_t received = 0;
        uint64_t captureUs = 0;
        uint64_t firstSeenMs = 0;
        uint64_t lastNackMs = 0;
        uint8_t nackCount = 0;
        uint8_t flags = 0;
        bool complete = false;
        QByteArray assembled;
        std::vector<QByteArray> chunks;
        std::vector<bool> have;
    };

    void onUsbNewConnection();
    void onUsbReadyRead();
    void onUsbDisconnected();
    void onUdpReadyRead();

    void handleMessage(uint8_t type, const uint8_t *body, size_t len, bool viaUsb,
                       const QHostAddress &udpSender = {}, uint16_t udpPort = 0);
    void handleVideoChunk(const uint8_t *body, size_t len, bool viaUsb);
    void deliverFrame(uint32_t frameId, uint64_t captureUs, uint8_t flags, const QByteArray &au);
    void drainBufferedFrames();
    void sendGapNacksBefore(uint32_t newerFrameId);
    void checkStalledFrames();
    void resetStreamCounters();

    void sendPacket(uint8_t type, const QByteArray &body, bool preferUsb = true);
    void sendUdpPlain(uint8_t type, const QByteArray &body, const QHostAddress &addr, uint16_t port);
    void sendHelloReply();
    void sendNack(uint32_t frameId, const std::vector<std::pair<uint16_t, uint16_t>> &ranges);
    void sendReport(uint32_t decodedId, uint16_t decodeUs);
    void sendRecover(bool forceIdr);

    static uint64_t nowNs();
    static uint64_t nowMs();

    DisplayDecoder m_decoder;
    AudioPlayer m_audio;
    CryptoSession m_crypto;
    QPointer<CursorOverlayItem> m_cursor;

    QTcpServer m_tcpServer;
    QPointer<QTcpSocket> m_usbClient;
    QByteArray m_usbRxBuf;

    QUdpSocket m_udpSocket;
    QHostAddress m_udpPeerAddr;
    uint16_t m_udpPeerPort = 0;
    bool m_udpConnected = false;
    uint64_t m_lastUsbRxMs = 0;
    uint64_t m_lastUdpRxMs = 0;
    uint64_t m_lastDecoderRestartMs = 0;
    uint64_t m_lastStartAttemptMs = 0;
    bool m_decoderRestartPending = false;
    QList<QByteArray> m_seenAuthEphs;

    bool m_active = false;
    bool m_audioEnabled = true;
    bool m_viewOpen = false;
    bool m_hostSleeping = false;
    bool m_movieActive = false;
    uint32_t m_movieSid = 0;
    QString m_statusText = QStringLiteral("Отключено");

    // Пейринг
    QString m_pairingCode;
    QString m_pairingPeerName;
    uint64_t m_pairingStartedMs = 0;
    QByteArray m_pendingPeerStatic;
    QByteArray m_pendingPeerEph;
    QByteArray m_pendingPairCommit;
    QHostAddress m_pendingPeerAddr;
    uint16_t m_pendingPeerPort = 0;

    // Видео-сборка и статистика
    bool m_streamConfigured = false;
    bool m_streamHevc = true;
    bool m_streamFullRange = false;
    bool m_waitingKey = false;
    uint64_t m_lastRecoverMs = 0;
    uint64_t m_lastReportMs = 0;
    uint32_t m_lastDecodedFrameId = 0;
    uint32_t m_confirmedLtrId = 0;
    QMap<uint32_t, FrameAssembly> m_assemblies;
    uint64_t m_framesInWindow = 0;
    uint64_t m_chunksRecv = 0;
    uint64_t m_chunksNacked = 0;
    double m_fps = 0.0;
    double m_rttMs = 0.0;
    double m_lossPercent = 0.0;

    QTimer m_statsTimer;
    QTimer m_nackTimer;
};

} // namespace popkalink
