// CloudMesher.h - the 3D object the LiDAR cloud can be drawn as: the returns averaged into
// a volume and meshed (LIDAR page, DRAW AS).
//
// The averaging is that of the sonar surfaces of the ROS page. Every tenth of a second each
// cell gets one sample, the mean of the returns that fell in it and of where they were
// measured from, weighted by how many there are (1 return = 1/3 of a sample, 10 ~ 5/6:
// SurfaceTiles); the samples are fused into a volume of signed distances along their rays, a
// running weighted mean per voxel, meshed where it changes sign (SurfaceVolume). So a wall, a
// roof and the ground under it keep their own side, and a point off its neighbours pulls the
// surface less than they do.
//
// Each sample counts on a disc across its ray: a cell and a half for a dense scanner, and for
// one that looks every few degrees (the obstacle map of a DJI aircraft, 5) at least as wide as the
// gap to the next direction at that range, or the voxels between two directions would never be
// seen and nothing would be meshed.
//
// LidarCore owns it, on the client's thread. Coordinates: metres east, north, up from the
// cloud's origin.
#pragma once

#include "scene/SurfaceVolume.h"

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace corv {

class CloudMesher
{
public:
    static constexpr int kMaxChunks = 2048;

    CloudMesher();

    /// cell: voxel size, m; minSamples: samples a voxel needs to be drawn. True: the cell changed and the mesh started over.
    bool configure(double cell, double minSamples);
    /// Angle between two directions of the sensor, rad (0: a dense scanner).
    void setBeamStep(double rad) { m_beamStep = rad; }
    void reset();

    /// A return at (e, n, u) measured from o; averaged with the others of its cell until flush().
    void add(const double o[3], double e, double n, double u);
    /// Fuse what came since the last flush.
    void flush();
    /// A point kept from before put back in (another cell size), trim() after a batch: one sample when it
    /// stands for a voxel of the map, else the single return it is.
    void restore(const float o[3], const float p[3], bool whole);
    /// Past the budget, drop what is farthest from o.
    void trim(const double o[3]) { m_volume.trim(o); }

    SurfaceVolume::Changes takeChanges(int most) { return m_volume.takeChanges(most); }
    const SurfaceVolume &volume() const { return m_volume; }

private:
    struct Slot {
        double o[3] = {0, 0, 0}, p[3] = {0, 0, 0};   // sums
        int n = 0;
    };
    double radius(const double o[3], const double p[3]) const;

    SurfaceVolume m_volume;
    double m_beamStep = 0;
    std::unordered_map<std::int64_t, int> m_index;
    std::vector<Slot> m_slots;
};

} // namespace corv
