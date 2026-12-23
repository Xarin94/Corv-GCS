#include "vehicle/FlightModes.h"

#include "link/LinkTypes.h"
#include "link/dji/DjiNames.h"

#include <QHash>
#include <map>

using namespace Qt::StringLiterals;

namespace corv::modes {

namespace {
using ModeMap = std::map<int, const char *>;

const ModeMap kCopter = {
    {0, "STABILIZE"}, {1, "ACRO"}, {2, "ALT_HOLD"}, {3, "AUTO"}, {4, "GUIDED"}, {5, "LOITER"}, {6, "RTL"},
    {7, "CIRCLE"}, {9, "LAND"}, {11, "DRIFT"}, {13, "SPORT"}, {14, "FLIP"}, {15, "AUTOTUNE"}, {16, "POSHOLD"},
    {17, "BRAKE"}, {18, "THROW"}, {19, "AVOID_ADSB"}, {20, "GUIDED_NOGPS"}, {21, "SMART_RTL"}, {22, "FLOWHOLD"},
    {23, "FOLLOW"}, {24, "ZIGZAG"}, {25, "SYSTEMID"}, {26, "AUTOROTATE"}, {27, "AUTO_RTL"}, {28, "TURTLE"}};
const ModeMap kPlane = {
    {0, "MANUAL"}, {1, "CIRCLE"}, {2, "STABILIZE"}, {3, "TRAINING"}, {4, "ACRO"}, {5, "FBWA"}, {6, "FBWB"},
    {7, "CRUISE"}, {8, "AUTOTUNE"}, {10, "AUTO"}, {11, "RTL"}, {12, "LOITER"}, {13, "TAKEOFF"}, {14, "AVOID_ADSB"},
    {15, "GUIDED"}, {17, "QSTABILIZE"}, {18, "QHOVER"}, {19, "QLOITER"}, {20, "QLAND"}, {21, "QRTL"},
    {22, "QAUTOTUNE"}, {23, "QACRO"}, {24, "THERMAL"}, {25, "LOITER_ALT_QLAND"}, {26, "AUTOLAND"}};
const ModeMap kRover = {{0, "MANUAL"}, {1, "ACRO"}, {3, "STEERING"}, {4, "HOLD"}, {5, "LOITER"}, {6, "FOLLOW"},
                        {7, "SIMPLE"}, {8, "DOCK"}, {9, "CIRCLE"}, {10, "AUTO"}, {11, "RTL"}, {12, "SMART_RTL"},
                        {15, "GUIDED"}};
const ModeMap kSub = {{0, "STABILIZE"}, {1, "ACRO"}, {2, "ALT_HOLD"}, {3, "AUTO"}, {4, "GUIDED"}, {7, "CIRCLE"},
                      {9, "SURFACE"}, {16, "POSHOLD"}, {19, "MANUAL"}, {20, "MOTOR_DETECT"}, {21, "SURFTRAK"}};
const ModeMap kInav = {{0, "MANUAL"}, {1, "ACRO"}, {2, "ANGLE"}, {3, "HORIZON"}, {4, "ALTHOLD"}, {5, "POSHOLD"},
                       {6, "COURSE HOLD"}, {7, "CRUISE"}, {8, "WAYPOINT"}, {9, "RTH"}, {10, "FAILSAFE"}};

// What DJI Fly's N / S / C switch and its automatic modes set (N is GPS here)
const ModeMap kDji = {
    {0, "MANUAL"}, {1, "ATTI"}, {2, "ATTI"}, {3, "ATTI"}, {4, "HOVER"}, {5, "GPS"}, {6, "GPS"}, {7, "COURSE LOCK"}, {8, "HOME LOCK"},
    {9, "ORBIT"}, {10, "TAKE-OFF"}, {11, "TAKE-OFF"}, {12, "LANDING"}, {13, "LANDING"}, {14, "WAYPOINT"}, {15, "GO HOME"},
    {16, "TAPFLY"}, {17, "JOYSTICK"}, {19, "CINE"}, {23, "ATTI"}, {24, "DRAW"}, {25, "FOLLOW ME"}, {26, "ACTIVETRACK"}, {27, "TAPFLY"},
    {28, "PANO"}, {30, "FPV"}, {31, "SPORT"}, {32, "BEGINNER"}, {33, "LANDING"}, {35, "TERRAIN"}, {36, "PALM"}, {37, "QUICKSHOT"},
    {38, "TRIPOD"}, {39, "SPOTLIGHT"}, {41, "MOTORS ON"}, {43, "GENTLE"}, {58, "MASTERSHOT"}};

const ModeMap &mapOf(Table t)
{
    switch (t) {
    case Table::Plane: return kPlane;
    case Table::Rover: return kRover;
    case Table::Sub: return kSub;
    case Table::Inav: return kInav;
    case Table::Dji: return kDji;
    case Table::Copter: break;
    }
    return kCopter;
}
} // namespace

bool isVtolType(int t) { return t >= 19 && t <= 25; }   // tailsitters, quadplanes, tilt rotors and wings
bool isPlaneType(int t) { return t == 1 || isVtolType(t); }
bool isRoverType(int t) { return t == 10 || t == 11; }
bool isSubType(int t) { return t == 12; }

Table tableFor(int vehicleType, const QString &connectionType)
{
    switch (linktype::protocolOf(connectionType)) {
    case linktype::Protocol::Msp: return Table::Inav;
    case linktype::Protocol::Dji: return Table::Dji;
    default: break;
    }
    if (isPlaneType(vehicleType)) return Table::Plane;
    if (isRoverType(vehicleType)) return Table::Rover;
    if (isSubType(vehicleType)) return Table::Sub;
    return Table::Copter;
}

QString name(std::uint32_t customMode, int vehicleType, const QString &connectionType)
{
    const bool isDji = dji::isDjiMode(customMode);   // from a replayed log too
    if (isDji) customMode &= 0xFFFF;
    const ModeMap &m = mapOf(isDji ? Table::Dji : tableFor(vehicleType, connectionType));
    const auto it = m.find(int(customMode));
    return it != m.end() ? QString::fromLatin1(it->second) : u"MODE_%1"_s.arg(customMode);
}

int number(const QString &n, int vehicleType, const QString &connectionType)
{
    if (linktype::receiveOnly(connectionType)) return -1;
    for (const auto &[num, nm] : mapOf(tableFor(vehicleType, connectionType)))
        if (n == QLatin1String(nm)) return num;
    return -1;
}

QList<QPair<int, QString>> available(int vehicleType, const QString &connectionType)
{
    QList<QPair<int, QString>> out;
    if (linktype::receiveOnly(connectionType)) return out;
    for (const auto &[num, nm] : mapOf(tableFor(vehicleType, connectionType))) out << qMakePair(num, QString::fromLatin1(nm));
    return out;
}

QString vehicleTypeName(int t)
{
    if (isPlaneType(t)) return u"Plane"_s;
    if (isRoverType(t)) return u"Rover"_s;
    if (isSubType(t)) return u"Sub"_s;
    return u"Copter"_s;
}

QString firmwareVersion(std::uint32_t v)
{
    // FIRMWARE_VERSION_TYPE starts at 0, 64, 128, 192; the rest up to the next one counts (beta2 = 129)
    const int type = v & 0xff;
    QString out = u"%1.%2.%3"_s.arg((v >> 24) & 0xff).arg((v >> 16) & 0xff).arg((v >> 8) & 0xff);
    if (type == 255) return out;
    const char *names[] = {"dev", "alpha", "beta", "rc"};
    out += '-'_L1 + QLatin1String(names[type / 64]);
    if (type / 64 > 0 && type % 64 > 0) out += QString::number(type % 64);
    return out;
}

QString gpsFixName(int f)
{
    static const char *names[] = {"No GPS", "No Fix", "2D Fix", "3D Fix", "DGPS", "RTK Float", "RTK Fixed"};
    return f >= 0 && f < 7 ? QString::fromLatin1(names[f]) : u"Fix %1"_s.arg(f);
}

QString modeClass(const QString &n)
{
    // MODE_CATEGORIES of CommandBarController.js; anything else has no colour class
    static const QHash<QString, QString> cat = {
        {u"STABILIZE"_s, u"manual"_s}, {u"ACRO"_s, u"manual"_s},
        {u"MANUAL"_s, u"manual"_s}, {u"TRAINING"_s, u"manual"_s},
        {u"ALT_HOLD"_s, u"assisted"_s}, {u"POSHOLD"_s, u"assisted"_s},
        {u"LOITER"_s, u"assisted"_s}, {u"FBWA"_s, u"assisted"_s},
        {u"FBWB"_s, u"assisted"_s}, {u"CIRCLE"_s, u"assisted"_s},
        {u"GUIDED"_s, u"assisted"_s}, {u"SPORT"_s, u"assisted"_s},
        {u"FLOWHOLD"_s, u"assisted"_s}, {u"FOLLOW"_s, u"assisted"_s},
        {u"ZIGZAG"_s, u"assisted"_s},
        {u"AUTO"_s, u"auto"_s}, {u"AUTOTUNE"_s, u"auto"_s},
        {u"BRAKE"_s, u"auto"_s},
        {u"RTL"_s, u"emergency"_s}, {u"LAND"_s, u"emergency"_s},
        {u"QRTL"_s, u"emergency"_s}, {u"QLAND"_s, u"emergency"_s},
        {u"SMART_RTL"_s, u"emergency"_s}, {u"AUTO_RTL"_s, u"emergency"_s},
        {u"SURFACE"_s, u"emergency"_s},
        // DJI
        {u"ATTI"_s, u"manual"_s}, {u"GPS"_s, u"assisted"_s}, {u"CINE"_s, u"assisted"_s}, {u"TRIPOD"_s, u"assisted"_s},
        {u"TAKE-OFF"_s, u"auto"_s}, {u"WAYPOINT"_s, u"auto"_s}, {u"ACTIVETRACK"_s, u"auto"_s}, {u"SPOTLIGHT"_s, u"auto"_s},
        {u"QUICKSHOT"_s, u"auto"_s}, {u"MASTERSHOT"_s, u"auto"_s}, {u"ORBIT"_s, u"auto"_s},
        {u"GO HOME"_s, u"emergency"_s}, {u"LANDING"_s, u"emergency"_s}};
    return cat.value(n);
}

} // namespace corv::modes
