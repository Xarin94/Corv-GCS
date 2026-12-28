// LinkManager.h - owner of the vehicle links (port of main-mavlink.js, extended for multi-vehicle).
//
// Lives on its own thread ("Thread link" in the implementation guide): only
// it touches sockets and serial ports. Multiple transports can be open at the
// same time (e.g. two serial radios, multiple SITL TCP ports, UDP + LTE), and a
// single UDP listener tracks multiple remote peers. Every vehicle must have a
// unique MAVLink SYS ID: frames carrying a SYS ID already active on another
// link or UDP peer are rejected with a HUD warning.
//
// Outgoing targeted messages are routed to the link/peer where that target_system
// was heard; broadcast messages (1 Hz GCS HEARTBEAT, GPS_RTCM_DATA) go out on
// every active MAVLink link and peer.
//
// A vehicle that speaks another protocol is behind a ProtocolSession (MSP: INAV and
// Betaflight; DJI), which makes MAVLink of it: from there on it is a vehicle like the
// others. One that can only be listened to (DJI) is never written to, and a command for it
// is refused with a warning. DJI aircraft have no system id: each gets the first one free
// from dji::kFirstSystemId, also when several controllers send to the same UDP port.
//
// Every public method is safe to call from any thread: the call is posted to
// the link thread.
#pragma once

#include "link/LinkTrace.h"
#include "link/LinkTypes.h"
#include "link/MavMessage.h"
#include "link/MspSession.h"
#include "link/TlogWriter.h"

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QPointer>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <atomic>
#include <map>
#include <memory>

namespace corv {

class MavlinkParser;
class MessageBus;
class Transport;

class LinkManager : public QObject
{
    Q_OBJECT
public:
    explicit LinkManager(MessageBus *bus, QObject *parent = nullptr);
    ~LinkManager() override;

    /// Connection types, as ConnectionManager.js named them (the table is in LinkTypes.cpp).
    static constexpr const char *kMavlinkSerial = "mavlink-serial";
    static constexpr const char *kMavlinkUdp = "mavlink-udp";
    static constexpr const char *kMavlinkTcp = "mavlink-tcp";
    static constexpr const char *kMavlinkLte = "mavlink-lte";
    static constexpr const char *kMspSerial = "msp-serial";
    static constexpr const char *kMspTcp = "msp-tcp";
    static constexpr const char *kDjiSerial = "dji-serial";
    static constexpr const char *kDjiTcp = "dji-tcp";
    static constexpr const char *kDjiUdp = "dji-udp";
    static bool speaksMavlink(const QString &type) { return linktype::speaksMavlink(type); }

    /// Open a link of the table (not the relay): the address and the port or baud rate, "" and 0 for what the table proposes.
    /// `profile` is the polling of MSP: "normal", or "slow" for a long-range radio.
    void open(const QString &type, const QString &address, int portOrBaud, const QString &profile = {});
    /// Cellular link through a relay: {moduleId, keyHex, host, port, certSha256}
    void connectLte(const QVariantMap &options);
    /// INAV waypoint missions over the MSP link (results in mspMissionDone)
    void mspMissionUpload(const QList<MspWaypoint> &wps, bool save);
    void mspMissionDownload();

    /// Disconnect every open link.
    void disconnectLink();
    /// Disconnect one specific open link by its session id.
    void disconnectLinkId(int linkId);

    /// Send a message packed by the caller: routes by embedded target_system, or broadcasts when 0 / absent.
    void send(const mavlink_message_t &msg);
    /// Send a message explicitly to the link/peer owning `targetSys` (0 = broadcast).
    void sendTo(uint8_t targetSys, const mavlink_message_t &msg);
    /// Broadcast a message (HEARTBEAT, GPS_RTCM_DATA) to every active MAVLink link and UDP peer.
    void sendBroadcast(const mavlink_message_t &msg);
    /// Raw bytes to all open MAVLink links (telemetry forward write-access); dropped while muted.
    void sendRaw(const QByteArray &bytes);
    /// Whole MAVLink frames of another program for one ArduPilot vehicle, passed on as they are (signature
    /// too) on its own link. Dropped: what is for another vehicle, and everything while `sysId` is not an
    /// ArduPilot on a MAVLink link, or the GCS is muted.
    void sendToArduPilot(int sysId, const QByteArray &frames);

    void setGcsMuted(bool muted);
    bool gcsMuted() const { return m_muted.load(); }
    /// While a log is replayed no tlog is started and the trace is quiet.
    void setReplayActive(bool active);

    /// Feed a frame from a log replay as if it had arrived (link thread or any).
    void injectReplay(const MavMessage &m);
    /// Feed a live frame from a synthetic endpoint (tests: multi-vehicle & duplicate SYS ID).
    void injectLive(const MavMessage &m, const QString &endpointTag, const QString &describe);

    QString connectionType() const;
    /// Snapshot of currently open links: [{id, type, kind, label, kbps}]. Safe from any thread.
    QVariantList activeLinks() const;

signals:
    void connectionState(const QString &state);           // "CONNECTED" / "DISCONNECTED"
    void connected(const QString &type);
    void linkOpened(int linkId, const QString &type, const QString &kind, const QString &describe);
    void linkClosed(int linkId);
    void linksChanged(const QVariantList &links);
    void connectFailed(const QString &type, const QString &error);
    void linkStatsFor(int linkId, const QString &type, const QString &kind, double kbps, qint64 bytesRx);
    /// Every accepted message, on the link thread (VehicleHub listens with a direct connection).
    void message(const corv::MavMessage &m);
    void rawFrame(const QByteArray &frame);                // received MAVLink bytes (telemetry forward)
    /// The same, of ArduPilot vehicles on a MAVLink link only, from their first heartbeat on.
    void arduPilotFrame(int sysId, const QByteArray &frame);
    /// Cellular link status (LteTransport::status), once a second and on state changes
    void lteStatus(const QVariantMap &status);
    /// Something wrong with what arrives (no bytes, bytes but no frame, duplicate SYS ID): for the HUD.
    void linkWarning(const QString &text);
    void mspMissionProgress(const QString &phase, int done, int total);
    void mspMissionDone(const QString &op, bool ok, const QString &error, const QVariantMap &result);

private:
    struct LinkSession {
        int id = 0;
        QString endpointKey;
        QString type;
        QString mspProfile;
        Transport *transport = nullptr;
        std::map<QString, std::unique_ptr<MavlinkParser>> parsers;   // by peer ("" on a serial or TCP link)
        /// The vehicles of a link that is not MAVLink, by sender ("" for the only one of a serial or TCP link)
        std::map<QString, std::unique_ptr<ProtocolSession>> protocols;
        std::map<QString, qint64> peerLastSeen;   // UDP peer TTL tracking for parsers/protocols
        QList<int> givenSystemIds;   // to vehicles without one of their own
        qint64 bytesRx = 0, bytesAtTick = 0;
        double kbps = 0;
        qint64 connectedAt = 0, lastDiag = 0;
        quint64 decodedPackets = 0;
        bool warnedNoData = false, warnedNoFrames = false;
        bool heartbeatReady = true;

        bool mavlink() const { return linktype::speaksMavlink(type); }
    };

    struct SysRoute {
        int linkId = 0;
        QString peerKey;
        QString endpointTag;
        QString linkDescribe;
        qint64 lastSeenMs = 0;
        int autopilot = -1;   // MAV_AUTOPILOT of its heartbeat; -1 before the first
    };

    void closeEndpoint(const QString &endpointKey);
    void accept(int linkId, const QString &peerKey, const QString &sender, const mavlink_message_t &msg, const QByteArray &raw, bool synthetic);
    void notSent(const QString &key, const QString &why, const mavlink_message_t &msg);
    QByteArray packForSend(mavlink_message_t &msg);
    void openTransport(Transport *t, const QString &type, const QString &endpointKey, const QString &mspProfile = {});
    void closeSession(int linkId, const QString &why, bool notify);
    void closeAll(const QString &why, bool notify);
    LinkSession *findSession(int linkId);
    const LinkSession *findSession(int linkId) const;
    MavlinkParser *parserFor(LinkSession &s, const QString &peerKey);
    ProtocolSession *protocolFor(LinkSession &s, const QString &sender);
    std::unique_ptr<ProtocolSession> makeProtocol(LinkSession &s, const QString &sender);
    int freeSystemId() const;
    MspSession *mspSession() const;
    void deliverDecoded(int linkId, const QString &sender, const mavlink_message_t &msg);
    void refuse(const LinkSession &s, const mavlink_message_t &msg);
    bool isArduPilot(int sysId) const;
    void onBytes(int linkId, const QByteArray &b);
    bool registerAndCheckRoute(const mavlink_message_t &msg, int linkId, const QString &peerKey,
                               const QString &endpointTag, const QString &describe, qint64 now);
    void deliver(const MavMessage &m);
    void sendNowTo(uint8_t targetSys, mavlink_message_t msg);
    void sendNowBroadcast(mavlink_message_t msg);
    void sendNowOnLink(int linkId, const QString &peerKey, mavlink_message_t msg);
    void heartbeat();
    void statsTick();
    void diagnose(LinkSession &s, qint64 now);
    void updateConnectionState();
    void publishLinksSnapshot();
    template <typename F>
    void post(F &&f);

    MessageBus *m_bus;
    std::map<int, std::unique_ptr<LinkSession>> m_sessions;
    QList<QPointer<Transport>> m_opening;   // transports currently inside open(), aborted on disconnect/shutdown
    int m_nextLinkId = 1;
    int m_disconnects = 0;   // asked by the operator: one may come while a link opens
    QHash<int, SysRoute> m_routes;
    QHash<QString, qint64> m_conflictWarnedAt;
    bool m_anyConnected = false;

    TlogWriter m_tlog;
    LinkTrace m_trace;
    QTimer *m_heartbeat = nullptr;
    QTimer *m_stats = nullptr;
    uint8_t m_seq = 0;
    std::atomic<bool> m_muted{false};
    std::atomic<bool> m_replay{false};

    mutable QMutex m_infoLock;
    QString m_typeCopy;
    QVariantList m_linksCopy;
};

} // namespace corv
