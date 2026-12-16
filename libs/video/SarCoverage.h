// SarCoverage.h - SAR SURVEY: which ground the camera has already shown, and how finely.
//
// The ground is cut into cells of 2 m, in tiles of 64 x 64 made where the camera looks. look()
// takes one moment of the camera - where it is, where it points, its lens, the width of its
// picture - and for every cell in the picture works out the ground resolution there: the metres
// of ground one pixel covers along its worst direction, from the derivatives of the projection
// on the slope of the ground. So a point far off, or seen at a grazing angle, counts for what
// the picture really shows of it, and not for the height of flight. A cell behind a ridge is not
// seen. Each cell keeps the best resolution it was ever seen at: what counts as checked is
// asked for afterwards, and another minimum needs no second flight.
//
// The elevation data are sampled every 16 m: height and slope, and the line of sight from each
// of those blocks to the camera. Tiles that cannot get any better from where the camera is are
// skipped, so hovering over the same ground costs nothing.
//
// Metres east and north of the anchor, the place of the first look. No Qt GUI; one thread at a time.
#pragma once

#include "video/CameraGeo.h"

#include <array>
#include <cstdint>
#include <memory>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace corv {

class SarCoverage
{
public:
    static constexpr double kCellM = 2;
    static constexpr int kTile = 64;                  // cells a side: 128 m
    static constexpr int kCells = kTile * kTile;
    static constexpr int kMaxTiles = 16384;           // 268 km2, 134 MB
    static constexpr double kMaxGsdM = 1;             // coarser than a metre a pixel is not kept
    static constexpr double kMaxRangeM = 3000;
    static constexpr double kMinAboveGroundM = 2;     // lower the vehicle is standing, not searching
    static constexpr std::uint16_t kUnseen = 65535;

    struct Look {
        camgeo::CameraModel camera;
        camgeo::CameraPose pose;
        double aspect = 16.0 / 9.0;   // of the picture
        int widthPx = 1920;
    };
    enum class Outcome { Ok, NoData, OnGround, NoGround, Full };
    struct Result {
        Outcome outcome = Outcome::NoData;
        double centreGsdM = 0;        // at the middle of the picture, 0: not on the ground
        double finestGsdM = 0;        // the best of the picture, 0: nothing seen
        int seen = 0;                 // cells in the picture, finer than kMaxGsdM
    };
    struct Tile {
        int tx = 0, ty = 0;
        std::array<std::uint16_t, kCells> gsd;   // best so far, mm a pixel; row 0 south
        std::uint16_t worst = kUnseen;           // of them all
        // The ground, by blocks of 8 x 8 cells
        static constexpr int kBlocks = kTile / 8;
        std::array<float, kBlocks * kBlocks> h, slopeE, slopeN;
        bool ground = false;                     // ... read whole
        Tile() { gsd.fill(kUnseen); }
    };

    Result look(const Look &l, const camgeo::ElevationFn &ground);
    void reset();

    bool anchored() const { return m_anchored; }
    double anchorLat() const { return m_lat0; }
    double anchorLon() const { return m_lon0; }
    /// The ground shown at `gsdM` metres a pixel or finer, m2.
    double checkedM2(double gsdM) const;
    /// The best resolution at a point, m a pixel; nullopt: not seen.
    std::optional<double> at(double lat, double lon) const;
    const Tile *tile(int tx, int ty) const;
    int tiles() const { return int(m_tiles.size()); }
    /// The tiles that changed since the last call; every one with `all`.
    std::vector<const Tile *> takeChanged(bool all = false);

    static std::int64_t key(int tx, int ty) { return (std::int64_t(tx) + 1048576) * 4194304 + (ty + 1048576); }

private:
    struct Camera;
    bool readGround(Tile &t, const camgeo::ElevationFn &ground) const;
    double latOf(double n) const;
    double lonOf(double e) const;

    bool m_anchored = false;
    double m_lat0 = 0, m_lon0 = 0, m_perLon = 0;
    std::unordered_map<std::int64_t, std::unique_ptr<Tile>> m_tiles;
    std::unordered_set<std::int64_t> m_changed;
};

} // namespace corv
