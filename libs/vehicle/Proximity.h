// Proximity.h - what the distance sensors of a vehicle have in reach, by direction.
//
// Rangefinders and proximity sensors (DISTANCE_SENSOR, one per direction) and obstacle maps
// (OBSTACLE_DISTANCE, a ring of sectors) end in the same ten directions: the eight of
// MAV_SENSOR_ORIENTATION around the vehicle, up and down. A reading is kept only while
// something is there: at the sensor's maximum or over it nothing is (ArduPilot sends the
// maximum itself for a sector without an obstacle, DJI and the OBSTACLE_DISTANCE
// specification one more), and one not repeated for kStaleMs is gone.
#pragma once

#include <QString>
#include <cstdint>
#include <span>
#include <vector>

namespace corv {

/// The name of a MAV_SENSOR_ORIENTATION: FORWARD, BACK LEFT, DOWN...; DISTANCE for one without a name.
QString directionName(int orientation);

struct ProximityReading {
    int source = 0;         // DISTANCE_SENSOR id; ProximityReadings::kMap for the obstacle map
    int direction = 0;      // MAV_SENSOR_ORIENTATION
    double dist = 0;        // m; the sensor's minimum when belowMin
    bool belowMin = false;  // closer than the sensor can measure
    std::int64_t time = 0;

    /// "3.2 m", "0.45 m", "< 0.20 m".
    QString text() const;
};

class ProximityReadings
{
public:
    static constexpr int kMap = -1;
    static constexpr std::int64_t kStaleMs = 3000;

    /// One sensor looking in one direction. Directions without a name are left out.
    void sensor(int source, int direction, int cm, int minCm, int maxCm, std::int64_t now);
    /// A ring of sectors, the first centred on `offsetDeg` from the nose, clockwise; the nearest of each direction is kept.
    void map(std::span<const std::uint16_t> cm, double stepDeg, double offsetDeg, int minCm, int maxCm, std::int64_t now);
    void forget(int source, int direction);
    void clear() { m_list.clear(); }

    /// The nearest reading of each direction: clockwise from the nose, then up and down.
    std::vector<ProximityReading> nearest(std::int64_t now) const;

private:
    void put(int source, int direction, int cm, int minCm, std::int64_t now);
    std::vector<ProximityReading> m_list;
};

} // namespace corv
