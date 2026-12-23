// LinkTypes.h - the kinds of link the program opens, as one table: the id kept in the
// settings and in VehicleState::connectionType, the protocol spoken over it, the medium,
// its name on the CONNECTION page and what that page proposes.
//
// Everything that depends on the protocol asks here (linktype::speaksMavlink) instead of
// looking at how an id begins. What a vehicle behind a link can do is in
// vehicle/Ecosystem.h, what its missions and SETUP pages are in mission/Platforms.h.
#pragma once

#include <QList>
#include <QString>

namespace corv::linktype {

enum class Protocol { None, Mavlink, Msp, Dji };
enum class Medium { Serial, Udp, Tcp, Relay };

struct LinkType {
    const char *id;
    Protocol protocol;
    Medium medium;
    const char *label;   // CONNECTION TYPE
    const char *host;    // proposed address ("" for a serial port)
    int port;            // proposed TCP / UDP port, or baud rate; 0: the rate means nothing on it
    const char *note;    // said under the fields, "" for nothing
};

/// All of them, in the order of the CONNECTION page.
const QList<LinkType> &all();
/// Null for "none" and for what is not known.
const LinkType *find(const QString &id);

Protocol protocolOf(const QString &id);
/// The vehicle itself speaks MAVLink: commands, parameters, streams, missions.
inline bool speaksMavlink(const QString &id) { return protocolOf(id) == Protocol::Mavlink; }
/// The vehicle can only be listened to: a command for it is refused aloud, not lost.
inline bool receiveOnly(const QString &id) { return protocolOf(id) == Protocol::Dji; }
/// What comes goes in the .tlog and in the telemetry forward: MAVLink as it is, DJI as the MAVLink made of it.
inline bool recorded(const QString &id) { return speaksMavlink(id) || protocolOf(id) == Protocol::Dji; }

} // namespace corv::linktype
