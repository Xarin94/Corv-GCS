// CameraMarks.h - the points located on the camera picture (CAMERA GEOLOCATION)
// that the maps draw: the mini-map and the 3D view a pin with its label and the
// circle of its estimated error. Written by CameraGeoController, read by the
// mini-map and the render thread: an immutable snapshot behind a mutex, replaced
// as a whole (as CellOverlay).
#pragma once

#include <QString>
#include <memory>
#include <vector>

namespace corv {

struct CameraMark {
    int id = 0;
    QString label;            // "P1"
    double lat = 0, lon = 0;
    double alt = 0;           // the ground, m AMSL
    double errorM = 0;        // radius; infinite: unbounded (not drawn)
    bool selected = false;    // the one picked in the list
};
using CameraMarksPtr = std::shared_ptr<const std::vector<CameraMark>>;

namespace cameraMarks {
/// Any thread; never null.
CameraMarksPtr get();
void set(CameraMarksPtr marks);
} // namespace cameraMarks

} // namespace corv
