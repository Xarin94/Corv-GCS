// GroundContacts.h - people and vehicles recognised in the camera's picture, on the ground,
// for the 3D view. Written by ContactsController (GUI thread), read by the render thread: an
// immutable snapshot behind a mutex, replaced as a whole (as CameraMarks).
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

namespace corv {

struct GroundContact {
    int id = 0;                  // counted apart for people and vehicles
    bool person = false;         // else a vehicle
    double lat = 0, lon = 0;
    double alt = 0;              // the ground, m AMSL
    double vn = 0, ve = 0;       // m/s
    double conf = 0;             // smoothed confidence (0..1)
    std::int64_t seenMs = 0;     // wall clock of the picture it was last in
    bool live = false;           // in sight at the last analysis
};
using GroundContactsPtr = std::shared_ptr<const std::vector<GroundContact>>;

namespace groundContacts {
/// Any thread; never null.
GroundContactsPtr get();
void set(GroundContactsPtr contacts);
} // namespace groundContacts

} // namespace corv
