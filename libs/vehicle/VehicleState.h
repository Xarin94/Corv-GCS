// VehicleState.h - the vehicle as the GCS knows it (the telemetry part of STATE in
// js/core/state.js). Written only by the link thread (StateMapper), published
// as an immutable snapshot after every message; the render thread and the
// GUI read the latest snapshot without locks.
//
// Units as in the Electron STATE: radians for attitude, metres, m/s, degrees
// for lat/lon, wall-clock milliseconds for every *Time field.
#pragma once

#include "core/Geo.h"
#include "vehicle/Proximity.h"

#include <QColor>
#include <QString>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace corv {

struct TrafficEntry {
    QString icao24, callsign;
    double lat = 0, lon = 0, alt = 0;      // alt m
    double velocity = 0, heading = 0;      // m/s, deg
    double vertRate = 0;                   // m/s
    bool onGround = false;
    std::int64_t ts = 0;                   // received
    std::int64_t posTs = 0;                // when the position was measured
};
/// An aircraft heard again replaces what was known of it.
inline void mergeTraffic(std::vector<TrafficEntry> &list, const TrafficEntry &e)
{
    const auto it = std::find_if(list.begin(), list.end(), [&](const TrafficEntry &t) { return t.icao24 == e.icao24; });
    if (it == list.end()) return list.push_back(e);
    const QString name = e.callsign.isEmpty() ? it->callsign : e.callsign;   // known from another receiver, unknown to this one
    *it = e;
    it->callsign = name;
}
/// Those not heard for 60 s go.
inline void purgeTraffic(std::vector<TrafficEntry> &list, std::int64_t now)
{
    std::erase_if(list, [now](const TrafficEntry &t) { return now - t.ts >= 60000; });
}

struct TrafficCollisionAlert {
    bool active = false;
    QString callsign;
    double alt = 0;            // other aircraft altitude, m MSL
    double deltaH = 0;         // other alt - ownship alt, m
    double closingSpeed = 0;   // m/s: positive when approaching, negative when receding
    double dist = 0;           // horizontal distance, m
    double bearing = 0;        // true bearing from ownship to traffic (arrival direction), deg
};

struct CellNeighbour {
    int pci = 0;
    unsigned earfcn = 0;
    std::optional<int> rsrp;
};

struct CellInfo {
    bool valid = false;
    unsigned eci = 0, enb = 0, sector = 0;
    int mcc = 0, mnc = 0;
    unsigned tac = 0;
    int pci = 0;
    unsigned earfcn = 0;
    int band = 0;
    QString state;
    std::optional<int> rsrp, rssi, rsrq, sinr;
    std::optional<double> sinrAvg;
    unsigned handovers = 0;
    int neighbours = 0;
    std::vector<CellNeighbour> nb;
    std::int64_t receivedAt = 0, changedAt = 0;
};

struct VibrationSample {
    double x = 0, y = 0, z = 0;
    std::int64_t t = 0;
};

struct TrailPoint {
    double lat = 0, lon = 0;
    float alt = 0;   // rawAlt (m)
};

struct VehicleState {
    // Source / mode
    QString mode = QStringLiteral("LIVE");            // LIVE, REPLAY, FREEZE...
    bool connected = false;
    QString connectionType = QStringLiteral("none");  // none, mavlink-serial, -udp, -tcp, -lte, msp-serial, msp-tcp, dji-serial, -tcp, -udp
    QString linkType;                                 // SERIAL | UDP | TCP | CORV | LTE
    double linkKbps = 0;
    std::int64_t lastLinkStatsTime = 0;

    // Attitude (rad) and rates (rad/s)
    double roll = 0, pitch = 0, yaw = 0;
    double rollRate = 0, pitchRate = 0, yawRate = 0;
    double aoa = 0, ssa = 0, gamma = 0, track = 0;

    // Position
    double lat = kDefaultOrigin.lat, lon = kDefaultOrigin.lon;
    double rawAlt = 0, offsetAlt = 0;
    /// The water a sub dives in, m: the height its depth is measured from (none: no elevation data yet).
    std::optional<double> subSurfaceAlt;

    // Speeds
    double as = 0, gs = 0, vs = 0;
    double vn = 0, ve = 0, vd = 0;
    double ax = 0, ay = 0, az = 0;

    // Sample timing (PoseSmoother): arrival on the wall clock, vehicle clock or absent
    std::int64_t attTime = 0, posTime = 0;
    std::optional<std::uint32_t> attBootMs, posBootMs;

    // Vehicle identity and mode
    bool armed = false;
    std::int64_t armedSinceMs = 0;   // wall clock when armed (0 while disarmed)
    std::int64_t flightMs = 0;       // accumulated armed time before current arming
    bool hasPosition = false;        // at least one valid position sample received
    int linkId = 0;                  // LinkManager session owning this vehicle
    QColor assignedColor;            // color in dropdown & unselected map square/trail
    QString flightMode = QStringLiteral("UNKNOWN");
    std::uint32_t flightModeNum = 0;
    int baseMode = 0;
    std::uint32_t customMode = 0;
    int autopilotType = 0;
    int vehicleType = 0;
    int systemStatus = 0;
    int systemId = 1, componentId = 1;
    std::int64_t heartbeatCount = 0;
    std::int64_t lastHeartbeatTime = 0;
    QString firmwareVersion;   // AUTOPILOT_VERSION: "4.7.0", "4.8.0-dev"
    QString modelName;         // "DJI Air 3S"; empty for an autopilot, which does not know what it flies

    // Pre-arm checks: the last "PreArm: ..." of the vehicle (STATUSTEXT)
    enum class PreArm { Unknown, Passed, Failed };
    PreArm preArmReport = PreArm::Unknown;
    QString preArmText;

    // Battery
    double batteryVoltage = 0, batteryCurrent = 0;
    int batteryRemaining = -1;
    int batteryCells = 0;         // the pack's cells, 0 = not known (StateMapper::batteryCells)
    int batteryCellsSource = 0;   // 0 counted from the voltage, 1 from the vehicle's cells, 2 set in SYS CONFIG

    /// The batteries as BATTERY_STATUS tells them, by id (the BATT menu of the command bar).
    struct BatteryPack {
        int id = 0;
        double voltage = 0;                      // V, 0 not known
        std::optional<double> current;           // A
        std::optional<double> temperature;       // deg C
        int consumedMah = -1, capacityMah = -1;  // -1 not known
        int remaining = -1;                      // %
        int secondsLeft = 0;                     // 0 not known
        int cycles = -1;
        std::vector<double> cells;               // V, only the cells the vehicle measures
        int cellCount = 0;                       // 0 not known; may be known without their voltages
        std::int64_t time = 0;
    };
    std::vector<BatteryPack> batteries;

    /// Where the camera gimbal points, rad: roll and pitch from the horizon (pitch + up), yaw from the
    /// north and from the nose (GIMBAL_DEVICE_ATTITUDE_STATUS, MOUNT_ORIENTATION, MOUNT_STATUS).
    struct Gimbal {
        double roll = 0, pitch = 0, yaw = 0, yawBody = 0;
        bool pitchAtLimit = false, yawAtLimit = false;   // as the gimbal itself says
        std::int64_t time = 0;
    };
    Gimbal gimbal;
    /// How far it goes, rad, the yaw from the nose (GIMBAL_MANAGER_INFORMATION).
    struct GimbalLimits {
        double pitchMin = 0, pitchMax = 0, yawMin = 0, yawMax = 0;
    };
    std::optional<GimbalLimits> gimbalLimits;
    /// Stopped against an end: within a degree of it, or so says the gimbal.
    bool gimbalTiltAtLimit() const { return gimbal.pitchAtLimit || (gimbalLimits && atEnd(gimbal.pitch, gimbalLimits->pitchMin, gimbalLimits->pitchMax)); }
    bool gimbalPanAtLimit() const { return gimbal.yawAtLimit || (gimbalLimits && atEnd(gimbal.yawBody, gimbalLimits->yawMin, gimbalLimits->yawMax)); }
    static bool atEnd(double v, double min, double max)
    {
        // Equal ends: not told. A full turn has no ends
        return max > min && max - min < 2 * kPi - 0.01 && (v <= min + kDeg || v >= max - kDeg);
    }
    static constexpr std::int64_t kGimbalStaleMs = 3000;
    bool hasGimbal(std::int64_t now) const { return gimbal.time && now - gimbal.time < kGimbalStaleMs; }

    /// The camera's angles of view as it reports them, deg (CAMERA_FOV_STATUS): zoom included.
    double cameraHfov = 0, cameraVfov = 0;       // vfov 0: not given
    std::int64_t cameraFovTime = 0;
    int cameraId = 0;                            // which camera those angles are of; with zoomInTimes: 1 wide, 2 tele
    double cameraZoom = 0;                       // times (Ecosystem::zoomInTimes; the level of others is a percentage); 0: not given

    // GPS: the better of the two receivers (GpsReceivers)
    int gpsFix = 0, gpsNumSat = 0;
    double gpsHdop = 99.9, gpsVdop = 99.9;          // 99.9: not reported
    std::int64_t gpsDataTime = 0;
    std::optional<double> gpsSeparation;   // geoid above the ellipsoid as the receiver has it, m
    int gpsReceiver = 0;          // 1 GPS_RAW_INT, 2 GPS2_RAW; 0 none yet

    // Radio
    double linkQuality = 0;
    std::optional<int> rssi, remRssi;
    CellInfo cell;

    // Health
    std::uint32_t sensorsPresent = 0, sensorsEnabled = 0, sensorsHealth = 0;
    std::int64_t sysStatusTime = 0;
    int ekfFlags = 0;
    double ekfVariance = 0, ekfCompassVariance = 0;
    std::int64_t ekfDataTime = 0;
    int gnssJamming = 0, gnssSpoofing = 0;
    std::int64_t gnssIntegrityTime = 0;
    std::int64_t magCalTime = 0;
    /// The navigation filter less the sensors (DJI only, which sends no variances); NaN: not known.
    struct FilterDiff {
        double speed = NAN, horizontal = NAN, height = NAN;   // m/s, m, m
        std::int64_t time = 0;
    } ekfDiff;

    std::optional<double> rangefinderDist;
    bool rangefinderNoContact = false;   // it is there and sees no ground (Ecosystem::rangeOverMaxIsNothing)
    ProximityReadings proximity;         // what rangefinders and proximity sensors have in reach

    // NAV_CONTROLLER_OUTPUT
    double navRoll = 0, navPitch = 0, navBearing = 0, targetBearing = 0, wpDist = 0;
    double altError = 0, aspdError = 0, xtrackError = 0;
    std::int64_t navDataTime = 0;

    // Wind
    double windDir = 0, windSpeed = 0, windSpeedZ = 0;
    std::int64_t windDataTime = 0;
    double appWindDir = 0, appWindSpeed = 0;
    std::int64_t appWindTime = 0;

    // RTK
    int rtkIar = 0;
    double rtkBaseline = 0, rtkAccuracy = 0;

    // Vibration (last 120 samples, oldest first)
    double vibX = 0, vibY = 0, vibZ = 0;
    std::uint32_t vibClip0 = 0, vibClip1 = 0, vibClip2 = 0;
    std::vector<VibrationSample> vibHistory;

    // Home
    std::optional<double> homeLat, homeLon, homeAlt;

    // Channels
    std::array<std::uint16_t, 18> rcChannels{};
    std::array<std::uint16_t, 16> servoOutputs{};

    // RPM sensors (RPM: RPM1, RPM2; none unhealthy), and the ESCs' own (ESC_TELEMETRY_x_TO_y)
    // by ESC number, which is the output it is on (less ESC_TLM_MAV_OFS)
    std::array<std::optional<double>, 2> rpmSensor{};
    std::int64_t rpmTime = 0;
    struct EscReading {
        double rpm = 0;
        int count = -1;            // telemetry packets the autopilot got from it
        std::int64_t time = 0;     // when that last moved
    };
    std::array<EscReading, 16> esc{};

    /// The speed an ESC (1-based) reports, none once it went quiet.
    std::optional<double> escRpm(int number, std::int64_t now) const
    {
        if (number < 1 || number > int(esc.size())) return std::nullopt;
        const EscReading &e = esc[std::size_t(number - 1)];
        return e.time && now - e.time < 3000 ? std::optional<double>(e.rpm) : std::nullopt;
    }
    /// What an RPM sensor (1 or 2) reports.
    std::optional<double> sensorRpm(int number, std::int64_t now) const
    {
        return (number == 1 || number == 2) && rpmTime && now - rpmTime < 3000 ? rpmSensor[std::size_t(number - 1)] : std::nullopt;
    }

    // Mission
    int missionCount = 0;
    int missionCurrentSeq = 0;

    // Status text (last)
    QString statusText;
    int statusSeverity = 0;
    std::int64_t statusTextTime = 0;

    // Last COMMAND_ACK
    int lastAckCommand = -1, lastAckResult = -1;

    // The vehicle's terrain database (TERRAIN_REPORT)
    int terrainPending = 0, terrainLoaded = 0;

    // ADS-B
    bool adsbEnabled = true;
    std::vector<TrafficEntry> traffic;

    // Scene origin: world metres count from here; epoch changes on every move
    LatLon sceneOrigin = kDefaultOrigin;
    int sceneOriginEpoch = 0;

    // Relative navigation (no absolute position)
    bool relativeMode = false;
    QString relativeSource;   // "local", "dead-reckoning", empty outside the mode
    QString relativeVelSource;  // what dead reckoning integrates: air, ground, ekf (empty before any)

    /// The pre-arm checks as the vehicle sees them: the SYS_STATUS bit where it has
    /// one (ArduPilot), else its last PreArm message, else the health of its sensors.
    PreArm preArm() const
    {
        constexpr std::uint32_t kPreArmBit = 0x10000000;   // MAV_SYS_STATUS_PREARM_CHECK
        if (armed) return PreArm::Passed;
        if (sysStatusTime && (sensorsPresent & sensorsEnabled & kPreArmBit))
            return sensorsHealth & kPreArmBit ? PreArm::Passed : PreArm::Failed;
        if (preArmReport != PreArm::Unknown) return preArmReport;
        if (!sysStatusTime) return PreArm::Unknown;
        return (sensorsPresent & sensorsEnabled & ~sensorsHealth) ? PreArm::Failed : PreArm::Passed;
    }
    /// Total G (signed by the normal axis, NED az = -9.81 at rest -> +1 G).
    double gLoad() const
    {
        const double mag = std::hypot(ax, ay, az) / 9.81;
        return az > 0 ? -mag : mag;
    }
    /// LOG REPLAY: the whole recorded flight of this vehicle, drawn in place of the trail; null otherwise.
    std::shared_ptr<const std::vector<TrailPoint>> recordedTrail;

    /// Demo flight: LIVE without a link.
    bool isDemo() const { return mode == QLatin1String("LIVE") && !connected; }
};

struct FleetVehicle {
    int systemId = 1;
    int componentId = 1;
    int linkId = 0;
    QColor color;
    bool selected = false;
    bool connected = false;
    bool heartbeatAlive = false;
    bool hasPosition = false;
    bool armed = false;
    int vehicleType = 0;
    int autopilotType = 0;
    QString flightMode = QStringLiteral("UNKNOWN");
    QString connectionType = QStringLiteral("none");
    double lat = kDefaultOrigin.lat, lon = kDefaultOrigin.lon;
    double rawAlt = 0, offsetAlt = 0;
    double roll = 0, pitch = 0, yaw = 0;
    double gs = 0, vs = 0;
    std::int64_t lastHeartbeatTime = 0;
    std::int64_t posTime = 0;
    int trailVersion = 0;
    std::shared_ptr<const std::vector<TrailPoint>> trail;
};

using FleetSnapshot = std::vector<FleetVehicle>;

/// Most urgent ADS-B traffic conflict: proximity (<= 2.5 km & |ΔH| <= 300 m) or
/// predicted CPA within 60 s (miss <= 1 km, closing > 5 m/s, |ΔH| <= 450 m).
/// `closingSpeed` is positive when approaching and negative when receding.
inline TrafficCollisionAlert computeTrafficCollision(const VehicleState &s)
{
    TrafficCollisionAlert best;
    if (!s.adsbEnabled || s.relativeMode || s.traffic.empty()) return best;

    const double ownAlt = s.rawAlt + s.offsetAlt;
    const double vxOwn = s.gs * std::sin(s.track);
    const double vyOwn = s.gs * std::cos(s.track);
    double bestScore = 1e18;

    for (const TrafficEntry &t : s.traffic) {
        if (t.onGround) continue;
        if (std::abs(t.lat) < 1e-6 && std::abs(t.lon) < 1e-6) continue;
        const GroundMeters g = latLonToMeters(t.lat, t.lon, {s.lat, s.lon});
        const double de = g.x;
        const double dn = -g.z;
        const double horiz = std::hypot(de, dn);
        if (horiz < 1.0) continue;

        const double deltaH = t.alt - ownAlt;
        const double vxT = t.velocity * std::sin(t.heading * kDeg);
        const double vyT = t.velocity * std::cos(t.heading * kDeg);
        const double rvx = vxT - vxOwn;
        const double rvy = vyT - vyOwn;
        // Positive when closing (approaching), negative when opening (receding)
        const double closing = -(rvx * de + rvy * dn) / horiz;

        const double rvSq = rvx * rvx + rvy * rvy;
        const double tCpa = rvSq > 1e-4 ? -(de * rvx + dn * rvy) / rvSq : -1.0;
        const double dCpa = tCpa > 0.0 ? std::hypot(de + rvx * tCpa, dn + rvy * tCpa) : horiz;

        const bool closeNow = horiz <= 2500.0 && std::abs(deltaH) <= 300.0;
        const bool cpaThreat = closing > 5.0 && tCpa > 0.0 && tCpa <= 60.0 && dCpa <= 1000.0 && std::abs(deltaH) <= 450.0;
        if (!closeNow && !cpaThreat) continue;

        const double score = cpaThreat ? tCpa : (100.0 + std::hypot(horiz, deltaH) / 100.0);
        if (score < bestScore) {
            bestScore = score;
            best.active = true;
            best.callsign = t.callsign.isEmpty() ? t.icao24 : t.callsign;
            best.alt = t.alt;
            best.deltaH = deltaH;
            best.closingSpeed = closing;
            best.dist = horiz;
            best.bearing = std::atan2(de, dn) * kRad;
        }
    }
    return best;
}

} // namespace corv
