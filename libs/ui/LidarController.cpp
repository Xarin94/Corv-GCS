#include "ui/LidarController.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Geo.h"
#include "core/Settings.h"
#include "link/Mavlink.h"
#include "link/MessageBus.h"
#include "scene/PointCloudData.h"
#include "scene/RosSurfaceData.h"
#include "sensors/LidarCore.h"
#include "terrain/Hgt.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/VehicleHub.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRandomGenerator>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
const QString kStorageKey = u"lidar-config"_s;

// Every setting with its default (the values of the Electron page)
const QVariantMap &defaults()
{
    static const QVariantMap d{{u"source"_s, u"livox"_s},
                               {u"djiFrontOnly"_s, false},
                               {u"djiMaxTurn"_s, 10.0},
                               {u"djiConfirm"_s, 5.0},
                               {u"lidarIp"_s, u"192.168.1.12"_s},
                               {u"hostIp"_s, u"auto"_s},
                               {u"dataType"_s, 1},
                               {u"mountRoll"_s, 0.0},
                               {u"mountPitch"_s, 0.0},
                               {u"mountYaw"_s, 0.0},
                               {u"leverX"_s, 0.0},
                               {u"leverY"_s, 0.0},
                               {u"leverZ"_s, 0.0},
                               {u"lagMs"_s, 0.0},
                               {u"minRange"_s, 2.5},
                               {u"maxRange"_s, 70.0},
                               {u"voxel"_s, 0.25},
                               {u"maxPoints"_s, 3000000.0},
                               {u"dropNoise"_s, true},
                               {u"minFix"_s, 3},
                               {u"minSats"_s, 8.0},
                               {u"maxHdop"_s, 2.0},
                               {u"requireEkf"_s, true},
                               {u"liveSeconds"_s, 3.0},
                               {u"colorMode"_s, u"height"_s},
                               {u"pointSize"_s, 2.0},
                               {u"overTerrain"_s, true},
                               {u"recordRaw"_s, false},
                               {u"drawAs"_s, u"points"_s},
                               {u"meshCell"_s, 0.3},
                               {u"meshSamples"_s, 2.0},
                               {u"meshColor"_s, u"height"_s},
                               {u"djiMeshField"_s, 360.0}};
    return d;
}
// Display-only keys stay here; the others go to the client
const QSet<QString> kLocal{u"colorMode"_s, u"pointSize"_s, u"overTerrain"_s, u"drawAs"_s, u"meshColor"_s};

int meshMode(const QString &m)
{
    return m == "distance"_L1 ? RosSurfaceData::Distance : m == "rough"_L1 ? RosSurfaceData::Rough : m == "gray"_L1 ? RosSurfaceData::Gray : RosSurfaceData::Height;
}

QString fmt(qint64 n) { return QLocale(QLocale::English).toString(n); }
QString esc(const QString &s) { return s.toHtmlEscaped(); }
QString span(const QString &cls, const QString &text)
{
    const char *c = cls == "ok"_L1 ? "#44ff44" : cls == "warn"_L1 ? "#ffaa00" : "#ff4444";
    return u"<font color=\"%1\">%2</font>"_s.arg(QLatin1String(c), text);
}

// Demo sensor: a Mid-360 band with its spin axis along the fuselage
constexpr double kElMin = -7 * kDeg, kElMax = 52 * kDeg;
constexpr double kRange = 150;            // m
constexpr double kPointsPerSec = 20000;
constexpr int kMaxPerFrame = 700;
constexpr double kDemoVoxel = 0.5;        // m
constexpr double kStepCoarse = 10;        // m, ray march against the terrain
constexpr double kBudgetMs = 2.5;         // per frame, whatever the ray count

double rnd() { return QRandomGenerator::global()->generateDouble(); }

// False echoes off the airframe, the reason MIN RANGE exists: with the spin
// axis along the fuselage the fan grazes the wing roots (sideways, in the
// plane of the disc) and the landing gear (down, slightly aft). The range of
// such a hit for this ray, or -1.
double airframeHit(double az, double el)
{
    const double side = std::abs(std::abs(az) - kPi / 2);   // 0 = along a wing
    if (el < 3 * kDeg && side < 0.5 && rnd() < 0.35) return 0.8 + rnd() * 1.6;           // wing root / strut
    if (el < 0 && std::abs(az) < 0.35 && rnd() < 0.25) return 0.5 + rnd() * 0.5;        // landing gear
    if (el < -3 * kDeg && std::abs(az) > 2.6 && rnd() < 0.3) return 1.2 + rnd() * 1.2;   // fin / rudder
    return -1;
}
} // namespace

LidarController *LidarController::s_instance = nullptr;

LidarController::LidarController(MessageBus *bus, VehicleHub *hub, QObject *parent) : QObject(parent), m_bus(bus), m_hub(hub)
{
    s_instance = this;
    m_cfg = defaults();
    const QJsonObject saved = Settings::instance().jsonObject(kStorageKey);
    for (auto it = saved.constBegin(); it != saved.constEnd(); ++it)
        if (m_cfg.contains(it.key())) m_cfg.insert(it.key(), it.value().toVariant());
    // Saved before the DJI mesh went by zones and all around (no djiConfirm yet): what was left as it came
    // takes the values of now
    if (!saved.isEmpty() && !saved.contains(u"djiConfirm"_s))
        for (const auto &[key, was] : {std::pair(u"meshSamples"_s, 1.0), std::pair(u"djiMeshField"_s, 50.0)})
            if (m_cfg.value(key).toDouble() == was) m_cfg.insert(key, defaults().value(key));

    m_thread.setObjectName(u"lidar"_s);
    m_core = new LidarCore;
    m_core->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_core, &QObject::deleteLater);
    m_thread.start();
    connect(m_core, &LidarCore::originChanged, this, [](const QVariantMap &o) {
        if (o.isEmpty()) return;
        RosSurfaceData::lidar().moveVolume(o.value(u"epoch"_s).toInt(), o.value(u"alt"_s).toDouble());
        PointCloudData::instance().setOrigin({o.value(u"lat"_s).toDouble(), o.value(u"lon"_s).toDouble(),
                                              o.value(u"alt"_s).toDouble(), o.value(u"mPerLat"_s).toDouble(),
                                              o.value(u"mPerLon"_s).toDouble(), o.value(u"epoch"_s).toInt()});
    });
    connect(m_core, &LidarCore::points, this, [this](int epoch, const QVector<float> &enu, const QByteArray &intensity) {
        PointCloudData::instance().appendMapped(epoch, enu.constData(), reinterpret_cast<const std::uint8_t *>(intensity.constData()), int(enu.size() / 3));
        updateCount();
    });
    connect(m_core, &LidarCore::live, this, [this](const QString &frame, double ttl, const QVector<float> &xyz, const QByteArray &intensity) {
        if (m_enabled)
            PointCloudData::instance().appendLive(xyz.constData(), reinterpret_cast<const std::uint8_t *>(intensity.constData()), int(xyz.size() / 3), frame, ttl);
    });
    connect(m_core, &LidarCore::meshChanged, this, [this](const RosVolumeMsg &m) {
        RosSurfaceData::lidar().applyVolume(m.reset, m.anchor, m.cell, m.meshes, m.removed);
        updateCount();
    });
    connect(m_core, &LidarCore::statusChanged, this, &LidarController::onStatus);
    // The pose messages of the selected vehicle link (not of a replay), on the client's thread
    if (m_bus)
        for (uint32_t id : {MAVLINK_MSG_ID_GPS_RAW_INT, MAVLINK_MSG_ID_GPS2_RAW, MAVLINK_MSG_ID_ATTITUDE, MAVLINK_MSG_ID_GLOBAL_POSITION_INT,
                            MAVLINK_MSG_ID_EKF_STATUS_REPORT, MAVLINK_MSG_ID_OBSTACLE_DISTANCE, MAVLINK_MSG_ID_DISTANCE_SENSOR,
                            MAVLINK_MSG_ID_SCALED_IMU2})
            m_bus->subscribe(id, m_core, [core = m_core, hub = m_hub](const MavMessage &m) {
                if (m.replay) return;
                if (hub) {
                    const int sel = hub->selectedSystemId();
                    if (sel > 0 && int(m.msg.sysid) != sel) return;
                    // The obstacles of an autopilot are not the map this source draws
                    const bool obstacles = m.id() == MAVLINK_MSG_ID_OBSTACLE_DISTANCE || m.id() == MAVLINK_MSG_ID_DISTANCE_SENSOR;
                    if (obstacles && !ecosystemOf(*hub->snapshot()).heightFromTakeoff) return;
                }
                core->onMavlink(m.msg, m.arrivalMs);
            });

    if (m_hub)
        connect(m_hub, &VehicleHub::selectedVehicleChanged, this, [this](int sysId) {
            // The same one back after a lost link goes on with its map
            if (sysId == std::exchange(m_vehicle, sysId)) return;
            if (isDji() && m_enabled && !m_demoRunning) clearCloud();
            m_sentBase.reset();
            call([](LidarCore *core) {
                core->vehicleChanged();
                return QVariantMap{};
            });
        }, Qt::QueuedConnection);

    // A vehicle link ends the demo flight, and with it the synthetic scan
    if (m_hub)
        connect(m_hub, &VehicleHub::connectionChanged, this, [this](bool connected) {
            if (!connected || !m_demoRunning) return;
            stopDemo();
            m_enabled = false;
            setVisible(false);
            setActive(false);
            emit enabledChanged();
            emit hudMessage(u"LIDAR: demo scan stopped — link up, enable again for the sensor"_s, u"info"_s);
        });

    m_rangeTimer.setInterval(250);
    connect(&m_rangeTimer, &QTimer::timeout, this, [this] {
        pushAltitudeBase();
        PointCloudData::instance().updateRange(monoMs());
        updateMeshScales();
    });
    m_demoTimer.setInterval(16);
    m_demoTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_demoTimer, &QTimer::timeout, this, &LidarController::demoTick);
    m_demoCountTimer.setInterval(250);
    connect(&m_demoCountTimer, &QTimer::timeout, this, &LidarController::updateCount);
    applyDisplayConfig();
    refreshInterfaces();
}

LidarController::~LidarController()
{
    if (m_core) QMetaObject::invokeMethod(m_core, [core = m_core] { core->disconnectLidar(); }, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
}

void LidarController::call(std::function<QVariantMap(LidarCore *)> fn, std::function<void(const QVariantMap &)> done)
{
    QMetaObject::invokeMethod(m_core, [this, core = m_core, fn = std::move(fn), done = std::move(done)] {
        const QVariantMap r = fn(core);
        if (done) QMetaObject::invokeMethod(this, [done, r] { done(r); }, Qt::QueuedConnection);
    }, Qt::QueuedConnection);
}

// ============== SETTINGS ==============

QVariantMap LidarController::coreConfig() const
{
    QVariantMap out;
    for (auto it = m_cfg.cbegin(); it != m_cfg.cend(); ++it)
        if (!kLocal.contains(it.key())) out.insert(it.key(), it.value());
    out.insert(u"mesh"_s, drawsMesh());
    return out;
}

// Of the obstacle map of a DJI aircraft only, for now: LidarCore would mesh a Livox as well
bool LidarController::drawsMesh() const { return isDji() && !m_demoRunning && m_cfg.value(u"drawAs"_s).toString() != "points"_L1; }

QString LidarController::drawLabel() const
{
    const QString d = m_cfg.value(u"drawAs"_s).toString();
    return d == "mesh"_L1 ? u"3D MESH"_s : d == "both"_L1 ? u"POINTS + MESH"_s : u"POINTS"_s;
}

void LidarController::cycleDraw()
{
    const QString d = m_cfg.value(u"drawAs"_s).toString();
    setField(u"drawAs"_s, d == "points"_L1 ? u"mesh"_s : d == "mesh"_L1 ? u"both"_s : u"points"_s);
}

// The colour scales of the mesh: the heights of the points, the distance from the vehicle
void LidarController::updateMeshScales()
{
    RosSurfaceData &d = RosSurfaceData::lidar();
    const PointCloudData &p = PointCloudData::instance();
    d.view.heightLow = p.heightRange[0];
    d.view.heightHigh = p.heightRange[1];
    if (!m_hub || !d.volAnchor) return;
    const auto s = m_hub->snapshot();
    const RosAnchor &a = *d.volAnchor;
    d.updateScales((s->lon - a.lon) * a.mPerLon, (s->lat - a.lat) * a.mPerLat, s->rawAlt - a.alt);
}

void LidarController::setVisible(bool on)
{
    PointCloudData::instance().visible = on;
    applyDisplayConfig();
}

void LidarController::saveConfig() { Settings::instance().setJson(kStorageKey, QJsonObject::fromVariantMap(m_cfg)); }

void LidarController::applyDisplayConfig()
{
    PointCloudData &d = PointCloudData::instance();
    d.intensityColors = m_cfg.value(u"colorMode"_s).toString() == "intensity"_L1;
    d.pointSize = std::max(1.0, m_cfg.value(u"pointSize"_s).toDouble());
    d.maxPoints = int(std::clamp(m_cfg.value(u"maxPoints"_s).toDouble(), 1000.0, 50000000.0));   // as LidarCore::applyConfig
    d.overTerrain = m_cfg.value(u"overTerrain"_s).toBool();
    d.mapShown = !drawsMesh() || m_cfg.value(u"drawAs"_s).toString() != "mesh"_L1;
    RosSurfaceData &m = RosSurfaceData::lidar();
    m.view.visible = d.visible && drawsMesh();
    m.view.overTerrain = m.view.solidOverTerrain = d.overTerrain;
    m.setMode(meshMode(m_cfg.value(u"meshColor"_s).toString()));
}

void LidarController::setField(const QString &key, const QVariant &value)
{
    if (!defaults().contains(key)) return;
    const QVariant def = defaults().value(key);
    QVariant v;
    if (def.typeId() == QMetaType::Bool) {
        v = value.toBool();
    } else if (def.typeId() == QMetaType::Int) {
        bool ok = false;
        const int n = int(value.toString().toDouble(&ok));
        v = ok && n ? n : def.toInt();
    } else if (def.typeId() == QMetaType::Double) {
        bool ok = false;
        const double n = value.toString().trimmed().toDouble(&ok);
        v = ok && std::isfinite(n) ? n : def.toDouble();
    } else {
        v = key == "lidarIp"_L1 ? value.toString().trimmed() : value.toString();
    }
    m_cfg.insert(key, v);
    saveConfig();
    applyDisplayConfig();
    emit cfgChanged();
    if (key == "source"_L1) {
        // Another sensor, another map: their points do not stand on the same altitude
        call([](LidarCore *core) {
            core->disconnectLidar();
            core->clear();
            return QVariantMap{};
        });
        if (!m_demoRunning) {
            clearCloud();
            if (m_enabled) connectCore();
        }
        return;
    }
    if (key == "drawAs"_L1) updateCount();
    if (!kLocal.contains(key) || key == "drawAs"_L1) {
        const QVariantMap c = coreConfig();
        call([c](LidarCore *core) {
            core->applyConfig(c);
            return QVariantMap{};
        });
    }
}

void LidarController::applyPreset(const QString &rpy)
{
    const QStringList p = rpy.split(','_L1);
    if (p.size() != 3) return;
    m_cfg.insert(u"mountRoll"_s, p[0].toDouble());
    m_cfg.insert(u"mountPitch"_s, p[1].toDouble());
    m_cfg.insert(u"mountYaw"_s, p[2].toDouble());
    saveConfig();
    emit cfgChanged();
    const QVariantMap c = coreConfig();
    call([c](LidarCore *core) {
        core->applyConfig(c);
        return QVariantMap{};
    });
}

void LidarController::refreshInterfaces()
{
    // Host interface list: AUTO + every IPv4 on this machine
    m_hostOptions = {QVariantMap{{u"value"_s, u"auto"_s}, {u"label"_s, u"AUTO (interface on the LiDAR subnet)"_s}}};
    for (const QVariant &v : LidarCore::listInterfaces()) {
        const QVariantMap ni = v.toMap();
        m_hostOptions << QVariantMap{{u"value"_s, ni.value(u"address"_s)},
                                     {u"label"_s, u"%1 (%2)"_s.arg(ni.value(u"address"_s).toString(), ni.value(u"name"_s).toString())}};
    }
    emit hostOptionsChanged();
}

// ============== CONNECTION ==============

void LidarController::setEnabled(bool on)
{
    const bool demoMode = m_hub && m_hub->snapshot()->isDemo();
    if (on && demoMode) {
        saveConfig();
        applyDisplayConfig();
        startDemo();
        return;
    }
    if (on) {
        if (m_enabled) return;
        saveConfig();
        applyDisplayConfig();
        m_enabled = true;   // the checkbox stays on while the client starts
        emit enabledChanged();
        connectCore();
    } else {
        m_enabled = false;
        emit enabledChanged();
        if (m_demoRunning) stopDemo();
        else call([](LidarCore *core) { return core->disconnectLidar(); });
        setVisible(false);
        PointCloudData::instance().clearLive();
        m_rangeTimer.stop();
        setActive(false);
    }
}

void LidarController::clearCloud()
{
    PointCloudData::instance().clear();
    RosSurfaceData::lidar().clear();
    PointCloudData::instance().clearLive();
    updateCount();
}

void LidarController::followPlatform(const QString &platform)
{
    const QString source = platform == "dji"_L1 ? u"dji"_s : u"livox"_s;
    if (m_cfg.value(u"source"_s).toString() != source) setField(u"source"_s, source);
}

bool LidarController::isDji() const { return m_cfg.value(u"source"_s).toString() == "dji"_L1; }

void LidarController::connectCore()
{
    const QVariantMap c = coreConfig();
    const QString from = isDji() ? u"waiting for the obstacle map of the DJI link (in flight)"_s
                                 : u"connecting to %1"_s.arg(m_cfg.value(u"lidarIp"_s).toString());
    m_sentBase.reset();
    pushAltitudeBase();
    call([c](LidarCore *core) { return core->connectLidar(c); },
         [this, from](const QVariantMap &res) {
             if (!res.value(u"success"_s).toBool()) {
                 const QString err = res.value(u"error"_s).toString();
                 m_enabled = false;
                 emit enabledChanged();
                 emit hudMessage(u"LIDAR: %1"_s.arg(err.isEmpty() ? u"connection failed"_s : err), u"error"_s);
                 renderStatus({{u"connected"_s, false}, {u"link"_s, u"OFF"_s}, {u"error"_s, err}});
                 return;
             }
             m_lastGateOk = -1;
             setVisible(true);
             m_rangeTimer.start();
             setStrip(u"search"_s, u"SEARCHING"_s);
             emit hudMessage(u"LIDAR: "_s + from, u"info"_s);
         });
}

// Where the aircraft's height zero stands above the sea in the 3D view (StateMapper::heightOnElevation):
// it moves when the elevation data of the take-off point arrives, and the cloud with it
void LidarController::pushAltitudeBase()
{
    if (!isDji() || !m_hub) return;
    const auto s = m_hub->snapshot();
    if (!ecosystemOf(*s).heightFromTakeoff) return;
    if (!s->homeAlt || (m_sentBase && std::abs(*m_sentBase - *s->homeAlt) < 0.05)) return;
    m_sentBase = *s->homeAlt;
    call([base = *m_sentBase](LidarCore *core) {
        core->setAltitudeBase(base);
        return QVariantMap{};
    });
}

void LidarController::clearMap()
{
    if (m_demoRunning) {
        m_demoOrigin = false;
        m_demoVoxels.clear();
        m_demoTotal = 0;
    } else {
        call([](LidarCore *core) {
            core->clear();
            return QVariantMap{};
        });
    }
    PointCloudData::instance().clear();
    PointCloudData::instance().clearLive();
    RosSurfaceData::lidar().clear();
    emit hudMessage(u"LIDAR: map cleared"_s, u"info"_s);
    updateStrip(m_lastStatus);
    updateCount();
}

void LidarController::saveMap()
{
    if (m_demoRunning) {
        emit hudMessage(u"LIDAR: demo scan — nothing to save"_s, u"warning"_s);
        return;
    }
    call([](LidarCore *core) { return core->saveMap(); },
         [this](const QVariantMap &res) {
             if (res.value(u"success"_s).toBool())
                 emit hudMessage(u"LIDAR: %1 pts saved → %2"_s.arg(fmt(res.value(u"points"_s).toLongLong()), res.value(u"path"_s).toString()),
                                 u"info"_s);
             else
                 emit hudMessage(u"LIDAR: save failed — %1"_s.arg(res.value(u"error"_s).toString()), u"error"_s);
         });
}

// ============== STATUS ==============

void LidarController::renderStatus(const QVariantMap &st)
{
    QString text;
    if (!st.value(u"connected"_s).toBool()) {
        const QString err = st.value(u"error"_s).toString();
        text = err.isEmpty() ? u"OFF"_s : span(u"err"_s, esc(err));
    } else {
        QStringList lines;
        auto n = [&](const char *k) { return fmt(st.value(QLatin1String(k)).toLongLong()); };
        const bool streaming = st.value(u"streaming"_s).toBool();
        const QString model = st.value(u"model"_s).toString(), sn = st.value(u"sn"_s).toString();
        lines << u"%1 %2 %3"_s.arg(span(streaming ? u"ok"_s : u"warn"_s, st.value(u"link"_s).toString()), esc(model),
                                               sn.isEmpty() ? QString() : u"S/N "_s + esc(sn)).trimmed();
        const bool dji = st.value(u"source"_s).toString() == "dji"_L1;
        const QString host = st.value(u"hostIp"_s).toString();
        if (!dji) lines << u"LiDAR %1 → host %2"_s.arg(esc(st.value(u"lidarIp"_s).toString()), esc(host.isEmpty() ? u"?"_s : host));
        lines << u"%1 pkt/s · %2 pts/s · %3 kbit/s"_s.arg(n("pps"), n("pointsPs"), n("kbps"));
        const bool gateOk = st.value(u"gateOk"_s).toBool();
        if (dji)
            lines << u"%1 · fix %2 · %3 sats · HDOP %4"_s.arg(span(gateOk ? u"ok"_s : u"warn"_s, esc(st.value(u"gateReason"_s).toString())))
                         .arg(st.value(u"navFix"_s).toInt()).arg(st.value(u"navSats"_s).toInt())
                         .arg(st.value(u"navHdop"_s).toDouble() < 99 ? QString::number(st.value(u"navHdop"_s).toDouble(), 'f', 1) : u"—"_s);
        else lines << u"%1 · fix %2 · %3 sats · HDOP %4 · EKF var %5"_s
                     .arg(span(gateOk ? u"ok"_s : u"warn"_s, esc(st.value(u"gateReason"_s).toString())))
                     .arg(st.value(u"navFix"_s).toInt())
                     .arg(st.value(u"navSats"_s).toInt())
                     .arg(st.value(u"navHdop"_s).toDouble(), 0, 'f', 1)
                     .arg(st.value(u"navEkfPosVar"_s).toDouble(), 0, 'f', 2);
        lines << u"map %1 / %2 pts · +%3/s · filtered %4/s · live %5/s"_s.arg(n("mapPoints"), n("maxPoints"), n("acceptedPs"), n("filteredPs"), n("livePs"));
        if (drawsMesh()) {
            const qint64 left = st.value(u"meshRestoring"_s).toLongLong();
            lines << u"mesh %1 triangles · %2 / %3 chunks · voxels of %4 m%5"_s
                         .arg(fmt(RosSurfaceData::lidar().volumeTriangles()), n("meshChunks"), n("meshMaxChunks"))
                         .arg(st.value(u"meshCell"_s).toDouble())
                         .arg(left > 0 ? u" · %1 pts of the map still to add"_s.arg(fmt(left)) : QString());
        }
        if (st.value(u"recording"_s).toBool())
            lines << u"%1 %2 pts → %3"_s.arg(span(u"ok"_s, u"REC"_s), n("recordedPoints"), esc(st.value(u"recordPath"_s).toString()));
        const QString err = st.value(u"error"_s).toString();
        if (!err.isEmpty()) lines << span(u"err"_s, esc(err));
        text = lines.join(u"<br>"_s);
    }
    if (text == m_statusText) return;
    m_statusText = text;
    emit statusChanged();
}

void LidarController::setStrip(const QString &state, const QString &label)
{
    if (state == m_stripState && label == m_stripLabel) return;
    m_stripState = state;
    m_stripLabel = label;
    emit stripChanged();
}

void LidarController::updateCount()
{
    QString c = u"%1 pts"_s.arg(fmt(PointCloudData::instance().total));
    if (drawsMesh()) c += u" · %1 triangles"_s.arg(fmt(RosSurfaceData::lidar().volumeTriangles()));
    if (c == m_stripCount) return;
    m_stripCount = c;
    emit stripChanged();
}

void LidarController::updateStrip(const QVariantMap &st)
{
    if (!m_enabled || m_demoRunning) return;
    QString state = u"search"_s, label = u"SEARCHING"_s;
    if (!st.isEmpty()) {
        const bool streaming = st.value(u"streaming"_s).toBool();
        const QString reason = st.value(u"gateReason"_s).toString();
        if (!st.value(u"error"_s).toString().isEmpty() && !streaming) {
            state = u"error"_s;
            label = u"ERROR"_s;
        } else if (!streaming) {
            label = st.value(u"link"_s).toString();
        } else if (st.value(u"gateOk"_s).toBool()) {
            state = u"accum"_s;
            label = u"ACCUMULATING"_s;
        } else if (reason == "MAP FULL"_L1) {
            state = u"full"_s;
            label = u"MAP FULL"_s;
        } else {
            state = u"hold"_s;
            // Turning too fast not even the live points are drawn (LidarCore::turningAt)
            label = (reason.startsWith("TURNING"_L1) ? u"PAUSED · "_s : u"LIVE ONLY · "_s) + reason;
        }
    }
    setStrip(state, label);
    updateCount();
}

void LidarController::setActive(bool a)
{
    if (a == m_active) return;
    m_active = a;
    emit statusChanged();
}

void LidarController::onStatus(const QVariantMap &st)
{
    m_lastStatus = st;
    if (m_demoRunning) {
        setActive(true);
        return;
    }
    renderStatus(st);
    updateStrip(st);
    setActive(st.value(u"connected"_s).toBool());
    if (!m_enabled || !st.value(u"streaming"_s).toBool()) return;
    // A pause for a fast turn comes and goes all the time: the strip says it, no message for it, nor
    // for the going on after it
    if (st.value(u"gateReason"_s).toString().startsWith("TURNING"_L1)) return;
    // Announce gate transitions on the HUD, once per change
    const int gateOk = st.value(u"gateOk"_s).toBool() ? 1 : 0;
    if (m_lastGateOk != gateOk) {
        if (m_lastGateOk != -1 || gateOk)
            emit hudMessage(gateOk ? u"LIDAR: georeferenced — accumulating"_s
                                   : u"LIDAR: live only, not kept — "_s + st.value(u"gateReason"_s).toString(),
                            gateOk ? u"info"_s : u"warning"_s);
        m_lastGateOk = gateOk;
    }
}

// ============== DEMO (no link) ==============

void LidarController::startDemo()
{
    m_enabled = true;
    clearCloud();
    m_demoOrigin = false;
    m_demoVoxels.clear();
    m_demoTotal = 0;
    m_demoRunning = true;
    m_demoClock.start();
    m_demoLastT = 0;
    m_demoCarry = 0;
    m_demoTimer.start();
    m_demoCountTimer.start();
    m_rangeTimer.start();
    setVisible(true);
    setStrip(u"accum"_s, u"DEMO · SYNTHETIC SCAN"_s);
    m_statusText = span(u"ok"_s, u"DEMO"_s) +
                   u" synthetic scan of the terrain model under the demo flight — no LiDAR link.<br>Connect a vehicle and enable again for the real sensor."_s;
    setActive(true);
    emit statusChanged();
    emit enabledChanged();
    emit hudMessage(u"LIDAR: demo — synthetic terrain scan"_s, u"info"_s);
}

void LidarController::stopDemo()
{
    m_demoTimer.stop();
    m_demoCountTimer.stop();
    m_demoRunning = false;
    m_demoOrigin = false;
    m_demoVoxels.clear();
    m_demoTotal = 0;
    clearCloud();
    m_statusText = u"OFF"_s;
    emit statusChanged();
    emit enabledChanged();
}

// Per frame: as many rays as the point rate and the time budget allow -
// terrain by marching the heightfield, nearest hit wins
void LidarController::demoTick()
{
    if (!m_demoRunning || !m_hub) return;
    const auto s = m_hub->snapshot();
    HgtStore &hgt = HgtStore::instance();
    if (!s->isDemo() || !hgt.elevation(s->lat, s->lon)) return;
    const double t0 = m_demoClock.nsecsElapsed() / 1e6;
    const double dt = std::min(0.1, (t0 - m_demoLastT) / 1000);
    m_demoLastT = t0;
    PointCloudData &cloud = PointCloudData::instance();

    if (!m_demoOrigin) {
        const double f = s->lat * kDeg;
        m_demoOLat = s->lat;
        m_demoOLon = s->lon;
        m_demoOAlt = s->rawAlt;
        m_demoMPerLat = 111132.954 - 559.822 * std::cos(2 * f) + 1.175 * std::cos(4 * f);
        m_demoMPerLon = 111412.84 * std::cos(f) - 93.5 * std::cos(3 * f);
        m_demoOrigin = true;
        cloud.setOrigin({m_demoOLat, m_demoOLon, m_demoOAlt, m_demoMPerLat, m_demoMPerLon, ++m_demoEpoch});
    }

    m_demoCarry += kPointsPerSec * dt;
    const int rays = std::min(kMaxPerFrame, int(std::floor(m_demoCarry)));
    m_demoCarry -= rays;
    if (rays <= 0) return;

    const double cr = std::cos(s->roll), sr = std::sin(s->roll), cp = std::cos(s->pitch), sp = std::sin(s->pitch), cy = std::cos(s->yaw), sy = std::sin(s->yaw);
    const double R[9] = {cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr, sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr, -sp, cp * sr, cp * cr};
    const double vehE = (s->lon - m_demoOLon) * m_demoMPerLon;
    const double vehN = (s->lat - m_demoOLat) * m_demoMPerLat;
    const double vehU = s->rawAlt - m_demoOAlt;
    const double minRange = std::max(0.0, m_cfg.value(u"minRange"_s).toDouble());
    auto terrainAt = [&](double e, double n) { return hgt.elevation(m_demoOLat + n / m_demoMPerLat, m_demoOLon + e / m_demoMPerLon); };
    const double inv = 1 / kDemoVoxel;
    std::vector<float> xyz;
    std::vector<std::uint8_t> refl;
    xyz.reserve(std::size_t(rays) * 3);
    refl.reserve(std::size_t(rays));

    for (int i = 0; i < rays; ++i) {
        if ((i & 31) == 31 && m_demoClock.nsecsElapsed() / 1e6 - t0 > kBudgetMs) break;
        // Spin axis = body X: az sweeps around the fuselage (0 = straight
        // down, pi = straight up), el leans the fan forward
        const double az = rnd() * 2 * kPi;
        const double el = kElMin + rnd() * (kElMax - kElMin);
        const double ce = std::cos(el);
        const double bx = std::sin(el), by = ce * std::sin(az), bz = ce * std::cos(az);   // body FRD
        const double dn = R[0] * bx + R[1] * by + R[2] * bz;
        const double de = R[3] * bx + R[4] * by + R[5] * bz;
        const double dd = R[6] * bx + R[7] * by + R[8] * bz;
        const double du = -dd;

        double tHit = -1;
        int kind = 0;
        const double tAir = airframeHit(az, el);
        if (tAir > 0) {
            tHit = tAir;   // the airframe itself, closer than anything else
            kind = 5;
        } else {
            if (du > 0.35) continue;   // steeply up: sky, nothing to hit
            // Terrain: coarse march until the ray is under the heightfield, then bisect
            if (dd > 0.02) {
                double tPrev = 0, hit = -1;
                for (double t = kStepCoarse; t <= kRange; t += kStepCoarse) {
                    const auto h = terrainAt(vehE + de * t, vehN + dn * t);
                    if (!h) break;
                    if (vehU - dd * t <= *h - m_demoOAlt) {
                        hit = t;
                        break;
                    }
                    tPrev = t;
                }
                if (hit > 0) {
                    double lo = tPrev, hi = hit;
                    for (int k = 0; k < 5; ++k) {
                        const double mid = (lo + hi) * 0.5;
                        const auto h = terrainAt(vehE + de * mid, vehN + dn * mid);
                        if (!h) break;
                        if (vehU - dd * mid <= *h - m_demoOAlt) hi = mid;
                        else lo = mid;
                    }
                    tHit = (lo + hi) * 0.5;
                }
            }
        }
        if (tHit < 0) continue;
        tHit += (rnd() - 0.5) * 0.06;
        if (tHit < minRange) continue;   // the MIN RANGE filter, as in the client
        const double E = vehE + de * tHit, N = vehN + dn * tHit, U = vehU + du * tHit;
        const qint64 key = ((qint64(std::floor(E * inv)) + 65536) * 131072 + (qint64(std::floor(N * inv)) + 65536)) * 131072 + (qint64(std::floor(U * inv)) + 65536);
        if (m_demoVoxels.contains(key)) continue;
        m_demoVoxels.insert(key);
        xyz.insert(xyz.end(), {float(E), float(N), float(U)});
        // Reflectivity by material: the airframe bright, the ground by incidence
        const double r = kind == 5 ? 150 + rnd() * 60 : 60 + (1 - dd) * 100 + (rnd() - 0.5) * 30;
        refl.push_back(std::uint8_t(std::clamp(r, 0.0, 255.0)));
    }
    if (!refl.empty()) {
        m_demoTotal += qint64(refl.size());
        cloud.appendMapped(m_demoEpoch, xyz.data(), refl.data(), int(refl.size()));
    }
}

} // namespace corv
