#include "ui/FramePreviewController.h"

#include "core/Clock.h"
#include "core/Geo.h"
#include "core/Settings.h"
#include "link/LinkManager.h"
#include "scene/CameraFootprint.h"
#include "scene/VideoFrame.h"
#include "terrain/Hgt.h"
#include "ui/CameraGeoController.h"
#include "vehicle/CommandSender.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/VehicleHub.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

FramePreviewController *FramePreviewController::s_instance = nullptr;

namespace {
constexpr int kTickMs = 100;
constexpr std::int64_t kFovStaleMs = 10000;
constexpr std::int64_t kAskEveryMs = 8000;
constexpr int kAskTimes = 4;             // a vehicle without the message answers nothing
constexpr double kMaxRangeM = 3000;      // past this the border is taken as open
constexpr double kMinZoom = 1, kMaxZoom = 200;
} // namespace

FramePreviewController::FramePreviewController(VehicleHub *hub, CommandSender *cmd, QObject *parent)
    : QObject(parent), m_hub(hub), m_cmd(cmd)
{
    s_instance = this;
    m_enabled = Settings::instance().value(u"frame-preview"_s).toString() == "1"_L1;
    const double z = Settings::instance().value(u"frame-preview-zoom"_s, 1).toDouble();
    m_zoom = std::isfinite(z) ? std::clamp(z, kMinZoom, kMaxZoom) : 1;
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &FramePreviewController::tick);
    if (m_enabled) m_tick.start();
    if (hub) {
        connect(hub, &VehicleHub::connectionChanged, this, [this] { m_asked = 0; });
        connect(hub, &VehicleHub::selectedVehicleChanged, this, [this](int) {
            giveBack();
            if (m_enabled) tick();
        }, Qt::QueuedConnection);
    }
}

FramePreviewController::~FramePreviewController()
{
    groundPicture::set(nullptr);
    s_instance = nullptr;
}

void FramePreviewController::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    Settings::instance().setValue(u"frame-preview"_s, on ? u"1"_s : u"0"_s);
    if (on) {
        m_tick.start();
        tick();
    } else {
        m_tick.stop();
        giveBack();
        groundPicture::set(nullptr);
        show({}, {});
    }
    emit changed();
}

void FramePreviewController::setZoom(double zoom)
{
    if (!std::isfinite(zoom)) return;
    zoom = std::clamp(zoom, kMinZoom, kMaxZoom);
    if (zoom == m_zoom) return;
    m_zoom = zoom;
    Settings::instance().setValue(u"frame-preview-zoom"_s, QString::number(zoom));
    emit changed();
    if (m_enabled) tick();
}

FramePreviewController::View FramePreviewController::viewOf(const VehicleState &s) const
{
    // The shape of the picture: the video's when there is one
    double aspect = 16.0 / 9.0;
    quint64 serial = 0;
    if (const VideoFramePtr f = VideoMailbox::instance().latest(&serial); f && f->width > 0 && f->height > 0) aspect = double(f->width) / f->height;
    const auto other = [](double deg, double ratio) { return 2 * std::atan(std::tan(deg / 2 * kDeg) * ratio) * kRad; };

    View v;
    if (s.cameraFovTime && wallMs() - s.cameraFovTime < kFovStaleMs) {
        v.reported = true;
        v.hfov = s.cameraHfov;
        v.vfov = s.cameraVfov > 0 ? s.cameraVfov : other(v.hfov, 1 / aspect);
        if (s.cameraZoom > 0) v.camera = u"%1 · %2×"_s.arg(s.cameraId == 2 ? u"TELE"_s : u"WIDE"_s).arg(s.cameraZoom, 0, 'f', 1);
        return v;
    }
    const double known = ecosystemOf(s).cameraHfovDeg, wide = known > 0 ? known : CameraGeoController::config().camera.hfovDeg;
    v.hfov = other(wide, 1 / m_zoom);
    v.vfov = other(v.hfov, 1 / aspect);
    return v;
}

void FramePreviewController::askForFov(const VehicleState &s)
{
    const std::int64_t now = wallMs();
    if (!m_cmd || m_asked >= kAskTimes || now - m_askedAt < kAskEveryMs) return;
    if (!s.connected || s.mode != "LIVE"_L1 || !LinkManager::speaksMavlink(s.connectionType) || now - s.lastHeartbeatTime > 3000) return;
    ++m_asked;
    m_askedAt = now;
    m_askedSys = s.systemId;
    m_askedComp = s.componentId;
    m_cmd->setMessageIntervalFor(m_askedSys, m_askedComp, MAVLINK_MSG_ID_CAMERA_FOV_STATUS, 2);
}

void FramePreviewController::giveBack()
{
    if (m_asked && m_cmd) m_cmd->resetMessageIntervalFor(m_askedSys, m_askedComp, MAVLINK_MSG_ID_CAMERA_FOV_STATUS);
    m_asked = 0;
    m_askedAt = 0;
}

void FramePreviewController::show(const View &view, const QString &status)
{
    if (view.reported == m_view.reported && std::abs(view.hfov - m_view.hfov) < 0.05 && std::abs(view.vfov - m_view.vfov) < 0.05
        && view.camera == m_view.camera && status == m_status)
        return;
    m_view = view;
    m_status = status;
    emit viewChanged();
}

std::optional<FramePreviewController::Shot> FramePreviewController::shotOf(const VehicleState &s, std::int64_t now, QString *why) const
{
    const auto none = [why](const QString &text) {
        *why = text;
        return std::nullopt;
    };
    if (s.relativeMode) return none(u"Needs a GPS position"_s);
    if (s.lat == 0 && s.lon == 0) return none(u"No position yet"_s);
    Shot shot;
    // Between two positions the vehicle goes on at its own speed, as the 3D view has it
    const double dt = s.mode == "LIVE"_L1 && s.posTime ? std::clamp((now - s.posTime) / 1000.0, 0.0, 0.5) : 0;
    shot.pose.lat = s.lat + s.vn * dt / kMetersPerDegLat;
    shot.pose.lon = s.lon + s.ve * dt / (kMetersPerDegLat * std::cos(s.lat * kDeg));
    shot.pose.alt = s.rawAlt + s.offsetAlt - s.vd * dt;
    // In a replay the last attitude stays good while it is paused
    shot.gimbal = s.hasGimbal(s.mode == "REPLAY"_L1 ? s.gimbal.time : now);
    // One that has a gimbal is never taken for a fixed camera, however long the gimbal is silent
    if (!shot.gimbal && s.gimbal.time) return none(u"The gimbal's attitude is not arriving"_s);
    if (shot.gimbal) {
        shot.pose.roll = s.gimbal.roll;
        shot.pose.pitch = s.gimbal.pitch;
        shot.pose.yaw = s.gimbal.yaw;
    } else {
        shot.camera = CameraGeoController::config().camera;
        shot.pose.roll = s.roll;
        shot.pose.pitch = s.pitch;
        shot.pose.yaw = s.yaw;
    }
    const View view = viewOf(s);
    shot.camera.hfovDeg = view.hfov;
    shot.aspect = std::tan(view.hfov / 2 * kDeg) / std::tan(view.vfov / 2 * kDeg);
    return shot;
}

void FramePreviewController::tick()
{
    const auto s = m_hub ? m_hub->snapshot() : nullptr;
    const auto none = [&](const View &view, const QString &why) {
        groundPicture::set(nullptr);
        show(view, why);
    };
    if (!s) return none({}, {});
    const View view = viewOf(*s);
    if (!view.reported) askForFov(*s);
    QString why;
    const auto shot = shotOf(*s, wallMs(), &why);
    if (!shot) return none(view, why);
    const camgeo::FrameOutline o = camgeo::frameOutline(
        shot->camera, shot->pose, shot->aspect, [](double lat, double lon) { return HgtStore::instance().elevation(lat, lon); }, kMaxRangeM);
    if (o.points.empty()) return none(view, o.miss == camgeo::Miss::NoData ? u"No elevation data here"_s : u"The camera looks over the horizon"_s);

    auto f = std::make_shared<CameraFootprint>();
    f->border.reserve(o.points.size());
    for (const auto &p : o.points) f->border.push_back({p.lat, p.lon, p.alt, p.joined});
    f->closed = o.closed;
    if (o.centre) {
        f->hasCentre = true;
        f->centre = {o.centre->lat, o.centre->lon, o.centre->alt, false};
    }
    groundPicture::set(std::move(f));
    show(view, shot->gimbal ? u"Gimbal"_s : u"Fixed camera (SYS CONFIG → CAMERA GEOLOCATION)"_s);
}

} // namespace corv
