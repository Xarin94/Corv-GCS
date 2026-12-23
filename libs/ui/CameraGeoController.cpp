#include "ui/CameraGeoController.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Geo.h"
#include "core/Settings.h"
#include "scene/CameraMarks.h"
#include "scene/VideoFrame.h"
#include "terrain/Hgt.h"
#include "terrain/HgtDownloader.h"
#include "ui/DialogHub.h"
#include "ui/FramePreviewController.h"
#include "ui/TargetController.h"
#include "vehicle/VehicleHub.h"

#include <QClipboard>
#include <QDateTime>
#include <QElapsedTimer>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <limits>

using namespace Qt::StringLiterals;

namespace corv {

CameraGeoController *CameraGeoController::s_instance = nullptr;

namespace {

constexpr int kOverlayMs = 33;         // the marks follow the picture at 30 Hz
constexpr int kRetryMs = 300;          // a click waits this often for elevation tiles...
constexpr qint64 kRetryForMs = 3000;   // ...this long, then takes the flat ground at home
constexpr int kMaxMarks = 500;

QJsonObject settingsObject(const QString &key)
{
    return Settings::instance().jsonObject(key);
}

double num(const QJsonObject &o, const char *key, double def, double lo, double hi)
{
    const QJsonValue v = o.value(QLatin1String(key));
    const double d = v.isString() ? v.toString().toDouble() : v.toDouble(def);
    return std::isfinite(d) ? std::clamp(d, lo, hi) : def;
}

QString metres(double m)
{
    if (!std::isfinite(m)) return u"∞"_s;
    if (m < 1000) return QString::number(std::lround(m)) + u" m"_s;
    return QString::number(m / 1000, 'f', 1) + u" km"_s;
}

QString missText(camgeo::Miss miss)
{
    switch (miss) {
    case camgeo::Miss::NoGround: return u"No ground there within the range (sky or horizon)"_s;
    case camgeo::Miss::NoData: return u"No elevation data under the camera's view"_s;
    case camgeo::Miss::BadInput: return u"Outside the picture"_s;
    case camgeo::Miss::None: break;
    }
    return {};
}

} // namespace

CameraGeoController::CameraGeoController(VehicleHub *hub, QObject *parent)
    : QObject(parent), m_hub(hub), m_history(std::make_shared<PoseHistory>())
{
    s_instance = this;
    m_cfg = config();
    load();
    publish();
    connect(&Settings::instance(), &Settings::changed, this, [this](const QString &key) {
        if (key == "camera-geo"_L1) reload();
    });
    if (hub) {
        // Every telemetry update, on the link thread: the history outlives this object through the lambda
        connect(hub, &VehicleHub::published, hub, [history = m_history, hub] { history->add(*hub->snapshot(), wallMs()); },
                Qt::DirectConnection);
        // Another vehicle on screen: what is kept is of the one before
        connect(hub, &VehicleHub::selectedVehicleChanged, hub, [history = m_history](int) { history->clear(); }, Qt::DirectConnection);
    }
    m_tick.setInterval(kOverlayMs);
    connect(&m_tick, &QTimer::timeout, this, &CameraGeoController::tick);
    m_retry.setInterval(kRetryMs);
    connect(&m_retry, &QTimer::timeout, this, &CameraGeoController::retryPending);
    m_status.setInterval(1000);
    connect(&m_status, &QTimer::timeout, this, [this] {
        double att = 0, pos = 0;
        m_history->rates(wallMs(), att, pos);
        if (att == m_attHz && pos == m_posHz) return;
        m_attHz = att;
        m_posHz = pos;
        emit lastChanged();
    });
    m_status.start();
    cameraLook::setProvider([this](const VideoFrame &f) { return lookOf(f); });
    if (!m_marks.empty()) m_tick.start();
}

CameraGeoController::~CameraGeoController()
{
    cameraLook::setProvider({});
    cameraMarks::set(nullptr);
    s_instance = nullptr;
}

CameraGeoController::Config CameraGeoController::config()
{
    const QJsonObject o = settingsObject(u"camera-geo"_s);
    Config c;
    c.enabled = o.value(u"enabled"_s).toBool(true);
    c.camera.mountPitchDeg = num(o, "pitch", 0, -90, 90);
    c.camera.mountYawDeg = num(o, "yaw", 0, -180, 180);
    c.camera.mountRollDeg = num(o, "roll", 0, -180, 180);
    c.camera.hfovDeg = num(o, "hfov", 81, 1, 170);
    c.camera.k1 = num(o, "k1", 0, -1, 1);
    c.latencyMs = num(o, "latency", 150, 0, 3000);
    c.attitudeSigmaDeg = num(o, "attSigma", 1, 0, 20);
    c.terrainSigmaM = num(o, "terrainSigma", 10, 0, 200);
    c.maxRangeM = num(o, "maxRange", 5000, 100, 30000);
    c.flatGround = o.value(u"ground"_s).toString() == "home"_L1;
    return c;
}

void CameraGeoController::reload()
{
    m_cfg = config();
    m_frameSerial = 0;   // the overlay again with the new settings
    emit settingsChanged();
    tick();
}

std::optional<CameraGeoController::View> CameraGeoController::viewOf(const PoseHistory::Pose &p) const
{
    View v{{p.lat, p.lon, p.alt, p.roll, p.pitch, p.yaw}, m_cfg.camera};
    const auto s = m_hub ? m_hub->snapshot() : nullptr;
    if (!p.hasGimbal) return s && s->gimbal.time ? std::nullopt : std::optional<View>(v);
    v.pose.roll = p.gimbalRoll;
    v.pose.pitch = p.gimbalPitch;
    v.pose.yaw = p.gimbalYaw;
    v.camera = {};
    v.camera.hfovDeg = m_cfg.camera.hfovDeg;
    if (s && FramePreviewController::s_instance) v.camera.hfovDeg = FramePreviewController::s_instance->viewOf(*s).hfov;
    return v;
}

qint64 CameraGeoController::takenMs(const VideoFrame &f) const
{
    return (f.arrivalMs > 0 ? f.arrivalMs : wallMs()) - qint64(std::lround(m_cfg.latencyMs));
}

std::optional<CameraLook> CameraGeoController::lookOf(const VideoFrame &f, QString *why) const
{
    const auto none = [why](const QString &text) {
        if (why) *why = text;
        return std::nullopt;
    };
    if (f.width <= 0 || f.height <= 0) return none(u"No video: start the FPV stream"_s);
    const auto p = m_history->at(takenMs(f));
    if (!p) return none(u"No telemetry for the time of the frame"_s);
    if (p->lat == 0 && p->lon == 0) return none(u"No position yet"_s);
    const auto v = viewOf(*p);
    if (!v) return none(u"The gimbal's attitude is not arriving"_s);
    CameraLook l;
    l.lat = v->pose.lat;
    l.lon = v->pose.lon;
    l.alt = v->pose.alt;
    l.roll = v->pose.roll;
    l.pitch = v->pose.pitch;
    l.yaw = v->pose.yaw;
    l.mountRoll = v->camera.mountRollDeg * kDeg;
    l.mountPitch = v->camera.mountPitchDeg * kDeg;
    l.mountYaw = v->camera.mountYawDeg * kDeg;
    l.hfovDeg = v->camera.hfovDeg;
    l.aspect = double(f.width) / f.height;
    l.gimbal = p->hasGimbal;
    l.takenMs = takenMs(f);
    return l;
}

std::optional<QPointF> CameraGeoController::project(const VideoFrame &f, double lat, double lon, double alt) const
{
    const auto p = m_history->at(takenMs(f));
    const auto view = p ? viewOf(*p) : std::nullopt;
    if (!view || f.height <= 0) return std::nullopt;
    return camgeo::project(view->camera, view->pose, double(f.width) / f.height, lat, lon, alt);
}

std::optional<camgeo::Fix> CameraGeoController::groundAt(const VideoFrame &f, double u, double v, QString *why) const
{
    const auto s = m_hub ? m_hub->snapshot() : nullptr;
    if (s && s->relativeMode) {
        *why = u"Needs a GPS position"_s;
        return std::nullopt;
    }
    if (!lookOf(f, why)) return std::nullopt;   // says what is missing
    const auto p = m_history->at(takenMs(f));
    const auto view = p ? viewOf(*p) : std::nullopt;
    if (!view) return std::nullopt;
    const double aspect = double(f.width) / f.height;
    camgeo::Miss miss = camgeo::Miss::None;
    if (auto fix = solve(*view, u, v, aspect, &miss, m_cfg.flatGround)) return fix;
    if (miss == camgeo::Miss::NoData && !m_cfg.flatGround) {
        const int la = int(std::floor(p->lat)), lo = int(std::floor(p->lon));
        if (HgtStore::instance().missing(la, lo)) HgtDownloader::instance().ensure(la, lo);
        if (auto fix = solve(*view, u, v, aspect, &miss, true)) return fix;
        *why = missText(camgeo::Miss::NoData);
    }
    return std::nullopt;
}

std::optional<camgeo::Fix> CameraGeoController::solve(const View &view, double u, double v, double aspect, camgeo::Miss *miss, bool flat) const
{
    camgeo::ElevationFn ground;
    if (flat) {
        const auto s = m_hub ? m_hub->snapshot() : nullptr;
        if (!s || !s->homeAlt) {
            if (miss) *miss = camgeo::Miss::NoData;
            return std::nullopt;
        }
        const double h = *s->homeAlt + s->offsetAlt;
        ground = [h](double, double) { return std::optional<double>(h); };
    } else {
        ground = [](double lat, double lon) { return HgtStore::instance().elevation(lat, lon); };
    }
    return camgeo::locate(view.camera, view.pose, u, v, aspect, ground, m_cfg.maxRangeM, m_cfg.attitudeSigmaDeg,
                          flat ? 0.0 : m_cfg.terrainSigmaM, miss);
}

bool CameraGeoController::locateView(double x, double y, double w, double h)
{
    quint64 serial = 0;
    const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
    if (!f || f->width <= 0 || f->height <= 0) {
        setLast(u"No video: start the FPV stream"_s);
        DialogHub::toast(m_lastText);
        return false;
    }
    const QPointF p = camgeo::viewToFrame(x, y, w, h, double(f->width) / f->height);
    return locateFrame(p.x(), p.y());
}

bool CameraGeoController::locateFrame(double u, double v)
{
    auto fail = [this](const QString &why) {
        setLast(why);
        DialogHub::toast(why);
        return false;
    };
    if (!m_cfg.enabled) return false;
    quint64 serial = 0;
    const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
    if (!f || f->width <= 0 || f->height <= 0) return fail(u"No video: start the FPV stream"_s);
    const auto s = m_hub ? m_hub->snapshot() : nullptr;
    if (s && s->relativeMode) return fail(u"Camera geolocation needs a GPS position (not in relative navigation)"_s);

    // The pose when the frame on screen was taken
    const qint64 frameMs = takenMs(*f);
    const auto p = m_history->at(frameMs);
    if (!p) return fail(u"No telemetry for the time of the frame"_s);
    if (p->lat == 0 && p->lon == 0) return fail(u"No position yet"_s);
    const auto looking = viewOf(*p);
    if (!looking) return fail(u"The gimbal's attitude is not arriving"_s);
    const View &view = *looking;
    const double aspect = double(f->width) / f->height;

    camgeo::Miss miss = camgeo::Miss::None;
    const bool flat = m_cfg.flatGround;
    QElapsedTimer clock;
    clock.start();
    if (const auto fix = solve(view, u, v, aspect, &miss, flat)) {
        LOG_I("camgeo") << "frame" << u << v << "pose at -" << (wallMs() - frameMs) << "ms, solved in"
                        << double(clock.nsecsElapsed()) / 1e6 << "ms";
        place(*fix, frameMs, flat);
        return true;
    }
    if (miss == camgeo::Miss::NoData && !flat) {
        // The tiles along the ray are being read or downloaded: again in a moment
        const int la = int(std::floor(p->lat)), lo = int(std::floor(p->lon));
        if (HgtStore::instance().missing(la, lo)) HgtDownloader::instance().ensure(la, lo);
        m_pending.push_back({view, u, v, aspect, frameMs, wallMs()});
        if (!m_retry.isActive()) m_retry.start();
        setLast(u"Waiting for elevation data…"_s);
        return false;
    }
    if (miss == camgeo::Miss::NoData && flat) return fail(u"No home position for the flat ground"_s);
    return fail(missText(miss));
}

void CameraGeoController::retryPending()
{
    std::vector<Pending> keep;
    for (const Pending &p : m_pending) {
        camgeo::Miss miss = camgeo::Miss::None;
        if (const auto fix = solve(p.view, p.u, p.v, p.aspect, &miss, false)) {
            place(*fix, p.frameMs, false);
            continue;
        }
        if (miss == camgeo::Miss::NoData && wallMs() - p.since < kRetryForMs) {
            keep.push_back(p);
            continue;
        }
        if (miss == camgeo::Miss::NoData) {
            // No elevation data here: the ground taken as flat at the home altitude
            if (const auto fix = solve(p.view, p.u, p.v, p.aspect, &miss, true)) {
                place(*fix, p.frameMs, true);
                continue;
            }
            setLast(u"No elevation data and no home position: no point"_s);
            DialogHub::toast(m_lastText);
            continue;
        }
        setLast(missText(miss));
        DialogHub::toast(m_lastText);
    }
    m_pending = std::move(keep);
    if (m_pending.empty()) m_retry.stop();
}

void CameraGeoController::place(const camgeo::Fix &fix, qint64 frameMs, bool flat)
{
    Mark m;
    m.id = m_nextId++;
    m.lat = fix.hit.lat;
    m.lon = fix.hit.lon;
    m.alt = fix.hit.alt;
    m.errorM = fix.errorM;
    m.range = fix.hit.range;
    m.time = frameMs;
    m.flat = flat;
    m_marks.push_back(m);
    while (int(m_marks.size()) > kMaxMarks) m_marks.erase(m_marks.begin());
    m_selected = m.id;
    save();
    publish();
    emit marksChanged();
    const QString text = u"P%1 · %2, %3 · ±%4 · %5 away%6"_s.arg(m.id).arg(m.lat, 0, 'f', 6).arg(m.lon, 0, 'f', 6)
                             .arg(metres(m.errorM), metres(fix.hit.groundDistance), flat ? u" · flat ground"_s : QString());
    LOG_I("camgeo") << text << "range" << fix.hit.range << "depression" << fix.hit.depressionDeg;
    setLast(text);
    DialogHub::toast(text);
    m_frameSerial = 0;
    if (!m_tick.isActive()) m_tick.start();
    tick();
}

void CameraGeoController::tick()
{
    if (m_marks.empty()) {
        m_tick.stop();
        if (!m_overlay.isEmpty()) {
            m_overlay.clear();
            emit overlayChanged();
        }
        return;
    }
    quint64 serial = 0;
    const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
    if (!f || f->width <= 0 || f->height <= 0) {
        if (!m_overlay.isEmpty() || m_frameAspect != 0) {
            m_overlay.clear();
            m_frameAspect = 0;
            emit overlayChanged();
        }
        m_frameSerial = 0;
        return;
    }
    if (serial == m_frameSerial) return;   // the same picture: the marks have not moved on it
    m_frameSerial = serial;
    m_frameAspect = double(f->width) / f->height;
    QVariantList out;
    const qint64 frameMs = takenMs(*f);
    const auto p = m_history->at(frameMs);
    if (const auto view = p ? viewOf(*p) : std::nullopt) {
        for (const Mark &m : m_marks) {
            const auto uv = camgeo::project(view->camera, view->pose, m_frameAspect, m.lat, m.lon, m.alt);
            if (!uv || uv->x() < -0.02 || uv->x() > 1.02 || uv->y() < -0.02 || uv->y() > 1.02) continue;
            out.append(QVariantMap{{u"id"_s, m.id}, {u"label"_s, u"P%1"_s.arg(m.id)}, {u"u"_s, uv->x()}, {u"v"_s, uv->y()},
                                   {u"selected"_s, m.id == m_selected}});
        }
    }
    m_overlay = out;
    emit overlayChanged();
}

QPointF CameraGeoController::frameToView(double u, double v, double w, double h) const
{
    return camgeo::frameToView(u, v, w, h, m_frameAspect);
}

QVariantList CameraGeoController::marks() const
{
    QVariantList out;
    for (auto it = m_marks.rbegin(); it != m_marks.rend(); ++it) {
        const Mark &m = *it;
        out.append(QVariantMap{
            {u"id"_s, m.id}, {u"label"_s, u"P%1"_s.arg(m.id)},
            {u"lat"_s, m.lat}, {u"lon"_s, m.lon}, {u"alt"_s, m.alt},
            {u"error"_s, std::isfinite(m.errorM) ? m.errorM : -1.0}, {u"range"_s, m.range}, {u"time"_s, double(m.time)},
            {u"ground"_s, m.flat ? u"flat"_s : u"terrain"_s},
            {u"latText"_s, QString::number(m.lat, 'f', 6)}, {u"lonText"_s, QString::number(m.lon, 'f', 6)},
            {u"errorText"_s, u"±"_s + metres(m.errorM)}, {u"rangeText"_s, metres(m.range)},
            {u"timeText"_s, QDateTime::fromMSecsSinceEpoch(m.time).toString(u"HH:mm:ss"_s)},
        });
    }
    return out;
}

const CameraGeoController::Mark *CameraGeoController::find(int id) const
{
    for (const Mark &m : m_marks)
        if (m.id == id) return &m;
    return nullptr;
}

void CameraGeoController::select(int id)
{
    if (id == m_selected) return;
    m_selected = find(id) ? id : 0;
    publish();
    emit marksChanged();
    m_frameSerial = 0;
    tick();
}

void CameraGeoController::remove(int id)
{
    const auto it = std::find_if(m_marks.begin(), m_marks.end(), [id](const Mark &m) { return m.id == id; });
    if (it == m_marks.end()) return;
    m_marks.erase(it);
    if (m_selected == id) m_selected = 0;
    save();
    publish();
    emit marksChanged();
    m_frameSerial = 0;
    tick();
}

void CameraGeoController::clear()
{
    if (m_marks.empty()) return;
    DialogHub::confirm(u"Delete all camera marks?"_s, [this](bool ok) {
        if (!ok) return;
        m_marks.clear();
        m_nextId = 1;
        m_selected = 0;
        save();
        publish();
        emit marksChanged();
        tick();
    });
}

void CameraGeoController::copy(int id)
{
    const Mark *m = find(id);
    if (!m) return;
    if (QClipboard *cb = QGuiApplication::clipboard())
        cb->setText(u"%1, %2"_s.arg(m->lat, 0, 'f', 7).arg(m->lon, 0, 'f', 7));
    DialogHub::toast(u"P%1 copied: %2, %3"_s.arg(id).arg(m->lat, 0, 'f', 7).arg(m->lon, 0, 'f', 7));
}

void CameraGeoController::setAsTarget(int id)
{
    const Mark *m = find(id);
    if (!m || !TargetController::s_instance) return;
    TargetController::s_instance->set(QString::number(m->lat, 'f', 7), QString::number(m->lon, 'f', 7));
}

void CameraGeoController::publish()
{
    auto v = std::make_shared<std::vector<CameraMark>>();
    v->reserve(m_marks.size());
    for (const Mark &m : m_marks)
        v->push_back({m.id, u"P%1"_s.arg(m.id), m.lat, m.lon, m.alt, m.errorM, m.id == m_selected});
    cameraMarks::set(std::move(v));
}

void CameraGeoController::save() const
{
    QJsonArray a;
    for (const Mark &m : m_marks)
        a.append(QJsonObject{{u"id"_s, m.id}, {u"lat"_s, m.lat}, {u"lon"_s, m.lon}, {u"alt"_s, m.alt},
                             {u"error"_s, std::isfinite(m.errorM) ? m.errorM : -1.0}, {u"range"_s, m.range},
                             {u"time"_s, double(m.time)}, {u"flat"_s, m.flat}});
    Settings::instance().setJson(u"camera-marks"_s, QJsonObject{{u"next"_s, m_nextId}, {u"marks"_s, a}});
}

void CameraGeoController::load()
{
    const QJsonObject o = settingsObject(u"camera-marks"_s);
    m_marks.clear();
    for (const QJsonValue &v : o.value(u"marks"_s).toArray()) {
        const QJsonObject j = v.toObject();
        Mark m;
        m.id = j.value(u"id"_s).toInt();
        m.lat = j.value(u"lat"_s).toDouble();
        m.lon = j.value(u"lon"_s).toDouble();
        m.alt = j.value(u"alt"_s).toDouble();
        const double e = j.value(u"error"_s).toDouble(-1);
        m.errorM = e >= 0 ? e : std::numeric_limits<double>::infinity();
        m.range = j.value(u"range"_s).toDouble();
        m.time = qint64(j.value(u"time"_s).toDouble());
        m.flat = j.value(u"flat"_s).toBool();
        if (m.id > 0 && std::abs(m.lat) <= 90 && std::abs(m.lon) <= 180) m_marks.push_back(m);
    }
    int next = o.value(u"next"_s).toInt(1);
    for (const Mark &m : m_marks) next = std::max(next, m.id + 1);
    m_nextId = next;
}

void CameraGeoController::setLast(const QString &text)
{
    if (text == m_lastText) return;
    m_lastText = text;
    emit lastChanged();
}

} // namespace corv
