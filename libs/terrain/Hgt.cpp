#include "terrain/Hgt.h"

#include "core/Clock.h"
#include "core/DataRoot.h"
#include "core/DebugLog.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QThreadPool>
#include <QtEndian>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
/// A line of samples stretched or shrunk to `size` (an SRTM3 neighbour of an SRTM1 tile).
std::vector<int16_t> resample(const std::vector<int16_t> &src, int size)
{
    const int n = int(src.size());
    if (n == size || n < 2) return src;
    std::vector<int16_t> out(std::size_t(size), kHgtVoid);
    for (int i = 0; i < size; ++i) {
        const double x = double(i) * (n - 1) / (size - 1);
        const int j = std::min(int(x), n - 2);
        const double f = x - j;
        const int16_t a = src[std::size_t(j)], b = src[std::size_t(j) + 1];
        out[std::size_t(i)] = a == kHgtVoid ? b : b == kHgtVoid ? a : int16_t(std::lround(a + (b - a) * f));
    }
    return out;
}

std::vector<int16_t> firstLineOf(const HgtTile &t, bool column)
{
    std::vector<int16_t> v(std::size_t(t.size));
    for (int i = 0; i < t.size; ++i) v[std::size_t(i)] = column ? t.at(i, 0) : t.at(0, i);
    return v;
}
} // namespace

QString HgtTile::name(int latBase, int lonBase)
{
    return u"%1%2%3%4"_s
        .arg(latBase >= 0 ? 'N'_L1 : 'S'_L1)
        .arg(std::abs(latBase), 2, 10, '0'_L1)
        .arg(lonBase >= 0 ? 'E'_L1 : 'W'_L1)
        .arg(std::abs(lonBase), 3, 10, '0'_L1);
}

std::shared_ptr<HgtTile> HgtTile::load(const QString &path, int latBase, int lonBase, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (error) *error = f.errorString();
        return nullptr;
    }
    const qint64 bytes = f.size();
    int size = 0;
    if (bytes == 3601LL * 3601 * 2) size = 3601;
    else if (bytes == 1201LL * 1201 * 2) size = 1201;
    else {
        if (error) *error = u"not an SRTM size: %1 bytes"_s.arg(bytes);
        return nullptr;
    }
    auto t = std::make_shared<HgtTile>();
    t->latBase = latBase;
    t->lonBase = lonBase;
    t->size = size;
    t->data.resize(std::size_t(size) * size);
    if (f.read(reinterpret_cast<char *>(t->data.data()), bytes) != bytes) {
        if (error) *error = u"short read"_s;
        return nullptr;
    }
    // Big-endian on disk
    for (int16_t &v : t->data) v = qFromBigEndian(v);
    return t;
}

std::optional<double> HgtTile::elevation(double lat, double lon) const
{
    const double fy = (latBase + 1 - lat) * (size - 1);
    const double fx = (lon - lonBase) * (size - 1);
    if (fy < 0 || fx < 0 || fy > size - 1 || fx > size - 1) return std::nullopt;
    const int r0 = std::min(int(fy), size - 2), c0 = std::min(int(fx), size - 2);
    const double ty = fy - r0, tx = fx - c0;
    const int16_t a = at(r0, c0), b = at(r0, c0 + 1), c = at(r0 + 1, c0), d = at(r0 + 1, c0 + 1);
    if (a == kHgtVoid || b == kHgtVoid || c == kHgtVoid || d == kHgtVoid) return std::nullopt;
    if (isVoid(r0, c0) || isVoid(r0, c0 + 1) || isVoid(r0 + 1, c0) || isVoid(r0 + 1, c0 + 1)) return std::nullopt;
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty;
}

void HgtTile::fillVoids()
{
    const std::size_t n = std::size_t(size) * size;
    std::vector<quint32> holes;   // row-major
    for (std::size_t i = 0; i < n; ++i)
        if (data[i] == kHgtVoid) holes.push_back(quint32(i));
    if (holes.empty()) return;
    voids.assign((n + 63) / 64, 0);
    for (const quint32 i : holes) voids[i >> 6] |= quint64(1) << (i & 63);
    std::vector<float> sum(holes.size(), 0.f), weight(holes.size(), 0.f);
    auto add = [&](std::size_t k, int dist, int16_t h) {
        const float w = 1.f / float(dist);
        sum[k] += w * h;
        weight[k] += w;
    };
    // Rows: each run of voids between the good samples left and right of it
    for (std::size_t k = 0; k < holes.size();) {
        std::size_t e = k;
        while (e + 1 < holes.size() && holes[e + 1] == holes[e] + 1 && holes[e + 1] / size == holes[k] / size) ++e;
        const int r = int(holes[k] / size), left = int(holes[k] % size) - 1, right = int(holes[e] % size) + 1;
        for (std::size_t j = k; j <= e; ++j) {
            const int c = int(holes[j] % size);
            if (left >= 0) add(j, c - left, at(r, left));
            if (right < size) add(j, right - c, at(r, right));
        }
        k = e + 1;
    }
    // Columns: the same top and bottom, the voids taken column by column
    std::vector<std::size_t> byCol(holes.size());
    for (std::size_t k = 0; k < byCol.size(); ++k) byCol[k] = k;
    std::sort(byCol.begin(), byCol.end(), [&](std::size_t a, std::size_t b) {
        const quint32 ca = holes[a] % size, cb = holes[b] % size;
        return ca != cb ? ca < cb : holes[a] < holes[b];
    });
    for (std::size_t k = 0; k < byCol.size();) {
        std::size_t e = k;
        while (e + 1 < byCol.size() && holes[byCol[e + 1]] == holes[byCol[e]] + quint32(size)) ++e;
        const int c = int(holes[byCol[k]] % size), top = int(holes[byCol[k]] / size) - 1, bottom = int(holes[byCol[e]] / size) + 1;
        for (std::size_t j = k; j <= e; ++j) {
            const int r = int(holes[byCol[j]] / size);
            if (top >= 0) add(byCol[j], r - top, at(top, c));
            if (bottom < size) add(byCol[j], bottom - r, at(bottom, c));
        }
        k = e + 1;
    }
    // A void with no good sample in its row nor its column stays one
    for (std::size_t k = 0; k < holes.size(); ++k)
        if (weight[k] > 0) data[holes[k]] = int16_t(std::lround(sum[k] / weight[k]));
}

HgtStore &HgtStore::instance()
{
    static HgtStore s;
    return s;
}

QStringList HgtStore::searchDirs() const
{
    QStringList dirs;
    const QString install = DataRoot::installDir();
    dirs << install + u"/topography"_s << install + u"/topo"_s;
    dirs << DataRoot::terrainDir();
    {
        QMutexLocker l(&m_lock);
        dirs << m_extraDirs;
    }
#ifdef CORV_SOURCE_DIR
    dirs << QStringLiteral(CORV_SOURCE_DIR) + u"/topo"_s;
#endif
    for (const QString &d : qEnvironmentVariable("CORV_TOPO_DIRS").split(';'_L1, Qt::SkipEmptyParts)) dirs << d;
    return dirs;
}

QString HgtStore::glo30Dir()
{
    return DataRoot::terrainDir() + u"/glo30"_s;
}

QString HgtStore::glo30Path(int latBase, int lonBase)
{
    return glo30Dir() + '/'_L1 + HgtTile::name(latBase, lonBase) + u".hgt"_s;
}

bool HgtStore::hasGlo30(int latBase, int lonBase)
{
    return QFile::exists(glo30Path(latBase, lonBase));
}

QString HgtStore::find(int latBase, int lonBase) const
{
    if (const QString g = glo30Path(latBase, lonBase); QFile::exists(g)) return g;
    const QString want = HgtTile::name(latBase, lonBase) + u".hgt"_s;
    for (const QString &d : searchDirs()) {
        const QDir dir(d);
        if (!dir.exists()) continue;
        // Names match whatever their case
        for (const QString &f : dir.entryList({u"*.hgt"_s, u"*.HGT"_s}, QDir::Files))
            if (f.compare(want, Qt::CaseInsensitive) == 0) return dir.filePath(f);
    }
    return {};
}

bool HgtStore::missing(int latBase, int lonBase) const
{
    QMutexLocker l(&m_lock);
    return m_missing.contains(key(latBase, lonBase));
}

bool HgtStore::loading(int latBase, int lonBase) const
{
    QMutexLocker l(&m_lock);
    return m_loading.contains(key(latBase, lonBase));
}

int HgtStore::loadingCount() const
{
    QMutexLocker l(&m_lock);
    return int(m_loading.size());
}

int HgtStore::loadedCount() const
{
    QMutexLocker l(&m_lock);
    return int(m_tiles.size());
}

void HgtStore::forget(int latBase, int lonBase)
{
    QMutexLocker l(&m_lock);
    m_missing.remove(key(latBase, lonBase));
}

void HgtStore::addSearchDir(const QString &dir)
{
    {
        QMutexLocker l(&m_lock);
        if (dir.isEmpty() || m_extraDirs.contains(dir)) return;
        m_extraDirs << dir;
        // A tile not found before may be in the new folder
        m_missing.clear();
    }
    LOG_I("terrain") << "HGT folder added:" << dir;
}

int HgtStore::availableCount() const
{
    QSet<QString> names;
    for (const QString &d : QStringList{glo30Dir()} + searchDirs()) {
        const QDir dir(d);
        if (!dir.exists()) continue;
        for (const QString &f : dir.entryList({u"*.hgt"_s, u"*.HGT"_s}, QDir::Files)) names.insert(f.toUpper());
    }
    return int(names.size());
}

std::shared_ptr<const HgtTile> HgtStore::get(int latBase, int lonBase)
{
    const int k = key(latBase, lonBase);
    {
        QMutexLocker l(&m_lock);
        if (auto it = m_tiles.find(k); it != m_tiles.end()) {
            it->lastUse = monoMs();
            return it->tile;
        }
        if (m_loading.contains(k) || m_missing.contains(k)) return nullptr;
        m_loading.insert(k);
    }
    startLoad(latBase, lonBase);
    return nullptr;
}

void HgtStore::reload(int latBase, int lonBase)
{
    const int k = key(latBase, lonBase);
    {
        QMutexLocker l(&m_lock);
        m_missing.remove(k);
        if (!m_tiles.contains(k) || m_loading.contains(k)) return;
        m_loading.insert(k);
    }
    startLoad(latBase, lonBase);
}

void HgtStore::startLoad(int latBase, int lonBase)
{
    QThreadPool::globalInstance()->start([this, latBase, lonBase] {
        const int k = key(latBase, lonBase);
        const QString path = find(latBase, lonBase);
        std::shared_ptr<HgtTile> t;
        QString err;
        QElapsedTimer timer;
        timer.start();
        if (!path.isEmpty()) t = HgtTile::load(path, latBase, lonBase, &err);
        if (t) {
            t->glo30 = path.startsWith(glo30Dir());
            t->fillVoids();
            stitch(*t);
        }
        bool replaced = false;
        {
            QMutexLocker l(&m_lock);
            m_loading.remove(k);
            if (t) {
                replaced = m_tiles.contains(k);
                m_tiles.insert(k, {t, monoMs()});
                evict();
            } else if (!m_tiles.contains(k)) {
                m_missing.insert(k);
            }
        }
        if (t) {
            LOG_I("terrain") << "tile" << HgtTile::name(latBase, lonBase) << "loaded from" << path << "in" << timer.elapsed() << "ms";
            if (replaced) emit tileReplaced(latBase, lonBase, false);
            else emit tileLoaded(latBase, lonBase);
            patchNeighbours(*t);
            // A GLO-30 copy saved while the old file was being read
            if (!t->glo30 && hasGlo30(latBase, lonBase)) reload(latBase, lonBase);
        } else if (!path.isEmpty()) {
            LOG_W("terrain") << "tile" << path << "not usable:" << err;
        } else {
            LOG_D("terrain") << "tile" << HgtTile::name(latBase, lonBase) << "not found";
        }
    });
}

std::shared_ptr<const HgtTile> HgtStore::loaded(int latBase, int lonBase) const
{
    QMutexLocker l(&m_lock);
    const auto it = m_tiles.constFind(key(latBase, lonBase));
    return it == m_tiles.cend() ? nullptr : it->tile;
}

std::optional<std::vector<int16_t>> HgtStore::firstLine(int latBase, int lonBase, bool column, int size) const
{
    if (const auto t = loaded(latBase, lonBase)) return resample(firstLineOf(*t, column), size);
    const QString path = find(latBase, lonBase);
    if (path.isEmpty()) return std::nullopt;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return std::nullopt;
    const qint64 bytes = f.size();
    const int n = bytes == 3601LL * 3601 * 2 ? 3601 : bytes == 1201LL * 1201 * 2 ? 1201 : 0;
    if (!n) return std::nullopt;
    std::vector<int16_t> v(static_cast<std::size_t>(n));
    if (!column) {
        if (f.read(reinterpret_cast<char *>(v.data()), qint64(n) * 2) != qint64(n) * 2) return std::nullopt;
    } else {
        // One sample a row: the pages it touches, not the whole file
        uchar *m = f.map(0, bytes);
        if (!m) return std::nullopt;
        for (int i = 0; i < n; ++i) std::memcpy(&v[std::size_t(i)], m + qint64(i) * n * 2, 2);
        f.unmap(m);
    }
    for (int16_t &x : v) x = qFromBigEndian(x);
    return resample(v, size);
}

void HgtStore::stitch(HgtTile &t) const
{
    const int s = t.size;
    if (const auto row = firstLine(t.latBase - 1, t.lonBase, false, s))
        for (int c = 0; c < s; ++c)
            if ((*row)[std::size_t(c)] != kHgtVoid) t.data[std::size_t(s - 1) * s + c] = (*row)[std::size_t(c)];
    if (const auto col = firstLine(t.latBase, t.lonBase + 1, true, s))
        for (int r = 0; r < s; ++r)
            if ((*col)[std::size_t(r)] != kHgtVoid) t.data[std::size_t(r) * s + s - 1] = (*col)[std::size_t(r)];
    if (const auto se = firstLine(t.latBase - 1, t.lonBase + 1, false, 2); se && (*se)[0] != kHgtVoid)
        t.data[std::size_t(s) * s - 1] = (*se)[0];
}

void HgtStore::patchNeighbours(const HgtTile &t)
{
    setEdge(t.latBase + 1, t.lonBase, false, firstLineOf(t, false));   // north: its south row
    setEdge(t.latBase, t.lonBase - 1, true, firstLineOf(t, true));     // west: its east column
    if (t.at(0, 0) != kHgtVoid) setCorner(t.latBase + 1, t.lonBase - 1, t.at(0, 0));
}

void HgtStore::setEdge(int latBase, int lonBase, bool column, const std::vector<int16_t> &line)
{
    const auto old = loaded(latBase, lonBase);
    if (!old) return;
    const int s = old->size;
    const std::vector<int16_t> v = resample(line, s);
    auto index = [&](int i) { return column ? std::size_t(i) * s + (s - 1) : std::size_t(s - 1) * s + i; };
    bool differs = false;
    for (int i = 0; i < s && !differs; ++i) differs = v[std::size_t(i)] != kHgtVoid && old->data[index(i)] != v[std::size_t(i)];
    if (!differs) return;
    auto t = std::make_shared<HgtTile>(*old);
    for (int i = 0; i < s; ++i)
        if (v[std::size_t(i)] != kHgtVoid) t->data[index(i)] = v[std::size_t(i)];
    replaceEdited(latBase, lonBase, old, std::move(t));
}

void HgtStore::setCorner(int latBase, int lonBase, int16_t corner)
{
    const auto old = loaded(latBase, lonBase);
    if (!old || old->data.back() == corner) return;
    auto t = std::make_shared<HgtTile>(*old);
    t->data.back() = corner;
    replaceEdited(latBase, lonBase, old, std::move(t));
}

void HgtStore::replaceEdited(int latBase, int lonBase, const std::shared_ptr<const HgtTile> &old, std::shared_ptr<HgtTile> edited)
{
    {
        QMutexLocker l(&m_lock);
        auto it = m_tiles.find(key(latBase, lonBase));
        // Read again meanwhile: the new copy took its edges itself
        if (it == m_tiles.end() || it->tile != old) return;
        it->tile = std::move(edited);
    }
    LOG_D("terrain") << "tile" << HgtTile::name(latBase, lonBase) << "takes its edge from a neighbour";
    emit tileReplaced(latBase, lonBase, true);
}

void HgtStore::evict()
{
    const double now = monoMs();
    while (m_tiles.size() > kMaxTiles) {
        auto oldest = m_tiles.begin();
        for (auto it = m_tiles.begin(); it != m_tiles.end(); ++it)
            if (it->lastUse < oldest->lastUse) oldest = it;
        if (now - oldest->lastUse < kKeepMs) return;   // all of them in use: a wide radius
        LOG_D("terrain") << "tile" << HgtTile::name(oldest->tile->latBase, oldest->tile->lonBase) << "left the memory";
        m_tiles.erase(oldest);
    }
}

std::optional<double> HgtStore::elevation(double lat, double lon)
{
    const int latBase = int(std::floor(lat)), lonBase = int(std::floor(lon));
    const auto t = get(latBase, lonBase);
    return t ? t->elevation(lat, lon) : std::nullopt;
}

std::optional<HgtStore::Water> HgtStore::waterAt(double lat, double lon)
{
    const int latBase = int(std::floor(lat)), lonBase = int(std::floor(lon));
    const auto t = get(latBase, lonBase);
    if (!t) return std::nullopt;
    const int size = t->size;
    const int r = int(std::lround((1 - (lat - latBase)) * (size - 1)));
    const int c = int(std::lround((lon - lonBase) * (size - 1)));
    auto at = [&](int dr, int dc) { return t->at(std::clamp(r + dr, 0, size - 1), std::clamp(c + dc, 0, size - 1)); };
    const int16_t h = at(0, 0);
    if (h <= -12000 || t->isVoid(std::clamp(r, 0, size - 1), std::clamp(c, 0, size - 1))) return std::nullopt;   // a void: no data
    if (h < 0) return Water{0, t->elevation(lat, lon)};
    static const int offs[12][2] = {{0, 1}, {0, -1}, {1, 0}, {-1, 0}, {1, 1}, {1, -1}, {-1, 1}, {-1, -1}, {0, 2}, {0, -2}, {2, 0}, {-2, 0}};
    for (const auto &o : offs)
        if (at(o[0], o[1]) != h) return std::nullopt;
    return Water{double(h), std::nullopt};
}

} // namespace corv
