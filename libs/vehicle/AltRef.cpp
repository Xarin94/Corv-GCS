#include "vehicle/AltRef.h"

#include "core/Geoid.h"

#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

namespace altref {

double separation(const VehicleState &s, bool *fromReceiver)
{
    const double model = geoid::undulation(s.lat, s.lon);
    // Receivers differ from the model by a few metres (u-blox: a 10 degree grid), not by tens
    constexpr double kPlausible = 15;
    const bool own = s.gpsSeparation && (!std::isfinite(model) || std::abs(*s.gpsSeparation - model) < kPlausible);
    if (fromReceiver) *fromReceiver = own;
    return own ? *s.gpsSeparation : model;
}

double msl(const VehicleState &s, bool vehicleOnEllipsoid)
{
    const double alt = std::isfinite(s.rawAlt) ? s.rawAlt + s.offsetAlt : 0.0;
    if (!vehicleOnEllipsoid || s.relativeMode) return alt;
    const double n = geoid::undulation(s.lat, s.lon);
    return std::isfinite(n) ? alt - n : alt;
}

std::optional<double> shift(const VehicleState &s, Mode mode, bool vehicleOnEllipsoid, std::optional<double> ground)
{
    if (mode == Msl) return 0;
    if (s.relativeMode) return std::nullopt;   // no absolute position: no geoid, no terrain, and home is its zero
    switch (mode) {
    case Ellipsoid: {
        const double n = vehicleOnEllipsoid ? geoid::undulation(s.lat, s.lon) : separation(s);
        return std::isfinite(n) ? std::optional(n) : std::nullopt;
    }
    case Home:
        // Home is in the vehicle's own heights, whatever they are measured from
        if (!s.homeAlt || !std::isfinite(s.rawAlt)) return std::nullopt;
        return s.rawAlt - *s.homeAlt - msl(s, vehicleOnEllipsoid);
    case Terrain:
        return ground ? std::optional(-*ground) : std::nullopt;
    default: return 0;
    }
}

QString tag(Mode mode)
{
    static const QString t[Count] = {u"MSL"_s, u"HAE"_s, u"REL"_s, u"AGL"_s};
    return t[mode];
}

} // namespace altref

} // namespace corv
