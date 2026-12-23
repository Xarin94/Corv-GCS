#include "core/Geoid.h"

#include "core/DebugLog.h"

#include <QFile>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace corv::geoid {

namespace {
constexpr int kRows = 721, kCols = 1440;
constexpr double kPerDegree = 4;

const std::vector<qint16> &grid()
{
    static const std::vector<qint16> g = [] {
        std::vector<qint16> v;
        QFile f(QStringLiteral(":/geoid/WW15MGH.DAC"));
        const QByteArray raw = f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        if (raw.size() != qsizetype(kRows) * kCols * 2) {
            LOG_E("geoid") << "EGM96 grid missing or damaged," << raw.size() << "bytes";
            return v;
        }
        v.resize(std::size_t(kRows) * kCols);
        qFromBigEndian<qint16>(raw.constData(), qsizetype(v.size()), v.data());
        return v;
    }();
    return g;
}
} // namespace

double undulation(double lat, double lon)
{
    const std::vector<qint16> &g = grid();
    if (g.empty() || !std::isfinite(lat) || !std::isfinite(lon) || std::abs(lat) > 90) return std::numeric_limits<double>::quiet_NaN();
    double east = std::fmod(lon, 360.0);
    if (east < 0) east += 360;
    const double y = (90 - lat) * kPerDegree, x = east * kPerDegree;
    const int row = std::min(int(y), kRows - 2), col = int(x);
    const double fy = y - row, fx = x - col;
    const auto at = [&](int r, int c) { return g[std::size_t(r) * kCols + std::size_t(c % kCols)] / 100.0; };
    return (at(row, col) * (1 - fx) + at(row, col + 1) * fx) * (1 - fy) + (at(row + 1, col) * (1 - fx) + at(row + 1, col + 1) * fx) * fy;
}

} // namespace corv::geoid
