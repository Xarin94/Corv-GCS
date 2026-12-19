// CameraLook.h - where the camera was and looked when a video frame was taken, and its
// lens: what the AR view needs to draw the 3D over the picture from the same place.
// CameraGeoController answers (the pose history, the gimbal, the reported zoom); the 3D
// view asks for each new frame.
#pragma once

#include <QMatrix4x4>
#include <cstdint>
#include <functional>
#include <optional>

namespace corv {

struct VideoFrame;

struct CameraLook {
    double lat = 0, lon = 0, alt = 0;            // m AMSL
    double roll = 0, pitch = 0, yaw = 0;         // rad: of the gimbal, or of the airframe
    double mountRoll = 0, mountPitch = 0, mountYaw = 0;   // rad: a camera fixed to the airframe
    double hfovDeg = 81;                         // across the whole frame
    double aspect = 16.0 / 9.0;                  // of the frame
    bool gimbal = false;                         // else fixed to the airframe
    std::int64_t takenMs = 0;                    // wall clock

    /// Camera to world (x east, y up, z south; the camera looks along -z).
    QMatrix4x4 orientation() const;
    /// Vertical angle of view, deg, of a view of this aspect that the frame covers, cropped about its centre.
    double viewFovDeg(double viewAspect) const;
};

namespace cameraLook {
using Provider = std::function<std::optional<CameraLook>(const VideoFrame &)>;
/// GUI thread; null for none.
void setProvider(Provider provider);
/// Render thread while the GUI one is held (synchronize). Nullopt: not known for this frame.
std::optional<CameraLook> of(const VideoFrame &frame);
} // namespace cameraLook

} // namespace corv
