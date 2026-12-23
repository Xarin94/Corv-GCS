// DroneCanNodes.h - the nodes of a DroneCAN bus, from its frames as ArduPilot forwards
// them over MAVLink (CAN_FRAME, CANFD_FRAME, after MAV_CMD_CAN_FORWARD).
//
// Listening only. Every node broadcasts its NodeStatus once a second; its name and versions
// come in the GetNodeInfo answers the autopilot itself asks each node for, one every
// five seconds (AP_DroneCAN_DNA_Server::verify_nodes). Nothing is sent on the bus.
//
// Classic CAN frames of the DroneCAN transport: 29-bit id, last payload byte the tail
// (start, end, toggle, transfer id); a transfer of several frames starts with its CRC.
#pragma once

#include <QByteArray>
#include <QHash>
#include <QList>
#include <QMap>
#include <QString>
#include <cstdint>

namespace corv {

class DroneCanNodes
{
public:
    static constexpr int kNodeStatus = 341;    // uavcan.protocol.NodeStatus
    static constexpr int kGetNodeInfo = 1;     // uavcan.protocol.GetNodeInfo

    struct Node {
        int id = 0;
        double time = 0;        // of its last NodeStatus, on the caller's clock
        int health = 0;         // 0 ok, 1 warning, 2 error, 3 critical
        int mode = 0;           // 0 operational, 1 initialization, 2 maintenance, 3 software update, 7 offline
        std::uint32_t uptime = 0;
        QString name;           // "org.cubepilot.here4", empty until its GetNodeInfo is heard
        QString software, hardware;   // "1.14"
        QString uid;            // hex
    };

    void frame(int bus, std::uint32_t id, const QByteArray &data, bool fd, double now);
    void clear() { m_nodes.clear(); m_transfers.clear(); }

    /// By node id, of one bus (0-based, as CAN_FRAME counts them).
    QMap<int, Node> nodes(int bus) const { return m_nodes.value(bus); }

    static QString healthName(int health);
    static QString modeName(int mode);
    /// CRC-16/CCITT-FALSE over the data type signature and the payload.
    static std::uint16_t transferCrc(std::uint64_t signature, const QByteArray &payload);
    static constexpr std::uint64_t kGetNodeInfoSignature = 0xEE468A8121C46A9EULL;

private:
    struct Transfer {
        int tid = -1;
        bool toggle = false;
        QByteArray data;
    };
    void status(Node &n, const QByteArray &payload, double now);
    void info(Node &n, const QByteArray &payload);

    QHash<int, QMap<int, Node>> m_nodes;
    QHash<int, Transfer> m_transfers;   // GetNodeInfo answers under way, by bus and node
};

} // namespace corv
