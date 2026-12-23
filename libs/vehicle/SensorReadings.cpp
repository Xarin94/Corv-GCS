#include "vehicle/SensorReadings.h"

#include "link/dji/DjiNames.h"
#include "vehicle/FlightModes.h"
#include "vehicle/GpsReceivers.h"

#include <QStringList>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr double kRad2Deg = 180 / M_PI, kG = 9.80665;
constexpr double kHdopCaution = 2, kVibeCaution = 30, kVibeWarning = 60;
constexpr int kMaxOthers = 40;

using Row = SensorReadings::Row;
using Card = SensorReadings::Card;
using Axes = std::array<double, 3>;

QString num(double v, int digits) { return QString::number(v, 'f', digits); }
QString axes(const Axes &v, int digits) { return u"%1 %2 %3"_s.arg(v[0], 7, 'f', digits).arg(v[1], 7, 'f', digits).arg(v[2], 7, 'f', digits); }
double norm(const Axes &v) { return std::hypot(v[0], v[1], v[2]); }

/// The number after a name, only when there are more than one of them.
QString nth(const QString &name, int i, qsizetype of) { return of > 1 ? u"%1 %2"_s.arg(name).arg(i) : name; }

/// The ESC telemetry messages, four motors each: one layout for all.
constexpr std::pair<uint32_t, int> kEsc[] = {{11030, 1}, {11031, 5}, {11032, 9}, {11040, 13}, {11041, 17}, {11042, 21}, {11043, 25}, {11044, 29}};

/// Names that have a place of their own.
bool placed(const QString &name)
{
    for (const char *n : {dji::kEkfDiff, dji::kEkfGyroBias, dji::kEkfAccelBias, dji::kEkfGround, dji::kGnssJam, dji::kGnssSignal})
        if (name == QLatin1String(n)) return true;
    return false;
}

QString direction(int orientation)
{
    switch (orientation) {
    case MAV_SENSOR_ROTATION_NONE: return u"FORWARD"_s;
    case MAV_SENSOR_ROTATION_YAW_45: return u"FORWARD RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_90: return u"RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_135: return u"BACK RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_180: return u"BACK"_s;
    case MAV_SENSOR_ROTATION_YAW_225: return u"BACK LEFT"_s;
    case MAV_SENSOR_ROTATION_YAW_270: return u"LEFT"_s;
    case MAV_SENSOR_ROTATION_YAW_315: return u"FORWARD LEFT"_s;
    case MAV_SENSOR_ROTATION_PITCH_90: return u"UP"_s;
    case MAV_SENSOR_ROTATION_PITCH_270: return u"DOWN"_s;
    default: return u"DISTANCE"_s;
    }
}

template <std::size_t N>
QString nameOf(const mavlink_message_t &m, uint16_t (*get)(const mavlink_message_t *, char *))
{
    char n[N] = {};
    get(&m, n);
    return mav::fieldString(n, int(N)).trimmed();
}

/// Which one of its kind a message is about.
QString instance(const mavlink_message_t &m)
{
    switch (m.msgid) {
    case MAVLINK_MSG_ID_HIGHRES_IMU: return QString::number(mavlink_msg_highres_imu_get_id(&m));
    case MAVLINK_MSG_ID_AIRSPEED: return QString::number(mavlink_msg_airspeed_get_id(&m));
    case MAVLINK_MSG_ID_DISTANCE_SENSOR:
        return u"%1/%2"_s.arg(mavlink_msg_distance_sensor_get_orientation(&m), 3, 10, '0'_L1).arg(mavlink_msg_distance_sensor_get_id(&m));
    case MAVLINK_MSG_ID_OPTICAL_FLOW: return QString::number(mavlink_msg_optical_flow_get_sensor_id(&m));
    case MAVLINK_MSG_ID_OPTICAL_FLOW_RAD: return QString::number(mavlink_msg_optical_flow_rad_get_sensor_id(&m));
    case MAVLINK_MSG_ID_HYGROMETER_SENSOR: return QString::number(mavlink_msg_hygrometer_sensor_get_id(&m));
    case MAVLINK_MSG_ID_WATER_DEPTH: return QString::number(mavlink_msg_water_depth_get_id(&m));
    case MAVLINK_MSG_ID_BATTERY_STATUS: return QString::number(mavlink_msg_battery_status_get_id(&m));
    case MAVLINK_MSG_ID_MCU_STATUS: return QString::number(mavlink_msg_mcu_status_get_id(&m));
    case MAVLINK_MSG_ID_GNSS_INTEGRITY: return QString::number(mavlink_msg_gnss_integrity_get_id(&m));
    case MAVLINK_MSG_ID_NAMED_VALUE_FLOAT: return nameOf<MAVLINK_MSG_NAMED_VALUE_FLOAT_FIELD_NAME_LEN>(m, mavlink_msg_named_value_float_get_name);
    case MAVLINK_MSG_ID_NAMED_VALUE_INT: return nameOf<MAVLINK_MSG_NAMED_VALUE_INT_FIELD_NAME_LEN>(m, mavlink_msg_named_value_int_get_name);
    case MAVLINK_MSG_ID_DEBUG_VECT: return nameOf<MAVLINK_MSG_DEBUG_VECT_FIELD_NAME_LEN>(m, mavlink_msg_debug_vect_get_name);
    default: return {};
    }
}

struct Imu {
    Axes acc{}, gyro{}, mag{};   // m/s², °/s, µT
    std::optional<double> temp;
};

template <typename T>
Imu scaled(const T &r)
{
    Imu u;
    u.acc = {r.xacc / 1000.0 * kG, r.yacc / 1000.0 * kG, r.zacc / 1000.0 * kG};
    u.gyro = {r.xgyro / 1000.0 * kRad2Deg, r.ygyro / 1000.0 * kRad2Deg, r.zgyro / 1000.0 * kRad2Deg};
    u.mag = {r.xmag / 10.0, r.ymag / 10.0, r.zmag / 10.0};   // mGauss
    if (r.temperature) u.temp = r.temperature / 100.0;       // 0: not known
    return u;
}

struct Pressure {
    double abs = 0, diff = 0;   // hPa
    std::optional<double> temp;
};
} // namespace

// The messages not too old. all() decodes every instance of one kind.
struct SensorReadings::View {
    const SensorReadings &r;
    double now;
    Options opt;

    bool fresh(const Stored &s) const { return opt.hold || now - s.time < kStaleMs; }

    template <typename T>
    QList<T> all(uint32_t id, void (*decode)(const mavlink_message_t *, T *)) const
    {
        QList<T> out;
        for (auto it = r.m_last.lowerBound({id, QString()}); it != r.m_last.cend() && it.key().first == id; ++it) {
            if (!fresh(*it)) continue;
            T v;
            decode(&it->msg, &v);
            out << v;
        }
        return out;
    }
    template <typename T>
    std::optional<T> one(uint32_t id, void (*decode)(const mavlink_message_t *, T *)) const
    {
        const QList<T> l = all(id, decode);
        return l.isEmpty() ? std::nullopt : std::optional<T>(l.first());
    }
    std::optional<double> named(const char *name) const
    {
        const auto it = r.m_last.constFind({MAVLINK_MSG_ID_NAMED_VALUE_FLOAT, QString::fromLatin1(name)});
        if (it == r.m_last.cend() || !fresh(*it)) return std::nullopt;
        return double(mavlink_msg_named_value_float_get_value(&it->msg));
    }

    QMap<int, Imu> imus() const;
    QMap<int, Pressure> pressures() const;

    Card inertial() const;
    Card compass() const;
    Card barometer() const;
    Card airspeed() const;
    Card vibration() const;
    Card receiver() const;
    Card distance() const;
    Card air() const;
    Card power() const;
    Card motors() const;
    Card computer() const;
    Card others() const;
};

const QList<uint32_t> &SensorReadings::messages()
{
    static const QList<uint32_t> ids = [] {
        QList<uint32_t> l{MAVLINK_MSG_ID_RAW_IMU, MAVLINK_MSG_ID_SCALED_IMU, MAVLINK_MSG_ID_SCALED_IMU2, MAVLINK_MSG_ID_SCALED_IMU3,
                          MAVLINK_MSG_ID_HIGHRES_IMU, MAVLINK_MSG_ID_SCALED_PRESSURE, MAVLINK_MSG_ID_SCALED_PRESSURE2, MAVLINK_MSG_ID_SCALED_PRESSURE3,
                          MAVLINK_MSG_ID_AIRSPEED, MAVLINK_MSG_ID_AIRSPEED_AUTOCAL, MAVLINK_MSG_ID_VIBRATION, MAVLINK_MSG_ID_GPS_RAW_INT,
                          MAVLINK_MSG_ID_GPS2_RAW, MAVLINK_MSG_ID_GNSS_INTEGRITY, MAVLINK_MSG_ID_DISTANCE_SENSOR, MAVLINK_MSG_ID_RANGEFINDER,
                          MAVLINK_MSG_ID_OBSTACLE_DISTANCE, MAVLINK_MSG_ID_OPTICAL_FLOW, MAVLINK_MSG_ID_OPTICAL_FLOW_RAD, MAVLINK_MSG_ID_WIND,
                          MAVLINK_MSG_ID_WIND_COV, MAVLINK_MSG_ID_HYGROMETER_SENSOR, MAVLINK_MSG_ID_WATER_DEPTH, MAVLINK_MSG_ID_BATTERY_STATUS,
                          MAVLINK_MSG_ID_POWER_STATUS, MAVLINK_MSG_ID_HWSTATUS, MAVLINK_MSG_ID_GENERATOR_STATUS, MAVLINK_MSG_ID_RPM,
                          MAVLINK_MSG_ID_EFI_STATUS, MAVLINK_MSG_ID_SYS_STATUS, MAVLINK_MSG_ID_MCU_STATUS, MAVLINK_MSG_ID_MEMINFO,
                          MAVLINK_MSG_ID_NAMED_VALUE_FLOAT, MAVLINK_MSG_ID_NAMED_VALUE_INT, MAVLINK_MSG_ID_DEBUG_VECT};
        for (const auto &e : kEsc) l << e.first;
        return l;
    }();
    return ids;
}

void SensorReadings::ingest(const mavlink_message_t &msg, double now)
{
    if (!messages().contains(msg.msgid)) return;
    Stored s{msg, now};
    // MAVLink 2 cuts the zeros at the end and the CRC follows: put them back, or the single fields
    // read below (an instance 0, a short name) are made of it
    const std::size_t len = std::min<std::size_t>(msg.len, MAVLINK_MAX_PAYLOAD_LEN);
    std::memset(_MAV_PAYLOAD_NON_CONST(&s.msg) + len, 0, MAVLINK_MAX_PAYLOAD_LEN - len);
    m_last[{msg.msgid, instance(s.msg)}] = s;
}

bool SensorReadings::heard(uint32_t msgid, double now) const
{
    for (auto it = m_last.lowerBound({msgid, QString()}); it != m_last.cend() && it.key().first == msgid; ++it)
        if (now - it->time < kStaleMs) return true;
    return false;
}

QList<SensorReadings::Card> SensorReadings::cards(double now, Options opt) const
{
    const View v{*this, now, opt};
    QList<Card> out;
    for (const Card &c : {v.inertial(), v.compass(), v.barometer(), v.airspeed(), v.vibration(), v.receiver(), v.distance(), v.air(), v.power(),
                          v.motors(), v.computer(), v.others()})
        if (!c.rows.isEmpty()) out << c;
    return out;
}

// ── Inertial units, compasses, pressures ─────────────────────────────────

/// By number: RAW_IMU (or SCALED_IMU) is the first, HIGHRES_IMU numbers its own from 0.
QMap<int, Imu> SensorReadings::View::imus() const
{
    QMap<int, Imu> out;
    for (const auto &h : all(MAVLINK_MSG_ID_HIGHRES_IMU, mavlink_msg_highres_imu_decode)) {
        Imu u;
        u.acc = {h.xacc, h.yacc, h.zacc};
        u.gyro = {h.xgyro * kRad2Deg, h.ygyro * kRad2Deg, h.zgyro * kRad2Deg};
        u.mag = {h.xmag * 100.0, h.ymag * 100.0, h.zmag * 100.0};   // Gauss
        if (h.temperature != 0) u.temp = h.temperature;
        out[h.id + 1] = u;
    }
    if (const auto i = one(MAVLINK_MSG_ID_SCALED_IMU, mavlink_msg_scaled_imu_decode)) out[1] = scaled(*i);
    if (const auto i = one(MAVLINK_MSG_ID_RAW_IMU, mavlink_msg_raw_imu_decode)) out[1] = scaled(*i);
    if (const auto i = one(MAVLINK_MSG_ID_SCALED_IMU2, mavlink_msg_scaled_imu2_decode)) out[2] = scaled(*i);
    if (const auto i = one(MAVLINK_MSG_ID_SCALED_IMU3, mavlink_msg_scaled_imu3_decode)) out[3] = scaled(*i);
    return out;
}

QMap<int, Pressure> SensorReadings::View::pressures() const
{
    QMap<int, Pressure> out;
    for (const auto &h : all(MAVLINK_MSG_ID_HIGHRES_IMU, mavlink_msg_highres_imu_decode))
        if (h.abs_pressure > 0) out[h.id + 1] = {h.abs_pressure, h.diff_pressure, std::nullopt};
    const auto take = [&](int n, const auto &p) {
        if (p) out[n] = {p->press_abs, p->press_diff, p->temperature ? std::optional<double>(p->temperature / 100.0) : std::nullopt};
    };
    take(1, one(MAVLINK_MSG_ID_SCALED_PRESSURE, mavlink_msg_scaled_pressure_decode));
    take(2, one(MAVLINK_MSG_ID_SCALED_PRESSURE2, mavlink_msg_scaled_pressure2_decode));
    take(3, one(MAVLINK_MSG_ID_SCALED_PRESSURE3, mavlink_msg_scaled_pressure3_decode));
    return out;
}

Card SensorReadings::View::inertial() const
{
    Card c{u"INERTIAL UNITS"_s, u"X forward · Y right · Z down"_s, {}, u"TURN RATE °/s"_s, {}};
    const auto units = imus();
    for (auto it = units.cbegin(); it != units.cend(); ++it) {
        c.rows << Row{nth(u"ACC"_s, it.key(), units.size()), axes(it->acc, 2), u"m/s²"_s, {}}
               << Row{nth(u"GYRO"_s, it.key(), units.size()), axes(it->gyro, 1), u"°/s"_s, {}};
        if (it->temp) c.rows << Row{nth(u"TEMP"_s, it.key(), units.size()), num(*it->temp, 1), u"°C"_s, {}};
        if (!c.figure) c.figure = norm(it->gyro);
    }
    return c;
}

Card SensorReadings::View::compass() const
{
    Card c{u"COMPASS"_s, opt.smoothed ? u"raw, scale approximate · the Earth's field is 25 to 65 µT"_s : u"the Earth's field is 25 to 65 µT"_s,
           {}, u"FIELD µT"_s, {}};
    QMap<int, Axes> there;   // a unit without one has zeros
    const auto units = imus();
    for (auto it = units.cbegin(); it != units.cend(); ++it)
        if (norm(it->mag) > 0) there[it.key()] = it->mag;
    for (auto it = there.cbegin(); it != there.cend(); ++it) {
        c.rows << Row{nth(u"X Y Z"_s, it.key(), there.size()), axes(*it, 1), u"µT"_s, {}}
               << Row{nth(u"FIELD"_s, it.key(), there.size()), num(norm(*it), 1), u"µT"_s, {}};
        if (!c.figure) c.figure = norm(*it);
    }
    return c;
}

Card SensorReadings::View::barometer() const
{
    Card c{u"BAROMETER"_s, opt.smoothed ? u"worked back from the barometric altitude"_s : QString(), {}, u"PRESSURE hPa"_s, {}};
    const auto all = pressures();
    for (auto it = all.cbegin(); it != all.cend(); ++it) {
        if (!(it->abs > 0)) continue;
        c.rows << Row{nth(u"PRESSURE"_s, it.key(), all.size()), num(it->abs, 2), u"hPa"_s, {}};
        if (it->temp) c.rows << Row{nth(u"TEMP"_s, it.key(), all.size()), num(*it->temp, 1), u"°C"_s, {}};
        if (!c.figure) c.figure = it->abs;
    }
    return c;
}

Card SensorReadings::View::airspeed() const
{
    Card c{u"AIRSPEED SENSOR"_s, {}, {}, {}, {}};
    const auto sensors = all(MAVLINK_MSG_ID_AIRSPEED, mavlink_msg_airspeed_decode);
    for (const auto &a : sensors) {
        c.rows << Row{nth(u"AIRSPEED"_s, a.id + 1, sensors.size()), num(a.airspeed, 1), u"m/s"_s, {}};
        if (std::isfinite(a.raw_press)) c.rows << Row{nth(u"PRESSURE"_s, a.id + 1, sensors.size()), num(a.raw_press * 100, 1), u"Pa"_s, {}};
        if (a.temperature != INT16_MAX) c.rows << Row{nth(u"TEMP"_s, a.id + 1, sensors.size()), num(a.temperature / 100.0, 1), u"°C"_s, {}};
        if (!c.figure) {
            c.figure = a.airspeed;
            c.figureName = u"AIRSPEED m/s"_s;
        }
    }
    const auto press = pressures();
    for (auto it = press.cbegin(); sensors.isEmpty() && it != press.cend(); ++it) {
        if (it->diff == 0 || !std::isfinite(it->diff)) continue;   // no pitot
        c.rows << Row{nth(u"PRESSURE"_s, it.key(), press.size()), num(it->diff * 100, 1), u"Pa"_s, {}};
        if (!c.figure) {
            c.figure = it->diff * 100;
            c.figureName = u"PRESSURE Pa"_s;
        }
    }
    if (const auto a = one(MAVLINK_MSG_ID_AIRSPEED_AUTOCAL, mavlink_msg_airspeed_autocal_decode)) c.rows << Row{u"RATIO"_s, num(a->ratio, 2), {}, {}};
    return c;
}

Card SensorReadings::View::vibration() const
{
    Card c{u"VIBRATION"_s, opt.smoothed ? u"smoothed by the aircraft: 30 and 60 do not apply"_s : u"caution over 30, warning over 60"_s,
           {}, u"HIGHEST AXIS m/s²"_s, {}};
    const auto v = one(MAVLINK_MSG_ID_VIBRATION, mavlink_msg_vibration_decode);
    if (!v || !std::isfinite(v->vibration_x)) return c;
    const double x = v->vibration_x, y = v->vibration_y, z = v->vibration_z, most = std::max({x, y, z});
    c.rows << Row{u"X Y Z"_s, axes({x, y, z}, opt.smoothed ? 3 : 1), u"m/s²"_s,
                  opt.smoothed ? QString() : most > kVibeWarning ? u"critical"_s : most > kVibeCaution ? u"warning"_s : QString()};
    if (!opt.smoothed) c.rows << Row{u"CLIPPING"_s, u"%1 / %2 / %3"_s.arg(v->clipping_0).arg(v->clipping_1).arg(v->clipping_2), {}, {}};
    c.figure = most;
    return c;
}

// ── Satellite receivers ──────────────────────────────────────────────────

Card SensorReadings::View::receiver() const
{
    Card c{u"SATELLITE RECEIVER"_s, {}, {}, {}, {}};
    GpsReceivers rx;
    QList<int> there;
    for (const uint32_t id : {uint32_t(MAVLINK_MSG_ID_GPS_RAW_INT), uint32_t(MAVLINK_MSG_ID_GPS2_RAW)}) {
        const auto it = r.m_last.constFind({id, QString()});
        if (it != r.m_last.cend() && fresh(*it)) there << rx.feed(it->msg, 1);
    }
    // The first one is always reported, with "no GPS" where there is none
    if (there.size() == 2) there.removeIf([&](int i) { return rx.at(i).fix == 0 && rx.at(1 - i).fix > 0; });
    for (const int i : there) {
        const GpsReading &g = rx.at(i);
        const auto name = [&](const QString &n) { return nth(n, i + 1, there.size()); };
        c.rows << Row{name(u"FIX"_s), modes::gpsFixName(g.fix), {}, g.fix < 3 ? u"warning"_s : QString()}
               << Row{name(u"SATELLITES"_s), g.sats > 0 || g.fix < 2 ? QString::number(g.sats) : u"—"_s, {}, {}};
        if (g.hdop < 99) c.rows << Row{name(u"HDOP"_s), num(g.hdop, 2), {}, g.hdop > kHdopCaution ? u"warning"_s : QString()};
        if (g.vdop < 99) c.rows << Row{name(u"VDOP"_s), num(g.vdop, 2), {}, {}};
        if (g.hAcc > 0) c.rows << Row{name(u"ACCURACY H"_s), num(g.hAcc, 2), u"m"_s, {}};
        if (g.vAcc > 0) c.rows << Row{name(u"ACCURACY V"_s), num(g.vAcc, 2), u"m"_s, {}};
        if (g.velAcc > 0) c.rows << Row{name(u"SPEED ACCURACY"_s), num(g.velAcc, 2), u"m/s"_s, {}};
        if (c.figure) continue;
        if (g.hAcc > 0) {
            c.figure = g.hAcc;
            c.figureName = u"ACCURACY H m"_s;
        } else if (g.hdop < 99) {
            c.figure = g.hdop;
            c.figureName = u"HDOP"_s;
        }
    }
    if (const auto s = named(dji::kGnssSignal)) c.rows << Row{u"SIGNAL"_s, num(*s, 1), u"dB-Hz"_s, {}};
    if (const auto j = named(dji::kGnssJam)) c.rows << Row{u"INTERFERENCE"_s, num(*j, 0), u"/ 255"_s, {}};
    for (const auto &g : all(MAVLINK_MSG_ID_GNSS_INTEGRITY, mavlink_msg_gnss_integrity_decode)) {
        const auto state = [&](const QString &name, int v) {   // 0: the receiver does not say
            if (v < 1 || v > 3) return;
            c.rows << Row{name, v == 1 ? u"OK"_s : v == 2 ? u"MITIGATED"_s : u"DETECTED"_s, {}, v == 1 ? QString() : v == 2 ? u"warning"_s : u"critical"_s};
        };
        state(u"JAMMING"_s, g.jamming_state);
        state(u"SPOOFING"_s, g.spoofing_state);
    }
    return c;
}

// ── Distances, optical flow, air and water ───────────────────────────────

Card SensorReadings::View::distance() const
{
    Card c{u"DISTANCE AND FLOW"_s, {}, {}, {}, {}};
    const auto figure = [&](double v, const QString &name) {
        if (c.figure) return;
        c.figure = v;
        c.figureName = name;
    };
    bool down = false;
    for (const auto &d : all(MAVLINK_MSG_ID_DISTANCE_SENSOR, mavlink_msg_distance_sensor_decode)) {
        const bool out = d.max_distance > 0 && d.current_distance > d.max_distance;
        const QString name = direction(d.orientation);
        c.rows << (out ? Row{name, u"OUT OF RANGE"_s, {}, {}} : Row{name, num(d.current_distance / 100.0, 2), u"m"_s, {}});
        if (d.orientation != MAV_SENSOR_ROTATION_PITCH_270) continue;
        down = true;
        if (!out) figure(d.current_distance / 100.0, u"DOWN m"_s);
    }
    if (const auto f = one(MAVLINK_MSG_ID_RANGEFINDER, mavlink_msg_rangefinder_decode); f && !down) {
        c.rows << Row{u"RANGEFINDER"_s, num(f->distance, 2), u"m"_s, {}};
        figure(f->distance, u"RANGEFINDER m"_s);
    }
    if (const auto o = one(MAVLINK_MSG_ID_OBSTACLE_DISTANCE, mavlink_msg_obstacle_distance_decode)) {
        const double step = o->increment_f > 0 ? o->increment_f : o->increment;
        int nearest = -1;
        for (int i = 0; i < int(std::size(o->distances)); ++i) {
            if (o->distances[i] < o->min_distance || o->distances[i] > o->max_distance) continue;
            if (nearest < 0 || o->distances[i] < o->distances[nearest]) nearest = i;
        }
        if (nearest < 0) c.rows << Row{u"NEAREST OBSTACLE"_s, u"NONE SEEN"_s, {}, {}};
        else c.rows << Row{u"NEAREST OBSTACLE"_s, num(o->distances[nearest] / 100.0, 1), u"m"_s, {}}
                    << Row{u"ITS DIRECTION"_s, num(std::remainder(o->angle_offset + nearest * step, 360), 0), u"°"_s, {}};
    }
    for (const auto &f : all(MAVLINK_MSG_ID_OPTICAL_FLOW, mavlink_msg_optical_flow_decode))
        c.rows << Row{u"FLOW X Y"_s, u"%1 %2"_s.arg(f.flow_comp_m_x, 7, 'f', 2).arg(f.flow_comp_m_y, 7, 'f', 2), u"m/s"_s, {}}
               << Row{u"FLOW QUALITY"_s, num(f.quality / 2.55, 0), u"%"_s, {}};
    for (const auto &f : all(MAVLINK_MSG_ID_OPTICAL_FLOW_RAD, mavlink_msg_optical_flow_rad_decode)) {
        const double s = f.integration_time_us / 1e6;
        if (s > 0) c.rows << Row{u"FLOW X Y"_s, u"%1 %2"_s.arg(f.integrated_x / s, 7, 'f', 2).arg(f.integrated_y / s, 7, 'f', 2), u"rad/s"_s, {}};
        c.rows << Row{u"FLOW QUALITY"_s, num(f.quality / 2.55, 0), u"%"_s, {}};
    }
    return c;
}

Card SensorReadings::View::air() const
{
    Card c{u"AIR AND WATER"_s, {}, {}, {}, {}};
    const auto wind = [&](double speed, double from) {
        c.rows << Row{u"WIND"_s, num(speed, 1), u"m/s"_s, {}} << Row{u"WIND FROM"_s, num(std::fmod(from + 360, 360), 0), u"°"_s, {}};
        c.figure = speed;
        c.figureName = u"WIND m/s"_s;
    };
    if (const auto w = one(MAVLINK_MSG_ID_WIND, mavlink_msg_wind_decode)) wind(w->speed, w->direction);
    else if (const auto v = one(MAVLINK_MSG_ID_WIND_COV, mavlink_msg_wind_cov_decode); v && std::isfinite(v->wind_x))
        wind(std::hypot(v->wind_x, v->wind_y), std::atan2(-v->wind_y, -v->wind_x) * kRad2Deg);   // the way it blows, NED
    const auto hygro = all(MAVLINK_MSG_ID_HYGROMETER_SENSOR, mavlink_msg_hygrometer_sensor_decode);
    for (const auto &h : hygro)
        c.rows << Row{nth(u"HUMIDITY"_s, h.id + 1, hygro.size()), num(h.humidity / 100.0, 1), u"%"_s, {}}
               << Row{nth(u"TEMP"_s, h.id + 1, hygro.size()), num(h.temperature / 100.0, 1), u"°C"_s, {}};
    const auto depth = all(MAVLINK_MSG_ID_WATER_DEPTH, mavlink_msg_water_depth_decode);
    for (const auto &d : depth) {
        c.rows << Row{nth(u"WATER DEPTH"_s, d.id + 1, depth.size()), num(d.distance, 2), u"m"_s, d.healthy ? QString() : u"warning"_s};
        if (d.temperature != 0) c.rows << Row{nth(u"WATER TEMP"_s, d.id + 1, depth.size()), num(d.temperature, 1), u"°C"_s, {}};
        if (!c.figure) {
            c.figure = d.distance;
            c.figureName = u"WATER DEPTH m"_s;
        }
    }
    return c;
}

// ── Power, motors, flight computer ───────────────────────────────────────

Card SensorReadings::View::power() const
{
    Card c{u"POWER"_s, {}, {}, {}, {}};
    const auto packs = all(MAVLINK_MSG_ID_BATTERY_STATUS, mavlink_msg_battery_status_decode);
    for (const auto &b : packs) {
        double mv = 0;
        for (const uint16_t v : b.voltages)
            if (v != UINT16_MAX) mv += v;
        for (const uint16_t v : b.voltages_ext) mv += v;   // zeros when not there
        const auto name = [&](const QString &n) { return nth(n, b.id + 1, packs.size()); };
        if (mv > 0) c.rows << Row{name(u"BATTERY"_s), num(mv / 1000, 2), u"V"_s, {}};
        if (b.current_battery >= 0) c.rows << Row{name(u"CURRENT"_s), num(b.current_battery / 100.0, 1), u"A"_s, {}};
        if (b.temperature != INT16_MAX) c.rows << Row{name(u"BATTERY TEMP"_s), num(b.temperature / 100.0, 1), u"°C"_s, {}};
        if (!c.figure && mv > 0) {
            c.figure = mv / 1000;
            c.figureName = u"BATTERY V"_s;
        }
    }
    const auto supply = one(MAVLINK_MSG_ID_POWER_STATUS, mavlink_msg_power_status_decode);
    if (supply && supply->Vcc) c.rows << Row{u"BOARD"_s, num(supply->Vcc / 1000.0, 2), u"V"_s, {}};
    if (supply && supply->Vservo) c.rows << Row{u"SERVO RAIL"_s, num(supply->Vservo / 1000.0, 2), u"V"_s, {}};
    if (const auto h = one(MAVLINK_MSG_ID_HWSTATUS, mavlink_msg_hwstatus_decode); h && h->Vcc && !(supply && supply->Vcc))
        c.rows << Row{u"BOARD"_s, num(h->Vcc / 1000.0, 2), u"V"_s, {}};
    if (const auto g = one(MAVLINK_MSG_ID_GENERATOR_STATUS, mavlink_msg_generator_status_decode)) {
        if (std::isfinite(g->power_generated)) c.rows << Row{u"GENERATOR"_s, num(g->power_generated, 0), u"W"_s, {}};
        if (std::isfinite(g->bus_voltage)) c.rows << Row{u"GENERATOR BUS"_s, num(g->bus_voltage, 1), u"V"_s, {}};
        if (g->generator_speed != UINT16_MAX) c.rows << Row{u"GENERATOR SPEED"_s, QString::number(g->generator_speed), u"rpm"_s, {}};
        if (g->generator_temperature != INT16_MAX) c.rows << Row{u"GENERATOR TEMP"_s, QString::number(g->generator_temperature), u"°C"_s, {}};
        if (g->rectifier_temperature != INT16_MAX) c.rows << Row{u"RECTIFIER TEMP"_s, QString::number(g->rectifier_temperature), u"°C"_s, {}};
    }
    return c;
}

Card SensorReadings::View::motors() const
{
    Card c{u"MOTORS AND ENGINE"_s, {}, {}, u"HIGHEST RPM"_s, {}};
    for (const auto &[id, first] : kEsc) {
        const auto it = r.m_last.constFind({id, QString()});
        if (it == r.m_last.cend() || !fresh(*it)) continue;
        mavlink_esc_telemetry_1_to_4_t e;   // they differ by the name alone
        mavlink_msg_esc_telemetry_1_to_4_decode(&it->msg, &e);
        for (int i = 0; i < 4; ++i) {
            if (!e.count[i] && !e.voltage[i] && !e.rpm[i]) continue;   // not there
            QStringList t{u"%1 rpm"_s.arg(e.rpm[i])};
            if (e.voltage[i]) t << u"%1 V"_s.arg(e.voltage[i] / 100.0, 0, 'f', 1);
            if (e.current[i]) t << u"%1 A"_s.arg(e.current[i] / 100.0, 0, 'f', 1);
            if (e.temperature[i]) t << QString::number(e.temperature[i]);
            c.rows << Row{u"ESC %1"_s.arg(first + i), t.join(u"  "_s), e.temperature[i] ? u"°C"_s : QString(), {}};
            c.figure = std::max(c.figure.value_or(0), double(e.rpm[i]));
        }
    }
    if (const auto s = one(MAVLINK_MSG_ID_RPM, mavlink_msg_rpm_decode)) {   // under zero: no such sensor
        if (s->rpm1 >= 0) c.rows << Row{u"RPM SENSOR 1"_s, num(s->rpm1, 0), u"rpm"_s, {}};
        if (s->rpm2 > 0) c.rows << Row{u"RPM SENSOR 2"_s, num(s->rpm2, 0), u"rpm"_s, {}};
        if (!c.figure && s->rpm1 >= 0) c.figure = s->rpm1;
    }
    if (const auto e = one(MAVLINK_MSG_ID_EFI_STATUS, mavlink_msg_efi_status_decode)) {
        const auto add = [&](const QString &name, double v, int digits, const QString &unit, bool zero = false) {
            if (std::isfinite(v) && (zero || v != 0)) c.rows << Row{name, num(v, digits), unit, {}};
        };
        add(u"ENGINE"_s, e->rpm, 0, u"rpm"_s, true);
        add(u"ENGINE LOAD"_s, e->engine_load, 0, u"%"_s);
        add(u"THROTTLE"_s, e->throttle_position, 0, u"%"_s);
        add(u"CYLINDER TEMP"_s, e->cylinder_head_temperature, 0, u"°C"_s);
        add(u"EXHAUST TEMP"_s, e->exhaust_gas_temperature, 0, u"°C"_s);
        add(u"INTAKE TEMP"_s, e->intake_manifold_temperature, 0, u"°C"_s);
        add(u"INTAKE PRESSURE"_s, e->intake_manifold_pressure, 1, u"kPa"_s);
        add(u"FUEL FLOW"_s, e->fuel_flow, 1, u"cm³/m"_s);
        add(u"FUEL USED"_s, e->fuel_consumed, 0, u"cm³"_s);
        add(u"FUEL PRESSURE"_s, e->fuel_pressure, 0, u"kPa"_s);
        add(u"IGNITION"_s, e->ignition_voltage, 1, u"V"_s);
        if (!c.figure) c.figure = e->rpm;
    }
    return c;
}

Card SensorReadings::View::computer() const
{
    Card c{u"FLIGHT COMPUTER"_s, {}, {}, {}, {}};
    if (const auto s = one(MAVLINK_MSG_ID_SYS_STATUS, mavlink_msg_sys_status_decode); s && s->load) {   // 0: not told
        c.rows << Row{u"CPU LOAD"_s, num(s->load / 10.0, 0), u"%"_s, {}};
        c.figure = s->load / 10.0;
        c.figureName = u"CPU LOAD %"_s;
    }
    const auto mcus = all(MAVLINK_MSG_ID_MCU_STATUS, mavlink_msg_mcu_status_decode);
    for (const auto &m : mcus) {
        c.rows << Row{nth(u"TEMP"_s, m.id + 1, mcus.size()), num(m.MCU_temperature / 100.0, 1), u"°C"_s, {}};
        if (m.MCU_voltage)
            c.rows << Row{nth(u"VOLTAGE"_s, m.id + 1, mcus.size()), u"%1 (%2 – %3)"_s.arg(m.MCU_voltage / 1000.0, 0, 'f', 2)
                              .arg(m.MCU_voltage_min / 1000.0, 0, 'f', 2).arg(m.MCU_voltage_max / 1000.0, 0, 'f', 2), u"V"_s, {}};
        if (!c.figure) {
            c.figure = m.MCU_temperature / 100.0;
            c.figureName = u"TEMP °C"_s;
        }
    }
    if (const auto m = one(MAVLINK_MSG_ID_MEMINFO, mavlink_msg_meminfo_decode))
        c.rows << Row{u"FREE MEMORY"_s, num((m->freemem32 ? m->freemem32 : m->freemem) / 1024.0, 0), u"KB"_s, {}};
    if (const auto h = one(MAVLINK_MSG_ID_HWSTATUS, mavlink_msg_hwstatus_decode)) c.rows << Row{u"I2C ERRORS"_s, QString::number(h->I2Cerr), {}, {}};
    return c;
}

Card SensorReadings::View::others() const
{
    Card c{u"OTHER VALUES"_s, u"as the vehicle names them"_s, {}, {}, {}};
    for (auto it = r.m_last.cbegin(); it != r.m_last.cend() && c.rows.size() < kMaxOthers; ++it) {
        const uint32_t id = it.key().first;
        const QString name = it.key().second;
        if (!fresh(*it) || placed(name)) continue;
        if (id == MAVLINK_MSG_ID_NAMED_VALUE_FLOAT)
            c.rows << Row{name, QString::number(double(mavlink_msg_named_value_float_get_value(&it->msg)), 'g', 6), {}, {}};
        else if (id == MAVLINK_MSG_ID_NAMED_VALUE_INT)
            c.rows << Row{name, QString::number(mavlink_msg_named_value_int_get_value(&it->msg)), {}, {}};
        else if (id == MAVLINK_MSG_ID_DEBUG_VECT)
            c.rows << Row{name, axes({mavlink_msg_debug_vect_get_x(&it->msg), mavlink_msg_debug_vect_get_y(&it->msg), mavlink_msg_debug_vect_get_z(&it->msg)}, 3), {}, {}};
    }
    return c;
}

} // namespace corv
