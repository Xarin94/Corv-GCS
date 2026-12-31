#include "ui/VehicleModel.h"

#include "core/Clock.h"
#include "core/Geo.h"
#include "link/Mavlink.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/FlightModes.h"
#include "terrain/Hgt.h"
#include "vehicle/VehicleHub.h"

#include <algorithm>
#include <vector>

using namespace Qt::StringLiterals;

namespace corv {

VehicleModel *VehicleModel::s_instance = nullptr;

VehicleModel::VehicleModel(VehicleHub *hub, QObject *parent) : QObject(parent), m_hub(hub)
{
    s_instance = this;
    m_s = hub->snapshot();
    refreshVehicles(wallMs(), true);
    connect(m_hub, &VehicleHub::vehiclesChanged, this, [this] { refreshVehicles(wallMs(), true); }, Qt::QueuedConnection);
    connect(m_hub, &VehicleHub::selectedVehicleChanged, this, [this](int) {
        m_s = m_hub->snapshot();
        refreshVehicles(wallMs(), true);
        emit updated();
    }, Qt::QueuedConnection);
    m_timer.setInterval(33);
    connect(&m_timer, &PacedTimer::timeout, this, &VehicleModel::poll);
    m_timer.start();
}

void VehicleModel::poll()
{
    auto s = m_hub->snapshot();
    const qint64 now = wallMs();
    refreshVehicles(now, false);
    if (s == m_s && !s->armed) return;
    m_s = std::move(s);
    emit updated();
}

void VehicleModel::refreshVehicles(qint64 now, bool force)
{
    auto fleet = m_hub->fleetSnapshot();
    if (!force && fleet == m_fleet && now - m_lastFleetCheck < 1000) return;
    m_fleet = std::move(fleet);
    m_lastFleetCheck = now;

    QVariantList list;
    if (m_fleet) {
        list.reserve(qsizetype(m_fleet->size()));
        for (const FleetVehicle &fv : *m_fleet) {
            list << QVariantMap{{u"sysId"_s, fv.systemId},
                                {u"compId"_s, fv.componentId},
                                {u"label"_s, u"SYS %1"_s.arg(fv.systemId)},
                                {u"typeName"_s, modes::vehicleTypeName(fv.vehicleType)},
                                {u"flightMode"_s, fv.flightMode},
                                {u"color"_s, fv.color.name(QColor::HexRgb)},
                                {u"armed"_s, fv.armed},
                                {u"alive"_s, fv.lastHeartbeatTime > 0 && (now - fv.lastHeartbeatTime < 3000)},
                                {u"selected"_s, fv.selected}};
        }
    }
    if (list != m_vehicles) {
        m_vehicles = std::move(list);
        emit vehiclesChanged();
    }
}

bool VehicleModel::heartbeatAlive() const
{
    if (!m_s->connected) return false;
    return wallMs() - m_s->lastHeartbeatTime < 3000;
}

QString VehicleModel::modeClass() const { return modes::modeClass(m_s->flightMode); }

QStringList VehicleModel::availableModes() const
{
    QStringList out;
    for (const auto &m : modes::available(m_s->vehicleType, m_s->connectionType)) out << m.second;
    return out;
}

QString VehicleModel::vehicleTypeName() const { return modes::vehicleTypeName(m_s->vehicleType); }
bool VehicleModel::groundSpeedOnly() const
{
    return modes::isRoverType(m_s->vehicleType) || modes::isSubType(m_s->vehicleType);
}
double VehicleModel::rollDeg() const { return m_s->roll * kRad; }
double VehicleModel::pitchDeg() const { return m_s->pitch * kRad; }

double VehicleModel::headingDeg() const
{
    double h = std::fmod(m_s->yaw * kRad, 360.0);
    return h < 0 ? h + 360 : h;
}

double VehicleModel::homeDistance() const
{
    if (!m_s->homeLat || !m_s->homeLon) return 0;
    return flatDistance(*m_s->homeLat, *m_s->homeLon, m_s->lat, m_s->lon);
}

double VehicleModel::homeBearing() const
{
    if (!m_s->homeLat || !m_s->homeLon) return std::numeric_limits<double>::quiet_NaN();
    const double dN = *m_s->homeLat - m_s->lat;
    const double dE = (*m_s->homeLon - m_s->lon) * std::cos(m_s->lat * M_PI / 180.0);
    if (dN == 0 && dE == 0) return std::numeric_limits<double>::quiet_NaN();
    const double b = std::atan2(dE, dN) * kRad;
    return b < 0 ? b + 360 : b;
}

bool VehicleModel::hasWind() const { return (m_s->connected || m_s->isDemo()) && m_s->windDataTime && wallMs() - m_s->windDataTime < 5000; }
bool VehicleModel::hasNav() const { return m_s->connected && m_s->navDataTime && wallMs() - m_s->navDataTime < 3000; }

double VehicleModel::ekfVariance() const
{
    if (!m_s->connected || !m_s->ekfDataTime || wallMs() - m_s->ekfDataTime > 5000) return std::numeric_limits<double>::quiet_NaN();
    return m_s->ekfVariance;   // the largest of the variances (StateMapper)
}

bool VehicleModel::receiveOnly() const { return m_s->connected && ecosystemOf(*m_s).receiveOnly; }
QString VehicleModel::refusal() const { return QString::fromLatin1(ecosystemOf(*m_s).refusal); }

double VehicleModel::ekfDistance() const
{
    if (!m_s->connected || !m_s->ekfDiff.time || wallMs() - m_s->ekfDiff.time > 5000) return std::numeric_limits<double>::quiet_NaN();
    return m_s->ekfDiff.horizontal;
}

QString VehicleModel::gpsFixName() const { return modes::gpsFixName(m_s->gpsFix); }

bool VehicleModel::gpsStale() const
{
    // A GPS_RAW_INT / GPS2_RAW older than 5 s shows as no GPS: a vehicle without GPS sends none
    return m_s->connected && wallMs() - m_s->gpsDataTime > 5000;
}

QVariantList VehicleModel::batteryPacks() const
{
    const double none = std::numeric_limits<double>::quiet_NaN();
    QVariantList out;
    const auto add = [&](const VehicleState::BatteryPack &b) {
        QVariantList cells;
        for (const double v : b.cells) cells << v;
        out << QVariantMap{{u"id"_s, b.id}, {u"voltage"_s, b.voltage}, {u"current"_s, b.current.value_or(none)},
                           {u"consumed"_s, b.consumedMah}, {u"capacity"_s, b.capacityMah}, {u"cycles"_s, b.cycles},
                           {u"temperature"_s, b.temperature.value_or(none)}, {u"remaining"_s, b.remaining},
                           {u"seconds"_s, b.secondsLeft}, {u"cells"_s, cells}, {u"cellCount"_s, b.cellCount}};
    };
    const std::int64_t now = wallMs();
    // In a replay the last one stays on screen while paused
    for (const auto &b : m_s->batteries)
        if (b.time && (now - b.time < 15000 || m_s->mode == "REPLAY"_L1)) add(b);
    if (out.isEmpty() && m_s->batteryVoltage > 0) {
        // SYS_STATUS alone
        VehicleState::BatteryPack b;
        b.voltage = m_s->batteryVoltage;
        b.current = m_s->batteryCurrent;
        b.remaining = m_s->batteryRemaining;
        add(b);
    }
    if (!out.isEmpty()) {
        // What the rest of the program counts the first battery's cells as (SYS CONFIG, or from the voltage)
        QVariantMap first = out[0].toMap();
        if (first.value(u"cells"_s).toList().isEmpty() && m_s->batteryCells > 0) first[u"cellCount"_s] = m_s->batteryCells;
        out[0] = first;
    }
    return out;
}

bool VehicleModel::signalInPercent() const { return ecosystemOf(*m_s).signalInPercent; }

int VehicleModel::signalBars() const
{
    // The steps of the 3GPP signal quality, 2 / 6 / 10 / 15 / 20 (updateSignalBars)
    if (signalInPercent()) return m_s->rssi ? std::clamp(int(std::ceil(m_s->linkQuality / 20)), 0, 5) : -1;
    if (m_s->rssi) {
        const int dbm = int(std::lround(rssiDbm()));   // the scale has ~0.5 dB steps
        int n = 0;
        for (const int t : {-109, -101, -93, -83, -73}) n += dbm >= t;
        return n;
    }
    return m_s->linkQuality > 0 ? std::min(5, int(std::ceil(m_s->linkQuality / 20))) : -1;
}

QString VehicleModel::flightTime() const
{
    const qint64 active = (m_s->armed && m_s->armedSinceMs > 0) ? std::max<qint64>(0, wallMs() - m_s->armedSinceMs) : 0;
    const qint64 ms = m_s->flightMs + active;
    const qint64 s = ms / 1000;
    return u"%1:%2:%3"_s.arg(s / 3600, 2, 10, '0'_L1).arg((s / 60) % 60, 2, 10, '0'_L1).arg(s % 60, 2, 10, '0'_L1);
}

double VehicleModel::terrainAgl() const
{
    // Above the terrain model under the vehicle; in the relative mode, above the zero plane
    const double alt = m_s->rawAlt + m_s->offsetAlt;
    if (m_s->relativeMode) return alt;
    if (const auto h = HgtStore::instance().elevation(m_s->lat, m_s->lon)) return alt - *h;
    return std::numeric_limits<double>::quiet_NaN();
}

/// The 4 nearest traffic entries, sorted by distance from the vehicle, as the
/// rows of the traffic table: callsign (else ICAO address), altitude in whole
/// metres, distance in km with one decimal (getNearestTraffic + updateUI).
QVariantList VehicleModel::nearestTraffic() const
{
    QVariantList out;
    if (m_s->traffic.empty()) return out;
    std::vector<std::pair<double, const TrafficEntry *>> list;
    list.reserve(m_s->traffic.size());
    for (const TrafficEntry &t : m_s->traffic) list.emplace_back(haversine(m_s->lat, m_s->lon, t.lat, t.lon), &t);
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
    for (std::size_t i = 0; i < list.size() && i < 4; ++i) {
        const TrafficEntry &t = *list[i].second;
        out.append(QVariantMap{{u"callsign"_s, t.callsign.isEmpty() ? t.icao24 : t.callsign},
                               {u"alt"_s, QString::number(std::lround(t.alt))},
                               {u"dist"_s, QString::number(list[i].first / 1000, 'f', 1)}});
    }
    return out;
}

QVariantMap VehicleModel::collisionAlert() const
{
    const TrafficCollisionAlert ca = computeTrafficCollision(*m_s);
    return QVariantMap{
        {u"active"_s, ca.active},
        {u"callsign"_s, ca.callsign},
        {u"alt"_s, ca.alt},
        {u"deltaH"_s, ca.deltaH},
        {u"closingSpeed"_s, ca.closingSpeed},
        {u"dist"_s, ca.dist},
        {u"bearing"_s, ca.bearing}
    };
}

QString VehicleModel::autopilotName() const
{
    switch (m_s->autopilotType) {
    case MAV_AUTOPILOT_ARDUPILOTMEGA: return u"ArduPilot"_s;
    case MAV_AUTOPILOT_PX4: return u"PX4"_s;
    case MAV_AUTOPILOT_GENERIC:
        if (ecosystemOf(*m_s).id != Ecosystem::Id::Dji) return u"Generic"_s;
        return m_s->modelName.isEmpty() ? u"DJI"_s : m_s->modelName;
    default: return u"Autopilot %1"_s.arg(m_s->autopilotType);
    }
}

} // namespace corv
