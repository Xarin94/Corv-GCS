#include "vehicle/DroneCanNodes.h"

#include <QtEndian>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr int kStatusLen = 7;
constexpr int kMaxInfo = 377 + 2;   // the longest GetNodeInfo answer and its CRC

std::uint16_t crcAdd(std::uint16_t crc, std::uint8_t byte)
{
    crc ^= std::uint16_t(byte << 8);
    for (int i = 0; i < 8; ++i) crc = std::uint16_t(crc & 0x8000 ? (crc << 1) ^ 0x1021 : crc << 1);
    return crc;
}
} // namespace

std::uint16_t DroneCanNodes::transferCrc(std::uint64_t signature, const QByteArray &payload)
{
    std::uint16_t crc = 0xFFFF;
    for (int i = 0; i < 8; ++i) crc = crcAdd(crc, std::uint8_t(signature >> (8 * i)));
    for (const char c : payload) crc = crcAdd(crc, std::uint8_t(c));
    return crc;
}

QString DroneCanNodes::healthName(int health)
{
    static const char *const names[] = {"OK", "WARNING", "ERROR", "CRITICAL"};
    return QLatin1String(names[health & 3]);
}

QString DroneCanNodes::modeName(int mode)
{
    switch (mode) {
    case 0: return u"operational"_s;
    case 1: return u"initialization"_s;
    case 2: return u"maintenance"_s;
    case 3: return u"software update"_s;
    case 7: return u"offline"_s;
    default: return u"mode %1"_s.arg(mode);
    }
}

void DroneCanNodes::frame(int bus, std::uint32_t id, const QByteArray &data, bool fd, double now)
{
    const int source = int(id & 0x7F);
    if (data.isEmpty() || source == 0) return;   // anonymous: a node still asking for its id
    const auto tail = std::uint8_t(data.back());
    const bool start = tail & 0x80, end = tail & 0x40, toggle = tail & 0x20;
    const int tid = tail & 0x1F;
    const QByteArray payload = data.first(data.size() - 1);

    if (!(id & 0x80)) {
        if (int((id >> 8) & 0xFFFF) != kNodeStatus || !start || !end || payload.size() < kStatusLen) return;
        Node &n = m_nodes[bus][source];
        n.id = source;
        status(n, payload, now);
        return;
    }
    // A service: only the answers, and of CAN FD none (its last array is laid out another way)
    if (int((id >> 16) & 0xFF) != kGetNodeInfo || (id & 0x8000) || fd) return;
    Transfer &t = m_transfers[(bus << 8) | source];
    if (start) {
        t = {tid, false, {}};
    } else if (t.tid != tid || toggle != t.toggle || t.data.size() > kMaxInfo) {
        t = {};
        return;
    }
    t.data += payload;
    t.toggle = !t.toggle;
    if (!end) return;
    const QByteArray whole = t.data;
    t = {};
    if (start || whole.size() < 2) return;   // it never fits one frame
    const QByteArray body = whole.sliced(2);
    if (qFromLittleEndian<quint16>(whole.constData()) != transferCrc(kGetNodeInfoSignature, body)) return;
    Node &n = m_nodes[bus][source];
    n.id = source;
    status(n, body, now);
    info(n, body);
}

void DroneCanNodes::status(Node &n, const QByteArray &p, double now)
{
    if (p.size() < kStatusLen) return;
    n.time = now;
    n.uptime = qFromLittleEndian<quint32>(p.constData());
    const auto b = std::uint8_t(p[4]);
    n.health = b >> 6;
    n.mode = (b >> 3) & 7;
}

void DroneCanNodes::info(Node &n, const QByteArray &p)
{
    // NodeStatus 7, SoftwareVersion 15 (major, minor, flags, vcs, crc), HardwareVersion 2 + 16 + certificate, name
    constexpr int kSoftware = 7, kHardware = 22, kUid = 24, kCoa = 40;
    if (p.size() <= kCoa) return;
    n.software = u"%1.%2"_s.arg(std::uint8_t(p[kSoftware])).arg(std::uint8_t(p[kSoftware + 1]));
    n.hardware = u"%1.%2"_s.arg(std::uint8_t(p[kHardware])).arg(std::uint8_t(p[kHardware + 1]));
    n.uid = QString::fromLatin1(p.sliced(kUid, 16).toHex());
    const int name = kCoa + 1 + std::uint8_t(p[kCoa]);
    if (p.size() > name) n.name = QString::fromLatin1(p.sliced(name).left(80));
}

} // namespace corv
