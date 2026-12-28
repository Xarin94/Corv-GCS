// DJI telemetry (DjiSession): DUML framing in its two forms, the public layouts
// decoded into MAVLink and on into the vehicle state, what is refused, and that
// the link never writes a byte.
#include "link/dji/DjiSession.h"
#include "link/LinkManager.h"
#include "link/MavlinkParser.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/FlightModes.h"
#include "vehicle/SensorReadings.h"
#include "vehicle/StateMapper.h"

#include <QDir>
#include <QMap>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>
#include <QUdpSocket>
#include <QtEndian>
#include <memory>
#include <set>
#include <array>
#include <cmath>
#include <cstring>

using namespace corv;

namespace {
constexpr double kRadPerDeg = M_PI / 180;

/// Only the test can make a frame: the program has no code for it.
QByteArray frame(int set, int id, const QByteArray &payload, int type = 0, int sender = 0x03, int receiver = 0x02)
{
    const int len = int(payload.size()) + 13;
    QByteArray b;
    b.append(char(0x55)).append(char(len & 0xff)).append(char(((len >> 8) & 3) | (1 << 2)));
    b.append(char(DumlParser::crc8(reinterpret_cast<const uint8_t *>(b.constData()), 3)));
    b.append(char(sender)).append(char(receiver)).append(char(1)).append(char(0));
    b.append(char(type)).append(char(set)).append(char(id)).append(payload);
    const uint16_t crc = DumlParser::crc16(reinterpret_cast<const uint8_t *>(b.constData()), b.size());
    return b.append(char(crc & 0xff)).append(char(crc >> 8));
}

QByteArray line(int set, int id, const QByteArray &payload, int type = 0)
{
    return QStringLiteral("{\"t\":1,\"port\":40009,\"kind\":\"duml\",\"snd\":162,\"rcv\":130,\"type\":%1,\"set\":%2,\"id\":%3,\"seq\":7,"
                          "\"resp\":false,\"hex\":\"%4\"}\n")
        .arg(type).arg(set).arg(id).arg(QString::fromLatin1(payload.toHex())).toLatin1();
}

template <typename T>
void put(QByteArray &p, int off, T v)
{
    char raw[sizeof(T)];
    std::memcpy(raw, &v, sizeof v);   // the test machines are little endian, as the wire
    p.replace(off, int(sizeof v), raw, sizeof v);
}

struct Osd {
    double lat = 45.5, lon = 9.25;
    int height = 0, vn = 0, ve = 0, vd = 0, pitch = 0, roll = 0, yaw = 0;   // tenths
    int mode = 6;
    quint32 state = 0x8000;
    int action = 0, startFail = 0;
};

QByteArray osd(const Osd &o, int size = 85)
{
    QByteArray p(size, '\0');
    put(p, 0, o.lon * kRadPerDeg);
    put(p, 8, o.lat * kRadPerDeg);
    const int v[7] = {o.height, o.vn, o.ve, o.vd, o.pitch, o.roll, o.yaw};
    for (int i = 0; i < 7; ++i) put(p, 16 + i * 2, qint16(v[i]));
    p[30] = char(o.mode);
    put(p, 32, o.state);
    p[36] = char(5);
    p[37] = char(o.action);
    p[38] = char(o.startFail);
    p[48] = char(105);   // Air 3S
    return p;
}

QByteArray home(double lat, double lon, float altTenths, int rth = 100, int state = 0x47)
{
    QByteArray p(102, '\0');
    put(p, 0, lon * kRadPerDeg);
    put(p, 8, lat * kRadPerDeg);
    put(p, 16, altTenths);
    put(p, 20, quint16(state));
    put(p, 22, quint16(rth));
    return p;
}

/// A Mavic 4 battery read in its charging hub, as published (dji-mavic4-battery-tester PROTOCOL.md).
QByteArray battery(bool reply, int mv = 15348, int percent = 55)
{
    QByteArray p(44, '\0');
    const int at = reply ? 1 : 0;
    put(p, at + 1, qint32(mv));
    put(p, at + 5, qint32(-3237));
    put(p, at + 9, quint32(6198));
    put(p, at + 13, quint32(3464));
    put(p, at + 17, qint16(225));
    p[at + 19] = 4;
    p[at + 20] = char(percent);
    return p;
}

/// The obstacle map (24:08): one value per degree, the same over 5 of them round each multiple of 5.
QByteArray obstacles(int defaultMm, const QMap<int, int> &mmAt, int downMm, int upMm = 60000)
{
    QByteArray p(728, '\0');
    p[0] = 1;
    put(p, 2, quint16(upMm));
    put(p, 4, quint16(downMm));
    put(p, 6, quint16(360));
    for (int k = 0; k < 360; ++k) put(p, 8 + k * 2, quint16(mmAt.value((k + 2) / 5 * 5 % 360, defaultMm)));
    return p;
}

/// A record of the flight log, as 03:D7 carries them.
QByteArray logRecord(int type, quint32 tick, QByteArray data)
{
    for (char &c : data) c = char(c ^ char(tick & 0xff));
    QByteArray r(10, '\0');
    const int len = int(data.size()) + 12;
    r[0] = 0x55;
    put(r, 1, quint16(len));
    r[3] = char(DumlParser::crc8(reinterpret_cast<const uint8_t *>(r.constData()), 3));
    put(r, 4, quint16(type));
    put(r, 6, tick);
    r += data;
    const uint16_t crc = DumlParser::crc16(reinterpret_cast<const uint8_t *>(r.constData()), r.size());
    return r.append(char(crc & 0xff)).append(char(crc >> 8));
}

/// The motors as DJI counts them: front right, front left, rear left, rear right.
QByteArray motorData(const std::array<int, 4> &rpm, const std::array<int, 4> &duty)
{
    QByteArray d(4 * 43, '\0');
    for (int i = 0; i < 4; ++i) {
        put(d, i * 43 + 7, qint16(rpm[std::size_t(i)]));
        put(d, i * 43 + 9, quint16(1462));
        put(d, i * 43 + 11, quint16(543));
        put(d, i * 43 + 15, quint16(duty[std::size_t(i)] * 32767 / 100));
    }
    return d;
}

constexpr quint32 kSecond = 3840000;   // ticks of the flight log

QByteArray imuData(double baroAlt, std::array<float, 3> acc, float yawRate)
{
    QByteArray d(120, '\0');
    put(d, 16, float(baroAlt));
    for (int i = 0; i < 3; ++i) put(d, 20 + i * 4, acc[std::size_t(i)]);
    put(d, 40, yawRate);
    const int mag[3] = {-660, 330, -1320};   // counted the other way round
    for (int i = 0; i < 3; ++i) put(d, 100 + i * 2, qint16(mag[i]));
    put(d, 106, qint16(6499));
    put(d, 110, qint16(2416));
    return d;
}

QByteArray gnssData(double lat, double lon, float vnCm, float hdop = 53, float pdop = 93)
{
    QByteArray d(72, '\0');
    put(d, 8, qint32(std::lround(lon * 1e7)));
    put(d, 12, qint32(std::lround(lat * 1e7)));
    put(d, 20, vnCm);
    put(d, 32, hdop);
    put(d, 36, pdop);
    put(d, 40, 3.f);
    put(d, 44, 520.f);
    put(d, 48, 330.f);
    put(d, 52, 12.f);
    put(d, 64, quint16(27));
    put(d, 66, quint16(2986));   // something else that counts up
    return d;
}

QByteArray filterData(float north, float east, float down, float vn)
{
    QByteArray d(128, '\0');
    put(d, 0, north);
    put(d, 4, east);
    put(d, 8, down);
    put(d, 12, vn);
    put(d, 40, 0.001f);
    put(d, 52, -0.015f);
    return d;
}

struct Rig {
    qint64 now = 1000;
    QList<mavlink_message_t> got;
    StateMapper mapper;
    VehicleState state;
    SensorReadings sensors;
    DjiSession dji{[this](const mavlink_message_t &m) {
                       got << m;
                       MavMessage mm;
                       mm.msg = m;
                       mm.arrivalMs = now;
                       mm.synthetic = true;
                       mapper.apply(mm, state);
                       sensors.ingest(m, double(now));
                   },
                   dji::kFirstSystemId, [this] { return now; }};
    Rig() { state.connected = true; state.connectionType = QStringLiteral("dji-serial"); }
    int count(uint32_t id) const { return int(std::count_if(got.begin(), got.end(), [id](const mavlink_message_t &m) { return m.msgid == id; })); }
    /// A reading of the SENSORS bar, "" when it is not there.
    QString reading(const char *card, const char *name) const
    {
        for (const auto &c : sensors.cards(double(now), {false, true}))
            for (const auto &r : c.rows)
                if (c.title == QLatin1String(card) && r.name == QLatin1String(name)) return r.value.simplified();
        return {};
    }
    /// Records of the flight log in one frame.
    void log(const QByteArray &records) { dji.push(frame(3, 0xD7, QByteArray("\x01\x02\x00", 3) + records)); }
    /// The last DEBUG_VECT of that name.
    std::optional<std::array<float, 3>> vect(const char *name) const
    {
        for (auto it = got.crbegin(); it != got.crend(); ++it) {
            if (it->msgid != MAVLINK_MSG_ID_DEBUG_VECT) continue;
            mavlink_debug_vect_t d;
            mavlink_msg_debug_vect_decode(&*it, &d);
            if (mav::fieldString(d.name, 10) == QLatin1String(name)) return std::array<float, 3>{d.x, d.y, d.z};
        }
        return std::nullopt;
    }
    QStringList texts() const
    {
        QStringList out;
        for (const auto &m : got) {
            if (m.msgid != MAVLINK_MSG_ID_STATUSTEXT) continue;
            mavlink_statustext_t t;
            mavlink_msg_statustext_decode(&m, &t);
            out << mav::fieldString(t.text, 50);
        }
        return out;
    }
};
} // namespace

class TstDji : public QObject
{
    Q_OBJECT
private slots:
    void checksums()
    {
        // Headers of real DJI captures: 55 0D 04 33, 55 0E 04 66, 55 0F 04 A2
        const uint8_t a[] = {0x55, 0x0D, 0x04}, b[] = {0x55, 0x0E, 0x04}, c[] = {0x55, 0x0F, 0x04};
        QCOMPARE(DumlParser::crc8(a, 3), uint8_t(0x33));
        QCOMPARE(DumlParser::crc8(b, 3), uint8_t(0x66));
        QCOMPARE(DumlParser::crc8(c, 3), uint8_t(0xA2));
    }

    void binaryStreamCutAnywhere()
    {
        const QByteArray one = frame(3, 0x43, osd({})), two = frame(0x0D, 2, battery(false));
        // A cut frame first (the bridge drops what is late), garbage between, '{' among the bytes
        const QByteArray stream = one.mid(40) + one + QByteArray("\x55\xCC\x30\x75{\x55\x55", 7) + two + one.left(30) + two + one;
        for (int step : {1, 7, 64, 4096}) {
            QList<int> ids;
            DumlParser p([&](const DumlFrame &f) { ids << f.id; });
            for (int i = 0; i < stream.size(); i += step) p.push(stream.mid(i, step));
            QCOMPARE(ids, QList<int>({0x43, 2, 2, 0x43}));
            QCOMPARE(p.format(), DumlParser::Format::Binary);
        }
    }

    void ndjsonStream()
    {
        const QByteArray payload = osd({});
        const QByteArray stream = "\"hex\":\"55\"}\n{\"t\":1,\"kind\":\"log\",\"msg\":\"hello\"}\n" + line(3, 0x43, payload) +
                                  line(3, 0x44, home(45, 9, 1000)).left(60) + "\n{\"kind\":\"mark\",\"label\":\"#1\"}\n" + line(0x0D, 2, battery(false));
        for (int step : {1, 13, 4096}) {
            QList<DumlFrame> got;
            DumlParser p([&](const DumlFrame &f) { got << f; });
            for (int i = 0; i < stream.size(); i += step) p.push(stream.mid(i, step));
            QCOMPARE(got.size(), 2);
            QCOMPARE(got[0].payload, payload);
            QCOMPARE(got[0].sender, uint8_t(0xA2));
            QCOMPARE(got[1].set, uint8_t(0x0D));
            QCOMPARE(p.framesBad(), quint64(1));
        }
    }

    void flightState()
    {
        Rig r;
        r.dji.push(frame(3, 0x44, home(45.5, 9.25, 1200.f)));
        Osd o;
        o.height = 355; o.vn = 30; o.ve = 40; o.vd = -15;
        o.pitch = -62; o.roll = 21; o.yaw = -900;
        o.state = 0x8000 | 0x04 | 0x08;
        // Relayed with the app's address, as the RC Pro 2 does
        r.dji.push(frame(3, 0x43, osd(o), 0, 0xA2, 0x82));
        const VehicleState &s = r.state;
        QVERIFY(std::abs(s.lat - 45.5) < 1e-6 && std::abs(s.lon - 9.25) < 1e-6);
        QCOMPARE(s.rawAlt, 155.5);   // home at 120 m above the sea
        QCOMPARE(s.homeAlt.value(), 120.0);
        QCOMPARE(s.gs, 5.0);
        QCOMPARE(s.vs, 1.5);
        QVERIFY(std::abs(s.pitch + 6.2 * kRadPerDeg) < 1e-6);
        QVERIFY(std::abs(s.roll - 2.1 * kRadPerDeg) < 1e-6);
        QVERIFY(std::abs(s.yaw + 90 * kRadPerDeg) < 1e-6);
        QVERIFY(s.armed);
        QCOMPARE(s.flightMode, QStringLiteral("GPS"));
        QCOMPARE(s.gpsFix, 3);
        QCOMPARE(s.gpsNumSat, 0);   // 85 bytes: byte 36 is a level, not a count
        QCOMPARE(modes::vehicleTypeName(s.vehicleType), QStringLiteral("Copter"));
        QVERIFY(r.texts().contains(QStringLiteral("DJI Air 3S: telemetry only")));
        QVERIFY(r.texts().contains(QStringLiteral("Home point recorded, return at 100 m")));
        QCOMPARE(s.preArm(), VehicleState::PreArm::Passed);
    }

    void satellitesByFrame()
    {
        // 73 bytes (Avata 2): the count at 69. Up to 55 bytes: at 36
        for (const auto &[size, at, want] : {std::tuple{73, 69, 17}, std::tuple{50, 36, 14}, std::tuple{55, 36, 14}, std::tuple{90, 36, 21}}) {
            Rig r;
            QByteArray p = osd({}, size);
            p[at] = char(want);
            r.dji.push(frame(3, 0x43, p));
            QCOMPARE(r.state.gpsNumSat, want);
        }
    }

    void noPositionYet()
    {
        Rig r;
        Osd o;
        o.lat = o.lon = 0;
        o.state = 0;
        o.startFail = 7;
        const double lat = r.state.lat;
        r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.state.lat, lat);   // zeros are no place
        QCOMPARE(r.state.gpsFix, 1);
        QVERIFY(!r.state.armed);
        QCOMPARE(r.state.preArm(), VehicleState::PreArm::Failed);
        QVERIFY(r.texts().contains(QStringLiteral("PreArm: IMU not at temperature")));
    }

    void batteryPushAndReply()
    {
        for (const bool reply : {false, true}) {
            Rig r;
            r.dji.push(frame(0x0D, 2, battery(reply), reply ? 0x80 : 0, 0x0B));
            QCOMPARE(r.state.batteryVoltage, 15.348);
            QCOMPARE(r.state.batteryRemaining, 55);
            QVERIFY(std::abs(r.state.batteryCurrent - 3.24) < 0.011);
            QCOMPARE(r.state.batteryCells, 4);
            QCOMPARE(r.state.batteries.size(), std::size_t(1));
            QCOMPARE(r.state.batteries[0].cellCount, 4);      // SMART_BATTERY_INFO
            QVERIFY(r.state.batteries[0].cells.empty());      // not measured, so not shown as such
            QCOMPARE(r.state.batteries[0].capacityMah, 6198);
            // The published cells of that battery: 3837 3836 3832 3838 mV
            const QByteArray cells = QByteArray::fromHex(reply ? "000004fd0efc0ef80efe0e" : "0004fd0efc0ef80efe0e");
            r.dji.push(frame(0x0D, 3, cells, reply ? 0x80 : 0, 0x0B));
            r.dji.push(frame(0x0D, 2, battery(reply), reply ? 0x80 : 0, 0x0B));
            mavlink_battery_status_t b;
            mavlink_msg_battery_status_decode(&r.got.last(), &b);
            QCOMPARE(r.state.batteries[0].cells, std::vector<double>({3.837, 3.836, 3.832, 3.838}));
            QCOMPARE(r.state.batteries[0].consumedMah, 6198 - 3464);
            QCOMPARE(r.state.batteries[0].temperature.value(), 22.5);
            QCOMPARE(b.voltages[0], uint16_t(3837));
            QCOMPARE(b.voltages[3], uint16_t(3838));
            QCOMPARE(b.voltages[4], uint16_t(UINT16_MAX));
            QCOMPARE(b.current_consumed, 6198 - 3464);
            QCOMPARE(b.temperature, int16_t(2250));
        }
    }

    void flightControllersBatteryOnlyWithoutTheOther()
    {
        Rig r;
        QByteArray p(30, '\0');
        put(p, 0, quint16(1500));
        put(p, 24, quint16(15100));
        p[26] = 71;
        r.dji.push(frame(3, 0x51, p));
        QCOMPARE(r.state.batteryRemaining, 71);
        r.dji.push(frame(0x0D, 2, battery(false)));
        r.dji.push(frame(3, 0x51, p));
        QCOMPARE(r.state.batteryRemaining, 55);
    }

    void nonsenseIsRefused()
    {
        Rig r;
        Osd far;
        far.lat = 200;
        r.dji.push(frame(3, 0x43, osd(far)));
        Osd tilted;
        tilted.pitch = 2500;
        r.dji.push(frame(3, 0x43, osd(tilted)));
        r.dji.push(frame(3, 0x43, osd({}).left(20)));
        r.dji.push(frame(0x0D, 2, battery(false, 90000)));
        QByteArray noise(60, '\0');
        for (int i = 0; i < noise.size(); ++i) noise[i] = char(0x5A + i * 37);
        r.dji.push(frame(3, 0x43, noise));
        QCOMPARE(r.dji.rejected(), quint64(5));
        // Encrypted, a reply, a request with nothing in it: not read at all
        r.dji.push(frame(3, 0x43, osd({}), 0x02));
        r.dji.push(frame(3, 0x43, osd({}), 0x80));
        r.dji.push(frame(3, 0x43, {}, 0x40));
        QCOMPARE(r.dji.rejected(), quint64(5));
        QCOMPARE(r.dji.osdFrames(), quint64(0));
        QVERIFY(r.got.isEmpty());
        QVERIFY(r.dji.summary().startsWith(QStringLiteral("03:43 x7")));
    }

    void ratesAndEvents()
    {
        Rig r;
        Osd o;
        o.state = 0x8000 | 0x0C;
        for (int i = 0; i < 30; ++i, r.now += 100) r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.count(MAVLINK_MSG_ID_ATTITUDE), 30);
        QCOMPARE(r.count(MAVLINK_MSG_ID_HEARTBEAT), 3);
        QCOMPARE(r.count(MAVLINK_MSG_ID_GPS_RAW_INT), 6);
        r.got.clear();
        // The mode goes out at once, the reason is said once
        o.mode = 15 | 0x80;
        o.action = 15;
        for (int i = 0; i < 5; ++i, r.now += 100) r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.state.flightMode, QStringLiteral("GO HOME"));
        QCOMPARE(r.state.systemStatus, int(MAV_STATE_CRITICAL));
        QCOMPARE(r.texts(), QStringList({QStringLiteral("Controller signal lost: returning home"), QStringLiteral("Controller signal lost")}));
        o.mode = 6;
        o.action = 0;
        r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.texts().last(), QStringLiteral("Controller signal back"));
    }

    void gimbalAndZoom()
    {
        Rig r;
        Osd o;
        o.yaw = 800;
        r.dji.push(frame(3, 0x43, osd(o)));
        QByteArray g(20, '\0');
        put(g, 0, qint16(-450));
        put(g, 4, qint16(900));   // from the north: 10 deg right of the nose
        r.dji.push(frame(4, 5, g));
        QVERIFY(r.state.hasGimbal(r.now));
        QVERIFY(std::abs(r.state.gimbal.pitch + 45 * kRadPerDeg) < 1e-5);
        QVERIFY(std::abs(r.state.gimbal.yaw - 90 * kRadPerDeg) < 1e-5);
        QVERIFY(std::abs(r.state.gimbal.yawBody - 10 * kRadPerDeg) < 1e-5);
        // An Air 3S: the tilt goes from -90 to 60, the pan 27 each way
        QVERIFY(r.state.gimbalLimits.has_value());
        QVERIFY(!r.state.gimbalTiltAtLimit() && !r.state.gimbalPanAtLimit());
        const auto point = [&](int tilt, int pan, int ends) {
            r.now += 250;
            put(g, 0, qint16(tilt));
            put(g, 4, qint16(800 + pan));
            g[10] = char(ends);
            r.dji.push(frame(4, 5, g));
        };
        point(-900, 100, 0);   // straight down: the pan is still known
        QVERIFY(r.state.gimbalTiltAtLimit() && !r.state.gimbalPanAtLimit());
        QVERIFY2(std::abs(r.state.gimbal.yawBody - 10 * kRadPerDeg) < 1e-4, qPrintable(QString::number(r.state.gimbal.yawBody / kRadPerDeg)));
        point(600, 0, 0);
        QVERIFY(r.state.gimbalTiltAtLimit());
        point(-450, -268, 0);
        QVERIFY(!r.state.gimbalTiltAtLimit() && r.state.gimbalPanAtLimit());
        point(-450, 0, 4);     // the gimbal says so itself
        QVERIFY(r.state.gimbalPanAtLimit());
        point(-450, 0, 1);
        QVERIFY(r.state.gimbalTiltAtLimit() && !r.state.gimbalPanAtLimit());
        // 24 mm equivalent: 71.6 deg wide; three times closer, 27
        QVERIFY(std::abs(dji::wideHfovDeg() - 71.6) < 0.1);
        QByteArray c(91, '\0');
        put(c, 87, quint16(300));
        r.dji.push(frame(2, 0x81, c.left(80)));   // another layout: the zoom is not known
        QCOMPARE(r.state.cameraFovTime, std::int64_t(0));
        r.dji.push(frame(2, 0x81, c));
        QVERIFY(std::abs(r.state.cameraHfov - 27) < 0.1);
        QVERIFY(std::abs(r.state.cameraVfov - 15.4) < 0.1);
    }

    // The gimbal's own yaw drifts off the aircraft's: the Air 3S's frame has the angle of the joint too
    void panFromItsJoint()
    {
        Rig r;
        Osd o;
        o.yaw = -610;
        r.dji.push(frame(3, 0x43, osd(o)));
        QByteArray g(49, '\0');
        put(g, 0, qint16(-212));
        put(g, 4, qint16(-691));   // 8 degrees off, the camera straight ahead
        put(g, 8, qint16(2));
        r.dji.push(frame(4, 5, g));
        QVERIFY(std::abs(r.state.gimbal.yaw + 60.8 * kRadPerDeg) < 1e-5);
        QVERIFY(std::abs(r.state.gimbal.yawBody - 0.2 * kRadPerDeg) < 1e-5);
        QVERIFY(std::abs(r.state.gimbal.pitch + 21.2 * kRadPerDeg) < 1e-5);
        // Across the south
        r.now += 250;
        o.yaw = 1790;
        r.dji.push(frame(3, 0x43, osd(o)));
        put(g, 8, qint16(25));
        r.dji.push(frame(4, 5, g));
        QVERIFY2(std::abs(r.state.gimbal.yaw + 178.5 * kRadPerDeg) < 1e-5, qPrintable(QString::number(r.state.gimbal.yaw / kRadPerDeg)));
        // Without the aircraft's heading, the gimbal's
        r.now += 5000;
        r.dji.push(frame(4, 5, g));
        QVERIFY(std::abs(r.state.gimbal.yaw + 69.1 * kRadPerDeg) < 1e-5);
    }

    void altitudeStandsOnTheElevationData()
    {
        // DJI says 120 m for a take-off point that is at 158 m
        Rig r;
        StateMapper::Hooks h;
        h.surface = [](double lat, double) { return std::optional<double>(lat < 45.55 ? 158 : 900); };
        r.mapper.setHooks(h);
        r.dji.push(frame(3, 0x44, home(45.5, 9.25, 1200.f)));
        Osd o;
        o.state = 0x8000;
        r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.state.rawAlt, 158.0);
        o.state |= 0x0C;
        o.height = 300;
        o.lat = 45.6;   // over higher ground: the reference stays where it took off
        r.dji.push(frame(3, 0x43, osd(o)));
        QCOMPARE(r.state.rawAlt, 188.0);
        QCOMPARE(r.state.homeAlt.value(), 158.0);
        r.now += 10000;
        r.dji.push(frame(3, 0x44, home(45.5, 9.25, 1200.f)));
        QCOMPARE(r.state.homeAlt.value(), 158.0);
    }

    void windEstimate()
    {
        Rig r;
        QByteArray p = osd({});
        p[63] = 62;
        p[64] = 3;   // from the east
        r.dji.push(frame(3, 0x43, p));
        QVERIFY(std::abs(r.state.windSpeed - 6.2) < 1e-5);
        QCOMPARE(r.state.windDir, 90.0);
        Rig calm;
        p[63] = char(255);
        calm.dji.push(frame(3, 0x43, p));
        QCOMPARE(calm.count(MAVLINK_MSG_ID_WIND), 0);
    }

    void obstacleMap()
    {
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        r.got.clear();
        r.dji.push(frame(0x24, 8, obstacles(60000, {{0, 3104}, {90, 758}, {355, 12345}}, 5496)));
        QCOMPARE(r.count(MAVLINK_MSG_ID_OBSTACLE_DISTANCE), 1);
        mavlink_obstacle_distance_t o;
        mavlink_msg_obstacle_distance_decode(&r.got.first(), &o);
        QCOMPARE(int(o.frame), int(MAV_FRAME_BODY_FRD));
        QCOMPARE(o.increment_f, 5.f);
        QCOMPARE(o.angle_offset, 0.f);
        QCOMPARE(o.distances[0], uint16_t(310));
        QCOMPARE(o.distances[18], uint16_t(76));
        QCOMPARE(o.distances[71], uint16_t(1235));
        QCOMPARE(o.distances[1], uint16_t(o.max_distance + 1));   // nothing there
        QVERIFY(std::abs(r.state.rangefinderDist.value_or(0) - 5.5) < 1e-6);
        // Out of range downwards: no distance, not the last one
        r.dji.push(frame(0x24, 8, obstacles(60000, {}, 60000)));
        QVERIFY(!r.state.rangefinderDist);
        QVERIFY(r.state.rangefinderNoContact);
        // Another layout is refused
        r.dji.push(frame(0x24, 8, obstacles(60000, {}, 5000).left(400)));
        QCOMPARE(r.count(MAVLINK_MSG_ID_OBSTACLE_DISTANCE), 2);
        QCOMPARE(r.dji.rejected(), quint64(1));
    }

    // The sensor under the aircraft (flight log, 0x0010) and the ceiling above (24:08)
    void groundSensor()
    {
        const auto reading = [](int mm, bool valid, int count) {
            QByteArray d(4, '\0');
            put(d, 0, quint16(mm));
            d[2] = valid;
            d[3] = char(count);
            return d;
        };
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        QVERIFY(!r.state.rangefinderDist && !r.state.rangefinderNoContact);   // never heard

        // While the record does not come the map stands in, within the reach of the sensor only
        r.dji.push(frame(0x24, 8, obstacles(60000, {}, 2060, 1950)));
        QCOMPARE(r.state.rangefinderDist.value_or(0), 2.06);
        QCOMPARE(r.reading("DISTANCE AND FLOW", "DOWN"), QStringLiteral("2.06"));
        QCOMPARE(r.reading("DISTANCE AND FLOW", "UP"), QStringLiteral("1.95"));
        r.dji.push(frame(0x24, 8, obstacles(60000, {}, 11019)));
        QVERIFY(!r.state.rangefinderDist && r.state.rangefinderNoContact);
        QCOMPARE(r.reading("DISTANCE AND FLOW", "UP"), QStringLiteral("OUT OF RANGE"));

        // Its own record wins over the map
        r.log(logRecord(0x0010, kSecond, reading(1453, true, 31)));
        QCOMPARE(r.state.rangefinderDist.value_or(0), 1.45);
        QVERIFY(!r.state.rangefinderNoContact);
        r.dji.push(frame(0x24, 8, obstacles(60000, {}, 5000)));
        QCOMPARE(r.state.rangefinderDist.value_or(0), 1.45);
        r.log(logRecord(0x0010, kSecond * 2, reading(65535, false, 35)));
        QVERIFY(!r.state.rangefinderDist && r.state.rangefinderNoContact);

        // Landed: neither of them comes, and the last distance goes
        r.log(logRecord(0x0010, kSecond * 3, reading(30, true, 39)));
        QCOMPARE(r.state.rangefinderDist.value_or(0), 0.03);
        r.now += 1000;
        r.dji.push(frame(3, 0x43, osd({})));
        QVERIFY(r.state.rangefinderDist);
        r.now += 1000;
        r.dji.push(frame(3, 0x43, osd({})));
        QVERIFY(!r.state.rangefinderDist && r.state.rangefinderNoContact);
        const int sent = r.count(MAVLINK_MSG_ID_DISTANCE_SENSOR);
        r.now += 5000;
        r.dji.push(frame(3, 0x43, osd({})));
        QCOMPARE(r.count(MAVLINK_MSG_ID_DISTANCE_SENSOR), sent);   // said once

        const quint64 bad = r.dji.rejected();
        r.log(logRecord(0x0010, kSecond * 9, QByteArray(6, '\0')));
        QCOMPARE(r.dji.rejected(), bad + 1);
    }

    void cameraAndZoom()
    {
        // As recorded: the 24 mm camera at 1x and at its longest, then the 70 mm one at 3x and 9x
        const auto lens = [](int from, int to, int now) {
            QByteArray p(55, '\0');
            put(p, 23, quint16(from));
            put(p, 25, quint16(to));
            put(p, 27, quint16(now));
            put(p, 47, quint16(from));
            return frame(2, 0x87, p);
        };
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        const struct { int from, to, now, camera; double zoom, hfov; } seen[] = {
            {240, 696, 240, 1, 1, 71.6}, {240, 696, 696, 1, 2.9, 27.9}, {720, 2160, 720, 2, 3, 27.8}, {720, 2160, 2160, 2, 9, 9.4}};
        for (const auto &c : seen) {
            r.now += 10;   // a change goes out at once
            r.dji.push(lens(c.from, c.to, c.now));
            QCOMPARE(r.state.cameraId, c.camera);
            QVERIFY(std::abs(r.state.cameraZoom - c.zoom) < 0.01);
            QVERIFY2(std::abs(r.state.cameraHfov - c.hfov) < 0.2, qPrintable(QString::number(r.state.cameraHfov)));
        }
        r.dji.push(lens(720, 2160, 100));
        QCOMPARE(r.dji.rejected(), quint64(1));
        // Photo mode takes the sensor in 4:3, video cuts it to 16:9: as recorded with the 70 mm camera
        const auto area = [](quint32 w, quint32 h) {
            QByteArray p(16, '\0');
            put(p, 0, w);
            put(p, 4, h);
            return frame(2, 0x8A, p);
        };
        r.now += 10;
        r.dji.push(area(9652, 7239) + lens(720, 2160, 720));
        QVERIFY(std::abs(r.state.cameraHfov - 27.8) < 0.1);
        QVERIFY2(std::abs(r.state.cameraVfov - 21.0) < 0.1, qPrintable(QString::number(r.state.cameraVfov)));
        r.now += 10;
        r.dji.push(area(9192, 5171) + lens(720, 2160, 720));   // at once, the zoom being the same
        QVERIFY2(std::abs(r.state.cameraVfov - 15.8) < 0.1, qPrintable(QString::number(r.state.cameraVfov)));
        r.dji.push(area(0, 5171));
        QCOMPARE(r.dji.rejected(), quint64(2));

        // 02:8A with real focal length (um): exact optical FOV for wide (74.17 deg) and tele video crop (26.72 deg)
        const auto areaWithFocal = [](quint32 w, quint32 h, quint32 mode, quint32 foc) {
            QByteArray p(16, '\0');
            put(p, 0, w);
            put(p, 4, h);
            put(p, 8, mode);
            put(p, 12, foc);
            return frame(2, 0x8A, p);
        };
        r.now += 10;
        r.dji.push(areaWithFocal(13107, 9830, 0, 8670) + lens(240, 696, 240));
        QVERIFY2(std::abs(r.state.cameraHfov - 74.17) < 0.05, qPrintable(QString::number(r.state.cameraHfov)));
        QVERIFY2(std::abs(r.state.cameraVfov - 59.10) < 0.05, qPrintable(QString::number(r.state.cameraVfov)));
        r.now += 10;
        r.dji.push(areaWithFocal(9192, 5171, 1, 19350) + lens(720, 2160, 720));
        QVERIFY2(std::abs(r.state.cameraHfov - 26.72) < 0.05, qPrintable(QString::number(r.state.cameraHfov)));
        QVERIFY2(std::abs(r.state.cameraVfov - 15.22) < 0.05, qPrintable(QString::number(r.state.cameraVfov)));

        // Mid-switch 02:87 (from=720 while physical @47 is still 240) is ignored, not rejected
        QByteArray switching(55, '\0');
        put(switching, 23, quint16(720));
        put(switching, 25, quint16(2160));
        put(switching, 27, quint16(720));
        put(switching, 47, quint16(240));
        r.dji.push(frame(2, 0x87, switching));
        QCOMPARE(r.dji.rejected(), quint64(2));
    }

    void cameraStatusAndCapture()
    {
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        // 02:80: video mode, recording active (bits 6-7 = 2), 4 s recorded, 43239 MiB total / 24934 MiB free
        QByteArray st(60, '\0');
        st[0] = char(0x80);
        st[4] = 1;
        put(st, 5, quint32(43239));
        put(st, 9, quint32(24934));
        put(st, 29, quint16(4));
        r.dji.push(frame(2, 0x80, st));
        bool sawCapture = false, sawStorage = false;
        for (const mavlink_message_t &m : r.got) {
            if (m.msgid == MAVLINK_MSG_ID_CAMERA_CAPTURE_STATUS) {
                mavlink_camera_capture_status_t c;
                mavlink_msg_camera_capture_status_decode(&m, &c);
                QCOMPARE(c.video_status, uint8_t(1));
                QCOMPARE(c.recording_time_ms, uint32_t(4000));
                QCOMPARE(c.available_capacity, 24934.f);
                sawCapture = true;
            } else if (m.msgid == MAVLINK_MSG_ID_STORAGE_INFORMATION) {
                mavlink_storage_information_t s;
                mavlink_msg_storage_information_decode(&m, &s);
                QCOMPARE(s.total_capacity, 43239.f);
                QCOMPARE(s.available_capacity, 24934.f);
                sawStorage = true;
            }
        }
        QVERIFY(sawCapture && sawStorage);

        // 02:84: JPG saved emits CAMERA_IMAGE_CAPTURED; DNG (type 1) does not duplicate it
        QByteArray saved(58, '\0');
        saved[0] = 0;
        put(saved, 19, quint16(160));
        r.got.clear();
        r.dji.push(frame(2, 0x84, saved));
        QCOMPARE(r.got.size(), 1);
        QCOMPARE(r.got[0].msgid, uint32_t(MAVLINK_MSG_ID_CAMERA_IMAGE_CAPTURED));
        mavlink_camera_image_captured_t cap;
        mavlink_msg_camera_image_captured_decode(&r.got[0], &cap);
        QCOMPARE(cap.image_index, 160);
        saved[0] = 1;
        r.dji.push(frame(2, 0x84, saved));
        QCOMPARE(r.got.size(), 1);
        // Pictures saved as DNG alone count too, videos do not
        put(saved, 19, quint16(161));
        r.dji.push(frame(2, 0x84, saved));
        QCOMPARE(r.got.size(), 2);
        saved[0] = 3;
        put(saved, 19, quint16(162));
        r.dji.push(frame(2, 0x84, saved));
        QCOMPARE(r.got.size(), 2);
    }

    void radioStatusRcAndAdsb()
    {
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        // 09:08: local 90% (0x5A), remote 70% (0xC6 = 0x80 | 70)
        r.dji.push(frame(0x09, 0x08, QByteArray("\x5a", 1)));
        QVERIFY(r.state.rssi.has_value());
        QCOMPARE(*r.state.rssi, 229);
        QCOMPARE(r.state.linkQuality, 90.0);
        r.now += 100;
        r.dji.push(frame(0x09, 0x08, QByteArray("\xc6", 1)));
        QVERIFY(r.state.remRssi.has_value());
        QCOMPARE(*r.state.remRssi, 178);
        QCOMPARE(r.state.linkQuality, 70.0);

        // 06:AE: sticks centered (1024) except throttle at 1684 (2000 PWM), mode switch Cine (2 -> 2000 PWM)
        QByteArray rc(17, '\0');
        rc[2] = 2;
        for (int i = 0; i < 6; ++i) put(rc, 5 + i * 2, quint16(i == 2 ? 1684 : 1024));
        r.dji.push(frame(0x06, 0xAE, rc));
        QCOMPARE(r.state.rcChannels[0], 1500);
        QCOMPARE(r.state.rcChannels[2], 2000);
        QCOMPARE(r.state.rcChannels[6], 2000);

        // 11:08: AirSense, an aircraft that is not there, low in high pressure: its altitude is under zero
        const auto airSense = [](const char *icao, double lat, double lon, int heading, int alt, int speed) {
            QByteArray p(28, '\0');
            p[1] = 1;
            p.replace(2, 6, icao);
            put(p, 10, qint32(std::lround(lat * 1e6)));
            put(p, 14, qint32(std::lround(lon * 1e6)));
            put(p, 18, quint16(heading));
            put(p, 20, qint16(alt));
            put(p, 22, quint16(speed));
            return p;
        };
        r.dji.push(frame(0x11, 0x08, airSense("abc123", 47.5, 11.25, 2527, -28, 76)));
        QCOMPARE(r.state.traffic.size(), std::size_t(1));
        const TrafficEntry &t = r.state.traffic[0];
        QCOMPARE(t.icao24, QStringLiteral("abc123"));
        QVERIFY(t.callsign.isEmpty());   // not sent: the code is not one
        QVERIFY(std::abs(t.lat - 47.5) < 1e-6 && std::abs(t.lon - 11.25) < 1e-6);
        QCOMPARE(t.alt, -28.0);
        QCOMPARE(t.heading, 252.7);
        QCOMPARE(t.velocity, 76.0);
        // Its callsign, known from somewhere else, stays
        r.state.traffic[0].callsign = QStringLiteral("TEST1");
        r.dji.push(frame(0x11, 0x08, airSense("abc123", 47.51, 11.25, 2527, 300, 76)));
        QCOMPARE(r.state.traffic[0].callsign, QStringLiteral("TEST1"));
        QCOMPARE(r.state.traffic[0].alt, 300.0);

        // 0D:01 Air 3S layout: reply bit clear (0x00), status byte still present at offset 0 (4490 mAh, 7 cycles)
        const QByteArray sheet = QByteArray::fromHex("00008a11000007006c390000ce5a0000");
        r.dji.push(frame(0x0D, 0x01, sheet, 0x00, 0xA2));
        QCOMPARE(r.dji.rejected(), quint64(0));
        r.dji.push(frame(0x0D, 0x02, battery(false), 0x00, 0x0B));
        QCOMPARE(r.state.batteries[0].cycles, 7);
    }

    void motorsFromTheFlightLog()
    {
        Rig r;
        const QByteArray head("\x01\x02\x00", 3);
        const QByteArray motors = motorData({4781, 4953, 3843, 4184}, {35, 37, 29, 31});
        const QByteArray other = logRecord(0x8000, 100, "text of the aircraft");
        r.dji.push(frame(3, 0xD7, head + other + logRecord(0x276A, 0x123456F3, motors) + other));
        // Outputs in ArduPilot's order: front right, rear left, front left, rear right
        QCOMPARE(r.state.servoOutputs[0], std::uint16_t(1350));
        QCOMPARE(r.state.servoOutputs[1], std::uint16_t(1290));
        QCOMPARE(r.state.servoOutputs[2], std::uint16_t(1370));
        QCOMPARE(r.state.servoOutputs[3], std::uint16_t(1310));
        QCOMPARE(r.state.escRpm(1, r.now), std::optional<double>(4781));
        QCOMPARE(r.state.escRpm(2, r.now), std::optional<double>(3843));
        QCOMPARE(r.state.escRpm(3, r.now), std::optional<double>(4953));
        QCOMPARE(r.state.escRpm(4, r.now), std::optional<double>(4184));
        // The same record again, then an older one: no news
        r.now += 200;
        r.dji.push(frame(3, 0x8F, head + logRecord(0x276A, 0x123456F3, motors)));
        r.dji.push(frame(3, 0xD7, head + logRecord(0x276A, 0x12340000, motors)));
        QCOMPARE(r.count(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW), 1);
        // A broken one is not shown
        QByteArray bad = logRecord(0x276A, 0x12400000, motors);
        bad[60] = char(bad[60] ^ 1);
        r.dji.push(frame(3, 0xD7, head + bad));
        QCOMPARE(r.count(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW), 1);
        // The aircraft started again: its clock too
        r.dji.push(frame(3, 0xD7, head + logRecord(0x276A, 1000, motors)));
        QCOMPARE(r.count(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW), 2);
        // Gone quiet: the motors are not known any more
        QVERIFY(!r.state.escRpm(1, r.now + 5000));
    }

    void sensorsFromTheFlightLog()
    {
        Rig r;
        r.log(logRecord(0x0801, kSecond, imuData(-93.2, {0.1f, 0, -1}, 0.5f)) + logRecord(0x0800, kSecond, imuData(-93.2, {0, 0, -1}, 0)));
        QCOMPARE(r.reading("INERTIAL UNITS", "ACC 1"), QStringLiteral("0.00 0.00 -9.81"));
        QCOMPARE(r.reading("INERTIAL UNITS", "ACC 2"), QStringLiteral("0.98 0.00 -9.81"));
        QCOMPARE(r.reading("INERTIAL UNITS", "GYRO 2"), QStringLiteral("0.0 0.0 28.6"));
        QCOMPARE(r.reading("INERTIAL UNITS", "TEMP 2"), QStringLiteral("65.0"));
        QCOMPARE(r.reading("COMPASS", "X Y Z 2"), QStringLiteral("20.0 -10.0 40.0"));   // uT
        // 93.2 m under the zero of the standard atmosphere
        QCOMPARE(r.reading("BAROMETER", "PRESSURE").left(6), QStringLiteral("1024.5"));
        QCOMPARE(r.reading("BAROMETER", "TEMP"), QStringLiteral("24.2"));

        // At rest no vibration; shaken by 0.1 g at every sample some, on that axis alone
        quint32 tick = kSecond;
        const auto shake = [&](float g) {
            for (int i = 0; i < 60; ++i) {
                r.now += 60;
                tick += kSecond * 60 / 1000;
                r.log(logRecord(0x0801, tick, imuData(-93.2, {i % 2 ? g : -g, 0, -1}, 0)));
            }
        };
        shake(0);
        QVERIFY(r.state.vibX < 0.02);
        shake(0.1f);
        QVERIFY2(r.state.vibX > 0.6 && r.state.vibX < 1.2, qPrintable(QString::number(r.state.vibX)));
        QVERIFY(r.state.vibY < 0.001 && r.state.vibZ < 0.001);

        // The processor: its load with the state of the system, its temperature in a text
        QByteArray cpu(6, '\0');
        put(cpu, 0, quint32(8156));
        r.log(logRecord(0xCE30, tick, cpu));
        r.dji.push(frame(3, 0x43, osd({})));
        QCOMPARE(r.reading("FLIGHT COMPUTER", "CPU LOAD"), QStringLiteral("82"));
        r.dji.push(frame(0, 0x10, "[temperature]: \ntemperature_group: \t\t\te3: 486, 453, 480, \ns2: 579, 470, \t\t\tddr: 445, \n"));
        QCOMPARE(r.reading("FLIGHT COMPUTER", "TEMP"), QStringLiteral("48.6"));
        r.now += 30000;
        r.dji.push(frame(3, 0x43, osd({})));
        QVERIFY(r.reading("FLIGHT COMPUTER", "CPU LOAD").isEmpty());

        // Not the numbers of an accelerometer: refused
        const quint64 bad = r.dji.rejected();
        r.log(logRecord(0x0801, tick + kSecond, imuData(0, {NAN, 0, -1}, 0)));
        QCOMPARE(r.dji.rejected(), bad + 1);
    }

    void receiverFromTheFlightLog()
    {
        Rig r;
        r.dji.push(frame(3, 0x43, osd({})));
        QCOMPARE(r.state.gpsHdop, 99.9);   // not known until the log comes
        QCOMPARE(r.state.gpsVdop, 99.9);
        QByteArray receiver(28, '\0'), signal(160, '\0');
        receiver[16] = 28;
        receiver[17] = 1;
        signal[3] = char(0x80 | 40);
        signal[9] = char(0x80 | 30);
        signal[12] = 45;   // heard, not in use
        r.log(logRecord(0x0830, kSecond, gnssData(45.5, 9.25, 0)) + logRecord(0x083C, kSecond, receiver) + logRecord(0x0840, kSecond, signal));
        r.now += 1000;
        r.dji.push(frame(3, 0x43, osd({})));
        QCOMPARE(r.state.gpsHdop, 0.53);
        QCOMPARE(r.state.gpsVdop, 0.76);   // sqrt(0.93² - 0.53²)
        QCOMPARE(r.state.gpsNumSat, 27);
        QCOMPARE(r.state.gpsFix, 3);
        QCOMPARE(r.reading("SATELLITE RECEIVER", "VDOP"), QStringLiteral("0.76"));
        QCOMPARE(r.reading("SATELLITE RECEIVER", "ACCURACY H"), QStringLiteral("0.52"));
        QCOMPARE(r.reading("SATELLITE RECEIVER", "ACCURACY V"), QStringLiteral("0.33"));
        QCOMPARE(r.reading("SATELLITE RECEIVER", "SPEED ACCURACY"), QStringLiteral("0.12"));
        QCOMPARE(r.reading("SATELLITE RECEIVER", "INTERFERENCE"), QStringLiteral("28"));
        QCOMPARE(r.reading("SATELLITE RECEIVER", "SIGNAL"), QStringLiteral("35.0"));
        // The log gone quiet
        r.now += 6000;
        r.dji.push(frame(3, 0x43, osd({})));
        QCOMPARE(r.state.gpsHdop, 99.9);
    }

    void filterAgainstTheSensors()
    {
        Rig r;
        constexpr double kMetre = 1 / 111194.93;   // of latitude, deg
        const auto second = [&](int n, double gnssNorth, float filterNorth, float vn) {
            const quint32 t = quint32(n) * kSecond;
            r.now += 1000;
            r.log(logRecord(0x0801, t, imuData(20, {0, 0, -1}, 0)));
            // The GNSS on either side of the filter's record, moving north at 1 m/s
            r.log(logRecord(0x0830, t - kSecond / 10, gnssData(45.5 + (gnssNorth - 0.1) * kMetre, 9.25, 100)));
            r.log(logRecord(0x08A3, t, filterData(filterNorth, 7, -21.5f, vn)));
            r.log(logRecord(0x0830, t + kSecond / 10, gnssData(45.5 + (gnssNorth + 0.1) * kMetre, 9.25, 100)));
        };
        second(1, 0, 3, 1);
        auto d = r.vect(dji::kEkfDiff);
        QVERIFY(d);
        // Its zero is not the GNSS's: the first reading says where it is
        QVERIFY(std::abs((*d)[0]) < 1e-3 && std::abs((*d)[1]) < 1e-3 && std::abs((*d)[2] - 1.5) < 1e-3);
        second(2, 1, 6, 1.25f);   // 3 m on, the GNSS 1 m
        d = r.vect(dji::kEkfDiff);
        QVERIFY2(std::abs((*d)[0] - 0.25) < 1e-3 && std::abs((*d)[1] - 2) < 0.02, qPrintable(QString::number((*d)[1])));
        QVERIFY(std::abs(r.state.ekfDiff.horizontal - 2) < 0.02);
        second(3, 2, 5000, 1);    // the aircraft moved its zero
        QVERIFY(std::abs((*r.vect(dji::kEkfDiff))[1]) < 1e-3);
        QCOMPARE((*r.vect(dji::kEkfGyroBias))[0], 0.001f);
        QCOMPARE((*r.vect(dji::kEkfAccelBias))[0], -0.015f);
        // No GNSS: the height alone
        r.now += 1000;
        r.log(logRecord(0x0801, 4 * kSecond, imuData(20, {0, 0, -1}, 0)) + logRecord(0x08A3, 4 * kSecond, filterData(5001, 7, -21, 0)));
        r.log(logRecord(0x08A3, 5 * kSecond, filterData(5001, 7, -21, 0)));
        d = r.vect(dji::kEkfDiff);
        QVERIFY(std::isnan((*d)[0]) && std::isnan((*d)[1]) && std::abs((*d)[2] - 1) < 1e-3);
        // No variances are made up
        QCOMPARE(r.count(MAVLINK_MSG_ID_EKF_STATUS_REPORT), 0);
    }

    void modesKeepTheirNamesInALog()
    {
        // The same heartbeat in a replayed .tlog: no DJI link, and 6 is RTL on a copter
        QCOMPARE(modes::name(dji::kModeBase | 6, MAV_TYPE_QUADROTOR, QStringLiteral("none")), QStringLiteral("GPS"));
        QCOMPARE(modes::name(6, MAV_TYPE_QUADROTOR, QStringLiteral("none")), QStringLiteral("RTL"));
        QVERIFY(modes::available(MAV_TYPE_QUADROTOR, QStringLiteral("dji-tcp")).isEmpty());
        QCOMPARE(modes::number(QStringLiteral("SPORT"), MAV_TYPE_QUADROTOR, QStringLiteral("dji-tcp")), -1);
    }

    void linkTypesAndEcosystem()
    {
        using linktype::Protocol;
        std::set<QString> ids;
        for (const linktype::LinkType &t : linktype::all()) {
            QVERIFY(ids.insert(QLatin1String(t.id)).second);
            QCOMPARE(linktype::protocolOf(QLatin1String(t.id)), t.protocol);
        }
        QVERIFY(linktype::speaksMavlink(QStringLiteral("mavlink-lte")));
        QVERIFY(!linktype::speaksMavlink(QStringLiteral("none")));
        QVERIFY(linktype::receiveOnly(QStringLiteral("dji-udp")));
        QVERIFY(!linktype::recorded(QStringLiteral("msp-serial")));

        // From the link before the first heartbeat, from the mode number in a recording
        QVERIFY(ecosystemOf(0, QStringLiteral("dji-serial")).receiveOnly);
        QVERIFY(ecosystemOf(dji::kModeBase + 6, QStringLiteral("none")).id == Ecosystem::Id::Dji);
        QVERIFY(ecosystemOf(5, QStringLiteral("msp-tcp")).id == Ecosystem::Id::Msp);
        const Ecosystem &ap = ecosystemOf(5, QStringLiteral("mavlink-udp"));
        QVERIFY(!ap.receiveOnly && !ap.heightFromTakeoff && !ap.smoothedVibration);
    }

    /// The model comes from the catalogue: a row without figures draws no ends, an unknown type still flies.
    void aircraftOfTheCatalogue()
    {
        const auto fly = [](int type) {
            auto r = std::make_unique<Rig>();
            QByteArray p = osd({});
            p[48] = char(type);
            r->dji.push(frame(3, 0x43, p));
            r->dji.push(frame(4, 5, QByteArray(49, '\0')));
            return r;
        };
        const auto air3s = fly(105);
        QCOMPARE(air3s->state.modelName, QStringLiteral("DJI Air 3S"));
        QVERIFY(air3s->state.gimbalLimits.has_value());
        QVERIFY(std::abs(air3s->state.gimbalLimits->pitchMax - 60 * kRadPerDeg) < 1e-6);
        const auto mini = fly(93);
        QCOMPARE(mini->state.modelName, QStringLiteral("DJI Mini 4 Pro"));
        QVERIFY(mini->state.gimbal.time != 0);
        QVERIFY(!mini->state.gimbalLimits.has_value());
        const auto other = fly(77);
        QCOMPARE(other->state.modelName, QStringLiteral("DJI aircraft (type 77)"));
        QVERIFY(other->state.lat > 45);
        QVERIFY(other->state.firmwareVersion.isEmpty());
    }

    /// Two controllers on one UDP port and an autopilot with system id 1: three vehicles, none turned away.
    void besideOtherVehicles()
    {
        QTemporaryDir data;
        qputenv("CORV_DATA_ROOT", data.path().toLocal8Bit());
        LinkManager link(nullptr);
        std::set<int> systems;
        connect(&link, &LinkManager::message, this, [&](const MavMessage &m) { systems.insert(m.sysid()); });
        QSignalSpy warning(&link, &LinkManager::linkWarning);

        mavlink_message_t hb;
        mavlink_msg_heartbeat_pack(1, 1, &hb, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_ARDUPILOTMEGA, 81, 5, MAV_STATE_ACTIVE);
        MavMessage ap;
        ap.msg = hb;
        link.injectLive(ap, QStringLiteral("ap"), QStringLiteral("radio"));

        QUdpSocket probe;
        QVERIFY(probe.bind(QHostAddress::LocalHost, 0));
        const quint16 port = probe.localPort();
        probe.close();
        link.open(QStringLiteral("dji-udp"), {}, port);
        QUdpSocket a, b, again;
        QVERIFY(a.bind(QHostAddress(QStringLiteral("127.0.0.1"))));
        a.writeDatagram(line(3, 0x43, osd({})), QHostAddress::LocalHost, port);
        QTRY_VERIFY(systems.count(101) == 1);
        // The bridge started again comes from another port of the same address: the same aircraft
        QVERIFY(again.bind(QHostAddress(QStringLiteral("127.0.0.1"))));
        again.writeDatagram(line(3, 0x43, osd({})), QHostAddress::LocalHost, port);
        if (b.bind(QHostAddress(QStringLiteral("127.0.0.2")))) {   // not every system has it
            b.writeDatagram(line(3, 0x43, osd({})), QHostAddress::LocalHost, port);
            QTRY_VERIFY(systems.count(102) == 1);
        }
        QTest::qWait(100);
        QVERIFY(systems.count(1) == 1);
        QVERIFY(systems.count(103) == 0);
        QCOMPARE(warning.size(), 0);
        link.disconnectLink();
    }

    void linkOnlyListens()
    {
        QTemporaryDir data;
        qputenv("CORV_DATA_ROOT", data.path().toLocal8Bit());
        QTcpServer bridge;
        QVERIFY(bridge.listen(QHostAddress::LocalHost));
        LinkManager link(nullptr);
        QList<MavMessage> got;
        QByteArray forwarded;
        connect(&link, &LinkManager::message, this, [&](const MavMessage &m) { got << m; });
        connect(&link, &LinkManager::rawFrame, this, [&](const QByteArray &b) { forwarded += b; });
        QSignalSpy arduPilot(&link, &LinkManager::arduPilotFrame);
        QSignalSpy warning(&link, &LinkManager::linkWarning);
        qputenv("CORV_NO_ADB", "1");   // its server, started here, would keep the output of the test open
        link.open(QStringLiteral("dji-tcp"), QStringLiteral("127.0.0.1"), bridge.serverPort());
        QCOMPARE(link.connectionType(), QStringLiteral("dji-tcp"));
        QVERIFY(bridge.hasPendingConnections() || bridge.waitForNewConnection(2000));
        QTcpSocket *peer = bridge.nextPendingConnection();
        peer->write(line(3, 0x44, home(45.5, 9.25, 1200.f)) + line(3, 0x43, osd({})));
        QTRY_VERIFY(got.size() > 4);

        // What is recorded and forwarded is valid MAVLink, in sequence
        QList<int> seqs;
        MavlinkParser parser([&](const mavlink_message_t &m, const QByteArray &) { seqs << m.seq; });
        parser.push(reinterpret_cast<const uint8_t *>(forwarded.constData()), forwarded.size());
        QCOMPARE(seqs.size(), got.size());
        for (int i = 0; i < seqs.size(); ++i) QCOMPARE(seqs[i], i);

        mavlink_message_t arm;
        mavlink_msg_command_long_pack(255, 190, &arm, dji::kFirstSystemId, 1, MAV_CMD_COMPONENT_ARM_DISARM, 0, 1, 0, 0, 0, 0, 0, 0);
        link.send(arm);
        link.sendRaw("rtcm");
        link.sendToArduPilot(dji::kFirstSystemId, MavlinkParser::serialize(arm));   // the forward to ArduConfigurator
        QCOMPARE(arduPilot.size(), 0);
        QCOMPARE(warning.size(), 1);
        // Longer than the 1 Hz heartbeat of the other links
        QTest::qWait(2300);
        QCOMPARE(peer->bytesAvailable(), 0);
        link.disconnectLink();
        QTRY_COMPARE(peer->state(), QAbstractSocket::UnconnectedState);
        QCOMPARE(peer->bytesAvailable(), 0);
        QVERIFY(!QDir(data.path()).entryInfoList().isEmpty());
    }

    // Whole flights, by hand: CORV_DJI_RECORDINGS=<folder of *.ndjson captures of the bridge>. They
    // hold positions and serial numbers, so they are not in this repository
    void realRecordings()
    {
        const QDir dir(qEnvironmentVariable("CORV_DJI_RECORDINGS"));
        if (!qEnvironmentVariableIsSet("CORV_DJI_RECORDINGS")) QSKIP("CORV_DJI_RECORDINGS not set");
        const QStringList files = dir.entryList({QStringLiteral("*.ndjson")}, QDir::Files);
        QVERIFY(!files.isEmpty());
        for (const QString &name : files) {
            QFile f(dir.filePath(name));
            QVERIFY(f.open(QIODevice::ReadOnly));
            Rig r;
            std::set<QString> unknown;
            double lat = 0, lon = 0, jump = 0;
            while (!f.atEnd()) {
                const QByteArray l = f.readLine();
                if (const qsizetype at = l.indexOf("\"t\":"); at >= 0)
                    if (const qint64 ms = std::atoll(l.constData() + at + 4); ms > 0) r.now = ms;
                r.dji.push(l);
                const VehicleState &s = r.state;
                if (!s.posTime || (s.lat == 0 && s.lon == 0)) continue;
                QVERIFY2(std::isfinite(s.lat) && std::isfinite(s.rawAlt) && std::isfinite(s.roll) && std::isfinite(s.yaw), qPrintable(name));
                if (lat != 0) jump = std::max(jump, std::hypot(s.lat - lat, (s.lon - lon) * std::cos(lat * kRadPerDeg)) * 111320);
                lat = s.lat;
                lon = s.lon;
                if (const QString mode = modes::name(s.customMode, s.vehicleType, s.connectionType); mode.isEmpty() || mode.contains(u'?')) unknown.insert(mode);
            }
            qInfo() << name << "osd" << r.dji.osdFrames() << "messages" << r.got.size() << "rejected" << r.dji.rejected() << "longest step" << jump << "m";
            QVERIFY2(r.dji.osdFrames() > 1000, qPrintable(name));
            QVERIFY2(r.dji.rejected() * 1000 < r.dji.osdFrames() * 2, qPrintable(name));
            QVERIFY2(unknown.empty(), qPrintable(name));
            QVERIFY2(r.state.batteryVoltage > 10 && r.state.batteryVoltage < 20, qPrintable(name));
            QVERIFY2(r.state.gimbal.time > 0 && r.state.homeLat.has_value(), qPrintable(name));
        }
    }
};

QTEST_GUILESS_MAIN(TstDji)
#include "tst_dji.moc"
