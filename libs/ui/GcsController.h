// GcsController.h - the application core and its QML face ("Gcs" singleton).
//
// Owns the threads of the guide's architecture that exist so far: the link
// thread (LinkManager + VehicleHub), the log thread (LogReplay) and the
// GUI-side CommandSender, ConnectionManager and view models. QML calls the commands here; the view models read the
// vehicle through VehicleModel.
#pragma once

#include <QObject>
#include <QVariantMap>
#include <QQmlEngine>
#include <QThread>
#include <QVariantList>
#include <memory>

namespace corv {

class AnnunciatorController;
class GeoZoneController;
class AdsbClient;
class RtkController;
class TelForwardController;
class UpdateController;
class LteController;
class JoystickController;
class SetupController;
class LidarController;
class RosController;
class SitlController;
class CalibrationController;
class EkfController;
class FpvController;
class FftController;
class SensorsController;
class LogReplay;
class ReplayController;
class CommandSender;
class DialogHub;
class ParamStore;
class LogsController;
class ParamsController;
class ConnectionManager;
class LinkManager;
class MessageBus;
class PlanController;
class SysConfig;
class TargetController;
class RtlOptions;
class RemoteIdController;
class TerrainFeeder;
class VehicleHub;
class VehicleModel;

class GcsController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Gcs)
    QML_SINGLETON
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString connectionState READ connectionState NOTIFY connectionStateChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY connectionStateChanged)
    Q_PROPERTY(QVariantList activeLinks READ activeLinks NOTIFY activeLinksChanged)
    Q_PROPERTY(bool gcsMuted READ gcsMuted WRITE setGcsMuted NOTIFY gcsMutedChanged)
    Q_PROPERTY(QString messageLog READ messageLog NOTIFY messageLogChanged)
    /// What the vehicle's terrain database asked for and got (SYS CONFIG -> VEHICLE TERRAIN DATA).
    Q_PROPERTY(QString terrainFeed READ terrainFeed NOTIFY terrainFeedChanged)

public:
    // No default constructor: QML must take the instance from create(), not build a second one
    explicit GcsController(QObject *parent);
    ~GcsController() override;

    static GcsController *s_instance;
    static GcsController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    LinkManager *link() const { return m_link; }
    CommandSender *commands() const { return m_cmd; }

    QString version() const;
    QString connectionState() const { return m_state; }
    QString lastError() const { return m_error; }
    QVariantList activeLinks() const;
    bool gcsMuted() const;
    void setGcsMuted(bool m);

    /// [{path, label}] of the serial ports.
    Q_INVOKABLE QVariantList serialPorts() const;
    /// type: "TCP", "UDP", "SERIAL".
    Q_INVOKABLE void connectLink(const QString &type, const QString &address, int portOrBaud);
    Q_INVOKABLE void disconnectLink();
    Q_INVOKABLE void disconnectLinkId(int linkId);
    Q_INVOKABLE void selectVehicle(int sysId);
    Q_INVOKABLE void clearTrails();
    /// SETUP -> CONNECTION: type as the old select values (mavlink-serial, mavlink-udp, mavlink-tcp, msp-serial, msp-tcp,
    /// dji-serial, dji-tcp, dji-udp).
    Q_INVOKABLE void connectType(const QString &type, const QString &address, int portOrBaud);
    /// The types the CONNECTION page offers: [{id, label, serial, udp, protocol, host, port, note}] (LinkTypes).
    Q_INVOKABLE QVariantList linkTypes() const;
    /// Persistent settings (settings.json, the old localStorage)
    Q_INVOKABLE QString setting(const QString &key, const QString &fallback) const;
    Q_INVOKABLE void setSetting(const QString &key, const QString &value);
    /// Asked first, as the side panel's SET HOME and REBOOT FC; the reboot never while armed.
    Q_INVOKABLE void setHomeHere();
    Q_INVOKABLE void rebootAutopilot();
    Q_INVOKABLE void setMissionSpeed(double speed);
    /// A line for the HUD message list from the interface (CLEAR TRAIL).
    Q_INVOKABLE void notify(const QString &text, const QString &level = QStringLiteral("info")) { emit hudMessage(text, level); }
    Q_INVOKABLE void clearMessageLog();
    QString messageLog() const { return m_log.join(QLatin1Char('\n')); }
    QString terrainFeed() const { return m_terrainText; }

    Q_INVOKABLE void arm(bool force = false);
    Q_INVOKABLE void disarm(bool force = false);
    Q_INVOKABLE void setMode(const QString &mode);
    Q_INVOKABLE void takeoff(double altitude);
    /// Before the slide-to-confirm of TAKEOFF / LAND / RESTART ("takeoff" | "land" | "restart"):
    /// {allowed, text (what it will do)}; one this vehicle cannot do says so in a toast and comes
    /// back not allowed. RESTART adds {total (last item, 0 unknown), current, labels (index = seq)}.
    Q_INVOKABLE QVariantMap prepareAction(const QString &action);
    /// RESTART in AUTO: the mission starts again from item `seq`, DO_JUMP counters rewound.
    Q_INVOKABLE void restartMission(int seq);
    Q_INVOKABLE void land();
    Q_INVOKABLE void returnToLaunch();

signals:
    void connectionStateChanged();
    void activeLinksChanged();
    void gcsMutedChanged();
    void messageLogChanged();
    void terrainFeedChanged();
    /// A line for the HUD message list: level info / warning / error.
    void hudMessage(const QString &text, const QString &level);

private:
    bool receiveOnly() const;   // the vehicle takes no commands (Ecosystem): says so
    void connecting();
    void startLink();
    void createViewModels();
    void wireViewModels();
    void wireLink();
    void createTerrainFeed();

    std::unique_ptr<MessageBus> m_bus;
    QThread m_linkThread;
    LinkManager *m_link = nullptr;
    VehicleHub *m_hub = nullptr;
    CommandSender *m_cmd = nullptr;
    ConnectionManager *m_conn = nullptr;
    VehicleModel *m_vehicle = nullptr;
    SysConfig *m_sysConfig = nullptr;
    PlanController *m_plan = nullptr;
    DialogHub *m_dialogs = nullptr;
    ParamStore *m_params = nullptr;
    ParamsController *m_paramsUi = nullptr;
    LogsController *m_logs = nullptr;
    CalibrationController *m_calibration = nullptr;
    EkfController *m_ekf = nullptr;
    FftController *m_fft = nullptr;
    SensorsController *m_sensors = nullptr;
    FpvController *m_fpv = nullptr;
    AnnunciatorController *m_annun = nullptr;
    GeoZoneController *m_geo = nullptr;
    AdsbClient *m_adsb = nullptr;
    RtkController *m_rtk = nullptr;
    TelForwardController *m_telForward = nullptr;
    UpdateController *m_updates = nullptr;
    LteController *m_lte = nullptr;
    JoystickController *m_joystick = nullptr;
    SetupController *m_setup = nullptr;
    LidarController *m_lidar = nullptr;
    RosController *m_ros = nullptr;
    SitlController *m_sitl = nullptr;
    TargetController *m_target = nullptr;
    RtlOptions *m_rtl = nullptr;
    RemoteIdController *m_remoteId = nullptr;
    QThread m_logThread;
    LogReplay *m_replayEngine = nullptr;
    ReplayController *m_replay = nullptr;
    QString m_state = QStringLiteral("DISCONNECTED");
    QString m_error;
    QStringList m_log;
    TerrainFeeder *m_terrainFeed = nullptr;
    QString m_terrainText;
};

} // namespace corv
