#include "video/SarCoverage.h"

#include "core/Geo.h"

#include <algorithm>
#include <cmath>

namespace corv {

using camgeo::Vec3;

namespace {
constexpr double kTileM = SarCoverage::kTile * SarCoverage::kCellM;
constexpr double kBlockM = 8 * SarCoverage::kCellM;
constexpr int kB = SarCoverage::Tile::kBlocks;
constexpr double kSightStepM = 30;      // the elevation data have a point every 30 m
constexpr double kSightClearM = 2;      // a ridge this much over the line hides what is behind it

double dot(const Vec3 &a, const Vec3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 minus(const Vec3 &a, const Vec3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 times(const Vec3 &a, double k) { return {a.x * k, a.y * k, a.z * k}; }
Vec3 cross(const Vec3 &a, const Vec3 &b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
double norm(const Vec3 &a) { return std::sqrt(dot(a, a)); }
Vec3 unit(const Vec3 &a) { return times(a, 1 / norm(a)); }
} // namespace

// The camera's axes in NED and its picture, worked out once a look
struct SarCoverage::Camera {
    Vec3 ahead, right, down;
    double t, k1, aspect;   // t: tangent of half the width
    double px;              // pixels per unit of the picture plane
    double n, e, alt;       // from the anchor

    Camera(const Look &l, double north, double east, double altitude) : n(north), e(east), alt(altitude)
    {
        camgeo::CameraModel straight = l.camera;
        straight.k1 = 0;
        aspect = l.aspect;
        k1 = l.camera.k1;
        t = std::tan(std::clamp(l.camera.hfovDeg, 0.1, 170.0) / 2 * kDeg);
        px = l.widthPx / (2 * t);
        ahead = camgeo::rayNed(straight, l.pose, 0.5, 0.5, aspect);
        const auto axis = [&](double u, double v) {
            const Vec3 r = camgeo::rayNed(straight, l.pose, u, v, aspect);
            return unit(minus(times(r, 1 / dot(r, ahead)), ahead));
        };
        right = axis(1, 0.5);
        down = axis(0.5, 1);
    }
    /// Metres of ground a pixel covers at d (from the camera, NED) on a ground of those slopes, in its
    /// worst direction; 0: out of the picture or seen from behind.
    double gsd(const Vec3 &d, double slopeN, double slopeE) const
    {
        const double x = dot(d, ahead);
        if (x <= 0.1) return 0;
        const double y = dot(d, right) / x, z = dot(d, down) / x;
        if (k1 == 0) {
            if (std::abs(y) > t || std::abs(z) > t / aspect) return 0;
        } else {
            const QPointF p = camgeo::distort(y, z, k1);
            if (std::abs(p.x()) > t || std::abs(p.y()) > t / aspect) return 0;
        }
        // Two directions along the ground, square to each other
        const Vec3 up = unit({-slopeN, -slopeE, -1});
        if (dot(up, d) >= 0) return 0;
        const Vec3 a = unit({1, 0, -slopeN}), b = cross(up, a);
        const double ax = dot(a, ahead), bx = dot(b, ahead), k = px / x;
        const double j00 = (dot(a, right) - y * ax) * k, j01 = (dot(b, right) - y * bx) * k;
        const double j10 = (dot(a, down) - z * ax) * k, j11 = (dot(b, down) - z * bx) * k;
        // Pixels a metre in the direction that gets fewest: the smaller singular value
        const double s = j00 * j00 + j01 * j01 + j10 * j10 + j11 * j11, det = j00 * j11 - j01 * j10;
        const double least = std::sqrt(std::max(0.0, (s - std::sqrt(std::max(0.0, s * s - 4 * det * det))) / 2));
        return least > 0 ? 1 / least : 0;
    }
    /// Can a ball of radius r round d be in the picture?
    bool mayShow(const Vec3 &d, double r) const
    {
        // Wider by the lens distortion: a barrel lens sees past the straight edges
        const double w = t * (k1 < 0 ? 1.5 : 1), h = w / aspect;
        const double x = dot(d, ahead), y = dot(d, right), z = dot(d, down);
        return x > -r && std::abs(y) - w * x < r * std::hypot(1, w) && std::abs(z) - h * x < r * std::hypot(1, h);
    }
};

double SarCoverage::latOf(double n) const { return m_lat0 + n / kMetersPerDegLat; }
double SarCoverage::lonOf(double e) const { return m_lon0 + e / m_perLon; }

void SarCoverage::reset()
{
    m_tiles.clear();
    m_changed.clear();
    m_anchored = false;
}

bool SarCoverage::readGround(Tile &t, const camgeo::ElevationFn &ground) const
{
    if (t.ground) return true;
    constexpr int W = kB + 2;   // the blocks' centres and one more all round, for the slopes
    std::array<double, W * W> h;
    for (int j = 0; j < W; ++j)
        for (int i = 0; i < W; ++i) {
            const auto g = ground(latOf(t.ty * kTileM + (j - 0.5) * kBlockM), lonOf(t.tx * kTileM + (i - 0.5) * kBlockM));
            if (!g) return false;   // its elevation tile is on the way: asked again at the next look
            h[std::size_t(j * W + i)] = *g;
        }
    for (int j = 0; j < kB; ++j)
        for (int i = 0; i < kB; ++i) {
            const std::size_t c = std::size_t((j + 1) * W + i + 1), b = std::size_t(j * kB + i);
            t.h[b] = float(h[c]);
            t.slopeE[b] = float((h[c + 1] - h[c - 1]) / (2 * kBlockM));
            t.slopeN[b] = float((h[c + W] - h[c - W]) / (2 * kBlockM));
        }
    t.ground = true;
    return true;
}

SarCoverage::Result SarCoverage::look(const Look &l, const camgeo::ElevationFn &ground)
{
    Result r;
    if (!ground || l.widthPx <= 0 || !(l.aspect > 0)) return r;
    const auto under = ground(l.pose.lat, l.pose.lon);
    if (!under) return r;
    if (l.pose.alt - *under < kMinAboveGroundM) {
        r.outcome = Outcome::OnGround;
        return r;
    }
    if (!m_anchored) {
        m_lat0 = l.pose.lat;
        m_lon0 = l.pose.lon;
        m_perLon = kMetersPerDegLat * std::cos(m_lat0 * kDeg);
        m_anchored = true;
    }
    const Camera cam(l, (l.pose.lat - m_lat0) * kMetersPerDegLat, (l.pose.lon - m_lon0) * m_perLon, l.pose.alt);

    // What the middle of the picture shows
    if (const auto c = camgeo::intersect(l.pose, cam.ahead, ground, kMaxRangeM)) {
        const double n = (c->lat - m_lat0) * kMetersPerDegLat, e = (c->lon - m_lon0) * m_perLon, s = 15;
        const auto hn = ground(latOf(n + s), lonOf(e)), hs = ground(latOf(n - s), lonOf(e)), he = ground(latOf(n), lonOf(e + s)), hw = ground(latOf(n), lonOf(e - s));
        if (hn && hs && he && hw) r.centreGsdM = cam.gsd({n - cam.n, e - cam.e, cam.alt - c->alt}, (*hn - *hs) / (2 * s), (*he - *hw) / (2 * s));
    }

    // No cell can be finer than this many metres a pixel for each metre from the camera
    const double diag = std::atan(cam.t * std::hypot(1, 1 / cam.aspect) * (cam.k1 < 0 ? 1.5 : 1));
    const double finest = std::cos(diag) * std::cos(diag) / cam.px;
    const double reach = std::min(kMaxRangeM, kMaxGsdM / finest);
    const int tx0 = int(std::floor((cam.e - reach) / kTileM)), tx1 = int(std::floor((cam.e + reach) / kTileM));
    const int ty0 = int(std::floor((cam.n - reach) / kTileM)), ty1 = int(std::floor((cam.n + reach) / kTileM));
    const double half = kTileM / 2;
    bool noData = false, full = false;
    for (int ty = ty0; ty <= ty1; ++ty)
        for (int tx = tx0; tx <= tx1; ++tx) {
            const double ce = (tx + 0.5) * kTileM - cam.e, cn = (ty + 0.5) * kTileM - cam.n;
            const double nearest = std::hypot(std::max(0.0, std::abs(ce) - half), std::max(0.0, std::abs(cn) - half));
            if (nearest > reach) continue;
            const auto it = m_tiles.find(key(tx, ty));
            Tile *t = it != m_tiles.end() ? it->second.get() : nullptr;
            if (t && nearest * finest * 1000 >= t->worst) continue;   // nothing to gain from here
            std::unique_ptr<Tile> fresh;
            if (!t) {
                // Looked at from its middle before the ground of a whole tile is read
                const auto g = ground(latOf((ty + 0.5) * kTileM), lonOf((tx + 0.5) * kTileM));
                if (!g) {
                    noData = true;
                    continue;
                }
                if (!cam.mayShow({cn, ce, cam.alt - *g}, kTileM * 1.5)) continue;
                fresh = std::make_unique<Tile>();
                fresh->tx = tx;
                fresh->ty = ty;
                t = fresh.get();
            }
            if (!readGround(*t, ground)) {
                noData = true;
                continue;
            }
            bool changed = false;
            for (int bj = 0; bj < kB; ++bj)
                for (int bi = 0; bi < kB; ++bi) {
                    const std::size_t b = std::size_t(bj * kB + bi);
                    const double be = ce - half + (bi + 0.5) * kBlockM, bn = cn - half + (bj + 0.5) * kBlockM, bd = cam.alt - double(t->h[b]);
                    const double steep = std::hypot(double(t->slopeE[b]), double(t->slopeN[b]));
                    if (!cam.mayShow({bn, be, bd}, kBlockM * 0.71 * std::hypot(1, steep))) continue;
                    // The line of sight, from the block towards the camera
                    const double away = std::hypot(be, bn);
                    bool hidden = false;
                    for (double s = kSightStepM; s < away - kSightStepM / 2; s += kSightStepM) {
                        const double f = s / away;
                        const auto g = ground(latOf(cam.n + bn * (1 - f)), lonOf(cam.e + be * (1 - f)));
                        if (g && *g > double(t->h[b]) + bd * f + kSightClearM) {
                            hidden = true;
                            break;
                        }
                    }
                    if (hidden) continue;
                    for (int j = bj * 8; j < bj * 8 + 8; ++j)
                        for (int i = bi * 8; i < bi * 8 + 8; ++i) {
                            const double de = (i - bi * 8 - 3.5) * kCellM, dn = (j - bj * 8 - 3.5) * kCellM;
                            const double up = double(t->slopeE[b]) * de + double(t->slopeN[b]) * dn;
                            const double g = cam.gsd({bn + dn, be + de, bd - up}, t->slopeN[b], t->slopeE[b]);
                            if (g <= 0 || g > kMaxGsdM) continue;
                            ++r.seen;
                            if (r.finestGsdM == 0 || g < r.finestGsdM) r.finestGsdM = g;
                            std::uint16_t &best = t->gsd[std::size_t(j * kTile + i)];
                            const auto mm = std::uint16_t(std::max(1.0, std::ceil(g * 1000 - 1e-6)));
                            if (mm >= best) continue;
                            best = mm;
                            changed = true;
                        }
                }
            if (!changed) continue;
            t->worst = *std::max_element(t->gsd.begin(), t->gsd.end());
            if (fresh) {
                if (int(m_tiles.size()) >= kMaxTiles) {
                    full = true;
                    continue;
                }
                m_tiles.emplace(key(tx, ty), std::move(fresh));
            }
            m_changed.insert(key(tx, ty));
        }
    r.outcome = full ? Outcome::Full : r.seen > 0 ? Outcome::Ok : noData ? Outcome::NoData : Outcome::NoGround;
    return r;
}

double SarCoverage::checkedM2(double gsdM) const
{
    const double limit = std::floor(gsdM * 1000 + 1e-6);
    std::int64_t n = 0;
    for (const auto &[k, t] : m_tiles)
        n += t->worst <= limit ? kCells : std::count_if(t->gsd.begin(), t->gsd.end(), [limit](std::uint16_t g) { return g <= limit; });
    return double(n) * kCellM * kCellM;
}

const SarCoverage::Tile *SarCoverage::tile(int tx, int ty) const
{
    const auto it = m_tiles.find(key(tx, ty));
    return it == m_tiles.end() ? nullptr : it->second.get();
}

std::optional<double> SarCoverage::at(double lat, double lon) const
{
    if (!m_anchored) return std::nullopt;
    const int i = int(std::floor((lon - m_lon0) * m_perLon / kCellM)), j = int(std::floor((lat - m_lat0) * kMetersPerDegLat / kCellM));
    const int tx = int(std::floor(double(i) / kTile)), ty = int(std::floor(double(j) / kTile));
    const Tile *t = tile(tx, ty);
    if (!t) return std::nullopt;
    const std::uint16_t g = t->gsd[std::size_t((j - ty * kTile) * kTile + i - tx * kTile)];
    return g == kUnseen ? std::nullopt : std::optional<double>(g / 1000.0);
}

std::vector<const SarCoverage::Tile *> SarCoverage::takeChanged(bool all)
{
    std::vector<const Tile *> out;
    if (all) {
        for (const auto &[k, t] : m_tiles) out.push_back(t.get());
    } else {
        for (const std::int64_t k : m_changed)
            if (const auto it = m_tiles.find(k); it != m_tiles.end()) out.push_back(it->second.get());
    }
    m_changed.clear();
    return out;
}

} // namespace corv
