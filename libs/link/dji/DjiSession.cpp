#include "link/dji/DjiSession.h"

#include "core/Clock.h"
#include "core/DebugLog.h"

#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr uint8_t kComp = MAV_COMP_ID_AUTOPILOT1;
constexpr double kDeg2Rad = M_PI / 180, kRad2Deg = 180 / M_PI;

// OSD state word (payload byte 32): the bits the public sources agree on
constexpr quint32 kInAir = 0x04, kMotorsOn = 0x08;
constexpr quint32 kBatteryGoHome = 0x200, kBatteryLand = 0x400;
constexpr quint32 kGpsUsed = 0x8000, kCompassError = 0x10000;
constexpr quint32 kMotorBlocked = 0x08000000, kNotEnoughForce = 0x10000000;

constexpr int kGimbalWithPan = 49;        // the gimbal frame that has the angle of the pan joint
constexpr int kClassicOsd = 55;          // the longest OSD of the drones up to 2019
constexpr int kObstacleSectors = 72;       // of 5 degrees, the first one centred on the nose
constexpr int kNoObstacleMm = 60000;       // 24:08, nothing seen in that direction
constexpr int kGroundReachMm = 8000;       // the infrared sensor under the aircraft (data sheet); read up to 7.5 m
constexpr qint32 kLateTicks = 2 * 3840000;   // two seconds of the flight log's clock
constexpr int kWideTenths = 240, kTeleTenths = 720;   // 02:87: the 24 mm camera, and the 70 mm one, which DJI counts as 3x
constexpr int kMotorRecord = 0x276A, kMotorBlock = 43;   // flight log: the four motors, bytes of each
constexpr int kGroundRecord = 0x0010;       // flight log: that sensor, in the place of the old ultrasonic one
constexpr int kImu0Record = 0x0800, kImu1Record = 0x0801, kImu1ExRecord = 0x0811, kGnssRecord = 0x0830, kReceiverRecord = 0x083C,
              kSignalRecord = 0x0840, kFilterRecord = 0x08A3, kCpuRecord = 0xCE30;
constexpr double kTicksPerSecond = 3840000;
constexpr double kMagPerMilliGauss = 3.3;   // told from the strength of the Earth's field where it flew
constexpr double kEarthRadius = 6371000;
constexpr qint64 kGnssStaleMs = 5000, kCpuStaleMs = 20000, kBaroStaleMs = 2000;
constexpr qint64 kGroundStaleMs = 1500;
constexpr qint64 kCellsStaleMs = 10000;
constexpr qint64 kBatteryStaleMs = 5000;
constexpr qint64 kChargeStaleMs = 10000;
constexpr qint64 kRadioStaleMs = 5000;

template <typename T>
T rd(const QByteArray &p, qsizetype off)
{
    return qFromLittleEndian<T>(p.constData() + off);
}

double rdF64(const QByteArray &p, qsizetype off)
{
    const quint64 raw = rd<quint64>(p, off);
    double v;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}

float rdF32(const QByteArray &p, qsizetype off)
{
    const quint32 raw = rd<quint32>(p, off);
    float v;
    std::memcpy(&v, &raw, sizeof v);
    return v;
}

uint8_t u8(const QByteArray &p, qsizetype off) { return uint8_t(p[off]); }

int16_t i16(double v) { return int16_t(std::clamp(std::lround(v), -32768L, 32767L)); }

/// Longitude and latitude, radians, from byte 0. False when they are no coordinates at all;
/// zeros are fine and mean no position yet.
bool coordinates(const QByteArray &p, qint32 *lat, qint32 *lon, bool *valid)
{
    const double lo = rdF64(p, 0) * kRad2Deg, la = rdF64(p, 8) * kRad2Deg;
    if (!std::isfinite(la) || !std::isfinite(lo) || std::abs(la) > 90 || std::abs(lo) > 180) return false;
    *valid = std::abs(la) > 1e-4 || std::abs(lo) > 1e-4;
    *lat = *valid ? qint32(std::llround(la * 1e7)) : 0;
    *lon = *valid ? qint32(std::llround(lo * 1e7)) : 0;
    return true;
}

/// The types of the flight log read here.
bool wanted(int type)
{
    switch (type) {
    case kGroundRecord: case kMotorRecord: case kImu0Record: case kImu1Record: case kImu1ExRecord: case kGnssRecord: case kReceiverRecord:
    case kSignalRecord: case kFilterRecord: case kCpuRecord: return true;
    default: return false;
    }
}

struct Action {
    const char *text;
    bool automatic;   // the aircraft decided it, not the pilot
};

/// Why it takes off, lands or returns by itself (OSD byte 37).
const Action *flightAction(int code)
{
    static const QHash<int, Action> actions = {
        {1, {"Low battery: returning home", true}}, {2, {"Low battery: landing", true}},
        {3, {"Battery just enough to get back: returning", true}}, {4, {"Battery just enough to land: landing", true}},
        {5, {"Low voltage: landing", true}}, {6, {"Low voltage: returning home", true}},
        {7, {"Critically low voltage: landing", true}}, {8, {"Return to home from the controller", false}},
        {9, {"Assisted take-off", false}}, {10, {"Automatic take-off from the controller", false}},
        {11, {"Automatic landing from the controller", false}}, {12, {"Return to home from the app", false}},
        {13, {"Automatic landing from the app", false}}, {14, {"Automatic take-off from the app", false}},
        {15, {"Controller signal lost: returning home", true}}, {19, {"Ground close below: landing", true}},
        {20, {"Airport zone: landing", true}}, {21, {"Close to home: landing instead of returning", true}},
        {22, {"Too far to return home: landing", true}}, {23, {"Waypoint mission from the app", false}},
        {25, {"Return to home: avoiding an obstacle", true}}, {26, {"Return to home finished", false}},
        {27, {"Height limit: landing", true}}, {28, {"Battery: forced landing", true}},
        {29, {"Flight controller protection: returning home", true}}, {30, {"Motor blocked: landing", true}},
        {31, {"Forced landing from the app", false}}, {33, {"Obstacle on the way home: landing", true}},
        {34, {"IMU error: returning home", true}}};
    const auto it = actions.constFind(code);
    return it != actions.constEnd() ? &*it : nullptr;
}

/// Why the motors do not start (OSD byte 38, bits 0-6).
const char *startFailure(int code)
{
    static const QHash<int, const char *> reasons = {
        {1, "compass error"}, {3, "device locked"}, {4, "outside the distance limit"}, {5, "IMU needs calibration"},
        {7, "IMU not at temperature"}, {8, "compass calibration running"}, {9, "attitude error"}, {10, "no GPS in beginner mode"},
        {11, "battery cell error"}, {12, "battery not answering"}, {13, "battery voltage very low"}, {14, "battery too low"},
        {15, "battery voltage low"}, {16, "battery too cold"}, {17, "battery too low to fly"}, {18, "battery not ready"},
        {21, "attitude limit"}, {22, "aircraft not activated"}, {23, "no-fly zone"}, {25, "ESC error"}, {26, "IMU starting"},
        {27, "firmware update running"}, {29, "IMU calibration running"}, {30, "tilted too much"}, {31, "gyroscope stuck"},
        {32, "accelerometer stuck"}, {33, "compass stuck"}, {34, "barometer stuck"}, {36, "compass interference"},
        {37, "gyroscope bias too large"}, {38, "accelerometer bias too large"}, {45, "GPS disconnected"},
        {61, "IMU not connected"}, {64, "controller not calibrated"}};
    return reasons.value(code, nullptr);
}
} // namespace

DjiSession::DjiSession(MessageFn message, uint8_t systemId, ClockFn clock)
    : m_message(std::move(message)), m_sys(systemId), m_clock(clock ? std::move(clock) : ClockFn([] { return qint64(wallMs()); })),
      m_parser([this](const DumlFrame &f) { onFrame(f); })
{
}

bool DjiSession::due(qint64 &last, qint64 everyMs) const
{
    const qint64 now = m_clock();
    if (last && now - last < everyMs) return false;
    last = now;
    return true;
}

void DjiSession::onFrame(const DumlFrame &f)
{
    Heard &h = m_heard[quint16(f.set << 8 | f.id)];
    ++h.count;
    h.length = f.payload.size();
    if (f.isEncrypted()) return;

    // By command, not by sender: on the RC Pro 2 the aircraft's frames come relayed, with the
    // app's address (02) in place of the flight controller's (03). A reply carries a status byte
    // first; the flight controller's state comes as a push only.
    switch (f.set << 8 | f.id) {
    case 0x0343: if (!f.isReply()) osd(f.payload); break;
    case 0x0344: if (!f.isReply()) home(f.payload); break;
    case 0x0351: if (!f.isReply()) batteryFlight(f.payload); break;
    case 0x0405: if (!f.isReply()) gimbal(f.payload); break;
    case 0x0D02: batteryDynamic(f.payload, f.isReply()); break;
    case 0x0D03: batteryCells(f.payload, f.isReply()); break;
    case 0x0D01: batterySheet(f.payload, f.isReply()); break;
    case 0x0280: if (!f.isReply()) cameraStatus(f.payload); break;
    case 0x0281: if (!f.isReply()) camera(f.payload); break;
    case 0x0284: if (!f.isReply()) cameraFileSaved(f.payload); break;
    case 0x0287: if (!f.isReply()) lens(f.payload); break;
    case 0x028A: if (!f.isReply()) sensorArea(f.payload); break;
    case 0x06AE: if (!f.isReply()) rcChannels(f.payload); break;
    case 0x0908: if (!f.isReply()) radioQuality(f.payload); break;
    case 0x0975: if (!f.isReply() && f.payload.size() >= 1) radioBars(u8(f.payload, 0)); break;
    case 0x5104: if (!f.isReply() && f.payload.size() >= 11) radioBars(u8(f.payload, 3)); break;
    case 0x1108: if (!f.isReply()) adsb(f.payload); break;
    case 0x038F:
    case 0x03D7: if (!f.isReply()) flightLog(f.payload); break;
    case 0x2408: if (!f.isReply()) obstacles(f.payload); break;
    case 0x0010: if (!f.isReply()) temperatures(f.payload); break;
    default: break;
    }
}

void DjiSession::reject(const char *what, const QByteArray &p)
{
    if (p.isEmpty()) return;   // a request: nothing to read
    ++m_rejected;
    // The length only: the bytes hold the position
    if (DebugLog::throttle(u"dji-reject-"_s + QLatin1String(what), 10000) >= 0)
        LOG_W("dji") << what << "frame of" << p.size() << "bytes not understood";
}

QString DjiSession::trouble(const QString &link, qint64 bytes, quint64) const
{
    if (m_osdOk) return {};
    // The bridge is there, but what is behind it?
    if (!m_parser.framesOk()) return u"%1: %2 bytes but no DJI frame"_s.arg(link).arg(bytes);
    if (m_rejected) return u"DJI telemetry in a layout this version does not know (see the debug log)"_s;
    return u"DJI controller connected, no aircraft data: start DJI Fly and switch the aircraft on"_s;
}

QString DjiSession::diagnostics() const
{
    return u"DUML %1 ok / %2 bad, OSD %3, not understood %4 | %5"_s
        .arg(m_parser.framesOk()).arg(m_parser.framesBad()).arg(m_osdOk).arg(m_rejected).arg(summary());
}

QString DjiSession::summary(int most) const
{
    QList<quint16> keys = m_heard.keys();
    std::sort(keys.begin(), keys.end(), [this](quint16 a, quint16 b) {
        const quint64 x = m_heard.value(a).count, y = m_heard.value(b).count;
        return x != y ? x > y : a < b;
    });
    QStringList out;
    for (const quint16 k : keys.first(std::min<qsizetype>(most, keys.size()))) {
        const Heard h = m_heard.value(k);
        out << u"%1:%2 x%3 %4B"_s.arg(k >> 8, 2, 16, '0'_L1).arg(k & 0xff, 2, 16, '0'_L1).arg(h.count).arg(h.length);
    }
    if (keys.size() > most) out << u"+%1 more"_s.arg(keys.size() - most);
    return out.join(u", "_s);
}

// ── Flight controller ────────────────────────────────────────────────────────

void DjiSession::osd(const QByteArray &p)
{
    if (p.size() < 40) return reject("OSD", p);
    qint32 lat = 0, lon = 0;
    bool valid = false;
    const bool place = coordinates(p, &lat, &lon, &valid);
    const double vn = rd<qint16>(p, 18) / 10.0, ve = rd<qint16>(p, 20) / 10.0, vd = rd<qint16>(p, 22) / 10.0;
    const double pitch = rd<qint16>(p, 24) / 10.0, roll = rd<qint16>(p, 26) / 10.0, yaw = rd<qint16>(p, 28) / 10.0;
    if (!place || std::abs(pitch) > 180 || std::abs(roll) > 180 || std::abs(yaw) > 360 || std::hypot(vn, ve, vd) > 100)
        return reject("OSD", p);

    const quint32 before = m_state;
    const int modeBefore = m_mode;
    const bool rcBefore = m_rcLost, first = !m_hasOsd;
    ++m_osdOk;
    m_hasOsd = true;
    m_osdAt = m_clock();
    m_yaw = yaw;
    m_lat = lat;
    m_lon = lon;
    m_hasPosition = valid;
    m_height = rd<qint16>(p, 16) / 10.0;
    m_mode = u8(p, 30) & 0x7f;
    m_rcLost = (u8(p, 30) & 0x80) != 0;
    m_state = rd<quint32>(p, 32);
    m_inAir = (m_state & kInAir) != 0;
    m_armed = m_inAir || (m_state & kMotorsOn);
    m_gpsUsed = (m_state & kGpsUsed) != 0;

    // The satellites: byte 36 on the classic frame; on the O4 drones the 73-byte frame has them at
    // 69, while others put there DJI Fly's signal level (0 to 5, 6 seen), which is no count
    if (p.size() <= kClassicOsd) m_sats = u8(p, 36);
    else if (p.size() == 73) m_sats = u8(p, 69);
    else m_sats = u8(p, 36) > 6 ? u8(p, 36) : 255;
    if (m_sats > 60) m_sats = 255;

    // At once when something in it changed, else once a second
    const bool changed = first || m_mode != modeBefore || m_rcLost != rcBefore || ((before ^ m_state) & (kInAir | kMotorsOn));
    if (changed) m_heartbeatAt = 0;
    const bool beat = due(m_heartbeatAt, 1000);
    if (beat) emitHeartbeat();
    events(u8(p, 37), u8(p, 38) & 0x7f, p.size() > 48 ? u8(p, 48) : 0);
    if (beat) emitSysStatus();   // after the events: it tells the checks they just read
    if (due(m_versionAt, 10000)) emitVersion();

    mavlink_message_t m;
    mavlink_msg_attitude_pack_status(m_sys, kComp, &m_tx, &m, 0, float(roll * kDeg2Rad), float(pitch * kDeg2Rad),
                                     float(std::remainder(yaw, 360) * kDeg2Rad), 0, 0, 0);
    emitMsg(m);
    const double heading = std::fmod(yaw + 720, 360);
    const double alt = m_homeAlt + m_height;   // the height alone until the home point comes
    mavlink_msg_global_position_int_pack_status(m_sys, kComp, &m_tx, &m, 0, m_lat, m_lon, qint32(std::lround(alt * 1000)),
                                                qint32(std::lround(m_height * 1000)), i16(vn * 100), i16(ve * 100), i16(vd * 100),
                                                uint16_t(std::lround(heading * 100) % 36000));
    emitMsg(m);
    if (due(m_hudAt, 200)) {
        // No airspeed sensor: the ground speed, as MspSession does
        const float gs = float(std::hypot(vn, ve));
        mavlink_msg_vfr_hud_pack_status(m_sys, kComp, &m_tx, &m, gs, gs, i16(heading), 0, float(alt), float(-vd));
        emitMsg(m);
    }
    if (due(m_gpsAt, 500)) emitGps(vn, ve);
    // Neither the sensor nor the map any more (landed): the last distance must not stay on the screen
    if (m_groundSentAt && m_clock() - m_groundSentAt > kGroundStaleMs) {
        emitDistance(false, kNoObstacleMm);
        m_groundSentAt = 0;
    }
    // The aircraft's own wind estimate: tenths of m/s, and the eighth it comes from (1 north, 3 east).
    // 255 not available, zeros calm
    if (p.size() >= 65 && u8(p, 63) != 255 && (u8(p, 64) & 0x0f) >= 1 && (u8(p, 64) & 0x0f) <= 8 && due(m_windAt, 1000)) {
        mavlink_msg_wind_pack_status(m_sys, kComp, &m_tx, &m, float(((u8(p, 64) & 0x0f) - 1) * 45), u8(p, 63) / 10.f, 0);
        emitMsg(m);
    }
}

void DjiSession::events(int action, int startFail, int droneType)
{
    if (droneType != m_droneType || m_osdOk == 1) {
        m_droneType = droneType;
        m_aircraft = dji::findAircraft(droneType);
        m_versionAt = 0;
    }
    if (m_osdOk == 1) {
        const QString name = dji::aircraftName(droneType);
        LOG_I("dji") << name << "OSD frames arriving";
        say(MAV_SEVERITY_INFO, name + u": telemetry only"_s);
    }
    if (action != m_action) {
        m_action = action;
        if (const Action *a = flightAction(action))
            say(a->automatic ? MAV_SEVERITY_CRITICAL : MAV_SEVERITY_INFO, QString::fromLatin1(a->text));
        else if (action) LOG_I("dji") << "flight action" << action;
    }
    const int refused = m_armed ? 0 : startFail;
    if (refused != m_startFail) {
        m_startFail = refused;
        if (const char *why = startFailure(refused)) say(MAV_SEVERITY_WARNING, u"PreArm: "_s + QLatin1String(why));
        else if (refused) LOG_I("dji") << "motor start failure code" << refused;
    }
    const struct {
        bool on;
        const char *begins, *ends;
        uint8_t severity;
    } warnings[] = {
        {m_rcLost, "Controller signal lost", "Controller signal back", MAV_SEVERITY_CRITICAL},
        {(m_state & kBatteryGoHome) && !(m_state & kBatteryLand), "Battery: time to return home", nullptr, MAV_SEVERITY_WARNING},
        {(m_state & kBatteryLand) != 0, "Battery: land now", nullptr, MAV_SEVERITY_CRITICAL},
        {(m_state & kCompassError) != 0, "Compass error", "Compass OK", MAV_SEVERITY_WARNING},
        {(m_state & kMotorBlocked) != 0, "Motor blocked", nullptr, MAV_SEVERITY_CRITICAL},
        {(m_state & kNotEnoughForce) != 0, "Not enough thrust", nullptr, MAV_SEVERITY_CRITICAL},
    };
    for (std::size_t i = 0; i < std::size(warnings); ++i) {
        const quint32 bit = 1u << i;
        if (warnings[i].on == ((m_warned & bit) != 0)) continue;
        m_warned ^= bit;
        if (warnings[i].on) say(warnings[i].severity, QString::fromLatin1(warnings[i].begins));
        else if (warnings[i].ends) say(MAV_SEVERITY_INFO, QString::fromLatin1(warnings[i].ends));
    }
}

void DjiSession::home(const QByteArray &p)
{
    if (p.size() < 24) return reject("home point", p);
    if (!(rd<quint16>(p, 20) & 1)) return;   // not recorded yet
    qint32 lat = 0, lon = 0;
    bool valid = false;
    const double alt = rdF32(p, 16) / 10.0;
    if (!coordinates(p, &lat, &lon, &valid) || !valid || !std::isfinite(alt) || std::abs(alt) > 9000) return reject("home point", p);

    const bool moved = !m_homeSet || lat != m_homeLat || lon != m_homeLon;
    if (moved) {
        // The height it climbs to before coming back
        const int rth = rd<quint16>(p, 22);
        say(MAV_SEVERITY_INFO, rth >= 10 && rth <= 1500 ? u"Home point recorded, return at %1 m"_s.arg(rth) : u"Home point recorded"_s);
    }
    if (moved || std::abs(alt - m_homeAlt) > 0.05) m_homeAt = 0;
    m_homeSet = true;
    m_homeLat = lat;
    m_homeLon = lon;
    m_homeAlt = alt;
    if (!due(m_homeAt, 5000)) return;
    const float q[4] = {1, 0, 0, 0};
    mavlink_message_t m;
    mavlink_msg_home_position_pack_status(m_sys, kComp, &m_tx, &m, lat, lon, qint32(std::lround(alt * 1000)), 0, 0, 0, q, 0, 0, 0, 0);
    emitMsg(m);
}

void DjiSession::gimbal(const QByteArray &p)
{
    if (p.size() < 6) return reject("gimbal", p);
    const double pitch = rd<qint16>(p, 0) / 10.0, roll = rd<qint16>(p, 2) / 10.0;
    double yaw = rd<qint16>(p, 4) / 10.0;
    if (std::abs(pitch) > 180 || std::abs(roll) > 180 || std::abs(yaw) > 360) return reject("gimbal", p);
    // That yaw is of the gimbal's own gyroscopes and stands off the aircraft's by 2 to 9 degrees, others
    // at every flight and with the heading, with the camera straight ahead all along. Where it looks is
    // the aircraft's heading, which is within a degree of the course over the ground flown both ways
    // (the gimbal's is 5 off), and the angle of the joint
    if (p.size() == kGimbalWithPan && m_hasOsd && m_clock() - m_osdAt < 1000) {
        const double pan = rd<qint16>(p, 8) / 10.0;
        if (std::abs(pan) < 60) yaw = std::remainder(m_yaw + pan, 360);
    }
    if (!due(m_gimbalAt, 100)) return;
    // Levelled against the horizon, and its yaw from the north. Byte 10: which axes are at their end
    const int at = p.size() > 10 ? u8(p, 10) : 0;
    const quint32 ends = (at & 1 ? GIMBAL_DEVICE_ERROR_FLAGS_AT_PITCH_LIMIT : 0) | (at & 2 ? GIMBAL_DEVICE_ERROR_FLAGS_AT_ROLL_LIMIT : 0) |
                         (at & 4 ? GIMBAL_DEVICE_ERROR_FLAGS_AT_YAW_LIMIT : 0);
    const double cr = std::cos(roll / 2 * kDeg2Rad), sr = std::sin(roll / 2 * kDeg2Rad);
    const double cp = std::cos(pitch / 2 * kDeg2Rad), sp = std::sin(pitch / 2 * kDeg2Rad);
    const double cy = std::cos(yaw / 2 * kDeg2Rad), sy = std::sin(yaw / 2 * kDeg2Rad);
    const float q[4] = {float(cr * cp * cy + sr * sp * sy), float(sr * cp * cy - cr * sp * sy), float(cr * sp * cy + sr * cp * sy),
                        float(cr * cp * sy - sr * sp * cy)};
    mavlink_message_t m;
    mavlink_msg_gimbal_device_attitude_status_pack_status(
        m_sys, kComp, &m_tx, &m, 0, 0, 0,
        GIMBAL_DEVICE_FLAGS_ROLL_LOCK | GIMBAL_DEVICE_FLAGS_PITCH_LOCK | GIMBAL_DEVICE_FLAGS_YAW_LOCK | GIMBAL_DEVICE_FLAGS_YAW_IN_EARTH_FRAME, q,
        NAN, NAN, NAN, ends, NAN, NAN, 1);
    emitMsg(m);
    if (m_aircraft && m_aircraft->gimbal && due(m_limitsAt, 5000)) {
        // What the pilot can ask of the tilt, and the mechanical range of the pan, which only follows the aircraft
        const dji::GimbalTravel &g = *m_aircraft->gimbal;
        const auto rad = [](double deg) { return float(deg * kDeg2Rad); };
        mavlink_msg_gimbal_manager_information_pack_status(m_sys, kComp, &m_tx, &m, 0, 0, 1, rad(g.rollMin), rad(g.rollMax), rad(g.tiltMin),
                                                           rad(g.tiltMax), rad(g.panMin), rad(g.panMax));
        emitMsg(m);
    }
}

void DjiSession::lens(const QByteArray &p)
{
    // The 35 mm equivalent of the camera in use, tenths of mm: widest, longest, now; the physical
    // lens's widest again at 47 (which lags by ~0.6 s while switching cameras)
    if (p.size() < 49) return reject("camera lens", p);
    const int from = rd<quint16>(p, 23), to = rd<quint16>(p, 25), now = rd<quint16>(p, 27);
    const int phys = rd<quint16>(p, 47);
    if (from < 100 || to > 20000 || now < from || now > to || phys < 100 || phys > 20000) return reject("camera lens", p);
    if (phys != from) return;   // camera switch in progress; wait for the physical sensor to settle
    if (now != m_lensAt35) m_fovAt = 0;
    m_lensAt35 = now;
    if (!due(m_fovAt, 1000)) return;
    const bool tele = from >= kTeleTenths;
    const bool rounded = tele && m_aircraft && m_aircraft->teleMm > 0;   // it counts with a rounder figure than its lens
    const double mm = now / 10.0 * (rounded ? m_aircraft->teleMm / m_aircraft->teleCountedMm : 1);
    emitFov(dji::wideHfovDeg(mm / dji::kWideMm), tele ? 2 : 1);
    mavlink_message_t m;
    mavlink_msg_camera_settings_pack_status(m_sys, kComp, &m_tx, &m, 0, uint8_t(m_cameraMode), now / float(kWideTenths), NAN, tele ? 2 : 1);
    emitMsg(m);
}

void DjiSession::sensorArea(const QByteArray &p)
{
    // Width and height of what the picture takes of the sensor, um: 4:3 for photos, and cut to
    // 16:9 for video (and slightly cropped on the tele camera). Bytes 8 and 12: mode (0 photo,
    // 1 video) and real focal length in um, which gives the exact horizontal and vertical FOV
    if (p.size() < 8) return reject("camera sensor", p);
    const quint32 w = rd<quint32>(p, 0), h = rd<quint32>(p, 4);
    if (w < 100 || w > 100000 || h < w / 4 || h > w * 2) return reject("camera sensor", p);
    const double ratio = double(h) / w;
    if (std::abs(ratio - m_pictureRatio) > 0.01) m_fovAt = 0;   // sent at once, with the next 02:87
    m_pictureRatio = ratio;
    if (p.size() >= 16) {
        const quint32 mode = rd<quint32>(p, 8), foc = rd<quint32>(p, 12);
        if (mode <= 1) m_cameraMode = int(mode);
        if (foc >= 1000 && foc <= 200000) {
            const double hfov = 2 * std::atan(w / (2.0 * foc)) * kRad2Deg;
            const double vfov = 2 * std::atan(h / (2.0 * foc)) * kRad2Deg;
            if (std::abs(hfov - m_sensorHfov) > 0.05 || std::abs(vfov - m_sensorVfov) > 0.05) m_fovAt = 0;
            m_sensorHfov = hfov;
            m_sensorVfov = vfov;
            m_sensorFocalUm = foc;
        }
    }
    m_pictureAt = m_clock();
}

void DjiSession::cameraStatus(const QByteArray &p)
{
    // 02:80 (10 Hz, 60 B): camera state, photo/video mode, storage (MiB), recording duration
    if (p.size() < 31) return;
    const uint8_t flags = u8(p, 0);
    const int photoBusy = (flags & 0x08) ? 1 : 0;
    const int recState = (flags >> 6) & 0x03;   // 0 idle, 1 starting, 2 recording, 3 stopping
    const int videoRec = (recState == 1 || recState == 2) ? 1 : 0;
    const int mode = u8(p, 4);
    if (mode <= 1 && mode != m_cameraMode) {
        m_cameraMode = mode;
        m_fovAt = 0;
    }
    const quint32 sdTotal = rd<quint32>(p, 5), sdFree = rd<quint32>(p, 9);
    const int recSec = rd<quint16>(p, 29);
    const bool changed = photoBusy != m_photoBusy || videoRec != m_videoRec || recSec != m_recSec;
    if (changed) m_captureAt = 0;
    m_photoBusy = photoBusy;
    m_videoRec = videoRec;
    m_recSec = recSec;
    if (due(m_captureAt, 1000)) {
        mavlink_message_t m;
        mavlink_msg_camera_capture_status_pack_status(m_sys, kComp, &m_tx, &m, 0, uint8_t(photoBusy), uint8_t(videoRec), 0.f,
                                                      uint32_t(recSec) * 1000u, float(sdFree), 0, 1);
        emitMsg(m);
    }
    if (sdTotal > 0 && sdFree <= sdTotal) {
        if (std::abs(qint64(sdFree) - qint64(m_sdFreeMiB)) >= 50) m_storageAt = 0;
        m_sdFreeMiB = sdFree;
        if (due(m_storageAt, 5000)) {
            const char name[32] = "DJI";   // the card or the memory of the aircraft (42 GB on an Air 3S): it does not say which
            mavlink_message_t m;
            mavlink_msg_storage_information_pack_status(m_sys, kComp, &m_tx, &m, 0, 1, 1, STORAGE_STATUS_READY, float(sdTotal),
                                                        float(sdTotal - sdFree), float(sdFree), NAN, NAN, STORAGE_TYPE_UNKNOWN, name, 0);
            emitMsg(m);
        }
    }
}

void DjiSession::cameraFileSaved(const QByteArray &p)
{
    // 02:84 (58 B): media file just written. Byte 0: 0 JPG, 1 DNG, 3 MP4, 20 thumbnail; byte 19: u16 file number
    if (p.size() < 21 || u8(p, 0) > 1) return;
    const int fileNum = rd<quint16>(p, 19);
    if (fileNum == m_lastPhoto) return;   // once for a picture saved as JPG and DNG, under one number
    m_lastPhoto = fileNum;
    const float q[4] = {1, 0, 0, 0};
    const char url[205] = {};
    mavlink_message_t m;
    mavlink_msg_camera_image_captured_pack_status(m_sys, kComp, &m_tx, &m, 0, quint64(m_clock()) * 1000, 1, m_lat, m_lon,
                                                  qint32(std::lround((m_homeAlt + m_height) * 1000)), qint32(std::lround(m_height * 1000)), q,
                                                  fileNum, 1, url);
    emitMsg(m);
}

void DjiSession::camera(const QByteArray &p)
{
    // 104-byte layout (Air 3S and generation): aperture @0/@38, EV @6, shutter @40+@42, ISO @43;
    // zoom comes from 02:87 / 02:8A, so nothing to log as unknown here
    if (p.size() == 104) return;
    // Only the published 91-byte layout for older cameras: other lengths go to the log once
    if (p.size() > 91) {
        const quint32 hint = rd<quint32>(p, 87);
        if (hint != m_zoomHint && DebugLog::throttle(u"dji-zoom-hint"_s, 500) >= 0) {
            m_zoomHint = hint;
            LOG_I("dji") << "camera settings of" << p.size() << "bytes; where the zoom was in older ones:" << (hint & 0xffff) << (hint >> 16);
        }
        return;
    }
    if (p.size() != 91 || m_lensAt35) return;
    const int optical = rd<quint16>(p, 87), digital = rd<quint16>(p, 89);   // hundredths, 0 for none
    const auto fits = [](int v) { return v == 0 || (v >= 100 && v <= 3000); };
    if (!fits(optical) || !fits(digital) || (!optical && !digital)) return;
    const double zoom = (optical ? optical / 100.0 : 1) * (digital ? digital / 100.0 : 1);
    if (zoom != m_zoom) m_fovAt = 0;
    m_zoom = zoom;
    if (!due(m_fovAt, 1000)) return;
    emitFov(dji::wideHfovDeg(zoom), 1);
}

void DjiSession::emitFov(double h, int camera)
{
    double hfov = h, vfov = 0;
    const bool fresh = m_pictureAt && m_clock() - m_pictureAt < 10000;
    // Prefer exact optical FOV from 02:8A when it agrees with the active lens (guards against 1-frame switch lag)
    if (fresh && m_sensorFocalUm > 0 && std::abs(m_sensorHfov - h) < 10.0) {
        hfov = m_sensorHfov;
        vfov = m_sensorVfov;
    } else {
        const double ratio = fresh ? m_pictureRatio : 9.0 / 16;
        vfov = 2 * std::atan(std::tan(hfov / 2 * kDeg2Rad) * ratio) * kRad2Deg;
    }
    const float q[4] = {NAN, NAN, NAN, NAN};
    mavlink_message_t m;
    mavlink_msg_camera_fov_status_pack_status(m_sys, kComp, &m_tx, &m, 0, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, INT32_MAX, q,
                                              float(hfov), float(vfov), uint8_t(camera));
    emitMsg(m);
}

// ── Radio link, RC channels and ADS-B ────────────────────────────────────────

void DjiSession::radioQuality(const QByteArray &p)
{
    // 09:08 (1 B): signal quality % in bits 0-6, in DJI Fly's steps (15, 30, 55, 70, 90 for one to five
    // bars); bit 7 tells the two directions apart (taken as 0 local, 1 remote)
    if (p.isEmpty()) return;
    const int pct = u8(p, 0) & 0x7f;
    if (pct > 100) return;
    const bool remote = (u8(p, 0) & 0x80) != 0;
    const int prevLq = m_linkQuality;
    if (remote) m_radioRemotePct = pct;
    else m_radioLocalPct = pct;
    if (m_radioLocalPct >= 0 && m_radioRemotePct >= 0) m_linkQuality = std::min(m_radioLocalPct, m_radioRemotePct);
    else m_linkQuality = pct;
    m_radioAt = m_clock();
    if (m_linkQuality != prevLq) {
        m_radioEmitAt = 0;
        if (m_hasOsd) emitSysStatus();
    }
    if (due(m_radioEmitAt, 1000)) emitRadioStatus();
}

void DjiSession::radioBars(int bars)
{
    // 09:75 / 51:04: 0..5 signal bars; fallback only while 09:08 does not come
    if (bars < 0 || bars > 5) return;
    if (m_radioAt && m_clock() - m_radioAt < kRadioStaleMs && (m_radioLocalPct >= 0 || m_radioRemotePct >= 0)) return;
    const int pct = bars * 20;
    if (pct != m_linkQuality) m_radioEmitAt = 0;
    m_linkQuality = pct;
    m_radioAt = m_clock();
    if (due(m_radioEmitAt, 1000)) emitRadioStatus();
}

void DjiSession::emitRadioStatus()
{
    if (m_linkQuality < 0) return;
    const auto toRssi = [](int pct) -> uint8_t { return pct >= 0 ? uint8_t(std::clamp(int(std::lround(pct * 2.54)), 0, 254)) : uint8_t(255); };
    const uint8_t rssi = toRssi(m_radioLocalPct >= 0 ? m_radioLocalPct : m_linkQuality);
    const uint8_t remrssi = toRssi(m_radioRemotePct);
    mavlink_message_t m;
    mavlink_msg_radio_status_pack_status(m_sys, kComp, &m_tx, &m, rssi, remrssi, uint8_t(m_linkQuality), 0, 0, 0, 0);
    emitMsg(m);
}

void DjiSession::rcChannels(const QByteArray &p)
{
    // 06:AE (17 B): 6 u16 channels at bytes 5..15 (center 1024, range 364..1684: roll, pitch,
    // throttle, yaw, gimbal wheel, zoom wheel), byte 2 bits 0-1 = Sport/Normal/Cine switch
    if (p.size() < 17) return;
    uint16_t ch[7];
    for (int i = 0; i < 6; ++i) {
        const int raw = rd<quint16>(p, 5 + i * 2);
        if (raw < 200 || raw > 1850) return;
        ch[i] = uint16_t(std::clamp(int(std::lround(1500.0 + (raw - 1024) * 500.0 / 660.0)), 800, 2200));
    }
    const int sw = u8(p, 2) & 0x03;
    ch[6] = sw == 0 ? 1000 : sw == 2 ? 2000 : 1500;
    if (!due(m_rcAt, 100)) return;
    const uint8_t rssi = m_radioAt && m_clock() - m_radioAt < kRadioStaleMs && m_linkQuality >= 0
                             ? uint8_t(std::clamp(int(std::lround(m_linkQuality * 2.54)), 0, 254))
                             : uint8_t(255);
    mavlink_message_t m;
    mavlink_msg_rc_channels_pack_status(m_sys, kComp, &m_tx, &m, 0, 7, ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6],
                                        UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX,
                                        UINT16_MAX, UINT16_MAX, UINT16_MAX, UINT16_MAX, rssi);
    emitMsg(m);
}

void DjiSession::adsb(const QByteArray &p)
{
    // 11:08: byte 1 = count, then 26 B per aircraft: ICAO 6 ASCII hex @0, lat/lon i32*1e-6 @8/@12,
    // heading u16*0.1 deg @16, pressure alt i16 m @18 (under zero near the ground in high pressure), speed u16 m/s @20, distance u16 m @24
    if (p.size() < 2) return;
    const int n = u8(p, 1);
    if (n <= 0 || p.size() < 2 + n * 26) return;
    for (int i = 0; i < n; ++i) {
        const qsizetype off = 2 + i * 26;
        const qint32 latE6 = rd<qint32>(p, off + 8), lonE6 = rd<qint32>(p, off + 12);
        if (std::abs(latE6) > 90000000 || std::abs(lonE6) > 180000000 || (!latE6 && !lonE6)) continue;
        const QByteArray icaoStr = p.mid(off, 6);
        bool ok = false;
        const uint32_t icao = icaoStr.toUInt(&ok, 16);
        if (!ok) continue;
        const char callsign[9] = {};   // not sent: the traffic list shows the ICAO code then
        const uint16_t hdg = uint16_t(std::min<int>(rd<quint16>(p, off + 16) * 10, 35999));
        const qint32 altMm = qint32(rd<qint16>(p, off + 18)) * 1000;
        const uint16_t spdCms = uint16_t(std::min<int>(rd<quint16>(p, off + 20) * 100, 65535));
        const uint16_t flags = ADSB_FLAGS_VALID_COORDS | ADSB_FLAGS_VALID_ALTITUDE | ADSB_FLAGS_VALID_HEADING |
                               ADSB_FLAGS_VALID_VELOCITY;
        mavlink_message_t m;
        mavlink_msg_adsb_vehicle_pack_status(m_sys, kComp, &m_tx, &m, icao, latE6 * 10, lonE6 * 10, ADSB_ALTITUDE_TYPE_PRESSURE_QNH,
                                             altMm, hdg, spdCms, 0, callsign, ADSB_EMITTER_TYPE_NO_INFO, 0, flags, 0);
        emitMsg(m);
    }
}

// ── Obstacle sensing ─────────────────────────────────────────────────────────

void DjiSession::obstacles(const QByteArray &p)
{
    // 1, a counter, up and down u16 mm, the number of directions (360) u16, then a u16 in mm for each
    // degree, clockwise from the nose. The aircraft's own fused map (cameras and LiDAR), not the points
    // of the LiDAR: it changes every 5 degrees only, at 3, 8, 13..., so a sector is centred on a
    // multiple of 5 and the value at its middle is enough
    if (p.size() != 8 + 360 * 2 || rd<quint16>(p, 6) != 360) return reject("obstacle map", p);
    constexpr uint16_t kMaxCm = kNoObstacleMm / 10;
    uint16_t cm[kObstacleSectors];
    for (int i = 0; i < kObstacleSectors; ++i) {
        const int mm = rd<quint16>(p, 8 + i * 5 * 2);
        cm[i] = mm >= kNoObstacleMm ? uint16_t(kMaxCm + 1) : uint16_t(std::max(1, (mm + 5) / 10));   // max + 1: nothing there
    }
    mavlink_message_t m;
    mavlink_msg_obstacle_distance_pack_status(m_sys, kComp, &m_tx, &m, quint64(m_clock()) * 1000, MAV_DISTANCE_SENSOR_UNKNOWN, cm, 5, 20, kMaxCm, 5.f,
                                              0.f, MAV_FRAME_BODY_FRD);
    emitMsg(m);
    emitDistance(true, rd<quint16>(p, 2));
    // The ground here is what the sensor below reads, and past its reach an estimate from something
    // else (the cameras, probably), seen 4.8 m off: only within it, and while the sensor's own record
    // does not come
    if (!m_groundRecordAt || m_clock() - m_groundRecordAt > kGroundStaleMs) emitDistance(false, rd<quint16>(p, 4));
}

void DjiSession::groundSensor(const QByteArray &p)
{
    // u16 mm, 1 = valid (0 comes with 65535), a counter at 20 Hz: the log has every second or fourth
    if (p.size() != 4 || u8(p, 2) > 1) return reject("ground sensor", p);
    m_groundRecordAt = m_clock();
    emitDistance(false, u8(p, 2) ? rd<quint16>(p, 0) : kNoObstacleMm);
}

void DjiSession::emitDistance(bool up, int mm)
{
    // With nothing in reach it goes out too, over its maximum: the last distance must not stay on the screen
    const int reach = up ? kNoObstacleMm - 10 : kGroundReachMm;
    const auto max = uint16_t(reach / 10);
    const uint16_t cm = mm > reach ? uint16_t(max + 1) : uint16_t((mm + 5) / 10);
    const float q[4] = {0, 0, 0, 0};
    mavlink_message_t m;
    mavlink_msg_distance_sensor_pack_status(m_sys, kComp, &m_tx, &m, 0, 10, max, cm, up ? MAV_DISTANCE_SENSOR_UNKNOWN : MAV_DISTANCE_SENSOR_INFRARED,
                                            up ? 1 : 0, up ? MAV_SENSOR_ROTATION_PITCH_90 : MAV_SENSOR_ROTATION_PITCH_270, UINT8_MAX, 0, 0, q, 0);
    emitMsg(m);
    if (!up) m_groundSentAt = m_clock();
}

// ── Flight log ───────────────────────────────────────────────────────────────

void DjiSession::flightLog(const QByteArray &p)
{
    // The flight controller's own log as it is written: three bytes, then records one after the other.
    // Byte 1 == 0x02 holds telemetry records (0x01 is the .DAT file header, 0x04 is 0xFFFD metadata).
    // 0x55, length u16, CRC-8 of those three, type u16, clock u32, the data XORed with the low byte of
    // the clock, CRC-16 of it all (both CRCs as in DUML)
    if (p.size() < 15 || u8(p, 1) != 0x02) return;
    const auto *b = reinterpret_cast<const uint8_t *>(p.constData());
    qsizetype at = 3;
    while (at + 12 <= p.size()) {
        const int len = rd<quint16>(p, at + 1);
        if (b[at] != 0x55 || len < 12 || at + len > p.size() || DumlParser::crc8(b + at, 3) != b[at + 3]) return;
        const int type = rd<quint16>(p, at + 4);
        if (wanted(type) && DumlParser::crc16(b + at, len - 2) == rd<quint16>(p, at + len - 2)) {
            // The same record can come twice, and late ones after newer ones; further back it is an
            // aircraft that started again
            const quint32 tick = rd<quint32>(p, at + 6);
            const auto last = m_logTick.constFind(type);
            const qint32 ahead = last != m_logTick.constEnd() ? qint32(tick - *last) : 1;
            if (ahead > 0 || ahead < -kLateTicks) {
                m_logTick[type] = tick;
                QByteArray data = p.mid(at + 10, len - 12);
                for (char &c : data) c = char(c ^ char(tick & 0xff));
                record(type, tick, data);
            }
        }
        at += len;
    }
}

void DjiSession::record(int type, quint32 tick, const QByteArray &d)
{
    switch (type) {
    case kGroundRecord: groundSensor(d); break;
    case kMotorRecord: motors(d); break;
    case kImu0Record: imu(0, tick, d); break;
    case kImu1Record: imu(1, tick, d); break;
    case kGnssRecord: gnss(tick, d); break;
    case kSignalRecord: satellites(d); break;
    case kFilterRecord: filter(tick, d); break;
    case kImu1ExRecord:
        // Both bits with the ground in reach of the sensors below, neither higher up
        if (d.size() < 54) return reject("navigation flags", d);
        emitNamed(dji::kEkfGround, (rd<quint16>(d, 52) & 0xC0) == 0xC0);
        break;
    case kReceiverRecord:
        if (d.size() < 17) return reject("GNSS receiver", d);
        emitNamed(dji::kGnssJam, u8(d, 16));
        break;
    case kCpuRecord: {
        const quint32 load = d.size() >= 4 ? rd<quint32>(d, 0) : UINT32_MAX;
        if (load > 10000) return reject("processor load", d);
        m_cpuLoad = load / 100.0;
        m_cpuAt = m_clock();
        break;
    }
    default: break;
    }
}

void DjiSession::imu(int which, quint32 tick, const QByteArray &p)
{
    if (p.size() < 120) return reject("IMU", p);
    std::array<double, 3> acc, gyro;   // g, rad/s; forward, right, down as MAVLink has them
    for (int i = 0; i < 3; ++i) {
        acc[std::size_t(i)] = rdF32(p, 20 + i * 4);
        gyro[std::size_t(i)] = rdF32(p, 32 + i * 4);
        if (!(std::abs(acc[std::size_t(i)]) < 32) || !(std::abs(gyro[std::size_t(i)]) < 60)) return reject("IMU", p);
    }
    // The compass counts the other way round on all three axes
    const auto mag = [&](int i) { return i16(-rd<qint16>(p, 100 + i * 2) / kMagPerMilliGauss); };
    const auto milli = [](double v) { return i16(v * 1000); };
    const uint32_t ms = uint32_t(tick / (kTicksPerSecond / 1000));
    const int16_t temp = rd<qint16>(p, 106);
    mavlink_message_t m;
    if (which == 0)
        mavlink_msg_scaled_imu_pack_status(m_sys, kComp, &m_tx, &m, ms, milli(acc[0]), milli(acc[1]), milli(acc[2]), milli(gyro[0]), milli(gyro[1]),
                                           milli(gyro[2]), mag(0), mag(1), mag(2), temp);
    else
        mavlink_msg_scaled_imu2_pack_status(m_sys, kComp, &m_tx, &m, ms, milli(acc[0]), milli(acc[1]), milli(acc[2]), milli(gyro[0]), milli(gyro[1]),
                                            milli(gyro[2]), mag(0), mag(1), mag(2), temp);
    emitMsg(m);

    const double alt = rdF32(p, 16);
    if (alt > -1000 && alt < 11000) {
        m_baroAlt = alt;
        m_baroAt = m_clock();
        // The pressure itself is not sent: back from the altitude of the standard atmosphere
        if (due(m_pressureAt, 500)) {
            mavlink_msg_scaled_pressure_pack_status(m_sys, kComp, &m_tx, &m, ms, float(1013.25 * std::pow(1 - alt / 44330.8, 5.2559)), 0,
                                                    rd<qint16>(p, 110), 0);
            emitMsg(m);
        }
    }
    if (which == 1) vibration(tick, acc);   // the one that comes more often, about 15 Hz
}

// As ArduPilot computes it: the accelerometer less its own slow part, squared, smoothed. The samples
// are few and the aircraft has already filtered them: much smaller numbers than ArduPilot's.
void DjiSession::vibration(quint32 tick, const std::array<double, 3> &acc)
{
    const double dt = m_vibeTick ? qint32(tick - *m_vibeTick) / kTicksPerSecond : 0;
    m_vibeTick = tick;
    if (dt <= 0 || dt > 1) {
        for (std::size_t i = 0; i < 3; ++i) {
            m_vibeMean[i] = acc[i] * 9.80665;
            m_vibeVar[i] = 0;
        }
        return;
    }
    const double slow = 1 - std::exp(-2 * M_PI * 2.0 * dt), smooth = 1 - std::exp(-2 * M_PI * 0.5 * dt);
    for (std::size_t i = 0; i < 3; ++i) {
        const double a = acc[i] * 9.80665;
        m_vibeMean[i] += slow * (a - m_vibeMean[i]);
        const double e = a - m_vibeMean[i];
        m_vibeVar[i] += smooth * (e * e - m_vibeVar[i]);
    }
    if (!due(m_vibeAt, 250)) return;
    mavlink_message_t m;
    mavlink_msg_vibration_pack_status(m_sys, kComp, &m_tx, &m, quint64(tick / (kTicksPerSecond / 1e6)), float(std::sqrt(m_vibeVar[0])),
                                      float(std::sqrt(m_vibeVar[1])), float(std::sqrt(m_vibeVar[2])), 0, 0, 0);
    emitMsg(m);
}

void DjiSession::gnss(quint32 tick, const QByteArray &p)
{
    if (p.size() < 66) return reject("GNSS", p);
    Gnss g;
    g.tick = tick;
    g.lon = rd<qint32>(p, 8) * 1e-7 * kDeg2Rad;
    g.lat = rd<qint32>(p, 12) * 1e-7 * kDeg2Rad;
    for (int i = 0; i < 3; ++i) g.vel[std::size_t(i)] = rdF32(p, 20 + i * 4) / 100;
    const double hdop = rdF32(p, 32) / 100, pdop = rdF32(p, 36) / 100, fix = rdF32(p, 40);
    g.hAcc = rdF32(p, 44) / 1000;
    g.vAcc = rdF32(p, 48) / 1000;
    g.velAcc = rdF32(p, 52) / 100;
    g.sats = rd<quint16>(p, 64);
    if (!(hdop >= 0 && pdop >= 0 && fix >= 0 && fix < 10 && g.hAcc >= 0 && g.vAcc >= 0 && g.velAcc >= 0) || g.sats > 80) return reject("GNSS", p);
    g.hdop = hdop;
    g.vdop = std::sqrt(std::max(0.0, pdop * pdop - hdop * hdop));   // PDOP² = HDOP² + VDOP²
    g.fix = int(fix);
    g.at = m_clock();
    m_gnssBefore = m_gnss;
    m_gnss = g;
    filterAgainstGnss();
}

void DjiSession::satellites(const QByteArray &p)
{
    // A byte per satellite: its signal, and bit 7 when it is in use
    int used = 0, sum = 0;
    for (qsizetype i = 0; i < p.size(); ++i)
        if (u8(p, i) & 0x80) {
            ++used;
            sum += u8(p, i) & 0x7f;
        }
    if (used) emitNamed(dji::kGnssSignal, double(sum) / used);
}

void DjiSession::filter(quint32 tick, const QByteArray &p)
{
    if (p.size() < 64) return reject("navigation filter", p);
    const auto vec = [&](int at) { return std::array<double, 3>{rdF32(p, at), rdF32(p, at + 4), rdF32(p, at + 8)}; };
    const auto gyro = vec(40), acc = vec(52);
    Filter f;
    f.tick = tick;
    f.pos = vec(0);
    f.vel = vec(12);
    const auto below = [](const std::array<double, 3> &v, double most) {
        return std::all_of(v.begin(), v.end(), [most](double x) { return std::abs(x) < most; });   // false for a NaN too
    };
    if (!below(f.pos, 1e6) || !below(f.vel, 200) || !below(gyro, 10) || !below(acc, 10)) return reject("navigation filter", p);
    emitVect(dji::kEkfGyroBias, gyro[0], gyro[1], gyro[2]);
    emitVect(dji::kEkfAccelBias, acc[0], acc[1], acc[2]);
    // Down counts from the zero of the standard atmosphere, as the barometer does
    f.height = m_baroAlt && m_clock() - m_baroAt < kBaroStaleMs ? -f.pos[2] - *m_baroAlt : double(NAN);
    if (m_filter) emitVect(dji::kEkfDiff, NAN, NAN, m_filter->height);   // no GNSS came after the one before
    m_filter = f;
}

// DJI sends no variances and no innovations: how far the filter stands from the sensors is worked out here.
void DjiSession::filterAgainstGnss()
{
    if (!m_filter || !m_gnssBefore.at) return;
    const Gnss &a = m_gnssBefore, &b = m_gnss;
    const double span = qint32(b.tick - a.tick) / kTicksPerSecond, in = qint32(m_filter->tick - a.tick) / kTicksPerSecond;
    if (in > span) return;   // the reading after it is still to come
    const Filter f = *m_filter;
    m_filter.reset();
    if (in < 0 || span > 1.5 || a.fix < 3 || b.fix < 3) return emitVect(dji::kEkfDiff, NAN, NAN, f.height);
    const double k = span > 0 ? in / span : 0;
    double sum = 0;
    for (std::size_t i = 0; i < 3; ++i) {
        const double d = f.vel[i] - (a.vel[i] + (b.vel[i] - a.vel[i]) * k);
        sum += d * d;
    }
    const double lat = a.lat + (b.lat - a.lat) * k, lon = a.lon + (b.lon - a.lon) * k;
    // The filter counts metres from a zero of its own: the first reading says where that is, and what
    // is shown is how far the two have moved apart since
    double off = INFINITY;
    if (m_filterZero) {
        const Reference &z = *m_filterZero;
        off = std::hypot(f.pos[0] - z.north - (lat - z.lat) * kEarthRadius, f.pos[1] - z.east - (lon - z.lon) * kEarthRadius * std::cos(z.lat));
    }
    if (off > 100) {   // the first one, or the aircraft moved its zero
        m_filterZero = Reference{lat, lon, f.pos[0], f.pos[1]};
        off = 0;
    }
    emitVect(dji::kEkfDiff, std::sqrt(sum), off, f.height);
}

void DjiSession::temperatures(const QByteArray &p)
{
    // Text: "e3: 486, 453, ...", tenths of a degree, the parts of the main processor
    qsizetype at = p.indexOf("e3:");
    if (at < 0) return;
    int hottest = 0;
    qsizetype end = at + 3;
    while (end < p.size() && !(p[end] >= 'a' && p[end] <= 'z')) ++end;
    for (const QByteArray &v : p.mid(at + 3, end - at - 3).split(',')) hottest = std::max(hottest, v.trimmed().toInt());
    if (hottest <= 0 || hottest > 1500) return;
    mavlink_message_t m;
    mavlink_msg_mcu_status_pack_status(m_sys, kComp, &m_tx, &m, 0, int16_t(hottest * 10), 0, 0, 0);
    emitMsg(m);
}

void DjiSession::motors(const QByteArray &p)
{
    if (p.size() != 4 * kMotorBlock) return reject("motors", p);
    // DJI counts front right, front left, rear left, rear right; the GCS draws a quad in ArduPilot's
    // order: front right, rear left, front left, rear right. Told from which motors speed up when the
    // aircraft rolls, pitches and yaws
    constexpr int kDjiMotor[4] = {0, 2, 1, 3};
    uint16_t pwm[4], volt[4], rpm[4], none[4] = {0, 0, 0, 0}, count[4];
    uint8_t temp[4];
    for (int i = 0; i < 4; ++i) {
        const qsizetype at = kDjiMotor[i] * kMotorBlock;
        const int speed = rd<qint16>(p, at + 7), v = rd<quint16>(p, at + 9), t = rd<quint16>(p, at + 11), duty = rd<qint16>(p, at + 15);
        if (speed < 0 || speed > 20000 || v > 6000 || t > 1500 || duty < 0) return reject("motors", p);
        rpm[i] = uint16_t(speed);
        volt[i] = uint16_t(v);                                          // hundredths of a volt
        temp[i] = uint8_t(std::min(255L, std::lround(t / 10.0)));
        pwm[i] = uint16_t(1000 + std::lround(duty * 1000.0 / 32767));   // the share of full voltage, as a servo output
    }
    if (!due(m_motorsAt, 100)) return;
    // 0 says no telemetry
    if (++m_escCount == 0) ++m_escCount;
    std::fill(std::begin(count), std::end(count), m_escCount);
    mavlink_message_t m;
    mavlink_msg_servo_output_raw_pack_status(m_sys, kComp, &m_tx, &m, uint32_t(m_clock() * 1000), 0, pwm[0], pwm[1], pwm[2], pwm[3], 0, 0, 0, 0, 0, 0, 0,
                                             0, 0, 0, 0, 0);
    emitMsg(m);
    // The current is not among the fields understood
    mavlink_msg_esc_telemetry_1_to_4_pack_status(m_sys, kComp, &m_tx, &m, temp, volt, none, none, rpm, count);
    emitMsg(m);
}

// ── Battery ──────────────────────────────────────────────────────────────────

void DjiSession::batteryDynamic(const QByteArray &p, bool reply)
{
    // index, voltage i32 mV, current i32 mA, full u32 mAh, left u32 mAh, temperature i16 0.1 C,
    // cells u8, percent u8; a status byte first in a reply. The voltage has to fit the cells:
    // that is what tells the layout is the right one
    const auto fits = [&p](qsizetype at) {
        if (p.size() < at + 21) return false;
        const qint32 mv = rd<qint32>(p, at + 1);
        const int cells = u8(p, at + 19);
        return cells >= 1 && cells <= 14 && mv >= cells * 2000 && mv <= cells * 4700 && u8(p, at + 20) <= 100;
    };
    const qsizetype usual = reply ? 1 : 0, other = reply ? 0 : 1;
    const qsizetype at = fits(usual) ? usual : fits(other) ? other : -1;
    if (at < 0) return reject("battery", p);

    m_packMv = rd<qint32>(p, at + 1);
    // Signed (positive while charging): in flight it can only be a discharge
    const qint64 ma = std::abs(qint64(rd<qint32>(p, at + 5)));
    m_currentMa = ma < 300000 ? int(ma) : -1;
    const quint32 full = rd<quint32>(p, at + 9), left = rd<quint32>(p, at + 13);
    const bool capacity = full > 0 && full < 100000 && left <= full + full / 10;
    m_fullMah = capacity ? int(full) : 0;
    m_leftMah = capacity ? int(left) : -1;
    const double t = rd<qint16>(p, at + 17) / 10.0;
    m_tempC = t > -50 && t < 120 ? std::optional<double>(t) : std::nullopt;
    m_cells = u8(p, at + 19);
    m_percent = u8(p, at + 20);
    m_batteryHeard = m_chargeAt = m_clock();
    emitBattery();
}

void DjiSession::batteryCells(const QByteArray &p, bool reply)
{
    // index, count, then a u16 mV per cell; a status byte first in a reply
    const auto read = [&p](qsizetype at) {
        QList<quint16> out;
        const int n = p.size() > at + 1 ? u8(p, at + 1) : 0;
        if (n < 1 || n > 14 || p.size() < at + 2 + n * 2) return out;
        for (int i = 0; i < n; ++i) {
            const quint16 mv = rd<quint16>(p, at + 2 + i * 2);
            if (mv < 2000 || mv > 4700) return QList<quint16>();
            out << mv;
        }
        return out;
    };
    QList<quint16> mv = read(reply ? 1 : 0);
    if (mv.isEmpty()) mv = read(reply ? 0 : 1);
    if (mv.isEmpty()) return reject("battery cells", p);
    m_cellMv = mv;   // goes out with the next battery message
    m_cellsHeard = m_clock();
}

void DjiSession::batterySheet(const QByteArray &p, bool reply)
{
    // index, design capacity u32 mAh, charge cycles u16; a status byte first in a reply (and on
    // Air 3S even when the reply bit is clear, like 0D:03)
    const auto fits = [&p](qsizetype at) {
        if (p.size() < at + 7) return false;
        const quint32 design = rd<quint32>(p, at + 1);
        const int cycles = rd<quint16>(p, at + 5);
        return design >= 100 && design <= 100000 && cycles <= 5000;
    };
    const qsizetype usual = reply ? 1 : 0, other = reply ? 0 : 1;
    const qsizetype at = fits(usual) ? usual : fits(other) ? other : -1;
    if (at < 0) return reject("battery data sheet", p);
    const int cycles = rd<quint16>(p, at + 5);
    if (cycles != m_cycles) m_infoAt = 0;
    m_cycles = cycles;
}

void DjiSession::batteryFlight(const QByteArray &p)
{
    if (p.size() < 27) return reject("battery status", p);
    const int seconds = rd<quint16>(p, 0), mv = rd<quint16>(p, 24), percent = u8(p, 26);
    if (mv < 3000 || percent > 100) return reject("battery status", p);
    m_secondsLeft = seconds <= 7200 ? seconds : 0;
    // The battery's own message says more
    if (m_batteryHeard && m_clock() - m_batteryHeard < kBatteryStaleMs) return;
    m_packMv = mv;
    m_percent = percent;
    m_currentMa = -1;
    m_fullMah = 0;
    m_leftMah = -1;
    m_tempC.reset();
    m_cells = 0;
    m_chargeAt = m_clock();
    emitBattery();
}

// ── Synthetic MAVLink ────────────────────────────────────────────────────────

void DjiSession::emitHeartbeat()
{
    const uint8_t status = m_rcLost && m_inAir ? MAV_STATE_CRITICAL : m_armed ? MAV_STATE_ACTIVE : MAV_STATE_STANDBY;
    mavlink_message_t m;
    mavlink_msg_heartbeat_pack_status(m_sys, kComp, &m_tx, &m, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_GENERIC,
                                      uint8_t(MAV_MODE_FLAG_CUSTOM_MODE_ENABLED | (m_armed ? MAV_MODE_FLAG_SAFETY_ARMED : 0)),
                                      dji::kModeBase | quint32(m_mode), status);
    emitMsg(m);
}

void DjiSession::emitVersion()
{
    // Which aircraft it is: no text message keeps it in a recording as well
    const uint8_t none[8] = {}, uid2[18] = {};
    mavlink_message_t m;
    mavlink_msg_autopilot_version_pack_status(m_sys, kComp, &m_tx, &m, 0, 0, 0, 0, 0, none, none, none, dji::kVendorId, uint16_t(m_droneType), 0, uid2);
    emitMsg(m);
}

void DjiSession::emitGps(double vn, double ve)
{
    // A position without GNSS in use is held by the cameras: no 3D fix
    uint8_t fix = !m_hasPosition ? GPS_FIX_TYPE_NO_FIX : m_gpsUsed ? GPS_FIX_TYPE_3D_FIX : GPS_FIX_TYPE_2D_FIX;
    // The receiver's own figures, from the flight log
    const bool own = m_gnss.at && m_clock() - m_gnss.at < kGnssStaleMs;
    if (own && m_gnss.fix < fix) fix = uint8_t(std::max(m_gnss.fix, int(GPS_FIX_TYPE_NO_FIX)));
    const auto dop = [own](double v) { return own && v > 0 && v < 99 ? uint16_t(std::lround(v * 100)) : uint16_t(UINT16_MAX); };
    const auto milli = [own](double v) { return own ? uint32_t(std::lround(std::min(v, 1e6) * 1000)) : 0u; };
    const double course = std::fmod(std::atan2(ve, vn) * kRad2Deg + 360, 360);
    mavlink_message_t m;
    mavlink_msg_gps_raw_int_pack_status(m_sys, kComp, &m_tx, &m, 0, fix, m_lat, m_lon, qint32(std::lround((m_homeAlt + m_height) * 1000)),
                                        dop(m_gnss.hdop), dop(m_gnss.vdop), uint16_t(std::lround(std::hypot(vn, ve) * 100)),
                                        uint16_t(std::lround(course * 100) % 36000), uint8_t(own ? m_gnss.sats : m_sats), 0,
                                        milli(m_gnss.hAcc), milli(m_gnss.vAcc), milli(m_gnss.velAcc), 0, 0);
    emitMsg(m);
}

void DjiSession::emitSysStatus()
{
    // Only what DJI reports on: the rest stays "not present"
    quint32 present = MAV_SYS_STATUS_SENSOR_BATTERY, health = 0;
    if (!(m_state & kBatteryLand)) health |= MAV_SYS_STATUS_SENSOR_BATTERY;
    if (m_hasOsd) {
        present |= MAV_SYS_STATUS_SENSOR_GPS | MAV_SYS_STATUS_SENSOR_3D_MAG | MAV_SYS_STATUS_SENSOR_RC_RECEIVER |
                   MAV_SYS_STATUS_SENSOR_MOTOR_OUTPUTS | MAV_SYS_STATUS_PREARM_CHECK;
        if (m_hasPosition) health |= MAV_SYS_STATUS_SENSOR_GPS;
        if (!(m_state & kCompassError)) health |= MAV_SYS_STATUS_SENSOR_3D_MAG;
        if (!m_rcLost) health |= MAV_SYS_STATUS_SENSOR_RC_RECEIVER;
        if (!(m_state & (kMotorBlocked | kNotEnoughForce))) health |= MAV_SYS_STATUS_SENSOR_MOTOR_OUTPUTS;
        // A code not in the table is logged, not shown as a failed check
        if (!startFailure(m_startFail)) health |= MAV_SYS_STATUS_PREARM_CHECK;
    }
    const bool charge = m_chargeAt && m_clock() - m_chargeAt < kChargeStaleMs;
    if (!charge) present &= ~quint32(MAV_SYS_STATUS_SENSOR_BATTERY);
    const uint16_t dropRate = m_radioAt && m_clock() - m_radioAt < kRadioStaleMs && m_linkQuality >= 0
                                  ? uint16_t((100 - m_linkQuality) * 100)
                                  : uint16_t(0);
    mavlink_message_t m;
    mavlink_msg_sys_status_pack_status(m_sys, kComp, &m_tx, &m, present, present, health & present,
                                       m_cpuAt && m_clock() - m_cpuAt < kCpuStaleMs ? uint16_t(std::lround(m_cpuLoad * 10)) : uint16_t(0),
                                       charge ? uint16_t(std::min(m_packMv, 65534)) : uint16_t(UINT16_MAX),
                                       charge && m_currentMa >= 0 ? i16(m_currentMa / 10.0) : int16_t(-1), int8_t(charge ? m_percent : -1),
                                       dropRate, 0, 0, 0, 0, 0, 0, 0, 0);
    emitMsg(m);
}

void DjiSession::emitBattery()
{
    emitSysStatus();
    mavlink_message_t m;
    uint16_t cells[10];
    uint16_t ext[4] = {0, 0, 0, 0};
    std::fill(std::begin(cells), std::end(cells), uint16_t(UINT16_MAX));
    const bool measured = !m_cellMv.isEmpty() && m_clock() - m_cellsHeard < kCellsStaleMs;
    // Without the cells' own voltages the pack's alone: their number is in SMART_BATTERY_INFO
    for (int i = 0; measured && i < m_cellMv.size() && i < 14; ++i) {
        if (i < 10) cells[i] = m_cellMv[i];
        else ext[i - 10] = m_cellMv[i];
    }
    if (!measured) cells[0] = uint16_t(std::min(m_packMv, 65534));
    const qint32 used = m_fullMah > 0 && m_leftMah >= 0 ? std::max(0, m_fullMah - m_leftMah) : -1;
    mavlink_msg_battery_status_pack_status(m_sys, kComp, &m_tx, &m, 0, MAV_BATTERY_FUNCTION_ALL, MAV_BATTERY_TYPE_LION,
                                           m_tempC ? i16(*m_tempC * 100) : int16_t(INT16_MAX), cells,
                                           m_currentMa >= 0 ? i16(m_currentMa / 10.0) : int16_t(-1), used, -1, int8_t(m_percent),
                                           m_secondsLeft, 0, ext, 0, 0);
    emitMsg(m);
    if (due(m_infoAt, 5000)) emitBatteryInfo();
}

void DjiSession::emitBatteryInfo()
{
    if (!m_cells && !m_fullMah && m_cycles < 0) return;
    const char none[50] = {};
    mavlink_message_t m;
    mavlink_msg_smart_battery_info_pack_status(m_sys, kComp, &m_tx, &m, 0, MAV_BATTERY_FUNCTION_ALL, MAV_BATTERY_TYPE_LION, -1,
                                               m_fullMah > 0 ? m_fullMah : -1, m_cycles >= 0 ? uint16_t(m_cycles) : uint16_t(UINT16_MAX), none, none,
                                               0, UINT16_MAX, UINT16_MAX, UINT16_MAX, 0, uint8_t(m_cells), 0, 0, none);
    emitMsg(m);
}

void DjiSession::emitVect(const char *name, double x, double y, double z)
{
    char buf[MAVLINK_MSG_DEBUG_VECT_FIELD_NAME_LEN] = {};
    std::memcpy(buf, name, std::min(std::strlen(name), sizeof buf));
    mavlink_message_t m;
    mavlink_msg_debug_vect_pack_status(m_sys, kComp, &m_tx, &m, buf, quint64(m_clock()) * 1000, float(x), float(y), float(z));
    emitMsg(m);
}

void DjiSession::emitNamed(const char *name, double value)
{
    char buf[MAVLINK_MSG_NAMED_VALUE_FLOAT_FIELD_NAME_LEN] = {};
    std::memcpy(buf, name, std::min(std::strlen(name), sizeof buf));
    mavlink_message_t m;
    mavlink_msg_named_value_float_pack_status(m_sys, kComp, &m_tx, &m, 0, buf, float(value));
    emitMsg(m);
}

void DjiSession::say(uint8_t severity, const QString &text)
{
    char buf[MAVLINK_MSG_STATUSTEXT_FIELD_TEXT_LEN] = {};
    const QByteArray t = text.toLatin1();
    std::memcpy(buf, t.constData(), std::size_t(std::min<qsizetype>(t.size(), sizeof buf)));
    mavlink_message_t m;
    mavlink_msg_statustext_pack_status(m_sys, kComp, &m_tx, &m, severity, buf, 0, 0);
    emitMsg(m);
}

} // namespace corv
