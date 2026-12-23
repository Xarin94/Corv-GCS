#include "scene/SurfaceVolume.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace corv {

namespace {
constexpr int kBias = 32768;
constexpr int kTruncCells = 3;   // truncation band: +-3 voxels

inline int floorDiv(int a, int b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// The 12 edges of a cube, corners numbered n = x + 2y + 4z
constexpr int kEdges[12][2] = {{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3}, {4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
} // namespace

std::int64_t SurfaceVolume::chunkKey(int cx, int cy, int cz)
{
    return (std::int64_t(cx + kBias) * 65536 + (cy + kBias)) * 65536 + (cz + kBias);
}

SurfaceVolume::SurfaceVolume() { reset(); }

bool SurfaceVolume::configure(double cell, double memory, double maxChunks)
{
    bool relayout = false;
    if (std::isfinite(cell) && cell > 0 && cell != m_cell) {
        m_cell = cell;
        relayout = true;
    }
    if (std::isfinite(memory) && memory >= 1) m_memory = std::min(255, int(std::lround(memory)));
    if (std::isfinite(maxChunks) && maxChunks >= 8) m_maxChunks = int(std::lround(maxChunks));
    if (relayout) reset();
    return relayout;
}

void SurfaceVolume::reset()
{
    m_chunks.clear();
    m_dirty.clear();
    m_order.clear();
    m_removed.clear();
}

void SurfaceVolume::setMeshing(double minSamples, double maxStep)
{
    const int w = std::isfinite(minSamples) ? std::clamp(int(std::lround(minSamples * kUnit)), 1, 255 * kUnit) : 1;
    const float s = std::isfinite(maxStep) && maxStep > 0 ? float(maxStep) : 0.f;
    if (w == m_minWeight && s == m_maxStep) return;
    m_minWeight = w;
    m_maxStep = s;
    for (const auto &[key, c] : m_chunks) markDirty(key);
}

void SurfaceVolume::markDirty(std::int64_t key)
{
    if (m_dirty.insert(key).second) m_order.push_back(key);
}

SurfaceVolume::Chunk *SurfaceVolume::chunk(int cx, int cy, int cz, bool create)
{
    const std::int64_t key = chunkKey(cx, cy, cz);
    auto it = m_chunks.find(key);
    if (it != m_chunks.end()) return it->second.get();
    if (!create) return nullptr;
    auto c = std::make_unique<Chunk>();
    c->key = key;
    c->cx = cx;
    c->cy = cy;
    c->cz = cz;
    Chunk *p = c.get();
    m_chunks.emplace(key, std::move(c));
    return p;
}

const SurfaceVolume::Chunk *SurfaceVolume::findChunk(int cx, int cy, int cz) const
{
    auto it = m_chunks.find(chunkKey(cx, cy, cz));
    return it == m_chunks.end() ? nullptr : it->second.get();
}

// Distance of voxel (i, j, k); false if never observed
bool SurfaceVolume::voxel(int i, int j, int k, float *d) const
{
    const int cx = floorDiv(i, kChunk), cy = floorDiv(j, kChunk), cz = floorDiv(k, kChunk);
    const Chunk *c = findChunk(cx, cy, cz);
    if (!c) return false;
    const int p = ((k - cz * kChunk) * kChunk + (j - cy * kChunk)) * kChunk + (i - cx * kChunk);
    if (c->w[std::size_t(p)] < m_minWeight) return false;
    *d = c->d[std::size_t(p)];
    return true;
}

int SurfaceVolume::integrate(const double o[3], const double *enu, int count)
{
    const double v = m_cell, mu = kTruncCells * v, step = v / 2;
    const int mem = m_memory * kUnit;
    int used = 0;
    for (int q = 0; q < count; ++q) {
        const double dx = enu[q * 3] - o[0], dy = enu[q * 3 + 1] - o[1], dz = enu[q * 3 + 2] - o[2];
        const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!(r > 1e-3)) continue;
        const double ux = dx / r, uy = dy / r, uz = dz / r;
        std::int64_t lastKey = -1;
        int lastP = -1;
        for (double t = std::max(0.0, r - mu); t <= r + mu; t += step) {
            const int i = int(std::floor((o[0] + ux * t) / v)), j = int(std::floor((o[1] + uy * t) / v)), k = int(std::floor((o[2] + uz * t) / v));
            const int cx = floorDiv(i, kChunk), cy = floorDiv(j, kChunk), cz = floorDiv(k, kChunk);
            Chunk *c = chunk(cx, cy, cz, true);
            const int li = i - cx * kChunk, lj = j - cy * kChunk, lk = k - cz * kChunk;
            const int p = (lk * kChunk + lj) * kChunk + li;
            if (c->key == lastKey && p == lastP) continue;
            lastKey = c->key;
            lastP = p;
            // Signed distance of the voxel centre along the ray
            const double along = ((i + 0.5) * v - o[0]) * ux + ((j + 0.5) * v - o[1]) * uy + ((k + 0.5) * v - o[2]) * uz;
            const double sdf = std::max(-1.0, std::min(1.0, (r - along) / mu));
            const int W = c->w[std::size_t(p)] + kUnit;
            c->d[std::size_t(p)] += float((sdf - c->d[std::size_t(p)]) * kUnit / W);
            c->w[std::size_t(p)] = std::uint16_t(std::min(W, mem));
            touch(*c, li, lj, lk);
        }
        ++used;
    }
    trim(o);
    return used;
}

void SurfaceVolume::trim(const double o[3])
{
    if (int(m_chunks.size()) > m_maxChunks) evict(o);
}

// The voxels of a cylinder along the ray, from r - TRUNC to r + TRUNC, RADIUS wide: the
// signed distance is the one along the ray, the weight (1 - (d / RADIUS)^2)^2 at a distance d
// from it, less and less behind the surface
void SurfaceVolume::fuse(const double o[3], const double p[3], double weight, double radius)
{
    const double v = m_cell, mu = kTruncCells * v, dx = p[0] - o[0], dy = p[1] - o[1], dz = p[2] - o[2];
    const double r = std::sqrt(dx * dx + dy * dy + dz * dz);
    if (!(r > 1e-3) || !(weight > 0)) return;
    const double ray[3] = {dx / r, dy / r, dz / r}, R = std::max(radius, v), R2 = R * R;
    const double t0 = std::max(0.0, r - mu), t1 = r + mu;
    int lo[3], hi[3];
    for (int a = 0; a < 3; ++a) {
        const double p0 = o[a] + ray[a] * t0, p1 = o[a] + ray[a] * t1;
        const double side = R * std::sqrt(std::max(0.0, 1 - ray[a] * ray[a]));   // of a disc, along this axis
        lo[a] = int(std::floor((std::min(p0, p1) - side) / v));
        hi[a] = int(std::floor((std::max(p0, p1) + side) / v));
    }
    // The chunks it reaches (two a side, rarely more), each looked up once
    int c0[3], n[3];
    for (int a = 0; a < 3; ++a) {
        c0[a] = floorDiv(lo[a], kChunk);
        n[a] = floorDiv(hi[a], kChunk) - c0[a] + 1;
    }
    std::vector<Reach> &reach = m_reach;
    reach.assign(std::size_t(n[0] * n[1] * n[2]), {});

    const int mem = m_memory * kUnit;
    const double across = 1 - ray[0] * ray[0];
    for (int k = lo[2]; k <= hi[2]; ++k)
        for (int j = lo[1]; j <= hi[1]; ++j) {
            const double y = (j + 0.5) * v - o[1], z = (k + 0.5) * v - o[2];
            const double yz = y * ray[1] + z * ray[2], yz2 = y * y + z * z;
            // The stretch of this row inside the cylinder: across x^2 - 2 ray.x yz x + yz2 - yz^2 < R^2
            int i0 = lo[0], i1 = hi[0];
            if (across > 1e-6) {
                const double h = ray[0] * yz, disc = h * h - across * (yz2 - yz * yz - R2);
                if (disc <= 0) continue;
                const double s = std::sqrt(disc);
                i0 = std::max(i0, int(std::floor(((h - s) / across + o[0]) / v - 0.5)));
                i1 = std::min(i1, int(std::ceil(((h + s) / across + o[0]) / v - 0.5)));
            }
            const int cy = floorDiv(j, kChunk), cz = floorDiv(k, kChunk), lj = j - cy * kChunk, lk = k - cz * kChunk;
            for (int i = i0; i <= i1; ++i) {
                const double x = (i + 0.5) * v - o[0], along = x * ray[0] + yz;
                if (along < t0 || along > t1) continue;
                const double off = (x * x + yz2 - along * along) / R2;
                if (off >= 1) continue;
                const double behind = along > r ? 1 - (along - r) / mu : 1;
                const int w = int(std::lround(weight * kUnit * (1 - off) * (1 - off) * behind));
                if (w <= 0) continue;
                const int cx = floorDiv(i, kChunk), li = i - cx * kChunk;
                Reach &at = reach[std::size_t(((cz - c0[2]) * n[1] + cy - c0[1]) * n[0] + cx - c0[0])];
                if (!at.c) at.c = chunk(cx, cy, cz, true);
                const std::size_t q = std::size_t((lk * kChunk + lj) * kChunk + li);
                const float sdf = float(std::clamp((r - along) / mu, -1.0, 1.0));
                const int W = at.c->w[q] + w;
                at.c->d[q] += (sdf - at.c->d[q]) * float(w) / float(W);
                at.c->w[q] = std::uint16_t(std::min(W, mem));
                const int l[3] = {li, lj, lk};
                for (int a = 0; a < 3; ++a) {
                    at.lo[a] = std::min(at.lo[a], l[a]);
                    at.hi[a] = std::max(at.hi[a], l[a]);
                }
            }
        }
    // The chunks to mesh again: these, and those beyond a face one of their voxels is on
    for (const Reach &at : reach) {
        if (!at.c) continue;
        for (int a = at.lo[0] == 0 ? -1 : 0; a <= (at.hi[0] == kChunk - 1 ? 1 : 0); ++a)
            for (int b = at.lo[1] == 0 ? -1 : 0; b <= (at.hi[1] == kChunk - 1 ? 1 : 0); ++b)
                for (int d = at.lo[2] == 0 ? -1 : 0; d <= (at.hi[2] == kChunk - 1 ? 1 : 0); ++d)
                    markDirty(chunkKey(at.c->cx + a, at.c->cy + b, at.c->cz + d));
    }
}

// A voxel on a chunk's face also changes the mesh of the chunk beyond that
// face: the cubes straddling the two chunks use voxels of both
void SurfaceVolume::touch(const Chunk &c, int li, int lj, int lk)
{
    markDirty(c.key);
    auto side = [](int l, int *out) {
        out[0] = 0;
        if (l == 0) { out[1] = -1; return 2; }
        if (l == kChunk - 1) { out[1] = 1; return 2; }
        return 1;
    };
    int sx[2], sy[2], sz[2];
    const int nx = side(li, sx), ny = side(lj, sy), nz = side(lk, sz);
    if (nx + ny + nz == 3) return;
    for (int a = 0; a < nx; ++a)
        for (int b = 0; b < ny; ++b)
            for (int d = 0; d < nz; ++d)
                if (sx[a] || sy[b] || sz[d]) markDirty(chunkKey(c.cx + sx[a], c.cy + sy[b], c.cz + sz[d]));
}

void SurfaceVolume::evict(const double o[3])
{
    const double span = kChunk * m_cell;
    std::vector<std::pair<Chunk *, double>> list;
    list.reserve(m_chunks.size());
    for (const auto &[key, c] : m_chunks) {
        const double dx = (c->cx + 0.5) * span - o[0], dy = (c->cy + 0.5) * span - o[1], dz = (c->cz + 0.5) * span - o[2];
        list.emplace_back(c.get(), dx * dx + dy * dy + dz * dz);
    }
    std::sort(list.begin(), list.end(), [](const auto &a, const auto &b) { return a.second < b.second; });
    for (std::size_t k = std::size_t(std::floor(m_maxChunks * 0.95)); k < list.size(); ++k) {
        const std::int64_t key = list[k].first->key;
        m_dirty.erase(key);
        m_removed.push_back(key);
        m_chunks.erase(key);
    }
}

std::vector<float> SurfaceVolume::meshChunk(const Chunk &c) const
{
    Field f;
    for (int k = -1; k <= kChunk; ++k)
        for (int j = -1; j <= kChunk; ++j)
            for (int i = -1; i <= kChunk; ++i) {
                const std::size_t q = Field::at(i, j, k);
                f.seen[q] = voxel(c.cx * kChunk + i, c.cy * kChunk + j, c.cz * kChunk + k, &f.d[q]);
            }
    return meshField(f, c.cx, c.cy, c.cz, m_cell, m_maxStep);
}

std::vector<float> SurfaceVolume::meshField(const Field &f, int cx, int cy, int cz, double cell, double maxStep)
{
    const double v = cell;
    const int i0 = cx * kChunk, j0 = cy * kChunk, k0 = cz * kChunk;
    const auto voxel = [&](int i, int j, int k, float *d) {
        const std::size_t q = Field::at(i - i0, j - j0, k - k0);
        *d = f.d[q];
        return f.seen[q];
    };
    constexpr int E = kChunk + 2;
    // Vertex of the cube whose lowest voxel is (i, j, k): 0 not computed, 1 none, 2 computed
    std::vector<std::uint8_t> state(std::size_t(E * E * E), 0);
    std::vector<std::array<float, 3>> verts(std::size_t(E * E * E));
    auto cubeVertex = [&](int i, int j, int k) -> const std::array<float, 3> * {
        const int key = ((i - i0 + 1) * E + (j - j0 + 1)) * E + (k - k0 + 1);
        if (key < 0 || key >= E * E * E) return nullptr;
        if (state[std::size_t(key)] == 1) return nullptr;
        if (state[std::size_t(key)] == 2) return &verts[std::size_t(key)];
        float corner[8];
        int mask = 0;
        bool ok = true;
        for (int n = 0; n < 8; ++n) {
            if (!voxel(i + (n & 1), j + ((n >> 1) & 1), k + ((n >> 2) & 1), &corner[n])) {
                ok = false;
                break;
            }
            if (corner[n] < 0) mask |= 1 << n;
        }
        if (!ok || mask == 0 || mask == 255) {
            state[std::size_t(key)] = 1;
            return nullptr;
        }
        double sx = 0, sy = 0, sz = 0;
        int m = 0;
        for (const auto &e : kEdges) {
            const int a = e[0], b = e[1];
            const float da = corner[a], db = corner[b];
            if ((da < 0) == (db < 0)) continue;
            const double t = da / (da - db);
            sx += (a & 1) + t * ((b & 1) - (a & 1));
            sy += ((a >> 1) & 1) + t * (((b >> 1) & 1) - ((a >> 1) & 1));
            sz += ((a >> 2) & 1) + t * (((b >> 2) & 1) - ((a >> 2) & 1));
            ++m;
        }
        verts[std::size_t(key)] = {float((i + 0.5 + sx / m) * v), float((j + 0.5 + sy / m) * v), float((k + 0.5 + sz / m) * v)};
        state[std::size_t(key)] = 2;
        return &verts[std::size_t(key)];
    };
    // Does the surface go between these two?
    const float widest = maxStep > 0 ? float(maxStep) : 3.f;
    auto crosses = [widest](float a, float b) { return (a < 0) != (b < 0) && std::abs(a - b) <= widest; };
    std::vector<float> tris;
    auto quad = [&](const std::array<float, 3> *a, const std::array<float, 3> *b, const std::array<float, 3> *cc, const std::array<float, 3> *d) {
        if (!a || !b || !cc || !d) return;
        for (const auto *p : {a, b, cc, a, cc, d}) tris.insert(tris.end(), p->begin(), p->end());
    };
    // Every voxel edge of this chunk along +x, +y, +z that changes sign
    for (int k = k0; k < k0 + kChunk; ++k)
        for (int j = j0; j < j0 + kChunk; ++j)
            for (int i = i0; i < i0 + kChunk; ++i) {
                float d0, dxv, dyv, dzv;
                if (!voxel(i, j, k, &d0)) continue;
                if (voxel(i + 1, j, k, &dxv) && crosses(d0, dxv))
                    quad(cubeVertex(i, j - 1, k - 1), cubeVertex(i, j, k - 1), cubeVertex(i, j, k), cubeVertex(i, j - 1, k));
                if (voxel(i, j + 1, k, &dyv) && crosses(d0, dyv))
                    quad(cubeVertex(i - 1, j, k - 1), cubeVertex(i, j, k - 1), cubeVertex(i, j, k), cubeVertex(i - 1, j, k));
                if (voxel(i, j, k + 1, &dzv) && crosses(d0, dzv))
                    quad(cubeVertex(i - 1, j - 1, k), cubeVertex(i, j - 1, k), cubeVertex(i, j, k), cubeVertex(i - 1, j, k));
            }
    return tris;
}

SurfaceVolume::Changes SurfaceVolume::takeChanges(int most)
{
    Changes out;
    while (!m_order.empty() && (most <= 0 || int(out.meshes.size()) < most)) {
        const std::int64_t key = m_order.front();
        m_order.pop_front();
        if (!m_dirty.erase(key)) continue;   // dropped with its chunk
        auto it = m_chunks.find(key);
        if (it == m_chunks.end()) continue;
        const Chunk &c = *it->second;
        out.meshes.push_back({key, c.cx, c.cy, c.cz, meshChunk(c), {}});
    }
    out.removed = std::move(m_removed);
    m_removed.clear();
    return out;
}

SurfaceVolume::Changes SurfaceVolume::takeAll()
{
    for (const auto &[key, c] : m_chunks) markDirty(key);
    m_removed.clear();
    return takeChanges();
}

} // namespace corv
