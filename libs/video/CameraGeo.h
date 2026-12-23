// CameraGeo.h - where a point of the camera picture is on the ground, and where a
// point of the ground is in the picture. Used by CAMERA GEOLOCATION (CameraGeoController)
// and FRAME PREVIEW (FramePreviewController).
//
// The camera is fixed to the airframe: its optical axis is turned from the nose by
// the mount's yaw (right +), then pitch (up +, -90 straight down), then roll about
// the axis. A pinhole of the given horizontal angle of view, square pixels, and one
// radial distortion term (OpenCV's k1, on the normalised image coordinates).
//
// Frames: body x forward, y right, z down; NED about the vehicle, flat-earth with
// the 111320 m per degree of the rest of the program (Geo.h). Pure functions: no Qt
// GUI, no threads.
#pragma once

#include <QPointF>
#include <functional>
#include <optional>
#include <vector>

namespace corv::camgeo {

struct Vec3 {
    double x = 0, y = 0, z = 0;
};

struct CameraModel {
    double mountPitchDeg = 0;   // + up, -90 straight down
    double mountYawDeg = 0;     // + to the right of the nose
    double mountRollDeg = 0;    // + clockwise seen from behind the camera
    double hfovDeg = 81;        // horizontal angle of view (with k1 = 0; else 2 atan(width / 2 fx))
    double k1 = 0;              // radial distortion: x_d = x (1 + k1 r^2)
};

/// Where the camera is: degrees, metres above mean sea level, attitude in radians.
struct CameraPose {
    double lat = 0, lon = 0, alt = 0;
    double roll = 0, pitch = 0, yaw = 0;
};

/// Ground height (m AMSL) at a point; nullopt where there is no elevation data.
using ElevationFn = std::function<std::optional<double>(double lat, double lon)>;

struct GroundHit {
    double lat = 0, lon = 0, alt = 0;   // the ground point
    double range = 0;                   // slant range from the camera, m
    double groundDistance = 0;          // horizontal distance, m
    double depressionDeg = 0;           // the ray below the horizon at the ground
};

enum class Miss {
    None,
    NoGround,    // the ray does not come down to the ground within the range (sky, horizon)
    NoData,      // no elevation data along the ray
    BadInput,    // outside the picture, a frame of no size
};

struct Fix {
    GroundHit hit;
    double errorM = 0;     // estimated horizontal error radius, m (infinite: unbounded)
};

/// The part of a frame of aspect frameAspect (width / height) that a view of
/// viewW x viewH shows, cropped about the centre to cover it (VideoRenderer):
/// view pixels to frame coordinates 0..1 (u right, v down), and back.
QPointF viewToFrame(double x, double y, double viewW, double viewH, double frameAspect);
QPointF frameToView(double u, double v, double viewW, double viewH, double frameAspect);

/// Unit ray in NED through the frame point (u, v), 0..1 from the top left.
Vec3 rayNed(const CameraModel &cam, const CameraPose &pose, double u, double v, double frameAspect);

/// Frame point (u, v) of a ground point; nullopt behind the camera.
std::optional<QPointF> project(const CameraModel &cam, const CameraPose &pose, double frameAspect,
                               double lat, double lon, double alt);

/// The first ground the ray meets, marched over the elevation data up to maxRange.
std::optional<GroundHit> intersect(const CameraPose &pose, const Vec3 &rayNed, const ElevationFn &ground,
                                   double maxRange, Miss *miss = nullptr);

/// The ground point under (u, v), and its error radius: the attitude off by
/// attitudeSigmaDeg each way, the ground off by terrainSigmaM.
std::optional<Fix> locate(const CameraModel &cam, const CameraPose &pose, double u, double v, double frameAspect,
                          const ElevationFn &ground, double maxRange, double attitudeSigmaDeg, double terrainSigmaM,
                          Miss *miss = nullptr);

/// The edge of the picture on the ground (GCS OPTIONS -> FRAME PREVIEW): the rays along its
/// border, where they meet the terrain. Open where the edge is in the sky or past maxRange.
struct FrameOutline {
    struct Point {
        double lat = 0, lon = 0, alt = 0;
        bool joined = false;   // a line comes here from the point before
    };
    std::vector<Point> points;
    bool closed = false;                // all the border is on the ground
    std::optional<GroundHit> centre;    // what the camera looks at
    Miss miss = Miss::None;             // why there are no points
};
FrameOutline frameOutline(const CameraModel &cam, const CameraPose &pose, double frameAspect, const ElevationFn &ground, double maxRange,
                          int raysPerSide = 10);

/// Distorted normalised image coordinates to undistorted ones (inverse of k1), and back.
/// Past the fold of a barrel lens (k1 < 0, r > 1 / sqrt(-3 k1)) the radius is held at the fold.
QPointF undistort(double xd, double yd, double k1);
QPointF distort(double xu, double yu, double k1);

} // namespace corv::camgeo
