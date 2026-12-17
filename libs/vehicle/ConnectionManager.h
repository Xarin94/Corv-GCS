// ConnectionManager.h - connection lifecycle (port of js/mavlink/ConnectionManager.js).
//
// GUI thread. connect(type, options) opens the link through LinkManager, moves
// the scene origin to the stream's first fix, asks for the data streams once
// the first heartbeat is in (or after 15 s on a one-way link) and polls
// HOME_POSITION every 5 s until it arrives, again after every arming.
#pragma once

#include <QHash>
#include <QObject>
#include <QTimer>
#include <QVariantMap>

namespace corv {

class CommandSender;
class LinkManager;
class MessageBus;
class VehicleHub;

class ConnectionManager : public QObject
{
    Q_OBJECT
public:
    ConnectionManager(LinkManager *link, VehicleHub *hub, MessageBus *bus, CommandSender *cmd, QObject *parent = nullptr);

    /// A type of linktype::all() but the relay: its address and its port or baud rate ("" and 0: what the table
    /// proposes), and the polling profile of MSP ("normal", "slow").
    void connectLink(const QString &type, const QString &address, int portOrBaud, const QString &profile = {});
    /// The relay: {moduleId, keyHex, host, port, certSha256}.
    void connectLte(const QVariantMap &options);
    Q_INVOKABLE void disconnectLink();
    Q_INVOKABLE void disconnectLinkId(int linkId);

signals:
    void connectFailed(const QString &type, const QString &error);

private:
    void requestStreamsWhenLinked();
    void bootstrapVehicle(int sysId, int compId);
    void startHomePolling();
    void stopHomePolling();
    void onHeartbeat(int sysId, int compId, bool armed);
    /// Asked for anything only when it speaks MAVLink itself (not MSP, not DJI).
    bool speaksMavlink(int sysId) const;

    LinkManager *m_link;
    VehicleHub *m_hub;
    MessageBus *m_bus;
    CommandSender *m_cmd;
    QTimer m_streamPoll;
    QTimer m_homePoll;
    qint64 m_linkedSince = 0;
    QHash<int, bool> m_prevArmed;
    QHash<int, bool> m_homeKnown;
    QHash<int, int> m_limitsAsked;   // GIMBAL_MANAGER_INFORMATION, times by vehicle
};

} // namespace corv
