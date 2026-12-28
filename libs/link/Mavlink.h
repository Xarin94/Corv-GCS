// Mavlink.h - the one include of the generated MAVLink headers.
//
// Dialect: tools/mavlink/corv.xml = ardupilotmega + development + CORV_CELL_INFO.
// The CRC_EXTRA table covers every message of those dialects; a frame of an
// unknown msgid fails its CRC and is dropped, as node-mavlink did.
#pragma once

#if defined(_MSC_VER)
#pragma warning(push, 0)
#pragma warning(disable : 4200 4244 4267 4996)
#elif defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Waddress-of-packed-member"
#pragma GCC diagnostic ignored "-Wcast-align"
#endif

#include <corv/mavlink.h>

#if defined(_MSC_VER)
#pragma warning(pop)
#elif defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

#include <QString>

namespace corv::mav {

/// The GCS identity on the link: Mission Planner compatible.
constexpr uint8_t kGcsSystemId = 255;
constexpr uint8_t kGcsComponentId = 190;

/// What the device that carries a link says of the link itself: the signal of a radio (RADIO_STATUS), the
/// cell of an LTEtelem module (CORV_CELL_INFO). Most send it as 51 / 68, the same on every link: not a vehicle.
inline bool isLinkReport(const mavlink_message_t &m)
{
    return m.msgid == MAVLINK_MSG_ID_RADIO_STATUS || m.msgid == MAVLINK_MSG_ID_CORV_CELL_INFO;
}
inline bool isLinkDevice(const mavlink_message_t &m) { return m.sysid == 51 && m.compid == 68; }

/// "ATTITUDE", or "MSG_123" for an unknown id.
QString messageName(uint32_t msgid);
/// "MAV_CMD_NAV_TAKEOFF(22)"-style name for the debug log.
QString commandName(uint32_t cmd);
QString resultName(uint8_t result);

/// Re-stamp a message made by a _pack with the GCS identity, sequence `seq` and
/// its CRC, MAVLink 2. False when the dialect does not know the msgid.
/// The _pack already trimmed the payload and wrote the CRC right after it: that
/// tail goes back to the zeros it stood for before trimming again, or the two
/// CRC bytes become payload (a FTP file name two bytes too long, a COMMAND_LONG
/// confirmation that is not 0).
bool finalizeForSend(mavlink_message_t &msg, uint8_t seq);

/// Target system id embedded in the message payload, or 0 for broadcast messages (HEARTBEAT, GPS_RTCM_DATA, ...).
uint8_t targetSystem(const mavlink_message_t &msg);

/// A MAVLink string field (char[N], not always NUL-terminated).
QString fieldString(const char *chars, int maxLen);

} // namespace corv::mav
