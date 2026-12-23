#include "vehicle/HwMap.h"

#include "vehicle/ServoMap.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <QStringList>
#include <algorithm>
#include <cmath>
#include <vector>

using namespace Qt::StringLiterals;

namespace corv::hw {

namespace {

// ── What the firmware can drive ──────────────────────────────────────────────

// SERIALn_PROTOCOL (AP_SerialManager::SerialProtocol)
enum Proto {
    kMav1 = 1, kMav2 = 2, kGps = 5, kAlexmos = 7, kGimbal = 8, kRangefinder = 9, kLidar360 = 11, kBeacon = 13, kVolz = 14, kSbusOut = 15,
    kEscTelem = 16, kFlow = 18, kWindVane = 21, kRcIn = 23, kEfi = 24, kRunCam = 26, kGenerator = 30, kWinch = 31, kMsp = 32,
    kAirspeed = 34, kAdsb = 35, kAhrs = 36, kFetTec = 38, kTorqeedo = 39, kAis = 40, kCoDevEsc = 41, kDisplayPort = 42, kMavHl = 43
};
// CAN_Dn_PROTOCOL (AP_CAN::Protocol)
enum CanProto { kDroneCan = 1, kPiccolo = 4, kNwpmu = 6, kUsd1Can = 7, kKdeCan = 8, kBenewakeCan = 11, kTofSenseCan = 13, kRadarCan = 14 };

using enum BusType;

/// One driver of a family: the value of its TYPE parameter, the bus it uses, and there
/// a serial protocol, a CAN protocol or the I2C address it starts from.
struct Driver {
    int type;
    BusType bus;
    int arg = 0;
    bool shares = false;   // reads a port that belongs to another driver (MSP, external AHRS): it takes none
};

struct Family {
    const char *id, *kind, *title;
    QStringList types;     // the TYPE parameter of each instance; '|' between its names in different releases
    QStringList facts;     // other parameters worth a line, less the prefix
    QList<Driver> drivers;
};

QStringList numbered(const QString &pattern, int from, int to)
{
    QStringList out;
    for (int i = from; i <= to; ++i) out << QString(pattern).replace('#'_L1, QString::number(i));
    return out;
}

/// BATT_, BATT2_ ... BATT9_, BATTA_ ... BATTG_
QStringList batteries()
{
    QStringList out{u"BATT_MONITOR"_s};
    out += numbered(u"BATT#_MONITOR"_s, 2, 9);
    for (char c = 'A'; c <= 'G'; ++c) out << u"BATT%1_MONITOR"_s.arg(QLatin1Char(c));
    return out;
}

const QList<Family> &families()
{
    static const QList<Family> list = {
        {"gps", "GPS", "GPS", {u"GPS1_TYPE|GPS_TYPE"_s, u"GPS2_TYPE|GPS_TYPE2"_s},
         {u"GNSS_MODE"_s, u"RATE_MS"_s, u"COM_PORT"_s, u"CAN_OVRIDE"_s, u"DELAY_MS"_s},
         {{1, Uart, kGps}, {2, Uart, kGps}, {5, Uart, kGps}, {6, Uart, kGps}, {7, Virtual}, {8, Uart, kGps}, {9, Can, kDroneCan}, {10, Uart, kGps},
          {11, Uart, kGps}, {13, Uart, kGps}, {14, Mavlink}, {15, Uart, kGps}, {16, Uart, kGps}, {17, Uart, kGps}, {18, Uart, kGps},
          {19, Uart, kMsp, true}, {20, Uart, kGps}, {21, Uart, kAhrs, true}, {22, Can, kDroneCan}, {23, Can, kDroneCan}, {24, Uart, kGps},
          {25, Uart, kGps}, {26, Uart, kGps}}},
        {"rngfnd", "RANGEFINDER", "RANGEFINDER", numbered(u"RNGFND#_TYPE"_s, 1, 9) << u"RNGFNDA_TYPE"_s,
         {u"ORIENT"_s, u"MIN"_s, u"MIN_CM"_s, u"MAX"_s, u"MAX_CM"_s, u"PIN"_s, u"STOP_PIN"_s, u"SCALING"_s, u"RECV_ID"_s, u"GNDCLR"_s, u"GNDCLEAR"_s},
         {{1, Analog}, {2, I2c, 0x70}, {3, I2c, 0x62}, {5, Gpio}, {6, Gpio}, {7, I2c}, {8, Uart, kRangefinder}, {9, Virtual}, {10, Mavlink},
          {11, Uart, kRangefinder}, {12, Uart, kRangefinder}, {13, Uart, kRangefinder}, {14, I2c}, {15, I2c, 0x62}, {16, I2c},
          {17, Uart, kRangefinder}, {18, Uart, kRangefinder}, {19, Uart, kRangefinder}, {20, Uart, kRangefinder}, {21, I2c, 0x62}, {22, Gpio},
          {23, Uart, kRangefinder}, {24, Can, kDroneCan}, {25, I2c, 0x10}, {26, Uart, kRangefinder}, {27, Uart, kRangefinder}, {28, I2c},
          {29, Uart, kRangefinder}, {30, Gpio}, {31, Uart, kRangefinder}, {32, Uart, kMsp, true}, {33, Can, kUsd1Can}, {34, Can, kBenewakeCan},
          {35, Uart, kRangefinder}, {36, Script}, {37, Uart, kRangefinder}, {38, Can, kTofSenseCan}, {39, Can, kRadarCan}, {40, I2c, 0x08},
          {41, Uart, kRangefinder}, {42, Uart, kRangefinder}, {43, Uart, kRangefinder}, {44, Can, kRadarCan}, {45, Uart, kRangefinder},
          {46, I2c, 0x10}, {47, Uart, kRangefinder}, {48, I2c, 0x66}, {100, Virtual}}},
        {"prx", "PROXIMITY", "PROXIMITY", numbered(u"PRX#_TYPE"_s, 1, 5),
         {u"ORIENT"_s, u"YAW_CORR"_s, u"MIN"_s, u"MAX"_s, u"RECV_ID"_s},
         {{2, Mavlink}, {3, Uart, kLidar360}, {4, Virtual}, {5, Uart, kLidar360}, {6, Uart, kLidar360}, {7, Uart, kLidar360}, {8, Uart, kLidar360},
          {10, Virtual}, {12, Virtual}, {13, Uart, kLidar360}, {14, Can, kDroneCan}, {15, Script}, {16, Uart, kLidar360}, {17, Can, kRadarCan},
          {18, Can, kRadarCan}}},
        {"flow", "OPTICAL FLOW", "OPTICAL FLOW", {u"FLOW_TYPE"_s}, {u"ORIENT_YAW"_s, u"HGT_OVR"_s},
         {{1, I2c, 0x42}, {2, Spi}, {3, Virtual}, {4, Uart, kFlow}, {5, Mavlink}, {6, Can, kDroneCan}, {7, Uart, kMsp, true}, {8, Uart, kFlow}, {10, Virtual}}},
        {"arspd", "AIRSPEED", "AIRSPEED", {u"ARSPD_TYPE"_s, u"ARSPD2_TYPE"_s, u"ARSPD3_TYPE"_s, u"ARSPD4_TYPE"_s, u"ARSPD5_TYPE"_s, u"ARSPD6_TYPE"_s},
         {u"USE"_s, u"PIN"_s, u"RATIO"_s, u"AUTOCAL"_s, u"TUBE_ORDR"_s, u"TUBE_ORDER"_s, u"PSI_RANGE"_s},
         {{1, I2c, 0x28}, {2, Analog}, {3, I2c, 0x76}, {4, I2c, 0x76}, {5, I2c, 0x77}, {6, I2c, 0x21}, {7, I2c, 0x28}, {8, Can, kDroneCan},
          {9, I2c, 0x28}, {10, I2c, 0x28}, {11, I2c, 0x28}, {12, I2c, 0x28}, {13, Uart, kAirspeed}, {14, Uart, kMsp, true}, {15, I2c, 0x6C},
          {16, Uart, kAhrs, true}, {17, I2c, 0x26}, {18, I2c, 0x26}, {19, I2c, 0x26}, {20, Script}, {21, Spi}, {100, Virtual}}},
        {"batt", "BATTERY MONITOR", "BATTERY", batteries(),
         {u"CAPACITY"_s, u"SERIAL_NUM"_s, u"VOLT_PIN"_s, u"CURR_PIN"_s, u"VOLT_MULT"_s, u"AMP_PERVLT"_s, u"FL_PIN"_s, u"ESC_MASK"_s, u"ESC_INDEX"_s,
          u"SUM_MASK"_s, u"LOW_VOLT"_s, u"CRT_VOLT"_s, u"CHANNEL"_s, u"SHUNT"_s},
         {{3, Analog}, {4, Analog}, {5, I2c, 0x0B}, {6, Virtual}, {7, I2c, 0x0B}, {8, Can, kDroneCan}, {9, Virtual}, {10, Virtual}, {11, Gpio}, {12, Gpio},
          {13, I2c, 0x0B}, {14, I2c, 0x0B}, {15, I2c, 0x0B}, {16, I2c, 0x0B}, {17, Virtual}, {18, Virtual}, {19, I2c, 0x0B}, {20, Can, kDroneCan},
          {21, I2c}, {22, I2c}, {23, Uart, kTorqeedo, true}, {24, Analog}, {25, Analog}, {26, Spi}, {27, Virtual}, {28, I2c, 0x2F}, {29, Script},
          {30, I2c}, {31, Analog}, {32, I2c}}},
        {"rpm", "RPM SENSOR", "RPM", {u"RPM1_TYPE|RPM_TYPE"_s, u"RPM2_TYPE"_s, u"RPM3_TYPE"_s, u"RPM4_TYPE"_s},
         {u"PIN"_s, u"SCALING"_s, u"ESC_MASK"_s, u"ESC_INDEX"_s, u"DC_ID"_s, u"MIN"_s, u"MAX"_s},
         {{1, Virtual}, {2, Gpio}, {3, Virtual}, {4, Virtual}, {5, Virtual}, {6, Virtual}, {7, Can, kDroneCan}}},
        {"temp", "TEMPERATURE", "TEMPERATURE", numbered(u"TEMP#_TYPE"_s, 1, 15), {u"SRC"_s, u"SRC_ID"_s, u"PIN"_s, u"MSG_ID"_s},
         {{1, I2c}, {2, I2c}, {3, Spi}, {4, I2c}, {5, Analog}, {6, Can, kDroneCan}, {7, I2c}, {8, I2c}, {9, Spi}, {10, I2c, 0x48}}},
        {"efi", "ENGINE (EFI)", "EFI", {u"EFI_TYPE"_s}, {u"FUEL_DENS"_s},
         {{1, Uart, kEfi}, {2, Can, kNwpmu}, {3, Uart, kEfi}, {4, Mavlink}, {5, Can, kDroneCan}, {6, Can, kPiccolo}, {7, Script}, {8, Uart, kEfi}, {9, Mavlink}}},
        {"gen", "GENERATOR", "GENERATOR", {u"GEN_TYPE"_s}, {},
         {{1, Uart, kGenerator}, {2, Uart, kGenerator}, {3, Uart, kGenerator}, {4, Mavlink}, {5, Can, kPiccolo}}},
        {"winch", "WINCH", "WINCH", {u"WINCH_TYPE"_s}, {u"RATE_MAX"_s}, {{1, Pwm}, {2, Uart, kWinch}}},
        {"viso", "VISUAL ODOMETRY", "VISUAL ODOMETRY", {u"VISO_TYPE"_s}, {u"ORIENT"_s, u"DELAY_MS"_s, u"SCALE"_s}, {{1, Mavlink}, {2, Mavlink}, {3, Mavlink}}},
        {"bcn", "BEACON", "BEACON", {u"BCN_TYPE"_s}, {}, {{1, Uart, kBeacon}, {2, Uart, kBeacon}, {3, Uart, kBeacon}, {10, Virtual}}},
        {"mnt", "GIMBAL", "GIMBAL", {u"MNT1_TYPE|MNT_TYPE"_s, u"MNT2_TYPE"_s},
         {u"DEFLT_MODE"_s, u"PITCH_MIN"_s, u"PITCH_MAX"_s, u"YAW_MIN"_s, u"YAW_MAX"_s, u"DEVID"_s},
         {{1, Pwm}, {2, Mavlink}, {3, Uart, kAlexmos}, {4, Mavlink}, {5, Uart, kGimbal}, {6, Mavlink}, {7, Pwm}, {8, Uart, kGimbal}, {9, Script},
          {10, Can, kDroneCan}, {11, Uart, kGimbal}, {12, Uart, kGimbal}, {13, Uart, kGimbal}, {14, Uart, kGimbal}}},
        {"cam", "CAMERA", "CAMERA", {u"CAM1_TYPE|CAM_TYPE"_s, u"CAM2_TYPE"_s}, {u"DURATION"_s, u"TRIGG_DIST"_s, u"MNT_INST"_s, u"FEEDBAK_PIN"_s, u"RC_TYPE"_s},
         {{1, Pwm}, {2, Gpio}, {3, Mavlink}, {4, Virtual}, {5, Mavlink}, {6, Mavlink}, {7, Script}, {8, Uart, kRunCam}}},
        {"adsb", "ADS-B", "ADS-B", {u"ADSB_TYPE"_s}, {u"ICAO_ID"_s, u"RF_CAPABLE"_s, u"RF_SELECT"_s},
         {{1, Mavlink}, {2, Uart, kAdsb}, {3, Uart, kAdsb}, {4, Uart, kAdsb}}},
        {"ais", "AIS", "AIS", {u"AIS_TYPE"_s}, {u"LIST_MAX"_s}, {{1, Uart, kAis}}},
        {"eahrs", "EXTERNAL AHRS", "EXTERNAL AHRS", {u"EAHRS_TYPE"_s}, {u"RATE"_s, u"SENSORS"_s, u"OPTIONS"_s},
         {{1, Uart, kAhrs}, {2, Uart, kAhrs}, {5, Uart, kAhrs}, {6, Uart, kAhrs}, {7, Uart, kAhrs}, {8, Uart, kAhrs}, {10, Uart, kAhrs}, {11, Uart, kAhrs}}},
        {"plnd", "PRECISION LANDING", "PRECISION LANDING", {u"PLND_TYPE"_s}, {u"EST_TYPE"_s, u"ORIENT"_s}, {{1, Mavlink}, {2, I2c, 0x54}, {3, Virtual}, {4, Virtual}}},
        {"wndvn", "WIND VANE", "WIND VANE", {u"WNDVN_TYPE"_s}, {u"DIR_PIN"_s, u"DIR_OFS"_s},
         {{1, Virtual}, {2, Virtual}, {3, Analog}, {4, Uart, kWindVane}, {10, Virtual}, {11, Virtual}}},
        {"wndspd", "WIND SPEED", "WIND SPEED", {u"WNDVN_SPEED_TYPE"_s}, {u"PIN"_s},
         {{1, Virtual}, {2, Analog}, {3, Virtual}, {4, Uart, kWindVane, true}, {10, Virtual}, {11, Virtual}}},
        {"wenc", "WHEEL ENCODER", "WHEEL ENCODER", {u"WENC_TYPE"_s, u"WENC2_TYPE"_s}, {u"CPR"_s, u"RADIUS"_s, u"PINA"_s, u"PINB"_s}, {{1, Gpio}, {10, Virtual}}},
        {"trq", "ELECTRIC MOTOR", "TORQEEDO", {u"TRQ1_TYPE|TRQD_TYPE"_s, u"TRQ2_TYPE"_s}, {u"POWER"_s, u"DE_PIN"_s, u"ONOFF_PIN"_s},
         {{1, Uart, kTorqeedo}, {2, Uart, kTorqeedo}}},
        {"osd", "OSD", "OSD", {u"OSD_TYPE"_s, u"OSD_TYPE2"_s}, {},
         {{1, Spi}, {2, Virtual}, {3, Uart, kMsp, true}, {4, Virtual}, {5, Uart, kDisplayPort}}},
        {"disp", "DISPLAY", "DISPLAY", {u"NTF_DISPLAY_TYPE"_s}, {}, {{1, I2c, 0x3C}, {2, I2c, 0x3C}, {10, Virtual}}},
        {"grip", "GRIPPER", "GRIPPER", {u"GRIP_TYPE"_s}, {u"GRAB"_s, u"RELEASE"_s, u"CAN_ID"_s}, {{1, Pwm}, {2, Pwm}}},
        {"leak", "LEAK DETECTOR", "LEAK", {u"LEAK1_TYPE"_s, u"LEAK2_TYPE"_s, u"LEAK3_TYPE"_s}, {u"PIN"_s, u"LOGIC"_s}, {{0, Analog}, {1, Gpio}}},
    };
    return list;
}

/// What sits on a serial port when none of the drivers above says more.
struct PortUse {
    int protocol;
    const char *kind;
    bool answers;   // it must hear something back: silence means nobody is there
};
constexpr PortUse kPortUse[] = {
    {1, "TELEMETRY", true},       {2, "TELEMETRY", true},      {3, "RC TELEMETRY", false},  {4, "RC TELEMETRY", true},    {5, "GPS", true},
    {7, "GIMBAL", true},          {8, "GIMBAL", true},         {9, "RANGEFINDER", true},    {10, "RC TELEMETRY", true},   {11, "PROXIMITY", true},
    {13, "BEACON", true},         {14, "SERVO BUS", false},    {15, "SERVO BUS", false},    {16, "ESC TELEMETRY", true},  {17, "RC TELEMETRY", false},
    {18, "OPTICAL FLOW", true},   {19, "SERVO BUS", false},    {20, "NMEA OUTPUT", false},  {21, "WIND VANE", true},      {22, "SLCAN", true},
    {23, "RC RECEIVER", true},    {24, "ENGINE (EFI)", true},  {25, "TELEMETRY", false},    {26, "CAMERA", false},        {27, "RC TELEMETRY", true},
    {28, "SCRIPT PORT", false},   {29, "VIDEO TX", true},      {30, "GENERATOR", true},     {31, "WINCH", true},          {32, "MSP", true},
    {33, "OSD", true},            {34, "AIRSPEED", true},      {35, "ADS-B", true},         {36, "EXTERNAL AHRS", true},  {37, "VIDEO TX", true},
    {38, "ESC", true},            {39, "ELECTRIC MOTOR", true}, {40, "AIS", true},          {41, "ESC", true},            {42, "OSD", false},
    {43, "TELEMETRY", true},      {44, "VIDEO TX", true},      {45, "ROS 2 (DDS)", true},   {46, "IMU OUTPUT", false},    {48, "NETWORK (PPP)", true},
    {49, "RC TELEMETRY", true},   {50, "IO PROCESSOR", true},
};
const PortUse *portUse(int protocol)
{
    for (const PortUse &u : kPortUse)
        if (u.protocol == protocol) return &u;
    return nullptr;
}

/// AP_SerialManager::map_baudrate: the short codes are thousands.
int baudOf(int code)
{
    switch (code) {
    case 1: return 1200;
    case 2: return 2400;
    case 4: return 4800;
    case 9: return 9600;
    case 19: return 19200;
    case 38: return 38400;
    case 57: return 57600;
    case 100: return 100000;
    case 111: return 111100;
    case 115: return 115200;
    case 230: return 230400;
    case 460: return 460800;
    case 921: return 921600;
    default: return code > 2000 ? code : code * 1000;
    }
}

QString baudText(int baud) { return baud > 0 ? u"%1 Bd"_s.arg(baud) : QString(); }
QString hexText(int address) { return u"0x%1"_s.arg(QString::number(address, 16).toUpper().rightJustified(2, '0'_L1)); }
QString numText(double v) { return std::abs(v - std::round(v)) < 1e-6 ? QString::number(qint64(std::llround(v))) : QString::number(v, 'g', 5); }
QString rateText(double bytes) { return bytes >= 1000 ? u"%1 kB/s"_s.arg(bytes / 1000, 0, 'f', 1) : u"%1 B/s"_s.arg(std::llround(bytes)); }

/// "1–4, 7" of a mask, bit 0 as 1.
QString maskText(quint32 mask)
{
    QStringList parts;
    for (int i = 0; i < 32; ++i) {
        if (!(mask & (1u << i))) continue;
        int j = i;
        while (j < 31 && (mask & (1u << (j + 1)))) ++j;
        parts << (j == i ? QString::number(i + 1) : u"%1%2%3"_s.arg(i + 1).arg(j > i + 1 ? u"–"_s : u", "_s).arg(j + 1));
        i = j;
    }
    return parts.join(u", "_s);
}

/// MAV_COMPONENT, the ones seen on vehicles; the type of its heartbeat names the others.
QString componentName(int id, int type)
{
    if (id >= 100 && id <= 105) return id == 100 ? u"CAMERA"_s : u"CAMERA %1"_s.arg(id - 99);
    if (id == 154 || (id >= 171 && id <= 175)) return id == 154 ? u"GIMBAL"_s : u"GIMBAL %1"_s.arg(id - 169);
    switch (id) {
    case 68: return u"TELEMETRY RADIO"_s;
    case 134: case 135: case 136: case 137: case 138: case 139: return u"SERVO %1"_s.arg(id - 133);
    case 155: return u"LOG"_s;
    case 156: return u"ADS-B"_s;
    case 157: return u"OSD"_s;
    case 158: return u"PERIPHERAL"_s;
    case 160: return u"FLARM"_s;
    case 169: return u"WINCH"_s;
    case 180: case 181: return u"BATTERY %1"_s.arg(id - 179);
    case 189: return u"PARACHUTE"_s;
    case 190: return u"MISSION PLANNER"_s;
    case 191: case 192: case 193: case 194: return id == 191 ? u"COMPANION COMPUTER"_s : u"COMPANION COMPUTER %1"_s.arg(id - 190);
    case 195: return u"PATH PLANNER"_s;
    case 196: return u"OBSTACLE AVOIDANCE"_s;
    case 197: return u"VISUAL ODOMETRY"_s;
    case 198: return u"PAIRING"_s;
    case 236: case 237: case 238: return u"REMOTE ID %1"_s.arg(id - 235);
    case 240: return u"UDP BRIDGE"_s;
    case 241: return u"UART BRIDGE"_s;
    default: break;
    }
    switch (type) {
    case MAV_TYPE_GIMBAL: return u"GIMBAL"_s;
    case MAV_TYPE_CAMERA: return u"CAMERA"_s;
    case MAV_TYPE_ADSB: return u"ADS-B"_s;
    case MAV_TYPE_ONBOARD_CONTROLLER: return u"COMPANION COMPUTER"_s;
    case MAV_TYPE_ODID: return u"REMOTE ID"_s;
    case MAV_TYPE_GCS: return u"GROUND STATION"_s;
    default: return u"COMPONENT"_s;
    }
}

struct SysBit {
    quint32 bit;
    const char *name;
};
constexpr SysBit kSysBits[] = {
    {MAV_SYS_STATUS_SENSOR_3D_GYRO, "GYROSCOPES"},
    {MAV_SYS_STATUS_SENSOR_3D_ACCEL, "ACCELEROMETERS"},
    {MAV_SYS_STATUS_SENSOR_3D_MAG, "COMPASSES"},
    {MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE, "BAROMETERS"},
    {MAV_SYS_STATUS_SENSOR_DIFFERENTIAL_PRESSURE, "AIRSPEED"},
    {MAV_SYS_STATUS_SENSOR_GPS, "GPS"},
    {MAV_SYS_STATUS_SENSOR_OPTICAL_FLOW, "OPTICAL FLOW"},
    {MAV_SYS_STATUS_SENSOR_VISION_POSITION, "VISUAL ODOMETRY"},
    {MAV_SYS_STATUS_SENSOR_LASER_POSITION, "RANGEFINDER"},
    {MAV_SYS_STATUS_SENSOR_PROXIMITY, "PROXIMITY"},
    {MAV_SYS_STATUS_SENSOR_RC_RECEIVER, "RC RECEIVER"},
    {MAV_SYS_STATUS_SENSOR_MOTOR_OUTPUTS, "MOTOR OUTPUTS"},
    {MAV_SYS_STATUS_SENSOR_PROPULSION, "PROPULSION"},
    {MAV_SYS_STATUS_SENSOR_BATTERY, "BATTERY"},
    {MAV_SYS_STATUS_AHRS, "AHRS"},
    {MAV_SYS_STATUS_TERRAIN, "TERRAIN DATA"},
    {MAV_SYS_STATUS_GEOFENCE, "GEOFENCE"},
    {MAV_SYS_STATUS_LOGGING, "LOGGING"},
    {MAV_SYS_STATUS_PREARM_CHECK, "PRE-ARM CHECKS"},
};

// The ESC telemetry messages, four ESCs each
constexpr uint32_t kEscMsgs[] = {11030, 11031, 11032, 11040, 11041, 11042, 11043, 11044};

const QJsonObject &idTables()
{
    static const QJsonObject o = [] {
        QFile f(u":/params/hw-ids.json"_s);
        return f.open(QIODevice::ReadOnly) ? QJsonDocument::fromJson(f.readAll()).object() : QJsonObject();
    }();
    return o;
}

// ── The map ──────────────────────────────────────────────────────────────────

struct Verdict {
    State state = State::Unknown;
    QString why;
    QString reading;
};

/// A serial port as the drivers look for it: SERIALn, then those over the network, over CAN and of the scripts.
struct Port {
    QString id, title;        // "serial1", "SERIAL1"
    QString protocolParam;
    BusType type = Uart;
    int number = 0;           // of its bus
    int serial = -1;          // SERIALn; -1: another
    int protocol = -1;
    int baud = 0;
    QList<Fact> facts;
    QList<Node> devices;
    QStringList taken;        // families that read it
        QStringList groups;
};

struct CanPort {
    int number = 1, driver = 1;
    int protocol = 0, protocol2 = 0;
    QList<Node> devices;
    bool first = true;        // of its driver: the second is the redundant line
};

class Builder
{
public:
    Builder(const Input &in, const Live &live) : m_in(in), m_live(live) {}

    Map run()
    {
        findPorts();
        findCans();
        for (const Family &f : families()) family(f);
        boardSensors();
        outputs();
        rcInput();
        pins();
        others();
        components();
        finishPorts();
        finishCans();
        finishRest();
        flightController();
        count();
        return m_map;
    }

private:
    // Parameters
    std::optional<double> p(const QString &name) const { return m_in.param ? m_in.param(name) : std::nullopt; }
    int pi(const QString &name, int none = 0) const { const auto v = p(name); return v ? int(std::llround(*v)) : none; }
    QString label(const QString &name, double v) const { return m_in.label ? m_in.label(name, v) : QString(); }
    QString bits(const QString &name, double v) const { return m_in.bits ? m_in.bits(name, v) : QString(); }
    /// The first of these names the vehicle has.
    QString having(const QString &names) const
    {
        for (const QString &n : names.split('|'_L1))
            if (p(n)) return n;
        return {};
    }
    void fact(QList<Fact> &to, const QString &name, const QString &param, bool evenZero = false) const
    {
        const auto v = p(param);
        if (!v || (!evenZero && std::abs(*v) < 1e-9)) return;
        const QString l = label(param, *v);
        to << Fact{name, l.isEmpty() ? numText(*v) : u"%1 · %2"_s.arg(numText(*v), l), param};
    }
    void fact(QList<Fact> &to, const QString &name, const QString &value, const char *) const { to << Fact{name, value, {}}; }

    // Evidence
    std::optional<bool> health(quint32 bit) const
    {
        const mavlink_message_t *m = m_live.get(MAVLINK_MSG_ID_SYS_STATUS);
        if (!m) return std::nullopt;
        if (!(mavlink_msg_sys_status_get_onboard_control_sensors_present(m) & mavlink_msg_sys_status_get_onboard_control_sensors_enabled(m) & bit)) return std::nullopt;
        return (mavlink_msg_sys_status_get_onboard_control_sensors_health(m) & bit) != 0;
    }
    /// The bytes of a serial port. `mustAnswer`: with nothing coming in, nobody is there.
    Verdict traffic(const Port &port, bool mustAnswer) const
    {
        if (port.serial < 0 || !m_live.uarts) return {State::Unknown, u"The vehicle does not tell the traffic of this port"_s, {}};
        const auto it = m_live.uarts->constFind(port.serial);
        if (it == m_live.uarts->constEnd()) return {State::Unknown, u"This board has no such port"_s, {}};
        const QString r = u"↓ %1 · ↑ %2"_s.arg(rateText(it->rx), rateText(it->tx));
        if (it->rx > 0) return {State::Ok, u"Data comes in"_s, r};
        if (it->hardware.startsWith("OTG"_L1) && it->tx <= 0) return {State::Unknown, u"USB port with nothing plugged in"_s, r};
        if (it->tx > 0 && !mustAnswer) return {State::Ok, u"Data goes out; this device never answers"_s, r};
        if (it->tx > 0) return {State::Dead, u"The autopilot transmits, nothing answers"_s, r};
        return {State::Dead, u"No data in or out"_s, r};
    }

    // ── Ports ──

    void findPorts()
    {
        const auto common = [&](Port &port, const QString &protocol, const QString &baud) {
            port.protocolParam = protocol;
            port.protocol = pi(protocol, -1);
            port.baud = baud.isEmpty() ? 0 : baudOf(pi(baud));
            fact(port.facts, u"Protocol"_s, protocol, true);
            if (port.baud > 0 && !baud.isEmpty()) port.facts << Fact{u"Baud rate"_s, QString::number(port.baud), baud};
        };
        for (int n = 0; n <= 9; ++n) {
            const QString base = u"SERIAL%1_"_s.arg(n);
            if (!p(base + "PROTOCOL"_L1)) continue;
            Port port;
            port.id = u"serial%1"_s.arg(n);
            port.title = u"SERIAL%1"_s.arg(n);
            port.number = port.serial = n;
            common(port, base + "PROTOCOL"_L1, base + "BAUD"_L1);
            if (const auto o = p(base + "OPTIONS"_L1); o && *o > 0) port.facts << Fact{u"Options"_s, bits(base + "OPTIONS"_L1, *o), base + "OPTIONS"_L1};
            fact(port.facts, u"Flow control"_s, u"BRD_SER%1_RTSCTS"_s.arg(n));
            port.groups << base;
            if (m_live.uarts && m_live.uarts->contains(n)) {
                const UartRate r = m_live.uarts->value(n);
                port.facts.prepend(Fact{u"Hardware"_s, r.hardware, {}});
                if (r.dropped) port.facts << Fact{u"Bytes lost"_s, QString::number(r.dropped), {}};
            }
            if (port.protocol < 0) {
                m_map.freePorts << port.title;
                m_idle << port;
                continue;
            }
            m_ports << port;
        }
        if (pi(u"NET_ENABLE"_s, pi(u"NET_ENABLED"_s)) > 0) {
            for (int n = 1; n <= 4; ++n) {
                const QString base = u"NET_P%1_"_s.arg(n);
                if (pi(base + "TYPE"_L1) <= 0) continue;
                Port port;
                port.id = u"net%1"_s.arg(n);
                port.title = u"NET_P%1"_s.arg(n);
                port.type = Net;
                port.number = n;
                port.groups << base;
                fact(port.facts, u"Type"_s, base + "TYPE"_L1);
                port.facts << Fact{u"Address"_s, ip(base + "IP"_L1) + ':'_L1 + QString::number(pi(base + "PORT"_L1)), base + "IP0"_L1};
                common(port, base + "PROTOCOL"_L1, {});
                port.facts += netFacts();
                m_ports << port;
            }
        }
        for (int d = 1; d <= 3; ++d) {
            if (pi(u"CAN_D%1_UC_SER_EN"_s.arg(d)) <= 0) continue;
            for (int s = 1; s <= 3; ++s) {
                const QString base = u"CAN_D%1_UC_S%2_"_s.arg(d).arg(s);
                if (pi(base + "IDX"_L1, -1) < 0 || pi(base + "PRO"_L1, -1) < 0) continue;
                Port port;
                port.id = u"can%1s%2"_s.arg(d).arg(s);
                port.title = u"CAN_D%1_UC_S%2"_s.arg(d).arg(s);
                port.type = Can;
                port.number = d;
                port.groups << base;
                fact(port.facts, u"Node"_s, base + "NOD"_L1);
                fact(port.facts, u"Port of the node"_s, base + "IDX"_L1, true);
                common(port, base + "PRO"_L1, base + "BD"_L1);
                m_ports << port;
            }
        }
        if (pi(u"SCR_ENABLE"_s) > 0 && pi(u"SCR_SDEV_EN"_s) > 0) {
            for (int s = 1; s <= 3; ++s) {
                const QString name = u"SCR_SDEV%1_PROTO"_s.arg(s);
                if (pi(name, -1) < 0) continue;
                Port port;
                port.id = u"scr%1"_s.arg(s);
                port.title = u"SCR_SDEV%1"_s.arg(s);
                port.type = Script;
                port.number = s;
                common(port, name, {});
                m_ports << port;
            }
        }
    }

    QString ip(const QString &base) const
    {
        QStringList q;
        for (int i = 0; i < 4; ++i) q << QString::number(pi(base + QString::number(i)));
        return q.join('.'_L1);
    }
    QList<Fact> netFacts() const
    {
        QList<Fact> out;
        fact(out, u"DHCP"_s, u"NET_DHCP"_s, true);
        if (pi(u"NET_DHCP"_s) == 0) {
            out << Fact{u"Autopilot address"_s, u"%1/%2"_s.arg(ip(u"NET_IPADDR"_s)).arg(pi(u"NET_NETMASK"_s)), u"NET_IPADDR0"_s};
            out << Fact{u"Gateway"_s, ip(u"NET_GWADDR"_s), u"NET_GWADDR0"_s};
        }
        return out;
    }

    /// AP_SerialManager::find_serial: the nth port of a protocol. MAVLink 1 and 2 count as one.
    Port *port(int protocol, int instance)
    {
        for (Port &x : m_ports)
            if ((x.protocol == protocol || (protocol == kMav1 && x.protocol == kMav2)) && instance-- == 0) return &x;
        return nullptr;
    }

    void findCans()
    {
        QSet<int> drivers;
        for (int n = 1; n <= 3; ++n) {
            const int d = pi(u"CAN_P%1_DRIVER"_s.arg(n));
            if (d <= 0) continue;
            CanPort c;
            c.number = n;
            c.driver = d;
            c.protocol = pi(u"CAN_D%1_PROTOCOL"_s.arg(d));
            c.protocol2 = pi(u"CAN_D%1_PROTOCOL2"_s.arg(d));
            c.first = !drivers.contains(d);
            drivers.insert(d);
            m_cans << c;
        }
    }
    /// The port of a protocol; `driver` (1-based) when it is known.
    CanPort *can(int protocol, int driver = 0)
    {
        for (CanPort &c : m_cans)
            if (c.first && (c.protocol == protocol || c.protocol2 == protocol) && (driver <= 0 || c.driver == driver)) return &c;
        return nullptr;
    }

    /// A DroneCAN node on a port: it says it is alive once a second.
    std::optional<Verdict> nodeVerdict(const CanPort &c, int node) const
    {
        for (const CanPort &x : m_cans) {
            if (x.driver != c.driver) continue;
            const auto nodes = m_live.can.nodes(x.number - 1);
            const auto it = nodes.constFind(node);
            if (it != nodes.constEnd() && m_live.now - it->time < Live::kStaleMs * 3) return nodeState(*it);
        }
        if (listened(c)) return Verdict{State::Dead, u"This node is not on the bus"_s, {}};
        return std::nullopt;
    }
    bool listened(const CanPort &c) const
    {
        const auto it = m_live.canHeard.constFind(c.number - 1);
        return it != m_live.canHeard.constEnd() && m_live.now - *it > Live::kStaleMs;
    }
    static Verdict nodeState(const DroneCanNodes::Node &n)
    {
        const QString r = u"%1 · %2"_s.arg(DroneCanNodes::healthName(n.health), DroneCanNodes::modeName(n.mode));
        if (n.health >= 2) return {State::Dead, u"The node reports an error"_s, r};
        return {State::Ok, u"The node is on the bus"_s, r};
    }
    void nodeFacts(QList<Fact> &to, const CanPort &c, int id) const
    {
        for (const CanPort &x : m_cans) {
            if (x.driver != c.driver) continue;
            const auto nodes = m_live.can.nodes(x.number - 1);
            const auto it = nodes.constFind(id);
            if (it == nodes.constEnd()) continue;
            if (!it->name.isEmpty()) to << Fact{u"Node name"_s, it->name, {}};
            if (!it->software.isEmpty()) to << Fact{u"Node firmware"_s, it->software, {}};
            if (!it->hardware.isEmpty()) to << Fact{u"Node hardware"_s, it->hardware, {}};
            if (!it->uid.isEmpty()) to << Fact{u"Unique id"_s, it->uid, {}};
            to << Fact{u"Uptime"_s, u"%1 s"_s.arg(it->uptime), {}};
            return;
        }
    }

    // ── Where a device goes ──

    QList<Node> &shelf(BusType type, int number = -1) { return m_shelves[{int(type), number}]; }

    void onCan(Node n, int protocol, int driver, int node, const Verdict &own)
    {
        CanPort *c = can(protocol, driver);
        if (!c) c = can(protocol);
        if (!c) return lost(std::move(n), u"Set in the parameters, but no CAN driver has its protocol"_s);
        if (node > 0) {
            n.detail = u"node %1"_s.arg(node);
            nodeFacts(n.facts, *c, node);
            m_claimed.insert({c->driver, node});
        }
        settle(n, own);
        if (n.state == State::Unknown && node > 0)
            if (const auto v = nodeVerdict(*c, node)) settle(n, *v);
        c->devices << n;
    }
    void lost(Node n, const QString &why)
    {
        n.state = State::Dead;
        n.why = why;
        shelf(None) << n;
    }
    static void settle(Node &n, const Verdict &v)
    {
        n.state = v.state;
        if (!v.why.isEmpty()) n.why = v.why;
        if (!v.reading.isEmpty()) n.reading = v.reading;
    }

    // ── The families ──

    void family(const Family &f)
    {
        QMap<int, int> taken;   // by protocol: the ports this family has used
        const QString id = QString::fromLatin1(f.id);
        const bool one = f.types.size() == 1;
        for (int i = 0; i < f.types.size(); ++i) {
            const QString param = having(f.types[i]);
            if (param.isEmpty()) continue;
            const int type = pi(param);
            const auto d = std::find_if(f.drivers.begin(), f.drivers.end(), [type](const Driver &x) { return x.type == type; });
            if (d == f.drivers.end() && type <= 0) continue;
            if (id == "arspd"_L1 && p(u"ARSPD_ENABLE"_s) && pi(u"ARSPD_ENABLE"_s) == 0) continue;
            if (id == "grip"_L1 && pi(u"GRIP_ENABLE"_s) == 0) continue;
            if (id == "plnd"_L1 && pi(u"PLND_ENABLED"_s) == 0) continue;
            if (id == "wndspd"_L1 && pi(u"WNDVN_TYPE"_s) == 0) continue;

            Node n;
            n.id = u"%1%2"_s.arg(id).arg(i + 1);
            n.kind = QString::fromLatin1(f.kind);
            n.title = one ? QString::fromLatin1(f.title) : u"%1 %2"_s.arg(QLatin1String(f.title)).arg(i + 1);
            n.name = label(param, type);
            if (n.name.isEmpty()) n.name = u"type %1"_s.arg(type);
            n.facts << Fact{u"Driver"_s, u"%1 · %2"_s.arg(type).arg(n.name), param};
            for (const QString &what : f.facts) fact(n.facts, factName(what), sibling(param, what));
            n.groups << param.left(param.lastIndexOf('_'_L1) + 1);

            const Verdict own = evidence(id, i, type);
            if (d == f.drivers.end()) {
                // A driver newer than this table: the port is not known, the sensor is there
                settle(n, own);
                shelf(Virtual) << n;
                continue;
            }
            place(f, *d, i, param, n, own, taken);
        }
    }

    /// The parameter `what` of the same instance: GPS_TYPE2 → GPS_RATE_MS2, RNGFND1_TYPE → RNGFND1_PIN.
    static QString sibling(const QString &typeParam, const QString &what)
    {
        const qsizetype at = std::max(typeParam.lastIndexOf("_TYPE"_L1), typeParam.lastIndexOf("_MONITOR"_L1));
        const QString tail = typeParam.back().isDigit() && typeParam.contains("_TYPE"_L1) ? QString(typeParam.back()) : QString();
        return typeParam.left(at + 1) + what + tail;
    }
    static QString factName(const QString &what)
    {
        static const QHash<QString, QString> names = {
            {u"GNSS_MODE"_s, u"Constellations"_s}, {u"RATE_MS"_s, u"Period ms"_s}, {u"COM_PORT"_s, u"Receiver port"_s}, {u"CAN_OVRIDE"_s, u"Forced node"_s},
            {u"DELAY_MS"_s, u"Delay ms"_s}, {u"ORIENT"_s, u"Orientation"_s}, {u"MIN"_s, u"Minimum"_s}, {u"MIN_CM"_s, u"Minimum cm"_s}, {u"MAX"_s, u"Maximum"_s},
            {u"MAX_CM"_s, u"Maximum cm"_s}, {u"PIN"_s, u"Pin"_s}, {u"STOP_PIN"_s, u"Stop pin"_s}, {u"SCALING"_s, u"Scale"_s}, {u"RECV_ID"_s, u"CAN receive id"_s},
            {u"GNDCLR"_s, u"Ground clearance"_s}, {u"GNDCLEAR"_s, u"Ground clearance"_s}, {u"YAW_CORR"_s, u"Yaw correction"_s}, {u"ORIENT_YAW"_s, u"Yaw orientation"_s},
            {u"HGT_OVR"_s, u"Height override"_s}, {u"USE"_s, u"In use"_s}, {u"RATIO"_s, u"Ratio"_s}, {u"AUTOCAL"_s, u"Auto calibration"_s},
            {u"TUBE_ORDR"_s, u"Tube order"_s}, {u"TUBE_ORDER"_s, u"Tube order"_s}, {u"PSI_RANGE"_s, u"Range psi"_s}, {u"CAPACITY"_s, u"Capacity mAh"_s},
            {u"SERIAL_NUM"_s, u"Battery id"_s}, {u"VOLT_PIN"_s, u"Voltage pin"_s}, {u"CURR_PIN"_s, u"Current pin"_s}, {u"VOLT_MULT"_s, u"Voltage multiplier"_s},
            {u"AMP_PERVLT"_s, u"Amperes per volt"_s}, {u"FL_PIN"_s, u"Fuel level pin"_s}, {u"ESC_MASK"_s, u"ESC mask"_s}, {u"ESC_INDEX"_s, u"ESC index"_s},
            {u"SUM_MASK"_s, u"Batteries summed"_s}, {u"LOW_VOLT"_s, u"Low voltage"_s}, {u"CRT_VOLT"_s, u"Critical voltage"_s}, {u"CHANNEL"_s, u"Channel"_s},
            {u"SHUNT"_s, u"Shunt"_s}, {u"DC_ID"_s, u"DroneCAN sensor id"_s}, {u"SRC"_s, u"Measures"_s}, {u"SRC_ID"_s, u"Source number"_s}, {u"MSG_ID"_s, u"Message id"_s},
            {u"FUEL_DENS"_s, u"Fuel density"_s}, {u"RATE_MAX"_s, u"Maximum rate"_s}, {u"SCALE"_s, u"Scale"_s}, {u"DEFLT_MODE"_s, u"Default mode"_s},
            {u"PITCH_MIN"_s, u"Pitch minimum"_s}, {u"PITCH_MAX"_s, u"Pitch maximum"_s}, {u"YAW_MIN"_s, u"Yaw minimum"_s}, {u"YAW_MAX"_s, u"Yaw maximum"_s},
            {u"DEVID"_s, u"Device id"_s}, {u"DURATION"_s, u"Trigger time"_s}, {u"TRIGG_DIST"_s, u"Trigger distance"_s}, {u"MNT_INST"_s, u"On gimbal"_s},
            {u"FEEDBAK_PIN"_s, u"Feedback pin"_s}, {u"RC_TYPE"_s, u"RunCam type"_s}, {u"ICAO_ID"_s, u"ICAO address"_s}, {u"RF_CAPABLE"_s, u"RF capability"_s},
            {u"RF_SELECT"_s, u"RF enabled"_s}, {u"LIST_MAX"_s, u"Vessels listed"_s}, {u"RATE"_s, u"Rate Hz"_s}, {u"SENSORS"_s, u"Sensors used"_s},
            {u"OPTIONS"_s, u"Options"_s}, {u"EST_TYPE"_s, u"Estimator"_s}, {u"DIR_PIN"_s, u"Direction pin"_s}, {u"DIR_OFS"_s, u"Direction offset"_s},
            {u"CPR"_s, u"Counts per turn"_s}, {u"RADIUS"_s, u"Wheel radius"_s}, {u"PINA"_s, u"Pin A"_s}, {u"PINB"_s, u"Pin B"_s}, {u"POWER"_s, u"Power"_s},
            {u"DE_PIN"_s, u"DE pin"_s}, {u"ONOFF_PIN"_s, u"On/off pin"_s}, {u"GRAB"_s, u"Grab PWM"_s}, {u"RELEASE"_s, u"Release PWM"_s}, {u"CAN_ID"_s, u"CAN hardpoint"_s},
            {u"LOGIC"_s, u"Logic"_s}};
        return names.value(what, what);
    }

    void place(const Family &f, const Driver &d, int i, const QString &param, Node n, const Verdict &own, QMap<int, int> &taken)
    {
        const QString id = QString::fromLatin1(f.id);
        switch (d.bus) {
        case Uart: {
            Port *x = port(d.arg, d.shares ? 0 : taken[d.arg]);
            if (!x && d.arg == kMsp) x = port(kDisplayPort, 0);
            if (!x) return lost(n, u"Set in the parameters, but no serial port has its protocol"_s);
            if (!d.shares) ++taken[d.arg];
            n.detail = baudText(x->baud);
            const Verdict t = traffic(*x, true);
            // Its own message first; without one, or when it only repeats what it was told (a gimbal), the bytes of the port
            const bool port = own.state == State::Unknown || (id == "mnt"_L1 && t.state == State::Dead);
            settle(n, port ? t : own);
            if (port && !own.reading.isEmpty() && t.state != State::Dead) n.reading = own.reading;
            x->taken << id;
            x->devices << n;
            return;
        }
        case Can: {
            int node = 0, driver = 0;
            if (id == "gps"_L1) node = pi(having(u"GPS%1_CAN_NODEID|GPS_CAN_NODEID%1"_s.arg(i + 1)));
            if (id == "arspd"_L1) {
                const DevId dev = DevId::of(quint32(pi(sibling(param, u"DEVID"_s))));
                if (dev.bus == 3) node = dev.address, driver = dev.number + 1;
            }
            if (id == "rngfnd"_L1 || id == "prx"_L1) fact(n.facts, u"Sensor id"_s, sibling(param, u"ADDR"_s));
            return onCan(n, d.arg, driver, node, own);
        }
        case I2c: {
            int bus = -1, address = d.arg;
            QString busParam, addressParam;
            if (id == "arspd"_L1) {
                const DevId dev = DevId::of(quint32(pi(sibling(param, u"DEVID"_s))));
                bus = pi(sibling(param, u"BUS"_s), -1);
                busParam = sibling(param, u"BUS"_s);
                if (dev.bus == 1) bus = dev.number, address = dev.address;
            } else if (id == "batt"_L1) {
                busParam = having(sibling(param, u"I2C_BUS"_s) + '|'_L1 + sibling(param, u"BUS"_s));
                addressParam = having(sibling(param, u"I2C_ADDR"_s));
                bus = pi(busParam, d.type == 28 ? 0 : -1);
            } else if (id == "temp"_L1) {
                busParam = sibling(param, u"BUS"_s);
                addressParam = sibling(param, u"ADDR"_s);
                bus = pi(busParam, -1);
            } else if (id == "plnd"_L1) {
                busParam = u"PLND_BUS"_s;
                bus = pi(busParam, -1);
            } else if (id == "rngfnd"_L1) {
                addressParam = sibling(param, u"ADDR"_s);
            } else if (id == "flow"_L1) {
                address = d.arg + pi(u"FLOW_ADDR"_s);
            }
            if (const int a = pi(addressParam); !addressParam.isEmpty() && a > 0) address = a;
            if (address > 0) {
                n.detail = hexText(address);
                n.facts << Fact{u"I2C address"_s, n.detail, addressParam};
            }
            if (bus >= 0) n.facts << Fact{u"I2C bus"_s, QString::number(bus), busParam};
            else n.facts << Fact{u"I2C bus"_s, u"looked for on every bus"_s, {}};
            settle(n, own);
            if (n.state == State::Unknown && n.why.isEmpty()) n.why = u"The vehicle sends nothing about it"_s;
            shelf(I2c, bus) << n;
            return;
        }
        default: break;
        }
        settle(n, own);
        if (d.bus == Mavlink && n.state == State::Unknown) settle(n, componentVerdict(id));
        if (n.why.isEmpty())
            n.why = d.bus == Pwm || d.bus == Gpio ? u"It does not answer: nothing tells whether it is there"_s : u"The vehicle sends nothing about it"_s;
        shelf(d.bus) << n;
    }

    /// The MAVLink devices that send a heartbeat of their own.
    Verdict componentVerdict(const QString &family) const
    {
        const auto any = [&](auto test) {
            for (const Live::Component &c : m_live.components)
                if (test(c) && m_live.now - c.time < Live::kStaleMs) return true;
            return false;
        };
        const bool gimbal = family == "mnt"_L1, camera = family == "cam"_L1, viso = family == "viso"_L1;
        if (!gimbal && !camera && !viso) return {};
        const bool there = gimbal ? any([](const Live::Component &c) { return c.type == MAV_TYPE_GIMBAL || c.id == 154; })
                         : camera ? any([](const Live::Component &c) { return c.type == MAV_TYPE_CAMERA || (c.id >= 100 && c.id <= 105); })
                                  : any([](const Live::Component &c) { return c.id == 197 || c.id == 191; });
        return there ? Verdict{State::Ok, u"Its MAVLink heartbeat comes"_s, {}} : Verdict{};
    }

    // ── Evidence of each family ──

    Verdict evidence(const QString &family, int i, int type) const
    {
        if (family == "gps"_L1) return gps(i);
        if (family == "rngfnd"_L1) return rangefinder(i);
        if (family == "arspd"_L1) return airspeed(i);
        if (family == "batt"_L1) return battery(i);
        if (family == "rpm"_L1) return rpm(i);
        if (family == "prx"_L1) return byBit(MAV_SYS_STATUS_SENSOR_PROXIMITY, family);
        if (family == "viso"_L1) return byBit(MAV_SYS_STATUS_SENSOR_VISION_POSITION, family);
        if (family == "flow"_L1) {
            Verdict v = byBit(MAV_SYS_STATUS_SENSOR_OPTICAL_FLOW, family);
            if (const auto *m = m_live.get(MAVLINK_MSG_ID_OPTICAL_FLOW)) v.reading = u"quality %1"_s.arg(mavlink_msg_optical_flow_get_quality(m));
            return v;
        }
        if (family == "efi"_L1) {
            const auto *m = m_live.get(MAVLINK_MSG_ID_EFI_STATUS);
            if (!m) return {};
            const QString r = u"%1 rpm"_s.arg(std::llround(mavlink_msg_efi_status_get_rpm(m)));
            return mavlink_msg_efi_status_get_health(m) ? Verdict{State::Ok, u"The engine unit answers"_s, r} : Verdict{State::Dead, u"No data from the engine unit"_s, r};
        }
        if (family == "gen"_L1) {
            const auto *m = m_live.get(MAVLINK_MSG_ID_GENERATOR_STATUS);
            if (!m) return {};
            if (mavlink_msg_generator_status_get_status(m) & MAV_GENERATOR_STATUS_FLAG_COMMUNICATION_WARNING) return {State::Dead, u"The generator does not answer"_s, {}};
            const int speed = mavlink_msg_generator_status_get_generator_speed(m);
            return {State::Ok, u"The generator answers"_s, speed < 65535 ? u"%1 rpm"_s.arg(speed) : QString()};
        }
        if (family == "winch"_L1) {
            const auto *m = m_live.get(MAVLINK_MSG_ID_WINCH_STATUS);
            if (!m) return {};
            return mavlink_msg_winch_status_get_status(m) & MAV_WINCH_STATUS_HEALTHY ? Verdict{State::Ok, u"The winch is healthy"_s, {}}
                                                                                    : Verdict{State::Dead, u"The winch does not answer"_s, {}};
        }
        if (family == "mnt"_L1) {
            const auto *m = m_live.get(MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS);
            if (!m || i > 0) return {};
            if (mavlink_msg_gimbal_device_attitude_status_get_failure_flags(m)) return {State::Dead, u"The gimbal reports a failure"_s, {}};
            if (type == 1 || type == 7) return {State::Unknown, u"Moved by servos, which do not answer"_s, {}};
            if (type == 6) return {State::Ok, u"It tells where it points"_s, {}};
            // The other drivers give the angles they asked for, or zeros, with no gimbal there
            return {State::Unknown, u"The angles sent do not tell whether the gimbal is there"_s, {}};
        }
        if (family == "adsb"_L1 && m_live.get(MAVLINK_MSG_ID_ADSB_VEHICLE)) return {State::Ok, u"Traffic comes from it"_s, {}};
        if (family == "eahrs"_L1 && pi(u"AHRS_EKF_TYPE"_s) == 11) return byBit(MAV_SYS_STATUS_AHRS, {});
        return {};
    }

    /// The health of a whole kind of sensor: of this one only when it is alone, or all are well.
    Verdict byBit(quint32 bit, const QString &family) const
    {
        const auto h = health(bit);
        if (!h) return {};
        if (*h) return {State::Ok, u"The vehicle reports it healthy"_s, {}};
        int many = 0;
        for (const Family &f : families())
            if (family == QLatin1String(f.id))
                for (const QString &t : f.types)
                    if (const QString name = having(t); !name.isEmpty() && pi(name) > 0) ++many;
        if (many > 1) return {State::Unknown, u"One of its kind is unhealthy, the vehicle does not say which"_s, {}};
        return {State::Dead, u"The vehicle reports it unhealthy"_s, {}};
    }

    Verdict gps(int i) const
    {
        static const char *const fixes[] = {"no GPS", "no fix", "2D fix", "3D fix", "DGPS", "RTK float", "RTK fixed", "static", "PPP"};
        int fix, sats;
        if (i == 0) {
            const auto *m = m_live.get(MAVLINK_MSG_ID_GPS_RAW_INT);
            if (!m) return {};
            fix = mavlink_msg_gps_raw_int_get_fix_type(m);
            sats = mavlink_msg_gps_raw_int_get_satellites_visible(m);
        } else {
            const auto *m = m_live.get(MAVLINK_MSG_ID_GPS2_RAW);
            if (!m) return {};
            fix = mavlink_msg_gps2_raw_get_fix_type(m);
            sats = mavlink_msg_gps2_raw_get_satellites_visible(m);
        }
        if (fix == 0) return {State::Dead, u"The autopilot does not find the receiver"_s, u"no GPS"_s};
        QString r = QLatin1String(fixes[std::clamp(fix, 0, 8)]);
        if (sats < 255) r += u" · %1 sat"_s.arg(sats);
        return {State::Ok, u"The receiver answers"_s, r};
    }

    Verdict rangefinder(int i) const
    {
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_DISTANCE_SENSOR, i))
            return {State::Ok, u"Distances come in"_s, u"%1 m"_s.arg(mavlink_msg_distance_sensor_get_current_distance(m) / 100.0, 0, 'f', 2)};
        // ArduPilot sends DISTANCE_SENSOR for those with data only; with a proximity made of rangefinders it keeps some to itself
        for (int k = 1; k <= 5; ++k)
            if (pi(u"PRX%1_TYPE"_s.arg(k)) == 4) return {};
        if (m_live.silent(MAVLINK_MSG_ID_DISTANCE_SENSOR, i)) return {State::Dead, u"No distance comes from it"_s, {}};
        return {};
    }

    Verdict airspeed(int i) const
    {
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_AIRSPEED, i)) {
            const QString r = u"%1 m/s"_s.arg(mavlink_msg_airspeed_get_airspeed(m), 0, 'f', 1);
            return mavlink_msg_airspeed_get_flags(m) & AIRSPEED_SENSOR_UNHEALTHY ? Verdict{State::Dead, u"The vehicle reports it unhealthy"_s, {}}
                                                                               : Verdict{State::Ok, u"The vehicle reports it healthy"_s, r};
        }
        return byBit(MAV_SYS_STATUS_SENSOR_DIFFERENTIAL_PRESSURE, u"arspd"_s);
    }

    Verdict battery(int i) const
    {
        const auto *m = m_live.get(MAVLINK_MSG_ID_BATTERY_STATUS, i);
        if (!m) return {};
        std::uint16_t cells[10] = {};
        mavlink_msg_battery_status_get_voltages(m, cells);
        double v = 0;
        for (const std::uint16_t c : cells)
            if (c != 0xFFFF) v += c / 1000.0;
        QStringList r;
        if (v > 0) r << u"%1 V"_s.arg(v, 0, 'f', 1);
        if (const int a = mavlink_msg_battery_status_get_current_battery(m); a >= 0) r << u"%1 A"_s.arg(a / 100.0, 0, 'f', 1);
        if (const int pct = mavlink_msg_battery_status_get_battery_remaining(m); pct >= 0) r << u"%1 %"_s.arg(pct);
        if (mavlink_msg_battery_status_get_charge_state(m) == MAV_BATTERY_CHARGE_STATE_UNHEALTHY) {
            // Up to ArduPilot 4.6 one unhealthy monitor makes them all say so (healthy() without the instance)
            if (v > 1 && !mavlink_msg_battery_status_get_fault_bitmask(m) && m_live.get(MAVLINK_MSG_ID_BATTERY_STATUS, i ? 0 : 1))
                return {State::Unknown, u"One of its kind is unhealthy, the vehicle does not say which"_s, r.join(u" · "_s)};
            return {State::Dead, u"The vehicle reports it unhealthy"_s, r.join(u" · "_s)};
        }
        if (r.isEmpty()) return {};
        return {State::Ok, u"Measurements come in"_s, r.join(u" · "_s)};
    }

    Verdict rpm(int i) const
    {
        const auto *m = m_live.get(MAVLINK_MSG_ID_RPM);
        if (!m || i > 1) return {};
        const double v = i == 0 ? mavlink_msg_rpm_get_rpm1(m) : mavlink_msg_rpm_get_rpm2(m);
        return v < 0 ? Verdict{State::Dead, u"No speed comes from it"_s, {}} : Verdict{State::Ok, u"Measurements come in"_s, u"%1 rpm"_s.arg(std::llround(v))};
    }

    struct EscReading {
        double rpm = 0, volt = 0, amp = 0;
        int temperature = 0;
    };
    std::optional<EscReading> esc(int output) const   // 1-based
    {
        const int k = output - 1 - pi(u"ESC_TLM_MAV_OFS"_s);
        if (k < 0 || k >= 32) return std::nullopt;
        const auto *m = m_live.get(kEscMsgs[k / 4]);
        if (!m) return std::nullopt;
        // One layout for all of them
        mavlink_esc_telemetry_1_to_4_t t;
        mavlink_msg_esc_telemetry_1_to_4_decode(m, &t);
        const int j = k % 4;
        if (!t.count[j] && !t.rpm[j]) return std::nullopt;
        return EscReading{double(t.rpm[j]), t.voltage[j] / 100.0, t.current[j] / 100.0, t.temperature[j]};
    }

    // ── IMUs, compasses, barometers ──

    void boardSensors()
    {
        const auto where = [&](Node &n, const DevId &d, const QString &kind) {
            const QString chip = chipName(kind, d.type);
            switch (d.bus) {
            case 1: n.detail = u"I2C%1 %2"_s.arg(d.number).arg(hexText(d.address)); break;
            case 2: n.detail = u"SPI%1"_s.arg(d.number); break;
            case 3: n.detail = u"CAN node %1"_s.arg(d.address); break;
            case 4: n.detail = u"simulated"_s; break;
            case 5: n.detail = u"MSP"_s; break;
            case 6: n.detail = u"external AHRS"_s; break;
            case 7: n.detail = u"WSPI%1"_s.arg(d.number); break;
            default: break;
            }
            n.name = d.bus == 3 ? u"DroneCAN"_s : d.bus == 4 ? u"SITL"_s : !chip.isEmpty() ? chip : u"chip %1"_s.arg(d.type);
            n.facts << Fact{u"Chip"_s, n.name, {}} << Fact{u"Connected to"_s, n.detail, {}};
        };

        static constexpr uint32_t imuMsgs[] = {MAVLINK_MSG_ID_SCALED_IMU, MAVLINK_MSG_ID_SCALED_IMU2, MAVLINK_MSG_ID_SCALED_IMU3};
        const auto imuData = [&](int i) -> std::optional<mavlink_scaled_imu_t> {
            if (i > 2) return std::nullopt;
            const mavlink_message_t *m = m_live.get(imuMsgs[i]);
            if (!m) return std::nullopt;
            mavlink_scaled_imu_t d;   // the three have one layout
            mavlink_msg_scaled_imu_decode(m, &d);
            return d;
        };

        // IMUs
        for (int i = 0; i < 5; ++i) {
            const QString acc = i == 0 ? u"INS_ACC_ID"_s : i < 3 ? u"INS_ACC%1_ID"_s.arg(i + 1) : u"INS%1_ACC_ID"_s.arg(i + 1);
            const QString gyr = i == 0 ? u"INS_GYR_ID"_s : i < 3 ? u"INS_GYR%1_ID"_s.arg(i + 1) : u"INS%1_GYR_ID"_s.arg(i + 1);
            const auto a = quint32(pi(acc)), g = quint32(pi(gyr));
            if (!a && !g) continue;
            Node n;
            n.id = u"imu%1"_s.arg(i + 1);
            n.kind = u"IMU"_s;
            n.title = u"IMU %1"_s.arg(i + 1);
            where(n, DevId::of(a ? a : g), u"imu"_s);
            fact(n.facts, u"Accelerometer id"_s, acc);
            fact(n.facts, u"Gyroscope id"_s, gyr);
            fact(n.facts, u"In use"_s, i == 0 ? u"INS_USE"_s : i < 3 ? u"INS_USE%1"_s.arg(i + 1) : u"INS%1_USE"_s.arg(i + 1), true);
            const auto hg = health(MAV_SYS_STATUS_SENSOR_3D_GYRO), ha = health(MAV_SYS_STATUS_SENSOR_3D_ACCEL);
            Verdict v;
            if (const auto d = imuData(i)) {
                if (!d->xacc && !d->yacc && !d->zacc) v = {State::Dead, u"No acceleration comes from it"_s, {}};
                else {
                    v = {State::Ok, u"Measurements come in"_s, u"%1 g"_s.arg(std::hypot(d->xacc, d->yacc, d->zacc) / 1000.0, 0, 'f', 2)};
                    if (d->temperature) v.reading += u" · %1 °C"_s.arg(d->temperature / 100.0, 0, 'f', 0);
                    if (hg && ha && !(*hg && *ha))
                        v = pi(u"INS_ACC2_ID"_s) ? Verdict{State::Unknown, u"One of its kind is unhealthy, the vehicle does not say which"_s, v.reading}
                                                 : Verdict{State::Dead, u"The vehicle reports it unhealthy"_s, v.reading};
                }
            } else if (hg && ha && *hg && *ha) {
                v = {State::Ok, u"The vehicle reports all of its kind healthy"_s, {}};
            } else if (i < 3 && m_live.silent(imuMsgs[i]) && imuData(0)) {
                v = {State::Dead, u"No acceleration comes from it"_s, {}};
            }
            settle(n, v);
            m_map.sensors << n;
            const DevId d = DevId::of(a ? a : g);
            sensorOnBus(n, d, d.bus == 3 || d.bus == 5 || d.bus == 6);
        }

        // Compasses
        if (!p(u"COMPASS_ENABLE"_s) || pi(u"COMPASS_ENABLE"_s) != 0) {
            for (int i = 0; i < 8; ++i) {
                const QString n1 = i == 0 ? QString() : QString::number(i + 1);
                const auto id = quint32(pi(u"COMPASS_DEV_ID"_s + n1));
                if (!id) continue;
                const DevId d = DevId::of(id);
                Node n;
                n.id = u"mag%1"_s.arg(i + 1);
                n.kind = u"COMPASS"_s;
                n.title = u"COMPASS %1"_s.arg(i + 1);
                where(n, d, u"compass"_s);
                fact(n.facts, u"Device id"_s, u"COMPASS_DEV_ID"_s + n1);
                Verdict v;
                bool external = false;
                if (i < 3) {
                    const QString ext = i == 0 ? u"COMPASS_EXTERNAL"_s : u"COMPASS_EXTERN%1"_s.arg(i + 1);
                    external = pi(ext) > 0;
                    fact(n.facts, u"Mounted"_s, ext, true);
                    fact(n.facts, u"In use"_s, u"COMPASS_USE"_s + n1, true);
                    fact(n.facts, u"Orientation"_s, u"COMPASS_ORIENT"_s + n1);
                    const auto h = health(MAV_SYS_STATUS_SENSOR_3D_MAG);
                    if (const auto data = imuData(i)) {
                        const double f = std::hypot(data->xmag, data->ymag, data->zmag);
                        if (f < 1) v = {State::Dead, u"No field comes from it"_s, {}};
                        else if (h && !*h && !pi(u"COMPASS_DEV_ID2"_s)) v = {State::Dead, u"The vehicle reports it unhealthy"_s, u"%1 mGauss"_s.arg(std::llround(f))};
                        else v = {State::Ok, u"Measurements come in"_s, u"%1 mGauss"_s.arg(std::llround(f))};
                    } else if (h && *h && i == 0) {
                        v = {State::Ok, u"The vehicle reports it healthy"_s, {}};
                    }
                } else {
                    v = {State::Unknown, u"Found, but beyond the three the autopilot uses"_s, {}};
                }
                // The id outlives its bus: with DroneCAN off it stays in the parameters
                const bool off = d.bus == 3 && !can(kDroneCan);
                if (off && v.state == State::Unknown) v.why = u"Remembered from before: DroneCAN is off"_s;
                settle(n, v);
                m_map.sensors << n;
                if (!off || v.state == State::Dead) sensorOnBus(n, d, external);
                // On CAN the bus may know better
                if (d.bus == 3 && v.state == State::Unknown)
                    if (const CanPort *c = can(kDroneCan))
                        if (const auto seen = nodeVerdict(*c, d.address)) settle(m_map.sensors.last(), *seen);
            }
        }

        // Barometers
        static constexpr uint32_t pressMsgs[] = {MAVLINK_MSG_ID_SCALED_PRESSURE, MAVLINK_MSG_ID_SCALED_PRESSURE2, MAVLINK_MSG_ID_SCALED_PRESSURE3};
        for (int i = 0; i < 3; ++i) {
            const QString param = u"BARO%1_DEVID"_s.arg(i + 1);
            const auto id = quint32(pi(param));
            if (!id) continue;
            const DevId d = DevId::of(id);
            Node n;
            n.id = u"baro%1"_s.arg(i + 1);
            n.kind = u"BAROMETER"_s;
            n.title = u"BAROMETER %1"_s.arg(i + 1);
            where(n, d, u"baro"_s);
            fact(n.facts, u"Device id"_s, param);
            if (pi(u"BARO_PRIMARY"_s) == i) n.facts << Fact{u"Primary"_s, u"yes"_s, u"BARO_PRIMARY"_s};
            const auto h = health(MAV_SYS_STATUS_SENSOR_ABSOLUTE_PRESSURE);
            Verdict v;
            if (const auto *m = m_live.get(pressMsgs[i])) {
                mavlink_scaled_pressure_t s;   // the three have one layout
                mavlink_msg_scaled_pressure_decode(m, &s);
                if (s.press_abs < 1) v = {State::Dead, u"No pressure comes from it"_s, {}};
                else {
                    v = {State::Ok, u"Measurements come in"_s, u"%1 hPa · %2 °C"_s.arg(s.press_abs, 0, 'f', 1).arg(s.temperature / 100.0, 0, 'f', 0)};
                    if (h && !*h)
                        v = pi(u"BARO2_DEVID"_s) ? Verdict{State::Unknown, u"One of its kind is unhealthy, the vehicle does not say which"_s, v.reading}
                                                 : Verdict{State::Dead, u"The vehicle reports it unhealthy"_s, v.reading};
                }
            } else if (h && *h) {
                v = {State::Ok, u"The vehicle reports all of its kind healthy"_s, {}};
            }
            settle(n, v);
            m_map.sensors << n;
            if (d.bus == 1) n.facts << Fact{u"Mounted"_s, u"on the board or outside, the vehicle does not tell"_s, {}};
            sensorOnBus(n, d, d.bus == 1);
        }
    }

    /// On the board beside the autopilot, off it on its bus.
    void sensorOnBus(Node n, const DevId &d, bool external)
    {
        if (d.bus == 4 || (!external && d.bus != 3 && d.bus != 5 && d.bus != 6)) {
            const BusType type = d.bus == 1 ? I2c : d.bus == 2 || d.bus == 7 ? Spi : Virtual;
            m_map.inner << Inner{type, type == Virtual ? -1 : d.number, n};
        } else if (d.bus == 1) {
            n.detail = hexText(d.address);
            shelf(I2c, d.number) << n;
        } else if (d.bus == 2 || d.bus == 7) {
            shelf(Spi, d.number) << n;
        } else if (d.bus == 3) {
            onCan(n, kDroneCan, d.number + 1, d.address, {n.state, n.why, n.reading});
        } else if (d.bus == 5 || d.bus == 6) {
            if (Port *x = port(d.bus == 5 ? kMsp : kAhrs, 0)) x->devices << n;
        }
    }

    // ── Servo outputs ──

    void outputs()
    {
        QList<Node> &shelfPwm = shelf(Pwm);
        const mavlink_message_t *raw[2] = {m_live.get(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW, 0), m_live.get(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW, 1)};
        std::uint16_t pwm[32] = {};
        for (int k = 0; k < 2; ++k) {
            if (!raw[k]) continue;
            mavlink_servo_output_raw_t s;
            mavlink_msg_servo_output_raw_decode(raw[k], &s);
            const std::uint16_t v[16] = {s.servo1_raw, s.servo2_raw, s.servo3_raw, s.servo4_raw, s.servo5_raw, s.servo6_raw, s.servo7_raw, s.servo8_raw,
                                         s.servo9_raw, s.servo10_raw, s.servo11_raw, s.servo12_raw, s.servo13_raw, s.servo14_raw, s.servo15_raw, s.servo16_raw};
            std::copy(std::begin(v), std::end(v), pwm + 16 * k);
        }
        const QString motorType = having(u"Q_M_PWM_TYPE|MOT_PWM_TYPE"_s);
        const auto blh = quint32(pi(u"SERVO_BLH_MASK"_s));
        struct Bus2 {
            const char *param;
            int protocol;
            const char *name;
        };
        static constexpr Bus2 serialBuses[] = {{"SERVO_VOLZ_MASK", kVolz, "Volz"}, {"SERVO_FTW_MASK", kFetTec, "FETtec"}};

        for (int ch = 1; ch <= 32; ++ch) {
            const QString base = u"SERVO%1_"_s.arg(ch);
            const int fn = pi(base + "FUNCTION"_L1);
            if (fn == 0 || fn == -1) continue;
            Node n;
            n.id = u"servo%1"_s.arg(ch);
            const int motor = servo::motorNumber(fn);
            const bool throttle = motor || fn == servo::kThrottle || fn == servo::kThrottleLeft || fn == servo::kThrottleRight;
            n.kind = throttle ? u"MOTOR"_s : u"SERVO"_s;
            n.title = u"SERVO%1"_s.arg(ch);
            n.name = label(base + "FUNCTION"_L1, fn);
            if (n.name.isEmpty()) n.name = u"function %1"_s.arg(fn);
            n.groups << base;
            n.facts << Fact{u"Function"_s, u"%1 · %2"_s.arg(fn).arg(n.name), base + "FUNCTION"_L1};
            if (const auto lo = p(base + "MIN"_L1), hi = p(base + "MAX"_L1); lo && hi) {
                n.detail = u"%1–%2 µs"_s.arg(numText(*lo), numText(*hi));
            }
            fact(n.facts, u"Minimum"_s, base + "MIN"_L1);
            fact(n.facts, u"Maximum"_s, base + "MAX"_L1);
            fact(n.facts, u"Trim"_s, base + "TRIM"_L1);
            fact(n.facts, u"Reversed"_s, base + "REVERSED"_L1);
            const bool blheli = blh & (1u << (ch - 1));
            if (motor && !motorType.isEmpty()) {
                fact(n.facts, u"Signal"_s, motorType, true);
                if (const QString t = label(motorType, pi(motorType)); t.startsWith("DShot"_L1)) n.detail = t;
            }
            if (blheli) fact(n.facts, u"BLHeli output"_s, u"SERVO_BLH_OTYPE"_s, true);

            // Which other bus carries it too
            bool elsewhere = false;
            for (CanPort &c : m_cans) {
                if (!c.first) continue;
                const QString drv = u"CAN_D%1_"_s.arg(c.driver);
                const quint32 bit = 1u << (ch - 1);
                const bool uc = c.protocol == kDroneCan && ((quint32(pi(drv + "UC_ESC_BM"_L1)) | quint32(pi(drv + "UC_SRV_BM"_L1))) & bit);
                const bool pc = c.protocol == kPiccolo && ((quint32(pi(drv + "PC_ESC_BM"_L1)) | quint32(pi(drv + "PC_SRV_BM"_L1))) & bit);
                if (!uc && !pc && !(c.protocol == kKdeCan && motor)) continue;
                n.facts << Fact{u"Also sent on"_s, u"CAN%1"_s.arg(c.number), {}};
                elsewhere = true;
            }
            for (const Bus2 &b : serialBuses)
                if (quint32(pi(QLatin1String(b.param))) & (1u << (ch - 1))) {
                    if (const Port *x = port(b.protocol, 0)) n.facts << Fact{u"Also sent on"_s, u"%1 (%2)"_s.arg(x->title, QLatin1String(b.name)), QLatin1String(b.param)};
                    elsewhere = true;
                }

            Verdict v;
            const int us = pwm[ch - 1];
            const auto t = throttle ? esc(ch) : std::nullopt;
            if (t) {
                v = {State::Ok, u"The ESC answers with its telemetry"_s, u"%1 rpm"_s.arg(std::llround(t->rpm))};
                n.facts << Fact{u"ESC"_s, u"%1 V · %2 A · %3 °C"_s.arg(t->volt, 0, 'f', 1).arg(t->amp, 0, 'f', 1).arg(t->temperature), {}};
            } else if (!raw[ch > 16]) {
                v = {State::Unknown, u"The vehicle has not sent its outputs"_s, {}};
            } else if (us > 0) {
                v = {State::Ok, throttle ? u"The signal goes out; the ESC sends no telemetry"_s : u"The signal goes out; a servo never answers"_s, u"%1 µs"_s.arg(us)};
            } else if (m_in.armed && !elsewhere) {
                v = {State::Dead, u"Armed, and no signal goes out"_s, {}};
            } else {
                v = {State::Unknown, u"No signal while disarmed"_s, {}};
            }
            settle(n, v);
            shelfPwm << n;
        }
        // The outputs first, then what else was put on this shelf
        std::stable_partition(shelfPwm.begin(), shelfPwm.end(), [](const Node &n) { return n.kind == "SERVO"_L1 || n.kind == "MOTOR"_L1; });

        // ESCs and servos of the CAN drivers
        for (CanPort &c : m_cans) {
            if (!c.first) continue;
            const QString drv = u"CAN_D%1_"_s.arg(c.driver);
            const auto box = [&](const char *param, bool isEsc, quint32 mask) {
                if (!mask) return;
                Node n;
                n.id = u"can%1%2"_s.arg(c.number).arg(isEsc ? u"esc"_s : u"srv"_s);
                n.kind = isEsc ? u"ESC"_s : u"SERVO"_s;
                n.title = isEsc ? u"CAN ESCs"_s : u"CAN SERVOS"_s;
                n.name = u"SERVO %1"_s.arg(maskText(mask));
                n.facts << Fact{u"Outputs"_s, maskText(mask), param ? drv + QLatin1String(param) : QString()};
                if (c.protocol == kDroneCan && isEsc) fact(n.facts, u"ESC offset"_s, drv + "UC_ESC_OF"_L1);
                Verdict v{State::Unknown, u"It sends no telemetry"_s, {}};
                if (isEsc) {
                    int all = 0, there = 0;
                    for (int ch = 1; ch <= 32; ++ch)
                        if (mask & (1u << (ch - 1))) ++all, there += esc(ch).has_value();
                    if (there) v = {there == all ? State::Ok : State::Dead, there == all ? u"Every ESC sends its telemetry"_s : u"Some ESCs send no telemetry"_s, u"%1/%2"_s.arg(there).arg(all)};
                }
                settle(n, v);
                c.devices << n;
            };
            if (c.protocol == kDroneCan) {
                box("UC_ESC_BM", true, quint32(pi(drv + "UC_ESC_BM"_L1)));
                box("UC_SRV_BM", false, quint32(pi(drv + "UC_SRV_BM"_L1)));
            } else if (c.protocol == kPiccolo) {
                box("PC_ESC_BM", true, quint32(pi(drv + "PC_ESC_BM"_L1)));
                box("PC_SRV_BM", false, quint32(pi(drv + "PC_SRV_BM"_L1)));
            } else if (c.protocol == kKdeCan) {
                quint32 motors = 0;
                for (int ch = 1; ch <= 32; ++ch)
                    if (servo::motorNumber(pi(u"SERVO%1_FUNCTION"_s.arg(ch)))) motors |= 1u << (ch - 1);
                box(nullptr, true, motors);
            }
        }
    }

    // ── RC ──

    void rcInput()
    {
        const mavlink_message_t *sys = m_live.get(MAVLINK_MSG_ID_SYS_STATUS), *rc = m_live.get(MAVLINK_MSG_ID_RC_CHANNELS);
        Verdict v{State::Unknown, u"The vehicle has not sent its state"_s, {}};
        if (sys) {
            const auto h = health(MAV_SYS_STATUS_SENSOR_RC_RECEIVER);
            v = !h ? Verdict{State::Dead, u"The autopilot has never seen an RC signal"_s, {}}
              : *h ? Verdict{State::Ok, u"RC frames come in"_s, {}} : Verdict{State::Dead, u"RC signal lost"_s, {}};
        }
        if (rc)
            if (const int q = mavlink_msg_rc_channels_get_rssi(rc); q < 255 && v.state == State::Ok) v.reading = u"RSSI %1 %"_s.arg(q * 100 / 254);
        m_rc = v;

        Node n;
        n.id = u"rcrx"_s;
        n.kind = u"RC RECEIVER"_s;
        n.title = u"RC RECEIVER"_s;
        n.name = bits(u"RC_PROTOCOLS"_s, pi(u"RC_PROTOCOLS"_s, 1));
        if (p(u"RC_PROTOCOLS"_s)) n.facts << Fact{u"Protocols accepted"_s, n.name, u"RC_PROTOCOLS"_s};
        fact(n.facts, u"RSSI from"_s, u"RSSI_TYPE"_s);
        fact(n.facts, u"RSSI pin"_s, u"RSSI_ANA_PIN"_s);
        fact(n.facts, u"RSSI channel"_s, u"RSSI_CHANNEL"_s);
        settle(n, v);
        m_rcFacts = n.facts;
        if (Port *x = port(kRcIn, 0)) {
            // What comes in elsewhere (the RC pin, an override) says nothing of this port
            if (v.state == State::Ok && traffic(*x, true).state == State::Dead) settle(n, {State::Dead, u"RC frames come in, but not through this port"_s, {}});
            x->devices << n;
            x->taken << u"rc"_s;
            m_rcPort = x->title;
        }

        // What each channel does
        QMap<int, QPair<QString, QString>> use;   // channel → name, parameter
        const auto map = [&](const char *param, const QString &name) {
            if (const int ch = pi(QLatin1String(param)); ch > 0) use.insert(ch, {name, QLatin1String(param)});
        };
        map("RCMAP_ROLL", u"Roll"_s);
        map("RCMAP_PITCH", u"Pitch"_s);
        map("RCMAP_THROTTLE", u"Throttle"_s);
        map("RCMAP_YAW", u"Yaw"_s);
        map("RCMAP_FORWARD", u"Forward"_s);
        map("RCMAP_LATERAL", u"Lateral"_s);
        map("FLTMODE_CH", u"Flight mode"_s);
        map("MODE_CH", u"Flight mode"_s);
        for (int ch = 1; ch <= 16; ++ch) {
            const QString param = u"RC%1_OPTION"_s.arg(ch);
            if (const int o = pi(param); o > 0) {
                const QString l = label(param, o);
                const QString name = l.isEmpty() ? u"option %1"_s.arg(o) : l;
                use.insert(ch, {use.contains(ch) ? use[ch].first + u" + "_s + name : name, param});
            }
        }
        mavlink_rc_channels_t c{};
        if (rc) mavlink_msg_rc_channels_decode(rc, &c);
        const std::uint16_t us[18] = {c.chan1_raw, c.chan2_raw, c.chan3_raw, c.chan4_raw, c.chan5_raw, c.chan6_raw, c.chan7_raw, c.chan8_raw, c.chan9_raw,
                                      c.chan10_raw, c.chan11_raw, c.chan12_raw, c.chan13_raw, c.chan14_raw, c.chan15_raw, c.chan16_raw, c.chan17_raw, c.chan18_raw};
        for (auto it = use.cbegin(); it != use.cend(); ++it) {
            const int ch = it.key();
            if (ch > 18) continue;
            Node x;
            x.id = u"rc%1"_s.arg(ch);
            x.kind = u"RC CHANNEL"_s;
            x.title = u"CH%1"_s.arg(ch);
            x.name = it->first;
            x.facts << Fact{u"Function"_s, it->first, it->second};
            const QString base = u"RC%1_"_s.arg(ch);
            x.groups << base;
            fact(x.facts, u"Minimum"_s, base + "MIN"_L1);
            fact(x.facts, u"Maximum"_s, base + "MAX"_L1);
            fact(x.facts, u"Trim"_s, base + "TRIM"_L1);
            fact(x.facts, u"Reversed"_s, base + "REVERSED"_L1);
            const int value = us[ch - 1];
            const bool on = value > 0 && value < 65535;
            if (v.state != State::Ok) settle(x, {State::Unknown, u"No RC signal to tell"_s, {}});
            else if (on) settle(x, {State::Ok, u"The receiver gives this channel"_s, u"%1 µs"_s.arg(value)});
            else settle(x, {rc ? State::Dead : State::Unknown, rc ? u"The receiver does not give this channel"_s : u"The vehicle has not sent its channels"_s, {}});
            shelf(Rc) << x;
        }
    }

    // ── Pins: relays, buttons, and the like ──

    void pins()
    {
        const mavlink_message_t *relays = m_live.get(MAVLINK_MSG_ID_RELAY_STATUS);
        for (int k = 1; k <= 16; ++k) {
            const QString base = u"RELAY%1_"_s.arg(k);
            const QString pinName = having(k == 1 ? u"RELAY1_PIN|RELAY_PIN"_s : base + "PIN"_L1 + '|'_L1 + u"RELAY_PIN%1"_s.arg(k));
            if (pinName.isEmpty()) continue;
            const int pin = pi(pinName, -1);
            const auto fn = p(base + "FUNCTION"_L1);
            if (pin < 0 || (fn && *fn < 1)) continue;
            Node n;
            n.id = u"relay%1"_s.arg(k);
            n.kind = u"RELAY"_s;
            n.title = u"RELAY %1"_s.arg(k);
            n.name = fn ? label(base + "FUNCTION"_L1, *fn) : u"Relay"_s;
            n.groups << base;
            fact(n.facts, u"Function"_s, base + "FUNCTION"_L1);
            fact(n.facts, u"Pin"_s, pinName, true);
            fact(n.facts, u"Inverted"_s, base + "INVERTED"_L1);
            fact(n.facts, u"At start"_s, base + "DEFAULT"_L1, true);
            const QString l = label(pinName, pin);
            n.detail = l.isEmpty() ? u"pin %1"_s.arg(pin) : l;
            Verdict v{State::Unknown, u"It does not answer: nothing tells whether it is there"_s, {}};
            if (relays && (mavlink_msg_relay_status_get_present(relays) & (1 << (k - 1))))
                v = {State::Ok, u"The autopilot drives this pin"_s, mavlink_msg_relay_status_get_on(relays) & (1 << (k - 1)) ? u"ON"_s : u"OFF"_s};
            if (pin >= 1000) onCan(n, kDroneCan, 0, 0, v);
            else {
                settle(n, v);
                shelf(Gpio) << n;
            }
        }
        const auto simple = [&](const QString &id, const QString &kind, const QString &title, const QString &name, const QString &pin, const QString &function = {}) {
            const int number = pi(pin, -1);
            if (number < 0) return;
            Node n;
            n.id = id;
            n.kind = kind;
            n.title = title;
            n.name = function.isEmpty() ? name : label(function, pi(function));
            const QString l = label(pin, number);
            n.detail = l.isEmpty() ? u"pin %1"_s.arg(number) : l;
            fact(n.facts, u"Pin"_s, pin, true);
            if (!function.isEmpty()) fact(n.facts, u"Function"_s, function);
            n.why = u"It does not answer: nothing tells whether it is there"_s;
            shelf(Gpio) << n;
        };
        if (pi(u"BTN_ENABLE"_s) > 0)
            for (int k = 1; k <= 4; ++k) simple(u"btn%1"_s.arg(k), u"BUTTON"_s, u"BUTTON %1"_s.arg(k), u"Button"_s, u"BTN_PIN%1"_s.arg(k), u"BTN_FUNC%1"_s.arg(k));
        if (pi(u"LGR_ENABLE"_s) > 0) {
            simple(u"lgr1"_s, u"LANDING GEAR"_s, u"GEAR DOWN"_s, u"Deployed switch"_s, u"LGR_DEPLOY_PIN"_s);
            simple(u"lgr2"_s, u"LANDING GEAR"_s, u"WEIGHT ON WHEELS"_s, u"Ground switch"_s, u"LGR_WOW_PIN"_s);
        }
        if (pi(u"NTF_BUZZ_PIN"_s) > 0) simple(u"buzzer"_s, u"BUZZER"_s, u"BUZZER"_s, u"Buzzer"_s, u"NTF_BUZZ_PIN"_s);
        if (pi(u"CHUTE_ENABLED"_s) > 0) {
            Node n;
            n.id = u"chute"_s;
            n.kind = u"PARACHUTE"_s;
            n.title = u"PARACHUTE"_s;
            const int type = pi(u"CHUTE_TYPE"_s);
            n.name = label(u"CHUTE_TYPE"_s, type);
            fact(n.facts, u"Released by"_s, u"CHUTE_TYPE"_s, true);
            fact(n.facts, u"Minimum height m"_s, u"CHUTE_ALT_MIN"_s);
            n.why = u"It does not answer: nothing tells whether it is there"_s;
            shelf(type == 10 ? Pwm : Gpio) << n;
        }
    }

    // ── What has no TYPE of its own ──

    void others()
    {
        // LEDs: the drivers for I2C look for their chip on every bus
        const quint32 leds = quint32(pi(u"NTF_LED_TYPES"_s));
        QStringList found;
        const std::pair<int, const char *> i2cLeds[] = {{2, "ToshibaLED"}, {3, "PCA9685"}, {4, "OreoLED"}, {6, "NCP5623"}, {13, "LP5562"}, {15, "IS31FL3195"}};
        for (const auto &[bit, name] : i2cLeds)
            if (leds & (1u << bit)) found << QLatin1String(name);
        if (!found.isEmpty()) {
            Node n;
            n.id = u"led"_s;
            n.kind = u"LED"_s;
            n.title = u"STATUS LED"_s;
            n.name = found.size() > 1 ? u"%1 types looked for"_s.arg(found.size()) : found.first();
            n.facts << Fact{u"Types looked for"_s, found.join(u", "_s), u"NTF_LED_TYPES"_s};
            n.why = u"The vehicle does not tell which LED it found"_s;
            shelf(I2c, -1) << n;
        }
        if ((leds & (1u << 5)) && can(kDroneCan)) {
            Node n;
            n.id = u"ledcan"_s;
            n.kind = u"LED"_s;
            n.title = u"STATUS LED"_s;
            n.name = u"DroneCAN"_s;
            fact(n.facts, u"LED types"_s, u"NTF_LED_TYPES"_s);
            onCan(n, kDroneCan, 0, 0, {State::Unknown, u"It does not answer: nothing tells whether it is there"_s, {}});
        }
        // Remote ID
        if (pi(u"DID_ENABLE"_s) > 0) {
            Node n;
            n.id = u"did"_s;
            n.kind = u"REMOTE ID"_s;
            n.title = u"REMOTE ID"_s;
            fact(n.facts, u"Serial port"_s, u"DID_MAVPORT"_s, true);
            fact(n.facts, u"CAN driver"_s, u"DID_CANDRIVER"_s);
            Verdict v;
            if (const auto *m = m_live.get(MAVLINK_MSG_ID_OPEN_DRONE_ID_ARM_STATUS))
                v = mavlink_msg_open_drone_id_arm_status_get_status(m) == 0 ? Verdict{State::Ok, u"The transmitter is ready"_s, {}}
                                                                            : Verdict{State::Dead, u"The transmitter does not allow arming"_s, {}};
            const int serial = pi(u"DID_MAVPORT"_s, -1);
            const auto at = std::find_if(m_ports.begin(), m_ports.end(), [&](const Port &x) { return serial >= 0 && x.serial == serial; });
            if (pi(u"DID_CANDRIVER"_s) > 0) onCan(n, kDroneCan, pi(u"DID_CANDRIVER"_s), 0, v);
            else if (at != m_ports.end()) {
                settle(n, v.state == State::Unknown ? traffic(*at, true) : v);
                at->devices << n;
            } else {
                lost(n, u"Set in the parameters, but no port is given to it"_s);
            }
        }
        // DDS over the network
        if (pi(u"DDS_ENABLE"_s) > 0 && !port(45, 0)) {
            Node n;
            n.id = u"dds"_s;
            n.kind = u"ROS 2 (DDS)"_s;
            n.title = u"ROS 2 (DDS)"_s;
            n.name = u"UDP"_s;
            n.detail = u"%1:%2"_s.arg(ip(u"DDS_IP"_s)).arg(pi(u"DDS_UDP_PORT"_s));
            n.facts << Fact{u"Agent"_s, n.detail, u"DDS_IP0"_s};
            fact(n.facts, u"Domain"_s, u"DDS_DOMAIN_ID"_s, true);
            n.why = u"The vehicle sends nothing about it"_s;
            shelf(Net) << n;
        }
    }

    void components()
    {
        for (const Live::Component &c : m_live.components) {
            if (c.id == m_live.autopilot) continue;
            Node n;
            n.id = u"comp%1"_s.arg(c.id);
            n.kind = u"MAVLINK COMPONENT"_s;
            n.title = componentName(c.id, c.type);
            n.name = u"component %1"_s.arg(c.id);
            n.facts << Fact{u"Component id"_s, QString::number(c.id), {}} << Fact{u"MAV_TYPE"_s, QString::number(c.type), {}};
            const bool alive = m_live.now - c.time < Live::kStaleMs;
            settle(n, alive ? Verdict{State::Ok, u"Its MAVLink heartbeat comes"_s, {}} : Verdict{State::Dead, u"Its MAVLink heartbeat stopped"_s, {}});
            shelf(Mavlink) << n;
        }
    }

    // ── The buses, from what was put on them ──

    static State sum(const QList<Node> &devices)
    {
        bool dead = false;
        for (const Node &d : devices) {
            if (d.state == State::Ok) return State::Ok;
            dead = dead || d.state == State::Dead;
        }
        return dead ? State::Dead : State::Unknown;
    }
    void add(BusType type, int number, Node node, const QList<Node> &devices)
    {
        m_map.buses << Bus{type, number, std::move(node), devices};
    }

    void finishPorts()
    {
        int channel = 0;   // MAVLink channels count the MAVLink ports in order
        for (Port &x : m_ports) {
            const PortUse *use = portUse(x.protocol);
            const bool mav = x.protocol == kMav1 || x.protocol == kMav2 || x.protocol == kMavHl;
            const Verdict t = traffic(x, !use || use->answers);
            const QString protocol = label(x.protocolParam, x.protocol);
            if (mav) {
                Node n;
                n.id = x.id + "link"_L1;
                n.kind = u"TELEMETRY"_s;
                n.title = u"MAVLINK %1"_s.arg(channel);
                n.name = u"Telemetry"_s;
                n.detail = protocol;
                const QString sr = p(u"MAV%1_POSITION"_s.arg(channel + 1)) ? u"MAV%1_"_s.arg(channel + 1) : u"SR%1_"_s.arg(channel);
                const std::pair<const char *, const char *> streams[] = {{"RAW_SENS", "Raw sensors Hz"}, {"EXT_STAT", "Status Hz"}, {"RC_CHAN", "RC and servos Hz"},
                                                                       {"POSITION", "Position Hz"}, {"EXTRA1", "Attitude Hz"}, {"EXTRA2", "HUD Hz"},
                                                                       {"EXTRA3", "Other sensors Hz"}, {"ADSB", "Traffic Hz"}};
                n.groups << sr;
                for (const auto &[suffix, name] : streams) fact(n.facts, QLatin1String(name), sr + QLatin1String(suffix));
                settle(n, t);
                x.devices.prepend(n);
                ++channel;
            } else if (x.devices.isEmpty()) {
                Node n;
                n.id = x.id + "dev"_L1;
                n.kind = use ? QString::fromLatin1(use->kind) : u"SERIAL DEVICE"_s;
                n.title = n.kind;
                n.name = protocol.isEmpty() ? u"protocol %1"_s.arg(x.protocol) : protocol;
                settle(n, t);
                // The port of a sensor nobody is set to read
                static const QHash<int, const char *> owner = {{kGps, "gps"}, {kRangefinder, "rngfnd"}, {kLidar360, "prx"}, {kBeacon, "bcn"}, {kEfi, "efi"}, {kGenerator, "gen"},
                                                               {kAdsb, "adsb"}, {kAis, "ais"}, {kAhrs, "eahrs"}, {kWinch, "winch"}, {kFlow, "flow"}, {kGimbal, "mnt"}, {kAlexmos, "mnt"}};
                if (owner.contains(x.protocol)) {
                    // Where to say which one it is
                    for (const Family &f : families())
                        if (QLatin1String(f.id) == QLatin1String(owner[x.protocol]))
                            for (const QString &t : f.types) fact(n.facts, u"Driver"_s, having(t), true);
                    n.state = State::Dead;
                    n.why = u"The port is set for it, but no driver of the autopilot reads it"_s;
                }
                if (x.protocol == kVolz) fact(n.facts, u"Outputs"_s, u"SERVO_VOLZ_MASK"_s);
                if (x.protocol == kFetTec) fact(n.facts, u"Outputs"_s, u"SERVO_FTW_MASK"_s);
                x.devices << n;
            }
            Node b;
            b.id = x.id;
            b.kind = x.type == Net ? u"NETWORK PORT"_s : x.type == Can ? u"SERIAL OVER CAN"_s : x.type == Script ? u"SCRIPT PORT"_s : u"SERIAL PORT"_s;
            b.title = x.title;
            b.name = protocol.isEmpty() ? u"protocol %1"_s.arg(x.protocol) : protocol;
            const QString hardware = x.serial >= 0 && m_live.uarts ? m_live.uarts->value(x.serial).hardware : QString();
            b.detail = QStringList{hardware, baudText(x.baud)}.filter(QRegularExpression(u"."_s)).join(u" · "_s);
            b.facts = x.facts;
            b.groups = x.groups;
            settle(b, t);
            if (b.state == State::Unknown && sum(x.devices) == State::Ok) settle(b, {State::Ok, u"Its device answers"_s, {}});
            add(x.type, x.number, b, x.devices);
        }
        for (const Port &x : m_idle) {
            Node b;
            b.id = x.id;
            b.kind = u"SERIAL PORT"_s;
            b.title = x.title;
            b.name = u"not in use"_s;
            b.detail = m_live.uarts ? m_live.uarts->value(x.serial).hardware : QString();
            b.why = u"No protocol is set on this port"_s;
            b.facts = x.facts;
            b.groups = x.groups;
            b.idle = true;
            add(Uart, x.number, b, {});
        }
    }

    void finishCans()
    {
        for (CanPort &c : m_cans) {
            const QString drv = u"CAN_D%1_"_s.arg(c.driver), prt = u"CAN_P%1_"_s.arg(c.number);
            Node b;
            b.id = u"can%1"_s.arg(c.number);
            b.kind = u"CAN BUS"_s;
            b.title = u"CAN%1"_s.arg(c.number);
            b.groups << prt << drv;
            b.name = label(drv + "PROTOCOL"_L1, c.protocol);
            if (b.name.isEmpty()) b.name = u"protocol %1"_s.arg(c.protocol);
            if (c.protocol2 > 0) b.name += u" + "_s + label(drv + "PROTOCOL2"_L1, c.protocol2);
            const double bitrate = p(prt + "BITRATE"_L1).value_or(0);
            if (bitrate > 0) b.detail = bitrate >= 1e6 ? u"%1 Mbit/s"_s.arg(numText(bitrate / 1e6)) : u"%1 kbit/s"_s.arg(numText(bitrate / 1e3));
            fact(b.facts, u"Driver"_s, prt + "DRIVER"_L1);
            fact(b.facts, u"Protocol"_s, drv + "PROTOCOL"_L1, true);
            fact(b.facts, u"Second protocol"_s, drv + "PROTOCOL2"_L1);
            fact(b.facts, u"Bit rate"_s, prt + "BITRATE"_L1);
            const int own = pi(drv + "UC_NODE"_L1);
            if (c.protocol == kDroneCan) {
                fact(b.facts, u"Autopilot node"_s, drv + "UC_NODE"_L1);
                if (const int o = pi(drv + "UC_OPTION"_L1)) {
                    b.facts << Fact{u"Options"_s, bits(drv + "UC_OPTION"_L1, o), drv + "UC_OPTION"_L1};
                    if (o & 4) fact(b.facts, u"FD bit rate"_s, prt + "FDBITRATE"_L1);
                }
                fact(b.facts, u"Servo rate Hz"_s, drv + "UC_SRV_RT"_L1);
            }
            if (!c.first) b.facts << Fact{u"Redundant line"_s, u"the devices of this driver are drawn on its first port"_s, {}};

            // The nodes nobody claimed
            const auto nodes = m_live.can.nodes(c.number - 1);
            int alive = 0;
            for (const DroneCanNodes::Node &x : nodes) {
                if (x.id == own) continue;
                const bool fresh = m_live.now - x.time < Live::kStaleMs * 3;
                alive += fresh;
                if (m_claimed.contains({c.driver, x.id})) continue;
                Node n;
                n.id = u"can%1n%2"_s.arg(c.number).arg(x.id);
                n.kind = u"DRONECAN NODE"_s;
                n.title = u"NODE %1"_s.arg(x.id);
                n.name = x.name.isEmpty() ? u"name not heard yet"_s : x.name;
                n.detail = x.software.isEmpty() ? QString() : u"fw %1"_s.arg(x.software);
                nodeFacts(n.facts, c, x.id);
                settle(n, fresh ? nodeState(x) : Verdict{State::Dead, u"The node left the bus"_s, {}});
                c.devices << n;
            }

            Verdict v{State::Unknown, u"The vehicle does not tell the traffic of this bus"_s, {}};
            const auto r = m_live.cans.constFind(c.number);
            if (r != m_live.cans.constEnd()) {
                const QString reading = u"↓ %1/s · ↑ %2/s"_s.arg(std::llround(r->rx)).arg(std::llround(r->tx));
                v = r->rx > 0 ? Verdict{State::Ok, u"Frames come in"_s, reading} : Verdict{State::Dead, u"No frame comes in"_s, reading};
                if (r->errors) b.facts << Fact{u"Receive errors"_s, QString::number(r->errors), {}};
            } else if (alive) {
                v = {State::Ok, u"Its nodes are heard"_s, {}};
            } else if (sum(c.devices) == State::Ok) {
                v = {State::Ok, u"Its device answers"_s, {}};
            } else if (c.protocol == kDroneCan && listened(c)) {
                v = {State::Dead, u"No node is heard on the bus"_s, {}};
            }
            if (c.protocol == 0) v = {State::Unknown, u"The driver has no protocol"_s, {}};
            settle(b, v);
            if (alive) b.facts << Fact{u"Nodes heard"_s, QString::number(alive), {}};
            add(Can, c.number, b, c.devices);
        }
        for (int n = 1; n <= 3; ++n) {
            const QString driver = u"CAN_P%1_DRIVER"_s.arg(n);
            if (!p(driver) || pi(driver) > 0) continue;
            Node b;
            b.id = u"can%1"_s.arg(n);
            b.kind = u"CAN BUS"_s;
            b.title = u"CAN%1"_s.arg(n);
            b.name = u"not in use"_s;
            b.why = u"No driver is set on this port"_s;
            fact(b.facts, u"Driver"_s, driver, true);
            b.groups << u"CAN_P%1_"_s.arg(n);
            b.idle = true;
            add(Can, n, b, {});
        }
    }

    void finishRest()
    {
        const auto plain = [&](const QString &id, const QString &kind, const QString &title, const QList<Node> &devices) {
            Node b;
            b.id = id;
            b.kind = kind;
            b.title = title;
            b.state = sum(devices);
            b.why = b.state == State::Ok ? u"Its devices answer"_s : b.state == State::Dead ? u"None of its devices answers"_s : u"Nothing tells about its devices"_s;
            return b;
        };
        for (auto it = m_shelves.cbegin(); it != m_shelves.cend(); ++it) {
            const auto type = BusType(it.key().first);
            const int number = it.key().second;
            const QList<Node> &devices = it.value();
            if (devices.isEmpty()) continue;
            Node b;
            switch (type) {
            case I2c:
                b = plain(number < 0 ? u"i2cany"_s : u"i2c%1"_s.arg(number), u"I2C BUS"_s, number < 0 ? u"I2C"_s : u"I2C%1"_s.arg(number), devices);
                b.name = number < 0 ? u"any bus"_s : u"%1 on it"_s.arg(devices.size());
                break;
            case Spi: b = plain(u"spi%1"_s.arg(number), u"SPI BUS"_s, u"SPI%1"_s.arg(number), devices); break;
            case Net:
                b = plain(u"net"_s, u"NETWORK"_s, u"NET"_s, devices);
                b.facts = netFacts();
                break;
            case Pwm: {
                b = plain(u"pwm"_s, u"SERVO OUTPUTS"_s, u"OUTPUTS"_s, devices);
                b.name = u"%1 in use"_s.arg(std::count_if(devices.begin(), devices.end(), [](const Node &d) { return d.id.startsWith("servo"_L1); }));
                b.groups << u"SERVO_"_s;
                fact(b.facts, u"Servo rate Hz"_s, u"SERVO_RATE"_s);
                if (const QString t = having(u"Q_M_PWM_TYPE|MOT_PWM_TYPE"_s); !t.isEmpty()) fact(b.facts, u"Motor signal"_s, t, true);
                fact(b.facts, u"DShot ESC type"_s, u"SERVO_DSHOT_ESC"_s);
                fact(b.facts, u"BLHeli outputs"_s, u"SERVO_BLH_MASK"_s);
                fact(b.facts, u"Bidirectional DShot"_s, u"SERVO_BLH_BDMASK"_s);
                fact(b.facts, u"IO processor"_s, u"BRD_IO_ENABLE"_s);
                if (!m_live.outputModes.isEmpty()) b.facts << Fact{u"Signals"_s, m_live.outputModes, {}};
                if (const auto *raw = m_live.get(MAVLINK_MSG_ID_SERVO_OUTPUT_RAW, 0); raw && b.state == State::Ok) b.why = u"Signals go out"_s;
                break;
            }
            case Analog: b = plain(u"analog"_s, u"ANALOG INPUTS"_s, u"ANALOG"_s, devices); break;
            case Gpio: b = plain(u"gpio"_s, u"DIGITAL PINS"_s, u"GPIO"_s, devices); break;
            case Mavlink: b = plain(u"mavlink"_s, u"MAVLINK DEVICES"_s, u"MAVLINK"_s, devices); break;
            case Script:
                b = plain(u"script"_s, u"LUA SCRIPTS"_s, u"SCRIPTS"_s, devices);
                fact(b.facts, u"Scripting"_s, u"SCR_ENABLE"_s, true);
                break;
            case Virtual: b = plain(u"virtual"_s, u"DERIVED DATA"_s, u"DERIVED"_s, devices); break;
            case None:
                b = plain(u"none"_s, u"NO BUS"_s, u"NO PORT"_s, devices);
                b.why = u"These drivers are set, and no port is given to them"_s;
                break;
            default: continue;
            }
            add(type, number, b, devices);
        }
        // The RC input is always there
        if (const QList<Node> channels = shelf(Rc); !channels.isEmpty() || m_rc.state != State::Unknown) {
            Node b;
            b.id = u"rc"_s;
            b.kind = u"RC INPUT"_s;
            b.title = u"RC IN"_s;
            b.groups << u"RC_"_s;
            b.name = m_rcPort.isEmpty() ? u"receiver input"_s : m_rcPort;
            b.facts = m_rcFacts;
            settle(b, m_rc);
            add(Rc, -1, b, channels);
        }
        std::stable_sort(m_map.buses.begin(), m_map.buses.end(), [](const Bus &a, const Bus &b) {
            return a.type != b.type ? a.type < b.type : unsigned(a.number) < unsigned(b.number);
        });
    }

    // ── The autopilot ──

    void flightController()
    {
        Node &n = m_map.fc;
        n.id = u"fc"_s;
        n.kind = u"FLIGHT CONTROLLER"_s;
        n.title = u"FLIGHT CONTROLLER"_s;
        n.name = m_in.firmware;
        const auto line = [&](const QString &name, const QString &value, const QString &param = {}) {
            if (!value.isEmpty()) n.facts << Fact{name, value, param};
        };
        line(u"Firmware"_s, m_in.firmware);
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_AUTOPILOT_VERSION)) {
            mavlink_autopilot_version_t v;
            mavlink_msg_autopilot_version_decode(m, &v);
            line(u"Source revision"_s, text(v.flight_custom_version, 8));
            line(u"System revision"_s, text(v.os_custom_version, 8));
            if (const int board = int(v.board_version >> 16)) {
                const QString name = boardName(board);
                n.detail = name.isEmpty() ? u"board %1"_s.arg(board) : name;
                line(u"Board"_s, name.isEmpty() ? u"id %1"_s.arg(board) : u"%1 (id %2)"_s.arg(name).arg(board));
            }
            if (v.vendor_id) line(u"USB id"_s, u"%1:%2"_s.arg(v.vendor_id, 4, 16, '0'_L1).arg(v.product_id, 4, 16, '0'_L1));
            QByteArray uid(reinterpret_cast<const char *>(v.uid2), 18);
            while (uid.endsWith('\0')) uid.chop(1);
            if (!uid.isEmpty()) line(u"Unique id"_s, QString::fromLatin1(uid.toHex()).toUpper());
            else if (v.uid) line(u"Unique id"_s, QString::number(v.uid, 16).toUpper());
        }
        // Every simulator, and no board, has the SIM_ parameters
        if (n.detail.isEmpty() && p(u"SIM_SPEEDUP"_s)) line(u"Board"_s, n.detail = u"SITL"_s);
        n.reading = u"ID %1"_s.arg(m_in.systemId);
        if (!m_in.vehicleType.isEmpty()) n.reading.prepend(m_in.vehicleType + u" · "_s);
        line(u"MAVLink id"_s, u"system %1 · component %2"_s.arg(m_in.systemId).arg(m_in.componentId));
        line(u"Vehicle"_s, m_in.vehicleType);
        for (const char *f : {"FRAME_CLASS", "Q_FRAME_CLASS", "FRAME_TYPE", "Q_FRAME_TYPE", "FRAME_CONFIG"})
            fact(n.facts, QLatin1String(f).contains("CLASS"_L1) ? u"Frame"_s : u"Frame type"_s, QLatin1String(f));
        fact(n.facts, u"Vehicle number"_s, u"BRD_SERIAL_NUM"_s);
        fact(n.facts, u"Loop rate Hz"_s, u"SCHED_LOOP_RATE"_s);
        fact(n.facts, u"Position estimate"_s, u"AHRS_EKF_TYPE"_s, true);
        if (const auto v = p(u"LOG_BACKEND_TYPE"_s)) line(u"Log to"_s, bits(u"LOG_BACKEND_TYPE"_s, *v), u"LOG_BACKEND_TYPE"_s);
        fact(n.facts, u"Safety switch"_s, having(u"BRD_SAFETY_DEFLT|BRD_SAFETYENABLE"_s), true);
        fact(n.facts, u"IMU heater °C"_s, u"BRD_HEAT_TARG"_s);
        fact(n.facts, u"Scripting"_s, u"SCR_ENABLE"_s, true);
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_SYS_STATUS)) line(u"CPU load"_s, u"%1 %"_s.arg(mavlink_msg_sys_status_get_load(m) / 10.0, 0, 'f', 0));
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_POWER_STATUS)) {
            if (const int v = mavlink_msg_power_status_get_Vcc(m)) line(u"Board supply"_s, u"%1 V"_s.arg(v / 1000.0, 0, 'f', 2));
            if (const int v = mavlink_msg_power_status_get_Vservo(m)) line(u"Servo rail"_s, u"%1 V"_s.arg(v / 1000.0, 0, 'f', 2));
        }
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_MCU_STATUS)) line(u"Processor"_s, u"%1 °C"_s.arg(mavlink_msg_mcu_status_get_MCU_temperature(m) / 100.0, 0, 'f', 0));
        if (const auto *m = m_live.get(MAVLINK_MSG_ID_MEMINFO)) {
            mavlink_meminfo_t x;
            mavlink_msg_meminfo_decode(m, &x);
            line(u"Free memory"_s, u"%1 kB"_s.arg((x.freemem32 ? x.freemem32 : x.freemem) / 1024));
        }
        if (!m_map.freePorts.isEmpty()) line(u"Free serial ports"_s, m_map.freePorts.join(u", "_s));
        QStringList off;
        for (int k = 1; k <= 3; ++k)
            if (p(u"CAN_P%1_DRIVER"_s.arg(k)) && pi(u"CAN_P%1_DRIVER"_s.arg(k)) == 0) off << u"CAN%1"_s.arg(k);
        if (!off.isEmpty()) line(u"CAN ports off"_s, off.join(u", "_s));
        n.state = m_in.alive ? State::Ok : State::Dead;
        n.why = m_in.alive ? u"Its heartbeat comes"_s : u"No heartbeat"_s;

        if (const auto *m = m_live.get(MAVLINK_MSG_ID_SYS_STATUS)) {
            const quint32 present = mavlink_msg_sys_status_get_onboard_control_sensors_present(m), enabled = mavlink_msg_sys_status_get_onboard_control_sensors_enabled(m),
                          healthy = mavlink_msg_sys_status_get_onboard_control_sensors_health(m);
            for (const SysBit &b : kSysBits) {
                if (!(present & b.bit)) continue;
                Node s;
                s.id = u"sys%1"_s.arg(b.bit);
                s.kind = u"SUBSYSTEM"_s;
                s.title = QLatin1String(b.name);
                if (!(enabled & b.bit)) settle(s, {State::Unknown, u"Off"_s, {}});
                else if (healthy & b.bit) settle(s, {State::Ok, u"Healthy"_s, {}});
                else settle(s, {State::Dead, u"Unhealthy"_s, {}});
                m_map.systems << s;
            }
        }
    }
    static QString text(const uint8_t *raw, int size)
    {
        QString out;
        for (int i = 0; i < size && raw[i] >= 0x20 && raw[i] < 0x7F; ++i) out += QLatin1Char(char(raw[i]));
        return out;
    }

    void count()
    {
        for (const Bus &b : m_map.buses)
            for (const Node &d : b.devices) ++(d.state == State::Ok ? m_map.ok : d.state == State::Dead ? m_map.dead : m_map.unknown);
    }

    const Input &m_in;
    const Live &m_live;
    Map m_map;
    QList<Port> m_ports, m_idle;
    QList<CanPort> m_cans;
    QMap<QPair<int, int>, QList<Node>> m_shelves;   // the buses with no settings of their own, by type and number
    QSet<QPair<int, int>> m_claimed;                // DroneCAN nodes a driver is known to use: driver, node
    Verdict m_rc;
    QList<Fact> m_rcFacts;
    QString m_rcPort;
};

} // namespace

QString busTypeId(BusType t)
{
    static const char *const ids[] = {"uart", "can", "i2c", "spi", "net", "pwm", "rc", "analog", "gpio", "mavlink", "script", "virtual", "none"};
    return QLatin1String(ids[int(t)]);
}

// ── Live ─────────────────────────────────────────────────────────────────────

const QList<uint32_t> &Live::messages()
{
    static const QList<uint32_t> list = [] {
        QList<uint32_t> l = {MAVLINK_MSG_ID_HEARTBEAT, MAVLINK_MSG_ID_STATUSTEXT, MAVLINK_MSG_ID_AUTOPILOT_VERSION, MAVLINK_MSG_ID_SYS_STATUS,
                             MAVLINK_MSG_ID_GPS_RAW_INT, MAVLINK_MSG_ID_GPS2_RAW, MAVLINK_MSG_ID_SCALED_IMU, MAVLINK_MSG_ID_SCALED_IMU2,
                             MAVLINK_MSG_ID_SCALED_IMU3, MAVLINK_MSG_ID_SCALED_PRESSURE, MAVLINK_MSG_ID_SCALED_PRESSURE2, MAVLINK_MSG_ID_SCALED_PRESSURE3,
                             MAVLINK_MSG_ID_DISTANCE_SENSOR, MAVLINK_MSG_ID_AIRSPEED, MAVLINK_MSG_ID_OPTICAL_FLOW, MAVLINK_MSG_ID_BATTERY_STATUS,
                             MAVLINK_MSG_ID_RPM, MAVLINK_MSG_ID_EFI_STATUS, MAVLINK_MSG_ID_GENERATOR_STATUS, MAVLINK_MSG_ID_WINCH_STATUS,
                             MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS, MAVLINK_MSG_ID_RC_CHANNELS, MAVLINK_MSG_ID_SERVO_OUTPUT_RAW,
                             MAVLINK_MSG_ID_RELAY_STATUS, MAVLINK_MSG_ID_POWER_STATUS, MAVLINK_MSG_ID_MCU_STATUS, MAVLINK_MSG_ID_MEMINFO,
                             MAVLINK_MSG_ID_ADSB_VEHICLE, MAVLINK_MSG_ID_OPEN_DRONE_ID_ARM_STATUS, MAVLINK_MSG_ID_CAN_FRAME, MAVLINK_MSG_ID_CANFD_FRAME};
        for (const uint32_t id : kEscMsgs) l << id;
        return l;
    }();
    return list;
}

void Live::ingest(const mavlink_message_t &m, double t)
{
    if (m.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
        Component c;
        c.id = m.compid;
        c.type = mavlink_msg_heartbeat_get_type(&m);
        c.autopilot = mavlink_msg_heartbeat_get_autopilot(&m);
        c.time = t;
        components[c.id] = c;
        return;
    }
    if (m.msgid == MAVLINK_MSG_ID_CAN_FRAME) {
        mavlink_can_frame_t f;
        mavlink_msg_can_frame_decode(&m, &f);
        can.frame(f.bus, f.id, QByteArray(reinterpret_cast<const char *>(f.data), std::min<int>(f.len, 8)), false, t);
        return;
    }
    if (m.msgid == MAVLINK_MSG_ID_CANFD_FRAME) {
        mavlink_canfd_frame_t f;
        mavlink_msg_canfd_frame_decode(&m, &f);
        can.frame(f.bus, f.id, QByteArray(reinterpret_cast<const char *>(f.data), std::min<int>(f.len, 64)), true, t);
        return;
    }
    if (m.compid != autopilot) return;   // what another component sends under the same names is not of the autopilot
    if (m.msgid == MAVLINK_MSG_ID_STATUSTEXT) {
        char raw[51] = {};
        mavlink_msg_statustext_get_text(&m, raw);
        const QString s = QString::fromLatin1(raw);
        if (s.startsWith("RCOut: "_L1)) outputModes = s.mid(7).trimmed();
        return;
    }
    int instance = 0;
    switch (m.msgid) {
    case MAVLINK_MSG_ID_DISTANCE_SENSOR: instance = mavlink_msg_distance_sensor_get_id(&m); break;
    case MAVLINK_MSG_ID_AIRSPEED: instance = mavlink_msg_airspeed_get_id(&m); break;
    case MAVLINK_MSG_ID_BATTERY_STATUS: instance = mavlink_msg_battery_status_get_id(&m); break;
    case MAVLINK_MSG_ID_SERVO_OUTPUT_RAW: instance = mavlink_msg_servo_output_raw_get_port(&m); break;
    default: break;
    }
    m_seen[(quint64(m.msgid) << 8) | quint64(instance)] = {m, t};
}

const mavlink_message_t *Live::get(uint32_t msgid, int instance) const
{
    const auto it = m_seen.constFind((quint64(msgid) << 8) | quint64(instance));
    if (it == m_seen.constEnd()) return nullptr;
    // Said once, and those that take turns when there are several
    if (msgid == MAVLINK_MSG_ID_AUTOPILOT_VERSION) return &it->msg;
    const bool turns = msgid == MAVLINK_MSG_ID_BATTERY_STATUS || msgid == MAVLINK_MSG_ID_AIRSPEED || msgid == MAVLINK_MSG_ID_ADSB_VEHICLE;
    return now - it->time < (turns ? 3 : 1) * kStaleMs ? &it->msg : nullptr;
}

bool Live::silent(uint32_t msgid, int instance) const { return askedAt >= 0 && now - askedAt > kStaleMs && !get(msgid, instance); }

// ── Files of the vehicle ─────────────────────────────────────────────────────

QMap<int, UartRate> parseUarts(const QByteArray &text, double seconds)
{
    // SERIAL1 UART7 TX*=    1234 RX*=    5678 TXBD=  1234 RXBD=  5678 RXDRP=       0 FE=0 OE=0 NE=0 FlowCtrl=0
    QMap<int, UartRate> out;
    static const QRegularExpression head(u"^SERIAL(\\d+)\\s+(.*)$"_s), pair(u"(\\w+)[ *]?=\\s*(\\d+)"_s);
    for (const QByteArray &raw : text.split('\n')) {
        const auto m = head.match(QString::fromLatin1(raw).trimmed());
        if (!m.hasMatch()) continue;
        const QString rest = m.captured(2);
        UartRate r;
        const QString first = rest.section(' '_L1, 0, 0);
        if (!first.startsWith("TX"_L1)) r.hardware = first;
        QHash<QString, quint64> v;
        for (auto it = pair.globalMatch(rest); it.hasNext();) {
            const auto x = it.next();
            v[x.captured(1)] = x.captured(2).toULongLong();
        }
        // TXBD and RXBD are bits per second on the wire, ten per byte
        r.tx = v.contains(u"TXBD"_s) ? double(v[u"TXBD"_s]) / 10 : seconds > 0 ? double(v[u"TX"_s]) / seconds : 0;
        r.rx = v.contains(u"RXBD"_s) ? double(v[u"RXBD"_s]) / 10 : seconds > 0 ? double(v[u"RX"_s]) / seconds : 0;
        // A few bytes over a long time round to nothing, and still are traffic
        if (r.tx <= 0 && v[u"TX"_s]) r.tx = 0.1;
        if (r.rx <= 0 && v[u"RX"_s]) r.rx = 0.1;
        r.dropped = v[u"RXDRP"_s];
        out[m.captured(1).toInt()] = r;
    }
    return out;
}

QMap<QString, quint64> parseCanStats(const QByteArray &text)
{
    QMap<QString, quint64> out;
    static const QRegularExpression line(u"^(\\w+):\\s+(\\d+)\\s*$"_s);
    for (const QByteArray &raw : text.split('\n'))
        if (const auto m = line.match(QString::fromLatin1(raw)); m.hasMatch()) out[m.captured(1)] = m.captured(2).toULongLong();
    return out;
}

QString chipName(const QString &kind, int type) { return idTables().value(kind).toObject().value(QString::number(type)).toString(); }
QString boardName(int id) { return idTables().value(u"boards"_s).toObject().value(QString::number(id)).toString(); }

QMap<int, BusType> driverTypes(const QString &family)
{
    QMap<int, BusType> out;
    for (const Family &f : families())
        if (family == QLatin1String(f.id))
            for (const Driver &d : f.drivers) out[d.type] = d.bus;
    return out;
}
QStringList driverFamilies()
{
    QStringList out;
    for (const Family &f : families()) out << QLatin1String(f.id);
    return out;
}

Map build(const Input &in, const Live &live) { return Builder(in, live).run(); }

} // namespace corv::hw
