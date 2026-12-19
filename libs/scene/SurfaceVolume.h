// SurfaceVolume.h - 3D surface of a cave from sonar / LiDAR returns (TSDF;
// port of js/ros/SurfaceVolume.js).
//
// A height field holds one surface per column: right for terrain and sea bed,
// wrong in a cave, a shaft or under an overhang, where the floor, the walls
// and the ceiling share columns. Here the space is cut into voxels (CELL, 30 cm
// by default) holding a truncated signed distance to the surface, averaged
// over the returns - positive on the open side, negative behind the rock - and
// the mesh is where it changes sign. Every wall comes out with its own
// orientation, nothing has to be told which way it faces.
//
// Integration (KinectFusion's TSDF, as cave and ship-hull sonar mappers use
// it). For a return at range r from the sensor, the voxels the ray crosses
// from r - TRUNC to r + TRUNC get the sample clamp((r - t) / TRUNC, -1, 1),
// t their distance along the ray; each voxel keeps a weighted running mean of
// at most MEMORY samples, like the 2D cells (SurfaceTiles). Free water far
// in front of the surface is not carved: only the band around it matters.
//
// Scattered returns (fuse(), the LiDAR cloud). Where the rays are farther apart
// than the voxels, each return counts on a disc across its ray as well, with a
// weight that falls from its centre to its edge (and behind the surface, so that
// a thin object seen from both sides keeps both): a voxel between two returns is
// the weighted mean of the two. Weights are kept in 1/256 of a sample.
//
// Meshing (surface nets). In each cube of 8 neighbouring voxels, all of them
// observed, whose signs differ, one vertex at the mean of its edges' zero
// crossings; each voxel edge that changes sign joins the four cubes around it
// into a quad, two triangles. Voxels are grouped in chunks of 16^3 (4.8 m at
// 30 cm); a chunk is meshed again when it or a neighbour it borders changes,
// and only those meshes travel to the renderer.
//
// Coordinates: metres east, north, up from the caller's anchor.
#pragma once

#include <array>
#include <cstdint>
#include <deque>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace corv {

/// A chunk's mesh as it leaves the volume: triangles, x y z per vertex, three vertices a triangle.
struct VolumeMesh {
    std::int64_t key = 0;
    int cx = 0, cy = 0, cz = 0;
    std::vector<float> pos;
    std::vector<float> rough;   // per vertex, RosSurfaceData::normalSpread(); empty: worked out where it is drawn
};

class SurfaceVolume
{
public:
    static constexpr int kChunk = 16;
    static constexpr int kN3 = kChunk * kChunk * kChunk;
    static constexpr int kUnit = 256;   // of the stored weights: one sample
    static std::int64_t chunkKey(int cx, int cy, int cz);

    struct Chunk {
        std::int64_t key = 0;
        int cx = 0, cy = 0, cz = 0;
        std::array<float, kN3> d{};
        std::array<std::uint16_t, kN3> w{};   // samples x kUnit
    };
    /// The distances a chunk is meshed from: its voxels and one more on each side, -1 to kChunk.
    struct Field {
        static constexpr int kSide = kChunk + 2;
        std::array<float, kSide * kSide * kSide> d{};
        std::array<bool, kSide * kSide * kSide> seen{};
        static std::size_t at(int i, int j, int k) { return std::size_t(((k + 1) * kSide + j + 1) * kSide + i + 1); }
    };
    struct Changes {
        std::vector<VolumeMesh> meshes;
        std::vector<std::int64_t> removed;
    };

    SurfaceVolume();

    /// cell: voxel size, m; memory: samples a voxel averages over (<= 255); maxChunks: chunks kept (16^3 voxels, 24 KB each).
    bool configure(double cell, double memory, double maxChunks);
    /// Samples a voxel needs to count as observed (0: any), and the widest step of the distance between
    /// two neighbours that is a surface: more is the edge between two things, left open (0: any step).
    void setMeshing(double minSamples, double maxStep);
    void reset();

    /// Fuse the returns of one message seen from sensor position o (e, n, u). Returns the returns used.
    int integrate(const double o[3], const double *enu, int count);
    /// Fuse one return p seen from o, of `weight` samples at its centre, over a disc of `radius` metres.
    void fuse(const double o[3], const double p[3], double weight, double radius);
    /// Drop the chunks farthest from o past the budget (integrate() does it by itself).
    void trim(const double o[3]);

    /// Surface nets mesh of one chunk: x y z per vertex (metres from the anchor), not indexed.
    std::vector<float> meshChunk(const Chunk &c) const;
    /// The same of any field, of voxels of `cell` metres; maxStep as setMeshing().
    static std::vector<float> meshField(const Field &f, int cx, int cy, int cz, double cell, double maxStep);

    /// The chunks that changed, meshed again: at most `most` of them, the longest waiting first (0: all).
    Changes takeChanges(int most = 0);
    Changes takeAll();
    /// Chunks waiting to be meshed.
    int waiting() const { return int(m_dirty.size()); }

    int size() const { return int(m_chunks.size()); }
    double cell() const { return m_cell; }
    int maxChunks() const { return m_maxChunks; }
    const std::unordered_map<std::int64_t, std::unique_ptr<Chunk>> &chunks() const { return m_chunks; }

private:
    Chunk *chunk(int cx, int cy, int cz, bool create);
    const Chunk *findChunk(int cx, int cy, int cz) const;
    bool voxel(int i, int j, int k, float *d) const;
    void touch(const Chunk &c, int li, int lj, int lk);
    void markDirty(std::int64_t key);
    void evict(const double o[3]);

    double m_cell = 0.3;
    int m_memory = 20;
    int m_maxChunks = 1024;
    int m_minWeight = 1;       // x kUnit
    float m_maxStep = 0;       // of the normalised distance
    std::unordered_map<std::int64_t, std::unique_ptr<Chunk>> m_chunks;
    std::unordered_set<std::int64_t> m_dirty;
    std::deque<std::int64_t> m_order;   // the dirty ones, as they came
    std::vector<std::int64_t> m_removed;
    struct Reach {   // a chunk one return reaches, and the voxels changed in it (fuse, reused)
        Chunk *c = nullptr;
        int lo[3] = {kChunk, kChunk, kChunk}, hi[3] = {-1, -1, -1};
    };
    std::vector<Reach> m_reach;
};

} // namespace corv
