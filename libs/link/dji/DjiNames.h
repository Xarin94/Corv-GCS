// DjiNames.h - how DJI telemetry is told from the rest once it is MAVLink (DjiSession):
// live, in a .tlog and in a forwarded stream alike.
#pragma once

#include <QtGlobal>

namespace corv::dji {

/// custom_mode of the synthetic heartbeat: this ("DJ") plus DJI's own mode number.
inline constexpr quint32 kModeBase = 0x444A0000;
inline constexpr bool isDjiMode(quint32 customMode) { return (customMode & 0xFFFF0000) == kModeBase; }

/// vendor_id of the synthetic AUTOPILOT_VERSION (DJI's USB vendor); product_id is the aircraft type (DjiAircraft).
inline constexpr quint16 kVendorId = 0x2CA3;

/// The system ids given to DJI aircraft, from the first one free: they have none of their own.
inline constexpr int kFirstSystemId = 101, kLastSystemId = 250;

// What has no MAVLink message of its own goes under these names (DEBUG_VECT, NAMED_VALUE_FLOAT):
// at most 10 characters.
inline constexpr char kEkfDiff[] = "EKF_DIFF";        // filter less sensors: speed m/s, horizontal m, height m; NaN = not known
inline constexpr char kEkfGyroBias[] = "EKF_GBIAS";   // rad/s
inline constexpr char kEkfAccelBias[] = "EKF_ABIAS";  // g
inline constexpr char kEkfGround[] = "EKF_GROUND";    // 1: the distance of the ground feeds the filter
inline constexpr char kGnssJam[] = "GNSS_JAM";        // the receiver's indicator, 0 to 255
inline constexpr char kGnssSignal[] = "GNSS_CN0";     // mean of the satellites in use, dB-Hz

} // namespace corv::dji
