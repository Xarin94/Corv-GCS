#include "scene/SarOverlay.h"

#include <QMutex>
#include <QMutexLocker>
#include <unordered_map>

namespace corv::sarOverlay {

namespace {
struct Held {
    PatchPtr patch;
    std::uint64_t serial = 0;
};
QMutex g_lock;
State g_state;
std::unordered_map<std::int64_t, Held> g_tiles;

std::int64_t key(int tx, int ty) { return (std::int64_t(tx) + 1048576) * 4194304 + (ty + 1048576); }
} // namespace

State state()
{
    QMutexLocker l(&g_lock);
    return g_state;
}

void setOn(bool on)
{
    QMutexLocker l(&g_lock);
    g_state.on = on;
}

void start(const Anchor &anchor)
{
    QMutexLocker l(&g_lock);
    g_tiles.clear();
    g_state.anchor = anchor;
    ++g_state.generation;
    ++g_state.serial;
}

void clear() { start({}); }

void put(std::vector<PatchPtr> patches)
{
    if (patches.empty()) return;
    QMutexLocker l(&g_lock);
    ++g_state.serial;
    for (PatchPtr &p : patches) {
        const std::int64_t k = key(p->tx, p->ty);
        g_tiles[k] = {std::move(p), g_state.serial};
    }
}

std::vector<PatchPtr> read(std::uint64_t since, int tx0, int ty0, int n)
{
    std::vector<PatchPtr> out;
    QMutexLocker l(&g_lock);
    for (const auto &[k, h] : g_tiles)
        if (h.serial > since && h.patch->tx >= tx0 && h.patch->tx < tx0 + n && h.patch->ty >= ty0 && h.patch->ty < ty0 + n) out.push_back(h.patch);
    return out;
}

} // namespace corv::sarOverlay
