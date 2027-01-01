#include "vehicle/Proximity.h"

#include "link/Mavlink.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr int kAround = 8;   // MAV_SENSOR_ROTATION_NONE to YAW_315, every 45 degrees

bool named(int direction)
{
    return (direction >= 0 && direction < kAround) || direction == MAV_SENSOR_ROTATION_PITCH_90 || direction == MAV_SENSOR_ROTATION_PITCH_270;
}
} // namespace

QString directionName(int orientation)
{
    switch (orientation) {
    case MAV_SENSOR_ROTATION_NONE: return u"FORWARD"_s;
    case MAV_SENSOR_ROTATION_YAW_45: return u"FORWARD RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_90: return u"RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_135: return u"BACK RIGHT"_s;
    case MAV_SENSOR_ROTATION_YAW_180: return u"BACK"_s;
    case MAV_SENSOR_ROTATION_YAW_225: return u"BACK LEFT"_s;
    case MAV_SENSOR_ROTATION_YAW_270: return u"LEFT"_s;
    case MAV_SENSOR_ROTATION_YAW_315: return u"FORWARD LEFT"_s;
    case MAV_SENSOR_ROTATION_PITCH_90: return u"UP"_s;
    case MAV_SENSOR_ROTATION_PITCH_270: return u"DOWN"_s;
    default: return u"DISTANCE"_s;
    }
}

QString ProximityReading::text() const
{
    return u"%1%2 m"_s.arg(belowMin ? u"< "_s : QString()).arg(dist, 0, 'f', dist < 0.995 ? 2 : 1);
}

void ProximityReadings::put(int source, int direction, int cm, int minCm, std::int64_t now)
{
    const ProximityReading r{source, direction, std::max(cm, minCm) / 100.0, cm < minCm, now};
    const auto it = std::find_if(m_list.begin(), m_list.end(), [&](const ProximityReading &o) { return o.source == source && o.direction == direction; });
    if (it == m_list.end()) m_list.push_back(r);
    else *it = r;
}

void ProximityReadings::forget(int source, int direction)
{
    std::erase_if(m_list, [&](const ProximityReading &r) { return r.source == source && r.direction == direction; });
}

void ProximityReadings::sensor(int source, int direction, int cm, int minCm, int maxCm, std::int64_t now)
{
    if (!named(direction)) return;
    // 0 is no reading here (the HUD's RA takes it so too), not something touching the sensor
    if (cm <= 0 || cm >= maxCm) forget(source, direction);
    else put(source, direction, cm, minCm, now);
}

void ProximityReadings::map(std::span<const std::uint16_t> cm, double stepDeg, double offsetDeg, int minCm, int maxCm, std::int64_t now)
{
    if (stepDeg <= 0) return;
    std::array<int, kAround> near;
    near.fill(maxCm);
    for (std::size_t i = 0; i < cm.size() && double(i) * stepDeg < 360; ++i) {
        const double deg = std::remainder(offsetDeg + double(i) * stepDeg, 360);
        int &n = near[std::size_t((std::lround(deg / 45) + kAround) % kAround)];
        n = std::min(n, int(cm[i]));   // 0: touching it; over the maximum: nothing, 65535: not known
    }
    for (int d = 0; d < kAround; ++d) {
        if (near[std::size_t(d)] < maxCm) put(kMap, d, near[std::size_t(d)], minCm, now);
        else forget(kMap, d);
    }
}

std::vector<ProximityReading> ProximityReadings::nearest(std::int64_t now) const
{
    std::map<int, ProximityReading> best;   // the numbers of the directions are in the order wanted
    for (const ProximityReading &r : m_list) {
        if (now - r.time >= kStaleMs) continue;
        const auto [it, added] = best.try_emplace(r.direction, r);
        if (!added && r.dist < it->second.dist) it->second = r;
    }
    std::vector<ProximityReading> out;
    for (const auto &[direction, r] : best) out.push_back(r);
    return out;
}

} // namespace corv
