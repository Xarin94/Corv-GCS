#include "vehicle/StateMapper.h"

#include "core/Geoid.h"

#include "core/DebugLog.h"
#include "link/dji/DjiAircraft.h"
#include "link/dji/DjiNames.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/FlightModes.h"

#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr std::int64_t kGlobalPosStaleMs = 2000;
constexpr std::size_t kVibHistory = 120;
constexpr double kCellMostV = 5;   // over this a BATTERY_STATUS slot holds a pack, not a cell
} // namespace

StateMapper::StateMapper()
{
    m_origin.onMoved = nullptr;
}

void StateMapper::apply(const MavMessage &mm, VehicleState &s)
{
    const mavlink_message_t &m = mm.msg;
    const std::int64_t now = mm.arrivalMs;

    // Heartbeat bookkeeping (MAVLinkManager.handleMessage): only the autopilot (compid 1)
    if (m.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
        if (m.compid != 1) return;
        ++s.heartbeatCount;
        s.lastHeartbeatTime = now;
        s.systemId = m.sysid;
        s.componentId = m.compid;
    }

    // Relative navigation sees every message first
    m_relNav.onMessage(mm, s.vehicleType, now);

    switch (m.msgid) {
    case MAVLINK_MSG_ID_HEARTBEAT: heartbeat(m, s); break;
    case MAVLINK_MSG_ID_SYS_STATUS: sysStatus(m, s, now); break;
    case MAVLINK_MSG_ID_GPS_RAW_INT:
    case MAVLINK_MSG_ID_GPS2_RAW: gpsRaw(mm, s, now); break;
    case MAVLINK_MSG_ID_BATTERY_STATUS: batteryStatus(m, s, now); break;
    case MAVLINK_MSG_ID_SMART_BATTERY_INFO: batteryInfo(m, s); break;
    case MAVLINK_MSG_ID_SCALED_IMU:
    case MAVLINK_MSG_ID_RAW_IMU: scaledImu(m, s, true, now); break;
    case MAVLINK_MSG_ID_SCALED_IMU2:
    case MAVLINK_MSG_ID_SCALED_IMU3: scaledImu(m, s, false, now); break;
    case MAVLINK_MSG_ID_ATTITUDE: attitude(mm, s, now); break;
    case MAVLINK_MSG_ID_GLOBAL_POSITION_INT: globalPositionInt(mm, s, now); break;
    case MAVLINK_MSG_ID_VFR_HUD: vfrHud(m, s, now); break;
    case MAVLINK_MSG_ID_CORV_CELL_INFO: cellInfo(m, s, now); break;
    case MAVLINK_MSG_ID_HOME_POSITION: homePosition(m, s); break;
    case MAVLINK_MSG_ID_ADSB_VEHICLE: adsbVehicle(m, s, now); break;
    default:
        guidance(m, s, now);
        sensors(m, s, now);
        rotation(m, s, now);
        camera(m, s, now);
        reports(m, s, now);
    }
}

/// Mission progress, navigation controller output, RC inputs and servo outputs.
void StateMapper::guidance(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    switch (m.msgid) {
    case MAVLINK_MSG_ID_MISSION_CURRENT: {
        mavlink_mission_current_t c;
        mavlink_msg_mission_current_decode(&m, &c);
        s.missionCurrentSeq = c.seq;
        // total is an extension: 0 when the autopilot does not send it
        if (m.len > 2 && c.total != UINT16_MAX && c.total) s.missionCount = c.total;
        break;
    }
    case MAVLINK_MSG_ID_NAV_CONTROLLER_OUTPUT: {
        mavlink_nav_controller_output_t n;
        mavlink_msg_nav_controller_output_decode(&m, &n);
        s.navRoll = n.nav_roll;
        s.navPitch = n.nav_pitch;
        s.navBearing = n.nav_bearing;
        s.targetBearing = n.target_bearing;
        s.wpDist = n.wp_dist;
        s.altError = n.alt_error;
        // ArduPilot sends airspeed_error * 100 here (historical quirk)
        s.aspdError = n.aspd_error / 100.0;
        s.xtrackError = n.xtrack_error;
        s.navDataTime = now;
        break;
    }
    case MAVLINK_MSG_ID_RC_CHANNELS_RAW: {
        mavlink_rc_channels_raw_t r;
        mavlink_msg_rc_channels_raw_decode(&m, &r);
        const uint16_t v[8] = {r.chan1_raw, r.chan2_raw, r.chan3_raw, r.chan4_raw, r.chan5_raw, r.chan6_raw, r.chan7_raw, r.chan8_raw};
        for (int i = 0; i < 8; ++i) s.rcChannels[i] = v[i];
        break;
    }
    case MAVLINK_MSG_ID_RC_CHANNELS: {
        mavlink_rc_channels_t r;
        mavlink_msg_rc_channels_decode(&m, &r);
        const uint16_t v[18] = {r.chan1_raw, r.chan2_raw, r.chan3_raw, r.chan4_raw, r.chan5_raw, r.chan6_raw,
                                r.chan7_raw, r.chan8_raw, r.chan9_raw, r.chan10_raw, r.chan11_raw, r.chan12_raw,
                                r.chan13_raw, r.chan14_raw, r.chan15_raw, r.chan16_raw, r.chan17_raw, r.chan18_raw};
        for (int i = 0; i < 18; ++i) s.rcChannels[i] = v[i];
        break;
    }
    case MAVLINK_MSG_ID_SERVO_OUTPUT_RAW: {
        mavlink_servo_output_raw_t r;
        mavlink_msg_servo_output_raw_decode(&m, &r);
        const uint16_t v[16] = {r.servo1_raw, r.servo2_raw, r.servo3_raw, r.servo4_raw, r.servo5_raw, r.servo6_raw,
                                r.servo7_raw, r.servo8_raw, r.servo9_raw, r.servo10_raw, r.servo11_raw, r.servo12_raw,
                                r.servo13_raw, r.servo14_raw, r.servo15_raw, r.servo16_raw};
        for (int i = 0; i < 16; ++i) s.servoOutputs[i] = v[i];
        break;
    }
    default: break;
    }
}

/// What turns: the RPM sensors and the ESCs (DroneCAN, DShot, BLHeli, APD...).
void StateMapper::rotation(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    // Four ESCs a message: one is alive while its count moves, or where no count is kept while it says something
    auto escs = [&](int first, const uint16_t *rpm, const uint16_t *count) {
        for (int i = 0; i < 4; ++i) {
            if (first + i >= int(s.esc.size())) return;
            VehicleState::EscReading &e = s.esc[std::size_t(first + i)];
            if (count[i] != 0 && int(count[i]) != e.count) e.time = now;
            e.count = count[i];
            e.rpm = rpm[i];
        }
    };
    switch (m.msgid) {
    case MAVLINK_MSG_ID_RPM: {
        mavlink_rpm_t r;
        mavlink_msg_rpm_decode(&m, &r);
        // -1: no sensor there, or one that does not answer
        s.rpmSensor = {r.rpm1 >= 0 ? std::optional<double>(r.rpm1) : std::nullopt, r.rpm2 >= 0 ? std::optional<double>(r.rpm2) : std::nullopt};
        s.rpmTime = now;
        break;
    }
    case MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4: {
        mavlink_esc_telemetry_1_to_4_t e;
        mavlink_msg_esc_telemetry_1_to_4_decode(&m, &e);
        escs(0, e.rpm, e.count);
        break;
    }
    case MAVLINK_MSG_ID_ESC_TELEMETRY_5_TO_8: {
        mavlink_esc_telemetry_5_to_8_t e;
        mavlink_msg_esc_telemetry_5_to_8_decode(&m, &e);
        escs(4, e.rpm, e.count);
        break;
    }
    case MAVLINK_MSG_ID_ESC_TELEMETRY_9_TO_12: {
        mavlink_esc_telemetry_9_to_12_t e;
        mavlink_msg_esc_telemetry_9_to_12_decode(&m, &e);
        escs(8, e.rpm, e.count);
        break;
    }
    case MAVLINK_MSG_ID_ESC_TELEMETRY_13_TO_16: {
        mavlink_esc_telemetry_13_to_16_t e;
        mavlink_msg_esc_telemetry_13_to_16_decode(&m, &e);
        escs(12, e.rpm, e.count);
        break;
    }
    default: break;
    }
}

/// RTK baseline, rangefinder, terrain, wind, EKF, vibration, GNSS integrity.
void StateMapper::sensors(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    switch (m.msgid) {
    case MAVLINK_MSG_ID_GPS_RTK: {
        // The RTK state of the receiver shown (GPS2_RTK when it is the second)
        if (s.gpsReceiver == 2) break;
        mavlink_gps_rtk_t r;
        mavlink_msg_gps_rtk_decode(&m, &r);
        s.rtkIar = r.iar_num_hypotheses;
        s.rtkBaseline = std::sqrt(double(r.baseline_a_mm) * r.baseline_a_mm + double(r.baseline_b_mm) * r.baseline_b_mm
                                  + double(r.baseline_c_mm) * r.baseline_c_mm);
        s.rtkAccuracy = r.accuracy;
        break;
    }
    case MAVLINK_MSG_ID_GPS2_RTK: {
        if (s.gpsReceiver != 2) break;
        mavlink_gps2_rtk_t r;
        mavlink_msg_gps2_rtk_decode(&m, &r);
        s.rtkIar = r.iar_num_hypotheses;
        s.rtkBaseline = std::sqrt(double(r.baseline_a_mm) * r.baseline_a_mm + double(r.baseline_b_mm) * r.baseline_b_mm
                                  + double(r.baseline_c_mm) * r.baseline_c_mm);
        s.rtkAccuracy = r.accuracy;
        break;
    }
    case MAVLINK_MSG_ID_DISTANCE_SENSOR: {
        mavlink_distance_sensor_t d;
        mavlink_msg_distance_sensor_decode(&m, &d);
        if (d.signal_quality == 1) s.proximity.forget(d.id, d.orientation);   // 1: an invalid signal, 0: not told
        else s.proximity.sensor(d.id, d.orientation, d.current_distance, d.min_distance, d.max_distance, now);
        if (d.orientation != MAV_SENSOR_ROTATION_PITCH_270) break;
        s.rangefinderDist = d.current_distance / 100.0;
        s.rangefinderNoContact = ecosystemOf(s).rangeOverMaxIsNothing && d.current_distance > d.max_distance;
        if (s.rangefinderNoContact) s.rangefinderDist.reset();
        break;
    }
    case MAVLINK_MSG_ID_OBSTACLE_DISTANCE: {
        mavlink_obstacle_distance_t o;
        mavlink_msg_obstacle_distance_decode(&m, &o);
        // MAV_FRAME_GLOBAL counts from north, the body frames from the nose
        const double fromNose = o.angle_offset - (o.frame == MAV_FRAME_GLOBAL ? s.yaw * 180 / std::numbers::pi : 0);
        s.proximity.map(o.distances, o.increment_f > 0 ? o.increment_f : o.increment, fromNose, o.min_distance, o.max_distance, now);
        break;
    }
    case MAVLINK_MSG_ID_TERRAIN_REPORT: {
        mavlink_terrain_report_t t;
        mavlink_msg_terrain_report_decode(&m, &t);
        s.terrainPending = t.pending;
        s.terrainLoaded = t.loaded;
        break;
    }
    case MAVLINK_MSG_ID_WIND: {
        mavlink_wind_t w;
        mavlink_msg_wind_decode(&m, &w);
        s.windDir = w.direction;
        s.windSpeed = w.speed;
        s.windSpeedZ = w.speed_z;
        s.windDataTime = now;
        break;
    }
    case MAVLINK_MSG_ID_EKF_STATUS_REPORT: {
        mavlink_ekf_status_report_t e;
        mavlink_msg_ekf_status_report_decode(&m, &e);
        s.ekfFlags = e.flags;
        // Largest of the variances Mission Planner grades (airspeed left out)
        s.ekfVariance = std::max({0.0f, e.velocity_variance, e.pos_horiz_variance, e.pos_vert_variance,
                                  e.compass_variance, e.terrain_alt_variance});
        s.ekfCompassVariance = e.compass_variance;
        s.ekfDataTime = now;
        break;
    }
    case MAVLINK_MSG_ID_VIBRATION: {
        mavlink_vibration_t v;
        mavlink_msg_vibration_decode(&m, &v);
        s.vibX = v.vibration_x;
        s.vibY = v.vibration_y;
        s.vibZ = v.vibration_z;
        s.vibClip0 = v.clipping_0;
        s.vibClip1 = v.clipping_1;
        s.vibClip2 = v.clipping_2;
        s.vibHistory.push_back({s.vibX, s.vibY, s.vibZ, now});
        if (s.vibHistory.size() > kVibHistory) s.vibHistory.erase(s.vibHistory.begin());
        break;
    }
    case MAVLINK_MSG_ID_GNSS_INTEGRITY: {
        mavlink_gnss_integrity_t g;
        mavlink_msg_gnss_integrity_decode(&m, &g);
        s.gnssJamming = g.jamming_state;
        s.gnssSpoofing = g.spoofing_state;
        s.gnssIntegrityTime = now;
        break;
    }
    default: break;
    }
}

/// Command ACKs, named values, status texts, radio RSSI, compass calibration.
void StateMapper::reports(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    switch (m.msgid) {
    case MAVLINK_MSG_ID_COMMAND_ACK: {
        mavlink_command_ack_t a;
        mavlink_msg_command_ack_decode(&m, &a);
        s.lastAckCommand = a.command;
        s.lastAckResult = a.result;
        // No toast for the internal polling commands (REQUEST_MESSAGE, SET_MESSAGE_INTERVAL, CAN_FORWARD)
        if (a.command != MAV_CMD_REQUEST_MESSAGE && a.command != MAV_CMD_SET_MESSAGE_INTERVAL && a.command != MAV_CMD_CAN_FORWARD && m_hooks.commandAck)
            m_hooks.commandAck(a.command, a.result);
        break;
    }
    case MAVLINK_MSG_ID_NAMED_VALUE_FLOAT: {
        mavlink_named_value_float_t n;
        mavlink_msg_named_value_float_decode(&m, &n);
        const QString name = mav::fieldString(n.name, 10).trimmed();
        if (name == "AppWndDir"_L1) {
            s.appWindDir = n.value;
            s.appWindTime = now;
        } else if (name == "AppWndSpd"_L1) {
            s.appWindSpeed = n.value;
        }
        break;
    }
    case MAVLINK_MSG_ID_DEBUG_VECT: {
        mavlink_debug_vect_t d;
        mavlink_msg_debug_vect_decode(&m, &d);
        if (mav::fieldString(d.name, 10) == QLatin1String(dji::kEkfDiff)) s.ekfDiff = {d.x, d.y, d.z, now};
        break;
    }
    case MAVLINK_MSG_ID_STATUSTEXT: {
        mavlink_statustext_t t;
        mavlink_msg_statustext_decode(&m, &t);
        s.statusText = mav::fieldString(t.text, 50);
        s.statusSeverity = t.severity;
        s.statusTextTime = now;
        // ArduPilot says "PreArm: <check>" for what fails; some firmwares say when all is well
        if (s.statusText.startsWith("PreArm"_L1, Qt::CaseInsensitive)) {
            // (whole words: "PreArm: Compass not calibrated" has a "pass" in it)
            static const QRegularExpression passed(u"\\b(good|ok|pass|passed)\\b"_s, QRegularExpression::CaseInsensitiveOption);
            const bool good = passed.match(s.statusText).hasMatch();
            s.preArmReport = good ? VehicleState::PreArm::Passed : VehicleState::PreArm::Failed;
            s.preArmText = s.statusText;
        }
        if (m_hooks.statusText) m_hooks.statusText(t.severity, s.statusText);
        break;
    }
    case MAVLINK_MSG_ID_RADIO_STATUS: {
        mavlink_radio_status_t r;
        mavlink_msg_radio_status_decode(&m, &r);
        // 0-254 are valid RSSI counts; 255 = invalid / unknown
        s.rssi = r.rssi < 255 ? std::optional<int>(r.rssi) : std::nullopt;
        s.remRssi = r.remrssi < 255 ? std::optional<int>(r.remrssi) : std::nullopt;
        break;
    }
    case MAVLINK_MSG_ID_AUTOPILOT_VERSION: {
        mavlink_autopilot_version_t v;
        mavlink_msg_autopilot_version_decode(&m, &v);
        if (m.compid == 1 && v.flight_sw_version) s.firmwareVersion = modes::firmwareVersion(v.flight_sw_version);
        if (v.vendor_id == dji::kVendorId && ecosystemOf(s).id == Ecosystem::Id::Dji) s.modelName = dji::aircraftName(v.product_id);
        break;
    }
    case MAVLINK_MSG_ID_MAG_CAL_PROGRESS: s.magCalTime = now; break;
    case MAVLINK_MSG_ID_MAG_CAL_REPORT: s.magCalTime = 0; break;
    default: break;
    }
}

void StateMapper::heartbeat(const mavlink_message_t &m, VehicleState &s)
{
    mavlink_heartbeat_t hb;
    mavlink_msg_heartbeat_decode(&m, &hb);
    s.baseMode = hb.base_mode;
    s.customMode = hb.custom_mode;
    s.autopilotType = hb.autopilot;
    s.vehicleType = hb.type;
    s.armed = (hb.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0;
    s.systemStatus = hb.system_status;
    s.flightModeNum = hb.custom_mode;
    s.flightMode = modes::name(hb.custom_mode, hb.type, s.connectionType);
}

void StateMapper::sysStatus(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    mavlink_sys_status_t st;
    mavlink_msg_sys_status_decode(&m, &st);
    if (st.voltage_battery != UINT16_MAX) s.batteryVoltage = st.voltage_battery / 1000.0;
    if (st.current_battery >= 0) s.batteryCurrent = st.current_battery / 100.0;
    batteryCells(s);
    const int rawPct = st.battery_remaining;
    if (rawPct < 0 || rawPct > 100) {
        // No percentage from the vehicle: from the voltage, between the cells' empty and full
        const double v = s.batteryVoltage;
        const int n = s.batteryCells;
        double lo = m_cellEmpty, hi = m_cellFull;
        if (!(hi > lo)) { lo = kCellEmptyV; hi = kCellFullV; }
        s.batteryRemaining = n > 0 && v >= kNoPackV ? std::clamp(int(std::lround((v / n - lo) / (hi - lo) * 100)), 0, 100) : -1;
    } else {
        s.batteryRemaining = rawPct;
    }
    s.linkQuality = std::clamp(100.0 - st.drop_rate_comm / 100.0, 0.0, 100.0);
    s.sensorsPresent = st.onboard_control_sensors_present;
    s.sensorsEnabled = st.onboard_control_sensors_enabled;
    s.sensorsHealth = st.onboard_control_sensors_health;
    s.sysStatusTime = now;
}

void StateMapper::firstFix(VehicleState &s)
{
    if (origin().fix(s.lat, s.lon)) {
        s.sceneOrigin = origin().origin();
        s.sceneOriginEpoch = origin().epoch();
        if (!s.homeLat && s.mode != "REPLAY"_L1 && m_hooks.rememberLastHome) m_hooks.rememberLastHome(s.lat, s.lon);
    }
}

void StateMapper::gpsRaw(const MavMessage &mm, VehicleState &s, std::int64_t now)
{
    // GPS_RAW_INT is the first receiver, GPS2_RAW the second: the better one heard lately is shown
    const int rx = m_gps.feed(mm.msg, now);
    if (rx < 0 || m_gps.best(now) != rx) return;
    const GpsReading &g = m_gps.at(rx);
    s.gpsReceiver = rx + 1;
    s.gpsFix = g.fix;
    s.gpsDataTime = now;
    s.gpsNumSat = g.sats;
    s.gpsHdop = g.hdop;
    s.gpsVdop = g.vdop;
    s.gpsSeparation = g.fix >= 3 && g.altEllipsoidMm ? std::optional((g.altEllipsoidMm - g.altMm) / 1000.0) : std::nullopt;

    // Raw GPS fills position / velocity only while no GLOBAL_POSITION_INT arrived recently
    if (now - m_lastGlobalPosTs <= kGlobalPosStaleMs) return;
    if (m_relNav.isRelative()) return;
    // Reject boot-time nulls on the exact raw integers
    if (g.lat != 0 && g.lon != 0) {
        s.lat = g.lat / 1e7;
        s.lon = g.lon / 1e7;
        if (g.fix >= 2) {
            s.hasPosition = true;
            firstFix(s);
        }
    }
    if (!mm.synthetic) s.rawAlt = g.altMm / 1000.0;
    if (g.vel != UINT16_MAX) s.gs = g.vel / 100.0;
    if (g.cog != UINT16_MAX) s.track = (g.cog / 100.0) * kDeg;
}

namespace {
VehicleState::BatteryPack &packOf(VehicleState &s, int id)
{
    auto it = std::find_if(s.batteries.begin(), s.batteries.end(), [id](const auto &b) { return b.id >= id; });
    if (it == s.batteries.end() || it->id != id) {
        it = s.batteries.insert(it, VehicleState::BatteryPack());
        it->id = id;
    }
    return *it;
}
} // namespace

void StateMapper::batteryStatus(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    // Cell voltages of the first battery. ArduPilot puts the whole pack in the first
    // slot when it measures no cells, so a single value says nothing about the count
    mavlink_battery_status_t b;
    mavlink_msg_battery_status_decode(&m, &b);
    std::vector<double> volts;
    // By index: GCC and clang bind no reference to the arrays of a packed struct
    for (std::size_t i = 0; i < std::size(b.voltages); ++i)
        if (b.voltages[i] != UINT16_MAX && b.voltages[i] > 0) volts.push_back(b.voltages[i] / 1000.0);
    for (std::size_t i = 0; i < std::size(b.voltages_ext); ++i)
        if (b.voltages_ext[i] > 0) volts.push_back(b.voltages_ext[i] / 1000.0);   // extension: 0 = no cell
    // A pack over 65 V takes two slots: those are no cells either
    const int n = std::any_of(volts.begin(), volts.end(), [](double v) { return v > kCellMostV; }) ? 1 : int(volts.size());

    VehicleState::BatteryPack &pack = packOf(s, b.id);
    pack.time = now;
    pack.voltage = std::accumulate(volts.begin(), volts.end(), 0.0);
    pack.current = b.current_battery >= 0 ? std::optional<double>(b.current_battery / 100.0) : std::nullopt;
    pack.temperature = b.temperature != INT16_MAX ? std::optional<double>(b.temperature / 100.0) : std::nullopt;
    pack.consumedMah = b.current_consumed;
    pack.remaining = b.battery_remaining;
    pack.secondsLeft = b.time_remaining;
    pack.cells = n >= 2 ? volts : std::vector<double>();
    if (n >= 2) pack.cellCount = n;

    if (b.id != 0) return;
    if (n >= 2) {
        m_vehicleCells = n;
        batteryCells(s);
    }
}

void StateMapper::batteryInfo(const mavlink_message_t &m, VehicleState &s)
{
    mavlink_smart_battery_info_t b;
    mavlink_msg_smart_battery_info_decode(&m, &b);
    VehicleState::BatteryPack &pack = packOf(s, b.id);
    if (b.capacity_full > 0) pack.capacityMah = b.capacity_full;
    else if (b.capacity_full_specification > 0) pack.capacityMah = b.capacity_full_specification;
    if (b.cycle_count != UINT16_MAX) pack.cycles = b.cycle_count;
    if (!b.cells_in_series) return;
    pack.cellCount = b.cells_in_series;
    if (b.id != 0) return;
    m_vehicleCells = b.cells_in_series;
    batteryCells(s);
}

/// The gimbal and the camera on it.
void StateMapper::camera(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    const auto wrap = [](double a) { return std::remainder(a, 2 * kPi); };
    const auto set = [&](double roll, double pitch, double yaw, bool fromNose) {
        if (!std::isfinite(roll) || !std::isfinite(pitch) || !std::isfinite(yaw)) return;
        s.gimbal.roll = wrap(roll);
        s.gimbal.pitch = wrap(pitch);
        s.gimbal.yaw = wrap(fromNose ? yaw + s.yaw : yaw);
        s.gimbal.yawBody = wrap(fromNose ? yaw : yaw - s.yaw);
        s.gimbal.time = now;
    };
    const bool newer = m_gimbalDeviceTime && now - m_gimbalDeviceTime < VehicleState::kGimbalStaleMs;
    switch (m.msgid) {
    case MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS: {
        mavlink_gimbal_device_attitude_status_t g;
        mavlink_msg_gimbal_device_attitude_status_decode(&m, &g);
        if (g.gimbal_device_id > 1 && g.gimbal_device_id <= 6) break;   // the first one
        const double w = g.q[0], x = g.q[1], y = g.q[2], z = g.q[3];
        if (!(w * w + x * x + y * y + z * z > 0.5)) break;              // NaN or zeros: no attitude
        // The frame flags came later than the message: without them the yaw lock says it
        const bool earth = (g.flags & GIMBAL_DEVICE_FLAGS_YAW_IN_EARTH_FRAME)
                           || (!(g.flags & GIMBAL_DEVICE_FLAGS_YAW_IN_VEHICLE_FRAME) && (g.flags & GIMBAL_DEVICE_FLAGS_YAW_LOCK));
        m_gimbalDeviceTime = now;
        s.gimbal.pitchAtLimit = (g.failure_flags & GIMBAL_DEVICE_ERROR_FLAGS_AT_PITCH_LIMIT) != 0;
        s.gimbal.yawAtLimit = (g.failure_flags & GIMBAL_DEVICE_ERROR_FLAGS_AT_YAW_LIMIT) != 0;
        const double sinPitch = std::clamp(2 * (w * y - z * x), -1.0, 1.0);
        if (std::abs(sinPitch) > 0.9999) {
            // Straight down (or up), where a camera often looks: roll and yaw turn about the same
            // axis and the usual formulas give neither. All of it is yaw
            set(0, std::copysign(kPi / 2, sinPitch), std::atan2(2 * (w * z - x * y), 1 - 2 * (x * x + z * z)), !earth);
            break;
        }
        set(std::atan2(2 * (w * x + y * z), 1 - 2 * (x * x + y * y)), std::asin(sinPitch),
            std::atan2(2 * (w * z + x * y), 1 - 2 * (y * y + z * z)), !earth);
        break;
    }
    case MAVLINK_MSG_ID_GIMBAL_MANAGER_INFORMATION: {
        mavlink_gimbal_manager_information_t g;
        mavlink_msg_gimbal_manager_information_decode(&m, &g);
        if (g.gimbal_device_id > 1 && g.gimbal_device_id <= 6) break;
        s.gimbalLimits = VehicleState::GimbalLimits{g.pitch_min, g.pitch_max, g.yaw_min, g.yaw_max};
        break;
    }
    case MAVLINK_MSG_ID_MOUNT_ORIENTATION: {
        if (newer) break;
        mavlink_mount_orientation_t o;
        mavlink_msg_mount_orientation_decode(&m, &o);
        // yaw from the nose, NaN where only the one from the north is known
        const bool fromNose = std::isfinite(o.yaw);
        set(o.roll * kDeg, o.pitch * kDeg, (fromNose ? o.yaw : o.yaw_absolute) * kDeg, fromNose);
        break;
    }
    case MAVLINK_MSG_ID_MOUNT_STATUS: {
        if (newer) break;
        mavlink_mount_status_t o;
        mavlink_msg_mount_status_decode(&m, &o);
        set(o.pointing_b / 100.0 * kDeg, o.pointing_a / 100.0 * kDeg, o.pointing_c / 100.0 * kDeg, true);
        break;
    }
    case MAVLINK_MSG_ID_CAMERA_FOV_STATUS: {
        mavlink_camera_fov_status_t c;
        mavlink_msg_camera_fov_status_decode(&m, &c);
        if (!(c.hfov > 0.5f && c.hfov < 175)) break;   // not known, or an ArduPilot without CAM1_HFOV
        s.cameraHfov = c.hfov;
        s.cameraVfov = c.vfov > 0.5f && c.vfov < 175 ? c.vfov : 0;
        s.cameraFovTime = now;
        s.cameraId = c.camera_device_id;
        break;
    }
    case MAVLINK_MSG_ID_CAMERA_SETTINGS: {
        mavlink_camera_settings_t c;
        mavlink_msg_camera_settings_decode(&m, &c);
        if (ecosystemOf(s).zoomInTimes && c.zoomLevel >= 1 && c.zoomLevel < 200) s.cameraZoom = c.zoomLevel;
        break;
    }
    default: break;
    }
}

void StateMapper::batteryCells(VehicleState &s)
{
    // The count set in SYS CONFIG, else the cells the vehicle measures, else from the pack
    // voltage: the highest since the link opened (it only falls in flight) over the most a
    // cell holds, rounded up
    const double v = s.batteryVoltage;
    if (v >= kNoPackV) m_detectedCells = std::max(m_detectedCells, int(std::ceil(v / kCellMaxV)));
    s.batteryCellsSource = m_fixedCells > 0 ? 2 : m_vehicleCells > 0 ? 1 : 0;
    s.batteryCells = m_fixedCells > 0 ? m_fixedCells : m_vehicleCells > 0 ? m_vehicleCells : m_detectedCells;
}

void StateMapper::setBatteryGauge(double cellEmpty, double cellFull, int cells)
{
    m_cellEmpty = cellEmpty;
    m_cellFull = cellFull;
    m_fixedCells = std::max(0, cells);
}

void StateMapper::newVehicle()
{
    m_gps.reset();
    m_vehicleCells = m_detectedCells = 0;
    m_gimbalDeviceTime = 0;
    m_takeoff.reset();
    m_takeoffGround.reset();
}

void StateMapper::scaledImu(const mavlink_message_t &m, VehicleState &s, bool primary, std::int64_t now)
{
    int16_t xacc, yacc, zacc;
    switch (m.msgid) {
    case MAVLINK_MSG_ID_RAW_IMU: {
        mavlink_raw_imu_t r;
        mavlink_msg_raw_imu_decode(&m, &r);
        xacc = r.xacc; yacc = r.yacc; zacc = r.zacc;
        break;
    }
    case MAVLINK_MSG_ID_SCALED_IMU2: {
        mavlink_scaled_imu2_t r;
        mavlink_msg_scaled_imu2_decode(&m, &r);
        xacc = r.xacc; yacc = r.yacc; zacc = r.zacc;
        break;
    }
    case MAVLINK_MSG_ID_SCALED_IMU3: {
        mavlink_scaled_imu3_t r;
        mavlink_msg_scaled_imu3_decode(&m, &r);
        xacc = r.xacc; yacc = r.yacc; zacc = r.zacc;
        break;
    }
    default: {
        mavlink_scaled_imu_t r;
        mavlink_msg_scaled_imu_decode(&m, &r);
        xacc = r.xacc; yacc = r.yacc; zacc = r.zacc;
        break;
    }
    }
    if (primary) {
        m_imuPrimaryActive = true;
        m_imuPrimaryLastTime = now;
    } else if (m_imuPrimaryActive && now - m_imuPrimaryLastTime < 3000) {
        return;   // primary is active, skip IMU2/3
    }
    // mG -> m/s^2
    s.ax = xacc / 1000.0 * 9.81;
    s.ay = yacc / 1000.0 * 9.81;
    s.az = zacc / 1000.0 * 9.81;
}

void StateMapper::attitude(const MavMessage &mm, VehicleState &s, std::int64_t now)
{
    mavlink_attitude_t a;
    mavlink_msg_attitude_decode(&mm.msg, &a);
    if (!std::isfinite(a.roll) || !std::isfinite(a.pitch) || !std::isfinite(a.yaw)) return;
    s.roll = a.roll;
    s.pitch = a.pitch;
    s.yaw = a.yaw;
    s.attTime = now;
    // time_boot_ms 0: the source does not report the vehicle clock
    s.attBootMs = a.time_boot_ms ? std::optional<std::uint32_t>(a.time_boot_ms) : std::nullopt;
    if (!mm.synthetic) {
        s.rollRate = a.rollspeed;
        s.pitchRate = a.pitchspeed;
        s.yawRate = a.yawspeed;
    }
    computeAeroAngles(s, now);
}

void StateMapper::globalPositionInt(const MavMessage &mm, VehicleState &s, std::int64_t now)
{
    mavlink_global_position_int_t g;
    mavlink_msg_global_position_int_decode(&mm.msg, &g);
    m_lastGlobalPosTs = now;
    s.posTime = now;
    s.posBootMs = g.time_boot_ms ? std::optional<std::uint32_t>(g.time_boot_ms) : std::nullopt;

    if (!m_relNav.isRelative()) {
        if (g.lat != 0 && g.lon != 0) {
            s.lat = g.lat / 1e7;
            s.lon = g.lon / 1e7;
            s.hasPosition = true;
            firstFix(s);
        }
        // A sub reports its depth below the surface it started on
        if (modes::isSubType(s.vehicleType) && s.subSurfaceAlt && !mm.synthetic)
            s.rawAlt = *s.subSurfaceAlt + g.relative_alt / 1000.0;
        else if (ecosystemOf(s).heightFromTakeoff)
            s.rawAlt = heightOnElevation(s, g.relative_alt / 1000.0, g.alt / 1000.0);
        else
            s.rawAlt = g.alt / 1000.0;
    }
    s.vs = -g.vz / 100.0;
    s.vn = g.vx / 100.0;
    s.ve = g.vy / 100.0;
    s.vd = g.vz / 100.0;
    // Ground speed from the EKF horizontal velocity: the authoritative source
    const double vh = std::hypot(s.vn, s.ve);
    s.gs = vh;
    s.gamma = std::atan2(-s.vd, vh);
    s.track = std::atan2(s.ve, s.vn);
    computeAeroAngles(s, now);
}

double StateMapper::heightOnElevation(VehicleState &s, double relative, double reported)
{
    // DJI measures the height above the take-off point well; what it says that point is above the
    // sea can be tens of metres off, and the drone would fly under the terrain drawn here. So the
    // point stands on the elevation data: where the drone is with its motors off, else (connected in
    // flight) its home
    std::optional<LatLon> at;
    if (!s.armed && s.lat != 0 && std::abs(relative) < 3) at = LatLon{s.lat, s.lon};
    else if (!m_takeoff && s.homeLat && s.homeLon) at = LatLon{*s.homeLat, *s.homeLon};
    if (at && (!m_takeoff || std::abs(at->lat - m_takeoff->lat) > 2e-5 || std::abs(at->lon - m_takeoff->lon) > 2e-5)) {
        m_takeoff = at;
        m_takeoffGround.reset();
    }
    if (m_takeoff && !m_takeoffGround && m_hooks.surface) {
        m_takeoffGround = m_hooks.surface(m_takeoff->lat, m_takeoff->lon);
        if (m_takeoffGround)
            LOG_I("vehicle") << "take-off point at" << qRound(*m_takeoffGround) << "m on the elevation data";
    }
    if (!m_takeoffGround) return reported;
    s.homeAlt = *m_takeoffGround;
    return *m_takeoffGround + relative;
}

void StateMapper::computeAeroAngles(VehicleState &s, std::int64_t now)
{
    double vn = s.vn, ve = s.ve, vd = s.vd;
    if (s.windDataTime > 0 && now - s.windDataTime < 5000) {
        // windDir is where the wind comes FROM; the air mass moves the other way
        const double from = s.windDir * kDeg;
        vn -= -std::cos(from) * s.windSpeed;
        ve -= -std::sin(from) * s.windSpeed;
        vd -= s.windSpeedZ;
    }
    const double cr = std::cos(s.roll), sr = std::sin(s.roll);
    const double cp = std::cos(s.pitch), sp = std::sin(s.pitch);
    const double cy = std::cos(s.yaw), sy = std::sin(s.yaw);
    const double vbx = cp * cy * vn + cp * sy * ve - sp * vd;
    const double vby = (sr * sp * cy - cr * sy) * vn + (sr * sp * sy + cr * cy) * ve + sr * cp * vd;
    const double vbz = (cr * sp * cy + sr * sy) * vn + (cr * sp * sy - sr * cy) * ve + cr * cp * vd;
    if (std::abs(vbx) > 0.5) {
        s.aoa = std::atan2(vbz, vbx);
        s.ssa = std::atan2(vby, vbx);
    } else {
        s.aoa = s.ssa = 0;
    }
}

void StateMapper::vfrHud(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    mavlink_vfr_hud_t v;
    mavlink_msg_vfr_hud_decode(&m, &v);
    s.as = v.airspeed;   // the only airspeed source
    if (now - m_lastGlobalPosTs > kGlobalPosStaleMs) {
        s.gs = v.groundspeed;
        s.vs = v.climb;
    }
}

void StateMapper::homePosition(const mavlink_message_t &m, VehicleState &s)
{
    mavlink_home_position_t h;
    mavlink_msg_home_position_decode(&m, &h);
    const double lat = h.latitude / 1e7, lon = h.longitude / 1e7;
    if (std::abs(lat) > 90 || std::abs(lon) > 180) return;
    if (std::abs(lat) < 0.01 && std::abs(lon) < 0.01) return;   // home not set yet
    if (m_relNav.isRelative()) return;                           // home is the zero of the local frame
    s.homeLat = lat;
    s.homeLon = lon;
    s.homeAlt = m_takeoffGround ? *m_takeoffGround : h.altitude / 1000.0;   // heightOnElevation()
    if (m_sharedOrigin) {
        // Shared multi-vehicle scene origin: only move if awaiting first fix or far away (>50 km),
        // preventing terrain chunk rebuilds when two vehicles have homes a few km apart.
        if (haversine(origin().origin().lat, origin().origin().lon, lat, lon) >= m_homeKeepMeters)
            origin().home(lat, lon);
        else
            origin().fix(lat, lon);
    } else {
        origin().home(lat, lon);
    }
    s.sceneOrigin = origin().origin();
    s.sceneOriginEpoch = origin().epoch();
    if (s.mode != "REPLAY"_L1 && m_hooks.rememberLastHome) m_hooks.rememberLastHome(lat, lon);
}

void StateMapper::adsbVehicle(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    if (!s.adsbEnabled) return;
    mavlink_adsb_vehicle_t a;
    mavlink_msg_adsb_vehicle_decode(&m, &a);
    TrafficEntry e;
    e.icao24 = QString::number(a.ICAO_address, 16).rightJustified(6, '0'_L1);
    e.callsign = mav::fieldString(a.callsign, 9).trimmed();
    e.lat = a.lat / 1e7;
    e.lon = a.lon / 1e7;
    e.alt = a.altitude / 1000.0;
    // A GNSS altitude in ADS-B is above the ellipsoid; the vehicles here are above sea level
    if (a.altitude_type == ADSB_ALTITUDE_TYPE_GEOMETRIC)
        if (const double n = geoid::undulation(e.lat, e.lon); std::isfinite(n)) e.alt -= n;
    e.velocity = a.hor_velocity / 100.0;
    e.heading = a.heading / 100.0;
    e.vertRate = a.ver_velocity / 100.0;
    if (std::abs(e.lat) < 0.01 && std::abs(e.lon) < 0.01) return;
    e.ts = now;
    // tslc: seconds since the receiver last heard this aircraft
    e.posTs = a.tslc > 0 && a.tslc < 60 ? now - std::int64_t(a.tslc) * 1000 : now;
    mergeTraffic(s.traffic, e);
}

void StateMapper::cellInfo(const mavlink_message_t &m, VehicleState &s, std::int64_t now)
{
    mavlink_corv_cell_info_t c;
    mavlink_msg_corv_cell_info_decode(&m, &c);
    static const char *states[] = {"?", "SEARCH", "LIMITED", "CAMPED", "CONNECTED"};
    auto dbm = [](int v) { return v != 32767 ? std::optional<int>(v) : std::nullopt; };
    auto db = [](int v) { return v != 127 ? std::optional<int>(v) : std::nullopt; };
    const CellInfo prev = s.cell;
    CellInfo n;
    n.valid = true;
    n.eci = c.eci;
    n.enb = c.eci / 256;
    n.sector = c.eci & 255;
    n.mcc = c.mcc;
    n.mnc = c.mnc;
    n.tac = c.tac;
    n.pci = c.pci;
    n.earfcn = c.earfcn;
    n.band = c.band;
    n.state = QString::fromLatin1(c.state < 5 ? states[c.state] : "?");
    n.rsrp = dbm(c.rsrp);
    n.rssi = dbm(c.rssi);
    n.rsrq = db(c.rsrq);
    n.sinr = db(c.sinr);
    for (int i = 0; i < 4; ++i) {
        if (c.nb_pci[i] == 65535) continue;
        n.nb.push_back({c.nb_pci[i], c.nb_earfcn[i], dbm(c.nb_rsrp[i])});
    }
    const bool changed = prev.valid && prev.eci && c.eci && prev.eci != c.eci;
    // SINR jumps by 10 dB between readings: the link colour follows an average
    if (!n.sinr) n.sinrAvg = prev.valid ? prev.sinrAvg : std::nullopt;
    else n.sinrAvg = prev.valid && prev.sinrAvg ? *prev.sinrAvg * 0.7 + *n.sinr * 0.3 : double(*n.sinr);
    if (changed)
        LOG_I("cell") << u"cell change: eNB %1/%2 PCI %3 -> eNB %4/%5 PCI %6"_s
                             .arg(prev.enb).arg(prev.sector).arg(prev.pci).arg(n.enb).arg(n.sector).arg(n.pci);
    n.handovers = c.handovers;
    n.neighbours = c.n_neighbours;
    n.receivedAt = now;
    n.changedAt = changed ? now : prev.changedAt;
    s.cell = n;
}

void StateMapper::finish(VehicleState &s, std::int64_t now)
{
    m_relNav.apply(s, now);
    if (s.relativeMode) s.hasPosition = true;
    s.sceneOrigin = origin().origin();
    s.sceneOriginEpoch = origin().epoch();
    subSurface(s, now);
}

/// The surface a sub's depth is measured from (updateSubSurface of main.js): ArduSub
/// puts its origin, on the surface, at 0 m. It is the lake or the sea at home, else the
/// ground there (a quarry the elevation data does not flatten). Again when home moves.
void StateMapper::subSurface(VehicleState &s, std::int64_t now)
{
    if (!modes::isSubType(s.vehicleType) || m_relNav.isRelative() || !m_hooks.surface) {
        s.subSurfaceAlt.reset();
        m_subSurfaceKey.clear();
        return;
    }
    const double lat = s.homeLat.value_or(s.lat), lon = s.homeLon.value_or(s.lon);
    if (lat == 0 && lon == 0) return;
    const QString key = QString::number(lat, 'f', 6) + ','_L1 + QString::number(lon, 'f', 6);
    if (key == m_subSurfaceKey && s.subSurfaceAlt) return;
    if (now - m_subSurfaceTried < 250) return;   // the tile is being read
    m_subSurfaceTried = now;
    if (const auto level = m_hooks.surface(lat, lon)) {
        s.subSurfaceAlt = *level;
        m_subSurfaceKey = key;
    }
}

void StateMapper::resetTelemetry(VehicleState &s)
{
    VehicleState fresh;
    // Keep connection, preferences and the origin
    fresh.mode = s.mode;
    fresh.connected = s.connected;
    fresh.connectionType = s.connectionType;
    fresh.linkType = s.linkType;
    fresh.adsbEnabled = s.adsbEnabled;
    fresh.sceneOrigin = s.sceneOrigin;
    fresh.sceneOriginEpoch = s.sceneOriginEpoch;
    fresh.lat = s.sceneOrigin.lat;
    fresh.lon = s.sceneOrigin.lon;
    s = fresh;
    m_lastGlobalPosTs = 0;
    m_imuPrimaryActive = false;
    m_subSurfaceKey.clear();
    newVehicle();
}

} // namespace corv
