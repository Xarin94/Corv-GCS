// Hgt.h - .hgt elevation tiles (from TerrainWorker.js and the topography
// lookup of main.js).
//
// A tile is 1x1 degree, 3601x3601 (SRTM1) or 1201x1201 (SRTM3) big-endian
// int16 samples, row 0 on the north edge; -32768 is a void. Copernicus GLO-30
// tiles, converted to SRTM1 when downloaded (Glo30.h), come first, from
// <data root>/terrain/glo30. Otherwise tiles are looked up, ignoring the case of
// the name, in topo/ and topography/ next to the installation, then in
// <data root>/terrain where SRTM downloads are saved, then in CORV_TOPO_DIRS
// (development; ';'-separated).
//
// Two tiles side by side share their edge. A tile in memory takes its south row
// and east column from the neighbours' first row and column (in memory, else read
// from their file), so the seams match whatever the sources: a GLO-30 tile does
// not have them, an SRTM one next to a GLO-30 one has other heights there. A
// neighbour that comes later puts its edge into the tiles already in memory
// (tileReplaced with edgesOnly).
#pragma once

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

namespace corv {

constexpr int16_t kHgtVoid = -32768;

struct HgtTile {
    int latBase = 0, lonBase = 0;   // south-west corner
    int size = 0;                   // samples per side
    std::vector<int16_t> data;      // host order, voids kept
    bool glo30 = false;             // Copernicus GLO-30, else SRTM or a folder of the user's
    std::vector<quint64> voids;     // a bit a sample that was a void and is filled in; empty when none

    int16_t at(int row, int col) const { return data[std::size_t(row) * size + col]; }
    bool isVoid(int row, int col) const
    {
        if (voids.empty()) return false;
        const std::size_t i = std::size_t(row) * size + col;
        return (voids[i >> 6] >> (i & 63)) & 1;
    }
    /// Bilinear height at a point inside the tile; nullopt on a void.
    std::optional<double> elevation(double lat, double lon) const;
    /// Fill the voids for drawing (the 3D terrain had streaks where SRTM has holes): each takes
    /// the nearest good samples of its row and its column, weighted by 1 / distance. They stay
    /// voids for elevation() and the water test: no height is made up for the vehicle.
    void fillVoids();

    /// "N47E011" for the tile containing (lat, lon) or with that corner.
    static QString name(int latBase, int lonBase);
    /// Decode a file. Null when the size is not an SRTM size.
    static std::shared_ptr<HgtTile> load(const QString &path, int latBase, int lonBase, QString *error = nullptr);
};

/// The tiles the GCS is using, loaded on the thread pool. 26 MB each: past kMaxTiles the ones
/// not asked for in the last kKeepMs go, the oldest first (read again if they are needed).
class HgtStore : public QObject
{
    Q_OBJECT
public:
    static HgtStore &instance();
    static constexpr int kMaxTiles = 20;
    static constexpr double kKeepMs = 60000;

    QStringList searchDirs() const;
    /// Path of a tile, or empty when no folder has it: the GLO-30 one first.
    QString find(int latBase, int lonBase) const;
    /// Where downloaded GLO-30 tiles are kept: <data root>/terrain/glo30.
    static QString glo30Dir();
    static QString glo30Path(int latBase, int lonBase);
    static bool hasGlo30(int latBase, int lonBase);

    /// The tile if loaded; otherwise starts loading it and returns null.
    std::shared_ptr<const HgtTile> get(int latBase, int lonBase);
    /// True when no folder has the tile (it will never load).
    bool missing(int latBase, int lonBase) const;
    /// True while the tile is being read from disk.
    bool loading(int latBase, int lonBase) const;
    /// Tiles being read from disk now, and in memory (the loading screen).
    int loadingCount() const;
    int loadedCount() const;
    /// A tile that was missing may exist now (just downloaded): look again next time.
    void forget(int latBase, int lonBase);
    /// A tile in memory has a better source now (GLO-30 downloaded): read it again. The copy in
    /// memory serves until the new one is ready (tileReplaced). Nothing when it is not loaded.
    void reload(int latBase, int lonBase);
    /// SYS CONFIG → SELECT HGT FOLDER: one more folder to search.
    void addSearchDir(const QString &dir);
    /// .hgt files in all the search folders ("232 HGT AVAILABLE (lazy)").
    int availableCount() const;

    /// Height at a point from the loaded tiles; nullopt when the tile is not loaded or a void.
    std::optional<double> elevation(double lat, double lon);

    /// Water under a point from the elevation data alone (getWaterSurfaceAt of
    /// TerrainManager.js): SRTM flattens every lake to one height and the sea to
    /// 0, so a dozen equal samples around the point mark a water surface; below
    /// 0 the tile carries bathymetry, the sea bed under a surface at 0.
    struct Water {
        double level = 0;
        std::optional<double> bed;
    };
    std::optional<Water> waterAt(double lat, double lon);

signals:
    void tileLoaded(int latBase, int lonBase);
    /// A tile in memory changed: read again from a better source (edgesOnly false), or its south
    /// row / east column taken from a neighbour that arrived after it (edgesOnly true).
    void tileReplaced(int latBase, int lonBase, bool edgesOnly);

private:
    HgtStore() = default;
    static int key(int latBase, int lonBase) { return (latBase + 90) * 1000 + (lonBase + 180); }

    mutable QMutex m_lock;
    struct Loaded {
        std::shared_ptr<const HgtTile> tile;
        double lastUse = 0;   // monoMs()
    };
    void evict();   // m_lock held
    void startLoad(int latBase, int lonBase);
    /// The tile if it is in memory, without loading it or marking it used.
    std::shared_ptr<const HgtTile> loaded(int latBase, int lonBase) const;
    /// First row (column: first column) of a tile, from memory or its file, as `size` samples.
    std::optional<std::vector<int16_t>> firstLine(int latBase, int lonBase, bool column, int size) const;
    /// South row and east column from the neighbours.
    void stitch(HgtTile &t) const;
    /// The neighbours in memory take their edge from this tile.
    void patchNeighbours(const HgtTile &t);
    /// Put `line` (any length) as the last row (column) of a tile in memory, `corner` as its
    /// south-east sample; a copy replaces the tile when anything changes.
    void setEdge(int latBase, int lonBase, bool column, const std::vector<int16_t> &line);
    void setCorner(int latBase, int lonBase, int16_t corner);
    void replaceEdited(int latBase, int lonBase, const std::shared_ptr<const HgtTile> &old, std::shared_ptr<HgtTile> edited);
    QHash<int, Loaded> m_tiles;
    QSet<int> m_loading;
    QSet<int> m_missing;
    QStringList m_extraDirs;
};

} // namespace corv
