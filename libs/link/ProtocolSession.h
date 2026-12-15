// ProtocolSession.h - a vehicle protocol that is not MAVLink, behind one interface.
// Link thread.
//
// LinkManager opens the port, hands over the bytes that arrive and takes back MAVLink
// messages: nothing downstream knows the protocol exists. MspSession (INAV, Betaflight)
// and DjiSession are the two there are; another one is a class like these, its link
// types in LinkTypes and a line in LinkManager::makeProtocol.
#pragma once

#include "link/Mavlink.h"

#include <QByteArray>
#include <QString>
#include <functional>

namespace corv {

class ProtocolSession
{
public:
    using WriteFn = std::function<void(const QByteArray &)>;
    using MessageFn = std::function<void(const mavlink_message_t &)>;

    virtual ~ProtocolSession() = default;

    /// Received bytes.
    virtual void push(const QByteArray &bytes) = 0;

    /// What is wrong when bytes arrive and no vehicle shows, five seconds after the link opened;
    /// empty when nothing is. `decoded`: the messages made so far.
    virtual QString trouble(const QString &link, qint64 bytes, quint64 decoded) const = 0;
    /// One line for the debug log, every ten seconds.
    virtual QString diagnostics() const = 0;
};

} // namespace corv
