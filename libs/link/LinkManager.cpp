#include "link/LinkManager.h"

#include "core/Clock.h"
#include "core/DataRoot.h"
#include "core/DebugLog.h"
#include "link/LteLink.h"
#include "link/MavlinkParser.h"
#include "link/MessageBus.h"
#include "link/NetTransports.h"
#include "link/SerialTransport.h"
#include "link/dji/DjiSession.h"

#include <QThread>
#include <cmath>
#include <vector>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr qint64 kSysIdLeaseMs = 8000;
constexpr qint64 kConflictWarnCooldownMs = 5000;
} // namespace

LinkManager::LinkManager(MessageBus *bus, QObject *parent) : QObject(parent), m_bus(bus)
{
    qRegisterMetaType<corv::MavMessage>();
}

LinkManager::~LinkManager()
{
    closeAll(u"shutdown"_s, false);
    m_tlog.stop();
}

template <typename F>
void LinkManager::post(F &&f)
{
    if (QThread::currentThread() == thread()) f();
    else QMetaObject::invokeMethod(this, std::forward<F>(f), Qt::QueuedConnection);
}

QString LinkManager::connectionType() const
{
    QMutexLocker lock(&m_infoLock);
    return m_typeCopy;
}

QVariantList LinkManager::activeLinks() const
{
    QMutexLocker lock(&m_infoLock);
    return m_linksCopy;
}

void LinkManager::connectSerial(const QString &port, int baud)
{
    post([=, this] {
        const int b = baud ? baud : 57600;
        LOG_I("mavlink") << u"connect serial %1 @ %2 requested"_s.arg(port).arg(b);
        openTransport(new SerialTransport(port, b, u"SERIAL"_s), QLatin1String(kMavlinkSerial),
                      u"serial:%1"_s.arg(port.trimmed().toUpper()));
    });
}

void LinkManager::connectUdp(const QString &host, int port)
{
    post([=, this] {
        const quint16 p = quint16(port ? port : 14550);
        LOG_I("mavlink") << u"connect UDP %1:%2 requested"_s.arg(host).arg(p);
        openTransport(new UdpTransport(host, p), QLatin1String(kMavlinkUdp), u"udp:%1"_s.arg(p));
    });
}

void LinkManager::connectTcp(const QString &host, int port)
{
    post([=, this] {
        const QString h = host.trimmed().isEmpty() ? u"127.0.0.1"_s : host.trimmed();
        const quint16 p = quint16(port ? port : 5760);
        LOG_I("mavlink") << u"connect TCP %1:%2 requested"_s.arg(h).arg(p);
        openTransport(new TcpTransport(h, p), QLatin1String(kMavlinkTcp), u"tcp:%1:%2"_s.arg(h.toLower()).arg(p));
    });
}

void LinkManager::connectMspSerial(const QString &port, int baud, const QString &profile)
{
    post([=, this] {
        const int b = baud ? baud : 115200;
        LOG_I("msp") << u"connect serial %1 @ %2 (%3) requested"_s.arg(port).arg(b).arg(profile);
        openTransport(new SerialTransport(port, b, u"MSP"_s), QLatin1String(kMspSerial),
                      u"serial:%1"_s.arg(port.trimmed().toUpper()), profile);
    });
}

void LinkManager::connectMspTcp(const QString &host, int port, const QString &profile)
{
    post([=, this] {
        const QString h = host.trimmed().isEmpty() ? u"127.0.0.1"_s : host.trimmed();
        const quint16 p = quint16(port ? port : 5760);
        LOG_I("msp") << u"connect TCP %1:%2 (%3) requested"_s.arg(h).arg(p).arg(profile);
        openTransport(new TcpTransport(h, p, u"MSP"_s), QLatin1String(kMspTcp), u"tcp:%1:%2"_s.arg(h.toLower()).arg(p), profile);
    });
}

void LinkManager::connectDji(const QString &type, const QString &address, int port)
{
    post([=, this] {
        const linktype::LinkType *t = linktype::find(type);
        if (!t || t->protocol != linktype::Protocol::Dji) return;
        const quint16 p = quint16(port ? port : t->port);
        const QString at = address.trimmed().isEmpty() ? QString::fromLatin1(t->host) : address.trimmed();
        LOG_I("dji") << u"connect %1 %2 %3 requested"_s.arg(type, at).arg(p);
        switch (t->medium) {
        case linktype::Medium::Serial:
            // A Bluetooth or virtual port: the rate means nothing there
            openTransport(new SerialTransport(at, 115200, u"DJI"_s), type, u"serial:%1"_s.arg(at.toUpper()));
            break;
        case linktype::Medium::Tcp:
            openTransport(new TcpTransport(at, p, u"DJI"_s), type, u"tcp:%1:%2"_s.arg(at.toLower()).arg(p));
            break;
        case linktype::Medium::Udp:
            openTransport(new UdpTransport(QString(), p, u"DJI"_s), type, u"udp:%1"_s.arg(p));
            break;
        case linktype::Medium::Relay: break;
        }
    });
}

MspSession *LinkManager::mspSession() const
{
    for (const auto &[id, s] : m_sessions)
        for (const auto &[sender, p] : s->protocols)
            if (auto *msp = dynamic_cast<MspSession *>(p.get())) return msp;
    return nullptr;
}

void LinkManager::mspMissionUpload(const QList<MspWaypoint> &wps, bool save)
{
    post([this, wps, save] {
        if (MspSession *msp = mspSession()) msp->missionUpload(wps, save);
        else emit mspMissionDone(u"upload"_s, false, u"MSP link not connected"_s, {});
    });
}

void LinkManager::mspMissionDownload()
{
    post([this] {
        if (MspSession *msp = mspSession()) msp->missionDownload();
        else emit mspMissionDone(u"download"_s, false, u"MSP link not connected"_s, {});
    });
}

void LinkManager::disconnectLink()
{
    post([this] {
        LOG_I("mavlink") << "disconnect all links requested";
        closeAll(u"disconnect"_s, true);
    });
}

void LinkManager::disconnectLinkId(int linkId)
{
    post([this, linkId] {
        LOG_I("mavlink") << "disconnect link" << linkId << "requested";
        closeSession(linkId, u"disconnect"_s, true);
    });
}

void LinkManager::connectLte(const QVariantMap &o)
{
    post([=, this] {
        const QString modId = o.value(u"moduleId"_s).toString().trimmed();
        LOG_I("mavlink") << u"connect LTE module %1 via %2:%3 requested"_s
                                .arg(modId, o.value(u"host"_s).toString())
                                .arg(o.value(u"port"_s).toInt());
        LteTransport::Options opt;
        opt.moduleId = modId;
        opt.keyHex = o.value(u"keyHex"_s).toString();
        opt.host = o.value(u"host"_s).toString();
        opt.port = o.value(u"port"_s).toInt();
        opt.certSha256 = o.value(u"certSha256"_s).toString();
        auto *t = new LteTransport(opt);
        connect(t, &LteTransport::status, this, &LinkManager::lteStatus);
        openTransport(t, QLatin1String(kMavlinkLte), u"lte:%1"_s.arg(modId));
    });
}

LinkManager::LinkSession *LinkManager::findSession(int linkId)
{
    const auto it = m_sessions.find(linkId);
    return it != m_sessions.end() ? it->second.get() : nullptr;
}

const LinkManager::LinkSession *LinkManager::findSession(int linkId) const
{
    const auto it = m_sessions.find(linkId);
    return it != m_sessions.end() ? it->second.get() : nullptr;
}

MavlinkParser *LinkManager::parserFor(LinkSession &s, const QString &peerKey)
{
    if (peerKey.isEmpty()) return s.parser.get();
    auto it = s.peerParsers.find(peerKey);
    if (it != s.peerParsers.end()) return it->second.get();
    const int linkId = s.id;
    auto parser = std::make_unique<MavlinkParser>([this, linkId, peerKey](const mavlink_message_t &msg, const QByteArray &raw) {
        LinkSession *sess = findSession(linkId);
        if (!sess) return;
        const qint64 now = wallMs();
        const QString tag = u"%1|%2"_s.arg(linkId).arg(peerKey);
        if (!registerAndCheckRoute(msg, linkId, peerKey, tag,
                                   u"%1 (%2)"_s.arg(sess->transport->describe(), peerKey), now))
            return;
        if (!m_replay) m_tlog.write(raw, now);
        emit rawFrame(raw);
        MavMessage m;
        m.msg = msg;
        m.arrivalMs = now;
        m.linkId = linkId;
        deliver(m);
    });
    MavlinkParser *rawPtr = parser.get();
    s.peerParsers.emplace(peerKey, std::move(parser));
    return rawPtr;
}

/// The first system id no vehicle has, for one that has none of its own.
int LinkManager::freeSystemId() const
{
    for (int id = dji::kFirstSystemId; id < dji::kLastSystemId; ++id) {
        const bool given = std::any_of(m_sessions.cbegin(), m_sessions.cend(), [id](const auto &kv) { return kv.second->givenSystemIds.contains(id); });
        if (!given && !m_routes.contains(id)) return id;
    }
    return dji::kLastSystemId;
}

std::unique_ptr<ProtocolSession> LinkManager::makeProtocol(LinkSession &s, const QString &sender)
{
    const int linkId = s.id;
    const auto message = [this, linkId, sender](const mavlink_message_t &msg) { deliverDecoded(linkId, sender, msg); };
    if (linktype::protocolOf(s.type) == linktype::Protocol::Dji) {
        const int sysId = freeSystemId();
        s.givenSystemIds << sysId;
        LOG_I("dji") << "link" << linkId << "vehicle" << (s.givenSystemIds.size()) << "is SYS ID" << sysId;
        return std::make_unique<DjiSession>(message, uint8_t(sysId));
    }
    auto msp = std::make_unique<MspSession>(
        [this, linkId](const QByteArray &b) {
            if (LinkSession *l = findSession(linkId); l && l->transport) l->transport->write(b);
        },
        message, s.mspProfile);
    connect(msp.get(), &MspSession::missionProgress, this, &LinkManager::mspMissionProgress);
    connect(msp.get(), &MspSession::missionDone, this, &LinkManager::mspMissionDone);
    return msp;
}

ProtocolSession *LinkManager::protocolFor(LinkSession &s, const QString &sender)
{
    auto it = s.protocols.find(sender);
    if (it == s.protocols.end()) it = s.protocols.emplace(sender, makeProtocol(s, sender)).first;
    return it->second.get();
}

/// A message made from another protocol: from here on as one a MAVLink vehicle sent.
void LinkManager::deliverDecoded(int linkId, const QString &sender, const mavlink_message_t &msg)
{
    LinkSession *s = findSession(linkId);
    if (!s || !s->transport) return;
    ++s->decodedPackets;
    const qint64 now = wallMs();
    if (!registerAndCheckRoute(msg, linkId, {}, u"%1|%2"_s.arg(linkId).arg(sender), s->transport->describe(), now)) return;
    if (linktype::recorded(s->type)) {
        const QByteArray raw = MavlinkParser::serialize(msg);
        if (!m_replay) m_tlog.write(raw, now);
        emit rawFrame(raw);
    }
    MavMessage m;
    m.msg = msg;
    m.arrivalMs = now;
    m.synthetic = true;
    m.linkId = linkId;
    deliver(m);
}

void LinkManager::openTransport(Transport *t, const QString &type, const QString &endpointKey, const QString &mspProfile)
{
    // Reconnecting the exact same endpoint replaces only that session; distinct endpoints coexist
    std::vector<int> sameEndpoint;
    for (const auto &[id, s] : m_sessions) {
        if (!endpointKey.isEmpty() && s->endpointKey == endpointKey) sameEndpoint.push_back(id);
    }
    for (int id : sameEndpoint) closeSession(id, u"reconnect endpoint"_s, true);

    t->setParent(this);
    QString error;
    if (!t->open(&error)) {
        LOG_E("mavlink") << type << "connect failed:" << error;
        delete t;
        emit connectFailed(type, error);
        return;
    }

    auto sess = std::make_unique<LinkSession>();
    const int linkId = m_nextLinkId++;
    sess->id = linkId;
    sess->endpointKey = endpointKey;
    sess->type = type;
    sess->mspProfile = mspProfile;
    sess->transport = t;
    sess->connectedAt = wallMs();
    sess->lastDiag = sess->connectedAt;

    const bool mavlink = sess->mavlink();
    if (mavlink) {
        sess->parser = std::make_unique<MavlinkParser>([this, linkId](const mavlink_message_t &msg, const QByteArray &raw) {
            LinkSession *s = findSession(linkId);
            if (!s) return;
            const qint64 now = wallMs();
            const QString tag = u"%1|"_s.arg(linkId);
            if (!registerAndCheckRoute(msg, linkId, {}, tag, s->transport->describe(), now)) return;
            if (!m_replay) m_tlog.write(raw, now);
            emit rawFrame(raw);
            MavMessage m;
            m.msg = msg;
            m.arrivalMs = now;
            m.linkId = linkId;
            deliver(m);
        });
        if (type == QLatin1String(kMavlinkTcp)) {
            // TCP: give SITL time to finish initialising before the first heartbeat
            sess->heartbeatReady = false;
            QTimer::singleShot(2000, this, [this, linkId] {
                if (LinkSession *s = findSession(linkId)) s->heartbeatReady = true;
            });
        }
    }

    const QString kind = t->kind();
    const QString desc = t->describe();
    m_sessions.emplace(linkId, std::move(sess));
    // MSP has to ask before anything comes; a DJI session starts with its sender's first bytes
    if (linktype::protocolOf(type) == linktype::Protocol::Msp) protocolFor(*m_sessions[linkId], {});

    connect(t, &Transport::received, this, [this, linkId](const QByteArray &b) { onBytes(linkId, b); });
    connect(t, &Transport::closed, this, [this, linkId](const QString &why) { closeSession(linkId, why, true); });

    if (!m_stats) {
        m_stats = new QTimer(this);
        m_stats->setInterval(1000);
        connect(m_stats, &QTimer::timeout, this, &LinkManager::statsTick);
    }
    if (!m_stats->isActive()) m_stats->start();

    m_trace.onConnect(desc);
    publishLinksSnapshot();
    updateConnectionState();
    emit linkOpened(linkId, type, kind, desc);
    emit connected(type);

    if (mavlink) {
        if (!m_heartbeat) {
            m_heartbeat = new QTimer(this);
            m_heartbeat->setInterval(1000);
            connect(m_heartbeat, &QTimer::timeout, this, &LinkManager::heartbeat);
        }
        if (!m_heartbeat->isActive()) m_heartbeat->start();
    }
    LOG_I("mavlink") << "connected [link" << linkId << "]:" << desc;
}

void LinkManager::closeSession(int linkId, const QString &why, bool notify)
{
    auto it = m_sessions.find(linkId);
    if (it == m_sessions.end()) return;
    std::unique_ptr<LinkSession> sess = std::move(it->second);
    m_sessions.erase(it);

    for (auto rit = m_routes.begin(); rit != m_routes.end();) {
        if (rit->linkId == linkId) rit = m_routes.erase(rit);
        else ++rit;
    }

    if (sess->transport) {
        Transport *t = sess->transport;
        sess->transport = nullptr;
        t->disconnect(this);
        t->close();
        t->deleteLater();
    }
    sess->protocols.clear();   // a transfer in flight hears that the link closed
    sess->parser.reset();
    sess->peerParsers.clear();
    m_trace.onDisconnect(why);

    const bool hasMavlink = std::any_of(m_sessions.cbegin(), m_sessions.cend(), [](const auto &kv) { return kv.second->mavlink(); });
    if (!hasMavlink && m_heartbeat) m_heartbeat->stop();
    if (m_sessions.empty() && m_stats) m_stats->stop();

    publishLinksSnapshot();
    emit linkClosed(linkId);
    if (notify) updateConnectionState();
}

void LinkManager::closeAll(const QString &why, bool notify)
{
    std::vector<int> ids;
    ids.reserve(m_sessions.size());
    for (const auto &[id, _] : m_sessions) ids.push_back(id);
    for (int id : ids) closeSession(id, why, false);
    m_routes.clear();
    m_conflictWarnedAt.clear();
    publishLinksSnapshot();
    if (notify) updateConnectionState();
}

void LinkManager::updateConnectionState()
{
    const bool anyNow = !m_sessions.empty();
    const bool recorded = std::any_of(m_sessions.cbegin(), m_sessions.cend(), [](const auto &kv) { return linktype::recorded(kv.second->type); });

    if (recorded && !m_tlog.isOpen() && !m_replay) {
        if (!m_tlog.start(DataRoot::logsDir()).isEmpty()) m_tlogAuto = true;
    } else if (!recorded && m_tlogAuto) {
        m_tlog.stop();
        m_tlogAuto = false;
    }

    if (anyNow != m_anyConnected) {
        m_anyConnected = anyNow;
        const QString state = anyNow ? u"CONNECTED"_s : u"DISCONNECTED"_s;
        LOG_I("mavlink") << "connection state ->" << state;
        emit connectionState(state);
    }
}

void LinkManager::publishLinksSnapshot()
{
    QVariantList list;
    QString primaryType;
    for (const auto &[id, s] : m_sessions) {
        if (primaryType.isEmpty()) primaryType = s->type;
        list << QVariantMap{{u"id"_s, id},
                            {u"type"_s, s->type},
                            {u"kind"_s, s->transport ? s->transport->kind() : QString()},
                            {u"label"_s, s->transport ? s->transport->describe() : s->type},
                            {u"kbps"_s, s->kbps}};
    }
    {
        QMutexLocker lock(&m_infoLock);
        m_typeCopy = primaryType;
        m_linksCopy = list;
    }
    emit linksChanged(list);
}

void LinkManager::onBytes(int linkId, const QByteArray &b)
{
    LinkSession *s = findSession(linkId);
    if (!s) return;
    s->bytesRx += b.size();
    m_trace.onBytes(b.size());
    const QString peer = s->transport ? s->transport->currentPeer() : QString();
    if (!s->mavlink()) {
        // By address: a sender that starts again comes from another port, and is the same vehicle
        protocolFor(*s, peer.section(':'_L1, 0, 0))->push(b);
    } else {
        if (MavlinkParser *p = parserFor(*s, peer)) p->push(b);
    }
}

bool LinkManager::registerAndCheckRoute(const mavlink_message_t &msg, int linkId, const QString &peerKey,
                                        const QString &endpointTag, const QString &describe, qint64 now)
{
    if (msg.sysid == 0 || msg.sysid == mav::kGcsSystemId) return true;
    if (msg.msgid == MAVLINK_MSG_ID_HEARTBEAT) {
        mavlink_heartbeat_t hb;
        mavlink_msg_heartbeat_decode(&msg, &hb);
        if (hb.type == MAV_TYPE_GCS) return false;   // ignore peer GCS heartbeats
    }

    auto it = m_routes.find(msg.sysid);
    if (it != m_routes.end() && it->endpointTag != endpointTag) {
        const bool ownerLinkAlive = it->linkId == 0 || findSession(it->linkId) != nullptr;
        if (ownerLinkAlive && now - it->lastSeenMs < kSysIdLeaseMs) {
            const QString warnKey = u"%1:%2"_s.arg(msg.sysid).arg(endpointTag);
            if (now - m_conflictWarnedAt.value(warnKey, -kConflictWarnCooldownMs) >= kConflictWarnCooldownMs) {
                m_conflictWarnedAt[warnKey] = now;
                const QString text = u"Duplicate SYS ID %1 on %2 (already active on %3) — each vehicle must have a unique SYS ID"_s
                                         .arg(msg.sysid)
                                         .arg(describe, it->linkDescribe);
                LOG_W("mavlink") << text;
                emit linkWarning(text);
            }
            return false;
        }
    }
    m_routes[msg.sysid] = SysRoute{linkId, peerKey, endpointTag, describe, now};
    return true;
}

void LinkManager::deliver(const MavMessage &m)
{
    if (!m_replay || m.replay) m_trace.onMessage(m);
    emit message(m);
    if (m_bus) m_bus->publish(m);
}

void LinkManager::injectReplay(const MavMessage &m)
{
    post([this, m] { deliver(m); });
}

void LinkManager::injectLive(const MavMessage &m, const QString &endpointTag, const QString &describe)
{
    post([this, m, endpointTag, describe] {
        const qint64 now = m.arrivalMs ? m.arrivalMs : wallMs();
        if (!registerAndCheckRoute(m.msg, m.linkId, {}, endpointTag, describe, now)) return;
        MavMessage copy = m;
        copy.arrivalMs = now;
        deliver(copy);
    });
}

void LinkManager::send(const mavlink_message_t &msg)
{
    const uint8_t target = mav::targetSystem(msg);
    if (target == 0) sendBroadcast(msg);
    else sendTo(target, msg);
}

void LinkManager::sendTo(uint8_t targetSys, const mavlink_message_t &msg)
{
    post([this, targetSys, msg] {
        if (targetSys == 0) sendNowBroadcast(msg);
        else sendNowTo(targetSys, msg);
    });
}

void LinkManager::sendBroadcast(const mavlink_message_t &msg)
{
    post([this, msg] { sendNowBroadcast(msg); });
}

void LinkManager::sendOnLink(int linkId, const mavlink_message_t &msg)
{
    post([this, linkId, msg] {
        if (linkId <= 0) sendNowBroadcast(msg);
        else sendNowOnLink(linkId, {}, msg);
    });
}

void LinkManager::sendNowTo(uint8_t targetSys, mavlink_message_t msg)
{
    const auto it = m_routes.constFind(targetSys);
    if (it != m_routes.cend() && it->linkId > 0 && findSession(it->linkId)) {
        sendNowOnLink(it->linkId, it->peerKey, msg);
        return;
    }
    // Before the vehicle's first packet (one-way link): try every open MAVLink session
    sendNowBroadcast(msg);
}

void LinkManager::sendNowBroadcast(mavlink_message_t msg)
{
    if (m_muted) {
        const int skipped = DebugLog::throttle(u"tx-muted"_s, 10000);
        if (skipped >= 0)
            LOG_W("mavlink") << "GCS output muted:" << mav::messageName(msg.msgid) << "not sent"
                             << (skipped ? u"(+%1 more)"_s.arg(skipped) : QString());
        return;
    }
    if (m_sessions.empty()) return;

    bool anyCanSend = false;
    bool anyMavlink = false;
    for (const auto &[id, s] : m_sessions) {
        if (!s->transport || !s->mavlink()) continue;
        anyMavlink = true;
        if (s->transport->canSend()) anyCanSend = true;
    }
    if (!anyMavlink) return;
    if (!anyCanSend) {
        const int skipped = DebugLog::throttle(u"udp-no-remote"_s, 10000);
        if (skipped >= 0)
            LOG_W("mavlink") << "no remote endpoint yet for UDP (nothing received):" << mav::messageName(msg.msgid) << "not sent";
        return;
    }
    if (!mav::finalizeForSend(msg, m_seq)) return;
    ++m_seq;
    m_trace.onSend(msg);
    const QByteArray bytes = MavlinkParser::serialize(msg);
    if (!m_replay) m_tlog.write(bytes, wallMs());
    for (const auto &[id, s] : m_sessions) {
        if (!s->transport || !s->mavlink() || !s->transport->canSend()) continue;
        if (msg.msgid == MAVLINK_MSG_ID_HEARTBEAT && !s->heartbeatReady) continue;
        s->transport->write(bytes);
    }
}

void LinkManager::sendNowOnLink(int linkId, const QString &peerKey, mavlink_message_t msg)
{
    if (m_muted) {
        const int skipped = DebugLog::throttle(u"tx-muted"_s, 10000);
        if (skipped >= 0)
            LOG_W("mavlink") << "GCS output muted:" << mav::messageName(msg.msgid) << "not sent"
                             << (skipped ? u"(+%1 more)"_s.arg(skipped) : QString());
        return;
    }
    LinkSession *s = findSession(linkId);
    if (!s || !s->transport) return;
    if (!s->mavlink()) return refuse(*s, msg);
    if (!s->transport->canSend()) {
        const int skipped = DebugLog::throttle(u"udp-no-remote"_s, 10000);
        if (skipped >= 0)
            LOG_W("mavlink") << "no remote endpoint yet for UDP (nothing received):" << mav::messageName(msg.msgid) << "not sent";
        return;
    }
    if (!mav::finalizeForSend(msg, m_seq)) return;
    ++m_seq;
    m_trace.onSend(msg);
    const QByteArray bytes = MavlinkParser::serialize(msg);
    if (!m_replay) m_tlog.write(bytes, wallMs());
    s->transport->writeTo(bytes, peerKey);
}

/// A command for a vehicle that can only be listened to: said, or it would look lost on the way.
void LinkManager::refuse(const LinkSession &s, const mavlink_message_t &msg)
{
    if (!linktype::receiveOnly(s.type)) return;
    switch (msg.msgid) {
    case MAVLINK_MSG_ID_COMMAND_LONG:
    case MAVLINK_MSG_ID_COMMAND_INT:
    case MAVLINK_MSG_ID_SET_MODE:
    case MAVLINK_MSG_ID_MISSION_COUNT:
    case MAVLINK_MSG_ID_MISSION_REQUEST_LIST:
    case MAVLINK_MSG_ID_MISSION_CLEAR_ALL:
        break;
    default: return;
    }
    if (DebugLog::throttle(u"receive-only-%1"_s.arg(s.id), 3000) < 0) return;
    LOG_W("link") << mav::messageName(msg.msgid) << "not sent: receive-only link" << s.type;
    emit linkWarning(u"%1 link is receive-only: command not sent"_s.arg(s.transport->kind()));
}

void LinkManager::sendRaw(const QByteArray &bytes)
{
    post([this, bytes] {
        if (m_muted) return;
        for (const auto &[id, s] : m_sessions) {
            if (s->transport && s->mavlink() && s->transport->canSend()) s->transport->write(bytes);
        }
    });
}

void LinkManager::heartbeat()
{
    if (m_sessions.empty()) return;
    mavlink_message_t m;
    mavlink_msg_heartbeat_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, MAV_TYPE_GCS, MAV_AUTOPILOT_INVALID, 0, 0, MAV_STATE_ACTIVE);
    sendNowBroadcast(m);
}

void LinkManager::statsTick()
{
    const qint64 now = wallMs();
    double totalKbps = 0;
    qint64 totalBytes = 0;
    QString firstKind;
    for (auto &[id, s] : m_sessions) {
        if (!s->transport) continue;
        const qint64 delta = s->bytesRx - s->bytesAtTick;
        s->bytesAtTick = s->bytesRx;
        s->kbps = std::round(delta * 8.0 / 1000.0 * 10.0) / 10.0;
        totalKbps += s->kbps;
        totalBytes += s->bytesRx;
        if (firstKind.isEmpty()) firstKind = s->transport->kind();
        emit linkStatsFor(id, s->type, s->transport->kind(), s->kbps, s->bytesRx);
        diagnose(*s, now);
    }
    if (!m_sessions.empty()) {
        emit linkStats(m_sessions.size() > 1 ? u"MULTI"_s : firstKind, totalKbps, totalBytes);
        publishLinksSnapshot();
    }
    m_trace.tick();
}

void LinkManager::diagnose(LinkSession &s, qint64 now)
{
    quint64 mavOk = s.parser ? s.parser->framesOk() : 0;
    quint64 mavBad = s.parser ? s.parser->framesBadCrc() : 0;
    for (const auto &[_, pp] : s.peerParsers) {
        mavOk += pp->framesOk();
        mavBad += pp->framesBadCrc();
    }
    const QString what = s.transport->describe();
    if (now - s.connectedAt >= 5000) {
        if (s.bytesRx == 0 && !s.warnedNoData) {
            s.warnedNoData = true;
            const QString text = u"No data from %1 in 5 s: check port, cable and that the vehicle is on"_s.arg(what);
            LOG_W("link") << text;
            emit linkWarning(text);
        } else if (s.bytesRx > 0 && !s.warnedNoFrames) {
            QString text;
            if (s.mavlink()) {
                if (mavOk == 0) text = u"%1: %2 bytes but no valid MAVLink frame (wrong baud rate or protocol?)"_s.arg(what).arg(s.bytesRx);
            } else {
                for (const auto &[sender, p] : s.protocols)
                    if (text.isEmpty()) text = p->trouble(what, s.bytesRx, s.decodedPackets);
            }
            if (!text.isEmpty()) {
                s.warnedNoFrames = true;
                LOG_W("link") << text;
                emit linkWarning(text);
            }
        }
    }
    if (now - s.lastDiag >= 10000) {
        s.lastDiag = now;
        if (s.mavlink()) {
            LOG_I("link") << u"[link %1] rx %2 bytes: MAVLink %3 ok / %4 bad CRC"_s.arg(s.id).arg(s.bytesRx).arg(mavOk).arg(mavBad);
            return;
        }
        for (const auto &[sender, p] : s.protocols)
            LOG_I("link") << u"[link %1] rx %2 bytes, %3 messages decoded: "_s.arg(s.id).arg(s.bytesRx).arg(s.decodedPackets) + p->diagnostics();
    }
}

void LinkManager::setGcsMuted(bool muted)
{
    m_muted = muted;
    DebugLog::setHeader(u"GCS output"_s, muted ? u"MUTED (nothing is sent to the vehicle)"_s : QString());
    LOG_I("mavlink") << "GCS output" << (muted ? "MUTED" : "UNMUTED");
}

void LinkManager::setReplayActive(bool active) { m_replay = active; }

} // namespace corv
