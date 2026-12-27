#include <QtTest/QtTest>

#include "android_apps.h"
#include "app_catalog_controller.h"
#include "display_stats.h"
#include "g2_squircle.h"
#include "gesture_recognizer.h"
#include "monolith_surface.h"
#include "omni_search_model.h"
#include "solaris_settings.h"
#include "tablet_status_bridge.h"
#include "tablet_window_manager.h"
#include "widget_layout_controller.h"

#include <QAbstractItemModel>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <cmath>
#include <vector>

using namespace naomi::compositor;
using namespace naomi::touch;

namespace {

int g_lastAppliedHz = 0;
double g_lastAppliedWarmth = -1.0;

bool mockSetRefresh(int hz)
{
    g_lastAppliedHz = hz;
    return hz > 0;
}

int mockRefreshRates(int *out, int capacity)
{
    static constexpr int kRates[] = {30, 48, 50, 60, 90, 120, 144};
    constexpr int n = int(sizeof(kRates) / sizeof(kRates[0]));
    if (!out || capacity <= 0)
        return n;
    const int count = std::min(n, capacity);
    for (int i = 0; i < count; ++i)
        out[i] = kRates[i];
    return count;
}

bool mockSetWarmth(double warmth)
{
    g_lastAppliedWarmth = warmth;
    return true;
}

TouchFrame makeSingleTouch(int32_t id, int64_t tsNs, float x, float y, bool down, bool up)
{
    TouchFrame f{};
    f.timestampNs = tsNs;
    f.activeCount = up ? 0 : 1;
    f.points[0].trackingId = id;
    f.points[0].active = !up;
    f.points[0].down = down;
    f.points[0].up = up;
    f.points[0].x = x;
    f.points[0].y = y;
    return f;
}

TouchFrame makeThreeFingerTouch(int64_t tsNs, float cx, float cy, bool down, bool up)
{
    TouchFrame f{};
    f.timestampNs = tsNs;
    f.activeCount = up ? 0 : 3;
    const float offsets[3] = {-40.0f, 0.0f, 40.0f};
    for (int i = 0; i < 3; ++i) {
        f.points[size_t(i)].trackingId = i + 1;
        f.points[size_t(i)].active = !up;
        f.points[size_t(i)].down = down;
        f.points[size_t(i)].up = up;
        f.points[size_t(i)].x = cx + offsets[i];
        f.points[size_t(i)].y = cy;
    }
    return f;
}

QVariantMap findWidgetById(const QVariantList &items, const QString &id)
{
    for (const QVariant &v : items) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id)
            return m;
    }
    return {};
}

} // namespace

class SolarisControllersTest : public QObject {
    Q_OBJECT

private slots:
    void testWidgetLayoutGridDualOrientationAndQuota();
    void testWidgetLayoutNotesAndCorruptionRecovery();
    void testSolarisSettingsPersistenceEnvAndRecovery();
    void testAppCatalogDeduplicationPinningResolveAndPerf();
    void testOmniSearchResultsModelIncremental();
    void testGestureRecognizerLockScreenAndTopCorners();
    void testGestureRecognizerBottomCornersExclusionAndSuppression();
    void testTabletWindowManagerFixes();
    void testTabletStatusBridgeNotificationAppIcon();
    void testMonolithSurfaceGeometryCacheAndFallback();
    void testDisplayStatsVrrArbitrationAndDaylightClamp();
    void testAndroidAppsLaunchTtlAndSessionGone();
};

void SolarisControllersTest::testWidgetLayoutGridDualOrientationAndQuota()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    WidgetLayoutController ctrl;
    ctrl.setStorageDir(tmp.path());
    QCOMPARE(ctrl.orientation(), QStringLiteral("landscape"));
    QCOMPARE(ctrl.count(), 0);

    // Unknown widget type must be rejected by static whitelist
    QCOMPARE(ctrl.addWidget(QStringLiteral("malicious_widget")), QString());
    QCOMPARE(ctrl.count(), 0);

    const QString wClock = ctrl.addWidget(QStringLiteral("clock"));
    const QString wNotes = ctrl.addWidget(QStringLiteral("notes"));
    QVERIFY(!wClock.isEmpty());
    QVERIFY(!wNotes.isEmpty());
    QCOMPARE(ctrl.count(), 2);

    // Verify no collision & valid bounds in landscape (12x7)
    const QVariantMap clockLand = findWidgetById(ctrl.items(), wClock);
    const QVariantMap notesLand = findWidgetById(ctrl.items(), wNotes);
    QCOMPARE(clockLand.value(QStringLiteral("col")).toInt(), 0);
    QCOMPARE(clockLand.value(QStringLiteral("row")).toInt(), 0);
    QCOMPARE(clockLand.value(QStringLiteral("colSpan")).toInt(), 4);
    QCOMPARE(notesLand.value(QStringLiteral("col")).toInt(), 4);
    QCOMPARE(notesLand.value(QStringLiteral("row")).toInt(), 0);

    // Moving notes onto clock must fail (collision)
    QVERIFY(!ctrl.moveWidget(wNotes, 0, 0));
    // Moving out of bounds must fail
    QVERIFY(!ctrl.moveWidget(wNotes, 10, 0));
    // Valid move succeeds
    QVERIFY(ctrl.moveWidget(wNotes, 0, 2));
    // Min span check (clock min is 3x2)
    QVERIFY(!ctrl.resizeWidget(wClock, 2, 2));
    QVERIFY(!ctrl.resizeWidget(wClock, 4, 1));
    // Resize clock wider than portrait grid width (> 7 cols): 10x2
    QVERIFY(ctrl.resizeWidget(wClock, 10, 2));

    // Config persistence
    const QVariantMap cfg{{QStringLiteral("primaryAppId"), QStringLiteral("web")},
                          {QStringLiteral("secondaryAppId"), QStringLiteral("term")}};
    QVERIFY(ctrl.setWidgetConfig(wClock, cfg));

    // Switch to portrait (7x12): greedy-packer must clamp colSpan=10 -> 7 and place cleanly without overlap
    ctrl.setOrientation(QStringLiteral("portrait"));
    QCOMPARE(ctrl.gridColumns(), 7);
    QCOMPARE(ctrl.gridRows(), 12);
    const QVariantMap clockPort = findWidgetById(ctrl.items(), wClock);
    const QVariantMap notesPort = findWidgetById(ctrl.items(), wNotes);
    QVERIFY(clockPort.value(QStringLiteral("placed")).toBool());
    QCOMPARE(clockPort.value(QStringLiteral("colSpan")).toInt(), 7);
    QVERIFY(notesPort.value(QStringLiteral("placed")).toBool());
    QVERIFY(notesPort.value(QStringLiteral("row")).toInt() >= 2);

    // Switching back to landscape preserves original 10x2 layout
    ctrl.setOrientation(QStringLiteral("landscape"));
    const QVariantMap clockLandBack = findWidgetById(ctrl.items(), wClock);
    QCOMPARE(clockLandBack.value(QStringLiteral("colSpan")).toInt(), 10);
    QCOMPARE(clockLandBack.value(QStringLiteral("config")).toMap(), cfg);

    // Fill up to quota maxWidgets=16 using battery (2x2) widgets -> 17th must return ""
    QTemporaryDir quotaDir;
    QVERIFY(quotaDir.isValid());
    WidgetLayoutController quotaCtrl;
    quotaCtrl.setStorageDir(quotaDir.path());
    for (int i = 0; i < WidgetLayoutController::kMaxWidgets; ++i) {
        const QString id = quotaCtrl.addWidget(QStringLiteral("battery"));
        QVERIFY2(!id.isEmpty(), qPrintable(QStringLiteral("failed at widget #%1").arg(i)));
    }
    QCOMPARE(quotaCtrl.count(), WidgetLayoutController::kMaxWidgets);
    QCOMPARE(quotaCtrl.addWidget(QStringLiteral("battery")), QString());

    // Overflow test in portrait: pack huge widgets in landscape, then verify overflow marks placed=false
    QTemporaryDir overflowDir;
    QVERIFY(overflowDir.isValid());
    WidgetLayoutController ovCtrl;
    ovCtrl.setStorageDir(overflowDir.path());
    // 12x7 = 84 cells in landscape; add 6 notes (4x3 = 12 cells each -> 72 cells fit in landscape)
    // and resize each to 6x3 (18 cells) won't all fit, so add 7 widgets of 4x3? 6 fit in 12x7 (3x2 grid of 4x3 = 6).
    // Now resize width to 7 in landscape? Instead add 6 notes (4x3) and resize first 4 to 6x3?
    // Even simpler: 7x12 portrait = 84 cells, each 7x3 occupies 21 cells -> 4 fit (84 cells), 5th overflows!
    // In landscape 12x7, five 4x3 widgets take 60 cells (3 on row 0..2, 2 on row 3..5) -> resize first 5 to...
    // Wait: in landscape 12x7, five widgets of 4x3 fit! Resize each in landscape to 4x3; in portrait 7x12,
    // 4x3 fits at col=0 only once per 3 rows (since 4+4=8 > 7!), so at most 12/3 = 4 fit in portrait -> 5th gets placed=false!
    for (int i = 0; i < 5; ++i)
        QVERIFY(!ovCtrl.addWidget(QStringLiteral("notes")).isEmpty());
    QCOMPARE(ovCtrl.count(), 5);
    ovCtrl.setOrientation(QStringLiteral("portrait"));
    int placedCount = 0;
    int unplacedCount = 0;
    for (const QVariant &v : ovCtrl.items()) {
        if (v.toMap().value(QStringLiteral("placed")).toBool())
            ++placedCount;
        else
            ++unplacedCount;
    }
    QCOMPARE(placedCount, 4);
    QCOMPARE(unplacedCount, 1);
}

void SolarisControllersTest::testWidgetLayoutNotesAndCorruptionRecovery()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    {
        WidgetLayoutController ctrl;
        ctrl.setStorageDir(tmp.path());
        const QString n1 = ctrl.addWidget(QStringLiteral("notes"));
        QVERIFY(!n1.isEmpty());
        // Add a second widget so widgets.json.bak is created from the first valid save
        const QString c1 = ctrl.addWidget(QStringLiteral("clock"));
        QVERIFY(!c1.isEmpty());

        // Enforce maxNoteChars = 32768
        const QString oversized(WidgetLayoutController::kMaxNoteChars + 500, QLatin1Char('A'));
        ctrl.setNoteText(n1, oversized);
        QCOMPARE(ctrl.noteText(n1).size(), WidgetLayoutController::kMaxNoteChars);
        ctrl.flushNotes();

        // Write a second note version so notes.json.bak exists with first note
        ctrl.setNoteText(n1, QStringLiteral("second version"));
        ctrl.flushNotes();

        // Check 0600 permissions
        const QFileDevice::Permissions wPerms = QFileInfo(tmp.filePath(QStringLiteral("widgets.json"))).permissions();
        const QFileDevice::Permissions nPerms = QFileInfo(tmp.filePath(QStringLiteral("notes.json"))).permissions();
        QVERIFY((wPerms & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0);
        QVERIFY((nPerms & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0);
    }

    // Corrupt both main files while .bak files remain valid -> must recover from .bak
    {
        QFile wf(tmp.filePath(QStringLiteral("widgets.json")));
        QVERIFY(wf.open(QIODevice::WriteOnly | QIODevice::Truncate));
        wf.write("{broken json");
        wf.close();

        QFile nf(tmp.filePath(QStringLiteral("notes.json")));
        QVERIFY(nf.open(QIODevice::WriteOnly | QIODevice::Truncate));
        nf.write("not-json");
        nf.close();

        WidgetLayoutController recovered;
        recovered.setStorageDir(tmp.path());
        QCOMPARE(recovered.count(), 1); // recovered from .bak (before 2nd widget)
        QCOMPARE(recovered.noteText(QStringLiteral("w_1")).size(), WidgetLayoutController::kMaxNoteChars);
    }

    // Corrupt main AND remove .bak -> must quarantine to .corrupt and degrade cleanly to empty state
    {
        QFile::remove(tmp.filePath(QStringLiteral("widgets.json.bak")));
        QFile::remove(tmp.filePath(QStringLiteral("notes.json.bak")));
        QFile wf(tmp.filePath(QStringLiteral("widgets.json")));
        QVERIFY(wf.open(QIODevice::WriteOnly | QIODevice::Truncate));
        wf.write("{\"schemaVersion\":999}");
        wf.close();
        QFile nf(tmp.filePath(QStringLiteral("notes.json")));
        QVERIFY(nf.open(QIODevice::WriteOnly | QIODevice::Truncate));
        nf.write("{corrupt}");
        nf.close();

        WidgetLayoutController clean;
        clean.setStorageDir(tmp.path());
        QCOMPARE(clean.count(), 0);
        QVERIFY(QFile::exists(tmp.filePath(QStringLiteral("widgets.json.corrupt"))));
        QVERIFY(QFile::exists(tmp.filePath(QStringLiteral("notes.json.corrupt"))));
    }
}

void SolarisControllersTest::testSolarisSettingsPersistenceEnvAndRecovery()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());
    qunsetenv("NAOMI_HUD");

    {
        SolarisSettings s;
        s.setStorageDir(tmp.path());
        QCOMPARE(s.themePolarity(), QStringLiteral("dark"));
        QVERIFY(!s.isDay());
        QCOMPARE(s.rootBackdropColor(), QColor(0x0E, 0x10, 0x14));
        QVERIFY(s.bottomCornerPanels());
        QVERIFY(!s.lockScreenEnabled());
        QVERIFY(!s.reducedMotion());
        QVERIFY(s.clock24h());
        QVERIFY(!s.diagnosticHud());

        s.setThemePolarity(QStringLiteral("light"));
        QVERIFY(s.isDay());
        QCOMPARE(s.rootBackdropColor(), QColor(0xEF, 0xEA, 0xE2));
        s.setBottomCornerPanels(false);
        s.setLockScreenEnabled(true);
        s.setReducedMotion(true);
        s.setClock24h(false);
        s.setActiveShellMode(QStringLiteral("solaris"));
        QCOMPARE(s.activeShellMode(), QStringLiteral("solaris"));

        const QFileDevice::Permissions perms = QFileInfo(tmp.filePath(QStringLiteral("shell.conf"))).permissions();
        QVERIFY((perms & (QFileDevice::ReadGroup | QFileDevice::WriteGroup | QFileDevice::ReadOther | QFileDevice::WriteOther)) == 0);
    }

    // Reload from disk and check NAOMI_HUD=1 override
    {
        SolarisSettings s2;
        s2.setStorageDir(tmp.path());
        QCOMPARE(s2.themePolarity(), QStringLiteral("light"));
        QVERIFY(s2.isDay());
        QVERIFY(!s2.bottomCornerPanels());
        QVERIFY(s2.lockScreenEnabled());
        QVERIFY(s2.reducedMotion());
        QVERIFY(!s2.clock24h());
        QVERIFY(!s2.diagnosticHud());

        qputenv("NAOMI_HUD", "1");
        QVERIFY(s2.diagnosticHud());
        qunsetenv("NAOMI_HUD");
        QVERIFY(!s2.diagnosticHud());
    }

    // Corrupt shell.conf -> recover from .bak
    {
        QFile f(tmp.filePath(QStringLiteral("shell.conf")));
        QVERIFY(f.open(QIODevice::WriteOnly | QIODevice::Truncate));
        f.write("{broken");
        f.close();

        SolarisSettings s3;
        s3.setStorageDir(tmp.path());
        QCOMPARE(s3.themePolarity(), QStringLiteral("light"));
        QVERIFY(s3.lockScreenEnabled());
    }
}

void SolarisControllersTest::testAppCatalogDeduplicationPinningResolveAndPerf()
{
    QTemporaryDir tmp;
    QVERIFY(tmp.isValid());

    OmniSearchModel omni;
    TabletWindowManager wm;
    AppCatalogController catalog(&omni, &wm);
    catalog.setStorageDir(tmp.path());

    // 10 canonical flagship entries present out of the box
    QCOMPARE(catalog.catalogModel()->rowCount(), 10);

    // Deduplication: linux entry with appId "telegram" must not duplicate canonical builtin "telegram"
    QVariantList linuxApps;
    linuxApps.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("telegram")},
                                 {QStringLiteral("name"), QStringLiteral("Telegram Dup")},
                                 {QStringLiteral("program"), QStringLiteral("/usr/bin/tg")}});
    linuxApps.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("gimp")},
                                 {QStringLiteral("name"), QStringLiteral("GIMP")},
                                 {QStringLiteral("program"), QStringLiteral("/usr/bin/gimp")}});
    for (int i = 0; i < 100; ++i) {
        linuxApps.append(QVariantMap{{QStringLiteral("id"), QStringLiteral("linux_app_%1").arg(i)},
                                     {QStringLiteral("name"), QStringLiteral("Utility App %1").arg(i)},
                                     {QStringLiteral("program"), QStringLiteral("/usr/bin/true")}});
    }
    catalog.setLinuxApps(linuxApps);

    QVariantList androidApps{
        QVariantMap{{QStringLiteral("pkg"), QStringLiteral("org.telegram.messenger")},
                    {QStringLiteral("name"), QStringLiteral("Telegram Android")}},
        QVariantMap{{QStringLiteral("pkg"), QStringLiteral("com.example.reader")},
                    {QStringLiteral("name"), QStringLiteral("Moon Reader")}},
    };
    catalog.setAndroidApps(true, androidApps);

    // Total in catalogModel: 10 builtins + 101 unique linux + 2 android + 2 auto (vending, settings) = 115
    QCOMPARE(catalog.catalogModel()->rowCount(), 115);

    // In "all" with empty query, org.telegram.messenger is hidden -> 114 rows in filteredModel
    QCOMPARE(catalog.filteredModel()->rowCount(), 114);
    // When searching "telegram", both builtin Telegram and Android Telegram appear
    catalog.setSearchQuery(QStringLiteral("telegram"));
    QCOMPARE(catalog.filteredModel()->rowCount(), 2);

    // Benchmark filtering >= 100 apps (< 5 ms)
    QElapsedTimer timer;
    timer.start();
    catalog.setSearchQuery(QStringLiteral("utility app 42"));
    const qint64 elapsedNs = timer.nsecsElapsed();
    QCOMPARE(catalog.filteredModel()->rowCount(), 1);
    QVERIFY2(elapsedNs < 5'000'000LL, qPrintable(QStringLiteral("filter took %1 us").arg(elapsedNs / 1000)));
    catalog.setSearchQuery(QString());

    // Pinning + pinnedAndRecent
    catalog.togglePin(QStringLiteral("web"));
    catalog.togglePin(QStringLiteral("gimp"));
    const QVariantList pinned = catalog.pinnedAndRecent();
    QVERIFY(pinned.size() >= 2);
    QCOMPARE(pinned[0].toMap().value(QStringLiteral("entryKind")).toString(), QStringLiteral("app"));
    QCOMPARE(pinned[0].toMap().value(QStringLiteral("appId")).toString(), QStringLiteral("web"));

    // Notification resolveAppId (F0570)
    QCOMPARE(catalog.resolveAppId(QStringLiteral("Telegram Desktop")), QStringLiteral("telegram"));
    QCOMPARE(catalog.resolveAppId(QStringLiteral("Naomi Web")), QStringLiteral("web"));
    QCOMPARE(catalog.resolveAppId(QStringLiteral("Moon Reader")), QStringLiteral("com.example.reader"));

    // Launch routing + TabletWindowManager pending launch registration
    QSignalSpy builtinSpy(&catalog, &AppCatalogController::builtinLaunchRequested);
    QSignalSpy externalSpy(&catalog, &AppCatalogController::externalLaunchRequested);
    catalog.launchApp(QStringLiteral("files"), QStringLiteral("split_secondary"));
    QCOMPARE(builtinSpy.count(), 1);
    QCOMPARE(builtinSpy.at(0).at(0).toString(), QStringLiteral("files"));
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("files")), QStringLiteral("split_secondary"));

    catalog.launchApp(QStringLiteral("gimp"), QStringLiteral("freeform"));
    QCOMPARE(externalSpy.count(), 1);
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("gimp")), QStringLiteral("freeform"));
}

void SolarisControllersTest::testOmniSearchResultsModelIncremental()
{
    OmniSearchModel omni;
    QAbstractListModel *model = omni.resultsModel();
    QVERIFY(model != nullptr);

    QSignalSpy resetSpy(model, &QAbstractItemModel::modelReset);
    QSignalSpy insertSpy(model, &QAbstractItemModel::rowsInserted);
    QSignalSpy removeSpy(model, &QAbstractItemModel::rowsRemoved);
    QSignalSpy dataSpy(model, &QAbstractItemModel::dataChanged);

    omni.setQuery(QStringLiteral("2+2*10"));
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(model->rowCount() >= 1);
    QVERIFY(insertSpy.count() >= 1);

    const QHash<int, QByteArray> roles = model->roleNames();
    const int kindRole = roles.key("kind");
    const int titleRole = roles.key("title");
    const int payloadRole = roles.key("payload");
    const int accentRole = roles.key("accent");
    const int canSplitRole = roles.key("canSplit");
    QVERIFY(kindRole > 0 && titleRole > 0 && payloadRole > 0 && accentRole > 0 && canSplitRole > 0);

    const QModelIndex first = model->index(0, 0);
    QCOMPARE(model->data(first, kindRole).toString(), QStringLiteral("calc"));
    QCOMPARE(model->data(first, payloadRole).toString(), QStringLiteral("22"));
    QVERIFY(!model->data(first, accentRole).toString().isEmpty());
    QCOMPARE(model->data(first, canSplitRole).toBool(), false);

    omni.setQuery(QStringLiteral("144"));
    QCOMPARE(resetSpy.count(), 0);
    QVERIFY(dataSpy.count() >= 1 || insertSpy.count() >= 1 || removeSpy.count() >= 1);
    QCOMPARE(model->data(model->index(0, 0), kindRole).toString(), QStringLiteral("action"));
    QCOMPARE(model->data(model->index(0, 0), payloadRole).toString(), QStringLiteral("hz:144"));
}

void SolarisControllersTest::testGestureRecognizerLockScreenAndTopCorners()
{
    SystemGestureRecognizer gr;
    gr.setScreenSize(1440.0f, 900.0f);
    gr.setHasActiveWindow(true);
    gr.setBottomCornersEnabled(true);

    // 1. LockScreen blocks ALL edge and 3-finger gestures immediately
    gr.setLockScreenActive(true);
    QCOMPARE(gr.processFrame(makeSingleTouch(1, 10'000'000LL, 720.0f, 892.0f, true, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);
    QCOMPARE(gr.processFrame(makeSingleTouch(2, 20'000'000LL, 100.0f, 8.0f, true, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);
    QSignalSpy shotSpy(&gr, &SystemGestureRecognizer::threeFingerScreenshot);
    gr.processFrame(makeThreeFingerTouch(30'000'000LL, 720.0f, 300.0f, true, false));
    gr.processFrame(makeThreeFingerTouch(40'000'000LL, 720.0f, 400.0f, false, false));
    QCOMPARE(shotSpy.count(), 0);
    gr.reset(false);
    gr.setLockScreenActive(false);

    // 2. Top edge: central 36% (460.8 .. 979.2) passes straight to client with zero EdgePending
    QCOMPARE(gr.processFrame(makeSingleTouch(3, 50'000'000LL, 720.0f, 8.0f, true, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);

    // 3. TopLeft <= 32% (x=200) -> ShadeLeft
    QSignalSpy shadeStart(&gr, &SystemGestureRecognizer::shadeStarted);
    QCOMPARE(gr.processFrame(makeSingleTouch(4, 60'000'000LL, 200.0f, 8.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(4, 72'000'000LL, 202.0f, 40.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(shadeStart.count(), 1);
    QCOMPARE(shadeStart.at(0).at(0).toString(), QStringLiteral("left"));
    gr.reset(false);

    // 4. TopRight >= 68% (x=1200) -> ControlCenterRight
    QCOMPARE(gr.processFrame(makeSingleTouch(5, 80'000'000LL, 1200.0f, 8.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(5, 92'000'000LL, 1198.0f, 40.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(shadeStart.count(), 2);
    QCOMPARE(shadeStart.at(1).at(0).toString(), QStringLiteral("right"));
}

void SolarisControllersTest::testGestureRecognizerBottomCornersExclusionAndSuppression()
{
    SystemGestureRecognizer gr;
    gr.setScreenSize(1440.0f, 900.0f);
    gr.setHasActiveWindow(true);

    // 1. When !bottomCornersEnabled (tablet default), Bottom strip keeps full width [0..W]
    QSignalSpy homeStart(&gr, &SystemGestureRecognizer::homeDragStarted);
    QCOMPARE(gr.processFrame(makeSingleTouch(1, 10'000'000LL, 10.0f, 892.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(1, 22'000'000LL, 10.0f, 860.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(homeStart.count(), 1);
    gr.reset(false);

    // 2. Enable bottomCornersEnabled: BottomLeft 48x48 diagonal swipe -> ShadeLeft with positive diagVel
    gr.setBottomCornersEnabled(true);
    QSignalSpy shadeStart(&gr, &SystemGestureRecognizer::shadeStarted);
    QSignalSpy shadeFinish(&gr, &SystemGestureRecognizer::shadeFinished);
    QCOMPARE(gr.processFrame(makeSingleTouch(2, 100'000'000LL, 12.0f, 888.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(2, 108'000'000LL, 36.0f, 864.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(gr.processFrame(makeSingleTouch(2, 116'000'000LL, 96.0f, 804.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(gr.processFrame(makeSingleTouch(2, 124'000'000LL, 140.0f, 760.0f, false, true)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(shadeStart.count(), 1);
    QCOMPARE(shadeStart.at(0).at(0).toString(), QStringLiteral("left"));
    QCOMPARE(shadeFinish.count(), 1);
    QCOMPARE(shadeFinish.at(0).at(0).toString(), QStringLiteral("left"));
    QCOMPARE(shadeFinish.at(0).at(1).toBool(), true);
    QVERIFY(shadeFinish.at(0).at(2).toReal() > 0.0);
    gr.reset(false);

    // 3. BottomRight 48x48 diagonal swipe -> ControlCenterRight with positive diagVel
    QCOMPARE(gr.processFrame(makeSingleTouch(3, 200'000'000LL, 1428.0f, 888.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(3, 208'000'000LL, 1400.0f, 860.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(gr.processFrame(makeSingleTouch(3, 216'000'000LL, 1340.0f, 800.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(gr.processFrame(makeSingleTouch(3, 224'000'000LL, 1290.0f, 750.0f, false, true)),
             SystemGestureRecognizer::Decision::Consumed);
    QCOMPARE(shadeFinish.count(), 2);
    QCOMPARE(shadeFinish.at(1).at(0).toString(), QStringLiteral("right"));
    QCOMPARE(shadeFinish.at(1).at(1).toBool(), true);
    QVERIFY(shadeFinish.at(1).at(2).toReal() > 0.0);
    gr.reset(false);

    // 4. Early PassToClient when moving > 14 dp outside diagonal cone (no 180 ms wait!)
    QCOMPARE(gr.processFrame(makeSingleTouch(4, 300'000'000LL, 12.0f, 888.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(4, 308'000'000LL, 34.0f, 888.0f, false, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);

    // 5. Keyboard open disables BottomLeft/BottomRight
    gr.setKeyboardVisible(true);
    QCOMPARE(gr.processFrame(makeSingleTouch(5, 400'000'000LL, 12.0f, 865.0f, true, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);
    gr.setKeyboardVisible(false);

    // 6. Immersive guard handles bottom-left / bottom-right
    gr.setImmersiveMode(true);
    QCOMPARE(gr.processFrame(makeSingleTouch(6, 500'000'000LL, 12.0f, 888.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    QCOMPARE(gr.processFrame(makeSingleTouch(6, 510'000'000LL, 40.0f, 860.0f, false, false)),
             SystemGestureRecognizer::Decision::Consumed);
    QVERIFY(gr.immersiveHintVisible());
    QCOMPARE(gr.immersiveHintEdge(), QStringLiteral("bottom-left"));
    gr.reset(false);
    gr.setImmersiveMode(false);

    // 7. Edge exclusion band protects docked floating spine from Edge Back
    gr.setEdgeExclusionBand(+1, 300.0f, 420.0f);
    QCOMPARE(gr.processFrame(makeSingleTouch(7, 600'000'000LL, 1434.0f, 360.0f, true, false)),
             SystemGestureRecognizer::Decision::PassToClient);
    gr.reset(false);
    QCOMPARE(gr.processFrame(makeSingleTouch(8, 610'000'000LL, 1434.0f, 200.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    gr.reset(false);
    gr.setEdgeExclusionBand(0, 0.0f, 0.0f);
    QCOMPARE(gr.processFrame(makeSingleTouch(9, 620'000'000LL, 1434.0f, 360.0f, true, false)),
             SystemGestureRecognizer::Decision::DeferPending);
    gr.reset(false);

    // 8. suppressThreeFinger disables both 3-finger screenshot and workspace swipe
    gr.setSuppressThreeFinger(true);
    QSignalSpy shotSpy(&gr, &SystemGestureRecognizer::threeFingerScreenshot);
    QSignalSpy wsSpy(&gr, &SystemGestureRecognizer::threeFingerWorkspaceSwipe);
    gr.processFrame(makeThreeFingerTouch(700'000'000LL, 720.0f, 300.0f, true, false));
    gr.processFrame(makeThreeFingerTouch(710'000'000LL, 720.0f, 390.0f, false, false));
    gr.reset(false);
    gr.processFrame(makeThreeFingerTouch(720'000'000LL, 720.0f, 300.0f, true, false));
    gr.processFrame(makeThreeFingerTouch(730'000'000LL, 600.0f, 300.0f, false, false));
    QCOMPARE(shotSpy.count(), 0);
    QCOMPARE(wsSpy.count(), 0);
}

void SolarisControllersTest::testTabletWindowManagerFixes()
{
    TabletWindowManager wm;
    wm.setStageBounds(1440.0, 900.0, 20.0, 0.0);

    // F0305: recomputeImePan returns 0.0 when cursor is above keyboard or invalid (no 0.45*inset lift)
    wm.setImeMode(QStringLiteral("pan"));
    wm.setImeInsetHeight(300.0);
    wm.setCursorRect(QRectF());
    QCOMPARE(wm.imePanOffset(), 0.0);
    wm.setCursorRect(QRectF(100.0, 200.0, 4.0, 24.0)); // bottom=224 < 600
    QCOMPARE(wm.imePanOffset(), 0.0);
    wm.setCursorRect(QRectF(100.0, 700.0, 4.0, 20.0)); // bottom=720 -> overlap = 120
    QCOMPARE(wm.imePanOffset(), 120.0);

    // F0595 / F0597: unique taskId allocation across kinds and clean release on unregisterTask
    const QString t1 = wm.allocateTaskId(QStringLiteral("xdg"), QStringLiteral("telegram"));
    const QString t2 = wm.allocateTaskId(QStringLiteral("xdg"), QStringLiteral("telegram"));
    const QString a1 = wm.allocateTaskId(QStringLiteral("android"), QStringLiteral("com.demo"));
    const QString a2 = wm.allocateTaskId(QStringLiteral("android"), QStringLiteral("com.demo"));
    QCOMPARE(t1, QStringLiteral("xdg:telegram"));
    QVERIFY(t2 != t1 && t2.startsWith(QStringLiteral("xdg:telegram#")));
    QVERIFY(a1.startsWith(QStringLiteral("android:com.demo#")));
    QVERIFY(a2.startsWith(QStringLiteral("android:com.demo#")));
    QVERIFY(a1 != a2);

    // F0593: pendingGoHome is cleared when activateTask is called
    wm.registerTask(t1, QStringLiteral("telegram"), QStringLiteral("Telegram"),
                    QStringLiteral("linux"), QStringLiteral("send"), QStringLiteral("#7BCBFF"), 1001);
    wm.setPendingGoHome(true);
    QVERIFY(wm.pendingGoHome());
    wm.activateTask(t1);
    QVERIFY(!wm.pendingGoHome());

    // unresponsive flag + waylandConfigureCount
    wm.setTaskUnresponsive(t1, true);
    bool foundUnresponsive = false;
    for (const QVariant &v : wm.tasks()) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == t1)
            foundUnresponsive = m.value(QStringLiteral("unresponsive")).toBool();
    }
    QVERIFY(foundUnresponsive);
    QCOMPARE(wm.waylandConfigureCount(), quint64(0));
    wm.incrementConfigureCount();
    wm.incrementConfigureCount();
    QCOMPARE(wm.waylandConfigureCount(), quint64(2));

    // F0594 / F0596: concurrent pending launches match their own appId, newest wins, expired pruned
    const QString tokA = wm.registerPendingLaunch(QStringLiteral("web"), QStringLiteral("split_secondary"));
    const QString tokB = wm.registerPendingLaunch(QStringLiteral("telegram"), QStringLiteral("freeform"));
    QVERIFY(!tokA.isEmpty() && !tokB.isEmpty() && tokA != tokB);
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("telegram"), 1001), QStringLiteral("freeform"));
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("web"), 1002), QStringLiteral("split_secondary"));
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("web"), 1002), QString());

    wm.setPendingLaunchTtlMsForTest(1);
    wm.registerPendingLaunch(QStringLiteral("expired_app"), QStringLiteral("pip"));
    QTest::qWait(15);
    QCOMPARE(wm.consumePendingLaunchSlot(QStringLiteral("expired_app")), QString());

    wm.unregisterTask(t1);
    QVERIFY(!wm.hasTask(t1));
}

void SolarisControllersTest::testTabletStatusBridgeNotificationAppIcon()
{
    TabletStatusBridge bridge;
    bridge.clearNotifications();
    const quint32 id = bridge.pushNotification(
        QStringLiteral("Telegram"), QStringLiteral("Привет"), QStringLiteral("Сообщение"),
        1, 0, QStringLiteral("telegram-icon"));
    QVERIFY(id > 0);
    QCOMPARE(bridge.notifications().size(), 1);
    const QVariantMap item = bridge.notifications().constFirst().toMap();
    QCOMPARE(item.value(QStringLiteral("app")).toString(), QStringLiteral("Telegram"));
    QCOMPARE(item.value(QStringLiteral("appIcon")).toString(), QStringLiteral("telegram-icon"));
    QCOMPARE(item.value(QStringLiteral("title")).toString(), QStringLiteral("Привет"));
    QCOMPARE(item.value(QStringLiteral("body")).toString(), QStringLiteral("Сообщение"));
    QVERIFY(!item.value(QStringLiteral("timeText")).toString().isEmpty());
}

void SolarisControllersTest::testMonolithSurfaceGeometryCacheAndFallback()
{
    QCOMPARE(sizeof(MonolithVertex), size_t(12));

    // G2 superellipse corner points start at (1, 0) and end at (0, 1)
    const auto corner = buildG2SuperellipseCorner(17);
    QCOMPARE(corner.size(), size_t(17));
    QVERIFY(std::abs(corner.front().x() - 1.0) < 1e-6 && std::abs(corner.front().y()) < 1e-6);
    QVERIFY(std::abs(corner.back().x()) < 1e-6 && std::abs(corner.back().y() - 1.0) < 1e-6);

    // Opaque core invariant: semi-transparent fillColor is clamped to alpha=255
    MonolithSurface surf;
    surf.setFillColor(QColor(24, 27, 33, 128));
    QCOMPARE(surf.fillColor().alpha(), 255);

    // Non-rounded rectangle (cornerRadius == 0) yields 2 core triangles (6 vertices)
    const auto rectGeom = MonolithSurface::buildGeometry(
        300.0, 200.0, 0.0, 2.0, 1.0,
        QColor(0x18, 0x1B, 0x21, 0xFF), QColor(0xFF, 0xFF, 0xFF, 0x26), QColor(0xFF, 0xFF, 0xFF, 0x47));
    QCOMPARE(rectGeom.coreVertices.size(), 6);
    QVERIFY(!rectGeom.rimVertices.isEmpty());
    for (const MonolithVertex &v : rectGeom.coreVertices)
        QCOMPARE(v.a, uint8_t(255));

    // Rounded G2 squircle geometry has > 6 core vertices and AA outer skirt with alpha=0
    const auto g2Geom = MonolithSurface::buildGeometry(
        400.0, 260.0, 18.0, 2.0, 1.0,
        QColor(0x18, 0x1B, 0x21, 0xFF), QColor(0xFF, 0xFF, 0xFF, 0x26), QColor(0xFF, 0xFF, 0xFF, 0x47));
    QVERIFY(g2Geom.coreVertices.size() > 60);
    bool sawZeroAlpha = false;
    for (const MonolithVertex &v : g2Geom.rimVertices) {
        if (v.a == 0) {
            sawZeroAlpha = true;
            break;
        }
    }
    QVERIFY(sawZeroAlpha);

    // Zero-size item produces empty geometry
    const auto emptyGeom = MonolithSurface::buildGeometry(
        0.0, 200.0, 18.0, 2.0, 1.0,
        QColor(0x18, 0x1B, 0x21, 0xFF), QColor(0xFF, 0xFF, 0xFF, 0x26), QColor(0xFF, 0xFF, 0xFF, 0x47));
    QVERIFY(emptyGeom.coreVertices.isEmpty());

    // CacheKey comparison detects property changes
    MonolithSurface::CacheKey k1{400.0, 260.0, 18.0, 2.0, 1.0, 0xFF181B21u, 0x26FFFFFFu, 0x47FFFFFFu, false};
    MonolithSurface::CacheKey k2 = k1;
    QVERIFY(k1 == k2);
    k2.cornerRadius = 24.0;
    QVERIFY(k1 != k2);

    // Shader probe fallback when NAOMI_SHADER_DIR lacks .qsb files vs present
    QTemporaryDir shaderTmp;
    QVERIFY(shaderTmp.isValid());
    qputenv("NAOMI_SHADER_DIR", shaderTmp.path().toUtf8());
    QVERIFY(!MonolithSurface::rimShadersAvailable());

    auto writeDummyQsb = [&](const QString &name) {
        QFile f(shaderTmp.filePath(name));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QByteArray(64, 'Q'));
        f.close();
    };
    writeDummyQsb(QStringLiteral("monolith_rim.vert.qsb"));
    writeDummyQsb(QStringLiteral("monolith_rim.frag.qsb"));
    QVERIFY(MonolithSurface::rimShadersAvailable());
    qunsetenv("NAOMI_SHADER_DIR");
}

void SolarisControllersTest::testDisplayStatsVrrArbitrationAndDaylightClamp()
{
    DisplayStats ds;
    g_lastAppliedHz = 0;
    g_lastAppliedWarmth = -1.0;
    ds.setPlatformCallbacksForTest(&mockSetRefresh, &mockRefreshRates, &mockSetWarmth, 120);

    // selectableRefreshRates excludes 30 Hz m_idleHz
    const QVariantList selectable = ds.selectableRefreshRates();
    QCOMPARE(selectable.size(), 6);
    QVERIFY(!selectable.contains(30));
    QCOMPARE(selectable.first().toInt(), 48);
    QCOMPARE(selectable.last().toInt(), 144);

    // Unified VRR arbitration: PiP > thermalCap > appProfileHz > baseRefreshHz
    QVERIFY(ds.setRefresh(144));
    QCOMPARE(ds.baseRefreshHz(), 144);
    QCOMPARE(g_lastAppliedHz, 144);

    QVERIFY(ds.setAppRefreshOverride(120));
    QCOMPARE(ds.appOverrideHz(), 120);
    QCOMPARE(g_lastAppliedHz, 120);

    ds.setThermalCapHz(90);
    QCOMPARE(g_lastAppliedHz, 90);

    ds.setPipRefreshOverride(60);
    QCOMPARE(g_lastAppliedHz, 60);

    // Global refresh change while PiP active updates baseRefreshHz without breaking PiP 60 Hz
    QVERIFY(ds.setRefresh(120));
    QCOMPARE(ds.baseRefreshHz(), 120);
    QCOMPARE(g_lastAppliedHz, 60);

    // App focus change while PiP active does not break PiP 60 Hz
    QVERIFY(ds.setAppRefreshOverride(144));
    QCOMPARE(g_lastAppliedHz, 60);

    // Exiting PiP falls back to min(app=144, thermalCap=90) = 90 Hz
    ds.setPipRefreshOverride(0);
    QCOMPARE(g_lastAppliedHz, 90);

    // Clearing thermal cap restores app override 144 Hz, clearing app restores base 120 Hz
    ds.setThermalCapHz(0);
    QCOMPARE(g_lastAppliedHz, 144);
    QVERIFY(ds.setAppRefreshOverride(0));
    QCOMPARE(g_lastAppliedHz, 120);

    // Daylight clamp idempotency & warmth restoration
    QVERIFY(ds.setNightWarmth(0.45));
    QCOMPARE(ds.effectiveNightWarmth(), 0.45);
    QVERIFY(std::abs(g_lastAppliedWarmth - 0.45) < 1e-6);

    ds.setDaylightClamp(true);
    QCOMPARE(ds.effectiveNightWarmth(), 0.0);
    QVERIFY(std::abs(g_lastAppliedWarmth) < 1e-6);

    // Calling setDaylightClamp(true) twice must be idempotent (must not overwrite saved warmth with 0.0)
    ds.setDaylightClamp(true);
    ds.setDaylightClamp(false);
    QCOMPARE(ds.effectiveNightWarmth(), 0.45);
    QVERIFY(std::abs(g_lastAppliedWarmth - 0.45) < 1e-6);
}

void SolarisControllersTest::testAndroidAppsLaunchTtlAndSessionGone()
{
    AndroidApps android(QStringLiteral("wayland-test-solaris"));
    QCOMPARE(android.launchingCount(), 0);
    QVERIFY(!android.seen());

    android.setSeen(true, 400);
    QVERIFY(android.seen());
    android.setSeen(false, 400);
    QVERIFY(!android.seen());

    // F0592: 90 s TTL pruning, markWindowShown, and sessionGone cleanup
    QSignalSpy spy(&android, &AndroidApps::launchingChanged);
    android.simulateLaunchForTest(QStringLiteral("com.fresh.app"), 5000);
    android.simulateLaunchForTest(QStringLiteral("com.stale.app"), 95000);
    QCOMPARE(android.launchingCount(), 2);

    android.pruneExpiredLaunches();
    QCOMPARE(android.launchingCount(), 1);
    QCOMPARE(android.launchingPackages(), QStringList{QStringLiteral("com.fresh.app")});

    android.markWindowShown(QStringLiteral("com.fresh.app"));
    QCOMPARE(android.launchingCount(), 0);

    android.simulateLaunchForTest(QStringLiteral("com.crashed.session"), 1000);
    QCOMPARE(android.launchingCount(), 1);
    android.simulateSessionGoneForTest();
    QCOMPARE(android.launchingCount(), 0);
    QVERIFY(spy.count() >= 4);
}

QTEST_MAIN(SolarisControllersTest)
#include "tst_solaris_controllers.moc"
