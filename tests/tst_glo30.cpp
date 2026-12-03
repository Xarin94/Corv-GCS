// Copernicus GLO-30 tiles: a GeoTIFF as the bucket serves it (deflate, floating-point predictor,
// pixel is point) becomes an SRTM1 .hgt on the same grid, wider columns north of 50° are
// resampled, a tile of another corner is refused. HgtStore: a GLO-30 tile wins over an SRTM one
// and replaces it when it arrives, a tile's south row and east column come from its neighbours,
// and a neighbour read later puts its edge into the tile already in memory.
#include "core/DataRoot.h"
#include "terrain/Glo30.h"
#include "terrain/Hgt.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QRegularExpression>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QtEndian>
#include <cstring>
#include <functional>

using namespace corv;
using namespace Qt::StringLiterals;

namespace {

/// A GeoTIFF as Copernicus writes it: little-endian, float32 tiles of `block` x `block`, zlib,
/// predictor 3, PixelIsPoint, the tie point on the tile's north-west corner.
QByteArray makeTiff(int latBase, int lonBase, int width, int block, const std::function<float(int, int)> &h)
{
    const int height = 3600;
    const int across = (width + block - 1) / block, down = (height + block - 1) / block;
    std::vector<QByteArray> tiles;
    for (int by = 0; by < down; ++by) {
        for (int bx = 0; bx < across; ++bx) {
            QByteArray raw(qsizetype(block) * block * 4, '\0');
            auto *p = reinterpret_cast<uchar *>(raw.data());
            for (int r = 0; r < block; ++r) {
                uchar *row = p + qsizetype(r) * block * 4;
                for (int i = 0; i < block; ++i) {
                    const int y = by * block + r, x = bx * block + i;
                    const float v = (y < height && x < width) ? h(y, x) : 0.f;
                    quint32 u;
                    std::memcpy(&u, &v, 4);
                    row[i] = uchar(u >> 24);
                    row[block + i] = uchar(u >> 16);
                    row[2 * block + i] = uchar(u >> 8);
                    row[3 * block + i] = uchar(u);
                }
                for (int i = block * 4 - 1; i > 0; --i) row[i] = uchar(row[i] - row[i - 1]);
            }
            tiles.push_back(qCompress(raw, 1).mid(4));   // the zlib stream without Qt's length
        }
    }
    struct Entry { quint16 tag, type; quint32 count; QByteArray data; };
    auto u16s = [](std::initializer_list<int> v) { QByteArray b; for (int x : v) { quint16 s = qToLittleEndian(quint16(x)); b.append(reinterpret_cast<const char *>(&s), 2); } return b; };
    auto u32s = [](const std::vector<quint32> &v) { QByteArray b; for (quint32 x : v) { quint32 s = qToLittleEndian(x); b.append(reinterpret_cast<const char *>(&s), 4); } return b; };
    auto f64s = [](std::initializer_list<double> v) { QByteArray b; for (double x : v) { quint64 u; std::memcpy(&u, &x, 8); u = qToLittleEndian(u); b.append(reinterpret_cast<const char *>(&u), 8); } return b; };

    std::vector<quint32> sizes;
    for (const QByteArray &t : tiles) sizes.push_back(quint32(t.size()));
    std::vector<Entry> e = {
        {256, 3, 1, u16s({width})}, {257, 3, 1, u16s({height})}, {258, 3, 1, u16s({32})}, {259, 3, 1, u16s({8})},
        {262, 3, 1, u16s({1})}, {277, 3, 1, u16s({1})}, {284, 3, 1, u16s({1})}, {317, 3, 1, u16s({3})},
        {322, 3, 1, u16s({block})}, {323, 3, 1, u16s({block})},
        {324, 4, quint32(tiles.size()), {}}, {325, 4, quint32(tiles.size()), u32s(sizes)},
        {339, 3, 1, u16s({3})},
        {33550, 12, 3, f64s({1.0 / width, 1.0 / 3600, 0})},
        {33922, 12, 6, f64s({0, 0, 0, double(lonBase), double(latBase + 1), 0})},
        {34735, 3, 12, u16s({1, 1, 0, 2, 1024, 0, 1, 2, 1025, 0, 1, 2})},
    };
    // Layout: header, IFD, out-of-line values, tiles
    const quint32 ifdAt = 8, ifdSize = 2 + quint32(e.size()) * 12 + 4;
    quint32 extra = ifdAt + ifdSize;
    std::vector<quint32> valueAt(e.size(), 0);
    for (std::size_t i = 0; i < e.size(); ++i) {
        const quint32 bytes = e[i].tag == 324 ? quint32(tiles.size()) * 4 : quint32(e[i].data.size());
        if (bytes > 4) { valueAt[i] = extra; extra += bytes; }
    }
    std::vector<quint32> offsets;
    quint32 at = extra;
    for (const QByteArray &t : tiles) { offsets.push_back(at); at += quint32(t.size()); }
    for (auto &x : e) if (x.tag == 324) x.data = u32s(offsets);

    QByteArray out("II");
    out += u16s({42});
    out += u32s({ifdAt});
    out += u16s({int(e.size())});
    for (std::size_t i = 0; i < e.size(); ++i) {
        out += u16s({e[i].tag, e[i].type});
        out += u32s({e[i].count});
        if (valueAt[i]) out += u32s({valueAt[i]});
        else out += e[i].data.leftJustified(4, '\0');
    }
    out += u32s({0});
    for (std::size_t i = 0; i < e.size(); ++i) if (valueAt[i]) out += e[i].data;
    for (const QByteArray &t : tiles) out += t;
    return out;
}

int16_t hgtAt(const QByteArray &hgt, int row, int col)
{
    return qFromBigEndian<qint16>(hgt.constData() + (qsizetype(row) * 3601 + col) * 2);
}

/// An .hgt of `size` x `size` filled with one height, optionally another one on the first row / column.
void writeHgt(const QString &path, int size, int16_t fill, int16_t firstRow = INT16_MIN, int16_t firstCol = INT16_MIN)
{
    QByteArray b(qsizetype(size) * size * 2, Qt::Uninitialized);
    for (int r = 0; r < size; ++r)
        for (int c = 0; c < size; ++c) {
            int16_t v = fill;
            if (r == 0 && firstRow != INT16_MIN) v = firstRow;
            if (c == 0 && firstCol != INT16_MIN) v = firstCol;
            qToBigEndian(v, b.data() + (qsizetype(r) * size + c) * 2);
        }
    QDir().mkpath(QFileInfo(path).path());
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(b), b.size());
}

std::shared_ptr<const HgtTile> waitTile(int lat, int lon)
{
    std::shared_ptr<const HgtTile> t;
    for (int i = 0; i < 500 && !t; ++i) {
        t = HgtStore::instance().get(lat, lon);
        if (!t) QTest::qWait(10);
    }
    return t;
}

} // namespace

class TstGlo30 : public QObject
{
    Q_OBJECT
    QTemporaryDir m_root;

private slots:
    void initTestCase()
    {
        QVERIFY(m_root.isValid());
        qputenv("CORV_DATA_ROOT", m_root.path().toUtf8());
    }

    void sameGridAsSrtm()
    {
        // Height = 100 + row / 4 + col / 2: every sample is told apart by where it is
        const QByteArray tif = makeTiff(45, 9, 3600, 1024, [](int r, int c) { return 100.f + r * 0.25f + c * 0.5f; });
        QString err;
        const QByteArray hgt = glo30::toHgt(tif, 45, 9, &err);
        QVERIFY2(!hgt.isEmpty(), qPrintable(err));
        QCOMPARE(hgt.size(), 3601LL * 3601 * 2);
        QCOMPARE(hgtAt(hgt, 0, 0), int16_t(100));
        QCOMPARE(hgtAt(hgt, 0, 1), int16_t(std::lround(100.5)));
        QCOMPARE(hgtAt(hgt, 4, 2), int16_t(102));
        QCOMPARE(hgtAt(hgt, 1500, 2700), int16_t(std::lround(100 + 375 + 1350)));
        QCOMPARE(hgtAt(hgt, 3599, 3599), int16_t(std::lround(100 + 899.75 + 1799.5)));
        // The south row and the east column are the neighbours': the ones before, until they come
        QCOMPARE(hgtAt(hgt, 3600, 100), hgtAt(hgt, 3599, 100));
        QCOMPARE(hgtAt(hgt, 100, 3600), hgtAt(hgt, 100, 3599));
    }

    void widerColumnsResampled()
    {
        // 10" columns (85°-90°): 360 of them, height = column x 10 m, so 1 m per 1" column
        const QByteArray tif = makeTiff(86, 20, 360, 256, [](int, int c) { return float(c * 10); });
        QString err;
        const QByteArray hgt = glo30::toHgt(tif, 86, 20, &err);
        QVERIFY2(!hgt.isEmpty(), qPrintable(err));
        QCOMPARE(hgtAt(hgt, 7, 0), int16_t(0));
        QCOMPARE(hgtAt(hgt, 7, 5), int16_t(5));
        QCOMPARE(hgtAt(hgt, 7, 1234), int16_t(1234));
        QCOMPARE(hgtAt(hgt, 7, 3590), int16_t(3590));
    }

    // A tile from the bucket, by hand: CORV_GLO30_SAMPLE=<...N45_00_E009_00_DEM.tif>, and
    // CORV_GLO30_OUT=<file> to keep the .hgt it gives
    void realTile()
    {
        const QString path = qEnvironmentVariable("CORV_GLO30_SAMPLE");
        if (path.isEmpty()) QSKIP("CORV_GLO30_SAMPLE not set");
        const QRegularExpression re(u"_([NS])(\\d\\d)_00_([EW])(\\d\\d\\d)_00_DEM"_s);
        const auto m = re.match(path);
        QVERIFY(m.hasMatch());
        const int lat = m.captured(2).toInt() * (m.captured(1) == u"S"_s ? -1 : 1);
        const int lon = m.captured(4).toInt() * (m.captured(3) == u"W"_s ? -1 : 1);
        QFile f(path);
        QVERIFY(f.open(QIODevice::ReadOnly));
        QElapsedTimer timer;
        timer.start();
        QString err;
        const QByteArray hgt = glo30::toHgt(f.readAll(), lat, lon, &err);
        qInfo() << "converted in" << timer.elapsed() << "ms";
        QVERIFY2(!hgt.isEmpty(), qPrintable(err));
        if (const QString out = qEnvironmentVariable("CORV_GLO30_OUT"); !out.isEmpty()) {
            QFile o(out);
            QVERIFY(o.open(QIODevice::WriteOnly));
            o.write(hgt);
        }
    }

    void otherTileRefused()
    {
        const QByteArray tif = makeTiff(45, 9, 360, 256, [](int, int) { return 5.f; });
        QString err;
        QVERIFY(glo30::toHgt(tif, 45, 10, &err).isEmpty());
        QVERIFY(err.contains(u"grid"));
        QVERIFY(glo30::toHgt(QByteArray("not a tiff at all"), 45, 9).isEmpty());
    }

    void urlNamesTheCorner()
    {
        QCOMPARE(glo30::url(45, 9).toString(),
                 u"https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N45_00_E009_00_DEM/Copernicus_DSM_COG_10_N45_00_E009_00_DEM.tif"_s);
        QVERIFY(glo30::url(-36, -71).toString().contains(u"Copernicus_DSM_COG_10_S36_00_W071_00_DEM.tif"));
    }

    void edgesFromNeighboursOnDisk()
    {
        // 1201-sample tiles keep the files small; the store reads them as GLO-30 all the same
        const int s = 1201;
        writeHgt(HgtStore::glo30Path(10, 10), s, 1000);
        writeHgt(HgtStore::glo30Path(9, 10), s, 2000);    // south
        writeHgt(HgtStore::glo30Path(10, 11), s, 3000);   // east
        writeHgt(HgtStore::glo30Path(9, 11), s, 4000);    // south-east
        const auto t = waitTile(10, 10);
        QVERIFY(t);
        QVERIFY(t->glo30);
        QCOMPARE(t->at(0, 0), int16_t(1000));
        QCOMPARE(t->at(s - 1, 500), int16_t(2000));
        QCOMPARE(t->at(500, s - 1), int16_t(3000));
        QCOMPARE(t->at(s - 1, s - 1), int16_t(4000));
    }

    void laterNeighbourFillsTheEdge()
    {
        const int s = 1201;
        writeHgt(HgtStore::glo30Path(20, 20), s, 500);
        const auto before = waitTile(20, 20);
        QVERIFY(before);
        QCOMPARE(before->at(s - 1, 600), int16_t(500));   // no south tile yet
        QSignalSpy replaced(&HgtStore::instance(), &HgtStore::tileReplaced);
        // The south tile arrives, with its own first row
        writeHgt(HgtStore::glo30Path(19, 20), s, 700, 650);
        QVERIFY(waitTile(19, 20));
        QTRY_VERIFY(!replaced.isEmpty());
        QCOMPARE(replaced.first().value(0).toInt(), 20);
        QCOMPARE(replaced.first().value(1).toInt(), 20);
        QCOMPARE(replaced.first().value(2).toBool(), true);
        const auto after = HgtStore::instance().get(20, 20);
        QCOMPARE(after->at(s - 1, 600), int16_t(650));
        QCOMPARE(after->at(s - 2, 600), int16_t(500));
        QCOMPARE(before->at(s - 1, 600), int16_t(500));   // the old copy is untouched for its readers
    }

    void glo30ReplacesSrtm()
    {
        QTemporaryDir srtm;
        writeHgt(srtm.filePath(u"N30E030.hgt"_s), 1201, 100);
        HgtStore::instance().addSearchDir(srtm.path());
        const auto old = waitTile(30, 30);
        QVERIFY(old);
        QVERIFY(!old->glo30);
        QCOMPARE(old->at(100, 100), int16_t(100));

        QSignalSpy replaced(&HgtStore::instance(), &HgtStore::tileReplaced);
        writeHgt(HgtStore::glo30Path(30, 30), 1201, 200);
        QVERIFY(HgtStore::instance().find(30, 30).startsWith(HgtStore::glo30Dir()));
        HgtStore::instance().reload(30, 30);
        QTRY_VERIFY(!replaced.isEmpty());
        QCOMPARE(replaced.first().value(2).toBool(), false);
        const auto now = HgtStore::instance().get(30, 30);
        QVERIFY(now->glo30);
        QCOMPARE(now->at(100, 100), int16_t(200));
    }

    void voidsFilledForDrawingOnly()
    {
        // A tile at 100 m with a 3 x 3 hole, and 400 m on the row to its right
        const int s = 1201;
        QByteArray b(qsizetype(s) * s * 2, Qt::Uninitialized);
        for (int r = 0; r < s; ++r)
            for (int c = 0; c < s; ++c) {
                int16_t v = c >= 503 && r == 500 ? 400 : 100;
                if (r >= 499 && r <= 501 && c >= 500 && c <= 502) v = kHgtVoid;
                qToBigEndian(v, b.data() + (qsizetype(r) * s + c) * 2);
            }
        QTemporaryDir dir;
        QFile f(dir.filePath(u"N60E060.hgt"_s));
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(b);
        f.close();
        HgtStore::instance().addSearchDir(dir.path());
        const auto t = waitTile(60, 60);
        QVERIFY(t);
        QVERIFY(t->isVoid(500, 501));
        QVERIFY(!t->isVoid(498, 501));
        // Drawn: between its neighbours. Row 500: 100 two to the left, 400 two to the right
        // (weights 1/2 each), column: 100 above and below (1/2 each) -> 175
        QCOMPARE(t->at(500, 501), int16_t(175));
        QVERIFY(t->at(499, 500) > 99 && t->at(499, 500) < 200);
        // Asked for: still no data, as before, so the vehicle gets no made-up height
        const double lat = 61 - 500.0 / (s - 1), lon = 60 + 501.0 / (s - 1);
        QVERIFY(!HgtStore::instance().elevation(lat, lon));
        QVERIFY(!HgtStore::instance().waterAt(lat, lon));
        QVERIFY(HgtStore::instance().elevation(61 - 200.0 / (s - 1), lon));
    }

    void srtm3NeighbourResampled()
    {
        // A 3601 tile next to a 1201 one: the seam takes the coarse samples, in between linearly
        writeHgt(HgtStore::glo30Path(40, 40), 3601, 10);
        QTemporaryDir srtm;
        writeHgt(srtm.filePath(u"N39E040.hgt"_s), 1201, 0);
        QFile f(srtm.filePath(u"N39E040.hgt"_s));
        QVERIFY(f.open(QIODevice::ReadWrite));
        // First row: 0, 30, 60 ... (30 m a coarse sample)
        for (int c = 0; c < 1201; ++c) {
            const qint16 v = qToBigEndian(qint16(c * 30 % 30000));
            f.seek(qint64(c) * 2);
            f.write(reinterpret_cast<const char *>(&v), 2);
        }
        f.close();
        HgtStore::instance().addSearchDir(srtm.path());
        const auto t = waitTile(40, 40);
        QVERIFY(t);
        QCOMPARE(t->at(3600, 0), int16_t(0));
        QCOMPARE(t->at(3600, 3), int16_t(30));
        QCOMPARE(t->at(3600, 4), int16_t(40));
        QCOMPARE(t->at(3599, 4), int16_t(10));
    }
};

QTEST_MAIN(TstGlo30)
#include "tst_glo30.moc"
