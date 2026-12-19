#include "ui/ContactsController.h"

#include "core/Clock.h"
#include "core/DataRoot.h"
#include "core/DebugLog.h"
#include "core/Geo.h"
#include "core/Settings.h"
#include "scene/GroundContacts.h"
#include "ui/CameraGeoController.h"
#include "ui/FpvController.h"

#include <QElapsedTimer>
#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

ContactsController *ContactsController::s_instance = nullptr;

namespace {
constexpr int kIdleMs = 40;              // to look for a new picture
constexpr int kMinPauseMs = 40;          // between two analyses: the GPU draws the interface too
constexpr int kTickMs = 2000;
constexpr double kMaxErrorM = 150;       // near the horizon: anywhere
constexpr double kMinRangeM = 2;
constexpr double kJitterDeg = 0.1;       // of the attitude from a picture to the next
constexpr double kJitterPx = 1.0;        // of the foot of a box
constexpr double kEdge = 0.004;          // of the picture: the foot of the box is cut off below
} // namespace

// ── Detection thread ─────────────────────────────────────────────────────────

DetectWorker::DetectWorker(QObject *parent) : QObject(parent), m_timer(new QTimer(this))
{
    m_timer->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &DetectWorker::next);
    m_detector.setConfidence(ContactTracker::kFaintConf);
}

void DetectWorker::start(const QString &folder)
{
    if (!m_detector.isOpen()) {
        QString error;
        if (!m_detector.open(folder, qEnvironmentVariable("CORV_DETECT_GPU") != "0"_L1, &error)) {
            LOG_W("detect") << error;
            emit failed(error);
            return;
        }
    }
    emit ready(m_detector.description());
    m_serial = 0;
    m_timer->start(0);
}

void DetectWorker::stop()
{
    m_timer->stop();
    m_detector.close();
}

void DetectWorker::next()
{
    quint64 serial = 0;
    const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
    if (!f || serial == m_serial) {
        m_timer->start(kIdleMs);
        return;
    }
    m_serial = serial;
    QElapsedTimer clock;
    clock.start();
    const std::vector<Detection> found = m_detector.detect(*f);
    const int ms = int(clock.elapsed());
    emit analysed(f, found, ms);
    m_timer->start(std::max(kMinPauseMs, ms / 2));
}

// ── GUI thread ───────────────────────────────────────────────────────────────

ContactsController::ContactsController(FpvController *fpv, QObject *parent) : QObject(parent), m_fpv(fpv), m_worker(new DetectWorker)
{
    s_instance = this;
    m_thread.setObjectName(u"detect"_s);
    m_worker->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
    connect(m_worker, &DetectWorker::ready, this, [this](const QString &network) {
        m_network = network;
        m_error.clear();
        tick();
    });
    connect(m_worker, &DetectWorker::failed, this, [this](const QString &error) {
        m_error = error;
        tick();
    });
    connect(m_worker, &DetectWorker::analysed, this, &ContactsController::onAnalysed);
    m_thread.start(QThread::LowPriority);
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &ContactsController::tick);
    m_enabled = available() && Settings::instance().value(u"detect-contacts"_s).toString() == "1"_L1;
    if (m_enabled) apply();
}

ContactsController::~ContactsController()
{
    m_thread.quit();
    m_thread.wait();
    groundContacts::set(nullptr);
    s_instance = nullptr;
}

void ContactsController::setEnabled(bool on)
{
    on = on && available();
    if (on == m_enabled) return;
    m_enabled = on;
    Settings::instance().setValue(u"detect-contacts"_s, on ? u"1"_s : u"0"_s);
    apply();
    emit changed();
}

void ContactsController::apply()
{
    m_fpv->setBackground(m_enabled);
    m_error.clear();
    m_network.clear();
    if (m_enabled) {
        QMetaObject::invokeMethod(m_worker, [w = m_worker, folder = DataRoot::dir(u"models/detect"_s)] { w->start(folder); }, Qt::QueuedConnection);
        m_tick.start();
    } else {
        QMetaObject::invokeMethod(m_worker, &DetectWorker::stop, Qt::QueuedConnection);
        m_tick.stop();
        m_tracker.clear();
        publish(0);
    }
    tick();
}

void ContactsController::clear()
{
    m_tracker.clear();
    publish(0);
    emit statusChanged();
}

double ContactsController::footOf(const Detection &b, double depressionDeg)
{
    // An object of height H and depth D seen from a depression d is H cos d + D sin d tall in the
    // picture; the middle of what it stands on is half of D sin d above the foot
    const double d = std::clamp(depressionDeg, 0.0, 90.0) * kDeg, depth = b.person ? 0.3 : 2.0;
    const double across = depth * std::sin(d), all = std::cos(d) + across;
    return b.y2 - (b.y2 - b.y1) * 0.5 * across / all;
}

void ContactsController::onAnalysed(const VideoFramePtr &frame, const std::vector<Detection> &found, int ms)
{
    if (!m_enabled || !frame) return;
    ++m_analyses;
    m_lastMs = wallMs();
    const CameraGeoController *geo = CameraGeoController::s_instance;
    if (!geo) return;
    const std::int64_t taken = geo->takenMs(*frame);
    m_why.clear();
    std::vector<ContactFix> fixes;
    const double w = frame->width, h = frame->height;
    const auto look = geo->lookOf(*frame);
    if (look && look->gimbal != m_gimbal) {
        // The first message of the gimbal: until then the camera was taken for one fixed to the nose
        m_gimbal = look->gimbal;
        m_tracker.clear();
    }
    const double pixel = look ? 2 * std::tan(look->hfovDeg * kDeg / 2) / w : 0.001;   // rad
    for (const Detection &b : found) {
        if (b.y2 > h * (1 - kEdge)) continue;   // it stands somewhere below the picture
        const double u = (b.x1 + b.x2) / 2 / w;
        QString why;
        auto at = geo->groundAt(*frame, u, b.y2 / h, &why);
        if (at) {
            if (auto better = geo->groundAt(*frame, u, footOf(b, at->hit.depressionDeg) / h, &why)) at = better;
        }
        if (!at) {
            if (m_why.isEmpty()) m_why = why;
            continue;
        }
        if (!std::isfinite(at->errorM) || at->errorM > kMaxErrorM || at->hit.range < kMinRangeM) continue;
        // A small angle at that range, stretched along the ground by a grazing ray
        const double angle = std::hypot(kJitterDeg * kDeg, kJitterPx * pixel);
        const double noise = at->hit.range * angle / std::sin(std::max(at->hit.depressionDeg, 3.0) * kDeg);
        fixes.push_back({at->hit.lat, at->hit.lon, at->hit.alt, at->errorM, b.person, b.conf, noise});
    }
    m_tracker.update(taken, fixes);
    if (qEnvironmentVariableIsSet("CORV_DETECT_TRACE")) {
        QString line;
        for (const Detection &b : found)
            line += u" [%1 %2 %3,%4-%5,%6]"_s.arg(b.name).arg(b.conf, 0, 'f', 2).arg(int(b.x1)).arg(int(b.y1)).arg(int(b.x2)).arg(int(b.y2));
        for (const ContactFix &x : fixes)
            line += u" (%1 %2,%3 +-%4)"_s.arg(x.person ? u"P"_s : u"V"_s).arg(x.lat, 0, 'f', 6).arg(x.lon, 0, 'f', 6).arg(x.errorM, 0, 'f', 0);
        for (const Contact &c : m_tracker.contacts())
            line += u" {%1%2 %3,%4 v %5,%6 hits %7 age %8}"_s.arg(c.person ? u"P"_s : u"V"_s).arg(c.id).arg(c.lat, 0, 'f', 6).arg(c.lon, 0, 'f', 6)
                        .arg(c.vn, 0, 'f', 1).arg(c.ve, 0, 'f', 1).arg(c.hits).arg(taken - c.seenMs);
        LOG_D("detect") << ms << "ms" << line;
    }
    publish(taken);
}

void ContactsController::publish(std::int64_t seen)
{
    auto out = std::make_shared<std::vector<GroundContact>>();
    int people = 0, vehicles = 0;
    for (const Contact &c : m_tracker.contacts()) {
        out->push_back({c.id, c.person, c.lat, c.lon, c.alt, c.vn, c.ve, c.seenMs, seen - c.seenMs <= ContactTracker::kLiveMs});
        ++(c.person ? people : vehicles);
    }
    groundContacts::set(std::move(out));
    if (people == m_people && vehicles == m_vehicles) return;
    m_people = people;
    m_vehicles = vehicles;
    emit statusChanged();
}

void ContactsController::tick()
{
    if (!m_enabled) return setStatus({});
    if (!m_error.isEmpty()) return setStatus(m_error);
    if (m_network.isEmpty()) return setStatus(u"Loading the network…"_s);
    const int n = std::exchange(m_analyses, 0);
    if (wallMs() - m_lastMs > 2 * kTickMs) {
        // The contacts on the map grow old without pictures too
        m_tracker.update(wallMs(), {});
        publish(wallMs());
        return setStatus(u"Waiting for the video"_s);
    }
    if (!m_why.isEmpty()) return setStatus(m_why);
    setStatus(u"%1 · %2/s"_s.arg(m_network).arg(double(n) * 1000 / kTickMs, 0, 'f', 1));
}

void ContactsController::setStatus(const QString &text)
{
    if (text == m_status) return;
    m_status = text;
    emit statusChanged();
}

} // namespace corv
