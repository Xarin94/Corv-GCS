// The SENSORS bar: what is read from which MAVLink message, in which unit.
#include "vehicle/SensorReadings.h"

#include <QTest>
#include <cmath>
#include <cstring>

using namespace corv;

namespace {
struct Rig {
    SensorReadings r;
    double now = 1000;
    mavlink_message_t m{};

    void in() { r.ingest(m, now); }
    QStringList titles(SensorReadings::Options o = {}) const
    {
        QStringList out;
        for (const auto &c : r.cards(now, o)) out << c.title;
        return out;
    }
    std::optional<SensorReadings::Card> card(const char *title, SensorReadings::Options o = {}) const
    {
        for (const auto &c : r.cards(now, o))
            if (c.title == QLatin1String(title)) return c;
        return std::nullopt;
    }
    /// "value unit", with "!" or "!!" in front for a caution or a warning; "" when it is not there.
    QString get(const char *title, const char *name, SensorReadings::Options o = {}) const
    {
        const auto c = card(title, o);
        if (!c) return {};
        for (const auto &x : c->rows)
            if (x.name == QLatin1String(name))
                return (x.status == QLatin1String("critical") ? QStringLiteral("!!") : x.status == QLatin1String("warning") ? QStringLiteral("!") : QString())
                       + (x.value + QLatin1Char(' ') + x.unit).simplified();
        return {};
    }
};
} // namespace

class TstSensors : public QObject
{
    Q_OBJECT
private slots:
    void nothingYet()
    {
        Rig t;
        QVERIFY(t.titles().isEmpty());
        mavlink_msg_heartbeat_pack(1, 1, &t.m, 2, 3, 0, 0, 4);   // not a sensor's
        t.in();
        QVERIFY(t.titles().isEmpty());
    }

    void inertialUnits()
    {
        Rig t;
        mavlink_msg_raw_imu_pack(1, 1, &t.m, 0, 0, 100, -1000, 0, 0, 1000, 200, 0, 400, 0, 4512);
        t.in();
        // One unit: no number beside the names
        QCOMPARE(t.get("INERTIAL UNITS", "ACC"), QStringLiteral("0.00 0.98 -9.81 m/s²"));
        QCOMPARE(t.get("INERTIAL UNITS", "GYRO"), QStringLiteral("0.0 0.0 57.3 °/s"));
        QCOMPARE(t.get("INERTIAL UNITS", "TEMP"), QStringLiteral("45.1 °C"));
        QCOMPARE(t.get("COMPASS", "FIELD"), QStringLiteral("44.7 µT"));
        mavlink_msg_scaled_imu2_pack(1, 1, &t.m, 0, 0, 0, -1000, 0, 0, 0, 0, 0, 0, 0);
        t.in();
        QCOMPARE(t.get("INERTIAL UNITS", "ACC 2"), QStringLiteral("0.00 0.00 -9.81 m/s²"));
        QVERIFY(t.get("INERTIAL UNITS", "TEMP 2").isEmpty());   // 0: not known
        QCOMPARE(t.get("COMPASS", "FIELD"), QStringLiteral("44.7 µT"));   // the second has no compass
        // PX4's own message: SI units, Gauss, numbered from 0
        mavlink_msg_highres_imu_pack(1, 1, &t.m, 0, 0, 0, -9.81f, 0, 0, 1, 0.2f, 0, 0.4f, 1013.25f, 0, 0, 40, 0xffff, 2);
        t.in();
        QCOMPARE(t.get("INERTIAL UNITS", "GYRO 3"), QStringLiteral("0.0 0.0 57.3 °/s"));
        QCOMPARE(t.get("COMPASS", "FIELD 3"), QStringLiteral("44.7 µT"));
        QCOMPARE(t.get("BAROMETER", "PRESSURE"), QStringLiteral("1013.25 hPa"));
    }

    void oldReadingsGo()
    {
        Rig t;
        mavlink_msg_scaled_pressure_pack(1, 1, &t.m, 0, 1000, 0, 2500, 0);
        t.in();
        QCOMPARE(t.titles(), QStringList{QStringLiteral("BAROMETER")});
        QVERIFY(t.r.heard(MAVLINK_MSG_ID_SCALED_PRESSURE, t.now));
        t.now += 6000;
        QVERIFY(t.titles().isEmpty());
        QVERIFY(!t.r.heard(MAVLINK_MSG_ID_SCALED_PRESSURE, t.now));
        QCOMPARE(t.titles({true, false}).size(), 1);   // a replay on pause
        t.r.reset();
        QVERIFY(t.titles({true, false}).isEmpty());
    }

    void airspeedSensor()
    {
        Rig t;
        mavlink_msg_scaled_pressure_pack(1, 1, &t.m, 0, 1000, 2.5f, 2500, 0);   // no AIRSPEED message: the pitot of the pressure one
        t.in();
        QCOMPARE(t.get("AIRSPEED SENSOR", "PRESSURE"), QStringLiteral("250.0 Pa"));
        mavlink_msg_airspeed_pack(1, 1, &t.m, 0, 20.4f, 2100, 2.6f, 0);
        t.in();
        QCOMPARE(t.get("AIRSPEED SENSOR", "AIRSPEED"), QStringLiteral("20.4 m/s"));
        QCOMPARE(t.get("AIRSPEED SENSOR", "PRESSURE"), QStringLiteral("260.0 Pa"));
        QCOMPARE(t.card("AIRSPEED SENSOR")->figureName, QStringLiteral("AIRSPEED m/s"));
    }

    void vibrationLevels()
    {
        Rig t;
        const SensorReadings::Options dji{false, true};
        mavlink_msg_vibration_pack(1, 1, &t.m, 0, 1, 2, 35, 0, 4, 0);
        t.in();
        QCOMPARE(t.get("VIBRATION", "X Y Z"), QStringLiteral("!1.0 2.0 35.0 m/s²"));
        QCOMPARE(t.get("VIBRATION", "CLIPPING"), QStringLiteral("0 / 4 / 0"));
        QCOMPARE(t.get("VIBRATION", "X Y Z", dji), QStringLiteral("1.000 2.000 35.000 m/s²"));   // no thresholds there
        QVERIFY(t.get("VIBRATION", "CLIPPING", dji).isEmpty());
        mavlink_msg_vibration_pack(1, 1, &t.m, 0, 61, 2, 35, 0, 4, 0);
        t.in();
        QCOMPARE(t.get("VIBRATION", "X Y Z").left(2), QStringLiteral("!!"));
    }

    void receivers()
    {
        Rig t;
        mavlink_msg_gps_raw_int_pack(1, 1, &t.m, 0, 3, 0, 0, 0, 250, 130, 0, 0, 12, 0, 520, 330, 120, 0, 0);
        t.in();
        QCOMPARE(t.get("SATELLITE RECEIVER", "FIX"), QStringLiteral("3D Fix"));
        QCOMPARE(t.get("SATELLITE RECEIVER", "HDOP"), QStringLiteral("!2.50"));
        QCOMPARE(t.get("SATELLITE RECEIVER", "VDOP"), QStringLiteral("1.30"));
        QCOMPARE(t.get("SATELLITE RECEIVER", "ACCURACY V"), QStringLiteral("0.33 m"));
        mavlink_msg_gps2_raw_pack(1, 1, &t.m, 0, 6, 0, 0, 0, 60, UINT16_MAX, 0, 0, 28, 0, 0, 0, 0, 0, 0, 0, 0);
        t.in();
        QCOMPARE(t.get("SATELLITE RECEIVER", "SATELLITES 1"), QStringLiteral("12"));
        QCOMPARE(t.get("SATELLITE RECEIVER", "SATELLITES 2"), QStringLiteral("28"));
        QVERIFY(t.get("SATELLITE RECEIVER", "VDOP 2").isEmpty());
        // The first port set but empty: the second one alone
        mavlink_msg_gps_raw_int_pack(1, 1, &t.m, 0, 0, 0, 0, 0, UINT16_MAX, UINT16_MAX, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        t.in();
        QVERIFY(t.get("SATELLITE RECEIVER", "SATELLITES 1").isEmpty());
        QCOMPARE(t.get("SATELLITE RECEIVER", "SATELLITES"), QStringLiteral("28"));
    }

    void distances()
    {
        Rig t;
        const float q[4] = {};
        mavlink_msg_rangefinder_pack(1, 1, &t.m, 4.2f, 0);
        t.in();
        QCOMPARE(t.get("DISTANCE AND FLOW", "RANGEFINDER"), QStringLiteral("4.20 m"));
        mavlink_msg_distance_sensor_pack(1, 1, &t.m, 0, 10, 6000, 430, 0, 0, MAV_SENSOR_ROTATION_PITCH_270, 0, 0, 0, q, 0);
        t.in();
        mavlink_msg_distance_sensor_pack(1, 1, &t.m, 0, 10, 6000, 6001, 0, 1, MAV_SENSOR_ROTATION_YAW_90, 0, 0, 0, q, 0);
        t.in();
        QCOMPARE(t.get("DISTANCE AND FLOW", "DOWN"), QStringLiteral("4.30 m"));
        QCOMPARE(t.get("DISTANCE AND FLOW", "RIGHT"), QStringLiteral("OUT OF RANGE"));
        QVERIFY(t.get("DISTANCE AND FLOW", "RANGEFINDER").isEmpty());   // the same sensor
        uint16_t cm[72];
        std::fill(std::begin(cm), std::end(cm), uint16_t(6001));
        cm[4] = 900;
        cm[63] = 350;   // 315 degrees: 45 to the left
        mavlink_msg_obstacle_distance_pack(1, 1, &t.m, 0, 0, cm, 5, 20, 6000, 5, 0, MAV_FRAME_BODY_FRD);
        t.in();
        QCOMPARE(t.get("DISTANCE AND FLOW", "NEAREST OBSTACLE"), QStringLiteral("3.5 m"));
        QCOMPARE(t.get("DISTANCE AND FLOW", "ITS DIRECTION"), QStringLiteral("-45 °"));
    }

    void airPowerMotorsComputer()
    {
        Rig t;
        mavlink_msg_wind_cov_pack(1, 1, &t.m, 0, 3, 4, 0, 0, 0, 0, 0, 0);   // blows to the north east
        t.in();
        QCOMPARE(t.get("AIR AND WATER", "WIND"), QStringLiteral("5.0 m/s"));
        QCOMPARE(t.get("AIR AND WATER", "WIND FROM"), QStringLiteral("233 °"));
        mavlink_msg_hygrometer_sensor_pack(1, 1, &t.m, 0, 1550, 6120);
        t.in();
        QCOMPARE(t.get("AIR AND WATER", "HUMIDITY"), QStringLiteral("61.2 %"));

        uint16_t cells[10], ext[4] = {};
        std::fill(std::begin(cells), std::end(cells), uint16_t(UINT16_MAX));
        cells[0] = cells[1] = cells[2] = 4000;
        mavlink_msg_battery_status_pack(1, 1, &t.m, 0, 0, 0, INT16_MAX, cells, 1250, -1, -1, 80, 0, 0, ext, 0, 0);
        t.in();
        mavlink_msg_power_status_pack(1, 1, &t.m, 5050, 0, 0);
        t.in();
        QCOMPARE(t.get("POWER", "BATTERY"), QStringLiteral("12.00 V"));
        QCOMPARE(t.get("POWER", "CURRENT"), QStringLiteral("12.5 A"));
        QCOMPARE(t.get("POWER", "BOARD"), QStringLiteral("5.05 V"));
        QVERIFY(t.get("POWER", "SERVO RAIL").isEmpty() && t.get("POWER", "BATTERY TEMP").isEmpty());

        const uint8_t temp[4] = {54, 0, 0, 0};
        const uint16_t volt[4] = {1462, 0, 0, 0}, none[4] = {}, rpm[4] = {4781, 0, 0, 0}, count[4] = {7, 0, 0, 0};
        mavlink_msg_esc_telemetry_5_to_8_pack(1, 1, &t.m, temp, volt, none, none, rpm, count);
        t.in();
        QCOMPARE(t.get("MOTORS AND ENGINE", "ESC 5"), QStringLiteral("4781 rpm 14.6 V 54 °C"));
        QVERIFY(t.get("MOTORS AND ENGINE", "ESC 6").isEmpty());
        QCOMPARE(t.card("MOTORS AND ENGINE")->figure, std::optional<double>(4781));

        mavlink_msg_mcu_status_pack(1, 1, &t.m, 0, 4860, 3300, 3290, 3310);
        t.in();
        mavlink_msg_hwstatus_pack(1, 1, &t.m, 5000, 2);
        t.in();
        QCOMPARE(t.get("FLIGHT COMPUTER", "TEMP"), QStringLiteral("48.6 °C"));
        QCOMPARE(t.get("FLIGHT COMPUTER", "VOLTAGE"), QStringLiteral("3.30 (3.29 – 3.31) V"));
        QCOMPARE(t.get("FLIGHT COMPUTER", "I2C ERRORS"), QStringLiteral("2"));
        QVERIFY(t.get("FLIGHT COMPUTER", "CPU LOAD").isEmpty());
    }

    void valuesByName()
    {
        Rig t;
        char name[10] = {'P', 'A', 'Y', 'L', 'O', 'A', 'D', '_', 'K', 'G'};   // ten characters, no end
        mavlink_msg_named_value_float_pack(1, 1, &t.m, 0, name, 1.25f);
        t.in();
        char count[10] = "DROPS";
        mavlink_msg_named_value_int_pack(1, 1, &t.m, 0, count, 3);
        t.in();
        char own[10] = "EKF_GBIAS";   // on the EKF STATUS bar
        mavlink_msg_debug_vect_pack(1, 1, &t.m, own, 0, 1, 2, 3);
        t.in();
        QCOMPARE(t.get("OTHER VALUES", "PAYLOAD_KG"), QStringLiteral("1.25"));
        QCOMPARE(t.get("OTHER VALUES", "DROPS"), QStringLiteral("3"));
        QCOMPARE(t.card("OTHER VALUES")->rows.size(), 2);
    }
};

QTEST_GUILESS_MAIN(TstSensors)
#include "tst_sensors.moc"
