// The EGM96 grid against the reference values of its makers, and the altitude references made of it.
#include "core/Geoid.h"
#include "vehicle/AltRef.h"

#include <QTest>
#include <cmath>

using namespace corv;

class TstGeoid : public QObject
{
    Q_OBJECT
private slots:
    void reference()
    {
        // OUTPUT.DAT of the NGA interpolation program (spline there, bilinear here)
        const double pts[][3] = {{38.6281550, 269.7791550, -31.628}, {-14.6212170, 305.0211140, -2.969}, {46.8743190, 102.4487290, -43.575},
                                 {-23.6174460, 133.8747120, 15.871}, {38.6254730, 359.9995, 50.066}, {-.4667440, .0023, 17.329}};
        for (const auto &p : pts) {
            const double n = geoid::undulation(p[0], p[1]);
            QVERIFY2(std::abs(n - p[2]) < 0.1, qPrintable(QString::number(n)));
            QCOMPARE(geoid::undulation(p[0], p[1] - 360), n);   // west longitudes are the same place
        }
        QVERIFY(std::abs(geoid::undulation(90, 0) - 13.606) < 0.02);
        QVERIFY(std::abs(geoid::undulation(-90, 77) + 29.534) < 0.02);
        QVERIFY(std::isnan(geoid::undulation(qQNaN(), 0)));
    }

    void references()
    {
        VehicleState s;
        s.lat = 45.05;
        s.lon = 9.70;
        s.rawAlt = 200;
        const double n = geoid::undulation(s.lat, s.lon);
        // The model while the receiver says nothing
        QCOMPARE(altref::shift(s, altref::Ellipsoid, false, std::nullopt).value(), n);
        // Its own separation when it can be, not when it cannot (MSL and ellipsoid the same)
        s.gpsSeparation = n + 2;
        QCOMPARE(altref::shift(s, altref::Ellipsoid, false, std::nullopt).value(), n + 2);
        s.gpsSeparation = 0;
        QCOMPARE(altref::shift(s, altref::Ellipsoid, false, std::nullopt).value(), n);
        // Home, with and without the vehicle on ellipsoid heights
        QVERIFY(!altref::shift(s, altref::Home, false, std::nullopt));
        s.homeAlt = 150;
        QCOMPARE(altref::msl(s, false) + altref::shift(s, altref::Home, false, std::nullopt).value(), 50.0);
        QCOMPARE(altref::msl(s, true) + altref::shift(s, altref::Home, true, std::nullopt).value(), 50.0);
        // On ellipsoid heights the vehicle's 200 m are HAE, mean sea level is n under
        QCOMPARE(altref::msl(s, true), 200 - n);
        QCOMPARE(altref::msl(s, true) + altref::shift(s, altref::Ellipsoid, true, std::nullopt).value(), 200.0);
        // Terrain: under sea level too
        QVERIFY(!altref::shift(s, altref::Terrain, false, std::nullopt));
        QCOMPARE(altref::msl(s, false) + altref::shift(s, altref::Terrain, false, -3.0).value(), 203.0);
        s.relativeMode = true;
        QVERIFY(!altref::shift(s, altref::Ellipsoid, false, std::nullopt));
        QCOMPARE(altref::msl(s, true), 200.0);
    }
};

QTEST_GUILESS_MAIN(TstGeoid)
#include "tst_geoid.moc"
