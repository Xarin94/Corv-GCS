// The geometry of CameraGeo: pixel to ground and back, the crop of the picture, the lens,
// the error radius, and the edge of the picture on the ground (FRAME PREVIEW); the
// PoseHistory the frames are matched with.
#include "core/Geo.h"
#include "scene/CameraLook.h"
#include "vehicle/PoseHistory.h"
#include "video/CameraGeo.h"

#include <QtTest>
#include <cmath>
#include <random>

using namespace corv;
using namespace corv::camgeo;
using namespace Qt::StringLiterals;

namespace {

constexpr double kLat = 46.5, kLon = 11.3;

double metersPerLon() { return kMetersPerDegLat * std::cos(kLat * kDeg); }
double north(const GroundHit &h) { return (h.lat - kLat) * kMetersPerDegLat; }
double east(const GroundHit &h) { return (h.lon - kLon) * metersPerLon(); }

ElevationFn flat(double h)
{
    return [h](double, double) { return std::optional<double>(h); };
}

} // namespace

class TestCameraGeo : public QObject
{
    Q_OBJECT
private slots:
    void cropOfThePicture()
    {
        // A 16:9 frame in a square view: the sides are cut, the height is whole
        const double a = 16.0 / 9.0;
        QPointF p = viewToFrame(0, 0, 900, 900, a);
        QVERIFY(std::abs(p.x() - (0.5 - 0.5 * 9.0 / 16.0)) < 1e-12);
        QVERIFY(std::abs(p.y()) < 1e-12);
        p = viewToFrame(450, 450, 900, 900, a);
        QVERIFY(std::abs(p.x() - 0.5) < 1e-12 && std::abs(p.y() - 0.5) < 1e-12);
        // A 4:3 frame in a wide view: top and bottom are cut
        p = viewToFrame(1920, 0, 1920, 1080, 4.0 / 3.0);
        QVERIFY(std::abs(p.x() - 1) < 1e-12);
        QVERIFY(p.y() > 0.1);
        // And back
        for (double x : {0.0, 123.0, 640.0, 1279.0})
            for (double y : {0.0, 77.0, 400.0}) {
                const QPointF uv = viewToFrame(x, y, 1280, 400, 16.0 / 9.0);
                const QPointF back = frameToView(uv.x(), uv.y(), 1280, 400, 16.0 / 9.0);
                QVERIFY(std::abs(back.x() - x) < 1e-9 && std::abs(back.y() - y) < 1e-9);
            }
    }

    void lensDistortionInverts()
    {
        for (double k1 : {-0.3, -0.1, 0.0, 0.05, 0.2})
            for (double x : {-0.8, -0.3, 0.0, 0.4, 0.9})
                for (double y : {-0.5, 0.0, 0.45}) {
                    const QPointF d = distort(x, y, k1);
                    const QPointF u = undistort(d.x(), d.y(), k1);
                    QVERIFY2(std::abs(u.x() - x) < 1e-9 && std::abs(u.y() - y) < 1e-9, qPrintable(QString::number(k1)));
                }
    }

    void nadirCamera()
    {
        // Straight down from 100 m over flat ground at 0, heading north, 90° across
        CameraModel cam;
        cam.mountPitchDeg = -90;
        cam.hfovDeg = 90;
        const CameraPose pose{kLat, kLon, 100, 0, 0, 0};
        const double aspect = 16.0 / 9.0;
        auto at = [&](double u, double v) {
            const auto h = intersect(pose, rayNed(cam, pose, u, v, aspect), flat(0), 5000);
            if (!h) qFatal("no hit");
            return *h;
        };
        GroundHit h = at(0.5, 0.5);
        QVERIFY(std::abs(north(h)) < 0.01 && std::abs(east(h)) < 0.01);
        QVERIFY(std::abs(h.range - 100) < 0.01);
        QVERIFY(std::abs(h.depressionDeg - 90) < 0.01);
        // The right edge is 45° to the right: 100 m east
        h = at(1, 0.5);
        QVERIFY2(std::abs(east(h) - 100) < 0.05, qPrintable(QString::number(east(h))));
        QVERIFY(std::abs(north(h)) < 0.05);
        // The top of the picture is towards the nose: tan(v/2) = tan(45°) / aspect
        h = at(0.5, 0);
        QVERIFY2(std::abs(north(h) - 100 * 9.0 / 16.0) < 0.05, qPrintable(QString::number(north(h))));
        // Heading east: the top of the picture is east
        const CameraPose east90{kLat, kLon, 100, 0, 0, 90 * kDeg};
        const auto he = intersect(east90, rayNed(cam, east90, 0.5, 0, aspect), flat(0), 5000);
        QVERIFY(he && std::abs(east(*he) - 100 * 9.0 / 16.0) < 0.05 && std::abs(north(*he)) < 0.05);
    }

    // AR: the 3D view's own matrices put a point where CameraGeo projects it, for a camera on
    // a gimbal or fixed askew, in views wider and narrower than the frame
    void arViewMatchesTheCamera()
    {
        for (const bool gimbal : {true, false})
            for (const double frameAspect : {4.0 / 3, 16.0 / 9})
                for (const double viewAspect : {0.8, 1.5, 1.9, 2.4}) {
                    CameraModel cam;
                    cam.hfovDeg = gimbal ? 25 : 81;
                    if (!gimbal) { cam.mountPitchDeg = -24; cam.mountYawDeg = 12; cam.mountRollDeg = 2; }
                    const CameraPose pose{kLat, kLon, 300, 6 * kDeg, -14 * kDeg, 155 * kDeg};
                    CameraLook look;
                    look.lat = pose.lat; look.lon = pose.lon; look.alt = pose.alt;
                    look.roll = pose.roll; look.pitch = pose.pitch; look.yaw = pose.yaw;
                    look.mountRoll = cam.mountRollDeg * kDeg; look.mountPitch = cam.mountPitchDeg * kDeg; look.mountYaw = cam.mountYawDeg * kDeg;
                    look.hfovDeg = cam.hfovDeg;
                    look.aspect = frameAspect;

                    QMatrix4x4 world, proj;
                    world.translate(0, float(pose.alt), 0);
                    world *= look.orientation();
                    const double h = 1000, w = h * viewAspect;
                    proj.perspective(float(look.viewFovDeg(viewAspect)), float(viewAspect), 1.f, 300000.f);
                    const QMatrix4x4 vp = proj * world.inverted();
                    for (double u : {0.2, 0.5, 0.7})
                        for (double v : {0.35, 0.5, 0.8}) {
                            const auto hit = intersect(pose, rayNed(cam, pose, u, v, frameAspect), flat(0), 3000);
                            if (!hit) continue;
                            const double n = (hit->lat - kLat) * kMetersPerDegLat, e = (hit->lon - kLon) * kMetersPerDegLat * std::cos(kLat * kDeg);
                            const QVector4D c = vp * QVector4D(float(e), float(hit->alt), float(-n), 1);
                            QVERIFY(c.w() > 0);
                            const QPointF drawn((c.x() / c.w() + 1) / 2 * w, (1 - c.y() / c.w()) / 2 * h);
                            const QPointF picture = frameToView(u, v, w, h, frameAspect);
                            // The 3D view is flat, CameraGeo lets the ground fall away: under a metre at 3 km
                            const double off = std::hypot(drawn.x() - picture.x(), drawn.y() - picture.y());
                            QVERIFY2(off < 1.5, qPrintable(u"%1 px at %2,%3 view %4"_s.arg(off).arg(u).arg(v).arg(viewAspect)));
                        }
                }
    }

    void outlineOfTheFrame()
    {
        // Straight down from 100 m, 90 degrees wide, 2:1: 200 m by 100
        CameraModel cam;
        cam.hfovDeg = 90;
        CameraPose pose{kLat, kLon, 600, 0, -90 * kDeg, 0};
        FrameOutline o = frameOutline(cam, pose, 2, flat(500), 3000);
        QVERIFY(o.closed && o.centre);
        double n0 = 1e9, n1 = -1e9, e0 = 1e9, e1 = -1e9;
        for (const auto &p : o.points) {
            n0 = std::min(n0, (p.lat - kLat) * kMetersPerDegLat);
            n1 = std::max(n1, (p.lat - kLat) * kMetersPerDegLat);
            e0 = std::min(e0, (p.lon - kLon) * metersPerLon());
            e1 = std::max(e1, (p.lon - kLon) * metersPerLon());
        }
        QVERIFY2(std::abs(e1 - 100) < 1 && std::abs(e0 + 100) < 1 && std::abs(n1 - 50) < 1 && std::abs(n0 + 50) < 1,
                 qPrintable(QStringLiteral("%1 %2 %3 %4").arg(n0).arg(n1).arg(e0).arg(e1)));
        QCOMPARE(o.points.front().joined, false);
        QVERIFY(std::abs(o.points.front().lat - o.points.back().lat) < 1e-7);   // back where it began

        // 30 degrees down, 40 high: all on the ground, the far side wider than the near one
        pose.pitch = -30 * kDeg;
        cam.hfovDeg = 60;
        o = frameOutline(cam, pose, 16.0 / 9.0, flat(500), 3000);
        QVERIFY(o.closed);
        QVERIFY(std::abs((o.centre->lat - kLat) * kMetersPerDegLat - 100 / std::tan(30 * kDeg)) < 2);

        // 10 degrees down: the top of the picture is in the sky. Open, and cut where the ground ends
        pose.pitch = -10 * kDeg;
        o = frameOutline(cam, pose, 16.0 / 9.0, flat(500), 3000);
        QVERIFY(!o.closed && !o.points.empty());
        double far = 0;
        int gaps = 0;
        for (const auto &p : o.points) {
            far = std::max(far, std::hypot((p.lat - kLat) * kMetersPerDegLat, (p.lon - kLon) * metersPerLon()));
            gaps += !p.joined;
        }
        QVERIFY2(far > 2300 && far < 3001, qPrintable(QString::number(far)));
        QCOMPARE(gaps, 1);   // one line, from where the border comes down to where it goes up again

        // Up at the sky: nothing, and why
        pose.pitch = 40 * kDeg;
        o = frameOutline(cam, pose, 16.0 / 9.0, flat(500), 3000);
        QVERIFY(o.points.empty() && o.miss == Miss::NoGround);
        o = frameOutline(cam, pose, 16.0 / 9.0, [](double, double) { return std::optional<double>(); }, 3000);
        QVERIFY(o.points.empty() && o.miss == Miss::NoData);
    }

    void tiltedCameraAndAttitude()
    {
        // 45° down, heading east, level: the centre 100 m east of a camera 100 m up
        CameraModel cam;
        cam.mountPitchDeg = -45;
        CameraPose pose{kLat, kLon, 100, 0, 0, 90 * kDeg};
        auto h = intersect(pose, rayNed(cam, pose, 0.5, 0.5, 16.0 / 9.0), flat(0), 5000);
        QVERIFY(h && std::abs(east(*h) - 100) < 0.05 && std::abs(north(*h)) < 0.05);
        // The nose 15° down with the camera 30° down on it: 45° all the same
        cam.mountPitchDeg = -30;
        pose.pitch = -15 * kDeg;
        h = intersect(pose, rayNed(cam, pose, 0.5, 0.5, 16.0 / 9.0), flat(0), 5000);
        QVERIFY(h && std::abs(east(*h) - 100) < 0.05);
        // Camera panned 90° right, heading north, the wing 45° down on that side: straight down
        cam.mountPitchDeg = 0;
        cam.mountYawDeg = 90;
        const CameraPose rolled{kLat, kLon, 100, 45 * kDeg, 0, 0};
        h = intersect(rolled, rayNed(cam, rolled, 0.5, 0.5, 16.0 / 9.0), flat(0), 5000);
        QVERIFY2(h && std::abs(east(*h) - 100) < 0.05 && std::abs(north(*h)) < 0.05, h ? qPrintable(QString::number(east(*h))) : "none");
    }

    void slopedTerrain()
    {
        // Ground rising eastward 1 in 2, camera 200 m up looking east 30° down:
        // 200 - s tan 30° = s / 2, so s = 200 / (tan 30° + 0.5)
        CameraModel cam;
        cam.mountPitchDeg = -30;
        const CameraPose pose{kLat, kLon, 200, 0, 0, 90 * kDeg};
        const ElevationFn slope = [](double, double lon) { return std::optional<double>(0.5 * (lon - kLon) * metersPerLon()); };
        const auto h = intersect(pose, rayNed(cam, pose, 0.5, 0.5, 1.5), slope, 5000);
        const double s = 200 / (std::tan(30 * kDeg) + 0.5);
        QVERIFY2(h && std::abs(east(*h) - s) < 0.1, h ? qPrintable(QString::number(east(*h))) : "none");
        QVERIFY(std::abs(h->alt - s / 2) < 0.1);
        // A ridge 20 m high and 30 m wide at 300 m stops a ray that would land behind it
        CameraModel low;
        low.mountPitchDeg = -10;
        const CameraPose p2{kLat, kLon, 60, 0, 0, 90 * kDeg};
        const ElevationFn ridge = [](double, double lon) {
            const double x = (lon - kLon) * metersPerLon();
            return std::optional<double>(x > 300 && x < 330 ? 20.0 : 0.0);
        };
        const auto r = intersect(p2, rayNed(low, p2, 0.5, 0.5, 1.5), ridge, 5000);
        // Without the ridge: 60 / tan 10° = 340 m; at 300 m the ray is at 60 - 52.9 = 7.1 m < 20
        QVERIFY2(r && std::abs(east(*r) - 300) < 1.5, r ? qPrintable(QString::number(east(*r))) : "none");
    }

    void misses()
    {
        CameraModel cam;
        cam.mountPitchDeg = 10;   // above the horizon
        const CameraPose pose{kLat, kLon, 100, 0, 0, 0};
        Miss miss = Miss::None;
        QVERIFY(!intersect(pose, rayNed(cam, pose, 0.5, 0.5, 1.5), flat(0), 5000, &miss));
        QCOMPARE(miss, Miss::NoGround);
        cam.mountPitchDeg = -45;
        const ElevationFn none = [](double, double) { return std::optional<double>(); };
        QVERIFY(!intersect(pose, rayNed(cam, pose, 0.5, 0.5, 1.5), none, 5000, &miss));
        QCOMPARE(miss, Miss::NoData);
        // Past the range
        cam.mountPitchDeg = -1;
        QVERIFY(!intersect(pose, rayNed(cam, pose, 0.5, 0.5, 1.5), flat(0), 3000, &miss));
        QCOMPARE(miss, Miss::NoGround);
        QVERIFY(!locate(cam, pose, 1.2, 0.5, 1.5, flat(0), 5000, 1, 10, &miss));
        QCOMPARE(miss, Miss::BadInput);
        // A camera under the elevation data looks from just above it
        cam.mountPitchDeg = -90;
        const auto h = intersect(CameraPose{kLat, kLon, 90, 0, 0, 0}, rayNed(cam, pose, 0.5, 0.5, 1.5), flat(100), 5000, &miss);
        QVERIFY(h && std::abs(h->alt - 100) < 1e-6 && h->range < 1);
    }

    void projectionInvertsLocation()
    {
        // Any mount, lens, attitude and pixel: the ground point projects back onto the pixel
        std::mt19937 rng(7);
        std::uniform_real_distribution<double> U(0, 1);
        int hits = 0;
        for (int i = 0; i < 400; ++i) {
            CameraModel cam;
            cam.mountPitchDeg = -90 + 80 * U(rng);
            cam.mountYawDeg = -60 + 120 * U(rng);
            cam.mountRollDeg = -10 + 20 * U(rng);
            // Lenses whose corners stay inside the fold of the distortion
            cam.hfovDeg = 20 + 80 * U(rng);
            cam.k1 = -0.05 + 0.15 * U(rng);
            const CameraPose pose{kLat + 0.01 * U(rng), kLon + 0.01 * U(rng), 300 + 500 * U(rng),
                                  (-30 + 60 * U(rng)) * kDeg, (-20 + 30 * U(rng)) * kDeg, (360 * U(rng)) * kDeg};
            const double u = U(rng), v = U(rng), aspect = U(rng) > 0.5 ? 16.0 / 9.0 : 4.0 / 3.0;
            const ElevationFn hills = [](double lat, double lon) {
                return std::optional<double>(80 * std::sin(lat * 900) * std::cos(lon * 700) + 120);
            };
            const auto h = intersect(pose, rayNed(cam, pose, u, v, aspect), hills, 20000);
            if (!h) continue;
            ++hits;
            const auto uv = project(cam, pose, aspect, h->lat, h->lon, h->alt);
            QVERIFY(uv);
            QVERIFY2(std::abs(uv->x() - u) < 1e-5 && std::abs(uv->y() - v) < 1e-5,
                     qPrintable(QStringLiteral("%1 %2 -> %3 %4").arg(u).arg(v).arg(uv->x()).arg(uv->y())));
        }
        QVERIFY(hits > 250);
        // Behind the camera: nothing
        CameraModel cam;
        const CameraPose pose{kLat, kLon, 100, 0, 0, 0};
        QVERIFY(!project(cam, pose, 1.5, kLat - 0.01, kLon, 0));
    }

    void errorRadius()
    {
        // Nadir from 100 m, 1° of attitude: 100 tan 1°
        CameraModel cam;
        cam.mountPitchDeg = -90;
        const CameraPose pose{kLat, kLon, 100, 0, 0, 0};
        auto f = locate(cam, pose, 0.5, 0.5, 1.5, flat(0), 5000, 1, 0);
        QVERIFY(f && std::abs(f->errorM - 100 * std::tan(1 * kDeg)) < 0.05);
        // 45° down: the tilt moves the point along the ground most, 100 / tan 44° - 100
        cam.mountPitchDeg = -45;
        f = locate(cam, pose, 0.5, 0.5, 1.5, flat(0), 5000, 1, 0);
        const double tilt = 100 / std::tan(44 * kDeg) - 100;
        QVERIFY2(f && std::abs(f->errorM - tilt) < 0.05, f ? qPrintable(QString::number(f->errorM)) : "none");
        // The terrain's 10 m at 45°: 10 m along the ground, added in quadrature
        f = locate(cam, pose, 0.5, 0.5, 1.5, flat(0), 5000, 1, 10);
        QVERIFY(f && std::abs(f->errorM - std::hypot(tilt, 10.0)) < 0.1);
        // Near the horizon the tilt up finds no ground: unbounded
        cam.mountPitchDeg = -0.5;
        f = locate(cam, pose, 0.5, 0.5, 1.5, flat(0), 20000, 1, 0);
        QVERIFY(f && std::isinf(f->errorM));
    }

    void poseHistoryInterpolates()
    {
        PoseHistory h;
        QVERIFY(!h.at(1000));
        h.addAttitude(1000, 0, 0, 179 * kDeg);
        QVERIFY(!h.at(1000));   // no position yet
        h.addPosition(1000, 46.0, 11.0, 100);
        h.addAttitude(1100, 0.2, 0.1, -179 * kDeg);
        h.addPosition(1200, 46.002, 11.0, 120);
        // Half way: the yaw through 180°, not through 0
        auto p = h.at(1050);
        QVERIFY(p);
        QVERIFY2(std::abs(std::abs(p->yaw) - kPi) < 1e-9, qPrintable(QString::number(p->yaw)));
        QVERIFY(std::abs(p->roll - 0.1) < 1e-12 && std::abs(p->pitch - 0.05) < 1e-12);
        QVERIFY(std::abs(p->lat - 46.0005) < 1e-12 && std::abs(p->alt - 105) < 1e-9);   // a quarter of 1000..1200
        // Before the history: the oldest; a little after it: the newest; too far after: nothing
        p = h.at(500);
        QVERIFY(p && p->alt == 100);
        p = h.at(1200 + 1000);
        QVERIFY(p && p->alt == 120 && std::abs(p->roll - 0.2) < 1e-12);
        QVERIFY(!h.at(1200 + PoseHistory::kMaxAheadMs + 1));
        // The clock going back (a replay started again) starts the history again
        h.addPosition(100, 45.0, 10.0, 50);
        p = h.at(100);
        QVERIFY(p && p->lat == 45.0);
        // Rates over the last two seconds
        PoseHistory r;
        for (int i = 0; i < 100; ++i) r.addAttitude(10000 + i * 40, 0, 0, 0);   // 25 Hz
        for (int i = 0; i < 20; ++i) r.addPosition(10000 + i * 200, 0, 0, 0);   // 5 Hz
        double att = 0, pos = 0;
        r.rates(10000 + 99 * 40, att, pos);
        QVERIFY2(std::abs(att - 25) <= 0.5 && std::abs(pos - 5) <= 0.5, qPrintable(QStringLiteral("%1 %2").arg(att).arg(pos)));
    }

    void poseHistoryKeepsTheGimbal()
    {
        PoseHistory h;
        h.addAttitude(1000, 0, 0, 0);
        h.addPosition(1000, 46, 11, 100);
        QVERIFY(h.at(1000) && !h.at(1000)->hasGimbal);
        h.addGimbal(1000, 0, -0.4, 179 * kDeg);
        h.addGimbal(1100, 0, -0.6, -179 * kDeg);
        auto p = h.at(1050);
        QVERIFY(p && p->hasGimbal);
        QVERIFY(std::abs(p->gimbalPitch + 0.5) < 1e-12 && std::abs(std::abs(p->gimbalYaw) - kPi) < 1e-9);
        // The gimbal no longer heard, the vehicle still is: not an old direction
        const std::int64_t later = 1100 + PoseHistory::kMaxAheadMs + 500;
        h.addAttitude(later, 0, 0, 0);
        h.addPosition(later, 46, 11, 100);
        p = h.at(later);
        QVERIFY(p && !p->hasGimbal);
        // Another vehicle selected: all of it goes
        h.clear();
        QVERIFY(!h.at(later));
    }
};

QTEST_GUILESS_MAIN(TestCameraGeo)
#include "tst_camerageo.moc"
