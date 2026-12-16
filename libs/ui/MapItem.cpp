#include "ui/MapItem.h"

#include "scene/CameraFootprint.h"
#include "scene/CameraMarks.h"
#include "scene/CellOverlay.h"
#include "terrain/TileStore.h"
#include "ui/GeoZoneController.h"
#include "ui/GeoZonePainter.h"
#include "vehicle/VehicleHub.h"

#include <QNativeGestureEvent>
#include <QPainter>
#include <QFontMetricsF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

VehicleHub *MapItem::s_hub = nullptr;
std::vector<LatLon> MapItem::s_frozen;
int MapItem::s_frozenEpoch = 0;
std::vector<MapItem::MissionPoint> MapItem::s_mission;
std::optional<LatLon> MapItem::s_target;

void MapItem::setFrozenTrail(std::vector<LatLon> points)
{
    s_frozen = std::move(points);
    ++s_frozenEpoch;
}

void MapItem::setMission(std::vector<MissionPoint> points) { s_mission = std::move(points); }
void MapItem::setTarget(std::optional<LatLon> target) { s_target = target; }

namespace {
constexpr int kTile = 256;
constexpr std::size_t kTrailMax = 3000;
constexpr double kTrailMaxJumpM = 2000;
constexpr double kMinZoom = 2, kMaxZoom = 20;
constexpr int kMaxTileZoom = 19;
constexpr double kMouseSlopPx = 4;
const QString kProvider = u"satellite"_s;

QString formatAbsDistance(double meters)
{
    if (!std::isfinite(meters)) return u"--"_s;
    if (meters >= 1000.0) return u"%1km"_s.arg(meters / 1000.0, 0, 'f', meters >= 10000.0 ? 1 : 2);
    return u"%1m"_s.arg(std::lround(meters));
}

QString formatDeltaH(double dh)
{
    if (!std::isfinite(dh)) return u"--"_s;
    const long r = std::lround(dh);
    return (r >= 0 ? u"+"_s : u"\u2212"_s) + QString::number(std::abs(r)) + u"m"_s;
}
} // namespace

MapItem::MapItem(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setAcceptTouchEvents(true);
    setAcceptHoverEvents(true);
    setAntialiasing(true);
    setFillColor(Qt::black);
    m_timer.setInterval(100);
    connect(&m_timer, &PacedTimer::timeout, this, &MapItem::sample);
    m_timer.start();
    connect(&TileStore::instance(), &TileStore::tileReady, this, [this](const QString &p, int z) {
        if (p == kProvider && std::abs(z - m_zoom) < 1.5) update();
    });
}

void MapItem::zoomAt(double z, QPointF anchor)
{
    z = std::clamp(z, kMinZoom, kMaxZoom);
    if (z == m_zoom) return;
    const QPointF fromCentre = m_follow ? QPointF() : anchor - QPointF(width() / 2, height() / 2);
    const LatLon fixed = unproject(project(m_center.lat, m_center.lon) + fromCentre);
    m_zoom = z;
    m_center = unproject(project(fixed.lat, fixed.lon) - fromCentre);
    emit zoomChanged();
    update();
}

void MapItem::zoomIn() { zoomAt(std::floor(m_zoom + 1e-6) + 1, QPointF(width() / 2, height() / 2)); }
void MapItem::zoomOut() { zoomAt(std::ceil(m_zoom - 1e-6) - 1, QPointF(width() / 2, height() / 2)); }

void MapItem::setFollow(bool f)
{
    if (f == m_follow) return;
    m_follow = f;
    if (f && s_hub) {
        const auto s = s_hub->snapshot();
        m_center = {s->lat, s->lon};
    }
    emit followChanged();
    update();
}

void MapItem::setPanEnabled(bool on)
{
    if (on == m_pan) return;
    m_pan = on;
    // Back in the corner panel: on the vehicle again
    if (!on) setFollow(true);
    emit panEnabledChanged();
}

QPointF MapItem::project(double lat, double lon) const
{
    const double n = kTile * std::pow(2.0, m_zoom);
    const double s = std::sin(std::clamp(lat, -85.0511, 85.0511) * kDeg);
    return {(lon + 180.0) / 360.0 * n, (0.5 - std::log((1 + s) / (1 - s)) / (4 * kPi)) * n};
}

LatLon MapItem::unproject(QPointF w) const
{
    const double n = kTile * std::pow(2.0, m_zoom);
    const double lon = w.x() / n * 360.0 - 180.0;
    const double lat = std::atan(std::sinh(kPi * (1 - 2 * w.y() / n))) * kRad;
    return {lat, lon};
}

void MapItem::sample()
{
    if (!s_hub) return;
    const auto s = s_hub->snapshot();
    const LatLon here{s->lat, s->lon};
    // Relative navigation starts a track of its own, and so does leaving it
    if (s->relativeMode != m_wasRelative) {
        m_wasRelative = s->relativeMode;
        m_trail.clear();
    }
    // LOG REPLAY: the recorded flight replaces the trail; unloaded, it starts again
    if (m_frozenEpoch != s_frozenEpoch) {
        m_frozenEpoch = s_frozenEpoch;
        m_trail.assign(s_frozen.begin(), s_frozen.end());
    }
    // A jump is no flight: a new connection after the demo, another vehicle
    if (s_frozen.empty() && !m_trail.empty() && flatDistance(m_trail.back().lat, m_trail.back().lon, here.lat, here.lon) > kTrailMaxJumpM) m_trail.clear();
    if (!s_frozen.empty()) {
        // frozen: the live samples do not add to it
    } else if (m_trail.empty() || flatDistance(m_trail.back().lat, m_trail.back().lon, here.lat, here.lon) > 2) {
        m_trail.push_back(here);
        if (m_trail.size() > kTrailMax) m_trail.pop_front();
    }
    if (m_follow) m_center = here;
    update();
}

void MapItem::paint(QPainter *p)
{
    const QPointF origin = project(m_center.lat, m_center.lon) - QPointF(width() / 2, height() / 2);
    const auto s = s_hub ? s_hub->snapshot() : nullptr;
    // Relative navigation: metres from a synthetic origin, a real map around them would lie
    const bool relative = s && s->relativeMode;
    if (!relative) drawTiles(p, origin);
    if (!s) return;
    auto toScreen = [&](double lat, double lon) { return project(lat, lon) - origin; };

    // UAS geographical zones under the track and the markers
    if (const GeoZonesPtr zones = GeoZoneController::shownZones(); !relative && zones && !zones->empty()) {
        const LatLon nw = unproject(origin), se = unproject(origin + QPointF(width(), height()));
        geozone::paintZones(p, *zones, {nw.lon, se.lat, se.lon, nw.lat}, toScreen);
    }
    drawCells(p, *s, toScreen);

    if (!relative) drawMission(p, toScreen);

    const auto fleet = s_hub ? s_hub->fleetSnapshot() : nullptr;
    const bool useFleetTrails = fleet && !fleet->empty() && s_frozen.empty() && !s->isDemo();

    // Unselected controlled vehicles: trail + square in assigned list color + ΔH & 3D distance label
    if (useFleetTrails) drawOtherVehicles(p, *s, *fleet, toScreen);

    // Selected vehicle trail: dark casing + crisp red executed flight track
    const FleetVehicle *selectedFv = nullptr;
    if (useFleetTrails) {
        for (const FleetVehicle &fv : *fleet)
            if (fv.selected) { selectedFv = &fv; break; }
    }
    if (selectedFv && selectedFv->trail && !selectedFv->trail->empty()) {
        const auto &tr = *selectedFv->trail;
        QPainterPath path;
        path.moveTo(toScreen(tr.front().lat, tr.front().lon));
        for (std::size_t i = 1; i < tr.size(); ++i) path.lineTo(toScreen(tr[i].lat, tr[i].lon));
        if (s->hasPosition) path.lineTo(toScreen(s->lat, s->lon));
        if (tr.size() > 1 || s->hasPosition) {
            p->setBrush(Qt::NoBrush);
            p->setPen(QPen(QColor(0, 0, 0, 155), 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPath(path);
            p->setPen(QPen(QColor(255, 59, 48, 240), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            p->drawPath(path);
        }
    } else if (m_trail.size() > 1) {
        QPainterPath path;
        path.moveTo(toScreen(m_trail.front().lat, m_trail.front().lon));
        for (std::size_t i = 1; i < m_trail.size(); ++i) path.lineTo(toScreen(m_trail[i].lat, m_trail[i].lon));
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(0, 0, 0, 155), 3.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path);
        p->setPen(QPen(QColor(255, 59, 48, 240), 2.1, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path);
    }
    // Home
    if (s->homeLat && s->homeLon) {
        const QPointF h = toScreen(*s->homeLat, *s->homeLon);
        p->setPen(QPen(Qt::white, 1.5));
        p->setBrush(QColor(15, 20, 28, 230));
        p->drawEllipse(h, 7, 7);
        p->setPen(QColor(243, 245, 248));
        QFont f(u"IBM Plex Sans"_s);
        f.setPixelSize(9);
        f.setBold(true);
        p->setFont(f);
        p->drawText(QRectF(h.x() - 7, h.y() - 7, 14, 14), Qt::AlignCenter, u"H"_s);
    }
    // Target (GCS OPTIONS -> TARGET): crisp amber/red reticle
    if (s_target && !relative) {
        const QPointF t = toScreen(s_target->lat, s_target->lon);
        p->setPen(QPen(QColor(245, 158, 11, 160), 1.6));
        p->setBrush(QColor(245, 158, 11, 36));
        p->drawEllipse(t, 13, 13);
        p->setPen(QPen(Qt::white, 1.2));
        p->setBrush(QColor(245, 158, 11, 240));
        p->drawEllipse(t, 5, 5);
    }
    if (!relative) drawFootprint(p, toScreen);
    if (!relative) drawCameraMarks(p, toScreen);
    if (!relative) drawTraffic(p, *s, toScreen);
    drawVehicle(p, toScreen(s->lat, s->lon), s->yaw);

    // Zoom badge
    p->setPen(QColor(226, 232, 240, 185));
    QFont f(u"IBM Plex Mono"_s);
    f.setPixelSize(9);
    p->setFont(f);
    p->drawText(QRectF(6, height() - 18, width() - 12, 14), Qt::AlignRight | Qt::AlignVCenter,
                u"z%1%2"_s.arg(QString::number(m_zoom, 'f', std::abs(m_zoom - std::round(m_zoom)) < 0.05 ? 0 : 1),
                               m_follow ? QString() : u"  ·  re-centre: 2×click"_s));
}

void MapItem::drawTiles(QPainter *p, QPointF origin)
{
    // Tiles at 0.6 opacity over black, as the satellite layer of MapEngine.js;
    // a missing one borrows its parent at one zoom less, scaled
    // (between two zoom levels, the nearest one's tiles scaled)
    const int z = std::clamp(int(std::lround(m_zoom)), int(kMinZoom), kMaxTileZoom);
    const double ts = kTile * std::pow(2.0, m_zoom - z);
    const int maxIndex = (1 << z) - 1;
    // Edges on whole device pixels: no seams between scaled tiles
    const double dpr = p->device() ? p->device()->devicePixelRatioF() * p->worldTransform().m11() : 1.0;
    auto snap = [dpr](double v) { return std::round(v * dpr) / dpr; };
    p->setRenderHint(QPainter::SmoothPixmapTransform, ts != kTile);
    p->setOpacity(0.6);
    const int tx0 = int(std::floor(origin.x() / ts)), ty0 = int(std::floor(origin.y() / ts));
    const int tx1 = int(std::floor((origin.x() + width()) / ts)), ty1 = int(std::floor((origin.y() + height()) / ts));
    for (int ty = std::max(ty0, 0); ty <= std::min(ty1, maxIndex); ++ty) {
        for (int tx = tx0; tx <= tx1; ++tx) {
            const int x = ((tx % (maxIndex + 1)) + maxIndex + 1) % (maxIndex + 1);
            const QRectF dst(QPointF(snap(tx * ts - origin.x()), snap(ty * ts - origin.y())),
                             QPointF(snap((tx + 1) * ts - origin.x()), snap((ty + 1) * ts - origin.y())));
            if (const QImage img = TileStore::instance().tile(kProvider, z, x, ty); !img.isNull()) p->drawImage(dst, img);
            else if (const QImage parent = TileStore::instance().tile(kProvider, z - 1, x / 2, ty / 2); !parent.isNull())
                p->drawImage(dst, parent, QRectF((x % 2) * 128, (ty % 2) * 128, 128, 128));
        }
    }
    p->setOpacity(1.0);
}

void MapItem::drawCells(QPainter *p, const VehicleState &s, const std::function<QPointF(double, double)> &toScreen)
{
    // LTE cell sites (CellTowerLayer.js), over the tiles and under the track: the other
    // sites as dots (brighter on the serving network), the serving one as a ring in the
    // colour of the link quality with a dashed line from the vehicle to it
    const CellOverlayPtr cells = cellOverlay::get();
    if (!cells || !cells->live || s.relativeMode) return;
    for (std::size_t i = 0; i < cells->sites.size(); ++i) {
        if (int(i) == cells->serving) continue;
        const CellSite &site = cells->sites[i];
        const bool own = site.mcc == cells->ownMcc && site.mnc == cells->ownMnc;
        QColor stroke = own ? QColor(0xe8e8e8) : QColor(0x7a8ca0), fill = own ? QColor(0xffffff) : QColor(0x7a8ca0);
        stroke.setAlphaF(0.9f);
        fill.setAlphaF(own ? 0.8f : 0.5f);
        p->setPen(QPen(stroke, 1));
        p->setBrush(fill);
        const double r = own ? 3 : 2.5;
        p->drawEllipse(toScreen(site.lat, site.lon), r, r);
    }
    if (cells->serving < 0 || cells->serving >= int(cells->sites.size())) return;
    const CellSite &site = cells->sites[std::size_t(cells->serving)];
    const QPointF mast = toScreen(site.lat, site.lon);
    if (s.lat != 0 || s.lon != 0) {
        QPen dash(cells->linkColor, 2);
        dash.setDashPattern({4, 3});   // 8 px on, 6 off
        p->setPen(dash);
        p->drawLine(toScreen(s.lat, s.lon), mast);
    }
    QColor fill = cells->linkColor;
    fill.setAlphaF(0.35f);
    p->setPen(QPen(cells->linkColor, 2));
    p->setBrush(fill);
    p->drawEllipse(mast, 7, 7);
}

void MapItem::drawMission(QPainter *p, const std::function<QPointF(double, double)> &toScreen)
{
    // updateMissionOverlay of MapEngine.js: a thin dashed line, a dot on every point, home in orange
    if (s_mission.empty()) return;
    const QColor green(0x44, 0xff, 0x44);
    if (s_mission.size() >= 2) {
        QPolygonF line;
        for (const MissionPoint &m : s_mission) line << toScreen(m.at.lat, m.at.lon);
        QPen pen(QColor(green.red(), green.green(), green.blue(), 128), 1);
        pen.setDashPattern({4, 4});
        p->setPen(pen);
        p->setBrush(Qt::NoBrush);
        p->drawPolyline(line);
    }
    const QRectF view(-8, -8, width() + 16, height() + 16);
    for (const MissionPoint &m : s_mission) {
        const QPointF at = toScreen(m.at.lat, m.at.lon);
        if (!view.contains(at)) continue;
        const QColor c = m.home ? QColor(0xff, 0x88, 0x00) : green;
        p->setPen(QPen(c, 1));
        p->setBrush(QColor(c.red(), c.green(), c.blue(), m.home ? 230 : 204));
        p->drawEllipse(at, m.home ? 5 : 3, m.home ? 5 : 3);
    }
}

void MapItem::drawTraffic(QPainter *p, const VehicleState &s, const std::function<QPointF(double, double)> &toScreen)
{
    const TrafficEntry *under = nullptr;
    double best = 10;   // px
    for (const TrafficEntry &t : s.traffic) {
        const QPointF at = toScreen(t.lat, t.lon);
        p->setPen(QPen(QColor(255, 0, 0), 1));
        p->setBrush(QColor(255, 0, 0, 230));
        p->drawEllipse(at, 5, 5);
        if (!m_hover || t.callsign.trimmed().isEmpty()) continue;
        if (const double d = std::hypot(at.x() - m_hover->x(), at.y() - m_hover->y()); d < best) {
            best = d;
            under = &t;
        }
    }
    if (!under) return;
    // The callsign over the aircraft under the mouse (traffic-tooltip)
    const QPointF at = toScreen(under->lat, under->lon);
    QFont f = p->font();
    f.setPixelSize(11);
    f.setBold(true);
    p->setFont(f);
    const QString text = under->callsign.trimmed();
    const double w = QFontMetricsF(f).horizontalAdvance(text) + 12, h = 18;
    const QRectF box(std::clamp(at.x() - w / 2, 0.0, std::max(0.0, width() - w)), std::max(0.0, at.y() - h - 8), w, h);
    p->setPen(QPen(QColor(255, 0, 0, 200), 1));
    p->setBrush(QColor(0, 0, 0, 210));
    p->drawRoundedRect(box, 3, 3);
    p->setPen(QColor(255, 90, 90));
    p->drawText(box, Qt::AlignCenter, text);
}

void MapItem::drawOtherVehicles(QPainter *p, const VehicleState &sel, const std::vector<FleetVehicle> &fleet,
                                const std::function<QPointF(double, double)> &toScreen)
{
    QFont labelFont(u"IBM Plex Mono"_s);
    labelFont.setPixelSize(9);
    labelFont.setBold(true);
    const QFontMetricsF fm(labelFont);

    // First pass: trails of unselected controlled vehicles in their assigned list color
    for (const FleetVehicle &fv : fleet) {
        if (fv.selected || !fv.trail || fv.trail->empty()) continue;
        const auto &tr = *fv.trail;
        if (tr.size() < 2 && !fv.hasPosition) continue;
        QPainterPath path;
        path.moveTo(toScreen(tr.front().lat, tr.front().lon));
        for (std::size_t i = 1; i < tr.size(); ++i) path.lineTo(toScreen(tr[i].lat, tr[i].lon));
        if (fv.hasPosition) path.lineTo(toScreen(fv.lat, fv.lon));
        QColor stroke = fv.color;
        stroke.setAlpha(235);
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(QColor(0, 0, 0, 155), 3.4, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path);
        p->setPen(QPen(stroke, 2.0, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(path);
    }

    // Second pass: square markers + ΔH & 3D absolute distance labels right beside each square
    const bool selHasPos = sel.hasPosition || sel.lat != 0 || sel.lon != 0;
    for (const FleetVehicle &fv : fleet) {
        if (fv.selected || !fv.hasPosition) continue;
        const QPointF at = toScreen(fv.lat, fv.lon);
        constexpr double half = 5.5;
        const QRectF sq(at.x() - half, at.y() - half, half * 2, half * 2);

        // Distinct square marker (instead of ADS-B traffic red circle)
        p->setPen(QPen(QColor(0, 0, 0, 190), 2.6, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p->setBrush(Qt::NoBrush);
        p->drawRect(sq);
        p->setPen(QPen(QColor(255, 255, 255, 220), 1.1, Qt::SolidLine, Qt::SquareCap, Qt::MiterJoin));
        p->setBrush(fv.color);
        p->drawRect(sq);

        // Label beside the square: ΔH and 3D absolute distance from the selected MAV
        QString label;
        if (selHasPos) {
            const double dh = fv.rawAlt - sel.rawAlt;
            const double dHoriz = flatDistance(sel.lat, sel.lon, fv.lat, fv.lon);
            const double dAbs = std::hypot(dHoriz, dh);
            label = u"ID %1 · \u0394H %2 · %3"_s.arg(fv.systemId).arg(formatDeltaH(dh), formatAbsDistance(dAbs));
        } else {
            label = u"ID %1"_s.arg(fv.systemId);
        }

        const double tw = fm.horizontalAdvance(label) + 10.0;
        const double th = 16.0;
        double lx = at.x() + half + 5.0;
        if (lx + tw > width() - 2.0 && at.x() - half - 5.0 - tw >= 2.0)
            lx = at.x() - half - 5.0 - tw;
        const double ly = std::clamp(at.y() - th / 2.0, 2.0, std::max(2.0, height() - th - 2.0));
        const QRectF pill(lx, ly, tw, th);

        QColor border = fv.color;
        border.setAlpha(185);
        p->setPen(QPen(border, 1.0));
        p->setBrush(QColor(7, 10, 15, 218));
        p->drawRoundedRect(pill, 3.0, 3.0);
        p->setFont(labelFont);
        p->setPen(fv.color.lighter(120));
        p->drawText(pill, Qt::AlignCenter, label);
    }
}

// CAMERA GEOLOCATION: each point a yellow dot (cyan when picked in the list) with its
// label, in the circle of its estimated error when that is larger than the dot
void MapItem::drawCameraMarks(QPainter *p, const std::function<QPointF(double, double)> &toScreen)
{
    const CameraMarksPtr marks = cameraMarks::get();
    if (marks->empty()) return;
    QFont f = p->font();
    f.setPixelSize(10);
    f.setBold(true);
    p->setFont(f);
    for (const CameraMark &m : *marks) {
        const QColor c = m.selected ? QColor(0, 229, 255) : QColor(255, 212, 0);
        const QPointF at = toScreen(m.lat, m.lon);
        if (std::isfinite(m.errorM) && m.errorM > 0) {
            const double r = std::abs(toScreen(m.lat + m.errorM / kMetersPerDegLat, m.lon).y() - at.y());
            if (r > 6 && r < 4 * std::max(width(), height())) {
                QColor fill = c;
                fill.setAlpha(28);
                QColor edge = c;
                edge.setAlpha(150);
                p->setPen(QPen(edge, 1.2, Qt::DashLine));
                p->setBrush(fill);
                p->drawEllipse(at, r, r);
            }
        }
        p->setPen(QPen(Qt::black, 1.5));
        p->setBrush(c);
        p->drawEllipse(at, m.selected ? 5.5 : 4.5, m.selected ? 5.5 : 4.5);
        // The label beside it, on a dark halo
        const QPointF t = at + QPointF(8, 4);
        QPainterPath path;
        path.addText(t, f, m.label);
        p->setPen(QPen(QColor(0, 0, 0, 200), 3, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->setBrush(Qt::NoBrush);
        p->drawPath(path);
        p->setPen(Qt::NoPen);
        p->setBrush(c);
        p->drawPath(path);
    }
}

// FRAME PREVIEW: the edge of the camera's picture on the ground, filled when all of it is there
void MapItem::drawFootprint(QPainter *p, const std::function<QPointF(double, double)> &toScreen)
{
    const CameraFootprintPtr f = groundPicture::get();
    if (!f || f->border.empty()) return;
    QPainterPath path;
    for (const CameraFootprint::Point &pt : f->border) {
        const QPointF at = toScreen(pt.lat, pt.lon);
        if (pt.joined) path.lineTo(at);
        else path.moveTo(at);
    }
    const QColor c(0, 229, 255);
    if (f->closed) p->fillPath(path, QColor(c.red(), c.green(), c.blue(), 40));
    p->setBrush(Qt::NoBrush);
    p->setPen(QPen(QColor(0, 0, 0, 150), 3.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
    p->setPen(QPen(c, 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    p->drawPath(path);
}

void MapItem::drawVehicle(QPainter *p, QPointF at, double yaw)
{
    // The white aircraft of MapEngine.js (40 px, 24-unit SVG path, white glow)
    static const QPainterPath plane = [] {
        QPainterPath q;
        q.moveTo(21, 16); q.lineTo(21, 14); q.lineTo(13, 9); q.lineTo(13, 3.5);
        q.arcTo(QRectF(10, 2, 3, 3), 0, 180);
        q.lineTo(10, 9); q.lineTo(2, 14); q.lineTo(2, 16); q.lineTo(10, 13.5); q.lineTo(10, 19);
        q.lineTo(8, 20.5); q.lineTo(8, 22); q.lineTo(11.5, 21); q.lineTo(15, 22); q.lineTo(15, 20.5);
        q.lineTo(13, 19); q.lineTo(13, 13.5); q.closeSubpath();
        return q;
    }();
    p->save();
    p->translate(at);
    p->rotate(yaw * kRad);
    p->scale(40.0 / 24.0, 40.0 / 24.0);
    p->translate(-11.5, -12);
    p->setBrush(Qt::NoBrush);
    for (int i = 3; i >= 1; --i) {
        p->setPen(QPen(QColor(255, 255, 255, 40), i * 1.2, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        p->drawPath(plane);
    }
    p->setPen(Qt::NoPen);
    p->setBrush(Qt::white);
    p->drawPath(plane);
    p->restore();
}

// ── Input ────────────────────────────────────────────────────────────────────

void MapItem::panFrom(QPointF press)
{
    m_press = press;
    m_pressCenter = m_center;
}

void MapItem::panTo(QPointF p)
{
    if (!m_pan) return;
    setFollow(false);
    m_center = unproject(project(m_pressCenter.lat, m_pressCenter.lon) - (p - m_press));
    update();
}

void MapItem::click(QPointF p)
{
    if (s_hub) {
        const auto fleet = s_hub->fleetSnapshot();
        if (fleet && fleet->size() > 1) {
            const QPointF origin = project(m_center.lat, m_center.lon) - QPointF(width() / 2, height() / 2);
            for (const FleetVehicle &fv : *fleet) {
                if (fv.selected || !fv.hasPosition) continue;
                const QPointF at = project(fv.lat, fv.lon) - origin;
                if (std::abs(p.x() - at.x()) <= 10.0 && std::abs(p.y() - at.y()) <= 10.0) {
                    s_hub->selectVehicle(fv.systemId);
                    update();
                    return;
                }
            }
        }
    }
    const LatLon ll = unproject(project(m_center.lat, m_center.lon) + p - QPointF(width() / 2, height() / 2));
    emit clicked(ll.lat, ll.lon);
}

void MapItem::wheelEvent(QWheelEvent *e)
{
    zoomAt(TouchGesture::wheelZoom(e, m_zoom), e->position());
    e->accept();
}

bool MapItem::event(QEvent *e)
{
    if (e->type() == QEvent::NativeGesture) {
        auto *g = static_cast<QNativeGestureEvent *>(e);
        if (double levels = 0; TouchGesture::nativeZoom(g, levels)) {
            zoomAt(m_zoom + levels, g->position());
            return true;
        }
    }
    return QQuickPaintedItem::event(e);
}

void MapItem::mousePressEvent(QMouseEvent *e)
{
    panFrom(e->position());
    m_pressScene = e->scenePosition();
    m_dragged = false;
    e->accept();
}

void MapItem::mouseMoveEvent(QMouseEvent *e)
{
    // In the window: the corner panel grows under the cursor, which is no drag
    const QPointF d = e->scenePosition() - m_pressScene;
    if (!m_dragged && std::hypot(d.x(), d.y()) < kMouseSlopPx) return;
    m_dragged = true;
    panTo(m_press + d);
}

void MapItem::mouseReleaseEvent(QMouseEvent *e)
{
    if (!m_dragged) click(e->position());
}

void MapItem::mouseDoubleClickEvent(QMouseEvent *)
{
    setFollow(true);
}

void MapItem::hoverMoveEvent(QHoverEvent *e)
{
    m_hover = e->position();
    e->ignore();   // the panel and its buttons see it too
}

void MapItem::hoverLeaveEvent(QHoverEvent *e)
{
    m_hover.reset();
    e->ignore();
}

void MapItem::touchDragBegin(QPointF press) { panFrom(press); }
void MapItem::touchDrag(QPointF p) { panTo(p); }
void MapItem::touchTap(QPointF p) { click(p); }
void MapItem::touchDoubleTap(QPointF) { setFollow(true); }

void MapItem::pinch(QPointF centre, QPointF moved, double scale)
{
    // Two fingers never take the map off the vehicle; away from it they move it too
    if (!m_follow) m_center = unproject(project(m_center.lat, m_center.lon) - moved);
    zoomAt(m_zoom + std::log2(scale), centre);
    update();
}

} // namespace corv
