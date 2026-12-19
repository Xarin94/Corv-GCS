#include "scene/CameraLook.h"

#include "core/Geo.h"

#include <algorithm>
#include <cmath>

namespace corv {

QMatrix4x4 CameraLook::orientation() const
{
    QMatrix4x4 m;
    const auto turn = [&m](double r, double p, double y) {
        m.rotate(float(-y * kRad), 0, 1, 0);
        m.rotate(float(p * kRad), 1, 0, 0);
        m.rotate(float(-r * kRad), 0, 0, 1);
    };
    turn(roll, pitch, yaw);
    turn(mountRoll, mountPitch, mountYaw);
    return m;
}

double CameraLook::viewFovDeg(double viewAspect) const
{
    const double ia = aspect > 0 ? aspect : 16.0 / 9.0, ca = std::max(viewAspect, 1e-3);
    const double across = std::tan(std::clamp(hfovDeg, 1.0, 170.0) * kDeg / 2);
    // A frame wider than the view loses its sides, a narrower one its top and bottom (VideoRenderer)
    return 2 * std::atan(across / std::max(ia, ca)) * kRad;
}

namespace cameraLook {

namespace {
Provider g_provider;
}

void setProvider(Provider provider) { g_provider = std::move(provider); }

std::optional<CameraLook> of(const VideoFrame &frame) { return g_provider ? g_provider(frame) : std::nullopt; }

} // namespace cameraLook

} // namespace corv
