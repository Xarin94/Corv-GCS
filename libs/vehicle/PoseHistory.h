// PoseHistory.h - the last seconds of the vehicle's position and attitude, by the
// time they arrived (wall clock, ms), so that a camera frame can be matched with
// where the vehicle was when it was taken (CAMERA GEOLOCATION: the frame's arrival
// minus the video's delay). Attitude, position and the camera gimbal's attitude are kept
// apart, each on its own arrival times, and interpolated. Any thread.
#pragma once

#include <QMutex>
#include <cstdint>
#include <deque>
#include <optional>

namespace corv {

struct VehicleState;

class PoseHistory
{
public:
    static constexpr std::int64_t kKeepMs = 10000;
    /// Past the newest sample by more than this, a query is too far ahead to answer.
    static constexpr std::int64_t kMaxAheadMs = 1500;

    struct Pose {
        double lat = 0, lon = 0, alt = 0;      // alt: m AMSL
        double roll = 0, pitch = 0, yaw = 0;   // rad
        std::int64_t attMs = 0, posMs = 0;     // arrival of the samples it came from (the later one)
        /// The gimbal's own attitude, rad from the horizon and from north, while the vehicle sends it
        bool hasGimbal = false;
        double gimbalRoll = 0, gimbalPitch = 0, gimbalYaw = 0;
    };

    void addAttitude(std::int64_t t, double roll, double pitch, double yaw);
    void addPosition(std::int64_t t, double lat, double lon, double alt);
    void addGimbal(std::int64_t t, double roll, double pitch, double yaw);
    /// From a state snapshot: takes what is new in it (attTime, posTime, gimbal.time). alt = rawAlt + offsetAlt.
    /// A state without arrival times (the demo flight) is a new sample of both at now.
    void add(const VehicleState &s, std::int64_t now);
    void clear();

    /// The pose at time t, interpolated; the oldest sample before the history, the newest
    /// up to kMaxAheadMs after it. Nullopt without both an attitude and a position.
    std::optional<Pose> at(std::int64_t t) const;
    std::optional<Pose> latest() const;
    /// Samples a second over the last two seconds before now: attitude, position.
    void rates(std::int64_t now, double &attHz, double &posHz) const;

private:
    struct Att {
        std::int64_t t;
        double roll, pitch, yaw;
    };
    struct Pos {
        std::int64_t t;
        double lat, lon, alt;
    };
    mutable QMutex m_lock;
    std::deque<Att> m_att, m_gimbal;
    std::deque<Pos> m_pos;
};

} // namespace corv
