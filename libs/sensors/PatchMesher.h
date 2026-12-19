// PatchMesher.h - the mesh of a sensor that sees one height at a time: the obstacle map of a
// DJI aircraft, 72 directions in the plane of the aircraft, and the ground right below it.
//
// CloudMesher takes a return for a small disc facing the sensor. That is right for a scanner that
// covers what it sees; of a map of one height it makes a low wall at each height, and of a roof,
// steps. Here what is looked at is taken for what it mostly is, fairly regular surfaces: fronts, pitched
// roofs, ground.
//
// Zones. The returns that fall in a cell are averaged into one patch: a place, the direction it was
// looked at from, and how many readings are behind it. One is used when the patches of its cell and of those
// beside it have `minReadings` together: a reading by itself is not a surface.
//
// And one that rays went through, to something farther, twice as often as they stopped there is gone: what
// passed by, and the ranges that jump between two things.
//
// Slope. Each patch lies on the plane that fits best the patches round it, as the distance along its ray goes
// with the place across it: never a plane the ray would lie in, which nobody could have seen. Those off the
// plane count less and less (two fronts that meet keep their edge). As long as they are all at one height nothing tells
// the slope, and the surface is taken to face the sensor: upright where a horizontal direction
// met it, level under the aircraft. That is a weak belief (kFacing), stronger where the patches make no plane: a second height a few tens of
// centimetres away outweighs it, and the plane takes the slope the two heights show, steep for a front,
// shallow for a roof.
//
// Surface. The distance of a voxel from the surface is the mean of its distances from the planes of the
// patches round it, the nearest counting most; the mesh is where it is zero (SurfaceVolume::meshField).
// It is drawn within a cell and a half of a patch - so one height alone gives a strip as high as a cell
// or two - and between patches that have it between them and are no farther apart than kJoin, or than
// two directions of the sensor are at that range. Never past the edge of what was seen.
//
// LidarCore owns it, on the client's thread. Coordinates: metres east, north, up from the cloud's origin.
#pragma once

#include "scene/SurfaceVolume.h"

#include <array>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace corv {

class PatchMesher
{
public:
    static constexpr int kMaxChunks = 2048;
    static constexpr std::size_t kMaxPatches = 200000;

    /// cell: size of a patch and of the voxels, m; minReadings: see above; beamStep: rad between two directions.
    /// True: the cell changed and the mesh started over.
    bool configure(double cell, int minReadings, double beamStep);
    void reset();

    /// A return at p measured from o, itself the mean of `readings`.
    void add(const double o[3], const double p[3], int readings = 1);
    /// Past the budget, drop what is farthest from o.
    void trim(const double o[3]);

    /// The chunks that changed, meshed again: at most `most`, the longest waiting first (0: all).
    SurfaceVolume::Changes takeChanges(int most = 0);

    int patches() const { return int(m_patches.size()); }
    int chunks() const { return int(m_drawn.size()); }

private:
    using Vec = std::array<double, 3>;
    struct Patch {
        Vec mean{}, ray{};        // running means: the place, the direction it was seen along
        double range = 0;
        int readings = 0;
        int through = 0;          // rays that went through it, farther
        std::array<int, 3> cell{};
        bool used = false;
        Vec p{}, n{};             // on its plane, and the plane's normal, towards the sensor
        Vec fitted{};             // the mean, and its readings, the plane was last fitted to
        int fittedOn = 0;
        double join = 0;          // how far apart another one may be and still be joined to it
    };
    struct Place {
        int cx, cy, cz;
    };
    static std::int64_t key(int i, int j, int k);
    std::int64_t bucketOf(const Vec &p) const;
    template <typename F> void around(const Vec &p, double radius, F f);
    static bool standing(const Patch &c) { return c.through <= 2 * c.readings; }
    void clear(const double o[3], const Vec &d, double r);
    bool supported(const Patch &c) const;
    void fit(Patch &c);
    void refit();
    void mark(const Vec &p, double reach);
    void markPlace(int cx, int cy, int cz);
    void drop(std::int64_t k);
    double reachOf(const Patch &c) const;
    bool seenAt(const Vec &on, const Vec &n, const Patch &first) const;
    VolumeMesh meshPlace(const Place &at);

    double m_cell = 0.3, m_beamStep = 0;
    int m_minReadings = 6;
    std::unordered_map<std::int64_t, Patch> m_patches;
    std::unordered_map<std::int64_t, std::vector<std::int64_t>> m_buckets;   // the patches of each cube of kBucket
    std::unordered_set<std::int64_t> m_touched;
    std::unordered_set<std::int64_t> m_dirty;
    std::deque<Place> m_order;
    std::unordered_map<std::int64_t, Place> m_drawn;
    std::vector<std::int64_t> m_removed;
    std::vector<const Patch *> m_near;   // meshPlace(), reused
};

} // namespace corv
