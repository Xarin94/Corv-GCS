#include "sensors/PatchMesher.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace corv {

namespace {
constexpr int N = SurfaceVolume::kChunk;
constexpr int kMemory = 100;          // readings a patch averages over, then it follows
constexpr double kBucket = 1.5;       // m
constexpr double kFit = 2.2;          // m: the patches a plane is fitted to
constexpr double kFacing = 0.08;      // m: the spread across the ray the sensor-facing plane stands for
constexpr double kDoubt = 0.1;        // ... and more of it the less the patches round it make a plane
constexpr double kLoose = 0.5;        // m: one farther off it is something else
constexpr double kSteepest = 5.7;     // the shallowest a plane is seen at: 10 deg
constexpr double kClear = 0.6;        // m short of a return: up to there its ray met nothing
constexpr double kOffPlane = 0.15;    // m: a patch this far from the plane counts 0.6, twice as far 0.14
constexpr double kJoin = 2.2;         // m, between two heights
constexpr double kJoinBeams = 2.2;    // directions of the sensor
constexpr double kMaxJoin = 3;        // m
constexpr double kMoved = 0.03, kTurned = 0.9986;   // m, cos(3 deg): less is not drawn again
constexpr double kBand = 3;           // cells: what +-1 stands for in the field
constexpr double kStrip = 1.55;       // cells on each side of what was seen: one height gives a strip of one or two cells
constexpr double kMaxStep = 1;

using Vec = std::array<double, 3>;
Vec operator-(const Vec &a, const Vec &b) { return {a[0] - b[0], a[1] - b[1], a[2] - b[2]}; }
double dot(const Vec &a, const Vec &b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
double length(const Vec &a) { return std::sqrt(dot(a, a)); }
} // namespace

std::int64_t PatchMesher::key(int i, int j, int k)
{
    constexpr std::int64_t kMask = 2097151, kSide = 2097152;   // 21 bits each
    return ((i & kMask) * kSide + (j & kMask)) * kSide + (k & kMask);
}

std::int64_t PatchMesher::bucketOf(const Vec &p) const
{
    return key(int(std::floor(p[0] / kBucket)), int(std::floor(p[1] / kBucket)), int(std::floor(p[2] / kBucket)));
}

// Each patch whose cell is within about `radius` of p
template <typename F> void PatchMesher::around(const Vec &p, double radius, F f)
{
    int lo[3], hi[3];
    for (std::size_t a = 0; a < 3; ++a) {
        lo[a] = int(std::floor((p[a] - radius) / kBucket));
        hi[a] = int(std::floor((p[a] + radius) / kBucket));
    }
    for (int i = lo[0]; i <= hi[0]; ++i)
        for (int j = lo[1]; j <= hi[1]; ++j)
            for (int k = lo[2]; k <= hi[2]; ++k) {
                const auto b = m_buckets.find(key(i, j, k));
                if (b == m_buckets.end()) continue;
                for (const std::int64_t at : b->second) f(m_patches.find(at)->second, at);
            }
}

bool PatchMesher::configure(double cell, int minReadings, double beamStep)
{
    const bool relayout = cell != m_cell || beamStep != m_beamStep;
    const bool refitAll = minReadings != m_minReadings;
    m_cell = cell;
    m_beamStep = beamStep;
    m_minReadings = minReadings;
    if (relayout) reset();
    else if (refitAll)
        for (const auto &[k, c] : m_patches) m_touched.insert(k);
    return relayout;
}

void PatchMesher::reset()
{
    m_patches.clear();
    m_buckets.clear();
    m_touched.clear();
    m_dirty.clear();
    m_order.clear();
    m_drawn.clear();
    m_removed.clear();
}

void PatchMesher::add(const double o[3], const double p[3], int readings)
{
    const Vec at{p[0], p[1], p[2]}, d = at - Vec{o[0], o[1], o[2]};
    const double r = length(d);
    if (!(r > 1e-3)) return;
    clear(o, d, r);
    const std::array<int, 3> cell{int(std::floor(p[0] / m_cell)), int(std::floor(p[1] / m_cell)), int(std::floor(p[2] / m_cell))};
    const std::int64_t k = key(cell[0], cell[1], cell[2]);
    const auto [it, fresh] = m_patches.try_emplace(k);
    Patch &c = it->second;
    if (fresh) {
        c.cell = cell;
        // By the cell, which does not move as the mean does
        m_buckets[bucketOf({(cell[0] + 0.5) * m_cell, (cell[1] + 0.5) * m_cell, (cell[2] + 0.5) * m_cell})].push_back(k);
    }
    if (c.readings >= kMemory) c.through = std::max(0, c.through - 2 * readings);   // seen again: it counts as it would without the cap
    c.readings = std::min(c.readings + readings, kMemory);
    const double f = double(readings) / c.readings;
    for (std::size_t a = 0; a < 3; ++a) {
        c.mean[a] += (at[a] - c.mean[a]) * f;
        c.ray[a] += (d[a] / r - c.ray[a]) * f;
    }
    c.range += (r - c.range) * f;
    // One that has settled is left alone: its plane was fitted to this
    const Vec moved = c.mean - c.fitted;
    if (!c.used || c.readings >= 2 * c.fittedOn || dot(moved, moved) > kMoved * kMoved / 4) m_touched.insert(k);
}

// What is on the way of a ray that went farther is not there, or is no more
void PatchMesher::clear(const double o[3], const Vec &d, double r)
{
    std::int64_t last = 0;
    for (double t = m_cell; t < r - std::max(kClear, 2 * m_cell); t += m_cell / 2) {
        const Vec x{o[0] + d[0] / r * t, o[1] + d[1] / r * t, o[2] + d[2] / r * t};
        const std::int64_t k = key(int(std::floor(x[0] / m_cell)), int(std::floor(x[1] / m_cell)), int(std::floor(x[2] / m_cell)));
        if (k == last) continue;
        last = k;
        const auto it = m_patches.find(k);
        if (it == m_patches.end()) continue;
        Patch &c = it->second;
        // Through it, not beside it
        const Vec q = c.mean - Vec{o[0], o[1], o[2]};
        const double along = dot(q, d) / r, beside2 = dot(q, q) - along * along;
        if (beside2 > m_cell * m_cell / 8) continue;
        // Skimming a roof it passes right over what it meets farther on: gone is only what it ends well behind
        const Vec end = Vec{o[0] + d[0], o[1] + d[1], o[2] + d[2]} - c.p;
        if (c.used && dot(end, c.n) > -kClear / 2) continue;
        ++c.through;
        if (c.used && !standing(c)) m_touched.insert(k);
    }
}

bool PatchMesher::supported(const Patch &c) const
{
    if (!standing(c)) return false;
    int n = 0;
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j)
            for (int k = -1; k <= 1; ++k) {
                const auto it = m_patches.find(key(c.cell[0] + i, c.cell[1] + j, c.cell[2] + k));
                if (it != m_patches.end() && standing(it->second) && (n += it->second.readings) >= m_minReadings) return true;
            }
    return false;
}

void PatchMesher::fit(Patch &c)
{
    const double rl = std::max(1e-6, length(c.ray));
    const Vec ray{c.ray[0] / rl, c.ray[1] / rl, c.ray[2] / rl};
    const double R = std::clamp(kJoinBeams * c.range * m_beamStep, kFit, 3.0);
    c.join = std::clamp(kJoinBeams * c.range * m_beamStep, kJoin, kMaxJoin);
    struct Other {
        Vec p;
        double w;
        double x = 0, y = 0, z = 0, now = 0;   // across the ray and along it; the weight with the plane so far
    };
    std::vector<Other> near;
    around(c.mean, R, [&](const Patch &q, std::int64_t) {
        if (!standing(q)) return;
        const Vec d = q.mean - c.mean;
        const double d2 = dot(d, d);
        if (d2 < R * R) near.push_back({q.mean, std::min(q.readings, 20) * std::exp(-2 * d2 / (R * R))});
    });
    c.fitted = c.mean;
    c.fittedOn = c.readings;
    // How the distance along the ray goes with the place across it: so the plane is never one the sensor
    // could not have seen, edge on, however the returns of one height are scattered
    const Vec side = std::abs(ray[2]) < 0.9 ? Vec{ray[1], -ray[0], 0} : Vec{1, 0, 0};
    const double sl = length(side);
    const Vec h{side[0] / sl, side[1] / sl, side[2] / sl};
    const Vec up{h[1] * ray[2] - h[2] * ray[1], h[2] * ray[0] - h[0] * ray[2], h[0] * ray[1] - h[1] * ray[0]};
    double depth = 0, b = 0, g = 0;   // at the patch, and its slopes along h and up
    double loose = 0;                 // how far off they all are, m^2
    for (int pass = 0; pass < 5; ++pass) {
        const double across = std::sqrt(1 + b * b + g * g);
        double sw = 0, mx = 0, my = 0, mz = 0, all = 0, off2 = 0;
        for (Other &q : near) {
            const Vec d = q.p - c.mean;
            q.x = dot(d, h);
            q.y = dot(d, up);
            q.z = dot(d, ray);
            const double off = (q.z - (pass ? b * q.x + g * q.y : 0)) / across;   // from the plane through this one
            q.now = pass ? q.w * std::exp(-off * off / (2 * kOffPlane * kOffPlane)) : q.w;
            all += q.w;
            off2 += q.w * std::min(off * off, kLoose * kLoose);
            sw += q.now;
            mx += q.now * q.x;
            my += q.now * q.y;
            mz += q.now * q.z;
        }
        if (!(sw > 0)) break;
        mx /= sw;
        my /= sw;
        mz /= sw;
        loose = off2 / all;
        double xx = 0, xy = 0, yy = 0, xz = 0, yz = 0;
        for (const Other &q : near) {
            const double w = q.now / sw, x = q.x - mx, y = q.y - my, z = q.z - mz;
            xx += w * x * x;
            xy += w * x * y;
            yy += w * y * y;
            xz += w * x * z;
            yz += w * y * z;
        }
        const double facing = kFacing * kFacing + kDoubt * loose;
        xx += facing;
        yy += facing;
        const double det = xx * yy - xy * xy;
        b = std::clamp((xz * yy - yz * xy) / det, -kSteepest, kSteepest);
        g = std::clamp((yz * xx - xz * xy) / det, -kSteepest, kSteepest);
        depth = mz - b * mx - g * my;
    }
    const double across = std::sqrt(1 + b * b + g * g), off = std::clamp(depth / across, -m_cell, m_cell);
    for (std::size_t a = 0; a < 3; ++a) c.n[a] = (b * h[a] + g * up[a] - ray[a]) / across;
    for (std::size_t a = 0; a < 3; ++a) c.p[a] = c.mean[a] - off * c.n[a];
}

// The planes of what changed and of what is near it
void PatchMesher::refit()
{
    if (m_touched.empty()) return;
    std::unordered_set<std::int64_t> todo;
    for (const std::int64_t k : m_touched) {
        const auto it = m_patches.find(k);
        if (it == m_patches.end()) continue;
        const Vec p = it->second.mean;
        around(p, kFit, [&](const Patch &q, std::int64_t at) {
            const Vec d = q.mean - p;
            if (dot(d, d) < kFit * kFit) todo.insert(at);
        });
    }
    m_touched.clear();
    for (const std::int64_t k : todo) {
        Patch &c = m_patches.find(k)->second;
        const bool before = c.used;
        const Vec p = c.p, n = c.n;
        if (before && !standing(c)) {
            c.used = false;
            mark(p, std::max(c.join, reachOf(c)) + m_cell);
            continue;
        }
        if (!before && !(c.used = supported(c))) continue;
        fit(c);
        if (before && length(c.p - p) < kMoved && dot(c.n, n) > kTurned) {   // as it is drawn
            c.p = p;
            c.n = n;
            continue;
        }
        mark(c.p, std::max(c.join, reachOf(c)) + m_cell);
    }
}

void PatchMesher::markPlace(int cx, int cy, int cz)
{
    if (m_dirty.insert(SurfaceVolume::chunkKey(cx, cy, cz)).second) m_order.push_back({cx, cy, cz});
}

void PatchMesher::mark(const Vec &p, double reach)
{
    const double span = N * m_cell;
    int lo[3], hi[3];
    for (std::size_t a = 0; a < 3; ++a) {
        lo[a] = int(std::floor((p[a] - reach) / span));
        hi[a] = int(std::floor((p[a] + reach) / span));
    }
    for (int i = lo[0]; i <= hi[0]; ++i)
        for (int j = lo[1]; j <= hi[1]; ++j)
            for (int k = lo[2]; k <= hi[2]; ++k) markPlace(i, j, k);
}

double PatchMesher::reachOf(const Patch &c) const { return c.join / 2 + 1.5 * m_cell; }

// Is there something seen at this place of the surface, on the way from one patch to the next, or on
// both sides of it?
bool PatchMesher::seenAt(const Vec &on, const Vec &n, const Patch &first) const
{
    const double strip2 = kStrip * kStrip * m_cell * m_cell;
    const Vec u0 = first.p - on;
    if (dot(first.n, n) > 0.5 && dot(u0, u0) <= strip2) return true;
    // The nearest to the voxel is that to its place on the surface too, but where two surfaces meet
    const Patch *nearest = dot(first.n, n) > 0.5 ? &first : nullptr;
    double nd2 = nearest ? dot(u0, u0) : kMaxJoin * kMaxJoin;
    if (!nearest) for (const Patch *c : m_near) {
        const Vec d = c->p - on;
        const double d2 = dot(d, d);
        if (d2 >= nd2 || dot(c->n, n) < 0.5) continue;
        nd2 = d2;
        nearest = c;
        if (d2 <= strip2) return true;
    }
    if (!nearest || nd2 > nearest->join * nearest->join) return false;
    const Vec u = nearest->p - on;
    const double nd = std::sqrt(nd2);
    for (const Patch *c : m_near) {
        const Vec w = c->p - on;
        const double l2 = dot(w, w), join = std::max(c->join, nearest->join) - nd;
        if (join <= 0 || l2 > join * join || dot(c->n, n) < 0.5) continue;
        if (dot(u, w) < -0.4 * nd * std::sqrt(l2)) return true;
        const Vec along = c->p - nearest->p;
        const double a2 = dot(along, along), t = a2 > 0 ? -dot(u, along) / a2 : 0;
        const Vec off{u[0] + t * along[0], u[1] + t * along[1], u[2] + t * along[2]};
        if (t > 0 && t < 1 && dot(off, off) <= strip2) return true;
    }
    return false;
}

VolumeMesh PatchMesher::meshPlace(const Place &at)
{
    VolumeMesh out{SurfaceVolume::chunkKey(at.cx, at.cy, at.cz), at.cx, at.cy, at.cz, {}, {}};
    const double v = m_cell, half = (N / 2.0 + 1) * v, limit = kBand * v;
    const Vec mid{(at.cx + 0.5) * N * v, (at.cy + 0.5) * N * v, (at.cz + 0.5) * N * v};
    // The patches that can reach its voxels, and whether any of it is near the surface at all
    m_near.clear();
    const double reach = half + kMaxJoin;
    bool close = false;
    around(mid, reach, [&](const Patch &c, std::int64_t) {
        if (!c.used) return;
        double out2 = 0;
        for (std::size_t a = 0; a < 3; ++a) {
            const double d = std::max(0.0, std::abs(c.p[a] - mid[a]) - half);
            out2 += d * d;
        }
        if (out2 > kMaxJoin * kMaxJoin) return;
        m_near.push_back(&c);
        close = close || out2 < c.join * c.join;
    });
    if (!close) return out;

    // The voxels each of them reaches: first the nearest one of every voxel, then the mean distance from
    // the planes of those that look the same way as it, the nearest counting most
    constexpr int S = SurfaceVolume::Field::kSide;
    constexpr std::size_t kVoxels = S * S * S;
    struct Voxel {
        const Patch *first = nullptr;
        float best = 1e30f, w = 0, dist = 0;
        std::array<float, 3> n{};
    };
    std::vector<Voxel> voxels(kVoxels);
    const double base[3] = {(at.cx * N - 0.5) * v, (at.cy * N - 0.5) * v, (at.cz * N - 0.5) * v};   // the centre of voxel -1
    const auto each = [&](const Patch &c, auto f) {
        const double H = reachOf(c);
        int lo[3], hi[3];
        for (std::size_t a = 0; a < 3; ++a) {
            lo[a] = std::max(0, int(std::ceil((c.p[a] - H - base[a]) / v)));
            hi[a] = std::min(S - 1, int(std::floor((c.p[a] + H - base[a]) / v)));
        }
        for (int k = lo[2]; k <= hi[2]; ++k) {
            const double z = base[2] + k * v - c.p[2];
            for (int j = lo[1]; j <= hi[1]; ++j) {
                const double y = base[1] + j * v - c.p[1], yz = y * y + z * z;
                if (yz > H * H) continue;
                for (int i = lo[0]; i <= hi[0]; ++i) {
                    const double x = base[0] + i * v - c.p[0], d2 = x * x + yz;
                    if (d2 <= H * H) f(voxels[std::size_t((k * S + j) * S + i)], x, y, z, d2 / (H * H), d2);
                }
            }
        }
    };
    for (const Patch *c : m_near)
        each(*c, [c](Voxel &o, double, double, double, double, double d2) {
            if (d2 >= o.best) return;
            o.best = float(d2);
            o.first = c;
        });
    for (const Patch *c : m_near)
        each(*c, [c](Voxel &o, double x, double y, double z, double part, double d2) {
            if (dot(c->n, o.first->n) < -0.2) return;   // the other side of something thin
            const double w = std::min(c->readings, 20) * (1 - part) * (1 - part) / (d2 + 0.05);
            o.w += float(w);
            o.dist += float(w * (c->n[0] * x + c->n[1] * y + c->n[2] * z));
            for (std::size_t a = 0; a < 3; ++a) o.n[a] += float(w * c->n[a]);
        });

    SurfaceVolume::Field f;
    for (int k = 0; k < S; ++k)
        for (int j = 0; j < S; ++j)
            for (int i = 0; i < S; ++i) {
                const std::size_t q = std::size_t((k * S + j) * S + i);   // as Field::at()
                const Voxel &o = voxels[q];
                if (!(o.w > 0)) continue;
                const double dist = o.dist / o.w;
                if (std::abs(dist) > 2 * v) continue;
                Vec n{o.n[0], o.n[1], o.n[2]};
                const double nl = length(n);
                if (!(nl > 0)) continue;
                for (double &a : n) a /= nl;
                const Vec on{base[0] + i * v - dist * n[0], base[1] + j * v - dist * n[1], base[2] + k * v - dist * n[2]};
                if (!seenAt(on, n, *o.first)) continue;
                f.seen[q] = true;
                f.d[q] = float(std::clamp(dist / limit, -1.0, 1.0));
            }
    out.pos = SurfaceVolume::meshField(f, at.cx, at.cy, at.cz, v, kMaxStep);
    return out;
}

SurfaceVolume::Changes PatchMesher::takeChanges(int most)
{
    refit();
    SurfaceVolume::Changes out;
    for (int n = 0; !m_order.empty() && (most <= 0 || n < most); ++n) {
        const Place at = m_order.front();
        m_order.pop_front();
        const std::int64_t k = SurfaceVolume::chunkKey(at.cx, at.cy, at.cz);
        if (!m_dirty.erase(k)) continue;
        VolumeMesh m = meshPlace(at);
        if (!m.pos.empty()) {
            m_drawn.insert_or_assign(k, at);
            out.meshes.push_back(std::move(m));
        } else if (m_drawn.erase(k)) {
            m_removed.push_back(k);
        }
    }
    out.removed = std::exchange(m_removed, {});
    std::erase_if(out.removed, [this](std::int64_t k) { return m_drawn.contains(k); });   // dropped, and back since
    return out;
}

void PatchMesher::drop(std::int64_t k)
{
    const auto it = m_patches.find(k);
    if (it == m_patches.end()) return;
    const auto &cell = it->second.cell;
    const auto b = m_buckets.find(bucketOf({(cell[0] + 0.5) * m_cell, (cell[1] + 0.5) * m_cell, (cell[2] + 0.5) * m_cell}));
    if (b != m_buckets.end()) {
        std::erase(b->second, k);
        if (b->second.empty()) m_buckets.erase(b);
    }
    m_patches.erase(it);
}

void PatchMesher::trim(const double o[3])
{
    const Vec from{o[0], o[1], o[2]};
    std::vector<std::pair<double, std::int64_t>> far;
    if (m_patches.size() > kMaxPatches) {
        for (const auto &[k, c] : m_patches) far.emplace_back(length(c.mean - from), k);
        std::sort(far.begin(), far.end());
        for (std::size_t k = kMaxPatches / 20 * 19; k < far.size(); ++k) drop(far[k].second);
    }
    if (int(m_drawn.size()) <= kMaxChunks) return;
    far.clear();
    const double span = N * m_cell;
    for (const auto &[k, c] : m_drawn) far.emplace_back(length(Vec{(c.cx + 0.5) * span, (c.cy + 0.5) * span, (c.cz + 0.5) * span} - from), k);
    std::sort(far.begin(), far.end());
    for (std::size_t k = std::size_t(kMaxChunks / 20 * 19); k < far.size(); ++k) {
        m_drawn.erase(far[k].second);
        m_dirty.erase(far[k].second);
        m_removed.push_back(far[k].second);
    }
}

} // namespace corv
