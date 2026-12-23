#include "video/CameraGeo.h"

#include "core/Geo.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace corv::camgeo {

namespace {

// The ground falls away from the tangent plane by s^2 / 2R; light bends back a
// seventh of that (standard refraction, k = 0.13)
constexpr double kEarthRadiusEff = 6371000.0 / (1.0 - 0.13);

// Ray marching: steps of half the clearance, between these; the crossing refined by bisection
constexpr double kMinStep = 1.0, kMaxStep = 10.0;
constexpr int kBisections = 30;

struct Mat3 {
    double m[3][3];
    Vec3 operator*(const Vec3 &v) const
    {
        return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z,
                m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
                m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
    }
    Vec3 transposeTimes(const Vec3 &v) const
    {
        return {m[0][0] * v.x + m[1][0] * v.y + m[2][0] * v.z,
                m[0][1] * v.x + m[1][1] * v.y + m[2][1] * v.z,
                m[0][2] * v.x + m[1][2] * v.y + m[2][2] * v.z};
    }
};

/// Rz(yaw) Ry(pitch) Rx(roll): the aerospace Euler angles, from the turned frame to the reference one.
Mat3 euler(double roll, double pitch, double yaw)
{
    const double cr = std::cos(roll), sr = std::sin(roll);
    const double cp = std::cos(pitch), sp = std::sin(pitch);
    const double cy = std::cos(yaw), sy = std::sin(yaw);
    return {{{cy * cp, cy * sp * sr - sy * cr, cy * sp * cr + sy * sr},
             {sy * cp, sy * sp * sr + cy * cr, sy * sp * cr - cy * sr},
             {-sp, cp * sr, cp * cr}}};
}

Mat3 mount(const CameraModel &cam)
{
    return euler(cam.mountRollDeg * kDeg, cam.mountPitchDeg * kDeg, cam.mountYawDeg * kDeg);
}

Mat3 body(const CameraPose &pose) { return euler(pose.roll, pose.pitch, pose.yaw); }

double tanHalf(const CameraModel &cam) { return std::tan(std::clamp(cam.hfovDeg, 1.0, 179.0) * kDeg / 2); }

double metersPerLon(double lat) { return kMetersPerDegLat * std::cos(lat * kDeg); }

Vec3 normalised(const Vec3 &v)
{
    const double n = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    return n > 0 ? Vec3{v.x / n, v.y / n, v.z / n} : Vec3{1, 0, 0};
}

} // namespace

QPointF viewToFrame(double x, double y, double viewW, double viewH, double frameAspect)
{
    const double w = std::max(1.0, viewW), h = std::max(1.0, viewH);
    const double ia = frameAspect > 0 ? frameAspect : w / h, ca = w / h;
    const double cropX = ia > ca ? ca / ia : 1.0, cropY = ia > ca ? 1.0 : ia / ca;
    return {(x / w - 0.5) * cropX + 0.5, (y / h - 0.5) * cropY + 0.5};
}

QPointF frameToView(double u, double v, double viewW, double viewH, double frameAspect)
{
    const double w = std::max(1.0, viewW), h = std::max(1.0, viewH);
    const double ia = frameAspect > 0 ? frameAspect : w / h, ca = w / h;
    const double cropX = ia > ca ? ca / ia : 1.0, cropY = ia > ca ? 1.0 : ia / ca;
    return {((u - 0.5) / cropX + 0.5) * w, ((v - 0.5) / cropY + 0.5) * h};
}

QPointF distort(double xu, double yu, double k1)
{
    const double f = 1 + k1 * (xu * xu + yu * yu);
    return {xu * f, yu * f};
}

QPointF undistort(double xd, double yd, double k1)
{
    const double rd = std::hypot(xd, yd);
    if (k1 == 0 || rd == 0) return {xd, yd};
    // Newton on the radius: r (1 + k1 r^2) = rd. A barrel lens (k1 < 0) folds back past
    // r = 1 / sqrt(-3 k1): a point beyond the fold has no inverse and is taken at it
    const double rMax = k1 < 0 ? 1 / std::sqrt(-3 * k1) : std::numeric_limits<double>::infinity();
    double r = std::min(rd, rMax);
    for (int i = 0; i < 30; ++i) {
        const double f = r * (1 + k1 * r * r) - rd, df = 1 + 3 * k1 * r * r;
        if (df <= 1e-9) break;
        const double next = std::clamp(r - f / df, 0.0, rMax);
        const bool done = std::abs(next - r) < 1e-14;
        r = next;
        if (done) break;
    }
    return {xd * r / rd, yd * r / rd};
}

Vec3 rayNed(const CameraModel &cam, const CameraPose &pose, double u, double v, double frameAspect)
{
    const double t = tanHalf(cam), aspect = frameAspect > 0 ? frameAspect : 16.0 / 9.0;
    const QPointF p = undistort((2 * u - 1) * t, (2 * v - 1) * t / aspect, cam.k1);
    const Vec3 c = normalised({1, p.x(), p.y()});
    return normalised(body(pose) * (mount(cam) * c));
}

std::optional<QPointF> project(const CameraModel &cam, const CameraPose &pose, double frameAspect,
                               double lat, double lon, double alt)
{
    const double n = (lat - pose.lat) * kMetersPerDegLat, e = (lon - pose.lon) * metersPerLon(pose.lat);
    const double drop = (n * n + e * e) / (2 * kEarthRadiusEff);
    const Vec3 d{n, e, -(alt - drop - pose.alt)};
    const Vec3 c = mount(cam).transposeTimes(body(pose).transposeTimes(d));
    if (c.x <= 1e-6 * std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z)) return std::nullopt;
    const QPointF xd = distort(c.y / c.x, c.z / c.x, cam.k1);
    const double t = tanHalf(cam), aspect = frameAspect > 0 ? frameAspect : 16.0 / 9.0;
    return QPointF((xd.x() / t + 1) / 2, (xd.y() * aspect / t + 1) / 2);
}

std::optional<GroundHit> intersect(const CameraPose &pose, const Vec3 &ray, const ElevationFn &ground,
                                   double maxRange, Miss *miss)
{
    auto fail = [miss](Miss m) -> std::optional<GroundHit> {
        if (miss) *miss = m;
        return std::nullopt;
    };
    if (!ground || !(maxRange > 0)) return fail(Miss::BadInput);
    const Vec3 d = normalised(ray);
    const double mpl = metersPerLon(pose.lat);

    struct Sample {
        double lat, lon, alt;      // the ray's point
        std::optional<double> g;   // the ground under it
    };
    double startAlt = pose.alt;
    auto at = [&](double t) {
        const double n = t * d.x, e = t * d.y;
        Sample s{pose.lat + n / kMetersPerDegLat, pose.lon + e / mpl,
                 startAlt - t * d.z + (n * n + e * e) / (2 * kEarthRadiusEff), std::nullopt};
        s.g = ground(s.lat, s.lon);
        return s;
    };

    // A camera under the elevation data (a vehicle on the ground, a coarse tile) looks from just above it
    if (const auto g0 = ground(pose.lat, pose.lon); g0 && startAlt <= *g0 + 0.5) startAlt = *g0 + 0.5;

    bool anyData = false;
    double tPrev = 0;
    Sample prev = at(0);
    if (prev.g) anyData = true;
    double lastGround = prev.g.value_or(std::numeric_limits<double>::quiet_NaN());
    double t = 0;
    while (t < maxRange) {
        const double clearance = std::isfinite(lastGround) ? prev.alt - lastGround : kMaxStep;
        t = std::min(maxRange, t + std::clamp(clearance * 0.5, kMinStep, kMaxStep));
        const Sample s = at(t);
        if (s.g) {
            anyData = true;
            lastGround = *s.g;
        }
        if (s.g && s.alt <= *s.g) {
            // Crossed between tPrev and t: bisect, a sample without data counts as above the ground
            double lo = tPrev, hi = t;
            Sample hit = s;
            for (int i = 0; i < kBisections; ++i) {
                const double mid = (lo + hi) / 2;
                const Sample m = at(mid);
                if (m.g && m.alt <= *m.g) {
                    hi = mid;
                    hit = m;
                } else {
                    lo = mid;
                }
            }
            GroundHit h;
            h.lat = hit.lat;
            h.lon = hit.lon;
            h.alt = *hit.g;
            h.range = hi;
            h.groundDistance = hi * std::hypot(d.x, d.y);
            // The ray against the horizon there: the vertical has turned by s / R on the way
            h.depressionDeg = (std::atan2(d.z, std::hypot(d.x, d.y)) - h.groundDistance / kEarthRadiusEff) * kRad;
            if (miss) *miss = Miss::None;
            return h;
        }
        tPrev = t;
        prev = s;
    }
    return fail(anyData ? Miss::NoGround : Miss::NoData);
}

std::optional<Fix> locate(const CameraModel &cam, const CameraPose &pose, double u, double v, double frameAspect,
                          const ElevationFn &ground, double maxRange, double attitudeSigmaDeg, double terrainSigmaM,
                          Miss *miss)
{
    if (!(u >= 0 && u <= 1 && v >= 0 && v <= 1) || !(frameAspect > 0)) {
        if (miss) *miss = Miss::BadInput;
        return std::nullopt;
    }
    const auto hit = intersect(pose, rayNed(cam, pose, u, v, frameAspect), ground, maxRange, miss);
    if (!hit) return std::nullopt;

    Fix f;
    f.hit = *hit;
    constexpr double kInf = std::numeric_limits<double>::infinity();
    // The attitude: the camera tilted and panned by the error each way
    double att = 0;
    if (attitudeSigmaDeg > 0) {
        const double sd = attitudeSigmaDeg;
        const double offsets[4][2] = {{sd, 0}, {-sd, 0}, {0, sd}, {0, -sd}};
        const double mpl = metersPerLon(hit->lat);
        for (const auto &o : offsets) {
            CameraModel c = cam;
            c.mountPitchDeg += o[0];
            c.mountYawDeg += o[1];
            // Over the tilt: further than the nominal point by up to the range itself, or unbounded
            const auto h = intersect(pose, rayNed(c, pose, u, v, frameAspect), ground, maxRange * 2);
            if (!h) {
                att = kInf;
                break;
            }
            att = std::max(att, std::hypot((h->lat - hit->lat) * kMetersPerDegLat, (h->lon - hit->lon) * mpl));
        }
    }
    // The ground: higher or lower moves the point along the ray
    double terr = 0;
    if (terrainSigmaM > 0) {
        const double dep = hit->depressionDeg * kDeg;
        terr = dep > 0.5 * kDeg ? terrainSigmaM / std::tan(dep) : kInf;
    }
    f.errorM = std::sqrt(att * att + terr * terr);
    return f;
}

FrameOutline frameOutline(const CameraModel &cam, const CameraPose &pose, double frameAspect, const ElevationFn &ground, double maxRange,
                          int raysPerSide)
{
    FrameOutline out;
    if (!(frameAspect > 0) || raysPerSide < 1) {
        out.miss = Miss::BadInput;
        return out;
    }
    // Clockwise along the border from the top left: 0..4, a side each
    const auto ray = [&](double at, Miss *miss) {
        const double t = std::fmod(at, 4.0);
        const int side = int(t);
        const double f = t - side;
        const double u = side == 0 ? f : side == 1 ? 1 : side == 2 ? 1 - f : 0;
        const double v = side == 0 ? 0 : side == 1 ? f : side == 2 ? 1 : 1 - f;
        return intersect(pose, rayNed(cam, pose, u, v, frameAspect), ground, maxRange, miss);
    };
    out.centre = intersect(pose, rayNed(cam, pose, 0.5, 0.5, frameAspect), ground, maxRange);

    const double mpl = metersPerLon(pose.lat);
    const auto add = [&](const GroundHit &h, bool joined) {
        if (joined && !out.points.empty()) {
            // Between two rays the line lies on the terrain, not across it
            const FrameOutline::Point a = out.points.back();
            const double length = std::hypot((h.lat - a.lat) * kMetersPerDegLat, (h.lon - a.lon) * mpl);
            const int parts = std::clamp(int(length / 20), 1, 8);
            for (int i = 1; i < parts; ++i) {
                const double f = double(i) / parts, lat = a.lat + (h.lat - a.lat) * f, lon = a.lon + (h.lon - a.lon) * f;
                out.points.push_back({lat, lon, ground(lat, lon).value_or(a.alt + (h.alt - a.alt) * f), true});
            }
        }
        out.points.push_back({h.lat, h.lon, h.alt, joined});
    };

    const int n = 4 * raysPerSide;
    out.closed = true;
    std::optional<GroundHit> prev;
    double prevAt = 0;
    for (int i = 0; i <= n; ++i) {
        const double at = double(i) / raysPerSide;
        Miss miss = Miss::None;
        const auto hit = ray(at, &miss);
        if (!hit) {
            out.closed = false;
            if (out.miss != Miss::NoData) out.miss = miss;
        }
        if (i > 0 && hit.has_value() != prev.has_value()) {
            // Where the border leaves the ground for the sky
            double on = hit ? at : prevAt, off = hit ? prevAt : at;
            GroundHit edge = hit ? *hit : *prev;
            for (int k = 0; k < 6; ++k) {
                const double mid = (on + off) / 2;
                if (const auto h = ray(mid, nullptr)) {
                    on = mid;
                    edge = *h;
                } else {
                    off = mid;
                }
            }
            add(edge, prev.has_value());
            if (hit) add(*hit, true);
        } else if (hit) {
            add(*hit, i > 0);
        }
        prev = hit;
        prevAt = at;
    }
    if (!out.points.empty()) out.miss = Miss::None;
    return out;
}

} // namespace corv::camgeo
