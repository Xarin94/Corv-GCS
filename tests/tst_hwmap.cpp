// HwMap: parameters and messages of an ArduPilot into the tree of the FUNCTIONAL VIEW,
// and DroneCanNodes, the frames of a DroneCAN bus into its nodes.
#include "vehicle/HwMap.h"
#include "vehicle/ParamMeta.h"

#include <QHash>
#include <QTest>
#include <QtEndian>

using namespace corv;
using namespace corv::hw;

namespace {

using Params = QHash<QString, double>;

struct Rig {
    Params p;
    Live live;
    bool armed = false;
    QString cls = QStringLiteral("Copter");

    Rig() { live.now = 100000; }
    Map build() const
    {
        Input in;
        in.param = [this](const QString &n) -> std::optional<double> {
            const auto it = p.find(n);
            return it == p.end() ? std::nullopt : std::optional<double>(*it);
        };
        in.label = [this](const QString &n, double v) {
            const ParamInfo *i = ParamMeta::instance().find(n, cls);
            return i ? i->valueLabel(v) : QString();
        };
        in.bits = [this](const QString &n, double v) {
            const ParamInfo *i = ParamMeta::instance().find(n, cls);
            return i ? i->bitsLabel(qint64(v)) : QString();
        };
        in.alive = true;
        in.armed = armed;
        return hw::build(in, live);
    }
    void sys(quint32 present, quint32 health)
    {
        mavlink_message_t m;
        mavlink_msg_sys_status_pack(1, 1, &m, present, present, health, 100, 12000, 100, 80, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        live.ingest(m, live.now);
    }
    void uart(int n, double rx, double tx)
    {
        if (!live.uarts) live.uarts = QMap<int, UartRate>{};
        (*live.uarts)[n] = {QStringLiteral("UART%1").arg(n), tx, rx, 0};
    }
};

const Bus *bus(const Map &m, const char *id)
{
    for (const Bus &b : m.buses)
        if (b.node.id == QLatin1String(id)) return &b;
    return nullptr;
}
const Node *device(const Map &m, const char *busId, const char *id)
{
    if (const Bus *b = bus(m, busId))
        for (const Node &d : b->devices)
            if (d.id == QLatin1String(id)) return &d;
    return nullptr;
}
const Node *named(const QList<Node> &l, const char *id)
{
    for (const Node &n : l)
        if (n.id == QLatin1String(id)) return &n;
    return nullptr;
}
QString factOf(const Node &n, const char *name)
{
    for (const Fact &f : n.facts)
        if (f.name == QLatin1String(name)) return f.value;
    return {};
}

} // namespace

class TstHwMap : public QObject
{
    Q_OBJECT
private slots:
    // Every driver ArduPilot documents has its bus here, on every firmware
    void everyDocumentedDriver()
    {
        const QHash<QString, QStringList> params = {
            {"gps", {"GPS1_TYPE", "GPS_TYPE"}}, {"rngfnd", {"RNGFND1_TYPE"}}, {"prx", {"PRX1_TYPE"}}, {"flow", {"FLOW_TYPE"}}, {"arspd", {"ARSPD_TYPE"}},
            {"batt", {"BATT_MONITOR"}}, {"rpm", {"RPM1_TYPE"}}, {"temp", {"TEMP1_TYPE"}}, {"efi", {"EFI_TYPE"}}, {"gen", {"GEN_TYPE"}}, {"winch", {"WINCH_TYPE"}},
            {"viso", {"VISO_TYPE"}}, {"bcn", {"BCN_TYPE"}}, {"mnt", {"MNT1_TYPE"}}, {"cam", {"CAM1_TYPE"}}, {"adsb", {"ADSB_TYPE"}}, {"ais", {"AIS_TYPE"}},
            {"eahrs", {"EAHRS_TYPE"}}, {"plnd", {"PLND_TYPE"}}, {"wndvn", {"WNDVN_TYPE"}}, {"wndspd", {"WNDVN_SPEED_TYPE"}}, {"wenc", {"WENC_TYPE"}},
            {"trq", {"TRQ1_TYPE", "TRQD_TYPE"}}, {"osd", {"OSD_TYPE"}}, {"disp", {"NTF_DISPLAY_TYPE"}}, {"grip", {"GRIP_TYPE"}}, {"leak", {"LEAK1_TYPE"}}};
        for (const QString &family : driverFamilies()) {
            QVERIFY2(params.contains(family), qPrintable(family));
            const auto types = driverTypes(family);
            int seen = 0;
            for (const QString &name : params[family])
                for (const char *cls : {"Copter", "Plane", "Rover", "Sub"}) {
                    const ParamInfo *info = ParamMeta::instance().find(name, QLatin1String(cls));
                    if (!info) continue;
                    for (const auto &[value, label] : info->values) {
                        if (value < 0 || (value == 0 && family != QLatin1String("leak"))) continue;
                        // An addition of the fork the bundled tables come from may have no driver in ArduPilot yet
                        QVERIFY2(types.contains(int(value)), qPrintable(QStringLiteral("%1 %2 %3").arg(name).arg(value).arg(label)));
                        ++seen;
                    }
                }
            QVERIFY2(seen > 0, qPrintable(family));
        }
    }

    // A port for each serial receiver, in order; the one with none is told
    void serialPortsInOrder()
    {
        Rig r;
        r.p = {{"SERIAL0_PROTOCOL", 2}, {"SERIAL0_BAUD", 115}, {"SERIAL1_PROTOCOL", 2}, {"SERIAL1_BAUD", 57}, {"SERIAL2_PROTOCOL", 9}, {"SERIAL2_BAUD", 115},
               {"SERIAL3_PROTOCOL", 5}, {"SERIAL3_BAUD", 230}, {"SERIAL4_PROTOCOL", 5}, {"SERIAL4_BAUD", 38}, {"SERIAL5_PROTOCOL", -1}, {"SERIAL5_BAUD", 57},
               {"GPS1_TYPE", 9}, {"GPS2_TYPE", 2}, {"RNGFND1_TYPE", 7}, {"RNGFND1_ADDR", 0x66}, {"RNGFND2_TYPE", 20}, {"RNGFND3_TYPE", 8},
               {"CAN_P1_DRIVER", 1}, {"CAN_D1_PROTOCOL", 1}, {"CAN_P1_BITRATE", 1000000}, {"CAN_D1_UC_NODE", 10}, {"GPS1_CAN_NODEID", 125}};
        const Map m = r.build();
        // The first serial GPS is the second GPS: the first is on CAN
        QVERIFY(device(m, "serial3", "gps2"));
        QCOMPARE(device(m, "serial3", "gps2")->detail, QStringLiteral("230400 Bd"));
        QVERIFY(device(m, "can1", "gps1"));
        QCOMPARE(device(m, "can1", "gps1")->detail, QStringLiteral("node 125"));
        // The second GPS port has nobody reading it
        QCOMPARE(bus(m, "serial4")->devices.size(), 1);
        QCOMPARE(bus(m, "serial4")->devices[0].state, State::Dead);
        // The I2C rangefinder takes no port, so the first serial one has the first
        QVERIFY(device(m, "serial2", "rngfnd2"));
        QCOMPARE(device(m, "i2cany", "rngfnd1")->detail, QStringLiteral("0x66"));
        QVERIFY(device(m, "none", "rngfnd3"));
        QCOMPARE(device(m, "none", "rngfnd3")->state, State::Dead);
        QCOMPARE(m.freePorts, QStringList{QStringLiteral("SERIAL5")});
        QCOMPARE(bus(m, "can1")->node.detail, QStringLiteral("1 Mbit/s"));
        // MAVLink channels count the MAVLink ports
        QCOMPARE(device(m, "serial1", "serial1link")->title, QStringLiteral("MAVLINK 1"));
        // Nothing was heard: nothing is alive, and nothing is dead for that alone
        QCOMPARE(device(m, "serial3", "gps2")->state, State::Unknown);
    }

    void portTraffic()
    {
        Rig r;
        r.p = {{"SERIAL1_PROTOCOL", 2}, {"SERIAL1_BAUD", 57}, {"SERIAL2_PROTOCOL", 9}, {"SERIAL2_BAUD", 115}, {"SERIAL4_PROTOCOL", 20}, {"SERIAL4_BAUD", 9}, {"RNGFND1_TYPE", 20}};
        r.uart(1, 0, 900);
        r.uart(2, 400, 0);
        r.uart(4, 0, 120);
        Map m = r.build();
        QCOMPARE(bus(m, "serial1")->node.state, State::Dead);   // transmits, nobody answers
        QCOMPARE(bus(m, "serial2")->node.state, State::Ok);
        QCOMPARE(device(m, "serial2", "rngfnd1")->state, State::Ok);
        QCOMPARE(bus(m, "serial4")->node.state, State::Ok);     // an output is heard by nobody we know of
        QCOMPARE(bus(m, "serial2")->node.detail, QStringLiteral("UART2 · 115200 Bd"));
        // The bytes come and the sensor gives no distance: its own evidence wins
        r.live.askedAt = r.live.now - 20000;
        m = r.build();
        QCOMPARE(device(m, "serial2", "rngfnd1")->state, State::Dead);
        QCOMPARE(bus(m, "serial2")->node.state, State::Ok);
        mavlink_message_t d;
        mavlink_msg_distance_sensor_pack(1, 1, &d, 0, 10, 1200, 152, 0, 0, 25, 0, 0, 0, nullptr, 0);
        r.live.ingest(d, r.live.now);
        m = r.build();
        QCOMPARE(device(m, "serial2", "rngfnd1")->state, State::Ok);
        QCOMPARE(device(m, "serial2", "rngfnd1")->reading, QStringLiteral("1.52 m"));
    }

    void uartsFile()
    {
        const QByteArray board = "UARTV1\nSERIAL0 OTG1  TX*=       0 RX*=       0 TXBD=     0 RXBD=     0 RXDRP=       0 FE=0 OE=0 NE=0 FlowCtrl=0\n"
                                 "SERIAL1 UART7 TX*=    9000 RX*=    1200 TXBD= 30000 RXBD=  4000 RXDRP=       7 FE=0 OE=0 NE=0 FlowCtrl=2\n"
                                 "SERIAL3 UART1 TX =       0 RX =       3 TXBD=     0 RXBD=     0 RXDRP=       0 FlowCtrl=0\nIOMCU   UART6 TX*= 1 RX*= 1\n";
        const auto u = parseUarts(board, 3);
        QCOMPARE(u.size(), 3);
        QCOMPARE(u[1].hardware, QStringLiteral("UART7"));
        QCOMPARE(u[1].tx, 3000.0);
        QCOMPARE(u[1].rx, 400.0);
        QCOMPARE(u[1].dropped, 7ull);
        QVERIFY(u[3].rx > 0);
        QCOMPARE(u[0].hardware, QStringLiteral("OTG1"));
        const auto s = parseUarts("UARTV1\nSERIAL0 TX=   46000 RX=     500 TXBD=230000 RXBD=  2500 connected     (tcp:0:wait)\n", 2);
        QCOMPARE(s[0].hardware, QString());
        QCOMPARE(s[0].tx, 23000.0);
        const auto c = parseCanStats("------- Clock Config -------\nCAN_CLK_FREQ:   80MHz\ntx_success:     120\nrx_received:    4567\nrx_errors:      2\n");
        QCOMPARE(c[QStringLiteral("rx_received")], 4567ull);
        QCOMPARE(c.size(), 3);
    }

    // The chips and buses of the device ids, as COMPASS_DEV_ID and the others carry them
    void deviceIds()
    {
        // 97539: DroneCAN bus 0, node 125, sensor id 1 - a Here3 and the like
        const DevId d = DevId::of(97539);
        QCOMPARE(d.bus, 3);
        QCOMPARE(d.number, 0);
        QCOMPARE(d.address, 125);
        QCOMPARE(chipName(QStringLiteral("imu"), DevId::of(3408138).type), QStringLiteral("ICM42688"));
        QCOMPARE(boardName(140), QStringLiteral("CUBEORANGE"));

        Rig r;
        const auto i2c = [](int b, int a, int t) { return double(1 | (b << 3) | (a << 8) | (t << 16)); };
        r.p = {{"INS_ACC_ID", 3408138}, {"INS_GYR_ID", 3408138}, {"INS_ACC2_ID", 0}, {"COMPASS_ENABLE", 1}, {"COMPASS_DEV_ID", i2c(1, 0x0E, 10)}, {"COMPASS_EXTERNAL", 1},
               {"COMPASS_USE", 1}, {"COMPASS_DEV_ID2", i2c(0, 0x0C, 9)}, {"COMPASS_EXTERN2", 0}, {"BARO1_DEVID", i2c(0, 0x77, 11)}, {"BARO_PRIMARY", 0}};
        mavlink_message_t m;
        mavlink_msg_scaled_imu_pack(1, 1, &m, 0, 10, 0, -1000, 1, 1, 1, 200, 50, 400, 4200);
        r.live.ingest(m, r.live.now);
        mavlink_msg_scaled_imu2_pack(1, 1, &m, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        r.live.ingest(m, r.live.now);
        const Map map = r.build();
        QCOMPARE(map.sensors.size(), 4);
        QCOMPARE(named(map.sensors, "imu1")->name, QStringLiteral("ICM42688"));
        QCOMPARE(named(map.sensors, "imu1")->state, State::Ok);
        QCOMPARE(device(map, "i2c1", "mag1")->name, QStringLiteral("IST8310"));
        QCOMPARE(device(map, "i2c1", "mag1")->detail, QStringLiteral("0x0E"));
        QCOMPARE(device(map, "i2c1", "mag1")->state, State::Ok);
        QCOMPARE(named(map.sensors, "mag2")->state, State::Dead);   // its field is zero
        QVERIFY(!device(map, "i2c0", "mag2"));                     // on the board: beside the autopilot
        QCOMPARE(device(map, "i2c0", "baro1")->name, QStringLiteral("MS5611"));
        QCOMPARE(device(map, "i2c0", "baro1")->state, State::Unknown);
    }

    void compassOfAnOffBus()
    {
        // DroneCAN compass ids (bus type 3, bus 0, node 125, sensor 1) with no CAN driver: with the autopilot, not without a port
        Rig r;
        r.p = {{"COMPASS_DEV_ID4", 97539}};
        const Map map = r.build();
        QCOMPARE(map.sensors.size(), 1);
        QCOMPARE(map.sensors.first().state, State::Unknown);
        QVERIFY(std::none_of(map.buses.begin(), map.buses.end(), [](const Bus &b) { return b.type == BusType::None; }));
    }

    void boardAndOutside()
    {
        // The same chip on SPI: on the board, or outside when the parameters say so. Bus type 2 SPI, 1 I2C
        const auto id = [](int type, int bus, int address, int devtype) { return double(type | bus << 3 | address << 8 | devtype << 16); };
        Rig r;
        r.p = {{"INS_ACC_ID", id(2, 1, 3, 0x38)}, {"COMPASS_DEV_ID", id(1, 0, 0x0E, 0x0A)}, {"COMPASS_EXTERNAL", 1}, {"COMPASS_DEV_ID2", id(1, 1, 0x0E, 0x0A)}, {"COMPASS_EXTERN2", 0}};
        const Map map = r.build();
        QCOMPARE(map.inner.size(), 2);
        QCOMPARE(map.inner[0].node.id, QStringLiteral("imu1"));
        QCOMPARE(map.inner[0].type, BusType::Spi);
        QCOMPARE(map.inner[1].node.id, QStringLiteral("mag2"));
        QVERIFY(device(map, "i2c0", "mag1"));
        QVERIFY(!device(map, "i2c1", "mag2"));
    }

    void portsNotInUse()
    {
        Rig r;
        r.p = {{"SERIAL1_PROTOCOL", 2}, {"SERIAL2_PROTOCOL", -1}, {"CAN_P1_DRIVER", 0}};
        const Map map = r.build();
        const auto bus = [&](const char *id) {
            const auto it = std::find_if(map.buses.begin(), map.buses.end(), [id](const Bus &b) { return b.node.id == QLatin1String(id); });
            return it == map.buses.end() ? nullptr : &*it;
        };
        QVERIFY(bus("serial1") && !bus("serial1")->node.idle);
        QVERIFY(bus("serial2") && bus("serial2")->node.idle && bus("can1")->node.idle);
        QCOMPARE(bus("serial2")->node.groups, QStringList{"SERIAL2_"});
        QCOMPARE(bus("can1")->node.state, State::Unknown);
    }

    void batteryStates()
    {
        // Two monitors, both told unhealthy as ArduPilot 4.6 does: one reads a voltage, one nothing
        Rig r;
        r.p = {{"BATT_MONITOR", 4}, {"BATT2_MONITOR", 21}};
        const auto send = [&](uint8_t id, uint16_t mv) {
            uint16_t cells[10], more[4] = {};
            std::fill(std::begin(cells), std::end(cells), uint16_t(0xFFFF));
            cells[0] = mv;
            mavlink_message_t m;
            mavlink_msg_battery_status_pack(1, 1, &m, id, 0, 0, INT16_MAX, cells, 0, 0, -1, -1, 0, MAV_BATTERY_CHARGE_STATE_UNHEALTHY, more, 0, 0);
            r.live.ingest(m, r.live.now);
        };
        const auto state = [&](const char *id) {
            const Map map = r.build();
            for (const Bus &b : map.buses)
                for (const Node &n : b.devices)
                    if (n.id == QLatin1String(id)) return n.state;
            return State::Ok;
        };
        send(0, 12600);
        QCOMPARE(state("batt1"), State::Dead);      // alone, it is itself
        send(1, 0);
        QCOMPARE(state("batt1"), State::Unknown);
        QCOMPARE(state("batt2"), State::Dead);
    }

    void gpsStates()
    {
        Rig r;
        r.p = {{"SERIAL3_PROTOCOL", 5}, {"SERIAL3_BAUD", 230}, {"SERIAL4_PROTOCOL", 5}, {"SERIAL4_BAUD", 230}, {"GPS_TYPE", 1}, {"GPS_TYPE2", 1}, {"GPS_RATE_MS2", 200}};
        mavlink_message_t m;
        mavlink_msg_gps_raw_int_pack(1, 1, &m, 0, 3, 0, 0, 0, 80, 120, 0, 0, 14, 0, 0, 0, 0, 0, 0);
        r.live.ingest(m, r.live.now);
        mavlink_msg_gps2_raw_pack(1, 1, &m, 0, 0, 0, 0, 0, 9999, 9999, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        r.live.ingest(m, r.live.now);
        const Map map = r.build();
        QCOMPARE(device(map, "serial3", "gps1")->state, State::Ok);
        QCOMPARE(device(map, "serial3", "gps1")->reading, QStringLiteral("3D fix · 14 sat"));
        QCOMPARE(device(map, "serial4", "gps2")->state, State::Dead);
        QVERIFY(!factOf(*device(map, "serial4", "gps2"), "Period ms").isEmpty());   // GPS_RATE_MS2, the old names
        // Its messages get old
        r.live.now += 30000;
        QCOMPARE(device(r.build(), "serial3", "gps1")->state, State::Unknown);
    }

    void outputs()
    {
        Rig r;
        r.p = {{"SERVO1_FUNCTION", 33}, {"SERVO1_MIN", 1000}, {"SERVO1_MAX", 2000}, {"SERVO2_FUNCTION", 34}, {"SERVO5_FUNCTION", 0}, {"SERVO6_FUNCTION", 7}, {"SERVO7_FUNCTION", -1},
               {"SERVO17_FUNCTION", 10}, {"MOT_PWM_TYPE", 6}, {"CAN_P1_DRIVER", 1}, {"CAN_D1_PROTOCOL", 1}, {"CAN_D1_UC_ESC_BM", 3}, {"SERIAL0_PROTOCOL", 2}};
        mavlink_message_t m;
        mavlink_msg_servo_output_raw_pack(1, 1, &m, 0, 0, 1000, 0, 0, 0, 0, 1500, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        r.live.ingest(m, r.live.now);
        Map map = r.build();
        QCOMPARE(bus(map, "pwm")->devices.size(), 4);
        QCOMPARE(device(map, "pwm", "servo1")->state, State::Ok);
        QCOMPARE(device(map, "pwm", "servo1")->kind, QStringLiteral("MOTOR"));
        QCOMPARE(device(map, "pwm", "servo1")->detail, QStringLiteral("DShot600"));
        QCOMPARE(device(map, "pwm", "servo2")->state, State::Unknown);   // disarmed
        QCOMPARE(device(map, "pwm", "servo6")->reading, QStringLiteral("1500 µs"));
        QCOMPARE(device(map, "pwm", "servo17")->state, State::Unknown);
        QCOMPARE(device(map, "can1", "can1esc")->name, QStringLiteral("SERVO 1, 2"));
        // Armed, the output that gives nothing is dead, unless CAN carries it
        r.armed = true;
        QCOMPARE(device(r.build(), "pwm", "servo2")->state, State::Unknown);
        r.p["CAN_D1_UC_ESC_BM"] = 1;
        QCOMPARE(device(r.build(), "pwm", "servo2")->state, State::Dead);
        // An ESC that answers
        const uint8_t t[4] = {40, 0, 0, 0};
        const uint16_t v[4] = {1650, 0, 0, 0}, a[4] = {220, 0, 0, 0}, c[4] = {10, 0, 0, 0}, rpm[4] = {5200, 0, 0, 0}, n[4] = {9, 0, 0, 0};
        mavlink_msg_esc_telemetry_1_to_4_pack(1, 1, &m, t, v, a, c, rpm, n);
        r.live.ingest(m, r.live.now);
        map = r.build();
        QCOMPARE(device(map, "pwm", "servo1")->reading, QStringLiteral("5200 rpm"));
        QCOMPARE(device(map, "can1", "can1esc")->state, State::Ok);
    }

    void rcAndSystems()
    {
        Rig r;
        r.p = {{"RCMAP_ROLL", 1}, {"FLTMODE_CH", 5}, {"RC7_OPTION", 9}, {"RC_PROTOCOLS", 1}, {"SERIAL6_PROTOCOL", 23}, {"SERIAL6_BAUD", 115}};
        r.sys(MAV_SYS_STATUS_SENSOR_3D_GYRO | MAV_SYS_STATUS_SENSOR_RC_RECEIVER | MAV_SYS_STATUS_LOGGING, MAV_SYS_STATUS_SENSOR_3D_GYRO | MAV_SYS_STATUS_SENSOR_RC_RECEIVER);
        mavlink_message_t m;
        mavlink_msg_rc_channels_pack(1, 1, &m, 0, 8, 1500, 1500, 1000, 1500, 1800, 1000, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 200);
        r.live.ingest(m, r.live.now);
        Map map = r.build();
        QCOMPARE(bus(map, "rc")->node.state, State::Ok);
        QCOMPARE(bus(map, "rc")->node.name, QStringLiteral("SERIAL6"));
        QCOMPARE(device(map, "serial6", "rcrx")->state, State::Ok);
        QCOMPARE(device(map, "rc", "rc5")->name, QStringLiteral("Flight mode"));
        QCOMPARE(device(map, "rc", "rc7")->state, State::Dead);
        QCOMPARE(named(map.systems, "sys1")->state, State::Ok);
        QCOMPARE(named(map.systems, "sys16777216")->state, State::Dead);
        // Never seen a receiver
        r.sys(MAV_SYS_STATUS_SENSOR_3D_GYRO, MAV_SYS_STATUS_SENSOR_3D_GYRO);
        map = r.build();
        QCOMPARE(bus(map, "rc")->node.state, State::Dead);
        QCOMPARE(device(map, "rc", "rc5")->state, State::Unknown);
    }

    // NodeStatus and a GetNodeInfo answer in frames, as they come from the bus
    void droneCan()
    {
        DroneCanNodes nodes;
        const int node = 125;
        QByteArray status(7, 0);
        qToLittleEndian<quint32>(3600, status.data());
        nodes.frame(0, (24u << 24) | (341u << 8) | node, status + char(0xC0 | 3), false, 1000);
        QCOMPARE(nodes.nodes(0).size(), 1);
        QCOMPARE(nodes.nodes(0)[node].uptime, 3600u);
        QVERIFY(nodes.nodes(1).isEmpty());

        QByteArray body = status;
        body += char(1), body += char(14), body += QByteArray(13, 0);          // software 1.14
        body += char(6), body += char(2), body += QByteArray(16, char(0xAB));   // hardware 6.2, unique id
        body += char(0);
        body += "org.cubepilot.here4";
        const std::uint16_t crc = DroneCanNodes::transferCrc(DroneCanNodes::kGetNodeInfoSignature, body);
        QByteArray whole(2, 0);
        qToLittleEndian<quint16>(crc, whole.data());
        whole += body;
        const std::uint32_t id = (30u << 24) | (1u << 16) | (10u << 8) | 0x80 | node;
        const auto send = [&](DroneCanNodes &to, const QByteArray &data, qsizetype lose = -1) {
            bool toggle = false;
            for (qsizetype at = 0, k = 0; at < data.size(); at += 7, ++k) {
                const bool first = at == 0, last = at + 7 >= data.size();
                if (k != lose) to.frame(0, id, data.mid(at, 7) + char((first ? 0x80 : 0) | (last ? 0x40 : 0) | (toggle ? 0x20 : 0) | 5), false, 2000);
                toggle = !toggle;
            }
        };
        send(nodes, whole, 3);
        QVERIFY(nodes.nodes(0)[node].name.isEmpty());   // a frame lost: nothing is taken
        QByteArray wrong = whole;
        wrong[20] = char(wrong[20] ^ 1);
        send(nodes, wrong);
        QVERIFY(nodes.nodes(0)[node].name.isEmpty());
        send(nodes, whole);
        QCOMPARE(nodes.nodes(0)[node].name, QStringLiteral("org.cubepilot.here4"));
        QCOMPARE(nodes.nodes(0)[node].software, QStringLiteral("1.14"));
        QCOMPARE(nodes.nodes(0)[node].hardware, QStringLiteral("6.2"));

        // In the tree: the node of the GPS is not drawn twice, the other one is
        Rig r;
        r.p = {{"CAN_P1_DRIVER", 1}, {"CAN_D1_PROTOCOL", 1}, {"CAN_D1_UC_NODE", 10}, {"GPS1_TYPE", 9}, {"GPS1_CAN_NODEID", node}, {"BATT_MONITOR", 8}};
        r.live.now = 3000;
        r.live.can = nodes;
        r.live.can.frame(0, (24u << 24) | (341u << 8) | 42, status + char(0xC0), false, 2500);
        r.live.can.frame(0, (24u << 24) | (341u << 8) | 10, status + char(0xC0), false, 2500);   // the autopilot itself
        const Map map = r.build();
        QCOMPARE(bus(map, "can1")->devices.size(), 3);
        QCOMPARE(device(map, "can1", "gps1")->state, State::Ok);
        QCOMPARE(factOf(*device(map, "can1", "gps1"), "Node name"), QStringLiteral("org.cubepilot.here4"));
        QCOMPARE(device(map, "can1", "can1n42")->state, State::Ok);
        QCOMPARE(bus(map, "can1")->node.state, State::Ok);
        QCOMPARE(device(map, "can1", "batt1")->state, State::Unknown);
    }

    void components()
    {
        Rig r;
        mavlink_message_t m;
        mavlink_msg_heartbeat_pack(1, 154, &m, MAV_TYPE_GIMBAL, MAV_AUTOPILOT_INVALID, 0, 0, 0);
        r.live.ingest(m, r.live.now);
        r.p = {{"MNT1_TYPE", 6}};
        Map map = r.build();
        QCOMPARE(device(map, "mavlink", "comp154")->title, QStringLiteral("GIMBAL"));
        QCOMPARE(device(map, "mavlink", "mnt1")->state, State::Ok);
        r.live.now += 60000;
        map = r.build();
        QCOMPARE(device(map, "mavlink", "comp154")->state, State::Dead);
    }
};

QTEST_GUILESS_MAIN(TstHwMap)
#include "tst_hwmap.moc"
