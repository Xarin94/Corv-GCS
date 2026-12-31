// HudInstruments.h - the HUD split into instruments (the drawing functions of
// js/hud/HUDRenderer.js, one item each).
//
// Every instrument is an item of its own size whose drawing is a texture.
// sync() runs on the GUI thread once per frame with the frame HudItem
// computed: it moves the item and builds a key of what the drawing depends
// on, rounded to the pixel; only a changed key repaints. The repaint happens
// in updatePaintNode() on the render thread (GUI blocked) with QPainter, into
// an image of the item's size in device pixels, and reads only what sync()
// stored.
//
// The symbols are white over a black shadow and the HUD colour is applied by
// the material (shaders/hudtint.*): arming costs a uniform, not a repaint.
// What has more than one colour (value windows, FMA, compass) is drawn in its
// own colours with a white tint, and the colours are part of its key.
//
//   instrument      moves with                    repaints on
//   HudLadder       roll (rotation), pitch (y)    nothing after the first paint
//   HudSkyPointer   roll (rotation)               slip/skid pixel
//   HudBankScale    -                             size
//   HudFpm          AoA / SSA (x, y)              caged, speed-error pixel
//   HudTrackMarker  track / flight-path angle     caged
//   HudBoresight    pitch in horizon lock         caged
//   HudHeading      -                             heading degree
//   HudTapeStrip    speed / altitude (y, clipped) the span painted left behind
//   HudSpeedTape    -                             value, trend or target pixel
//   HudAltTape      -                             value, trend, target or ground pixel
//   HudCompassRose  heading (rotation)            nothing after the first paint
//   HudCompass      -                             a degree or a figure
//   HudFma          -                             mode, arming, waypoint line, ten seconds after a mode change
//   HudMessages     -                             a message added, expired or fading (own colours)
#pragma once

#include "ui/HudItem.h"

#include <QElapsedTimer>
#include <QQuickItem>
#include <deque>

class QPainter;

namespace corv {

/// FNV-1a over the values a drawing depends on.
struct HudKey {
    quint64 h = 1469598103934665603ull;
    HudKey &operator<<(qint64 v)
    {
        h ^= quint64(v);
        h *= 1099511628211ull;
        return *this;
    }
    HudKey &operator<<(const QString &s) { return *this << qint64(qHash(s)); }
};

class HudInstrument : public QQuickItem
{
    Q_OBJECT
public:
    HudInstrument(HudItem *hud, QQuickItem *parent);
    /// GUI thread, once per frame: place the item, set the tint, repaint if the key changed.
    virtual void sync(const HudFrame &f) = 0;

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;
    /// Render thread, GUI blocked: draw in item coordinates (white symbols, black shadow).
    virtual void draw(QPainter *p) = 0;

    void repaintIf(const HudKey &k);
    void setTint(const QColor &c);
    /// Position rounded to the device pixel: a texture drawn between pixels blurs its lines.
    void place(double x, double y);
    void resizeTo(double w, double h);

    HudItem *m_hud;

private:
    QColor m_tint = Qt::white;
    quint64 m_key = 0;
    bool m_keyed = false;
    bool m_dirty = true;
};

class HudLadder : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    double m_pxPerDeg = 12;
    double m_horizonHalf = 200;
};

class HudSkyPointer : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    double m_skid = 0;
};

class HudBankScale : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    double m_radius = 180;
};

class HudFpm : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    bool m_caged = false;
    double m_worm = 0;   // speed error bar, px (0: hidden)
};

class HudTrackMarker : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    bool m_caged = false;
};

class HudBoresight : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    bool m_caged = false;
};

/// The heading as a figure: over the compass, top centre where that has no room.
class HudHeading : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    int m_heading = 0;
    QColor m_color;
};

/// Geometry of the speed (left) and altitude (right) tapes, beside the attitude as in the basic T.
struct HudTape {
    enum Kind { Speed, Altitude };
    static constexpr double kWidth = 58;       // the scale
    static constexpr double kWindowW = 86;     // the value window, wider than the scale outwards
    static constexpr double kWindowH = 34;
    double pxPer = 8, minor = 1, major = 5;    // px per unit, tick and label steps
    double span = 40;                          // units the strip slides before it is painted again

    static HudTape spec(const HudFrame &f, Kind k);
    /// The scale's rectangle on the HUD; empty where there is no room for the tape.
    static QRectF rect(const HudFrame &f, Kind k);
    static double value(const HudFrame &f, Kind k);
    /// Speed tape: airspeed on planes, ground speed on everything else.
    static bool airspeed(const HudFrame &f);
};

/// The figures and ticks of a tape, painted for a span around the value and slid by the scene graph.
class HudTapeStrip : public HudInstrument
{
    Q_OBJECT
public:
    HudTapeStrip(HudItem *hud, QQuickItem *parent, HudTape::Kind kind) : HudInstrument(hud, parent), m_kind(kind) {}
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    HudTape::Kind m_kind;
    HudTape m_tape;
    double m_top = 0, m_bottom = 0;   // values at the ends of the strip
};

/// Value window of the speed tape, 6 s trend, target speed, ground speed under it.
class HudSpeedTape : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    QString m_tag, m_main, m_sub, m_vs, m_sel;
    QColor m_color, m_target;
    double m_half = 0, m_trend = 0, m_bug = 0;
    bool m_hasBug = false;
    double m_filtered = 0, m_filteredAt = 0;   // the trend is the slope of the filtered speed
    int m_sysId = -1;
};

/// Value window of the altitude tape, 6 s trend, target altitude, ground under the vehicle, AGL, and
/// what lies over the height limit hatched as the ground is.
class HudAltTape : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
    QString m_tag, m_main, m_sub, m_sel, m_max;
    QColor m_color, m_target, m_limitColor;
    double m_half = 0, m_trend = 0, m_bug = 0, m_ground = 0, m_limit = 0;
    bool m_hasBug = false, m_hasGround = false, m_hasLimit = false;
};

/// The rose of the navigation compass, painted once and turned with the heading.
class HudCompassRose : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;

protected:
    void draw(QPainter *p) override;
};

/// Over the rose: the aircraft, its track, home, waypoint, target and wind, with their figures.
class HudCompass : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;
    static constexpr double kRadius = 60;
    static constexpr double kHead = 34;   // over the ring, for the heading
    static bool shown(const HudFrame &f);
    /// Horizontal centre of the rose on the HUD
    static double centreX(const HudFrame &f);
    /// Top edge on the HUD, or the HUD's bottom margin while the compass is not shown.
    static double top(const HudFrame &f);

protected:
    void draw(QPainter *p) override;
    QColor m_color, m_target;
    double m_track = 0, m_home = 0, m_wp = 0, m_wind = 0, m_aim = 0, m_collisionBearing = 0;   // degrees from the nose
    bool m_hasTrack = false, m_hasHome = false, m_hasWp = false, m_hasWind = false, m_hasAim = false;
    bool m_hasCollision = false, m_collisionBlink = false;
    QString m_homeText, m_wpText, m_eteText, m_windText;
};

class HudFma : public HudInstrument
{
    Q_OBJECT
public:
    using HudInstrument::HudInstrument;
    void sync(const HudFrame &f) override;
    static constexpr double kHeight = 28;
    /// Its top edge on the HUD.
    static double top(const HudFrame &f);

protected:
    void draw(QPainter *p) override;
    QString m_mode, m_wp;
    QColor m_color, m_target;
    bool m_armed = false, m_demo = false, m_fresh = false;   // m_fresh: the mode changed less than 10 s ago
    double m_changedAt = 0;
    int m_sysId = -1;
};

class HudMessages : public HudInstrument
{
    Q_OBJECT
public:
    HudMessages(HudItem *hud, QQuickItem *parent);
    void sync(const HudFrame &f) override;
    void push(const QString &text, const QString &level);

protected:
    void draw(QPainter *p) override;

private:
    struct Msg {
        QString text, level;
        qint64 t;
        double alpha = 1;
    };
    std::deque<Msg> m_msgs;
    QElapsedTimer m_clock;
    double m_fontPx = 13;
};

} // namespace corv
