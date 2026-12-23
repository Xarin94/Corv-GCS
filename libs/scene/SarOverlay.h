// SarOverlay.h - SAR SURVEY: the cells of ground checked so far, as the 3D terrain paints them.
//
// Tiles of 64 x 64 cells of 2 m, one byte a cell: 255 where the camera has shown the ground at
// the resolution asked for, or finer (SarCoverage). Written by SarController (GUI thread) as they
// change, read by the render thread, which keeps those around the vehicle in one texture: behind
// a mutex, each tile with the serial of its last change so that only what is new is uploaded.
//
// Cells are counted from an anchor, linear in latitude and longitude like the world metres of
// the 3D view: another scene origin only moves the window.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace corv::sarOverlay {

constexpr int kTile = 64;          // cells a side
constexpr double kCellM = 2;

struct Anchor {
    double lat = 0, lon = 0;
    double perLon = 111320;        // metres per degree of longitude there
};
struct Patch {
    int tx = 0, ty = 0;                          // tile, east and north of the anchor
    std::array<std::uint8_t, kTile * kTile> px;  // row 0 north
};
using PatchPtr = std::shared_ptr<const Patch>;

struct State {
    bool on = false;
    Anchor anchor;
    int generation = 0;            // changes when everything before is gone
    std::uint64_t serial = 0;      // ... with every patch
};

/// Any thread.
State state();
void setOn(bool on);
/// Empty, from this anchor on.
void start(const Anchor &anchor);
void clear();
void put(std::vector<PatchPtr> patches);
/// The patches newer than `since` with tx0 <= tx < tx0 + n and the same for ty.
std::vector<PatchPtr> read(std::uint64_t since, int tx0, int ty0, int n);

} // namespace corv::sarOverlay
