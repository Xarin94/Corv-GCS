#include "vehicle/ConnectionManager.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "link/LinkManager.h"
#include "link/MessageBus.h"
#include "vehicle/CommandSender.h"
#include "vehicle/VehicleHub.h"

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr qint64 kStreamRequestTimeoutMs = 15000;
} // namespace

ConnectionManager::ConnectionManager(LinkManager *link, VehicleHub *hub, MessageBus *bus, CommandSender *cmd, QObject *parent)
    : QObject(parent), m_link(link), m_hub(hub), m_bus(bus), m_cmd(cmd)
{
    // Fallback for one-way links where no HEARTBEAT arrives within 15 s
    m_streamPoll.setInterval(200);
    connect(&m_streamPoll, &QTimer::timeout, this, [this] {
        const auto fleet = m_hub->fleetSnapshot();
        if (fleet && !fleet->empty()) {
            m_streamPoll.stop();
            return;
        }
        if (wallMs() - m_linkedSince < kStreamRequestTimeoutMs) return;
        m_streamPoll.stop();
        m_cmd->requestAllDataStreams();
        QTimer::singleShot(2000, this, [this] { m_cmd->requestHomePosition(); });
    });

    m_homePoll.setInterval(5000);
    connect(&m_homePoll, &QTimer::timeout, this, [this] {
        const auto fleet = m_hub->fleetSnapshot();
        if (!fleet || fleet->empty()) {
            stopHomePolling();
            return;
        }
        bool anyWaiting = false;
        for (const FleetVehicle &fv : *fleet) {
            if (fv.connectionType.startsWith("msp"_L1)) continue;
            if (!fv.heartbeatAlive || m_homeKnown.value(fv.systemId, false)) continue;
            m_cmd->requestHomePositionFor(fv.systemId, fv.componentId);
            anyWaiting = true;
        }
        if (!anyWaiting) stopHomePolling();
    });

    connect(m_hub, &VehicleHub::vehicleDiscovered, this, &ConnectionManager::bootstrapVehicle, Qt::QueuedConnection);

    connect(m_link, &LinkManager::connected, this, [this](const QString &type) {
        LOG_I("conn") << "connect" << type << "done";
        if (!type.startsWith("msp"_L1)) requestStreamsWhenLinked();
    });
    connect(m_link, &LinkManager::connectFailed, this, [this](const QString &type, const QString &error) {
        LOG_E("conn") << "connect" << type << "failed:" << error;
        m_type.clear();
        emit connectFailed(type, error);
    });
    connect(m_link, &LinkManager::connectionState, this, [this](const QString &st) {
        if (st != "DISCONNECTED"_L1) return;
        m_streamPoll.stop();
        stopHomePolling();
        m_prevArmed.clear();
        m_homeKnown.clear();
        m_type.clear();
    });

    m_bus->subscribe(MAVLINK_MSG_ID_HOME_POSITION, this, [this](const MavMessage &m) {
        m_homeKnown[m.sysid()] = true;
    });
    m_bus->subscribe(MAVLINK_MSG_ID_HEARTBEAT, this, [this](const MavMessage &m) {
        if (m.compid() != 1) return;
        mavlink_heartbeat_t hb;
        mavlink_msg_heartbeat_decode(&m.msg, &hb);
        onHeartbeat(m.sysid(), m.compid(), (hb.base_mode & MAV_MODE_FLAG_SAFETY_ARMED) != 0);
    });
}

void ConnectionManager::bootstrapVehicle(int sysId, int compId)
{
    const auto fleet = m_hub->fleetSnapshot();
    if (fleet) {
        for (const FleetVehicle &fv : *fleet) {
            if (fv.systemId == sysId && fv.connectionType.startsWith("msp"_L1)) return;
        }
    }
    LOG_I("conn") << "bootstrapping streams for vehicle SYS ID" << sysId;
    m_streamPoll.stop();
    m_homeKnown.remove(sysId);
    m_cmd->requestAllDataStreamsFor(sysId, compId);
    QTimer::singleShot(2000, this, [this, sysId, compId] {
        if (!m_homeKnown.value(sysId, false)) m_cmd->requestHomePositionFor(sysId, compId);
    });
    for (const int at : {1000, 6000}) {
        QTimer::singleShot(at, this, [this, sysId, compId] {
            m_cmd->requestAutopilotVersionFor(sysId, compId);
        });
    }
    startHomePolling();
}

void ConnectionManager::connectLink(const QString &type, const QVariantMap &o)
{
    QStringList shown;
    for (auto it = o.cbegin(); it != o.cend(); ++it)
        if (!it.key().contains("key"_L1, Qt::CaseInsensitive) && !it.key().contains("pass"_L1, Qt::CaseInsensitive))
            shown << it.key() + '='_L1 + it.value().toString();
    LOG_I("conn") << "connect" << type << shown.join(' '_L1);
    m_type = type;
    m_hub->awaitSceneOriginFix();
    if (type == QLatin1String(LinkManager::kMavlinkSerial))
        m_link->connectSerial(o.value(u"port"_s).toString(), o.value(u"baudRate"_s, 57600).toInt());
    else if (type == QLatin1String(LinkManager::kMavlinkUdp))
        m_link->connectUdp(o.value(u"host"_s, u"127.0.0.1"_s).toString(), o.value(u"port"_s, 14550).toInt());
    else if (type == QLatin1String(LinkManager::kMavlinkTcp))
        m_link->connectTcp(o.value(u"host"_s, u"127.0.0.1"_s).toString(), o.value(u"port"_s, 5760).toInt());
    else if (type == QLatin1String(LinkManager::kMavlinkLte))
        m_link->connectLte(o);
    else if (type == QLatin1String(LinkManager::kMspSerial))
        m_link->connectMspSerial(o.value(u"port"_s).toString(), o.value(u"baudRate"_s, 115200).toInt(),
                                 o.value(u"profile"_s, u"normal"_s).toString());
    else if (type == QLatin1String(LinkManager::kMspTcp))
        m_link->connectMspTcp(o.value(u"host"_s, u"127.0.0.1"_s).toString(), o.value(u"port"_s, 5760).toInt(),
                              o.value(u"profile"_s, u"normal"_s).toString());
    else {
        LOG_E("conn") << "unknown connection type" << type;
        emit connectFailed(type, u"Unknown connection type: %1"_s.arg(type));
    }
}

void ConnectionManager::disconnectLink()
{
    LOG_I("conn") << "disconnect all links";
    m_link->disconnectLink();
}

void ConnectionManager::disconnectLinkId(int linkId)
{
    LOG_I("conn") << "disconnect link" << linkId;
    m_link->disconnectLinkId(linkId);
}

void ConnectionManager::requestStreamsWhenLinked()
{
    m_linkedSince = wallMs();
    m_streamPoll.start();
}

void ConnectionManager::startHomePolling()
{
    if (!m_homePoll.isActive()) m_homePoll.start();
}

void ConnectionManager::stopHomePolling() { m_homePoll.stop(); }

void ConnectionManager::onHeartbeat(int sysId, int compId, bool armed)
{
    const bool prev = m_prevArmed.value(sysId, false);
    if (armed && !prev) {
        m_homeKnown[sysId] = false;
        if (m_hub->selectedSystemId() == sysId)
            m_hub->mutate([](VehicleState &st) { st.homeLat.reset(); st.homeLon.reset(); st.homeAlt.reset(); });
        QTimer::singleShot(1500, this, [this, sysId, compId] {
            m_cmd->requestHomePositionFor(sysId, compId);
            startHomePolling();
        });
    }
    m_prevArmed[sysId] = armed;
    if (!m_homeKnown.value(sysId, false) && !m_homePoll.isActive()) startHomePolling();
}

} // namespace corv
