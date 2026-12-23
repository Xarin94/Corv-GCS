#include "sensors/CloudMesher.h"

#include <algorithm>
#include <cmath>

namespace corv {

namespace {
constexpr double kMemory = 20;        // samples a voxel averages over, as the ROS surfaces by default
constexpr double kMaxStep = 1.0;      // of the normalised distance between two voxels: more is an edge, not a surface
constexpr double kDiscCells = 1.5;    // radius of a sample, cells: of a dense scanner
constexpr double kThinDiscCells = 2.5;   // ... of one with few directions: a single pass along a wall has no holes
constexpr double kMaxRadiusCells = 5; // ... and at most
constexpr std::size_t kMaxSamples = 5000;   // fused at each flush, evenly among the cells that have one: ~15 % of a core
constexpr double kSingle = 1 / 3.0;   // n / (n + 2) of one return
} // namespace

CloudMesher::CloudMesher()
{
    m_volume.configure(0.3, kMemory, kMaxChunks);
    m_volume.setMeshing(1, kMaxStep);
}

bool CloudMesher::configure(double cell, double minSamples)
{
    const bool relayout = m_volume.configure(cell, kMemory, kMaxChunks);
    m_volume.setMeshing(minSamples, kMaxStep);
    if (relayout) reset();
    return relayout;
}

void CloudMesher::reset()
{
    m_volume.reset();
    m_index.clear();
    m_slots.clear();
}

void CloudMesher::add(const double o[3], double e, double n, double u)
{
    const double v = m_volume.cell(), p[3] = {e, n, u};
    std::int64_t key = 0;
    for (const double x : p) key = key * 2097152 + (std::int64_t(std::floor(x / v)) & 2097151);
    const auto [it, fresh] = m_index.try_emplace(key, int(m_slots.size()));
    if (fresh) m_slots.emplace_back();
    Slot &s = m_slots[std::size_t(it->second)];
    for (int a = 0; a < 3; ++a) {
        s.o[a] += o[a];
        s.p[a] += p[a];
    }
    ++s.n;
}

double CloudMesher::radius(const double o[3], const double p[3]) const
{
    const double v = m_volume.cell();
    const double r = std::sqrt((p[0] - o[0]) * (p[0] - o[0]) + (p[1] - o[1]) * (p[1] - o[1]) + (p[2] - o[2]) * (p[2] - o[2]));
    return std::clamp(r * m_beamStep, (m_beamStep > 0 ? kThinDiscCells : kDiscCells) * v, kMaxRadiusCells * v);
}

void CloudMesher::flush()
{
    if (m_slots.empty()) return;
    double last[3] = {0, 0, 0};
    const std::size_t step = (m_slots.size() + kMaxSamples - 1) / kMaxSamples;
    for (std::size_t k = 0; k < m_slots.size(); k += step) {
        const Slot &s = m_slots[k];
        double p[3];
        for (int a = 0; a < 3; ++a) {
            last[a] = s.o[a] / s.n;
            p[a] = s.p[a] / s.n;
        }
        m_volume.fuse(last, p, s.n / (s.n + 2.0), radius(last, p));
    }
    m_volume.trim(last);
    m_index.clear();
    m_slots.clear();
}

void CloudMesher::restore(const float o[3], const float p[3], bool whole)
{
    const double from[3] = {o[0], o[1], o[2]}, at[3] = {p[0], p[1], p[2]};
    m_volume.fuse(from, at, whole ? 1 : kSingle, radius(from, at));
}

} // namespace corv
