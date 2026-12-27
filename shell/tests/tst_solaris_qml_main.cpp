#include <QtQuickTest/quicktest.h>

#include "app_catalog_controller.h"
#include "app_scene_profile.h"
#include "drop_shelf_model.h"
#include "gesture_recognizer.h"
#include "monolith_surface.h"
#include "omni_search_model.h"
#include "rotation_animator.h"
#include "solaris_settings.h"
#include "spring_engine.h"
#include "tablet_status_bridge.h"
#include "tablet_window_manager.h"
#include "widget_layout_controller.h"

#include <QAbstractListModel>
#include <QColor>
#include <QJSValue>
#include <QObject>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlPropertyMap>
#include <QQuickItem>
#include <QRectF>
#include <QSize>
#include <QStringList>
#include <QTemporaryDir>
#include <QVariantList>
#include <QVariantMap>

#include <memory>

using namespace naomi::compositor;
using namespace naomi::touch;

namespace {

class MockDesk : public QObject {
    Q_OBJECT
    Q_PROPERTY(double scale READ scale CONSTANT)
    Q_PROPERTY(double pixelScale READ pixelScale CONSTANT)
    Q_PROPERTY(QSize logicalSize READ logicalSize CONSTANT)
    Q_PROPERTY(double guiPolishSyncMs READ guiPolishSyncMs CONSTANT)
    Q_PROPERTY(double renderThreadMs READ renderThreadMs CONSTANT)
    Q_PROPERTY(int framesInIdle READ framesInIdle CONSTANT)
public:
    explicit MockDesk(QObject *parent = nullptr) : QObject(parent) {}
    double scale() const { return 2.0; }
    double pixelScale() const { return 2.0; }
    QSize logicalSize() const { return QSize(1440, 900); }
    double guiPolishSyncMs() const { return 0.8; }
    double renderThreadMs() const { return 1.1; }
    int framesInIdle() const { return 0; }
};

class MockDisplay : public QObject {
    Q_OBJECT
    Q_PROPERTY(double refreshHz READ refreshHz NOTIFY changed)
    Q_PROPERTY(int targetRefreshHz READ targetRefreshHz NOTIFY changed)
    Q_PROPERTY(int baseRefreshHz READ baseRefreshHz NOTIFY changed)
    Q_PROPERTY(int appOverrideHz READ appOverrideHz NOTIFY changed)
    Q_PROPERTY(double fps READ fps NOTIFY changed)
    Q_PROPERTY(double p95Ms READ p95Ms NOTIFY changed)
    Q_PROPERTY(qulonglong drops READ drops NOTIFY changed)
    Q_PROPERTY(QVariantList refreshRates READ refreshRates CONSTANT)
    Q_PROPERTY(QVariantList selectableRefreshRates READ selectableRefreshRates CONSTANT)
    Q_PROPERTY(int sceneRotation READ sceneRotation WRITE setSceneRotation NOTIFY sceneRotationChanged)
    Q_PROPERTY(bool autoRotate READ autoRotate WRITE setAutoRotate NOTIFY autoRotateChanged)
    Q_PROPERTY(bool hardwareNightFilter READ hardwareNightFilter WRITE setHardwareNightFilter NOTIFY changed)
    Q_PROPERTY(qreal nightWarmth READ nightWarmth NOTIFY changed)
    Q_PROPERTY(qreal effectiveNightWarmth READ effectiveNightWarmth NOTIFY changed)
public:
    explicit MockDisplay(QObject *parent = nullptr) : QObject(parent) {}
    double refreshHz() const { return m_hz; }
    int targetRefreshHz() const { return m_hz; }
    int baseRefreshHz() const { return m_baseHz; }
    int appOverrideHz() const { return m_appHz; }
    double fps() const { return 144.0; }
    double p95Ms() const { return 4.2; }
    qulonglong drops() const { return 0; }
    QVariantList refreshRates() const { return {30, 48, 50, 60, 90, 120, 144}; }
    QVariantList selectableRefreshRates() const { return {48, 50, 60, 90, 120, 144}; }
    int sceneRotation() const { return m_rot; }
    void setSceneRotation(int r) { m_rot = r; emit sceneRotationChanged(); }
    bool autoRotate() const { return m_autoRotate; }
    void setAutoRotate(bool on) { m_autoRotate = on; emit autoRotateChanged(); }
    bool hardwareNightFilter() const { return m_hwNight; }
    void setHardwareNightFilter(bool on) { m_hwNight = on; emit changed(); }
    qreal nightWarmth() const { return m_warmth; }
    qreal effectiveNightWarmth() const { return m_warmth; }

    Q_INVOKABLE bool setRefresh(int hz) { m_baseHz = hz; m_hz = hz; emit changed(); return true; }
    Q_INVOKABLE bool setAppRefreshOverride(int hz) { m_appHz = hz; emit changed(); return true; }
    Q_INVOKABLE void setPipRefreshOverride(int hz) { m_pipHz = hz; emit changed(); }
    Q_INVOKABLE bool setNightWarmth(qreal w) { m_warmth = w; emit changed(); return true; }
    Q_INVOKABLE void chooseOrientation(int r) { setSceneRotation(r); }
    Q_INVOKABLE void toggleOrientation() { setSceneRotation((m_rot + 90) % 360); }
signals:
    void changed();
    void sceneRotationChanged();
    void autoRotateChanged();
private:
    int m_hz = 144;
    int m_baseHz = 144;
    int m_appHz = 0;
    int m_pipHz = 0;
    int m_rot = 270;
    bool m_autoRotate = false;
    bool m_hwNight = true;
    qreal m_warmth = 0.0;
};

class MockPower : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool displayOn READ displayOn WRITE setDisplayOn NOTIFY displayOnChanged)
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)
    Q_PROPERTY(bool autoBrightness READ autoBrightness WRITE setAutoBrightness NOTIFY autoBrightnessChanged)
    Q_PROPERTY(int screenTimeout READ screenTimeout WRITE setScreenTimeout NOTIFY screenTimeoutChanged)
    Q_PROPERTY(int ambientLux READ ambientLux CONSTANT)
    Q_PROPERTY(int sleepCalls READ sleepCalls NOTIFY sleepCallsChanged)
public:
    explicit MockPower(QObject *parent = nullptr) : QObject(parent) {}
    bool displayOn() const { return m_on; }
    void setDisplayOn(bool on) { if (m_on != on) { m_on = on; emit displayOnChanged(); } }
    qreal brightness() const { return m_bri; }
    void setBrightness(qreal b) { m_bri = b; emit brightnessChanged(); }
    bool autoBrightness() const { return m_auto; }
    void setAutoBrightness(bool a) { m_auto = a; emit autoBrightnessChanged(); }
    int screenTimeout() const { return m_timeout; }
    void setScreenTimeout(int s) { if (m_timeout != s) { m_timeout = s; emit screenTimeoutChanged(); } }
    int ambientLux() const { return -1; }
    int sleepCalls() const { return m_sleepCalls; }
    Q_INVOKABLE void sleep() { ++m_sleepCalls; emit sleepCallsChanged(); }
    Q_INVOKABLE void emitVolumeKey(int dir) { emit volumeKey(dir); }
signals:
    void displayOnChanged();
    void brightnessChanged();
    void autoBrightnessChanged();
    void screenTimeoutChanged();
    void sleepCallsChanged();
    void volumeKey(int direction);
private:
    bool m_on = true;
    qreal m_bri = 0.72;
    bool m_auto = false;
    int m_timeout = 60;
    int m_sleepCalls = 0;
};

class MockMirrorMap : public QQmlPropertyMap {
    Q_OBJECT
    Q_PROPERTY(QString lastMethod READ lastMethod NOTIFY called)
public:
    explicit MockMirrorMap(QObject *parent = nullptr) : QQmlPropertyMap(this, parent) {}
    QString lastMethod() const { return m_lastMethod; }
    Q_INVOKABLE void call(const QString &method, const QVariantList & = {}, const QJSValue & = {})
    {
        m_lastMethod = method;
        emit called();
    }
signals:
    void called();
private:
    QString m_lastMethod;
};

class MockPhone : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QObject *battery READ battery CONSTANT)
    Q_PROPERTY(QObject *charge READ charge CONSTANT)
    Q_PROPERTY(QObject *wifi READ wifi CONSTANT)
    Q_PROPERTY(QObject *bluetooth READ bluetooth CONSTANT)
    Q_PROPERTY(QObject *audio READ audio CONSTANT)
    Q_PROPERTY(QObject *perf READ perf CONSTANT)
    Q_PROPERTY(QObject *sensors READ sensors CONSTANT)
    Q_PROPERTY(QObject *system READ system CONSTANT)
    Q_PROPERTY(bool btPairingActive READ btPairingActive NOTIFY btPairingChanged)
    Q_PROPERTY(QString btPairingAddress READ btPairingAddress NOTIFY btPairingChanged)
    Q_PROPERTY(QString btPairingDevice READ btPairingDevice NOTIFY btPairingChanged)
    Q_PROPERTY(QString btPairingPin READ btPairingPin NOTIFY btPairingChanged)
    Q_PROPERTY(QString btPairingMode READ btPairingMode NOTIFY btPairingChanged)
public:
    explicit MockPhone(QObject *parent = nullptr)
        : QObject(parent)
        , m_battery(new MockMirrorMap(this))
        , m_charge(new MockMirrorMap(this))
        , m_wifi(new MockMirrorMap(this))
        , m_bluetooth(new MockMirrorMap(this))
        , m_audio(new MockMirrorMap(this))
        , m_perf(new MockMirrorMap(this))
        , m_sensors(new MockMirrorMap(this))
        , m_system(new MockMirrorMap(this))
    {
        m_battery->insert(QStringLiteral("percent"), 84);
        m_battery->insert(QStringLiteral("charging"), false);
        m_charge->insert(QStringLiteral("mode"), QStringLiteral("daily"));
        m_charge->insert(QStringLiteral("state"), QStringLiteral("idle"));
        m_charge->insert(QStringLiteral("stop"), 80);
        m_charge->insert(QStringLiteral("start"), 75);
        m_charge->insert(QStringLiteral("upper"), 80);
        m_charge->insert(QStringLiteral("lower"), 75);
        m_charge->insert(QStringLiteral("heat"), true);
        m_charge->insert(QStringLiteral("calibrate"), false);
        m_charge->insert(QStringLiteral("lowOff"), true);
        m_charge->insert(QStringLiteral("fullOnce"), false);
        m_charge->insert(QStringLiteral("minUpper"), 50);
        m_charge->insert(QStringLiteral("backend"), QStringLiteral("none"));
        m_wifi->insert(QStringLiteral("enabled"), true);
        m_wifi->insert(QStringLiteral("state"), QStringLiteral("connected"));
        m_wifi->insert(QStringLiteral("ssid"), QStringLiteral("SolarisNet"));
        m_wifi->insert(QStringLiteral("networks"), QVariantList{});
        m_bluetooth->insert(QStringLiteral("powered"), true);
        m_bluetooth->insert(QStringLiteral("discovering"), false);
        m_bluetooth->insert(QStringLiteral("devices"), QVariantList{});
        m_audio->insert(QStringLiteral("volume"), 55);
        m_audio->insert(QStringLiteral("muted"), false);
        m_perf->insert(QStringLiteral("profile"), QStringLiteral("balanced"));
        m_perf->insert(QStringLiteral("thermalLevel"), 0);
        m_perf->insert(QStringLiteral("skinTempC"), 33.5);
        m_perf->insert(QStringLiteral("stayAwake"), false);
        m_perf->insert(QStringLiteral("deepSuspend"), false);
    }
    bool available() const { return true; }
    QObject *battery() const { return m_battery; }
    QObject *charge() const { return m_charge; }
    QObject *wifi() const { return m_wifi; }
    QObject *bluetooth() const { return m_bluetooth; }
    QObject *audio() const { return m_audio; }
    QObject *perf() const { return m_perf; }
    QObject *sensors() const { return m_sensors; }
    QObject *system() const { return m_system; }
    bool btPairingActive() const { return m_btActive; }
    QString btPairingAddress() const { return m_btAddr; }
    QString btPairingDevice() const { return m_btDev; }
    QString btPairingPin() const { return m_btPin; }
    QString btPairingMode() const { return m_btMode; }
    Q_INVOKABLE void confirmBtPairing(bool)
    {
        m_btActive = false;
        m_btAddr.clear();
        m_btDev.clear();
        m_btPin.clear();
        m_btMode.clear();
        emit btPairingChanged();
    }
signals:
    void btPairingChanged();
private:
    MockMirrorMap *m_battery, *m_charge, *m_wifi, *m_bluetooth, *m_audio, *m_perf, *m_sensors, *m_system;
    bool m_btActive = false;
    QString m_btAddr, m_btDev, m_btPin, m_btMode;
};

class MockKeyboard : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(qreal insetHeight READ insetHeight WRITE setInsetHeight NOTIFY insetHeightChanged)
    Q_PROPERTY(bool autoShow READ autoShow NOTIFY autoShowChanged)
    Q_PROPERTY(bool suppressAutoShow READ suppressAutoShow WRITE setSuppressAutoShow NOTIFY suppressAutoShowChanged)
    Q_PROPERTY(bool inputEnabled READ inputEnabled CONSTANT)
    Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY layoutChanged)
    Q_PROPERTY(QString voiceState READ voiceState NOTIFY voiceStateChanged)
    Q_PROPERTY(qreal voiceLevel READ voiceLevel CONSTANT)
    Q_PROPERTY(QString voiceStatus READ voiceStatus CONSTANT)
    Q_PROPERTY(bool canUndoVoice READ canUndoVoice CONSTANT)
    Q_PROPERTY(bool tracking READ tracking CONSTANT)
    Q_PROPERTY(QPointF trackPoint READ trackPoint CONSTANT)
public:
    explicit MockKeyboard(QObject *parent = nullptr) : QObject(parent) {}
    bool visible() const { return m_visible; }
    void setVisible(bool v) { if (m_visible != v) { m_visible = v; emit visibleChanged(); } }
    qreal insetHeight() const { return m_inset; }
    Q_INVOKABLE void setInsetHeight(qreal h) { if (!qFuzzyCompare(m_inset, h)) { m_inset = h; emit insetHeightChanged(); } }
    bool autoShow() const { return m_autoShow; }
    Q_INVOKABLE void setAutoShow(bool on) { if (m_autoShow != on) { m_autoShow = on; emit autoShowChanged(); } }
    bool suppressAutoShow() const { return m_suppress; }
    void setSuppressAutoShow(bool s) { if (m_suppress != s) { m_suppress = s; emit suppressAutoShowChanged(); } }
    bool inputEnabled() const { return true; }
    QString layout() const { return m_layout; }
    Q_INVOKABLE void setLayout(const QString &l) { if (m_layout != l) { m_layout = l; emit layoutChanged(); } }
    Q_INVOKABLE void toggleLayout() { setLayout(m_layout == QLatin1String("EN") ? QStringLiteral("RU") : QStringLiteral("EN")); }
    QString voiceState() const { return QStringLiteral("idle"); }
    qreal voiceLevel() const { return 0.0; }
    QString voiceStatus() const { return {}; }
    bool canUndoVoice() const { return false; }
    bool tracking() const { return false; }
    QPointF trackPoint() const { return {}; }
    Q_INVOKABLE void setRect(qreal, qreal, qreal, qreal) {}
    Q_INVOKABLE void showManual() { setVisible(true); }
    Q_INVOKABLE void toggle() { setVisible(!m_visible); }
    Q_INVOKABLE void commit(const QString &) {}
    Q_INVOKABLE void replaceBefore(int, const QString &) {}
    Q_INVOKABLE void key(int) {}
    Q_INVOKABLE QString textBeforeCursor() const { return {}; }
    Q_INVOKABLE int hints() const { return 0; }
    Q_INVOKABLE bool trackStart() { return false; }
    Q_INVOKABLE void trackMove(qreal, qreal) {}
    Q_INVOKABLE void trackEnd() {}
    Q_INVOKABLE void toggleVoice() {}
    Q_INVOKABLE void stopVoice() {}
    Q_INVOKABLE void cancelVoice() {}
    Q_INVOKABLE void undoVoice() {}
    Q_INVOKABLE void pasteClipboard() {}
signals:
    void visibleChanged();
    void insetHeightChanged();
    void autoShowChanged();
    void suppressAutoShowChanged();
    void layoutChanged();
    void voiceStateChanged();
private:
    bool m_visible = false;
    qreal m_inset = 0.0;
    bool m_autoShow = true;
    bool m_suppress = false;
    QString m_layout = QStringLiteral("EN");
};

class MockSystemTools : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool vpnAvailable READ vpnAvailable CONSTANT)
    Q_PROPERTY(bool androidAvailable READ androidAvailable CONSTANT)
    Q_PROPERTY(bool vpnActive READ vpnActive NOTIFY changed)
    Q_PROPERTY(QString vpnStatus READ vpnStatus NOTIFY changed)
    Q_PROPERTY(QString vpnSummary READ vpnSummary NOTIFY changed)
    Q_PROPERTY(QString vpnError READ vpnError NOTIFY changed)
    Q_PROPERTY(QString vpnActiveProfile READ vpnActiveProfile NOTIFY changed)
    Q_PROPERTY(QStringList vpnProfiles READ vpnProfiles CONSTANT)
    Q_PROPERTY(QString androidError READ androidError NOTIFY changed)
    Q_PROPERTY(bool busy READ busy NOTIFY changed)
    Q_PROPERTY(bool hardwareKeyboard READ hardwareKeyboard CONSTANT)
    Q_PROPERTY(bool externalDisplay READ externalDisplay CONSTANT)
    Q_PROPERTY(QString powerProfile READ powerProfile CONSTANT)
    Q_PROPERTY(QVariantList linuxApps READ linuxApps CONSTANT)
    Q_PROPERTY(QStringList clipboardHistory READ clipboardHistory NOTIFY clipboardChanged)
    Q_PROPERTY(QString pcClipboardStatus READ pcClipboardStatus CONSTANT)
    Q_PROPERTY(bool pcClipboardBusy READ pcClipboardBusy CONSTANT)
    Q_PROPERTY(QVariantList services READ services CONSTANT)
    Q_PROPERTY(QVariantMap sysInfo READ sysInfo CONSTANT)
    Q_PROPERTY(QString systemStatus READ systemStatus CONSTANT)
    Q_PROPERTY(bool systemBusy READ systemBusy CONSTANT)
    Q_PROPERTY(bool ocrBusy READ ocrBusy NOTIFY ocrChanged)
    Q_PROPERTY(QString ocrResult READ ocrResult NOTIFY ocrChanged)
    Q_PROPERTY(QString ocrError READ ocrError NOTIFY ocrChanged)
    Q_PROPERTY(bool localSendAvailable READ localSendAvailable CONSTANT)
    Q_PROPERTY(QString localSendBin READ localSendBin CONSTANT)
    Q_PROPERTY(int bootAndroidCalls READ bootAndroidCalls NOTIFY changed)
    Q_PROPERTY(QString lastOcrPath READ lastOcrPath NOTIFY ocrChanged)
    Q_PROPERTY(QString lastCopied READ lastCopied NOTIFY clipboardChanged)
public:
    explicit MockSystemTools(QObject *parent = nullptr) : QObject(parent)
    {
        m_sysInfo.insert(QStringLiteral("ip"), QStringLiteral("192.168.1.42"));
        m_sysInfo.insert(QStringLiteral("cpuTemp"), QStringLiteral("38.2"));
        m_sysInfo.insert(QStringLiteral("skinTemp"), QStringLiteral("33.5"));
        m_sysInfo.insert(QStringLiteral("zramUsedMb"), 412);
        m_sysInfo.insert(QStringLiteral("zramTotalMb"), 3072);
        m_sysInfo.insert(QStringLiteral("diskFreeGb"), QStringLiteral("41.2"));
        m_sysInfo.insert(QStringLiteral("diskTotalGb"), QStringLiteral("51.5"));
        m_sysInfo.insert(QStringLiteral("timezone"), QStringLiteral("Europe/Moscow"));
        m_sysInfo.insert(QStringLiteral("kernel"), QStringLiteral("4.19.315-pipa"));
    }
    bool vpnAvailable() const { return true; }
    bool androidAvailable() const { return true; }
    bool vpnActive() const { return false; }
    QString vpnStatus() const { return {}; }
    QString vpnSummary() const { return QStringLiteral("VPN выключен"); }
    QString vpnError() const { return {}; }
    QString vpnActiveProfile() const { return {}; }
    QStringList vpnProfiles() const { return {}; }
    QString androidError() const { return m_androidError; }
    bool busy() const { return false; }
    bool hardwareKeyboard() const { return false; }
    bool externalDisplay() const { return false; }
    QString powerProfile() const { return QStringLiteral("balanced"); }
    QVariantList linuxApps() const { return {}; }
    QStringList clipboardHistory() const { return {}; }
    QString pcClipboardStatus() const { return {}; }
    bool pcClipboardBusy() const { return false; }
    QVariantList services() const { return {}; }
    QVariantMap sysInfo() const { return m_sysInfo; }
    QString systemStatus() const { return {}; }
    bool systemBusy() const { return false; }
    bool ocrBusy() const { return m_ocrBusy; }
    QString ocrResult() const { return m_ocrResult; }
    QString ocrError() const { return m_ocrError; }
    bool localSendAvailable() const { return false; }
    QString localSendBin() const { return {}; }
    int bootAndroidCalls() const { return m_bootAndroidCalls; }
    QString lastOcrPath() const { return m_lastOcrPath; }
    QString lastCopied() const { return m_lastCopied; }

    Q_INVOKABLE void refreshVpn() {}
    Q_INVOKABLE void setVpn(const QString &) {}
    Q_INVOKABLE void refreshSystemInfo() {}
    Q_INVOKABLE void refreshLinuxApps(bool = false) {}
    Q_INVOKABLE void setPowerProfile(const QString &) {}
    Q_INVOKABLE void setStayAwake(bool) {}
    Q_INVOKABLE void setDeepSuspend(bool) {}
    Q_INVOKABLE void toggleService(const QString &, bool) {}
    Q_INVOKABLE void cleanJournal() {}
    Q_INVOKABLE void setTimezone(const QString &) {}
    Q_INVOKABLE void syncTime() {}
    Q_INVOKABLE void launchLocalSend() {}
    Q_INVOKABLE void copyClipboard(const QString &text) { m_lastCopied = text; emit clipboardChanged(); }
    Q_INVOKABLE void clearClipboardHistory() { emit clipboardChanged(); }
    Q_INVOKABLE void pullPcClipboard() {}
    Q_INVOKABLE void pushPcClipboard(const QString & = {}) {}
    Q_INVOKABLE void bootAndroid() { ++m_bootAndroidCalls; emit changed(); }
    Q_INVOKABLE void runScreenOcr(const QString &path)
    {
        m_lastOcrPath = path;
        m_ocrBusy = false;
        m_ocrError.clear();
        m_ocrResult = QStringLiteral("OCR:") + path;
        emit ocrChanged();
    }
    Q_INVOKABLE void clearOcrResult()
    {
        m_ocrBusy = false;
        m_ocrResult.clear();
        m_ocrError.clear();
        emit ocrChanged();
    }
    Q_INVOKABLE void setOcrStateForTest(bool busy, const QString &result, const QString &error)
    {
        m_ocrBusy = busy;
        m_ocrResult = result;
        m_ocrError = error;
        emit ocrChanged();
    }
    Q_INVOKABLE void resetTestState()
    {
        m_bootAndroidCalls = 0;
        m_androidError.clear();
        m_lastOcrPath.clear();
        m_lastCopied.clear();
        clearOcrResult();
        emit changed();
    }
signals:
    void changed();
    void clipboardChanged();
    void ocrChanged();
private:
    QVariantMap m_sysInfo;
    QString m_androidError;
    bool m_ocrBusy = false;
    QString m_ocrResult;
    QString m_ocrError;
    int m_bootAndroidCalls = 0;
    QString m_lastOcrPath;
    QString m_lastCopied;
};

class MockDisplayRx : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool active READ active CONSTANT)
    Q_PROPERTY(bool connected READ connected CONSTANT)
    Q_PROPERTY(bool hostSleeping READ hostSleeping CONSTANT)
    Q_PROPERTY(bool movieActive READ movieActive CONSTANT)
    Q_PROPERTY(QString transportLabel READ transportLabel CONSTANT)
    Q_PROPERTY(QString statusText READ statusText CONSTANT)
    Q_PROPERTY(double fps READ fps CONSTANT)
    Q_PROPERTY(int videoWidth READ videoWidth CONSTANT)
    Q_PROPERTY(int videoHeight READ videoHeight CONSTANT)
    Q_PROPERTY(double rttMs READ rttMs CONSTANT)
    Q_PROPERTY(QString codecName READ codecName CONSTANT)
    Q_PROPERTY(QString pairingCode READ pairingCode CONSTANT)
    Q_PROPERTY(bool audioEnabled READ audioEnabled WRITE setAudioEnabled NOTIFY changed)
    Q_PROPERTY(bool viewOpen READ viewOpen WRITE setViewOpen NOTIFY changed)
    Q_PROPERTY(QObject *decoder READ decoder CONSTANT)
public:
    explicit MockDisplayRx(QObject *parent = nullptr) : QObject(parent) {}
    bool active() const { return false; }
    bool connected() const { return false; }
    bool hostSleeping() const { return false; }
    bool movieActive() const { return false; }
    QString transportLabel() const { return QStringLiteral("Wi-Fi"); }
    QString statusText() const { return QStringLiteral("Готов"); }
    double fps() const { return 120.0; }
    int videoWidth() const { return 2880; }
    int videoHeight() const { return 1800; }
    double rttMs() const { return 4.2; }
    QString codecName() const { return QStringLiteral("H.264"); }
    QString pairingCode() const { return {}; }
    bool audioEnabled() const { return m_audio; }
    void setAudioEnabled(bool a) { m_audio = a; emit changed(); }
    bool viewOpen() const { return m_open; }
    void setViewOpen(bool o) { m_open = o; emit changed(); }
    QObject *decoder() const { return nullptr; }
    Q_INVOKABLE void start() {}
    Q_INVOKABLE void stop() {}
    Q_INVOKABLE void confirmPairing(bool) {}
    Q_INVOKABLE void sendSwitchMode(int) {}
    Q_INVOKABLE void sendTelemetry(int, bool, double, double, int, int, int) {}
signals:
    void changed();
    void switchModeRequested(int mode);
private:
    bool m_audio = true;
    bool m_open = false;
};

class MockAndroid : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool installed READ installed CONSTANT)
    Q_PROPERTY(QString state READ state WRITE setState NOTIFY stateChanged)
    Q_PROPERTY(bool frozen READ frozen CONSTANT)
    Q_PROPERTY(int launchingCount READ launchingCount NOTIFY launchingChanged)
    Q_PROPERTY(QStringList launchingPackages READ launchingPackages WRITE setLaunchingPackages NOTIFY launchingChanged)
    Q_PROPERTY(QVariantList apps READ apps CONSTANT)
    Q_PROPERTY(QVariantList tasks READ tasks CONSTANT)
public:
    explicit MockAndroid(QObject *parent = nullptr) : QObject(parent) {}
    bool installed() const { return false; }
    QString state() const { return m_state; }
    void setState(const QString &s) { if (m_state != s) { m_state = s; emit stateChanged(); } }
    bool frozen() const { return false; }
    int launchingCount() const { return m_launchingPackages.size(); }
    QStringList launchingPackages() const { return m_launchingPackages; }
    void setLaunchingPackages(const QStringList &pkgs)
    {
        if (m_launchingPackages != pkgs) {
            m_launchingPackages = pkgs;
            emit launchingChanged();
        }
    }
    QVariantList apps() const { return {}; }
    QVariantList tasks() const { return {}; }
    Q_INVOKABLE void setSeen(bool, int) {}
    Q_INVOKABLE void setWindows(bool) {}
    Q_INVOKABLE void markWindowShown(const QString &) {}
    Q_INVOKABLE void restartStuck(const QString &) {}
signals:
    void window(QObject *toplevel, QObject *xdgSurface);
    void launchingChanged();
    void stateChanged();
private:
    QString m_state = QStringLiteral("off");
    QStringList m_launchingPackages;
};

class MockStub : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool connected READ connected CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString route READ route CONSTANT)
    Q_PROPERTY(QString viewer READ viewer CONSTANT)
    Q_PROPERTY(double fps READ fps CONSTANT)
    Q_PROPERTY(bool shotSelecting READ shotSelecting WRITE setShotSelecting NOTIFY changed)
    Q_PROPERTY(bool busy READ busy CONSTANT)
    Q_PROPERTY(QString home READ home CONSTANT)
    Q_PROPERTY(QString desktopWallpaper READ desktopWallpaper CONSTANT)
    Q_PROPERTY(QVariantList gamepads READ gamepads CONSTANT)
    Q_PROPERTY(QVariantList games READ games CONSTANT)
    Q_PROPERTY(QVariantMap mouse READ mouse WRITE setMouse NOTIFY changed)
    Q_PROPERTY(QVariantMap trackpad READ trackpad WRITE setTrackpad NOTIFY changed)
    Q_PROPERTY(QVariantMap screen READ screen WRITE setScreen NOTIFY changed)
    Q_PROPERTY(QString wallpaper READ wallpaper WRITE setWallpaper NOTIFY changed)
public:
    explicit MockStub(QObject *parent = nullptr) : QObject(parent) {}
    bool connected() const { return false; }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool e) { if (m_enabled != e) { m_enabled = e; emit changed(); } }
    bool available() const { return true; }
    QString route() const { return QStringLiteral("wifi"); }
    QString viewer() const { return {}; }
    double fps() const { return 60.0; }
    bool shotSelecting() const { return m_shotSelecting; }
    void setShotSelecting(bool s) { if (m_shotSelecting != s) { m_shotSelecting = s; emit changed(); } }
    bool busy() const { return false; }
    QString home() const { return QStringLiteral("/tmp"); }
    QString desktopWallpaper() const { return {}; }
    QVariantList gamepads() const { return {}; }
    QVariantList games() const { return {}; }
    QVariantMap mouse() const { return m_mouse; }
    void setMouse(const QVariantMap &v) { m_mouse = v; }
    QVariantMap trackpad() const { return m_trackpad; }
    void setTrackpad(const QVariantMap &v) { m_trackpad = v; }
    QVariantMap screen() const { return m_screen; }
    void setScreen(const QVariantMap &v) { m_screen = v; }
    QString wallpaper() const { return m_wallpaper; }
    void setWallpaper(const QString &w) { m_wallpaper = w; }
    Q_INVOKABLE void tap(int) {}
    Q_INVOKABLE bool take(const QRectF &) { return true; }
    Q_INVOKABLE bool takeTempOcr(const QRectF &) { return true; }
    Q_INVOKABLE void pin(const QString &) {}
    Q_INVOKABLE void stop(qint64) {}
    Q_INVOKABLE void run(const QString &, const QString &, double, const QVariantList &, bool) {}
    Q_INVOKABLE void setTarget(QObject *, const QString &, const QString &) {}
    Q_INVOKABLE bool previewable(const QString &) const { return false; }
    Q_INVOKABLE void injectKey(bool, int, int, const QString &) {}
signals:
    void changed();
    void deskWindow(QObject *toplevel, QObject *xdgSurface);
    void exited(qint64 pid, const QString &name, int code);
    void gamepadsChanged();
    void brightnessShown(int percent);
    void volumeKey(int step);
    void screenshotKey(int key);
    void saved(const QString &path, const QString &thumb, const QSize &size, bool folderCreated);
    void ocrReady(const QString &path);
    void failed(const QString &why);
private:
    bool m_enabled = true;
    bool m_shotSelecting = false;
    QVariantMap m_mouse, m_trackpad, m_screen;
    QString m_wallpaper;
};

class StubQuickItem : public QQuickItem {
    Q_OBJECT
public:
    explicit StubQuickItem(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
};

class StubWebSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QRectF outline MEMBER m_outline)
    Q_PROPERTY(qreal corner MEMBER m_corner)
    Q_PROPERTY(qreal pixel MEMBER m_pixel)
    Q_PROPERTY(bool opaque MEMBER m_opaque)
    Q_PROPERTY(bool paintEnabled MEMBER m_paintEnabled)
    Q_PROPERTY(bool pointerFrames MEMBER m_pointerFrames)
    Q_PROPERTY(bool touchToPointer MEMBER m_touchToPointer)
    Q_PROPERTY(QString touchMode MEMBER m_touchMode)
    Q_PROPERTY(int touchScrollSpeed MEMBER m_touchScrollSpeed)
    Q_PROPERTY(QObject *shellSurface MEMBER m_shellSurface)
    Q_PROPERTY(QQuickItem *moveItem MEMBER m_moveItem)
    Q_PROPERTY(QObject *surface READ surface NOTIFY surfaceChanged)
public:
    explicit StubWebSurface(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
    QObject *surface() const { return nullptr; }
signals:
    void pointerPressed();
    void hapticRequested(int ms);
    void surfaceChanged();
    void surfaceDestroyed();
private:
    QRectF m_outline;
    qreal m_corner = 0;
    qreal m_pixel = 1;
    bool m_opaque = false;
    bool m_paintEnabled = true;
    bool m_pointerFrames = false;
    bool m_touchToPointer = false;
    QString m_touchMode;
    int m_touchScrollSpeed = 100;
    QObject *m_shellSurface = nullptr;
    QQuickItem *m_moveItem = nullptr;
};

class StubAndroidMove : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QQuickItem *surface MEMBER m_surface)
    Q_PROPERTY(QString pkg MEMBER m_pkg)
    Q_PROPERTY(int hiddenPx MEMBER m_hiddenPx)
    Q_PROPERTY(QVariantList tasks MEMBER m_tasks)
    Q_PROPERTY(bool resizing READ resizing NOTIFY resizingChanged)
public:
    explicit StubAndroidMove(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
    bool resizing() const { return false; }
    Q_INVOKABLE void setPreview(const QRectF &) {}
    Q_INVOKABLE void commitResize() {}
signals:
    void wantTasks();
    void moveTask(const QRectF &from, const QRectF &to);
    void resizeTask(const QRectF &from, const QRectF &to);
    void resizingChanged();
private:
    QQuickItem *m_surface = nullptr;
    QString m_pkg;
    int m_hiddenPx = 0;
    QVariantList m_tasks;
};

class StubAndroidSurface : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject *surface MEMBER m_surface)
    Q_PROPERTY(bool paintEnabled MEMBER m_paintEnabled)
    Q_PROPERTY(bool focusOnClick MEMBER m_focusOnClick)
public:
    explicit StubAndroidSurface(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
signals:
    void surfaceDestroyed();
private:
    QObject *m_surface = nullptr;
    bool m_paintEnabled = true;
    bool m_focusOnClick = true;
};

class StubDisplayVideoPlane : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject *decoder MEMBER m_decoder)
    Q_PROPERTY(int plane MEMBER m_plane)
public:
    explicit StubDisplayVideoPlane(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
private:
    QObject *m_decoder = nullptr;
    int m_plane = 0;
};

class StubCursorOverlay : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(qreal cursorScale MEMBER m_cursorScale)
public:
    explicit StubCursorOverlay(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
private:
    qreal m_cursorScale = 1.0;
};

class StubFilesModel : public QAbstractListModel {
    Q_OBJECT
    Q_PROPERTY(QString location MEMBER m_location NOTIFY locationChanged)
    Q_PROPERTY(bool showHidden MEMBER m_showHidden NOTIFY showHiddenChanged)
    Q_PROPERTY(QString sortKey MEMBER m_sortKey NOTIFY sortChanged)
    Q_PROPERTY(bool descending MEMBER m_descending NOTIFY sortChanged)
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)
    Q_PROPERTY(bool trash READ trash NOTIFY locationChanged)
    Q_PROPERTY(bool starredPlace READ starredPlace NOTIFY locationChanged)
    Q_PROPERTY(bool readable READ readable NOTIFY countChanged)
public:
    explicit StubFilesModel(QObject *parent = nullptr) : QAbstractListModel(parent) {}
    int rowCount(const QModelIndex & = {}) const override { return 0; }
    QVariant data(const QModelIndex &, int) const override { return {}; }
    bool trash() const { return m_location == QLatin1String("trash:"); }
    bool starredPlace() const { return m_location == QLatin1String("starred:"); }
    bool readable() const { return true; }
    Q_INVOKABLE QString pathAt(int) const { return {}; }
    Q_INVOKABLE bool isDirAt(int) const { return false; }
    Q_INVOKABLE int indexOf(const QString &) const { return -1; }
    Q_INVOKABLE QVariantMap get(int) const { return {}; }
    Q_INVOKABLE void reload() {}
    Q_INVOKABLE int find(const QString &, int) const { return -1; }
signals:
    void locationChanged();
    void showHiddenChanged();
    void sortChanged();
    void countChanged();
private:
    QString m_location;
    bool m_showHidden = false;
    QString m_sortKey = QStringLiteral("name");
    bool m_descending = false;
};

class StubTermView : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject *session MEMBER m_session NOTIFY sessionChanged)
    Q_PROPERTY(QString fontFamily MEMBER m_fontFamily NOTIFY fontChanged)
    Q_PROPERTY(qreal fontSize MEMBER m_fontSize NOTIFY fontChanged)
    Q_PROPERTY(qreal pixel MEMBER m_pixel NOTIFY pixelChanged)
    Q_PROPERTY(bool blink MEMBER m_blink NOTIFY blinkChanged)
    Q_PROPERTY(int cols READ cols NOTIFY gridChanged)
    Q_PROPERTY(int rows READ rows NOTIFY gridChanged)
    Q_PROPERTY(qreal cellWidth READ cellWidth NOTIFY fontChanged)
    Q_PROPERTY(qreal cellHeight READ cellHeight NOTIFY fontChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY selectionChanged)
    Q_PROPERTY(bool commandKeys READ commandKeys CONSTANT)
public:
    explicit StubTermView(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
    int cols() const { return 80; }
    int rows() const { return 24; }
    qreal cellWidth() const { return 8.0; }
    qreal cellHeight() const { return 16.0; }
    bool hasSelection() const { return false; }
    bool commandKeys() const { return true; }
    Q_INVOKABLE void copy() {}
    Q_INVOKABLE void paste() {}
    Q_INVOKABLE void clearSelection() {}
    Q_INVOKABLE void insert(const QString &) {}
    Q_INVOKABLE void sendRaw(const QString &) {}
signals:
    void sessionChanged();
    void fontChanged();
    void pixelChanged();
    void blinkChanged();
    void gridChanged();
    void selectionChanged();
    void shortcut(const QString &name, int arg);
    void menuRequested(qreal x, qreal y);
private:
    QObject *m_session = nullptr;
    QString m_fontFamily = QStringLiteral("monospace");
    qreal m_fontSize = 13.0;
    qreal m_pixel = 1.0;
    bool m_blink = false;
};

class StubVideoPlane : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(QObject *video MEMBER m_video NOTIFY videoChanged)
    Q_PROPERTY(int plane MEMBER m_plane NOTIFY planeChanged)
public:
    explicit StubVideoPlane(QQuickItem *parent = nullptr) : QQuickItem(parent) {}
signals:
    void videoChanged();
    void planeChanged();
private:
    QObject *m_video = nullptr;
    int m_plane = 0;
};

class StubObject : public QObject {
    Q_OBJECT
public:
    explicit StubObject(QObject *parent = nullptr) : QObject(parent) {}
};

class SolarisQmlTestSetup : public QObject {
    Q_OBJECT
public:
    SolarisQmlTestSetup() = default;

public slots:
    void qmlEngineAvailable(QQmlEngine *engine)
    {
        m_tmpDir = std::make_unique<QTemporaryDir>();

        qmlRegisterType<MonolithSurface>("Popka.Design", 1, 0, "MonolithSurface");
        qmlRegisterType<SpringValue>("Naomi.Tablet", 1, 0, "SpringValue");
        qmlRegisterType<StubWebSurface>("Naomi.Desk", 1, 0, "WebSurface");
        qmlRegisterType<StubAndroidSurface>("Naomi.Desk", 1, 0, "AndroidSurface");
        qmlRegisterType<StubAndroidMove>("Naomi.Desk", 1, 0, "AndroidMove");
        qmlRegisterType<StubTermView>("Naomi.Desk", 1, 0, "TermView");
        qmlRegisterType<StubQuickItem>("Naomi.Desk", 1, 0, "SoundEqualizer");
        qmlRegisterType<StubQuickItem>("Naomi.Desk", 1, 0, "MonitorGraph");
        qmlRegisterType<StubFilesModel>("Naomi.Files", 1, 0, "FilesModel");
        qmlRegisterType<StubVideoPlane>("Naomi.Preview", 1, 0, "VideoPlane");
        qmlRegisterUncreatableType<StubObject>("Naomi.Preview", 1, 0, "PreviewVideo", QStringLiteral("naomiPreview.video"));
        qmlRegisterType<StubDisplayVideoPlane>("Naomi.DisplayRx", 1, 0, "DisplayVideoPlane");
        qmlRegisterType<StubCursorOverlay>("Naomi.DisplayRx", 1, 0, "CursorOverlay");

        m_solaris = std::make_unique<SolarisSettings>();
        m_solaris->setStorageDir(m_tmpDir->path());
        m_solaris->setActiveShellMode(QStringLiteral("solaris"));

        m_widgets = std::make_unique<WidgetLayoutController>();
        m_widgets->setStorageDir(m_tmpDir->path());

        m_omni = std::make_unique<OmniSearchModel>();
        m_wm = std::make_unique<TabletWindowManager>();
        m_catalog = std::make_unique<AppCatalogController>(m_omni.get(), m_wm.get());
        m_catalog->setStorageDir(m_tmpDir->path());

        m_bridge = std::make_unique<TabletStatusBridge>();
        m_dropShelf = std::make_unique<DropShelfModel>();
        m_springs = std::make_unique<SpringEngine>();
        m_gesture = std::make_unique<SystemGestureRecognizer>();
        m_rotation = std::make_unique<RotationAnimator>();
        m_profiles = std::make_unique<AppSceneProfileRegistry>();

        m_desk = std::make_unique<MockDesk>();
        m_display = std::make_unique<MockDisplay>();
        m_power = std::make_unique<MockPower>();
        m_phone = std::make_unique<MockPhone>();
        m_keyboard = std::make_unique<MockKeyboard>();
        m_sysTools = std::make_unique<MockSystemTools>();
        m_displayRx = std::make_unique<MockDisplayRx>();
        m_android = std::make_unique<MockAndroid>();
        m_stub = std::make_unique<MockStub>();

        QQmlContext *ctx = engine->rootContext();
        ctx->setContextProperty(QStringLiteral("naomiSolaris"), m_solaris.get());
        ctx->setContextProperty(QStringLiteral("naomiWidgets"), m_widgets.get());
        ctx->setContextProperty(QStringLiteral("naomiAppCatalog"), m_catalog.get());
        ctx->setContextProperty(QStringLiteral("naomiOmniSearch"), m_omni.get());
        ctx->setContextProperty(QStringLiteral("naomiWM"), m_wm.get());
        ctx->setContextProperty(QStringLiteral("naomiTabletBridge"), m_bridge.get());
        ctx->setContextProperty(QStringLiteral("naomiDropShelf"), m_dropShelf.get());
        ctx->setContextProperty(QStringLiteral("naomiSprings"), m_springs.get());
        ctx->setContextProperty(QStringLiteral("naomiGesture"), m_gesture.get());
        ctx->setContextProperty(QStringLiteral("naomiRotation"), m_rotation.get());
        ctx->setContextProperty(QStringLiteral("naomiProfiles"), m_profiles.get());
        ctx->setContextProperty(QStringLiteral("naomiDesk"), m_desk.get());
        ctx->setContextProperty(QStringLiteral("naomiDisplay"), m_display.get());
        ctx->setContextProperty(QStringLiteral("naomiPower"), m_power.get());
        ctx->setContextProperty(QStringLiteral("naomiPhone"), m_phone.get());
        ctx->setContextProperty(QStringLiteral("naomiKeyboard"), m_keyboard.get());
        ctx->setContextProperty(QStringLiteral("naomiSystemTools"), m_sysTools.get());
        ctx->setContextProperty(QStringLiteral("naomiDisplayRx"), m_displayRx.get());
        ctx->setContextProperty(QStringLiteral("naomiAndroid"), m_android.get());
        ctx->setContextProperty(QStringLiteral("naomiApps"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiGames"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiPadKeys"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiStream"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiFiles"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiPreview"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiShot"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiHaptics"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiForce"), m_stub.get());
        ctx->setContextProperty(QStringLiteral("naomiSpell"), nullptr);
    }

private:
    std::unique_ptr<QTemporaryDir> m_tmpDir;
    std::unique_ptr<SolarisSettings> m_solaris;
    std::unique_ptr<WidgetLayoutController> m_widgets;
    std::unique_ptr<OmniSearchModel> m_omni;
    std::unique_ptr<TabletWindowManager> m_wm;
    std::unique_ptr<AppCatalogController> m_catalog;
    std::unique_ptr<TabletStatusBridge> m_bridge;
    std::unique_ptr<DropShelfModel> m_dropShelf;
    std::unique_ptr<SpringEngine> m_springs;
    std::unique_ptr<SystemGestureRecognizer> m_gesture;
    std::unique_ptr<RotationAnimator> m_rotation;
    std::unique_ptr<AppSceneProfileRegistry> m_profiles;
    std::unique_ptr<MockDesk> m_desk;
    std::unique_ptr<MockDisplay> m_display;
    std::unique_ptr<MockPower> m_power;
    std::unique_ptr<MockPhone> m_phone;
    std::unique_ptr<MockKeyboard> m_keyboard;
    std::unique_ptr<MockSystemTools> m_sysTools;
    std::unique_ptr<MockDisplayRx> m_displayRx;
    std::unique_ptr<MockAndroid> m_android;
    std::unique_ptr<MockStub> m_stub;
};

} // namespace

QUICK_TEST_MAIN_WITH_SETUP(tst_solaris_qml, SolarisQmlTestSetup)

#include "tst_solaris_qml_main.moc"
