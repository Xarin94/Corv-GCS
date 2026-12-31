#include "ui/HudItem.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Geo.h"
#include "gpu/SceneItem.h"
#include "terrain/Hgt.h"
#include "ui/HudInstruments.h"
#include "vehicle/AltRef.h"
#include "vehicle/VehicleHub.h"

#include <QQuickWindow>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace corv {

VehicleHub *HudItem::s_hub = nullptr;

namespace {
// Over the dark scene (3D, satellite, video) and over the light-theme schematic view
const QColor kArmed(72, 240, 150), kArmedLight(0, 112, 56);
const QColor kDisarmed(206, 213, 220), kDisarmedLight(62, 72, 84);
const QColor kTarget(64, 208, 255), kTargetLight(0, 98, 168);
constexpr int kLogEverySeconds = 30;
} // namespace

HudItem::HudItem(QQuickItem *parent) : QQuickItem(parent)
{
    m_clock.start();
    m_statClock.start();

    // Roll frame first: the ladder is the bottom layer, clipped cleanly below
    // the mode line so pitch lines never bleed into top readouts
    m_ladderClip = new QQuickItem(this);
    m_ladderClip->setClip(true);
    m_rollFrame = new QQuickItem(m_ladderClip);
    m_rollFrame->setTransformOrigin(QQuickItem::TopLeft);
    m_instruments.push_back(new HudLadder(this, m_rollFrame));
    m_instruments.push_back(new HudSkyPointer(this, m_rollFrame));
    m_instruments.push_back(new HudBankScale(this, this));
    m_instruments.push_back(new HudFpm(this, this));
    m_instruments.push_back(new HudTrackMarker(this, this));
    m_instruments.push_back(new HudBoresight(this, this));
    m_instruments.push_back(new HudHeading(this, this));
    // The scales of the tapes slide inside a clip each, under their value windows
    m_speedClip = new QQuickItem(this);
    m_speedClip->setClip(true);
    m_altClip = new QQuickItem(this);
    m_altClip->setClip(true);
    m_instruments.push_back(new HudTapeStrip(this, m_speedClip, HudTape::Speed));
    m_instruments.push_back(new HudTapeStrip(this, m_altClip, HudTape::Altitude));
    m_instruments.push_back(new HudSpeedTape(this, this));
    m_instruments.push_back(new HudAltTape(this, this));
    m_instruments.push_back(new HudFma(this, this));
    m_instruments.push_back(new HudCompassRose(this, this));
    m_instruments.push_back(new HudCompass(this, this));
    m_messages = new HudMessages(this, this);
    m_instruments.push_back(m_messages);

    // RENDER FPS CAP: with the 3D view pacing the frames, move on its ticks
    connect(FrameTicker::instance(), &FrameTicker::tick, this, [this](double frameWallMs) { frame(frameWallMs); });
}

HudItem::~HudItem() = default;

void HudItem::setHub(VehicleHub *hub) { s_hub = hub; }

void HudItem::setFovDeg(double v)
{
    if (v == m_fovDeg) return;
    m_fovDeg = v;
    emit fovDegChanged();
}

void HudItem::setPitchLocked(bool v)
{
    if (v == m_pitchLocked) return;
    m_pitchLocked = v;
    emit pitchLockedChanged();
}

void HudItem::setSmoothing(double v)
{
    if (v == m_tau) return;
    m_tau = v;
    emit smoothingChanged();
}

void HudItem::setLeftInset(double v)
{
    if (v == m_leftInset) return;
    m_leftInset = v;
    emit leftInsetChanged();
}

void HudItem::setRightInset(double v)
{
    if (v == m_rightInset) return;
    m_rightInset = v;
    emit rightInsetChanged();
}

void HudItem::setTopInset(double v)
{
    if (v == m_topInset) return;
    m_topInset = v;
    emit topInsetChanged();
}

void HudItem::setMessagesLeft(double v)
{
    if (v == m_messagesLeft) return;
    m_messagesLeft = v;
    emit messagesLeftChanged();
}

void HudItem::setMessagesBottom(double v)
{
    if (v == m_messagesBottom) return;
    m_messagesBottom = v;
    emit messagesBottomChanged();
}

void HudItem::setBottomLeft(double v)
{
    if (v == m_bottomLeft) return;
    m_bottomLeft = v;
    emit bottomLeftChanged();
}

void HudItem::setBottomInset(double v)
{
    if (v == m_bottomInset) return;
    m_bottomInset = v;
    emit bottomInsetChanged();
}

void HudItem::setTapesEnabled(bool v)
{
    if (v == m_tapesEnabled) return;
    m_tapesEnabled = v;
    emit tapesEnabledChanged();
}

void HudItem::setLightScene(bool v)
{
    if (v == m_lightScene) return;
    m_lightScene = v;
    emit lightSceneChanged();
}

void HudItem::pushMessage(const QString &text, const QString &level)
{
    LOG_I("hud") << level << text;
    m_messages->push(text, level);
}

void HudItem::itemChange(ItemChange change, const ItemChangeData &value)
{
    if (change == ItemSceneChange) {
        disconnect(m_frameConn);
        // One frame computation per frame of the window, before it syncs to the render thread;
        // not while the 3D view paces the frames (RENDER FPS CAP): the ticks move the HUD then
        if (value.window)
            m_frameConn = connect(value.window, &QQuickWindow::afterAnimating, this, [this] {
                if (!SceneItem::pacing()) frame(double(wallMs()));
            });
    }
    QQuickItem::itemChange(change, value);
}

void HudItem::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (window()) window()->update();
}

void HudItem::takeStats()
{
    // Paint time of the frame rendered since the last call
    const qint64 ns = m_paintNs.exchange(0, std::memory_order_relaxed);
    const int paints = m_paints.exchange(0, std::memory_order_relaxed);
    const double ms = ns / 1e6;
    m_frameSumMs += ms;
    m_frameMaxMs = std::max(m_frameMaxMs, ms);
    ++m_frames;
    m_repaints += paints;
    if (m_statClock.elapsed() < 1000) return;
    m_cpuMs = m_frames ? m_frameSumMs / m_frames : 0;
    m_cpuMsMax = m_frameMaxMs;
    m_repaintsPerSecond = int(std::lround(m_repaints * 1000.0 / m_statClock.elapsed()));
    if (--m_logCountdown <= 0) {
        LOG_I("hud") << "paint per frame" << QString::number(m_cpuMs, 'f', 3) << "ms mean," << QString::number(m_cpuMsMax, 'f', 3)
                     << "ms worst," << m_repaintsPerSecond << "instrument repaints/s over" << m_frames << "frames";
        m_logCountdown = kLogEverySeconds;
    }
    m_frameSumMs = m_frameMaxMs = 0;
    m_frames = m_repaints = 0;
    m_statClock.restart();
    emit statsChanged();
}

void HudItem::frame(double nowMs)
{
    if (!s_hub || !isVisible() || width() <= 0 || height() <= 0) return;
    takeStats();

    HudFrame f;
    f.s = s_hub->snapshot();
    const VehicleState &s = *f.s;
    const int curSysId = s.isDemo() ? 0 : s.systemId;
    if (curSysId != m_prevSystemId) {
        m_smoother.reset();
        m_prevArmed = s.armed;
        m_prevSystemId = curSysId;
    }
    f.pose = m_smoother.update(PoseSmoother::fromState(s), nowMs, m_tau);
    f.W = width();
    f.H = height();
    f.leftInset = m_leftInset;
    f.rightInset = m_rightInset;
    f.topInset = m_topInset;
    f.bottomLeft = m_bottomLeft;
    f.bottomInset = m_bottomInset;
    f.tapesOn = m_tapesEnabled;
    f.maxAgl = m_maxAgl;
    f.maxFirm = m_maxFirm;
    f.missionSpeed = m_missionSpeed;
    f.onEllipsoid = m_onEllipsoid;
    if (!s.relativeMode) f.ground = HgtStore::instance().elevation(s.lat, s.lon);
    if (const auto d = altref::shift(s, altref::Mode(m_altReference), m_onEllipsoid, f.ground)) {
        f.altReference = m_altReference;
        f.altShift = *d;
    }
    if (m_targetActive) f.gcsTarget = LatLon{m_targetLat, m_targetLon};
    f.nowMs = nowMs;
    f.pxPerDeg = 12;   // HUDRenderer.js settings.pixelPerDeg, whatever the window size
    f.pxPerRad = f.pxPerDeg * kRad;
    f.pitchLocked = m_pitchLocked;
    // Locked, the camera stays level: the ladder holds still and the boresight moves
    f.pitchShift = m_pitchLocked ? 0 : f.pose.pitch;
    f.cageX = f.W * 0.35;
    f.cageY = std::min(f.H * 0.35, f.H / 2 - 130);   // under the mode line
    f.navFresh = s.navDataTime > 0 && wallMs() - s.navDataTime < 3000;

    if (s.armed != m_prevArmed) {
        if (s.armed) pushMessage(u"ARMED"_s, u"warning"_s);
        m_prevArmed = s.armed;
    }

    // A steady colour for each state: a blinking amber HUD would claim an alert there is not
    f.armed = s.armed || s.isDemo();
    f.color = f.armed ? (m_lightScene ? kArmedLight : kArmed) : (m_lightScene ? kDisarmedLight : kDisarmed);
    f.target = m_lightScene ? kTargetLight : kTarget;

    // Bank right = the horizon turns left; clip the ladder under the FMA
    const double ladderTop = HudFma::top(f) + HudFma::kHeight + 6;
    if (const double b = HudFma::top(f) + HudFma::kHeight; b != m_modeLineBottom) {
        m_modeLineBottom = b;
        emit modeLineBottomChanged();
    }
    m_ladderClip->setPosition(QPointF(0, ladderTop));
    m_ladderClip->setSize(QSizeF(f.W, std::max(1.0, f.H - 4 - ladderTop - 6)));
    m_rollFrame->setPosition(QPointF(std::round(f.W / 2), std::round(f.H / 2 - ladderTop)));
    m_rollFrame->setRotation(-f.pose.roll * kRad);
    for (auto [clip, kind] : {std::pair{m_speedClip, HudTape::Speed}, std::pair{m_altClip, HudTape::Altitude}}) {
        const QRectF r = HudTape::rect(f, kind);
        clip->setVisible(!r.isEmpty());
        clip->setPosition(r.topLeft());
        clip->setSize(r.size());
    }
    const bool tapes = !HudTape::rect(f, HudTape::Speed).isEmpty() && !HudTape::rect(f, HudTape::Altitude).isEmpty();
    if (tapes != m_tapesShown) {
        m_tapesShown = tapes;
        emit tapesShownChanged();
    }
    for (HudInstrument *i : m_instruments) i->sync(f);
}

} // namespace corv
