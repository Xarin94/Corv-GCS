// HwMap.h - what is connected to an ArduPilot autopilot and how, as a tree: the flight
// controller, its buses (serial ports, CAN, I2C, SPI, outputs, RC input, analog and digital
// pins, network, MAVLink, scripts) and the devices on each of them.
//
// The configuration comes from the parameters: which driver each GPS, rangefinder, compass...
// uses says which bus it sits on, and a serial driver takes the ports set to its protocol in
// their order, as the firmware does (AP_SerialManager::find_serial with a running instance).
// The device ids (COMPASS_DEV_ID, BARO1_DEVID...) carry bus, address and chip.
//
// Each box has a state with its reason, from the best evidence there is: the message of that
// very sensor, else the health bit of its kind in SYS_STATUS, else the bytes counted on its
// port (@SYS/uarts.txt). Ok: data goes through. Dead: it is set and nothing comes, or the
// vehicle calls it unhealthy. Unknown: nothing tells, such as a servo, which never answers.
//
// Pure logic: parameters and value names come through functions, messages through Live. GUI thread.
#pragma once

#include "link/Mavlink.h"
#include "vehicle/DroneCanNodes.h"

#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <functional>
#include <optional>
#include <utility>

namespace corv::hw {

enum class State { Unknown, Ok, Dead };

/// The buses, in the order they are drawn.
enum class BusType { Uart, Can, I2c, Spi, Net, Pwm, Rc, Analog, Gpio, Mavlink, Script, Virtual, None };
QString busTypeId(BusType t);   // "uart", "can"...

struct Fact {
    QString name, value;
    QString param;   // the parameter it comes from; empty: from a message
};

struct Node {
    QString id;       // "gps1", unique in the map
    QString kind;     // "GPS", "RANGEFINDER"...
    QString title;    // "GPS 1"
    QString name;     // the driver or the chip: "uBlox"
    QString detail;   // address, node, baud rate: "0x29", "node 124"
    State state = State::Unknown;
    QString why;      // a fixed text, so that it can be translated
    QString reading;  // what it reads now: "3D fix · 14 sat"
    QList<Fact> facts;
    QStringList groups;   // the prefixes of its parameters: "RNGFND2_"
    bool idle = false;    // a port nobody uses: there to be set, silent on purpose
};

struct Bus {
    BusType type = BusType::None;
    int number = -1;   // -1: which one is not known, or there is only one
    Node node;
    QList<Node> devices;
};

/// A sensor on the board of the autopilot, and what connects it.
struct Inner {
    BusType type;
    int number;
    Node node;
};
struct Map {
    Node fc;
    QList<Node> sensors;     // IMUs, barometers and compasses, those on the board and the others
    QList<Inner> inner;      // of them, those on the board
    QList<Node> systems;     // the health bits of SYS_STATUS
    QList<Bus> buses;
    QStringList freePorts;   // serial ports with no protocol
    int ok = 0, dead = 0, unknown = 0;   // devices
};

/// Byte counts of one serial port, between two reads of @SYS/uarts.txt.
struct UartRate {
    QString hardware;                // "UART4", "OTG1"
    double tx = 0, rx = 0;           // bytes/s
    quint64 dropped = 0;             // received and lost
};
struct CanRate {
    double tx = 0, rx = 0;           // frames/s
    quint64 errors = 0;
};

/// A device id (AP_HAL::Device::DeviceStructure).
struct DevId {
    int bus = 0;       // AP_HAL::Device::BusType: 1 I2C, 2 SPI, 3 DroneCAN, 4 SITL, 5 MSP, 6 serial, 7 WSPI
    int number = 0, address = 0, type = 0;
    static DevId of(quint32 id) { return {int(id & 7), int((id >> 3) & 31), int((id >> 8) & 255), int((id >> 16) & 255)}; }
};

/// What the vehicle says now.
class Live
{
public:
    static constexpr double kStaleMs = 7000;

    struct Component {
        int id = 0, type = 0, autopilot = 0;
        double time = 0;
    };

    /// The messages read here (HEARTBEAT and STATUSTEXT too).
    static const QList<uint32_t> &messages();
    void ingest(const mavlink_message_t &m, double now);
    void clear() { *this = {}; }

    /// The last message of a kind (and instance), if it is not old.
    const mavlink_message_t *get(uint32_t msgid, int instance = 0) const;
    /// When it was asked for and enough time has gone by, not hearing it means something.
    bool silent(uint32_t msgid, int instance = 0) const;

    double now = 0;                  // set before build()
    double askedAt = -1;             // when the messages were asked for; -1: not yet
    int autopilot = 1;               // its component id
    std::optional<QMap<int, UartRate>> uarts;   // by SERIALn; none: not read
    QMap<int, CanRate> cans;         // by CAN port, 1-based
    DroneCanNodes can;               // buses 0-based
    QMap<int, double> canHeard;      // bus → since when it is listened to
    QMap<int, Component> components;
    QString outputModes;             // "PWM:1-4 DS600:5-8", from the banner of the vehicle

private:
    struct Seen {
        mavlink_message_t msg;
        double time = 0;
    };
    QHash<quint64, Seen> m_seen;
};

struct Input {
    std::function<std::optional<double>(const QString &name)> param;
    /// The documented name of a value, empty when there is none.
    std::function<QString(const QString &name, double value)> label;
    /// The names of the bits set in a value.
    std::function<QString(const QString &name, double value)> bits;
    QString firmware;       // "ArduCopter 4.7.0"
    QString vehicleType;    // "Quadrotor"
    int systemId = 1, componentId = 1;
    bool armed = false, alive = false;
};

Map build(const Input &in, const Live &live);

/// @SYS/uarts.txt: bytes since the last read of it, by SERIALn. `seconds`: since that read (used where the file has no rates).
QMap<int, UartRate> parseUarts(const QByteArray &text, double seconds);
/// @SYS/canN_stats.txt: name → count.
QMap<QString, quint64> parseCanStats(const QByteArray &text);

/// The chip of a device id: `kind` is "compass", "imu", "baro", "airspeed". Empty: not known.
QString chipName(const QString &kind, int type);
/// The board of AUTOPILOT_VERSION.board_version >> 16. Empty: not known.
QString boardName(int id);

/// Every driver type of a family known here, with the bus it uses (the test compares them with the documentation).
QMap<int, BusType> driverTypes(const QString &family);
QStringList driverFamilies();

} // namespace corv::hw
