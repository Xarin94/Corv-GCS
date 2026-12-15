// DjiAircraft.h - the DJI aircraft known to the program, one row each: what the telemetry
// does not say and has to come from DJI's data sheet.
//
// The protocol is the same over the generation; the aircraft differ in their gimbal and
// cameras. A row with only a name works too: its gimbal has no ends drawn and its long
// camera is taken at the focal length the aircraft reports. Figures go in only when they
// were checked, on the aircraft or on its data sheet.
#pragma once

#include <QList>
#include <QString>
#include <optional>

namespace corv::dji {

/// How far a gimbal goes, degrees. The tilt is what the pilot can ask for; roll and pan are mechanical.
struct GimbalTravel {
    double tiltMin, tiltMax, rollMin, rollMax, panMin, panMax;
};

struct Aircraft {
    int type;                             // OSD byte 48
    const char *name;
    std::optional<GimbalTravel> gimbal;   // none: not drawn
    /// 35 mm equivalent of the long camera, where the aircraft counts with a rounder one (0: as it says).
    double teleMm = 0;
    double teleCountedMm = 0;
};

const QList<Aircraft> &aircraft();
/// Null when the type is not in the table.
const Aircraft *findAircraft(int type);
/// "DJI Air 3S"; "DJI aircraft (type 77)" when the type is not known.
QString aircraftName(int type);

/// 35 mm equivalent of the main camera of the generation (Air 3S, Mavic 3, Mini 3 and later).
inline constexpr double kWideMm = 24;
/// Horizontal angle of view at that focal length times a zoom, degrees.
double wideHfovDeg(double zoom = 1);

} // namespace corv::dji
