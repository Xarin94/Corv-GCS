// MapDraw.h - Web-Mercator projection and tile drawing shared by MapItem and PlanMapItem.
#pragma once

#include "core/Geo.h"
#include "terrain/TileStore.h"

#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <algorithm>
#include <cmath>

namespace corv::mapdraw {

constexpr double kTile = 256.0;

inline QPointF project(double lat, double lon, double zoom)
{
    const double n = kTile * std::pow(2.0, zoom);
    return {mercatorX(lon) * n, mercatorY(lat) * n};
}

inline LatLon unproject(QPointF w, double zoom)
{
    const double n = kTile * std::pow(2.0, zoom);
    return {unmercatorLat(w.y() / n), unmercatorLon(w.x() / n)};
}

inline void drawTiles(QPainter *p, QPointF origin, QSizeF size, double zoom, const QString &provider,
                      int minZoom, int maxNative, int maxParentUp, double opacity)
{
    const int z = std::clamp(int(std::lround(zoom)), minZoom, maxNative);
    const double ts = kTile * std::pow(2.0, zoom - z);
    const int maxIndex = (1 << z) - 1;
    const double dpr = p->device() ? p->device()->devicePixelRatioF() * p->worldTransform().m11() : 1.0;
    auto snap = [dpr](double v) { return std::round(v * dpr) / dpr; };
    p->setRenderHint(QPainter::SmoothPixmapTransform, ts != kTile);
    if (opacity < 1.0) p->setOpacity(opacity);
    const int tx0 = int(std::floor(origin.x() / ts)), ty0 = int(std::floor(origin.y() / ts));
    const int tx1 = int(std::floor((origin.x() + size.width()) / ts)), ty1 = int(std::floor((origin.y() + size.height()) / ts));
    TileStore &store = TileStore::instance();
    for (int ty = std::max(ty0, 0); ty <= std::min(ty1, maxIndex); ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            const int x = ((tx % (maxIndex + 1)) + maxIndex + 1) % (maxIndex + 1);
            const QRectF dst(QPointF(snap(tx * ts - origin.x()), snap(ty * ts - origin.y())),
                             QPointF(snap((tx + 1) * ts - origin.x()), snap((ty + 1) * ts - origin.y())));
            if (const QImage img = store.tile(provider, z, x, ty); !img.isNull()) {
                p->drawImage(dst, img);
                continue;
            }
            for (int up = 1; up <= maxParentUp && z - up >= 0; ++up) {
                const int f = 1 << up;
                const QImage parent = store.tile(provider, z - up, x / f, ty / f);
                if (parent.isNull()) continue;
                const double sub = kTile / f;
                p->drawImage(dst, parent, QRectF((x % f) * sub, (ty % f) * sub, sub, sub));
                break;
            }
        }
    }
    if (opacity < 1.0) p->setOpacity(1.0);
}

} // namespace corv::mapdraw
