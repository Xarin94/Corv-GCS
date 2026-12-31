#include "ui/HudInstruments.h"

#include "core/Clock.h"
#include "core/Geo.h"
#include "vehicle/AltRef.h"
#include "vehicle/FlightModes.h"

#include <QElapsedTimer>
#include <QFontMetricsF>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QQuickWindow>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>
#include <QSet>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
// Modern synthetic-vision HUD style: fine 1.5 px geometric strokes with a soft
// 0.7 px contrast casing for crisp legibility against bright sky, snow, and terrain.
const QColor kInk(255, 255, 255);
const QColor kShadow(0, 0, 0, 215);
const QColor kGround(196, 146, 92);        // tan: earth (AC 25-11B table 5-1)
const QColor kRed(0xEF, 0x44, 0x44);      // flight envelope limit
const QColor kOrange(0xF5, 0x9E, 0x0B);   // ... that a permission lifts
const QColor kWindow(10, 12, 14, 225);     // behind the figures
constexpr double kShadowOffset = 1.1;
constexpr double kShadowWidth = 3.2;
constexpr double kLineWidth = 1.85;
constexpr int kMaxMsgs = 5;
constexpr qint64 kMsgDurationMs = 5000;

/// `figures`: numbers with equal digits; else words. B612 has equal digits in its proportional cut,
/// whose narrow decimal point reads better than that of the mono.
QFont hudFont(double px, bool figures = true)
{
    QFont f;
    // B612: drawn for Airbus cockpit displays; Plex for the glyphs it lacks
    f.setFamilies({u"B612"_s, figures ? u"IBM Plex Mono"_s : u"IBM Plex Sans"_s});
    f.setPixelSize(std::max(1, int(std::lround(px))));
    f.setWeight(QFont::Bold);
    return f;
}

/// fillText with canvas textAlign / textBaseline semantics.
void textAt(QPainter *p, double x, double y, const QString &t, Qt::Alignment h, Qt::Alignment v)
{
    const QFontMetricsF fm(p->font());
    const double w = fm.horizontalAdvance(t);
    double tx = x, ty = y;
    if (h & Qt::AlignRight) tx -= w;
    else if (h & Qt::AlignHCenter) tx -= w / 2;
    if (v & Qt::AlignVCenter) ty += (fm.ascent() - fm.descent()) / 2;
    else if (v & Qt::AlignTop) ty += fm.ascent();
    else if (v & Qt::AlignBottom) ty -= fm.descent();
    p->drawText(QPointF(tx, ty), t);
}

/// Precision vector pen: round caps & joins, dash lengths in pixels.
QPen hudPen(const QColor &c, double w, std::initializer_list<qreal> dashPx = {})
{
    QPen pen(c, w, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (dashPx.size()) {
        QList<qreal> d;
        for (qreal v : dashPx) d << v / w;
        pen.setDashPattern(d);
    }
    return pen;
}

template <class F>
void withShadow(QPainter *p, F &&draw)
{
    p->save();
    p->translate(kShadowOffset, kShadowOffset);
    draw(kShadow, kShadowWidth);
    p->restore();
    draw(kInk, kLineWidth);
}

/// The same with a colour of its own, for instruments of more than one colour.
template <class F>
void inColor(QPainter *p, const QColor &c, F &&draw)
{
    p->save();
    p->translate(kShadowOffset, kShadowOffset);
    draw(kShadow, kShadowWidth);
    p->restore();
    draw(c, kLineWidth);
}

void shadowedText(QPainter *p, const QColor &c, double x, double y, const QString &t, Qt::Alignment h, Qt::Alignment v)
{
    inColor(p, c, [&](const QColor &k, double) {
        p->setPen(k);
        textAt(p, x, y, t, h, v);
    });
}

void fillPolygon(QPainter *p, const QColor &c, std::initializer_list<QPointF> pts)
{
    p->setPen(Qt::NoPen);
    p->setBrush(c);
    p->drawPolygon(pts.begin(), int(pts.size()));
    p->setBrush(Qt::NoBrush);
}

// ── Tinted texture material ────────────────────────────────────────────────

class HudTintMaterial : public QSGMaterial
{
public:
    HudTintMaterial() { setFlag(Blending); }
    ~HudTintMaterial() override { delete texture; }
    QSGMaterialType *type() const override
    {
        static QSGMaterialType t;
        return &t;
    }
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;
    int compare(const QSGMaterial *other) const override
    {
        auto *o = static_cast<const HudTintMaterial *>(other);
        if (texture != o->texture) return texture < o->texture ? -1 : 1;
        if (tint != o->tint) return tint.rgba() < o->tint.rgba() ? -1 : 1;
        return 0;
    }
    QSGTexture *texture = nullptr;
    QColor tint = Qt::white;
};

class HudTintShader : public QSGMaterialShader
{
public:
    HudTintShader()
    {
        setShaderFileName(VertexStage, u":/hudshaders/hudtint.vert.qsb"_s);
        setShaderFileName(FragmentStage, u":/hudshaders/hudtint.frag.qsb"_s);
    }
    bool updateUniformData(RenderState &state, QSGMaterial *newMat, QSGMaterial *oldMat) override
    {
        QByteArray *buf = state.uniformData();
        bool changed = false;
        if (state.isMatrixDirty()) {
            std::memcpy(buf->data(), state.combinedMatrix().constData(), 64);
            changed = true;
        }
        auto *m = static_cast<HudTintMaterial *>(newMat);
        auto *o = static_cast<HudTintMaterial *>(oldMat);
        if (!o || o->tint != m->tint) {
            const float t[4] = {float(m->tint.redF()), float(m->tint.greenF()), float(m->tint.blueF()), 1.f};
            std::memcpy(buf->data() + 64, t, 16);
            changed = true;
        }
        if (state.isOpacityDirty()) {
            const float op = state.opacity();
            std::memcpy(buf->data() + 80, &op, 4);
            changed = true;
        }
        return changed;
    }
    void updateSampledImage(RenderState &state, int binding, QSGTexture **texture, QSGMaterial *newMat, QSGMaterial *) override
    {
        if (binding != 1) return;
        auto *m = static_cast<HudTintMaterial *>(newMat);
        if (m->texture) m->texture->commitTextureOperations(state.rhi(), state.resourceUpdateBatch());
        *texture = m->texture;
    }
};

QSGMaterialShader *HudTintMaterial::createShader(QSGRendererInterface::RenderMode) const { return new HudTintShader; }

class HudNode : public QSGGeometryNode
{
public:
    HudNode() : m_geometry(QSGGeometry::defaultAttributes_TexturedPoint2D(), 4)
    {
        setGeometry(&m_geometry);
        setMaterial(&m_material);
    }
    HudTintMaterial m_material;
    QSGGeometry m_geometry;
};
} // namespace

double HudFrame::projectAngle(double rad) const { return std::tan(rad) * pxPerRad; }

// ── HudInstrument ──────────────────────────────────────────────────────────

HudInstrument::HudInstrument(HudItem *hud, QQuickItem *parent) : QQuickItem(parent), m_hud(hud)
{
    setFlag(ItemHasContents, true);
    setAntialiasing(true);
}

QSGNode *HudInstrument::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<HudNode *>(old);
    const QSizeF size(width(), height());
    if (size.isEmpty() || !window()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new HudNode;
        m_dirty = true;
    }
    const qreal dpr = window()->effectiveDevicePixelRatio();
    if (m_dirty || !node->m_material.texture) {
        QElapsedTimer t;
        t.start();
        const QSize px(int(std::ceil(size.width() * dpr)), int(std::ceil(size.height() * dpr)));
        QImage img(px, QImage::Format_ARGB32_Premultiplied);
        img.setDevicePixelRatio(dpr);
        img.fill(Qt::transparent);
        {
            QPainter p(&img);
            p.setRenderHint(QPainter::Antialiasing, true);
            p.setRenderHint(QPainter::TextAntialiasing, true);
            draw(&p);
        }
        QSGTexture *tex = window()->createTextureFromImage(img, QQuickWindow::TextureHasAlphaChannel);
        tex->setFiltering(QSGTexture::Linear);   // the ladder and the sky pointer turn
        delete node->m_material.texture;
        node->m_material.texture = tex;
        node->markDirty(QSGNode::DirtyMaterial);
        m_dirty = false;
        m_hud->addPaintTime(t.nsecsElapsed());
    }
    if (node->m_material.tint != m_tint) {
        node->m_material.tint = m_tint;
        node->markDirty(QSGNode::DirtyMaterial);
    }
    QSGGeometry::updateTexturedRectGeometry(&node->m_geometry, QRectF(QPointF(0, 0), size), QRectF(0, 0, 1, 1));
    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}

void HudInstrument::repaintIf(const HudKey &k)
{
    if (m_keyed && k.h == m_key) return;
    m_key = k.h;
    m_keyed = true;
    m_dirty = true;
    update();
}

void HudInstrument::setTint(const QColor &c)
{
    if (c == m_tint) return;
    m_tint = c;
    update();
}

void HudInstrument::place(double x, double y)
{
    const qreal dpr = window() ? window()->effectiveDevicePixelRatio() : 1.0;
    setPosition(QPointF(std::round(x * dpr) / dpr, std::round(y * dpr) / dpr));
}

void HudInstrument::resizeTo(double w, double h)
{
    w = std::ceil(w);
    h = std::ceil(h);
    if (w == width() && h == height()) return;
    setSize(QSizeF(w, h));
    m_keyed = false;   // a new texture: paint it whatever the key says
}

namespace {
/// Half width of the attitude area: the tapes start here on both sides of the centre.
double datumOffset(const HudFrame &f)
{
    // The altitude tape with its window stands between here and the telemetry column
    return std::clamp((f.W - f.rightInset - f.W / 2) - HudTape::kWindowW - 12.0, 126.0, 280.0);
}
/// The bank arc: its 60 degree ends stay clear of the tapes in a narrow window.
double bankRadius(const HudFrame &f)
{
    return std::round(std::min({180.0, f.H * 0.28, (datumOffset(f) - 20.0) / std::sin(kPi / 3)}));
}
} // namespace

// ── Pitch ladder and horizon (drawHorizonLadder, drawPitchLadder) ───────────
// Painted once for -90..+90 degrees; the roll frame rotates it and the pitch
// moves it, both on the GPU.

void HudLadder::sync(const HudFrame &f)
{
    setTint(f.color);
    m_pxPerDeg = f.pxPerDeg;
    m_horizonHalf = std::round(datumOffset(f) - 24.0)   /* clear of the trends and the targets */;
    const double halfH = 90 * f.pxPerDeg + 40;
    resizeTo(640, 2 * halfH);
    // In the roll frame (origin on the HUD centre): the horizon sits pitchShift below it
    place(-320, -halfH + f.pitchShift * f.pxPerRad);
    repaintIf(HudKey() << qint64(std::lround(f.pxPerDeg * 100)) << qint64(m_horizonHalf));
}

void HudLadder::draw(QPainter *p)
{
    const double cx = width() / 2, cy = height() / 2;
    withShadow(p, [&](const QColor &c, double lw) {
        p->save();
        p->translate(cx, cy);
        {   // Horizon line with wider uncluttered centre aperture
            const double length = 2 * m_horizonHalf, space = 96, q = 9;
            QPainterPath path;
            path.moveTo(space / 2, 0); path.lineTo(length / 2 - q, 0); path.lineTo(length / 2, q);
            path.moveTo(-space / 2, 0); path.lineTo(-(length / 2 - q), 0); path.lineTo(-length / 2, q);
            p->setPen(hudPen(c, lw));
            p->drawPath(path);
        }
        p->setFont(hudFont(13));
        const double textW = QFontMetricsF(p->font()).horizontalAdvance(u"-90"_s);
        for (int deg = -90; deg <= 90; deg += 10) {
            if (deg == 0) continue;
            const double y = -(deg * m_pxPerDeg), length = 184, space = 92, q = 9;
            const double dq = deg > 0 ? q : -q;
            QPainterPath path;
            path.moveTo(space / 2, y); path.lineTo(length / 2 - q, y); path.lineTo(length / 2, y + dq);
            path.moveTo(-space / 2, y); path.lineTo(-(length / 2 - q), y); path.lineTo(-length / 2, y + dq);
            p->setPen(deg < 0 ? hudPen(c, lw, {8, 6}) : hudPen(c, lw));
            p->drawPath(path);
            p->setPen(c);
            textAt(p, length / 2 + 5 + textW, y + dq / 2, QString::number(deg), Qt::AlignRight, Qt::AlignVCenter);
            textAt(p, -(length / 2 + 5), y + dq / 2, QString::number(deg), Qt::AlignRight, Qt::AlignVCenter);
        }
        p->restore();
    });
}

// ── Sky pointer and slip/skid (the rotating half of drawBankArc) ───────────

void HudSkyPointer::sync(const HudFrame &f)
{
    setTint(f.color);
    const double radius = bankRadius(f);
    m_skid = std::round(std::clamp(-f.s->ay / 9.81 * 2, -1.0, 1.0) * 16);
    resizeTo(64, 32);
    place(-32, -radius);   // local (32, 0) is (0, -radius) of the roll frame
    repaintIf(HudKey() << qint64(m_skid));
}

void HudSkyPointer::draw(QPainter *p)
{
    withShadow(p, [&](const QColor &c, double) {
        fillPolygon(p, c, {{32, 3}, {25, 16}, {39, 16}});
        const double x = 32 + m_skid;
        fillPolygon(p, c, {{x - 8, 20}, {x + 8, 20}, {x + 10, 27}, {x - 10, 27}});
    });
}

// ── Bank scale (the fixed half of drawBankArc) ─────────────────────────────

void HudBankScale::sync(const HudFrame &f)
{
    setTint(f.color);
    m_radius = bankRadius(f);
    resizeTo(2 * (m_radius + 20), m_radius / 2 + 28);
    place(std::round(f.W / 2) - m_radius - 20, std::round(f.H / 2) - m_radius - 20);
    repaintIf(HudKey() << qint64(m_radius));
}

void HudBankScale::draw(QPainter *p)
{
    const double r = m_radius;
    withShadow(p, [&](const QColor &c, double lw) {
        p->save();
        p->translate(r + 20, r + 20);
        p->setPen(hudPen(c, lw));
        for (int t : {-60, -45, -30, -20, -10, 10, 20, 30, 45, 60}) {
            const double len = std::abs(t) % 30 == 0 ? 14 : std::abs(t) == 45 ? 10 : 7;
            p->save();
            p->rotate(t);
            p->drawLine(QPointF(0, -r), QPointF(0, -r - len));
            p->restore();
        }
        // Zero reference, apex down, outside the arc
        const QPointF zero[3] = {{0, -r - 2}, {-7, -r - 15}, {7, -r - 15}};
        p->drawPolygon(zero, 3);
        p->restore();
    });
}

// ── Flight path marker and speed error worm (drawFlightPath, drawSpeedError) ─

void HudFpm::sync(const HudFrame &f)
{
    const VehicleState &s = *f.s;
    setTint(f.color);
    // Air-relative in both modes: its offset from the horizon stays aoa - pitch
    double x = f.projectAngle(s.ssa), y = f.projectAngle(s.aoa - f.pose.pitch + f.pitchShift);
    m_caged = std::abs(x) > f.cageX || std::abs(y) > f.cageY;
    x = std::clamp(x, -f.cageX, f.cageX);
    y = std::clamp(y, -f.cageY, f.cageY);
    m_worm = 0;
    if (f.navFresh) {
        const double len = std::clamp(-s.aspdError * 6, -40.0, 40.0);   // grows up when fast
        if (std::abs(len) >= 4) m_worm = std::round(len);
    }
    resizeTo(64, 112);
    place(f.W / 2 + x - 32, f.H / 2 + y - 56);
    repaintIf(HudKey() << qint64(m_caged) << qint64(m_worm));
}

void HudFpm::draw(QPainter *p)
{
    const double cx = 32, cy = 56;
    withShadow(p, [&](const QColor &c, double lw) {
        p->setPen(m_caged ? hudPen(c, lw, {4, 4}) : hudPen(c, lw));
        const double r = 8, wing = 12, fin = 8;
        QPainterPath path;
        path.addEllipse(QPointF(cx, cy), r, r);
        path.moveTo(cx + r, cy); path.lineTo(cx + r + wing, cy);
        path.moveTo(cx - r, cy); path.lineTo(cx - r - wing, cy);
        path.moveTo(cx, cy - r); path.lineTo(cx, cy - r - fin);
        p->drawPath(path);
    });
    if (m_worm != 0)
        withShadow(p, [&](const QColor &c, double) {
            p->setPen(hudPen(c, kLineWidth + 2));
            p->drawLine(QPointF(cx - 20, cy), QPointF(cx - 20, cy - m_worm));
        });
}

// ── Ground-track diamond (drawGroundTrackMarker) ───────────────────────────

void HudTrackMarker::sync(const HudFrame &f)
{
    const VehicleState &s = *f.s;
    setTint(f.color);
    // GPS-only trajectory: track vs heading, flight-path angle vs pitch
    double x = f.projectAngle(wrapPi(s.track - f.pose.yaw)), y = f.projectAngle(f.pitchShift - s.gamma);
    m_caged = std::abs(x) > f.cageX || std::abs(y) > f.cageY;
    x = std::clamp(x, -f.cageX, f.cageX);
    y = std::clamp(y, -f.cageY, f.cageY);
    resizeTo(24, 24);
    place(f.W / 2 + x - 12, f.H / 2 + y - 12);
    repaintIf(HudKey() << qint64(m_caged));
}

void HudTrackMarker::draw(QPainter *p)
{
    withShadow(p, [&](const QColor &c, double lw) {
        p->setPen(m_caged ? hudPen(c, lw, {4, 4}) : hudPen(c, lw));
        const double d = 7;
        const QPointF q[4] = {{12, 12 - d}, {12 + d, 12}, {12, 12 + d}, {12 - d, 12}};
        p->drawPolygon(q, 4);
    });
}

// ── Boresight (drawBoresight): fixed, or moving with the pitch in horizon lock ─

void HudBoresight::sync(const HudFrame &f)
{
    setTint(f.color);
    double y = f.pitchLocked ? -f.projectAngle(f.pose.pitch) : 0;
    m_caged = f.pitchLocked && std::abs(y) > f.cageY;
    y = std::clamp(y, -f.cageY, f.cageY);
    resizeTo(84, 32);
    place(f.W / 2 - 42, f.H / 2 + y - 10);
    repaintIf(HudKey() << qint64(m_caged));
}

void HudBoresight::draw(QPainter *p)
{
    withShadow(p, [&](const QColor &c, double lw) {
        p->setPen(m_caged ? hudPen(c, lw, {4, 4}) : hudPen(c, lw));
        const double cx = 42, y = 10, wingLen = 25, gap = 8, drop = 12;
        QPainterPath path;
        path.addEllipse(QPointF(cx, y), 3, 3);
        path.moveTo(cx - gap, y); path.lineTo(cx - gap - wingLen, y); path.lineTo(cx - gap - wingLen, y + drop);
        path.moveTo(cx + gap, y); path.lineTo(cx + gap + wingLen, y); path.lineTo(cx + gap + wingLen, y + drop);
        p->drawPath(path);
    });
}

// ── Heading, a figure over the navigation compass ──────────────────────────
// Top centre where the compass has no room.

namespace {
struct HeadingBox {
    double textWidth, length, height;
};
HeadingBox headingBox()
{
    const double fontSize = 16, textSide = 9, textTop = 4;
    const double textWidth = QFontMetricsF(hudFont(fontSize)).horizontalAdvance(u"360"_s);
    const double length = textSide * 2 + textWidth;
    return {textWidth, length, textTop * 2 + fontSize + 6};
}
} // namespace

void HudHeading::sync(const HudFrame &f)
{
    m_color = f.color;
    const int hdg = int(std::lround(f.pose.yaw * kRad));
    m_heading = ((hdg % 360) + 360) % 360;
    const HeadingBox box = headingBox();
    resizeTo(box.length + 8, box.height + 8);
    // Its pointer on the ring
    const double y = HudCompass::shown(f) ? HudCompass::top(f) + HudCompass::kHead - box.height - 2 : f.topInset + 12;
    place((HudCompass::shown(f) ? HudCompass::centreX(f) : f.W / 2) - box.length / 2 - 4, std::round(y) - 4);
    repaintIf(HudKey() << qint64(m_heading) << qint64(m_color.rgba()));
}

void HudHeading::draw(QPainter *p)
{
    const HeadingBox box = headingBox();
    const double rectH = box.height - 5;
    p->translate(box.length / 2 + 4, 4);
    p->setPen(hudPen(m_color, 1.4));
    p->setBrush(kWindow);
    p->drawRoundedRect(QRectF(-box.length / 2, 0, box.length, rectH), 3, 3);
    fillPolygon(p, m_color, {{-4, rectH + 1}, {4, rectH + 1}, {0, box.height + 1}});
    p->setPen(kInk);
    p->setFont(hudFont(16));
    textAt(p, 0, rectH / 2, QStringLiteral("%1").arg(m_heading, 3, 10, QLatin1Char('0')), Qt::AlignHCenter, Qt::AlignVCenter);
}

// ── Speed and altitude tapes ───────────────────────────────────────────────
// Airspeed left and altitude right of the attitude, centred on it (14 CFR
// 25.1321(b)), the scales on the side of the attitude as DJI Pilot 2, Garmin
// and Airbus draw them. The strip with the figures only slides; the window,
// the trend, the target and the ground are repainted when they move a pixel.

namespace {
constexpr double kTrendSeconds = 6;

/// A mode in which the autopilot flies to a target of its own (NAV_CONTROLLER_OUTPUT means something)
bool guided(const HudFrame &f)
{
    static const QSet<QString> m = {u"AUTO"_s, u"GUIDED"_s, u"RTL"_s, u"SMART_RTL"_s, u"QRTL"_s, u"AUTO_RTL"_s};
    return f.navFresh && m.contains(f.s->flightMode);
}


/// Shared by both tapes, in item coordinates with y = 0 on the present value: `edge` is the side of
/// the attitude, `out` the direction away from it (-1 left, +1 right).
void drawTrend(QPainter *p, double edge, double out, double trend)
{
    if (std::abs(trend) < 5) return;
    const double x = edge - out * 5, tip = trend > 0 ? -1 : 1;
    inColor(p, kInk, [&](const QColor &c, double) {
        p->setPen(hudPen(c, 2.4));
        p->drawLine(QPointF(x, 0), QPointF(x, -trend));
        fillPolygon(p, c, {{x - 4, -trend}, {x + 4, -trend}, {x, -trend + 5 * tip}});
    });
}

/// The target, an arrowhead on the inner side of the tape that points at it on the scale; at the end of
/// the tape while beyond it.
void drawBug(QPainter *p, const QColor &color, double edge, double out, double y)
{
    inColor(p, color, [&](const QColor &c, double) { fillPolygon(p, c, {{edge + out * 2, y}, {edge + out * 15, y - 8}, {edge + out * 15, y + 8}}); });
}

/// A stretch of a tape that cannot be flown, hatched from top to bottom with a firm line at `line`:
/// the ground under the vehicle, the heights over a limit.
void drawMask(QPainter *p, const QColor &color, double left, double top, double bottom, double line)
{
    const QRectF r(left, top, HudTape::kWidth, bottom - top);
    QColor c = color;
    c.setAlpha(96);
    p->fillRect(r, c);
    p->save();
    p->setClipRect(r);
    c.setAlpha(170);
    p->setPen(QPen(c, 1.2));
    for (double y = top - HudTape::kWidth; y < bottom; y += 9) p->drawLine(QPointF(left, y + HudTape::kWidth), QPointF(left + HudTape::kWidth, y));
    p->restore();
    p->fillRect(QRectF(left, line, HudTape::kWidth, 2.5), color);
}

void drawWindow(QPainter *p, const QColor &frame, double edge, double out, const QString &text)
{
    constexpr double w = HudTape::kWindowW, h = HudTape::kWindowH;
    const QRectF r(out < 0 ? edge - w : edge, -h / 2, w, h);
    p->setPen(hudPen(frame, 1.5));
    p->setBrush(kWindow);
    p->drawRoundedRect(r, 3, 3);
    fillPolygon(p, frame, {{edge - out, -5}, {edge - out, 5}, {edge - out * 7, 0}});
    p->setPen(kInk);
    p->setFont(hudFont(20));
    textAt(p, r.right() - 8, 0, text, Qt::AlignRight, Qt::AlignVCenter);
}
} // namespace

bool HudTape::airspeed(const HudFrame &f)
{
    // Planes only: a multirotor's airspeed is an estimate that is noise in the hover, a rover has none
    return modes::isPlaneType(f.s->vehicleType);
}

HudTape HudTape::spec(const HudFrame &f, Kind k)
{
    const bool plane = modes::isPlaneType(f.s->vehicleType);
    HudTape t;
    if (k == Speed) {
        if (plane) t.pxPer = 5, t.minor = 2, t.major = 10, t.span = 60;
        else t.pxPer = 9, t.minor = 1, t.major = 5, t.span = 40;
    } else {
        if (plane) t.pxPer = 1, t.minor = 10, t.major = 50, t.span = 400;
        else t.pxPer = 2, t.minor = 5, t.major = 20, t.span = 200;
    }
    return t;
}

double HudTape::value(const HudFrame &f, Kind k)
{
    const VehicleState &s = *f.s;
    if (k == Altitude) return altref::msl(s, f.onEllipsoid) + f.altShift;
    const double v = airspeed(f) ? s.as : s.gs;
    return std::isfinite(v) ? std::max(0.0, v) : 0.0;
}

QRectF HudTape::rect(const HudFrame &f, Kind k)
{
    const double cx = std::round(f.W / 2), cy = std::round(f.H / 2), off = std::round(datumOffset(f));
    const double half = std::round(std::min(150.0, f.H * 0.2));
    if (!f.tapesOn) return {};
    if (k == Speed) {
        if (cx - off - kWindowW < f.leftInset) return {};
        return {cx - off - kWidth, cy - half, kWidth, 2 * half};
    }
    if (cx + off + kWindowW > f.W - f.rightInset + 6) return {};
    return {cx + off, cy - half, kWidth, 2 * half};
}

void HudTapeStrip::sync(const HudFrame &f)
{
    const QRectF r = HudTape::rect(f, m_kind);
    if (r.isEmpty()) return;   // its clip is hidden
    setTint(f.color);
    m_tape = HudTape::spec(f, m_kind);
    const double v = HudTape::value(f, m_kind), half = r.height() / 2;
    const double base = std::round(v / m_tape.span) * m_tape.span;
    const double reach = m_tape.span / 2 + half / m_tape.pxPer + m_tape.major;
    m_top = base + reach;
    m_bottom = base - reach;
    resizeTo(r.width(), 2 * reach * m_tape.pxPer);
    place(0, half - (m_top - v) * m_tape.pxPer);
    repaintIf(HudKey() << std::llround(base) << std::llround(reach * 100) << std::llround(m_tape.pxPer * 10));
}

void HudTapeStrip::draw(QPainter *p)
{
    const bool speed = m_kind == HudTape::Speed;
    const double w = width(), edge = speed ? w : 0, out = speed ? -1 : 1;
    p->setFont(hudFont(12));
    withShadow(p, [&](const QColor &c, double lw) {
        QPainterPath ticks;
        ticks.moveTo(edge + out, 0);
        ticks.lineTo(edge + out, height());
        const int perMajor = int(std::lround(m_tape.major / m_tape.minor));
        for (auto i = std::llround(std::ceil(m_bottom / m_tape.minor)); i * m_tape.minor <= m_top; ++i) {
            if (speed && i < 0) continue;
            const double y = (m_top - i * m_tape.minor) * m_tape.pxPer;
            const bool major = i % perMajor == 0;
            ticks.moveTo(edge + out, y);
            ticks.lineTo(edge + out * (major ? 12 : 6), y);
            if (!major) continue;
            p->setPen(c);
            textAt(p, edge + out * 17, y, QString::number(std::lround(i * m_tape.minor)), speed ? Qt::AlignRight : Qt::AlignLeft, Qt::AlignVCenter);
        }
        p->setPen(hudPen(c, lw == kLineWidth ? 1.3 : 2.4));
        p->drawPath(ticks);
    });
}

// Room above and under a tape for its captions
namespace { constexpr double kCaption = 34; }

void HudSpeedTape::sync(const HudFrame &f)
{
    const QRectF r = HudTape::rect(f, HudTape::Speed);
    setVisible(!r.isEmpty());
    const VehicleState &s = *f.s;
    const double v = HudTape::value(f, HudTape::Speed);
    // Trend: the slope of a one-second low-pass of the speed; from scratch for another vehicle or after a gap
    const double dt = (f.nowMs - m_filteredAt) / 1000;
    if (m_sysId != s.systemId || dt < 0 || dt > 1) m_filtered = v;
    else m_filtered += (v - m_filtered) * dt;
    m_sysId = s.systemId;
    m_filteredAt = f.nowMs;
    if (r.isEmpty()) return;

    const HudTape t = HudTape::spec(f, HudTape::Speed);
    m_half = r.height() / 2;
    m_color = f.color;
    m_target = f.target;
    m_trend = std::round(std::clamp((v - m_filtered) * kTrendSeconds * t.pxPer, -m_half + 8, m_half - 8));
    const bool air = HudTape::airspeed(f);
    m_tag = air ? u"IAS m/s"_s : u"GS m/s"_s;
    m_main = QString::number(v, 'f', 1);
    m_sub = air && std::isfinite(s.gs) ? u"GS %1"_s.arg(std::max(0.0, s.gs), 0, 'f', 1) : QString();
    const double vs = std::isfinite(s.vs) && std::abs(s.vs) >= 0.05 ? s.vs : 0;
    m_vs = u"VS %1%2"_s.arg(vs > 0 ? u"+"_s : QString()).arg(vs, 0, 'f', 1);
    // What it is to fly at: the airspeed a guided plane reports, else the speed of the mission
    const double target = air && guided(f) && v + s.aspdError > 0.5 ? v + s.aspdError : f.missionSpeed;
    m_hasBug = target > 0;
    m_bug = m_hasBug ? std::round(std::clamp((v - target) * t.pxPer, -m_half, m_half)) : 0;
    m_sel = m_hasBug ? QString::number(target, 'g', 3) : QString();
    resizeTo(HudTape::kWindowW + 24, r.height() + 2 * kCaption);
    place(r.right() - HudTape::kWindowW - 8, r.top() - kCaption);
    repaintIf(HudKey() << m_tag << m_main << m_sub << m_vs << m_sel << qint64(m_trend) << qint64(m_bug) << qint64(m_hasBug) << qint64(m_half)
                       << qint64(m_color.rgba()));
}

void HudSpeedTape::draw(QPainter *p)
{
    const double edge = HudTape::kWindowW + 8;
    p->translate(0, kCaption + m_half);
    drawTrend(p, edge, -1, m_trend);
    if (m_hasBug) drawBug(p, m_target, edge, 1, m_bug);
    drawWindow(p, m_color, edge, -1, m_main);
    p->setFont(hudFont(11, false));
    shadowedText(p, m_color, edge, -m_half - 6, m_tag, Qt::AlignRight, Qt::AlignBottom);
    if (!m_sel.isEmpty()) {
        p->setFont(hudFont(13));
        shadowedText(p, m_target, edge, -m_half - 19, m_sel, Qt::AlignRight, Qt::AlignBottom);
    }
    p->setFont(hudFont(13));
    shadowedText(p, kInk, edge, m_half + 6, m_sub, Qt::AlignRight, Qt::AlignTop);
    shadowedText(p, kInk, edge, m_half + (m_sub.isEmpty() ? 6 : 21), m_vs, Qt::AlignRight, Qt::AlignTop);
}

void HudAltTape::sync(const HudFrame &f)
{
    const QRectF r = HudTape::rect(f, HudTape::Altitude);
    setVisible(!r.isEmpty());
    if (r.isEmpty()) return;
    const VehicleState &s = *f.s;
    const HudTape t = HudTape::spec(f, HudTape::Altitude);
    const double shown = HudTape::value(f, HudTape::Altitude), msl = shown - f.altShift, vs = std::isfinite(s.vs) ? s.vs : 0;
    m_half = r.height() / 2;
    m_color = f.color;
    m_target = f.target;
    m_trend = std::round(std::clamp(vs * kTrendSeconds * t.pxPer, -m_half + 8, m_half - 8));
    m_tag = u"ALT m "_s + (s.relativeMode ? u"REL"_s : altref::tag(altref::Mode(f.altReference)));
    m_main = QString::number(std::lround(shown));
    const auto elev = f.ground;
    if (s.rangefinderDist && std::isfinite(*s.rangefinderDist) && *s.rangefinderDist > 0)
        m_sub = u"RA %1"_s.arg(*s.rangefinderDist, 0, 'f', *s.rangefinderDist < 20 ? 1 : 0);
    else if (f.altReference == altref::Terrain) m_sub = u"MSL %1"_s.arg(std::lround(msl));
    else if (elev) m_sub = u"AGL %1"_s.arg(std::lround(msl - *elev));
    else m_sub.clear();
    // The ground on the tape: from where it is down to the end of the scale
    const double ground = elev ? (msl - *elev) * t.pxPer : 1e9;
    m_hasGround = ground < m_half;
    m_ground = m_hasGround ? std::round(std::max(ground, -m_half)) : 0;
    // What is over the height limit, above the ground turned into MSL. Where the terrain is not loaded the
    // ground is the home's, as for the zones' alerts
    const auto under = elev ? elev : s.relativeMode ? std::nullopt : s.homeAlt;
    const double limit = f.maxAgl >= 0 && under ? *under + f.maxAgl : 1e9;
    const double limitY = (msl - limit) * t.pxPer;
    m_hasLimit = limitY > -m_half;
    m_limit = m_hasLimit ? std::round(std::min(limitY, m_half)) : 0;
    m_max = m_hasLimit ? u"MAX %1"_s.arg(std::lround(limit + f.altShift)) : QString();
    m_limitColor = f.maxFirm ? kRed : kOrange;
    // ArduCopter's error is from the point it has reached along its path, not from the altitude of the
    // waypoint: near zero in a steady climb, it would call the present altitude the target
    m_hasBug = guided(f) && std::isfinite(s.altError) && (modes::isPlaneType(s.vehicleType) || std::abs(s.altError) >= 3);
    m_bug = m_hasBug ? std::round(std::clamp(-s.altError * t.pxPer, -m_half, m_half)) : 0;
    m_sel = m_hasBug ? QString::number(std::lround(shown + s.altError)) : QString();
    resizeTo(HudTape::kWindowW + 24, r.height() + 2 * kCaption);
    place(r.left() - 16, r.top() - kCaption);
    repaintIf(HudKey() << m_tag << m_main << m_sub << m_sel << qint64(m_trend) << qint64(m_bug) << qint64(m_hasBug) << qint64(m_ground)
                       << qint64(m_hasGround) << m_max << qint64(m_limit) << qint64(m_hasLimit) << qint64(m_limitColor.rgba())
                       << qint64(m_half) << qint64(m_color.rgba()));
}

void HudAltTape::draw(QPainter *p)
{
    constexpr double edge = 16;
    p->translate(0, kCaption + m_half);
    if (m_hasGround) {
        drawMask(p, kGround, edge, m_ground, m_half, m_ground);
    }
    if (m_hasLimit) {
        drawMask(p, m_limitColor, edge, -m_half, m_limit, m_limit - 2.5);
        // The limit in MSL, as the scale: over its line, under it at the top of the tape, over the value
        // window where that would hide it
        double y = m_limit + (m_limit + m_half > 20 ? -11 : 10);
        if (std::abs(y) < HudTape::kWindowH / 2 + 9) y = -HudTape::kWindowH / 2 - 10;
        const QRectF plate(edge + 1, y - 7.5, HudTape::kWidth - 2, 15);
        p->fillRect(plate, kWindow);
        p->setPen(m_limitColor);
        textAt(p, plate.center().x(), plate.center().y(), m_max, Qt::AlignHCenter, Qt::AlignVCenter);
    }
    if (m_hasBug) drawBug(p, m_target, edge, -1, m_bug);
    drawTrend(p, edge, 1, m_trend);
    drawWindow(p, m_color, edge, 1, m_main);
    p->setFont(hudFont(11, false));
    shadowedText(p, m_color, edge, -m_half - 6, m_tag, Qt::AlignLeft, Qt::AlignBottom);
    if (!m_sel.isEmpty()) {
        p->setFont(hudFont(13));
        shadowedText(p, m_target, edge, -m_half - 19, m_sel, Qt::AlignLeft, Qt::AlignBottom);
    }
    p->setFont(hudFont(13));
    shadowedText(p, kInk, edge, m_half + 6, m_sub, Qt::AlignLeft, Qt::AlignTop);
}

// ── Navigation compass, bottom centre ──────────────────────────────────────
// The navigation display of DJI Pilot 2 and of a VCSi vehicle panel, heading
// up: where the vehicle goes, home, the waypoint and the wind at a glance.

namespace {
QPointF onRose(double degrees, double r)
{
    const double a = degrees * kDeg;
    return {std::sin(a) * r, -std::cos(a) * r};
}
QString distanceText(double m)
{
    return m >= 1000 ? u"%1 km"_s.arg(m / 1000, 0, 'f', m >= 10000 ? 1 : 2) : u"%1 m"_s.arg(std::lround(m));
}
constexpr double kCompassSide = 118;   // room for the figures on each side of the rose
constexpr double kCompassMargin = 12;  // from the top and from the right edge of the HUD
constexpr double kFmaHalf = 266;       // the mode line is 520 wide, centred: the compass stays clear of it
} // namespace

bool HudCompass::shown(const HudFrame &f)
{
    return f.H >= 640 && centreX(f) - kRadius - kCompassSide >= f.W / 2 + kFmaHalf;
}

/// Top right, over the telemetry column
double HudCompass::centreX(const HudFrame &f)
{
    return std::round(f.W - kCompassMargin - kRadius - kCompassSide);
}

double HudCompass::top(const HudFrame &f)
{
    return shown(f) ? f.topInset + kCompassMargin : f.H - 4;
}

void HudCompassRose::sync(const HudFrame &f)
{
    setVisible(HudCompass::shown(f));
    if (!isVisible()) return;
    constexpr double size = 2 * HudCompass::kRadius + 8;
    setTint(f.color);
    resizeTo(size, size);
    setTransformOrigin(QQuickItem::Center);
    place(HudCompass::centreX(f) - size / 2, std::round(HudCompass::top(f)) + HudCompass::kHead - 4);
    setRotation(-f.pose.yaw * kRad);
    repaintIf(HudKey());
}

void HudCompassRose::draw(QPainter *p)
{
    constexpr double r = HudCompass::kRadius;
    p->translate(width() / 2, height() / 2);
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0, 0, 0, 130));
    p->drawEllipse(QPointF(0, 0), r, r);
    p->setBrush(Qt::NoBrush);
    static const QHash<int, QString> card = {{0, u"N"_s}, {90, u"E"_s}, {180, u"S"_s}, {270, u"W"_s}};
    p->setPen(hudPen(kInk, 1.2));
    p->drawEllipse(QPointF(0, 0), r, r);
    for (int d = 0; d < 360; d += 10) p->drawLine(onRose(d, r), onRose(d, r - (d % 30 ? 4 : 7)));
    for (int d = 0; d < 360; d += 30) {
        p->save();
        p->rotate(d);
        p->setFont(hudFont(card.contains(d) ? 12 : 9, false));
        p->setPen(kInk);
        textAt(p, 0, -r + 15, card.value(d, QString::number(d / 10)), Qt::AlignHCenter, Qt::AlignVCenter);
        p->restore();
    }
}

void HudCompass::sync(const HudFrame &f)
{
    setVisible(shown(f));
    if (!isVisible()) return;
    const VehicleState &s = *f.s;
    const double hdg = f.pose.yaw * kRad;
    const auto rel = [&](double bearing) { return std::round(wrapDeg180(bearing - hdg)); };
    m_color = f.color;
    m_target = f.target;
    m_hasTrack = s.gs > 0.5;
    m_track = m_hasTrack ? rel(s.track * kRad) : 0;

    m_hasHome = s.homeLat && s.homeLon && !s.relativeMode;
    m_homeText.clear();
    m_home = 0;
    if (m_hasHome) {
        const GroundMeters h = latLonToMeters(*s.homeLat, *s.homeLon, {s.lat, s.lon});   // x east, z south
        const double dist = std::hypot(h.x, h.z);
        m_home = rel(std::atan2(h.x, -h.z) * kRad);
        m_homeText = distanceText(dist);
        if (dist < 3) m_hasHome = false;   // on it: no direction worth a mark
    }
    // The target of GCS OPTIONS; no direction on it, none without a position
    m_hasAim = false;
    m_aim = 0;
    if (f.gcsTarget && !s.relativeMode) {
        const GroundMeters g = latLonToMeters(f.gcsTarget->lat, f.gcsTarget->lon, {s.lat, s.lon});
        m_hasAim = std::hypot(g.x, g.z) >= 3;
        if (m_hasAim) m_aim = rel(std::atan2(g.x, -g.z) * kRad);
    }
    m_hasWp = guided(f) && s.wpDist > 0;
    m_wp = m_hasWp ? rel(s.targetBearing) : 0;
    m_wpText = m_hasWp ? distanceText(s.wpDist) : QString();
    m_eteText.clear();
    if (m_hasWp && s.gs > 0.5 && s.wpDist / s.gs < 6000) {
        const int t = int(std::lround(s.wpDist / s.gs));
        m_eteText = u"%1:%2"_s.arg(t / 60).arg(t % 60, 2, 10, QLatin1Char('0'));
    }
    const bool wind = s.windDataTime && wallMs() - s.windDataTime <= 5000 && std::isfinite(s.windSpeed);
    m_hasWind = wind && s.windSpeed >= 0.5;   // a calm has no direction
    m_wind = m_hasWind ? rel(s.windDir) : 0;  // where it blows from
    m_windText = wind ? u"%1 m/s"_s.arg(s.windSpeed, 0, 'f', 1) : QString();

    const TrafficCollisionAlert ca = computeTrafficCollision(s);
    m_hasCollision = ca.active;
    m_collisionBearing = ca.active ? rel(ca.bearing) : 0;
    m_collisionBlink = ca.active && (std::int64_t(f.nowMs / 350.0) % 2 == 0);

    resizeTo(2 * (kRadius + kCompassSide), 2 * kRadius + kHead + 10);
    place(centreX(f) - kRadius - kCompassSide, std::round(top(f)));
    repaintIf(HudKey() << qint64(m_track) << qint64(m_hasTrack) << qint64(m_home) << qint64(m_hasHome) << qint64(m_wp) << qint64(m_wind) << qint64(m_hasWind) << qint64(m_aim) << qint64(m_hasAim)
                       << qint64(m_hasCollision) << qint64(m_collisionBearing) << qint64(m_collisionBlink)
                       << m_homeText << m_wpText << m_eteText << m_windText << qint64(m_color.rgba()));
}

void HudCompass::draw(QPainter *p)
{
    p->translate(kRadius + kCompassSide, kHead + kRadius);
    // The aircraft; the ground track, a hollow diamond on the ring; the wind, an arrow from where it
    // blows towards the aircraft
    if (m_hasTrack)
        inColor(p, m_color, [&](const QColor &c, double lw) {
            const QPointF o = onRose(m_track, kRadius);
            const QPointF d[4] = {o + QPointF(0, -6), o + QPointF(5, 0), o + QPointF(0, 6), o + QPointF(-5, 0)};
            p->setPen(hudPen(c, lw));
            p->setBrush(Qt::NoBrush);
            p->drawPolygon(d, 4);
        });
    if (m_hasWind) {
        p->save();
        p->rotate(m_wind);
        inColor(p, kInk, [&](const QColor &c, double lw) {
            p->setPen(hudPen(c, lw));
            p->drawLine(QPointF(0, -kRadius + 23), QPointF(0, -kRadius + 34));
            fillPolygon(p, c, {{0, -kRadius + 42}, {-4.5, -kRadius + 33}, {4.5, -kRadius + 33}});
        });
        p->restore();
    }
    // Flashing red arrival arrow on the compass rose pointing from the threatening ADS-B aircraft toward ownship
    if (m_hasCollision) {
        p->save();
        p->rotate(m_collisionBearing);
        const QColor red = m_collisionBlink ? QColor(0xFF, 0x2D, 0x2D) : QColor(0xB9, 0x1C, 0x1C);
        // Highlighted warning arc on the compass rim at arrival sector
        if (m_collisionBlink) {
            p->setPen(QPen(QColor(0, 0, 0, 210), 6.5, Qt::SolidLine, Qt::RoundCap));
            p->drawArc(QRectF(-kRadius, -kRadius, 2 * kRadius, 2 * kRadius), (90 - 18) * 16, 36 * 16);
            p->setPen(QPen(red, 3.8, Qt::SolidLine, Qt::RoundCap));
            p->drawArc(QRectF(-kRadius, -kRadius, 2 * kRadius, 2 * kRadius), (90 - 18) * 16, 36 * 16);
        }
        // Bold inward arrow from arrival direction toward ownship (pulses bright/dark so direction is never lost)
        p->setPen(QPen(QColor(0, 0, 0, 220), 5.4, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(0, -kRadius - 8), QPointF(0, -kRadius + 22));
        p->setPen(QPen(red, 3.2, Qt::SolidLine, Qt::RoundCap));
        p->drawLine(QPointF(0, -kRadius - 8), QPointF(0, -kRadius + 22));
        fillPolygon(p, QColor(0, 0, 0, 220), {{0, -kRadius + 34}, {-9.5, -kRadius + 18}, {9.5, -kRadius + 18}});
        fillPolygon(p, red, {{0, -kRadius + 32}, {-7.5, -kRadius + 19}, {7.5, -kRadius + 19}});
        if (m_collisionBlink) {
            fillPolygon(p, QColor(0xFF, 0xFF, 0xFF, 230), {{0, -kRadius + 28}, {-3.5, -kRadius + 21}, {3.5, -kRadius + 21}});
        }
        p->restore();
    }
    inColor(p, kInk, [&](const QColor &c, double) { fillPolygon(p, c, {{0, -9}, {6.5, 8}, {0, 4.5}, {-6.5, 8}}); });
    if (m_hasWp)
        inColor(p, m_target, [&](const QColor &c, double) {
            const QPointF o = onRose(m_wp, kRadius);
            fillPolygon(p, c, {o + QPointF(0, -7), o + QPointF(6, 0), o + QPointF(0, 7), o + QPointF(-6, 0)});
        });
    if (m_hasHome) {
        const QPointF o = onRose(m_home, kRadius);
        p->setPen(hudPen(m_color, 1.5));
        p->setBrush(kWindow);
        p->drawEllipse(o, 8, 8);
        p->setBrush(Qt::NoBrush);
        p->setPen(kInk);
        p->setFont(hudFont(10, false));
        textAt(p, o.x(), o.y(), u"H"_s, Qt::AlignHCenter, Qt::AlignVCenter);
    }

    if (m_hasAim) {
        // Red as its pole in the 3D view
        const QPointF o = onRose(m_aim, kRadius);
        p->setPen(QPen(kWindow, 1.5));
        p->setBrush(kRed);
        p->drawEllipse(o, 7.5, 7.5);
        p->setPen(QPen(kInk, 1.5));
        p->setBrush(Qt::NoBrush);
        p->drawEllipse(o, 3, 3);
    }

    // Figures: wind and home left, waypoint right
    const auto figure = [&](double side, double y, const QString &label, const QString &value, const QColor &c) {
        const Qt::Alignment h = side < 0 ? Qt::AlignRight : Qt::AlignLeft;
        const double x = side * (kRadius + 20);
        p->setFont(hudFont(10, false));
        shadowedText(p, m_color, x, y, label, h, Qt::AlignBottom);
        p->setFont(hudFont(14));
        shadowedText(p, c, x, y + 2, value, h, Qt::AlignTop);
    };
    if (!m_windText.isEmpty()) figure(-1, -20, u"WIND"_s, m_windText, kInk);
    if (!m_homeText.isEmpty()) figure(-1, 26, u"HOME"_s, m_homeText, kInk);
    if (m_hasWp) figure(1, -20, u"WAYPOINT"_s, m_wpText, m_target);
    if (!m_eteText.isEmpty()) figure(1, 26, u"TIME"_s, m_eteText, m_target);
}

// ── Flight mode annunciator, top centre ─────────────────────────────
// Three cells: arming, the mode in green (engaged), the guidance in cyan. A
// new mode stands in a white frame for ten seconds, as on an Airbus FMA.

double HudFma::top(const HudFrame &f) { return f.topInset + (HudCompass::shown(f) ? 12 : 46); }   // under the heading, if that is up here

void HudFma::sync(const HudFrame &f)
{
    const VehicleState &s = *f.s;
    m_color = f.color;
    m_target = f.target;
    m_armed = s.armed;
    m_demo = s.isDemo();
    const QString mode = s.flightMode.isEmpty() || s.flightMode == "UNKNOWN"_L1 ? u"---"_s : s.flightMode;
    if (mode != m_mode) {
        // The first mode heard of a vehicle is no change
        m_changedAt = m_sysId == s.systemId && m_mode != "---"_L1 && mode != "---"_L1 ? f.nowMs : 0;
        m_mode = mode;
    }
    m_sysId = s.systemId;
    m_fresh = f.nowMs - m_changedAt < 10000;
    m_wp.clear();
    if (guided(f) && s.wpDist > 0) {
        m_wp = s.flightMode == "AUTO"_L1 ? u"WP %1"_s.arg(s.missionCurrentSeq) : u"DIRECT"_s;
        if (std::abs(s.xtrackError) >= 1) m_wp += u"  XTK %1%2"_s.arg(s.xtrackError > 0 ? u"+"_s : QString()).arg(s.xtrackError, 0, 'f', 0);
    }
    resizeTo(520, 28);
    place(std::round(f.W / 2) - 260, top(f));
    repaintIf(HudKey() << m_mode << m_wp << qint64(m_armed) << qint64(m_demo) << qint64(m_fresh) << qint64(m_color.rgba()));
}

void HudFma::draw(QPainter *p)
{
    const double cx = width() / 2, cy = height() / 2;
    p->setFont(hudFont(14, false));
    const double half = std::max(52.0, QFontMetricsF(p->font()).horizontalAdvance(m_mode) / 2 + 14);
    const QString arm = m_demo ? u"DEMO"_s : m_armed ? u"ARMED"_s : u"DISARMED"_s;
    p->setFont(hudFont(12, false));
    const double side = std::max(QFontMetricsF(p->font()).horizontalAdvance(arm), QFontMetricsF(p->font()).horizontalAdvance(m_wp)) + 24;
    p->setPen(Qt::NoPen);
    p->setBrush(QColor(0, 0, 0, 120));
    p->drawRoundedRect(QRectF(cx - half - side, 2, 2 * half + (m_wp.isEmpty() ? 1 : 2) * side, height() - 4), 3, 3);
    p->setPen(QPen(QColor(255, 255, 255, 90), 1));
    for (double x : {cx - half, cx + half})
        if (x < cx || !m_wp.isEmpty()) p->drawLine(QPointF(x, 6), QPointF(x, height() - 6));
    // On the dark plate the light-scene colours would not read: the engaged state has its own green
    static const QColor engaged(72, 240, 150), idle(206, 213, 220), nav(64, 208, 255);
    p->setPen(m_armed ? engaged : idle);
    textAt(p, cx - half - side / 2, cy, arm, Qt::AlignHCenter, Qt::AlignVCenter);
    p->setPen(nav);
    textAt(p, cx + half + side / 2, cy, m_wp, Qt::AlignHCenter, Qt::AlignVCenter);
    p->setFont(hudFont(14, false));
    p->setPen(engaged);
    textAt(p, cx, cy, m_mode, Qt::AlignHCenter, Qt::AlignVCenter);
    if (m_fresh) {
        p->setBrush(Qt::NoBrush);
        p->setPen(QPen(kInk, 1.5));
        p->drawRect(QRectF(cx - half + 4, 4.5, 2 * half - 8, height() - 9));
    }
}

// ── Message list, bottom-left (drawHudMessages), in its own colours ────────

HudMessages::HudMessages(HudItem *hud, QQuickItem *parent) : HudInstrument(hud, parent) { m_clock.start(); }

void HudMessages::push(const QString &text, const QString &level)
{
    m_msgs.push_back({text, level, m_clock.elapsed()});
    if (m_msgs.size() > kMaxMsgs) m_msgs.pop_front();
}

void HudMessages::sync(const HudFrame &f)
{
    const qint64 now = m_clock.elapsed();
    while (!m_msgs.empty() && now - m_msgs.front().t > kMsgDurationMs) m_msgs.pop_front();
    m_fontPx = std::clamp(f.W * 0.008, 10.5, 12.5);
    HudKey k;
    k << std::llround(m_fontPx * 10);
    for (Msg &m : m_msgs) {
        const qint64 age = now - m.t;
        const double a = age > kMsgDurationMs - 1000 ? std::max(0.0, (kMsgDurationMs - age) / 1000.0) : 1.0;
        m.alpha = std::round(a * 32) / 32;
        k << m.text << m.level << qint64(m.alpha * 32);
    }
    const double h = kMaxMsgs * (m_fontPx + 10) + 12;
    resizeTo(std::max(260.0, f.W * 0.6), h);
    place(m_hud->messagesLeft(), f.H - m_hud->messagesBottom() + 4 - h);
    repaintIf(k);
}

void HudMessages::draw(QPainter *p)
{
    if (m_msgs.empty()) return;
    const double fs = m_fontPx;
    p->setFont(hudFont(fs, true));
    const QFontMetricsF fm(p->font());
    double y = height() - 4;
    for (auto it = m_msgs.rbegin(); it != m_msgs.rend(); ++it) {
        const double a = it->alpha;
        QColor barCol = it->level == "error"_L1 ? QColor(239, 68, 68)
                      : it->level == "warning"_L1 ? QColor(255, 176, 32) : QColor(154, 163, 173);
        QColor txtCol = it->level == "error"_L1 ? QColor(254, 202, 202)
                      : it->level == "warning"_L1 ? QColor(253, 230, 138) : QColor(241, 245, 249);
        barCol.setAlphaF(a);
        txtCol.setAlphaF(a);
        const QRectF pill(12, y - fs - 4, fm.horizontalAdvance(it->text) + 18, fs + 8);
        p->setPen(QPen(QColor(255, 255, 255, int(28 * a)), 1));
        p->setBrush(QColor(18, 20, 23, int(210 * a)));
        p->drawRoundedRect(pill, 4, 4);
        p->fillRect(QRectF(pill.x(), pill.y() + 3, 2.5, pill.height() - 6), barCol);
        p->setPen(txtCol);
        textAt(p, pill.x() + 9, y, it->text, Qt::AlignLeft, Qt::AlignBottom);
        y -= fs + 10;
    }
}

} // namespace corv
