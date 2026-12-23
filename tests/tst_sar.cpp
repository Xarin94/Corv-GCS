// tst_sar - SAR SURVEY: the ground resolution of SarCoverage against what trigonometry gives on
// a flat ground, a slope and an oblique view, what a ridge hides, what the map keeps, and the
// cells sarOverlay hands to the 3D view.
#include "scene/SarOverlay.h"
#include "video/SarCoverage.h"

#include <QElapsedTimer>
#include <QTest>
#include <cmath>

using namespace corv;

namespace {
constexpr double kLat = 46.0, kLon = 11.0, kRad = M_PI / 180, kPerLat = 111320.0;
const double kPerLon = kPerLat * std::cos(kLat * kRad);
double lat(double north) { return kLat + north / kPerLat; }
double lon(double east) { return kLon + east / kPerLon; }

std::optional<double> flat(double, double) { return 100.0; }

/// The camera `height` over 100 m, its axis `tilt` degrees under the horizon towards `yaw`.
SarCoverage::Look lookAt(double height, double tilt, double yaw = 0, double north = 0, double east = 0)
{
    SarCoverage::Look l;
    l.camera.hfovDeg = 60;
    l.pose = {lat(north), lon(east), 100 + height, 0, -tilt * kRad, yaw * kRad};
    l.aspect = 16.0 / 9.0;
    l.widthPx = 1920;
    return l;
}
bool close(double a, double b, double part) { return std::abs(a - b) <= part * std::abs(b); }
} // namespace

#define NEAR(a, b, part) QVERIFY2(close(a, b, part), qPrintable(QStringLiteral("%1 against %2").arg(a).arg(b)))

class TestSar : public QObject
{
    Q_OBJECT
private slots:
    void straightDown()
    {
        SarCoverage m;
        const auto r = m.look(lookAt(100, 90), flat);
        QVERIFY(r.outcome == SarCoverage::Outcome::Ok);
        const double wide = 2 * 100 * std::tan(30 * kRad), px = wide / 1920;   // 6.0 cm
        NEAR(r.centreGsdM, px, 0.01);
        // The whole picture at the same resolution, and nothing out of it
        NEAR(m.checkedM2(px * 1.03), wide * wide * 9 / 16, 0.05);
        NEAR(m.checkedM2(1), wide * wide * 9 / 16, 0.05);
        QCOMPARE(m.checkedM2(px * 0.97), 0.0);
        QVERIFY(m.at(lat(20), lon(50)));
        QVERIFY(!m.at(lat(20), lon(64)));   // half the width is 57.7 m
        QVERIFY(!m.at(lat(40), lon(0)));    // half the height 32.5 m
        NEAR(*m.at(lat(0), lon(0)), px, 0.03);
    }

    // Looking ahead: a pixel is stretched along the ground by the sine of the angle it is seen at
    void oblique()
    {
        SarCoverage m;
        const auto r = m.look(lookAt(100, 30, 90), flat);   // towards the east
        const double ifov = 2 * std::tan(30 * kRad) / 1920;
        NEAR(r.centreGsdM, 200 * ifov / std::sin(30 * kRad), 0.01);
        QVERIFY(r.finestGsdM > 0 && r.finestGsdM < r.centreGsdM / 2);   // its near edge
        const auto near = m.at(lat(0), lon(120)), middle = m.at(lat(0), lon(173.2)), far = m.at(lat(0), lon(250));
        QVERIFY(near && middle && far && *near < *middle && *middle < *far);
        NEAR(*middle, r.centreGsdM, 0.04);
        QVERIFY(!m.at(lat(0), lon(-50)));
        QVERIFY(!m.at(lat(150), lon(0)));
        // The far part is seen too, but does not count at the resolution of the near one
        QVERIFY(m.checkedM2(*near) < 0.5 * m.checkedM2(*far));
    }

    void zoomAndPictureWidth()
    {
        SarCoverage wide, tele, fine;
        auto l = lookAt(300, 90);
        wide.look(l, flat);
        l.camera.hfovDeg = 20;
        tele.look(l, flat);
        l = lookAt(300, 90);
        l.widthPx = 3840;
        fine.look(l, flat);
        NEAR(*tele.at(kLat, kLon) / *wide.at(kLat, kLon), std::tan(10 * kRad) / std::tan(30 * kRad), 0.03);
        NEAR(*fine.at(kLat, kLon) / *wide.at(kLat, kLon), 0.5, 0.02);
    }

    // A slope that faces the camera is seen square on; the same one from above, stretched
    void slope()
    {
        const auto hill = [](double la, double) -> std::optional<double> { return 100 + (la - kLat) * kPerLat; };   // 45 degrees up to the north
        SarCoverage facing, above;
        // 100 m over the ground at the middle of the picture, 100 m before it, looking north and 45 degrees down
        auto l = lookAt(100, 45, 0, -100);
        const auto f = facing.look(l, hill);
        const double ifov = 2 * std::tan(30 * kRad) / 1920;
        NEAR(f.centreGsdM, std::hypot(100, 100) * ifov, 0.02);
        const auto a = above.look(lookAt(100, 90), hill);
        NEAR(a.centreGsdM, 100 * ifov / std::cos(45 * kRad), 0.02);
    }

    void behindARidge()
    {
        // A wall of ground 60 m high, 60 m thick, 300 m to the north
        const auto ridge = [](double la, double) -> std::optional<double> {
            const double n = (la - kLat) * kPerLat;
            return std::abs(n - 300) < 30 ? 160.0 : 100.0;
        };
        SarCoverage m;
        auto l = lookAt(80, 12);
        l.widthPx = 3840;   // at that angle 1920 would show a pixel over a metre: never kept
        m.look(l, ridge);
        QVERIFY(m.at(lat(220), kLon));
        QVERIFY(!m.at(lat(420), kLon));    // 20 m under the line over the crest at that distance
        SarCoverage open;
        open.look(l, flat);
        QVERIFY(open.at(lat(420), kLon));
    }

    // The map keeps the best of what was seen; another minimum needs no second look
    void keepsTheBest()
    {
        SarCoverage m;
        m.look(lookAt(200, 90), flat);
        const double high = *m.at(kLat, kLon);
        QVERIFY(!m.takeChanged().empty());
        m.look(lookAt(50, 90), flat);
        const double low = *m.at(kLat, kLon);
        NEAR(low, high / 4, 0.04);
        QVERIFY(!m.takeChanged().empty());
        m.look(lookAt(200, 90), flat);
        QCOMPARE(*m.at(kLat, kLon), low);
        QVERIFY(m.takeChanged().empty());         // nothing got better
        QVERIFY(m.checkedM2(low * 1.05) < m.checkedM2(high * 1.05) / 10);
        QCOMPARE(int(m.takeChanged(true).size()), m.tiles());
        m.reset();
        QCOMPARE(m.checkedM2(1), 0.0);
        QVERIFY(!m.at(kLat, kLon));
    }

    void whenNothingCounts()
    {
        SarCoverage m;
        using O = SarCoverage::Outcome;
        QVERIFY(m.look(lookAt(100, 90), [](double, double) { return std::optional<double>(); }).outcome == O::NoData);
        QVERIFY(m.look(lookAt(1, 20), flat).outcome == O::OnGround);
        QVERIFY(m.look(lookAt(100, -20), flat).outcome == O::NoGround);   // the sky
        QCOMPARE(m.tiles(), 0);
        // So high that a pixel is over a metre
        QVERIFY(m.look(lookAt(2500, 90), flat).outcome == O::NoGround);
    }

    void distortedLens()
    {
        // A barrel lens shows more ground than the straight one of the same focal length
        SarCoverage straight, barrel;
        auto l = lookAt(100, 90);
        straight.look(l, flat);
        l.camera.k1 = -0.2;
        barrel.look(l, flat);
        QVERIFY(barrel.checkedM2(1) > 1.05 * straight.checkedM2(1));
        QVERIFY(barrel.at(lat(0), lon(60)) && !straight.at(lat(0), lon(60)));
    }

    // Along a lane the strips join, and what one look costs
    void lane()
    {
        SarCoverage m;
        QElapsedTimer t;
        t.start();
        for (int i = 0; i < 100; ++i) m.look(lookAt(100, 90, 0, i * 10), flat);
        const double ms = t.nsecsElapsed() / 1e6 / 100;
        const double wide = 2 * 100 * std::tan(30 * kRad);
        NEAR(m.checkedM2(0.065), wide * (990 + wide * 9 / 16), 0.03);
        for (double n = 0; n < 990; n += 4) QVERIFY(m.at(lat(n), lon(40)));
        qInfo("one look straight down from 100 m: %.2f ms", ms);
        // The worst: a narrow picture far ahead, over kilometres
        SarCoverage wideOpen;
        auto l = lookAt(300, 8);
        l.widthPx = 3840;
        t.restart();
        const auto r = wideOpen.look(l, flat);
        qInfo("the first look to the horizon from 300 m: %.0f ms, %d cells", t.nsecsElapsed() / 1e6, r.seen);
        t.restart();
        wideOpen.look(l, flat);
        qInfo("... the next: %.0f ms", t.nsecsElapsed() / 1e6);
    }

    void overlay()
    {
        namespace o = sarOverlay;
        o::clear();
        const int g = o::state().generation;
        o::start({kLat, kLon, kPerLon});
        QVERIFY(o::state().generation != g);
        const std::uint64_t s0 = o::state().serial;
        auto p = std::make_shared<o::Patch>();
        p->tx = 3;
        p->ty = -2;
        p->px.fill(0);
        p->px[5] = 255;
        o::put({p});
        QCOMPARE(int(o::read(s0, 0, -4, 8).size()), 1);
        QVERIFY(o::read(s0, 4, -4, 8).empty());                    // out of the window
        QVERIFY(o::read(o::state().serial, 0, -4, 8).empty());     // nothing newer
        o::put({p});
        QCOMPARE(int(o::read(0, 0, -4, 8).size()), 1);             // the same tile, once
        o::clear();
        QVERIFY(o::read(0, 0, -4, 8).empty());
    }
};

QTEST_GUILESS_MAIN(TestSar)
#include "tst_sar.moc"
