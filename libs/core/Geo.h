// Geo.h - coordinate helpers shared by every library (port of js/core/utils.js).
//
// The 3D world is in metres from a geographic origin: X east, Y up, Z south,
// flat-earth with 111320 m per degree (the same convention as the Electron
// version, so terrain, trail and route line up the same way).
#pragma once

#include <algorithm>
#include <cmath>

namespace corv {

constexpr double kPi = 3.14159265358979323846;
constexpr double kDeg = kPi / 180.0;
constexpr double kRad = 180.0 / kPi;
constexpr double kMetersPerDegLat = 111320.0;

struct LatLon {
    double lat = 0;
    double lon = 0;
    bool operator==(const LatLon &) const = default;
};

/// World metres on the ground plane: x east, z south.
struct GroundMeters {
    double x = 0;
    double z = 0;
};

/// Default scene origin before any vehicle position (Innsbruck, as in js/core/constants.js).
constexpr LatLon kDefaultOrigin{47.2603, 11.3439};

GroundMeters latLonToMeters(double lat, double lon, LatLon origin);
LatLon metersToLatLon(double x, double z, LatLon origin);

/// Flat-earth distance (calculateDistance in utils.js): metres per degree of longitude at lat1.
double flatDistance(double lat1, double lon1, double lat2, double lon2);
/// Great-circle distance on a 6371 km sphere (mission-store summaries, link budgets).
double haversine(double lat1, double lon1, double lat2, double lon2);

inline double wrapPi(double a) { return std::atan2(std::sin(a), std::cos(a)); }
inline double wrapDeg180(double a) { return std::fmod(std::fmod(a + 540.0, 360.0) + 360.0, 360.0) - 180.0; }

// Web Mercator (normalised [0, 1] world coordinates and Slippy-map tile indices)
constexpr double kMercatorMaxLat = 85.05112878;
inline double mercatorX(double lonDeg) { return (lonDeg + 180.0) / 360.0; }
inline double mercatorY(double latDeg)
{
    const double r = std::clamp(latDeg, -kMercatorMaxLat, kMercatorMaxLat) * kDeg;
    return (1.0 - std::asinh(std::tan(r)) / kPi) * 0.5;
}
inline double unmercatorLon(double normX) { return normX * 360.0 - 180.0; }
inline double unmercatorLat(double normY) { return std::atan(std::sinh(kPi * (1.0 - 2.0 * normY))) * kRad; }
inline int mercatorTileX(double lonDeg, int z) { return int(std::floor(mercatorX(lonDeg) * (1 << z))); }
inline int mercatorTileY(double latDeg, int z) { return int(std::floor(mercatorY(latDeg) * (1 << z))); }

} // namespace corv
