#include "terrain/Glo30.h"

#include "terrain/Hgt.h"

#include <QHash>
#include <QtEndian>
#include <cmath>
#include <cstring>
#include <vector>

using namespace Qt::StringLiterals;

namespace corv::glo30 {

namespace {
constexpr int kRows = 3600;   // 1" north to south, at every latitude
constexpr int kOut = 3601;    // SRTM1

QString tileName(int latBase, int lonBase)
{
    return u"Copernicus_DSM_COG_10_%1%2_00_%3%4_00_DEM"_s
        .arg(latBase >= 0 ? 'N'_L1 : 'S'_L1)
        .arg(std::abs(latBase), 2, 10, '0'_L1)
        .arg(lonBase >= 0 ? 'E'_L1 : 'W'_L1)
        .arg(std::abs(lonBase), 3, 10, '0'_L1);
}

/// Classic TIFF, either byte order. Reads past the end set `ok` to false and give 0.
struct Tiff {
    const QByteArray &b;
    bool le = true;
    bool ok = true;

    const uchar *at(qint64 o, int n)
    {
        if (o < 0 || o + n > b.size()) {
            ok = false;
            return nullptr;
        }
        return reinterpret_cast<const uchar *>(b.constData()) + o;
    }
    quint16 u16(qint64 o)
    {
        const uchar *p = at(o, 2);
        return !p ? 0 : le ? qFromLittleEndian<quint16>(p) : qFromBigEndian<quint16>(p);
    }
    quint32 u32(qint64 o)
    {
        const uchar *p = at(o, 4);
        return !p ? 0 : le ? qFromLittleEndian<quint32>(p) : qFromBigEndian<quint32>(p);
    }
    double f64(qint64 o)
    {
        const uchar *p = at(o, 8);
        if (!p) return 0;
        const quint64 v = le ? qFromLittleEndian<quint64>(p) : qFromBigEndian<quint64>(p);
        double d;
        std::memcpy(&d, &v, 8);
        return d;
    }
    /// Values of an IFD entry as doubles (SHORT, LONG, DOUBLE); empty for another type.
    std::vector<double> values(qint64 entry)
    {
        const quint16 type = u16(entry + 2);
        const quint32 count = u32(entry + 4);
        const int size = type == 3 ? 2 : type == 4 ? 4 : type == 12 ? 8 : 0;
        std::vector<double> v;
        if (!size || count > 1u << 20) return v;
        const qint64 base = qint64(size) * count <= 4 ? entry + 8 : qint64(u32(entry + 8));
        v.reserve(count);
        for (quint32 i = 0; i < count && ok; ++i) {
            const qint64 o = base + qint64(i) * size;
            v.push_back(type == 3 ? u16(o) : type == 4 ? double(u32(o)) : f64(o));
        }
        return v;
    }
};

int16_t toMetres(float v)
{
    if (!std::isfinite(v) || v < -12000.f || v > 12000.f) return kHgtVoid;
    return int16_t(std::lround(v));
}

} // namespace

QUrl url(int latBase, int lonBase)
{
    const QString n = tileName(latBase, lonBase);
    return QUrl(u"https://copernicus-dem-30m.s3.amazonaws.com/%1/%1.tif"_s.arg(n));
}

QByteArray toHgt(const QByteArray &tif, int latBase, int lonBase, QString *error)
{
    auto bad = [error](const QString &why) {
        if (error) *error = why;
        return QByteArray();
    };
    if (tif.size() < 16) return bad(u"not a TIFF"_s);
    Tiff t{tif};
    if (tif.startsWith("MM")) t.le = false;
    else if (!tif.startsWith("II")) return bad(u"not a TIFF"_s);
    if (t.u16(2) != 42) return bad(u"not a classic TIFF"_s);

    // The first IFD is the full resolution; the overviews follow
    const qint64 ifd = t.u32(4);
    const int entries = t.u16(ifd);
    QHash<int, std::vector<double>> tag;
    for (int i = 0; i < entries && t.ok; ++i) {
        const qint64 e = ifd + 2 + qint64(i) * 12;
        tag.insert(t.u16(e), t.values(e));
    }
    if (!t.ok) return bad(u"truncated TIFF header"_s);
    auto one = [&](int k, double dflt) { const auto &v = tag.value(k); return v.empty() ? dflt : v.front(); };
    const int W = int(one(256, 0)), H = int(one(257, 0));
    const int bits = int(one(258, 1)), spp = int(one(277, 1)), format = int(one(339, 1));
    const int compression = int(one(259, 1)), predictor = int(one(317, 1));
    if (H != kRows || W < 2 || W > kRows) return bad(u"unexpected size %1 x %2"_s.arg(W).arg(H));
    if (bits != 32 || spp != 1 || format != 3) return bad(u"not float32 heights"_s);
    if (compression != 1 && compression != 8 && compression != 32946) return bad(u"compression %1"_s.arg(compression));
    if (predictor != 1 && predictor != 3) return bad(u"predictor %1"_s.arg(predictor));

    // The grid: the first sample on the tile's north-west corner, 3600 rows of 1"
    const auto &scale = tag.value(33550), &tie = tag.value(33922);
    if (scale.size() < 2 || tie.size() < 6) return bad(u"no georeference"_s);
    double x0 = tie[3], y0 = tie[4];
    // GTRasterTypeGeoKey: 1 pixel is area (the tie point is a pixel's corner), 2 pixel is point
    int rasterType = 1;
    const auto &keys = tag.value(34735);
    for (std::size_t k = 4; k + 3 < keys.size(); k += 4)
        if (int(keys[k]) == 1025 && int(keys[k + 1]) == 0) rasterType = int(keys[k + 3]);
    if (rasterType == 1) {
        x0 += scale[0] / 2;
        y0 -= scale[1] / 2;
    }
    if (std::abs(x0 - lonBase) > 1e-6 || std::abs(y0 - (latBase + 1)) > 1e-6
        || std::abs(scale[1] * kRows - 1) > 1e-6 || std::abs(scale[0] * W - 1) > 1e-6)
        return bad(u"not the grid of tile %1"_s.arg(HgtTile::name(latBase, lonBase)));

    // Blocks: tiles (a cloud-optimised GeoTIFF), or strips
    const bool tiled = tag.contains(322);
    const int bw = tiled ? int(one(322, 0)) : W;
    const int bh = tiled ? int(one(323, 0)) : std::min(H, int(one(278, H)));
    const auto &offsets = tag.value(tiled ? 324 : 273), &counts = tag.value(tiled ? 325 : 279);
    if (bw <= 0 || bh <= 0 || bw > 1 << 14 || bh > 1 << 14) return bad(u"bad block size"_s);
    const int across = (W + bw - 1) / bw, down = (H + bh - 1) / bh;
    if (int(offsets.size()) != across * down || counts.size() != offsets.size()) return bad(u"bad block table"_s);

    std::vector<int16_t> img(std::size_t(W) * H, kHgtVoid);
    for (int b = 0; b < across * down; ++b) {
        const int bx = b % across, by = b / across;
        // A tile is always whole (padded); the last strip holds only the rows left
        const int rows = tiled ? bh : std::min(bh, H - by * bh);
        const qint64 want = qint64(bw) * rows * 4;
        const qint64 off = qint64(offsets[std::size_t(b)]), n = qint64(counts[std::size_t(b)]);
        if (off < 0 || n < 0 || off + n > tif.size()) return bad(u"truncated file"_s);
        QByteArray raw;
        if (compression == 1) {
            raw = tif.mid(off, n);
        } else {
            // A zlib stream: qUncompress wants its expected size in front, big-endian
            QByteArray z(4 + n, Qt::Uninitialized);
            qToBigEndian(quint32(want), z.data());
            std::memcpy(z.data() + 4, tif.constData() + off, std::size_t(n));
            raw = qUncompress(z);
        }
        if (raw.size() != want) return bad(u"block %1 does not inflate"_s.arg(b));
        auto *p = reinterpret_cast<uchar *>(raw.data());
        for (int r = 0; r < rows; ++r) {
            uchar *row = p + qint64(r) * bw * 4;
            const int y = by * bh + r;
            if (y >= H) break;
            if (predictor == 3) {
                // Floating-point predictor: byte differences along the row, then the bytes of
                // each sample stored in planes, most significant first
                for (int i = 1; i < bw * 4; ++i) row[i] = uchar(row[i] + row[i - 1]);
            }
            for (int i = 0; i < bw; ++i) {
                const int x = bx * bw + i;
                if (x >= W) break;
                quint32 u;
                if (predictor == 3) u = quint32(row[i]) << 24 | quint32(row[bw + i]) << 16 | quint32(row[2 * bw + i]) << 8 | row[3 * bw + i];
                else u = t.le ? qFromLittleEndian<quint32>(row + i * 4) : qFromBigEndian<quint32>(row + i * 4);
                float v;
                std::memcpy(&v, &u, 4);
                img[std::size_t(y) * W + x] = toMetres(v);
            }
        }
    }

    // 3601 x 3601 at 1": columns resampled when they are wider; the last row and column repeat
    // the ones before them until the neighbours fill them in
    QByteArray out(qsizetype(kOut) * kOut * 2, Qt::Uninitialized);
    auto *o = reinterpret_cast<uchar *>(out.data());
    for (int r = 0; r < kOut; ++r) {
        const int16_t *src = img.data() + std::size_t(std::min(r, H - 1)) * W;
        for (int c = 0; c < kOut; ++c) {
            const double x = c * double(W) / kRows;
            const int j = int(x);
            int16_t v;
            if (j >= W - 1) {
                v = src[W - 1];
            } else {
                const int16_t a = src[j], b = src[j + 1];
                const double f = x - j;
                if (a == kHgtVoid) v = b;
                else if (b == kHgtVoid || f == 0) v = a;
                else v = int16_t(std::lround(a + (b - a) * f));
            }
            qToBigEndian(v, o + (qsizetype(r) * kOut + c) * 2);
        }
    }
    return out;
}

} // namespace corv::glo30
