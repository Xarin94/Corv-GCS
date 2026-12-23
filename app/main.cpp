// CORV GCS - Qt Quick application entry point.
//
//   corv-gcs [--connect tcp:HOST:PORT | udp:HOST:PORT | serial:PORT:BAUD |
//             dji-tcp:HOST:PORT | dji-udp::PORT | dji-serial:PORT:]
//
// --connect opens a link at start (SITL tests), as the CONNECT button would.
#include "DebugServer.h"
#include "TestDriver.h"
#include "core/DataRoot.h"
#include "core/DebugLog.h"
#include "core/ElectronSettings.h"
#include "core/Settings.h"
#include "terrain/TileStore.h"
#include "ui/ReplayController.h"
#include "ui/GcsController.h"
#include "ui/Language.h"
#include "ui/PlanController.h"
#include "ui/TextFocusGuard.h"

#include <QCommandLineParser>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QPalette>
#include <QStyleHints>
#include <QIcon>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <memory>
#include <QtQml/qqmlextensionplugin.h>

using namespace Qt::StringLiterals;

Q_IMPORT_QML_PLUGIN(Corv_UiPlugin)
Q_IMPORT_QML_PLUGIN(Corv_GpuPlugin)

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

// Laptops: ask the driver for the dedicated GPU (was --force_high_performance_gpu in Electron)
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <QtCore/qcoreapplication_platform.h>
#include <sys/system_properties.h>
#endif

using namespace corv;

namespace {
#ifdef Q_OS_ANDROID
/// A phone or tablet with the memory of a flagship has the GPU to match.
bool highEndDevice()
{
    QFile f(u"/proc/meminfo"_s);
    if (!f.open(QIODevice::ReadOnly)) return false;
    for (const QByteArray &line : f.readAll().split('\n'))
        if (line.startsWith("MemTotal:")) return line.mid(9).trimmed().split(' ').value(0).toLongLong() >= 7LL * 1024 * 1024;   // kB
    return false;
}

/// A phone or tablet: the 3D view set for its class from the first start (SYS CONFIG -> 3D VIEW
/// changes each). A modest one draws light: a vertex every ~30 m, ECO resolution, small satellite
/// images, no zoom 17-20 detail. A flagship draws at the screen's resolution with larger images
/// and the zoom 18 detail around the aircraft (light terrain still: 30 m is the data's own).
void seedMobileDefaults()
{
    Settings &st = Settings::instance();
    const bool high = highEndDevice();
    struct Default { QString key, light, high, v1; };   // v1: what the first Android builds set everywhere
    const Default defaults[] = {
        {u"terrainDetail"_s, u"light"_s, u"light"_s, u"light"_s},
        {u"terrainRadiusM"_s, u"15000"_s, u"20000"_s, u"15000"_s},
        {u"satelliteRadiusM"_s, u"5000"_s, u"10000"_s, u"5000"_s},
        {u"satDetailMaxZoom"_s, u"16"_s, u"18"_s, u"16"_s},     // 16: the zoom 17-20 clipmaps off
        {u"renderQuality"_s, u"eco"_s, u"native"_s, u"eco"_s},   // eco: a pixel per point, a third of a phone's
        {u"renderFpsCap"_s, u"30"_s, u"30"_s, u"30"_s},
        {u"satImageMax"_s, u"1024"_s, u"2048"_s, QString()},     // largest satellite image side of a chunk
    };
    // A key still at what the first builds seeded moves to this class's value; one the operator
    // changed stays
    const bool fromV1 = st.value(u"mobileDefaults"_s, 0).toInt() < 2;
    for (const Default &d : defaults) {
        const QString want = high ? d.high : d.light;
        if (!st.contains(d.key) || (fromV1 && !d.v1.isEmpty() && st.value(d.key).toString() == d.v1)) st.setValue(d.key, want);
    }
    st.setValue(u"mobileDefaults"_s, 2);
    LOG_I("app") << "3D view defaults for a" << (high ? "flagship" : "modest") << "phone or tablet";
}

/// The screen on while the ground station is in front, and the Wi-Fi multicast lock:
/// without it the Wi-Fi chip drops the broadcast MAVLink of a telemetry bridge.
void androidKeepAwake()
{
    QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
        QJniObject activity = QNativeInterface::QAndroidApplication::context();
        if (!activity.isValid() || !QNativeInterface::QAndroidApplication::isActivityContext()) return;
        QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
        if (window.isValid()) window.callMethod<void>("addFlags", "(I)V", 0x00000080);   // FLAG_KEEP_SCREEN_ON
    });
    QJniObject context = QNativeInterface::QAndroidApplication::context();
    QJniObject wifi = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
                                               QJniObject::fromString(u"wifi"_s).object<jstring>());
    if (!wifi.isValid()) return;
    static QJniObject lock = wifi.callObjectMethod("createMulticastLock", "(Ljava/lang/String;)Landroid/net/wifi/WifiManager$MulticastLock;",
                                                   QJniObject::fromString(u"corv-gcs"_s).object<jstring>());
    if (!lock.isValid()) return;
    lock.callMethod<void>("setReferenceCounted", "(Z)V", jboolean(false));
    lock.callMethod<void>("acquire", "()V");
    LOG_I("app") << "Wi-Fi multicast lock held, screen kept on";
}
#endif

/// Windows slows a process down to save power (on battery, or with its window behind
/// another) and gives it 15.6 ms timers: the frames, which are paced by a timer, came
/// late and the telemetry with them. Not for a ground station in the field.
void keepFullSpeed()
{
#ifdef Q_OS_WIN
    PROCESS_POWER_THROTTLING_STATE state{};
    state.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    state.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    state.StateMask = 0;   // never throttled
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof state);
    // (Windows 11; refused as a whole by an older one, so asked apart)
    state.ControlMask = PROCESS_POWER_THROTTLING_IGNORE_TIMER_RESOLUTION;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &state, sizeof state);
#endif
}
} // namespace

int main(int argc, char *argv[])
{
    keepFullSpeed();
    QGuiApplication app(argc, argv);
    QGuiApplication::setApplicationName(QStringLiteral(CORV_APP_NAME));
    QGuiApplication::setApplicationVersion(QStringLiteral(CORV_VERSION));
    QGuiApplication::setOrganizationName(QString());
    app.setWindowIcon(QIcon(u":/icons/icon-256x256.png"_s));

    QStringList args = app.arguments();
#ifdef Q_OS_ANDROID
    // Tests on a device: Qt passes no arguments to a release build, so the debug ones come from
    // a property only adb can set, e.g. adb shell setprop debug.corv.args "'--debug-port 7777'"
    {
        char value[PROP_VALUE_MAX] = {};
        if (__system_property_get("debug.corv.args", value) > 0)
            args += QString::fromUtf8(value).split(' '_L1, Qt::SkipEmptyParts);
    }
#endif
    QCommandLineParser p;
    p.addHelpOption();
    p.addVersionOption();
    QCommandLineOption connectOpt(u"connect"_s, u"Open a link at start: tcp:HOST:PORT, udp:HOST:PORT, serial:PORT:BAUD, dji-tcp:HOST:PORT, dji-udp::PORT, dji-serial:PORT:"_s, u"link"_s);
    QCommandLineOption grabOpt(u"grab"_s, u"Save the window as an image after --grab-after ms (tests)"_s, u"file"_s);
    QCommandLineOption grabAfterOpt(u"grab-after"_s, u"Delay before --grab, ms"_s, u"ms"_s, u"10000"_s);
    QCommandLineOption quitAfterOpt(u"quit-after"_s, u"Quit after this many ms (tests)"_s, u"ms"_s);
    QCommandLineOption tabOpt(u"tab"_s, u"Open this tab at start: 0 FLIGHT DATA, 1 FLIGHT PLAN, 2 SETUP, 3 SYS CONFIG (tests)"_s, u"index"_s);
    QCommandLineOption importOpt(u"import"_s, u"Import a route file into FLIGHT PLAN at start (tests)"_s, u"file"_s);
    QCommandLineOption replayOpt(u"replay"_s, u"Load a .tlog or .bin into LOG REPLAY at start (tests)"_s, u"file"_s);
    QCommandLineOption grabsOpt(u"grab-script"_s, u"Tests: a file of lines 'ms tab N' / 'ms grab FILE' / 'ms select INDEX' / 'ms emit toggleSatellite' run in order"_s, u"file"_s);
    QCommandLineOption debugPortOpt(u"debug-port"_s, u"Tests: a JSON-RPC debug server on 127.0.0.1:PORT (set, get, call, stats, screenshot, script)"_s, u"port"_s);
    QCommandLineOption mobileOpt(u"mobile"_s, u"Tests: the layout of a phone or tablet on a desktop (Theme.mobile)"_s);
    p.addOptions({connectOpt, grabOpt, grabAfterOpt, quitAfterOpt, tabOpt, importOpt, replayOpt, grabsOpt, debugPortOpt, mobileOpt});
    p.process(args);

    DebugLog::init();
    // The very first start: the settings of CORV GCS 1.x, if it was used on this computer
    const bool firstStart = qEnvironmentVariableIsEmpty("CORV_DATA_ROOT") && !QFile::exists(DataRoot::root() + u"/settings.json"_s);
    Settings::instance().load();
#ifdef Q_OS_ANDROID
    seedMobileDefaults();
#endif
    int imported = 0;
    if (firstStart)
        if (const QString old = electronSettings::findStore(); !old.isEmpty()) imported = electronSettings::importInto(electronSettings::read(old));
    LOG_I("app") << "CORV GCS" << CORV_VERSION << "starting, data root" << DataRoot::root();

    // Bundled UI fonts (IBM Plex Sans, IBM Plex Mono, B612)
    for (const QString &f : QDir(u":/fonts"_s).entryList())
        if (QFontDatabase::addApplicationFont(u":/fonts/"_s + f) < 0)
            LOG_D("app") << "font not loaded:" << f;

    QQuickStyle::setStyle(u"Basic"_s);
    // The interface is dark whatever the desktop theme: the Basic style draws what the
    // QML does not style (lists of selects, tooltips, menus, the non-native file
    // dialog) with the application palette, which otherwise follows the system and
    // gave black text on black lists on a dark Windows / KDE theme.
    QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
    {
        QPalette pal;
        const QColor bg(0x1A, 0x1D, 0x21), base(0x11, 0x13, 0x16), text(0xF2, 0xF4, 0xF6), dim(0x7A, 0x84, 0x8F);
        const QColor button(0x24, 0x28, 0x2D), accent(0x4D, 0xA3, 0xFF);
        for (QPalette::ColorGroup g : {QPalette::Active, QPalette::Inactive, QPalette::Disabled}) {
            const bool off = g == QPalette::Disabled;
            pal.setColor(g, QPalette::Window, bg);
            pal.setColor(g, QPalette::WindowText, off ? dim : text);
            pal.setColor(g, QPalette::Base, base);
            pal.setColor(g, QPalette::AlternateBase, bg);
            pal.setColor(g, QPalette::Text, off ? dim : text);
            pal.setColor(g, QPalette::PlaceholderText, dim);
            pal.setColor(g, QPalette::Button, button);
            pal.setColor(g, QPalette::ButtonText, off ? dim : text);
            pal.setColor(g, QPalette::BrightText, text);
            pal.setColor(g, QPalette::Highlight, QColor(0x22, 0x4A, 0x85));
            pal.setColor(g, QPalette::HighlightedText, text);
            pal.setColor(g, QPalette::ToolTipBase, QColor(0x1C, 0x20, 0x24));
            pal.setColor(g, QPalette::ToolTipText, text);
            pal.setColor(g, QPalette::Link, accent);
            pal.setColor(g, QPalette::Light, QColor(0x3A, 0x40, 0x48));
            pal.setColor(g, QPalette::Midlight, QColor(0x2F, 0x34, 0x3B));
            pal.setColor(g, QPalette::Mid, QColor(0x24, 0x28, 0x2D));
            pal.setColor(g, QPalette::Dark, QColor(0x0B, 0x0D, 0x0F));
            pal.setColor(g, QPalette::Shadow, Qt::black);
        }
        QGuiApplication::setPalette(pal);
    }
    // The tile store belongs to the GUI thread: create it here, before a map paints on the render thread
    TileStore::instance();

    // The interface's language as it was left (gcs-lang); SYS CONFIG changes it while running
    Language::instance().set(Settings::instance().value(u"gcs-lang"_s).toString());
    GcsController gcs(nullptr);
    QQmlApplicationEngine engine;
    QObject::connect(&Language::instance(), &Language::changed, &engine, &QQmlApplicationEngine::retranslate);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreationFailed, &app, [] { QCoreApplication::exit(1); }, Qt::QueuedConnection);
    engine.loadFromModule("Corv.Ui", "Main");

    if (auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0))) {
        const auto api = w->rendererInterface()->graphicsApi();
        static const QHash<int, QString> names = {{QSGRendererInterface::Direct3D11, u"Direct3D 11"_s},
                                                 {QSGRendererInterface::Direct3D12, u"Direct3D 12"_s},
                                                 {QSGRendererInterface::Vulkan, u"Vulkan"_s},
                                                 {QSGRendererInterface::Metal, u"Metal"_s},
                                                 {QSGRendererInterface::OpenGL, u"OpenGL"_s},
                                                 {QSGRendererInterface::Software, u"software"_s}};
        DebugLog::setHeader(u"Graphics"_s, names.value(api, u"other"_s));
        // A tap away from a text field takes its focus: no touch keyboard on every tap (Windows tablets)
        new TextFocusGuard(w);
#ifdef Q_OS_ANDROID
        // The whole screen, without the status and navigation bars
        w->showFullScreen();
        androidKeepAwake();
#endif
    }

    if (imported)
        QTimer::singleShot(2000, &gcs, [&gcs, imported] { gcs.notify(u"Settings of CORV GCS 1.x imported (%1)"_s.arg(imported)); });

    if (p.isSet(connectOpt)) {
        const QStringList parts = p.value(connectOpt).split(':'_L1);
        if (parts.size() == 3) {
            const QString t = parts[0].toLower();
            QTimer::singleShot(300, &gcs, [&gcs, t, parts] {
                // "TCP" is the MAVLink one; the others by their id ("dji-udp")
                gcs.connectType(t.contains('-'_L1) ? t : u"mavlink-"_s + t, parts[1], parts[2].toInt());
            });
        }
    }

    // Test hooks: an image of the window without touching the screen, and a timed quit
    if (p.isSet(grabOpt)) {
        const QString file = p.value(grabOpt);
        QTimer::singleShot(p.value(grabAfterOpt).toInt(), &app, [&engine, file] {
            if (auto *w = qobject_cast<QQuickWindow *>(engine.rootObjects().value(0))) {
                const bool ok = w->grabWindow().save(file);
                LOG_I("app") << "window grabbed to" << file << (ok ? "" : "(failed)");
            }
        });
    }
    if (p.isSet(quitAfterOpt)) QTimer::singleShot(p.value(quitAfterOpt).toInt(), &app, &QCoreApplication::quit);

    QObject *root = engine.rootObjects().value(0);
    QObject *header = root ? root->findChild<QObject *>(u"header"_s) : nullptr;
    if (p.isSet(tabOpt) && header) header->setProperty("currentTab", p.value(tabOpt).toInt());
    if (p.isSet(importOpt) && PlanController::s_instance)
        QTimer::singleShot(500, &app, [file = p.value(importOpt)] { PlanController::s_instance->importFile(QUrl::fromLocalFile(file)); });
    if (p.isSet(replayOpt) && ReplayController::s_instance)
        QTimer::singleShot(500, &app, [file = p.value(replayOpt)] { ReplayController::s_instance->openPath(file); });
    // Tests: a timed script of the debug commands (TestDriver), and the debug server
    TestDriver driver(engine);
    if (p.isSet(grabsOpt)) {
        QFile f(p.value(grabsOpt));
        if (f.open(QIODevice::ReadOnly)) {
            for (const QString &line : QString::fromUtf8(f.readAll()).split('\n'_L1, Qt::SkipEmptyParts)) {
                const QStringList w = line.trimmed().split(' '_L1, Qt::SkipEmptyParts);
                if (w.size() < 3) continue;
                const int at = w[0].toInt();
                const QString cmd = w[1], arg = w.mid(2).join(' '_L1);
                QTimer::singleShot(at, &app, [&driver, cmd, arg] {
                    QString error;
                    driver.run(cmd, arg, &error);
                    if (!error.isEmpty()) LOG_W("app") << "script:" << cmd << arg << "-" << error;
                });
            }
        }
    }
    std::unique_ptr<DebugServer> debugServer;
    if (p.isSet(debugPortOpt)) {
        debugServer = std::make_unique<DebugServer>(driver);
        driver.recordEvents();
        debugServer->listen(quint16(p.value(debugPortOpt).toUInt()));
    }

    const int rc = app.exec();
    Settings::instance().flush();
    DebugLog::shutdown();
    return rc;
}
