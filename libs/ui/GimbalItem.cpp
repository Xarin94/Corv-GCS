#include "ui/GimbalItem.h"

#include "core/Clock.h"
#include "core/Geo.h"
#include "ui/FramePreviewController.h"
#include "ui/HudPaint.h"
#include "ui/VehicleModel.h"
#include "vehicle/VehicleState.h"

#include <QFontMetricsF>
#include <QPainter>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

using namespace hudpaint;

namespace {
constexpr double kRingW = 3.2;     // as the rotor gauges
constexpr double kLineW = 1.7;     // the drawing inside
constexpr double kLens = 0.42;     // where the cone starts, in ring radii
constexpr double kReach = 2.35;    // where it ends

// The mount the camera hangs on, in ring radii from it
constexpr double kMountFrom = -1.85, kMountTo = -0.36, kMountHalf = 0.18;

QString degrees(double v)
{
    const long n = std::lround(v);
    return (n < 0 ? u"−"_s : n > 0 ? u"+"_s : QString()) + QString::number(std::abs(n)) + u"°"_s;
}
} // namespace

bool GimbalItem::Axis::operator==(const Axis &o) const
{
    return std::abs(deg - o.deg) < 0.2 && std::abs(fov - o.fov) < 0.2 && atEnd == o.atEnd && ends == o.ends;
}

GimbalItem::GimbalItem(QQuickItem *parent) : QQuickPaintedItem(parent) { setAntialiasing(true); }

void GimbalItem::componentComplete()
{
    QQuickPaintedItem::componentComplete();
    if (VehicleModel::s_instance) connect(VehicleModel::s_instance, &VehicleModel::updated, this, &GimbalItem::refresh);
    refresh();
}

void GimbalItem::refresh()
{
    const auto s = VehicleModel::s_instance ? VehicleModel::s_instance->state() : nullptr;
    const bool replay = s && s->mode == "REPLAY"_L1;
    const bool shown = s && (replay ? s->gimbal.time != 0 : s->connected && s->hasGimbal(wallMs()));
    if (shown) {
        FramePreviewController::View view;
        if (FramePreviewController::s_instance) view = FramePreviewController::s_instance->viewOf(*s);
        Axis tilt{s->gimbal.pitch * kRad, view.vfov, s->gimbalTiltAtLimit(), {}};
        const Axis pan{s->gimbal.yawBody * kRad, 0, s->gimbalPanAtLimit(), {}};
        if (const auto &l = s->gimbalLimits; l && l->pitchMax > l->pitchMin && l->pitchMax - l->pitchMin < 2 * kPi - 0.01)
            tilt.ends = std::pair(l->pitchMin * kRad, l->pitchMax * kRad);
        if (!m_shown || !(tilt == m_tilt) || !(pan == m_pan)) {
            m_tilt = tilt;
            m_pan = pan;
            update();
        }
    }
    if (shown == m_shown) return;
    m_shown = shown;
    emit shownChanged();
}

QVariantMap GimbalItem::readings() const
{
    return {{u"shown"_s, m_shown}, {u"tilt"_s, m_tilt.deg}, {u"pan"_s, m_pan.deg}, {u"tiltAtEnd"_s, m_tilt.atEnd}, {u"panAtEnd"_s, m_pan.atEnd}};
}

void GimbalItem::paint(QPainter *p)
{
    const double w = width(), h = height();
    if (w <= 0 || h <= 0 || !m_shown) return;
    p->setRenderHint(QPainter::Antialiasing);
    p->setRenderHint(QPainter::TextAntialiasing);
    for (const bool shadow : {true, false}) {
        p->save();
        if (shadow) p->translate(kShadowOffset, kShadowOffset);
        draw(p, w, h, shadow);
        p->restore();
    }
}

void GimbalItem::draw(QPainter *p, double w, double h, bool shadow)
{
    const double spread = shadow ? kShadowSpread : 0;
    const QFont figures = uiFont(17), small = uiFont(10);
    const double fh = QFontMetricsF(figures).height();
    const double room = h - fh - 2;
    // Across: the mount behind the camera, the cone ahead of it
    const double r = std::min(room / (2 * kReach + 0.1), w / (kReach - kMountFrom + 0.1));
    if (r < 8) return;
    const QPointF c((w - (kReach - kMountFrom) * r) / 2 - kMountFrom * r, room / 2);

    const auto pen = [&](const QColor &col, double width) { return QPen(ink(col, shadow), width + spread, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin); };
    // Screen angles: degrees clockwise from the right, where the nose is
    const auto at = [](QPointF from, double deg, double d) { return from + QPointF(std::cos(deg * kDeg) * d, std::sin(deg * kDeg) * d); };
    const double tilt = -m_tilt.deg;

    p->setBrush(Qt::NoBrush);
    p->setPen(pen(kText, kLineW));
    for (const double y : {-kMountHalf, kMountHalf}) p->drawLine(c + QPointF(kMountFrom * r, y * r), c + QPointF(kMountTo * r, y * r));

    // What the camera sees
    const QPointF lens = at(c, tilt, kLens * r);
    const double half = std::clamp(m_tilt.fov, 2.0, 150.0) / 2, reach = (kReach - kLens) * r;
    const double side = reach / std::max(0.35, std::cos(half * kDeg));
    const QPointF up = at(lens, tilt - half, side), down = at(lens, tilt + half, side);
    if (!shadow) {
        QLinearGradient g(lens, at(lens, tilt, reach));
        QColor near = m_tilt.atEnd ? kRed : kIdle, far = near;
        near.setAlphaF(0.42f);
        far.setAlphaF(0.04f);
        g.setColorAt(0, near);
        g.setColorAt(1, far);
        QPainterPath path(lens);
        path.lineTo(up);
        path.lineTo(down);
        path.closeSubpath();
        p->fillPath(path, g);
    }
    p->setPen(pen(m_tilt.atEnd ? kRed : kText, kLineW));
    p->drawLine(lens, up);
    p->drawLine(lens, down);

    // The ring, with the ends of the travel where they are known
    p->setPen(pen(m_tilt.atEnd ? kRed : kGreen, kRingW));
    p->drawEllipse(c, r, r);
    if (m_tilt.ends) {
        p->setPen(pen(kText, 2));
        for (const double end : {m_tilt.ends->first, m_tilt.ends->second}) p->drawLine(at(c, -end, r * 0.80), at(c, -end, r * 1.16));
    }

    // The camera, turned to its tilt
    p->save();
    p->translate(c);
    p->rotate(tilt);
    p->setPen(pen(kText, kLineW));
    p->setBrush(ink(QColor(30, 36, 48), shadow));
    p->drawRoundedRect(QRectF(-0.36 * r, -0.27 * r, 0.64 * r, 0.54 * r), 0.16 * r, 0.16 * r);
    p->drawLine(QPointF(kLens * r, -0.13 * r), QPointF(kLens * r, 0.13 * r));
    p->restore();

    // The two angles, side by side in a half each
    const auto figure = [&](double left, const QString &name, const Axis &a) {
        const QString value = degrees(a.deg);
        const double nw = QFontMetricsF(small).horizontalAdvance(name) + 6, vw = QFontMetricsF(figures).horizontalAdvance(value);
        const double x = left + (w / 2 - nw - vw) / 2;
        p->setFont(small);
        p->setPen(ink(kText, shadow));
        p->drawText(QRectF(x, room + 2, nw, fh), Qt::AlignLeft | Qt::AlignVCenter, name);
        p->setFont(figures);
        p->setPen(ink(a.atEnd ? kRed : kGreen, shadow));
        p->drawText(QRectF(x + nw, room + 1, vw + 2, fh), Qt::AlignLeft | Qt::AlignVCenter, value);
    };
    figure(0, u"TILT"_s, m_tilt);
    figure(w / 2, u"PAN"_s, m_pan);
}

} // namespace corv
