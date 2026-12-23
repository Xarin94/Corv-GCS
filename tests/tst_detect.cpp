// People and vehicles: the tiles and the joining of boxes, the contacts on the ground, and,
// with CORV_DETECT_MODELS (a folder of networks) and CORV_DETECT_IMAGE, a real picture.
#include "core/Geo.h"
#include "detect/ContactTracker.h"
#include "detect/ObjectDetector.h"
#include "detect/ScreenGraphics.h"

#include <QElapsedTimer>
#include <QImage>
#include <QtTest>
#include <cmath>

using namespace corv;
using namespace Qt::StringLiterals;

namespace {
constexpr double kLat = 45, kLon = 10;

ContactFix fix(double n, double e, bool person = true, double err = 5)
{
    return {kLat + n / kMetersPerDegLat, kLon + e / (kMetersPerDegLat * std::cos(kLat * kDeg)), 100, err, person, 0.6};
}
double north(const Contact &c) { return (c.lat - kLat) * kMetersPerDegLat; }
double east(const Contact &c) { return (c.lon - kLon) * kMetersPerDegLat * std::cos(kLat * kDeg); }

VideoFrame frameOf(const QImage &image)
{
    const QImage im = image.convertToFormat(QImage::Format_RGB888);
    VideoFrame f;
    f.width = im.width() & ~1;
    f.height = im.height() & ~1;
    f.chromaWidth = f.width / 2;
    f.chromaHeight = f.height / 2;
    f.fullRange = f.bt709 = true;
    f.interleaved = true;
    f.y.resize(qsizetype(f.width) * f.height);
    f.u.resize(qsizetype(f.width) * f.chromaHeight);
    const auto byte = [](double v) { return char(static_cast<unsigned char>(std::clamp<long>(std::lround(v), 0, 255))); };
    for (int y = 0; y < f.height; ++y)
        for (int x = 0; x < f.width; ++x) {
            const uchar *p = im.constScanLine(y) + 3 * x;
            const double l = 0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2];
            f.y[qsizetype(y) * f.width + x] = byte(l);
            if (x % 2 == 0 && y % 2 == 0) {
                f.u[qsizetype(y / 2) * f.width + x] = byte((p[2] - l) / 1.8556 + 128);
                f.u[qsizetype(y / 2) * f.width + x + 1] = byte((p[0] - l) / 1.5748 + 128);
            }
        }
    return f;
}
} // namespace

class TestDetect : public QObject
{
    Q_OBJECT
private slots:
    void tiles()
    {
        QCOMPARE(tileStarts(640, 896, 96), std::vector<int>({0}));
        QCOMPARE(tileStarts(1440, 896, 96), std::vector<int>({0, 544}));
        const auto wide = tileStarts(1920, 896, 96);
        QCOMPARE(wide.size(), std::size_t(3));
        QCOMPARE(wide.back(), 1920 - 896);
        for (std::size_t i = 1; i < wide.size(); ++i) QVERIFY(wide[i - 1] + 896 - wide[i] >= 96);
    }

    void joinsBoxesCutByTiles()
    {
        // A car whole in one tile and cut in the next, a person in front of it
        const auto out = mergeDetections({{100, 100, 200, 150, 0.8, false, u"car"_s}, {100, 100, 140, 150, 0.5, false, u"car"_s},
                                          {110, 90, 125, 150, 0.6, true, u"person"_s}}, 0.5);
        QCOMPARE(out.size(), std::size_t(2));
        QCOMPARE(out[0].x2, 200.0);
        QVERIFY(out[1].person);
    }

    void classes()
    {
        QCOMPARE(detectionCategory(u"pedestrian"_s), 1);
        QCOMPARE(detectionCategory(u"truck"_s), 2);
        QCOMPARE(detectionCategory(u"dog"_s), 0);
    }

    void confirmedAfterThreeSights()
    {
        ContactTracker k;
        k.update(1000, {fix(0, 0)});
        k.update(1200, {fix(0.5, 0)});
        QVERIFY(k.contacts().empty());
        k.update(1400, {fix(0, 0.5), fix(100, 0)});   // one more, seen once
        QCOMPARE(k.contacts().size(), std::size_t(1));
        QCOMPARE(k.contacts()[0].id, 1);
        k.update(4000, {});
        QCOMPARE(k.contacts().size(), std::size_t(1));
        QCOMPARE(k.contacts()[0].seenMs, 1400);       // stays where it was last seen
        k.update(1400 + ContactTracker::kKeepMs + 1, {});
        QVERIFY(k.contacts().empty());
    }

    void followsAndKeepsApart()
    {
        // A person standing, one walking by at 1.5 m/s 20 m away, a car beside the first
        ContactTracker k;
        for (int i = 0; i <= 50; ++i) {
            const double t = i * 0.2, wobble = i % 2 ? 0.6 : -0.6;
            k.update(1000 + i * 200, {fix(wobble, 0), fix(20, 1.5 * t + wobble), fix(0, 3 + wobble, false)});
        }
        const auto c = k.contacts();
        QCOMPARE(c.size(), std::size_t(3));
        int still = 0, walking = 0, vehicles = 0;
        for (const Contact &x : c) {
            if (!x.person) {
                ++vehicles;
            } else if (std::abs(north(x)) < 2) {
                ++still;
                QCOMPARE(x.ve, 0.0);
                QVERIFY(std::abs(east(x)) < 1);
            } else {
                ++walking;
                QVERIFY2(std::abs(x.ve - 1.5) < 0.3, qPrintable(QString::number(x.ve)));
                QVERIFY(std::abs(east(x) - 15) < 1.5);
            }
        }
        QCOMPARE(still, 1);
        QCOMPARE(walking, 1);
        QCOMPARE(vehicles, 1);
    }

    void speedOfAVehicle()
    {
        // 10 m/s north, seen six times a second with half a metre of noise
        ContactTracker k;
        for (int i = 0; i <= 18; ++i) {
            ContactFix f = fix(10 * i / 6.0 + (i % 3 - 1) * 0.5, (i % 2) * 0.5, false, 30);
            f.noiseM = 0.6;
            k.update(1000 + i * 1000 / 6, {f});
        }
        const auto c = k.contacts();
        QCOMPARE(c.size(), std::size_t(1));   // followed, though it moves 30 m
        QVERIFY2(std::abs(c[0].vn - 10) < 1, qPrintable(QString::number(c[0].vn)));
        QVERIFY(std::abs(c[0].ve) < 1);
    }

    void faintSightsKeepButDoNotMake()
    {
        ContactTracker k;
        ContactFix faint = fix(0, 0);
        faint.conf = 0.2;
        faint.sure = false;
        for (int i = 0; i < 10; ++i) k.update(1000 + i * 200, {faint});
        QVERIFY(k.contacts().empty());
        for (int i = 0; i < 4; ++i) k.update(4000 + i * 200, {fix(0, 0)});
        for (int i = 4; i < 12; ++i) k.update(4000 + i * 200, {faint});
        QCOMPARE(k.contacts().size(), std::size_t(1));
        QCOMPARE(k.contacts()[0].seenMs, 4000 + 11 * 200);
        // Far from where it is expected: not it
        ContactFix far = fix(40, 0);
        far.conf = 0.2;
        far.sure = false;
        k.update(7000, {far});
        QCOMPARE(k.contacts()[0].seenMs, 4000 + 11 * 200);
    }

    void notThereGoesSoon()
    {
        // Confirmed, then looked for in vain while its place is in the picture
        ContactTracker k;
        const auto seen = [](const Contact &) { return true; };
        for (int i = 0; i < 4; ++i) k.update(1000 + i * 400, {fix(0, 0, false)}, seen);
        QCOMPARE(k.contacts().size(), std::size_t(1));
        for (int i = 4; i < 4 + ContactTracker::kMissed; ++i) k.update(1000 + i * 400, {}, seen);
        QVERIFY(k.contacts().empty());
        // Out of the picture it stays
        for (int i = 0; i < 4; ++i) k.update(9000 + i * 400, {fix(0, 0, false)}, seen);
        for (int i = 4; i < 30; ++i) k.update(9000 + i * 400, {}, [](const Contact &) { return false; });
        QCOMPARE(k.contacts().size(), std::size_t(1));
        // Now and then is not there either: a roof that is a lorry one time in four
        k.clear();
        for (int i = 0; i < 24; ++i) k.update(60000 + i * 400, i % 4 ? std::vector<ContactFix>{} : std::vector<ContactFix>{fix(0, 0, false)}, seen);
        QVERIFY(k.contacts().empty());
    }

    void sizes()
    {
        // From the flight of 2026-12-19: a house for a lorry, a shed and a car for a car
        QVERIFY(!plausibleSize({0, 0, 0, 0, 0.65, false, u"truck"_s}, 18, 16));
        QVERIFY(plausibleSize({0, 0, 0, 0, 0.6, false, u"truck"_s}, 12, 4));
        QVERIFY(!plausibleSize({0, 0, 0, 0, 0.35, false, u"car"_s}, 9, 5.5));
        QVERIFY(plausibleSize({0, 0, 0, 0, 0.5, false, u"car"_s}, 4.6, 2.2));
        QVERIFY(!plausibleSize({0, 0, 0, 0, 0.5, true, u"person"_s}, 2, 5));
        QVERIFY(plausibleSize({0, 0, 0, 0, 0.5, true, u"person"_s}, 0.6, 1.7));
        QVERIFY(!sureDetection({0, 0, 0, 0, 0.4, false, u"bus"_s}));
        QVERIFY(sureDetection({0, 0, 0, 0, 0.4, false, u"car"_s}));
    }

    void sureOfADroneNetwork()
    {
        // Its one class of vehicles: 0.6, and 0.8 for what is as long as a lorry, or a shed
        const auto vehicle = [](double conf) { return Detection{0, 0, 0, 0, conf, false, u"vehicle"_s, sureConfidence(u"vehicle"_s, true)}; };
        QVERIFY(!sureDetection(vehicle(0.55), 4.5));
        QVERIFY(sureDetection(vehicle(0.62), 4.5));
        QVERIFY(!sureDetection(vehicle(0.7), 10));
        QVERIFY(sureDetection(vehicle(0.83), 15));
        QVERIFY(plausibleSize(vehicle(0.83), 15, 6.9));
        QVERIFY(!plausibleSize(vehicle(0.83), 34, 15));
        QVERIFY(!plausibleSize(vehicle(0.83), 14, 12));
        QCOMPARE(sureConfidence(u"person"_s, true), 0.5);
        QCOMPARE(sureConfidence(u"person"_s, false), 0.35);
        QCOMPARE(sureConfidence(u"car"_s, false), 0.35);
    }

    void graphicsOnThePicture()
    {
        // The ground goes by to the left, a twentieth of the picture from a look to the next:
        // lat is here the place along the picture
        double camera = 0;
        const auto toPicture = [&](const ScreenGraphics::Ground &g) -> std::optional<std::pair<double, double>> { return std::pair(g.lat - camera, g.alt); };
        const auto look = [&](ScreenGraphics &s, std::int64_t t, double u, double v) {
            return s.see(t, {u - 0.015, v - 0.02, u + 0.015, v}, 1.6, {u + camera, 0, v}, toPicture);
        };
        ScreenGraphics s;
        bool figures = false, parked = false, followed = false;
        for (int i = 0; i < 8; ++i, camera += 0.05) {
            figures = look(s, 1000 + i * 400, 0.9, 0.93);
            parked |= look(s, 1000 + i * 400, 0.95 - camera, 0.95);
            followed |= look(s, 1000 + i * 400, 0.5, 0.5);   // the camera follows a car in the middle
        }
        QVERIFY(figures);
        QVERIFY(!parked);
        QVERIFY(!followed);
        // Still known when the vehicle stands still, and only there
        QVERIFY(look(s, 60000, 0.9, 0.93));
        QVERIFY(!look(s, 60000, 0.9, 0.8));

        // Hovering, the position drifting slowly: a car parked near the edge is one
        s.clear();
        for (int i = 0; i < 400; ++i, camera += 0.001) QVERIFY(!look(s, 100000 + i * 400, 0.05, 0.5));
    }

    void foundAgainIsTheSame()
    {
        ContactTracker k;
        for (int i = 0; i < 5; ++i) k.update(1000 + i * 200, {fix(0, 0)});
        k.update(20000, {fix(5, 5)});
        QCOMPARE(k.contacts().size(), std::size_t(1));
        QCOMPARE(k.contacts()[0].id, 1);
    }

    void minConfidenceAndMultiFrameContinuity()
    {
        ContactTracker k;
        const auto inView = [](const Contact &) { return true; };

        // Below minimum display confidence: never shown even if marked sure
        ContactFix weak = fix(0, 0);
        weak.conf = 0.28;
        weak.sure = true;
        for (int i = 0; i < 6; ++i) k.update(1000 + i * 200, {weak}, inView);
        QVERIFY(k.contacts().empty());

        // Borderline confidence (0.36): needs 4 continuous frames (4 * 0.36 >= 1.35), not 3
        k.clear();
        ContactFix borderline = fix(10, 0);
        borderline.conf = 0.36;
        borderline.sure = true;
        for (int i = 0; i < 3; ++i) k.update(5000 + i * 200, {borderline}, inView);
        QVERIFY(k.contacts().empty());
        k.update(5600, {borderline}, inView);
        QCOMPARE(k.contacts().size(), std::size_t(1));
        QVERIFY(k.contacts()[0].conf >= ContactTracker::kMinShowConf);

        // Intermittent detections (hit, miss, miss, hit, miss, miss, hit) fail continuity ratio
        k.clear();
        ContactFix flicker = fix(20, 0);
        flicker.conf = 0.55;
        flicker.sure = true;
        for (int i = 0; i < 9; ++i)
            k.update(10000 + i * 200, (i % 3 == 0) ? std::vector<ContactFix>{flicker} : std::vector<ContactFix>{}, inView);
        QVERIFY(k.contacts().empty());
    }

    void network()
    {
        const QString models = qEnvironmentVariable("CORV_DETECT_MODELS"), image = qEnvironmentVariable("CORV_DETECT_IMAGE");
        if (!ObjectDetector::available() || models.isEmpty() || image.isEmpty()) QSKIP("no network to try");
        const QImage im(image);
        QVERIFY(!im.isNull());
        const VideoFrame f = frameOf(im);
        for (const bool gpu : {true, false}) {
            ObjectDetector d;
            QString error;
            QVERIFY2(d.open(models, gpu ? ObjectDetector::Device::Gpu : ObjectDetector::Device::Cpu, &error), qPrintable(error));
            std::vector<Detection> found;
            QElapsedTimer clock;
            qint64 best = 1 << 30;
            for (int i = 0; i < 6; ++i) {
                clock.start();
                found = d.detect(f);
                best = std::min(best, clock.elapsed());
            }
            qInfo().noquote() << d.description() << f.width << "x" << f.height << best << "ms," << found.size() << "found";
            for (const Detection &b : found)
                qInfo().noquote() << "  " << b.name << QString::number(b.conf, 'f', 2) << int(b.x1) << int(b.y1) << int(b.x2) << int(b.y2);
            QVERIFY(!found.empty());
            // The same picture has to give the same boxes every time (CORV_DETECT_RUNS)
            int odd = 0;
            const int runs = gpu ? qEnvironmentVariableIntValue("CORV_DETECT_RUNS") : 0;
            for (int i = 0; i < runs; ++i) {
                const auto again = d.detect(f);
                bool same = again.size() == found.size();
                for (std::size_t k = 0; same && k < again.size(); ++k) same = std::abs(again[k].x1 - found[k].x1) < 3 && std::abs(again[k].y2 - found[k].y2) < 3;
                if (same) continue;
                if (++odd > 8) continue;
                QString line;
                for (const Detection &b : again)
                    line += u" [%1 %2 %3,%4-%5,%6]"_s.arg(b.name).arg(b.conf, 0, 'f', 3).arg(int(b.x1)).arg(int(b.y1)).arg(int(b.x2)).arg(int(b.y2));
                qInfo().noquote() << "run" << i << line;
            }
            if (runs) qInfo() << odd << "of" << runs << "runs unlike the first";
        }
    }
};

QTEST_GUILESS_MAIN(TestDetect)
#include "tst_detect.moc"
