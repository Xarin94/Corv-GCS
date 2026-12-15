// CameraFootprint.h - GCS OPTIONS -> FRAME PREVIEW: the edge of the camera's picture on the
// ground, for the mini-map and the 3D view. Written by FramePreviewController (GUI thread),
// read by MapItem and by the render thread.
#pragma once

#include <memory>
#include <vector>

namespace corv {

struct CameraFootprint {
    struct Point {
        double lat = 0, lon = 0;
        double alt = 0;        // the ground, m AMSL
        bool joined = false;   // a line comes here from the point before
    };
    std::vector<Point> border;
    bool closed = false;       // no side of it in the sky
    bool hasCentre = false;
    Point centre;
};
using CameraFootprintPtr = std::shared_ptr<const CameraFootprint>;

namespace groundPicture {
/// Any thread; null when there is none to draw.
CameraFootprintPtr get();
void set(CameraFootprintPtr footprint);
} // namespace groundPicture

} // namespace corv
