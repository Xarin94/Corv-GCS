// AltRef.h - the altitude of a vehicle measured from sea level, the ellipsoid, home or the terrain
// (core/Geoid.h says who uses which; ui/AltReference.h shows them).
#pragma once

#include "vehicle/VehicleState.h"

#include <QString>
#include <optional>

namespace corv {

namespace altref {
enum Mode { Msl, Ellipsoid, Home, Terrain, Count };
/// Geoid above the ellipsoid at the vehicle, m: the receiver's own when it is plausible, else EGM96.
double separation(const VehicleState &s, bool *fromReceiver = nullptr);
/// The vehicle's altitude above mean sea level, ALTITUDE OFFSET included.
double msl(const VehicleState &s, bool vehicleOnEllipsoid);
/// What to add to a height above mean sea level at the vehicle; nullopt when the reference is not known.
/// `ground`: the terrain under the vehicle, m MSL.
std::optional<double> shift(const VehicleState &s, Mode mode, bool vehicleOnEllipsoid, std::optional<double> ground);
/// "MSL", "HAE", "REL", "AGL".
QString tag(Mode mode);
} // namespace altref

} // namespace corv
