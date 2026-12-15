#include "vehicle/VehicleHub.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "link/LinkManager.h"

#include <QThread>
#include <QTimer>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr std::size_t kMaxFleetTrailPoints = 12000;
constexpr double kTrailMinStepM = 2.0;
constexpr double kTrailMaxJumpM = 2000.0;
constexpr std::int64_t kHeartbeatAliveMs = 3500;
constexpr std::int64_t kAdsbMaxAgeMs = 60000;

const QColor kFleetColors[] = {
    QColor(0x00, 0xE5, 0xFF),   // Cyan
    QColor(0x22, 0xC5, 0x5E),   // Emerald Green
    QColor(0xF5, 0x9E, 0x0B),   // Amber
    QColor(0xD9, 0x46, 0xEF),   // Magenta
    QColor(0x3B, 0x82, 0xF6),   // Royal Blue
    QColor(0xA3, 0xE6, 0x35),   // Lime
    QColor(0xFB, 0x92, 0x3C),   // Vivid Orange
    QColor(0x14, 0xB8, 0xA6),   // Teal
};

bool isNonVehicleMavType(uint8_t mavType)
{
    return mavType == MAV_TYPE_GCS || mavType == MAV_TYPE_ADSB || mavType == MAV_TYPE_GIMBAL
        || mavType == MAV_TYPE_ONBOARD_CONTROLLER || mavType == MAV_TYPE_ANTENNA_TRACKER
        || mavType == MAV_TYPE_CAMERA || mavType == MAV_TYPE_OSD;
}

bool isCoreFlightMessage(uint32_t msgid)
{
    switch (msgid) {
    case MAVLINK_MSG_ID_GLOBAL_POSITION_INT:
    case MAVLINK_MSG_ID_ATTITUDE:
    case MAVLINK_MSG_ID_GPS_RAW_INT:
    case MAVLINK_MSG_ID_GPS2_RAW:
    case MAVLINK_MSG_ID_VFR_HUD:
    case MAVLINK_MSG_ID_SYS_STATUS:
        return true;
    default:
        return false;
    }
}
} // namespace

QColor VehicleHub::paletteColor(int slotIndex)
{
    const int n = int(std::size(kFleetColors));
    return kFleetColors[((slotIndex % n) + n) % n];
}

VehicleHub::VehicleHub(LinkManager *link, QObject *parent) : QObject(parent), m_link(link)
{
    m_sharedOrigin.onMoved = [this](LatLon o) {
        m_baseState.sceneOrigin = o;
        m_baseState.sceneOriginEpoch = m_sharedOrigin.epoch();
        for (auto &[_, slot] : m_vehicles) {
            slot.state.sceneOrigin = o;
            slot.state.sceneOriginEpoch = m_sharedOrigin.epoch();
        }
    };
    m_baseMapper.setSharedOrigin(&m_sharedOrigin, 50000.0);

    m_snapshot = std::make_shared<const VehicleState>(m_baseState);
    m_fleetSnapshot = std::make_shared<const FleetSnapshot>();

    if (link) {
        connect(link, &LinkManager::message, this, &VehicleHub::onMessage, Qt::DirectConnection);
        connect(link, &LinkManager::linkOpened, this, [this](int linkId, const QString &type, const QString &kind, const QString &) {
            const bool wasConnected = !m_openLinks.isEmpty();
            m_openLinks[linkId] = LinkInfo{type, kind, 0.0, wallMs()};
            if (!wasConnected) {
                resetBaseVehicle();
                m_baseState.connected = true;
                m_mode = u"LIVE"_s;
                m_baseState.mode = m_mode;
                m_baseState.connectionType = type;
                m_baseState.linkType = kind;
                publish();
                emit connectionChanged(true, type);
            } else {
                publish();
            }
        }, Qt::DirectConnection);

        // Fallback when tests or replay only emit connected(type) without linkOpened
        connect(link, &LinkManager::connected, this, [this](const QString &type) {
            if (!m_openLinks.isEmpty()) return;
            resetBaseVehicle();
            m_baseState.connected = true;
            m_mode = u"LIVE"_s;
            m_baseState.mode = m_mode;
            m_baseState.connectionType = type;
            publish();
            emit connectionChanged(true, type);
        }, Qt::DirectConnection);

        connect(link, &LinkManager::linkClosed, this, [this](int linkId) {
            m_openLinks.remove(linkId);
            bool removedVehicle = false;
            for (auto it = m_vehicles.begin(); it != m_vehicles.end();) {
                if (it->second.state.linkId == linkId) {
                    it = m_vehicles.erase(it);
                    removedVehicle = true;
                } else {
                    ++it;
                }
            }
            if (m_openLinks.isEmpty()) {
                const bool was = m_baseState.connected || !m_vehicles.empty();
                m_vehicles.clear();
                m_selectedSysId = 0;
                m_selectedAtomic.store(1);
                m_baseState.connected = false;
                m_baseState.connectionType = u"none"_s;
                m_baseState.linkType.clear();
                m_baseState.linkKbps = 0;
                publish();
                emit vehiclesChanged();
                if (was) emit connectionChanged(false, QString());
                return;
            }
            ensurePrimarySelection();
            publish();
            if (removedVehicle) emit vehiclesChanged();
        }, Qt::DirectConnection);

        connect(link, &LinkManager::connectionState, this, [this](const QString &st) {
            if (st != "DISCONNECTED"_L1) return;
            const bool was = m_baseState.connected || !m_vehicles.empty();
            m_openLinks.clear();
            m_vehicles.clear();
            m_selectedSysId = 0;
            m_selectedAtomic.store(1);
            m_baseState.connected = false;
            m_baseState.connectionType = u"none"_s;
            m_baseState.linkType.clear();
            m_baseState.linkKbps = 0;
            publish();
            emit vehiclesChanged();
            if (was) emit connectionChanged(false, QString());
        }, Qt::DirectConnection);

        connect(link, &LinkManager::linkStatsFor, this, [this](int linkId, const QString &type, const QString &kind, double kbps, qint64) {
            const qint64 now = wallMs();
            m_openLinks[linkId] = LinkInfo{type, kind, kbps, now};
            for (auto &[_, slot] : m_vehicles) {
                if (slot.state.linkId == linkId) {
                    slot.state.connectionType = type;
                    slot.state.linkType = kind;
                    slot.state.linkKbps = kbps;
                    slot.state.lastLinkStatsTime = now;
                }
            }
            if (m_vehicles.empty()) {
                m_baseState.connectionType = type;
                m_baseState.linkType = kind;
                m_baseState.linkKbps = kbps;
                m_baseState.lastLinkStatsTime = now;
            }
            publish();
        }, Qt::DirectConnection);
    }
}

void VehicleHub::resetBaseVehicle()
{
    const VehicleState fresh;
    m_baseState.rangefinderDist.reset();
    m_baseState.windDataTime = 0;
    m_baseState.as = m_baseState.gs = m_baseState.vs = 0;
    m_baseState.vn = m_baseState.ve = m_baseState.vd = 0;
    m_baseState.firmwareVersion.clear();
    m_baseState.modelName.clear();
    m_baseState.preArmReport = VehicleState::PreArm::Unknown;
    m_baseState.preArmText.clear();
    m_baseState.sensorsPresent = m_baseState.sensorsEnabled = m_baseState.sensorsHealth = 0;
    m_baseState.batteries.clear();
    m_baseState.gimbal = {};
    m_baseState.gimbalLimits.reset();
    m_baseState.cameraFovTime = 0;
    m_baseState.cameraId = 0;
    m_baseState.cameraZoom = 0;
    m_baseState.ekfDiff = {};
    m_baseState.sysStatusTime = m_baseState.ekfDataTime = m_baseState.gnssIntegrityTime = m_baseState.gpsDataTime = 0;
    m_baseState.magCalTime = m_baseState.navDataTime = m_baseState.appWindTime = 0;
    m_baseState.gpsFix = fresh.gpsFix;
    m_baseState.gpsNumSat = fresh.gpsNumSat;
    m_baseState.gpsHdop = fresh.gpsHdop;
    m_baseState.gpsVdop = fresh.gpsVdop;
    m_baseState.gpsReceiver = fresh.gpsReceiver;
    m_baseState.batteryVoltage = m_baseState.batteryCurrent = 0;
    m_baseState.batteryRemaining = fresh.batteryRemaining;
    m_baseState.batteryCells = fresh.batteryCells;
    m_baseState.batteryCellsSource = fresh.batteryCellsSource;
    m_baseMapper.newVehicle();
    m_baseState.rssi.reset();
    m_baseState.remRssi.reset();
    m_baseState.homeLat.reset();
    m_baseState.homeLon.reset();
    m_baseState.homeAlt.reset();
    m_baseState.rcChannels = fresh.rcChannels;
    m_baseState.servoOutputs = fresh.servoOutputs;
    m_baseState.rpmSensor = fresh.rpmSensor;
    m_baseState.rpmTime = 0;
    m_baseState.esc = fresh.esc;
    m_baseState.missionCount = m_baseState.missionCurrentSeq = 0;
    m_baseState.terrainPending = m_baseState.terrainLoaded = 0;
    m_baseState.lastAckCommand = m_baseState.lastAckResult = -1;
    m_baseState.statusText.clear();
    m_baseState.statusTextTime = 0;
    m_baseState.vibX = m_baseState.vibY = m_baseState.vibZ = 0;
    m_baseState.vibClip0 = m_baseState.vibClip1 = m_baseState.vibClip2 = 0;
    m_baseState.vibHistory.clear();
    m_baseState.armed = false;
    m_baseState.armedSinceMs = 0;
    m_baseState.flightMs = 0;
    m_baseState.hasPosition = false;
}

template <typename F>
void VehicleHub::post(F &&f)
{
    if (QThread::currentThread() == thread()) f();
    else QMetaObject::invokeMethod(this, std::forward<F>(f), Qt::QueuedConnection);
}

std::shared_ptr<const VehicleState> VehicleHub::snapshot() const
{
    QMutexLocker lock(&m_snapLock);
    return m_snapshot;
}

std::shared_ptr<const FleetSnapshot> VehicleHub::fleetSnapshot() const
{
    QMutexLocker lock(&m_snapLock);
    return m_fleetSnapshot;
}

QColor VehicleHub::pickNextColor() const
{
    const int n = int(std::size(kFleetColors));
    for (int i = 0; i < n; ++i) {
        const QColor candidate = kFleetColors[i];
        const bool used = std::any_of(m_vehicles.cbegin(), m_vehicles.cend(),
                                      [&](const auto &kv) { return kv.second.color == candidate; });
        if (!used) return candidate;
    }
    return paletteColor(int(m_vehicles.size()));
}

VehicleHub::VehicleSlot *VehicleHub::ensureVehicle(int sysId, int compId, int linkId, bool *created)
{
    if (created) *created = false;
    auto it = m_vehicles.find(sysId);
    if (it != m_vehicles.end()) {
        if (linkId > 0 && it->second.state.linkId != linkId) {
            it->second.state.linkId = linkId;
            if (const auto lit = m_openLinks.constFind(linkId); lit != m_openLinks.cend()) {
                it->second.state.connectionType = lit->type;
                it->second.state.linkType = lit->kind;
                it->second.state.linkKbps = lit->kbps;
            }
        }
        return &it->second;
    }

    VehicleSlot slot;
    slot.sysId = sysId;
    slot.color = pickNextColor();
    slot.mapper = std::make_unique<StateMapper>();
    slot.mapper->setSharedOrigin(&m_sharedOrigin, 50000.0);
    slot.mapper->setBatteryGauge(m_cellEmpty, m_cellFull, m_fixedCells);
    slot.mapper->relativeNav().setSettings(m_relNavSettings);

    StateMapper::Hooks hooks;
    hooks.surface = m_surfaceFn;
    hooks.rememberLastHome = [this, sysId](double lat, double lon) {
        if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit lastHomeChanged(lat, lon);
    };
    hooks.commandAck = [this, sysId](int c, int r) {
        if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit commandAck(c, r);
    };
    hooks.statusText = [this, sysId](int sev, const QString &t) {
        if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit statusText(sev, t);
        else emit statusText(sev, u"[SYS %1] %2"_s.arg(sysId).arg(t));
    };
    slot.mapper->setHooks(std::move(hooks));

    slot.state.mode = m_mode;
    slot.state.connected = m_mode != "REPLAY"_L1 && (!m_openLinks.isEmpty() || m_baseState.connected || linkId > 0);
    slot.state.systemId = sysId;
    slot.state.componentId = compId > 0 ? compId : 1;
    slot.state.linkId = linkId;
    slot.state.assignedColor = slot.color;
    slot.state.offsetAlt = m_offsetAlt;
    slot.state.adsbEnabled = m_adsbEnabled;
    slot.state.traffic = m_sharedTraffic;
    slot.state.sceneOrigin = m_sharedOrigin.origin();
    slot.state.sceneOriginEpoch = m_sharedOrigin.epoch();
    slot.state.lat = m_sharedOrigin.origin().lat;
    slot.state.lon = m_sharedOrigin.origin().lon;
    if (const auto lit = m_openLinks.constFind(linkId); lit != m_openLinks.cend()) {
        slot.state.connectionType = lit->type;
        slot.state.linkType = lit->kind;
        slot.state.linkKbps = lit->kbps;
        slot.state.lastLinkStatsTime = lit->lastStatsMs;
    } else {
        slot.state.connectionType = m_baseState.connectionType;
        slot.state.linkType = m_baseState.linkType;
        slot.state.linkKbps = m_baseState.linkKbps;
    }

    auto [insIt, _] = m_vehicles.emplace(sysId, std::move(slot));
    if (created) *created = true;
    LOG_I("vehicle") << "registered vehicle SYS ID" << sysId << "colour" << insIt->second.color.name();
    ensurePrimarySelection();
    return &insIt->second;
}

void VehicleHub::ensurePrimarySelection()
{
    const int prev = m_selectedSysId;
    if (m_vehicles.empty()) {
        m_selectedSysId = 0;
        m_selectedAtomic.store(1);
    } else if (m_vehicles.size() == 1) {
        // Single vehicle present: always default to it as the primary vehicle
        m_selectedSysId = m_vehicles.begin()->first;
        m_selectedAtomic.store(m_selectedSysId);
    } else if (m_selectedSysId == 0 || m_vehicles.find(m_selectedSysId) == m_vehicles.end()) {
        m_selectedSysId = m_vehicles.begin()->first;
        m_selectedAtomic.store(m_selectedSysId);
    }
    if (m_selectedSysId > 0 && m_selectedSysId != prev) {
        LOG_I("vehicle") << "primary vehicle -> SYS ID" << m_selectedSysId;
        emit selectedVehicleChanged(m_selectedSysId);
    }
}

void VehicleHub::selectVehicle(int sysId)
{
    post([this, sysId] {
        if (m_vehicles.find(sysId) == m_vehicles.end()) return;
        if (m_selectedSysId == sysId) return;
        m_selectedSysId = sysId;
        m_selectedAtomic.store(sysId);
        LOG_I("vehicle") << "operator selected primary vehicle SYS ID" << sysId;
        publish();
        emit selectedVehicleChanged(sysId);
        emit vehiclesChanged();
    });
}

void VehicleHub::clearTrails()
{
    post([this] {
        for (auto &[_, slot] : m_vehicles) {
            slot.trail = std::make_shared<std::vector<TrailPoint>>();
            ++slot.trailVersion;
        }
        publish();
    });
}

VehicleState &VehicleHub::activeState()
{
    if (m_selectedSysId > 0) {
        const auto it = m_vehicles.find(m_selectedSysId);
        if (it != m_vehicles.end()) return it->second.state;
    }
    if (!m_vehicles.empty()) return m_vehicles.begin()->second.state;
    return m_baseState;
}

void VehicleHub::updateFlightTimer(VehicleState &s, qint64 now)
{
    if (s.armed && !s.armedSinceMs) {
        s.armedSinceMs = now;
    } else if (!s.armed && s.armedSinceMs) {
        s.flightMs += std::max<qint64>(0, now - s.armedSinceMs);
        s.armedSinceMs = 0;
    }
}

void VehicleHub::sampleTrail(VehicleSlot &slot)
{
    const VehicleState &s = slot.state;
    if (s.relativeMode != slot.wasRelative) {
        slot.wasRelative = s.relativeMode;
        slot.trail = std::make_shared<std::vector<TrailPoint>>();
        ++slot.trailVersion;
    }
    if (!s.hasPosition) return;

    auto &vecPtr = slot.trail;
    if (!vecPtr->empty()) {
        const TrailPoint &last = vecPtr->back();
        const double dHoriz = flatDistance(last.lat, last.lon, s.lat, s.lon);
        const double d3 = std::hypot(dHoriz, s.rawAlt - double(last.alt));
        if (dHoriz > kTrailMaxJumpM) {
            vecPtr = std::make_shared<std::vector<TrailPoint>>();
            ++slot.trailVersion;
        } else if (d3 < kTrailMinStepM) {
            return;
        }
    }
    if (vecPtr.use_count() > 1) vecPtr = std::make_shared<std::vector<TrailPoint>>(*vecPtr);
    if (vecPtr->size() >= kMaxFleetTrailPoints) {
        std::size_t w = 0;
        for (std::size_t r = 0; r < vecPtr->size(); r += 2) (*vecPtr)[w++] = (*vecPtr)[r];
        vecPtr->resize(w);
        ++slot.trailVersion;
    }
    vecPtr->push_back(TrailPoint{s.lat, s.lon, float(s.rawAlt)});
}

void VehicleHub::publish()
{
    const qint64 now = wallMs();
    const VehicleState &primary = activeState();
    auto snap = std::make_shared<const VehicleState>(primary);

    auto fleet = std::make_shared<FleetSnapshot>();
    fleet->reserve(m_vehicles.size());
    for (const auto &[id, slot] : m_vehicles) {
        const VehicleState &vs = slot.state;
        FleetVehicle fv;
        fv.systemId = id;
        fv.componentId = vs.componentId;
        fv.linkId = vs.linkId;
        fv.color = slot.color;
        fv.selected = (id == m_selectedSysId) || (m_vehicles.size() == 1);
        fv.connected = vs.connected;
        fv.heartbeatAlive = vs.lastHeartbeatTime > 0 && (now - vs.lastHeartbeatTime < kHeartbeatAliveMs);
        fv.hasPosition = vs.hasPosition;
        fv.armed = vs.armed;
        fv.vehicleType = vs.vehicleType;
        fv.autopilotType = vs.autopilotType;
        fv.flightMode = vs.flightMode;
        fv.connectionType = vs.connectionType;
        fv.lat = vs.lat;
        fv.lon = vs.lon;
        fv.rawAlt = vs.rawAlt;
        fv.offsetAlt = vs.offsetAlt;
        fv.roll = vs.roll;
        fv.pitch = vs.pitch;
        fv.yaw = vs.yaw;
        fv.gs = vs.gs;
        fv.vs = vs.vs;
        fv.lastHeartbeatTime = vs.lastHeartbeatTime;
        fv.posTime = vs.posTime;
        fv.trailVersion = slot.trailVersion;
        fv.trail = slot.trail;
        fleet->push_back(std::move(fv));
    }

    {
        QMutexLocker lock(&m_snapLock);
        m_snapshot = std::move(snap);
        m_fleetSnapshot = std::move(fleet);
    }
    emit published();
}

void VehicleHub::onMessage(const MavMessage &m)
{
    if (m.replay != (m_mode == "REPLAY"_L1)) return;
    const uint8_t sysId = m.msg.sysid;
    const uint8_t compId = m.msg.compid;
    if (sysId == 0 || sysId == mav::kGcsSystemId) return;

    const std::int64_t now = m.arrivalMs ? m.arrivalMs : wallMs();

    // Shared ADS-B traffic across all vehicles
    if (m.msg.msgid == MAVLINK_MSG_ID_ADSB_VEHICLE) {
        if (!m_adsbEnabled) return;
        VehicleState tmp;
        tmp.adsbEnabled = true;
        tmp.traffic = m_sharedTraffic;
        m_baseMapper.apply(m, tmp);
        m_sharedTraffic = std::move(tmp.traffic);
        m_sharedTraffic.erase(std::remove_if(m_sharedTraffic.begin(), m_sharedTraffic.end(),
                                             [&](const TrafficEntry &t) { return now - t.ts >= kAdsbMaxAgeMs; }),
                              m_sharedTraffic.end());
        m_baseState.traffic = m_sharedTraffic;
        for (auto &[_, slot] : m_vehicles) slot.state.traffic = m_sharedTraffic;
        publish();
        return;
    }

    auto it = m_vehicles.find(sysId);
    VehicleSlot *slot = it != m_vehicles.end() ? &it->second : nullptr;
    bool created = false;
    if (!slot) {
        if (m.msg.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
            if (compId != MAV_COMP_ID_AUTOPILOT1) return;
            mavlink_heartbeat_t hb;
            mavlink_msg_heartbeat_decode(&m.msg, &hb);
            if (isNonVehicleMavType(hb.type)) return;
            slot = ensureVehicle(sysId, compId, m.linkId, &created);
        } else if (compId == MAV_COMP_ID_AUTOPILOT1 && isCoreFlightMessage(m.msg.msgid)) {
            slot = ensureVehicle(sysId, compId, m.linkId, &created);
        } else {
            return;
        }
    }

    const int prevType = slot->state.vehicleType;
    const bool prevArmed = slot->state.armed;

    slot->state.mode = m_mode;
    if (m_mode != "REPLAY"_L1) slot->state.connected = true;
    slot->state.traffic = m_sharedTraffic;

    slot->mapper->apply(m, slot->state);
    slot->mapper->finish(slot->state, now);
    updateFlightTimer(slot->state, now);
    sampleTrail(*slot);

    publish();

    if (created) {
        if (!m.replay) emit vehicleDiscovered(sysId, compId);
        emit vehiclesChanged();
    } else if (slot->state.vehicleType != prevType || slot->state.armed != prevArmed) {
        emit vehiclesChanged();
    }
}

void VehicleHub::mutate(std::function<void(VehicleState &)> fn)
{
    post([this, fn = std::move(fn)] {
        VehicleState &s = activeState();
        const std::vector<TrafficEntry> beforeTraffic = s.traffic;
        fn(s);
        if (s.traffic.size() != beforeTraffic.size() || !s.traffic.empty()) {
            m_sharedTraffic = s.traffic;
            m_baseState.traffic = m_sharedTraffic;
            for (auto &[_, slot] : m_vehicles) slot.state.traffic = m_sharedTraffic;
        }
        publish();
    });
}

void VehicleHub::setMode(const QString &mode)
{
    post([this, mode] {
        m_mode = mode;
        m_baseState.mode = mode;
        for (auto &[_, slot] : m_vehicles) slot.state.mode = mode;
        publish();
    });
}

void VehicleHub::setAdsbEnabled(bool on)
{
    post([this, on] {
        m_adsbEnabled = on;
        if (!on) m_sharedTraffic.clear();
        m_baseState.adsbEnabled = on;
        if (!on) m_baseState.traffic.clear();
        for (auto &[_, slot] : m_vehicles) {
            slot.state.adsbEnabled = on;
            if (!on) slot.state.traffic.clear();
        }
        publish();
    });
}

void VehicleHub::setBatteryGauge(double cellEmpty, double cellFull, int cells)
{
    post([this, cellEmpty, cellFull, cells] {
        m_cellEmpty = cellEmpty;
        m_cellFull = cellFull;
        m_fixedCells = std::max(0, cells);
        m_baseMapper.setBatteryGauge(cellEmpty, cellFull, cells);
        for (auto &[_, slot] : m_vehicles) slot.mapper->setBatteryGauge(cellEmpty, cellFull, cells);
    });
}

void VehicleHub::setAltitudeOffset(double metres)
{
    post([this, metres] {
        m_offsetAlt = metres;
        m_baseState.offsetAlt = metres;
        for (auto &[_, slot] : m_vehicles) slot.state.offsetAlt = metres;
        publish();
    });
}

void VehicleHub::setSurface(std::function<std::optional<double>(double, double)> fn)
{
    post([this, fn = std::move(fn)] {
        m_surfaceFn = fn;
        StateMapper::Hooks bh;
        bh.surface = m_surfaceFn;
        m_baseMapper.setHooks(bh);
        for (auto &[sysId, slot] : m_vehicles) {
            StateMapper::Hooks h;
            h.surface = m_surfaceFn;
            h.rememberLastHome = [this, sysId](double lat, double lon) {
                if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit lastHomeChanged(lat, lon);
            };
            h.commandAck = [this, sysId](int c, int r) {
                if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit commandAck(c, r);
            };
            h.statusText = [this, sysId](int sev, const QString &t) {
                if (sysId == m_selectedSysId || m_vehicles.size() <= 1) emit statusText(sev, t);
                else emit statusText(sev, u"[SYS %1] %2"_s.arg(sysId).arg(t));
            };
            slot.mapper->setHooks(std::move(h));
        }
    });
}

void VehicleHub::setRelativeNav(const RelativeNav::Settings &s)
{
    post([this, s] {
        m_relNavSettings = s;
        const qint64 now = wallMs();
        m_baseMapper.relativeNav().setSettings(s);
        m_baseMapper.finish(m_baseState, now);
        for (auto &[_, slot] : m_vehicles) {
            slot.mapper->relativeNav().setSettings(s);
            slot.mapper->finish(slot.state, now);
        }
        publish();
    });
}

void VehicleHub::resetRelativeNav()
{
    post([this] {
        const qint64 now = wallMs();
        if (m_selectedSysId > 0) {
            if (auto it = m_vehicles.find(m_selectedSysId); it != m_vehicles.end()) {
                it->second.mapper->relativeNav().reset();
                it->second.mapper->finish(it->second.state, now);
                it->second.trail = std::make_shared<std::vector<TrailPoint>>();
                ++it->second.trailVersion;
            }
        } else {
            m_baseMapper.relativeNav().reset();
            m_baseMapper.finish(m_baseState, now);
        }
        publish();
    });
}

void VehicleHub::resetTelemetry()
{
    post([this] {
        if (m_mode == "REPLAY"_L1 || m_openLinks.isEmpty()) {
            m_vehicles.clear();
            m_selectedSysId = 0;
            m_selectedAtomic.store(1);
            emit vehiclesChanged();
        } else {
            for (auto &[_, slot] : m_vehicles) {
                slot.mapper->resetTelemetry(slot.state);
                slot.state.assignedColor = slot.color;
                slot.trail = std::make_shared<std::vector<TrailPoint>>();
                ++slot.trailVersion;
            }
        }
        m_baseMapper.resetTelemetry(m_baseState);
        publish();
    });
}

void VehicleHub::awaitSceneOriginFix()
{
    post([this] {
        // Only await a new scene origin when no vehicle has established one yet
        if (m_vehicles.empty()) m_sharedOrigin.awaitFix();
    });
}

void VehicleHub::setSceneOrigin(double lat, double lon)
{
    post([this, lat, lon] {
        m_sharedOrigin.set(lat, lon);
        publish();
    });
}

void VehicleHub::startDemo(DemoFlight::TerrainFn terrain)
{
    post([this, terrain = std::move(terrain)] {
        m_demo = std::make_unique<DemoFlight>(terrain);
        m_demoTimer = new QTimer(this);
        m_demoTimer->setTimerType(Qt::PreciseTimer);
        m_demoTimer->setInterval(16);
        connect(m_demoTimer, &QTimer::timeout, this, [this] {
            const qint64 now = wallMs();
            const double dt = m_demoLast ? (now - m_demoLast) / 1000.0 : 0.016;
            m_demoLast = now;
            if (!m_openLinks.isEmpty() || !m_vehicles.empty() || !m_baseState.isDemo()) return;
            m_demo->step(m_baseState, dt, double(now));
            publish();
        });
        m_demoTimer->start();
    });
}

} // namespace corv
