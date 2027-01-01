#include "ui/FpvController.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Settings.h"
#include "link/LinkManager.h"
#include "link/LinkTypes.h"
#include "ui/CameraGeoController.h"
#include "vehicle/VehicleHub.h"
#include "video/AdbScreen.h"
#include "video/DjiLive.h"
#include "video/FpvStream.h"

#include <QHostAddress>
#include <QJsonDocument>
#include <QJsonObject>
#include <algorithm>
#include <cmath>
#include <numbers>
#include <utility>

using namespace Qt::StringLiterals;

namespace corv {

FpvController *FpvController::s_instance = nullptr;

namespace {
constexpr int kRetryMs = 8000;   // the stream for PEOPLE AND VEHICLES

QJsonObject settings()
{
    return Settings::instance().jsonObject(u"fpv-settings"_s);
}
} // namespace

FpvController::FpvController(const VehicleHub *hub, QObject *parent) : QObject(parent), m_hub(hub), m_stream(new FpvStream)
{
    s_instance = this;
    m_thread.setObjectName(u"video"_s);
    m_stream->moveToThread(&m_thread);
    connect(&m_thread, &QThread::finished, m_stream, &QObject::deleteLater);
    connect(m_stream, &FpvStream::started, this, [this](const QString &description, int w, int h, int run) {
        if (!m_connecting || run != m_run) return;   // stopped meanwhile
        m_connecting = false;
        m_connected = true;
        m_info = u"%1×%2 · %3"_s.arg(w).arg(h).arg(description);
        const bool quiet = std::exchange(m_quiet, false);
        if (m_mode == 0 && !quiet) m_mode = 1;
        emit changed();
        if (!quiet) showStatus(u"Stream connected"_s);
    });
    connect(m_stream, &FpvStream::waiting, this, [this](const QString &hint, int run) {
        if (!m_connecting || run != m_run) return;
        m_hint = hint;
        if (!m_quiet) showStatus(hint, false, true);
    });
    connect(m_stream, &FpvStream::ended, this, [this](bool wasStarted, const QString &error, int run) {
        if ((!m_connecting && !m_connected) || run != m_run) return;
        const bool unseen = std::exchange(m_quiet, false) || m_mode == 0;
        m_connecting = m_connected = false;
        m_mode = 0;
        m_aspectTimer.stop();
        m_info.clear();
        emit changed();
        if (unseen && m_background) return;
        if (!wasStarted) showStatus(u"Connection failed: "_s + (error.isEmpty() ? u"closed by the camera"_s : error), true);
        else showStatus(error.isEmpty() ? u"Stream disconnected"_s : u"Stream disconnected: "_s + error, true);
    });
    m_thread.start();

    m_statusTimer.setSingleShot(true);
    m_statusTimer.setInterval(4000);
    connect(&m_statusTimer, &QTimer::timeout, this, [this] {
        m_status.clear();
        emit statusChanged();
    });
    // Photo or video mode changes the part of the controller's screen that is picture
    m_retryTimer.setInterval(kRetryMs);
    connect(&m_retryTimer, &QTimer::timeout, this, [this] {
        if (!m_connecting && !m_connected) start(true);
    });
    m_aspectTimer.setInterval(500);
    connect(&m_aspectTimer, &QTimer::timeout, this, &FpvController::tellAspect);
    if (m_hub) connect(m_hub, &VehicleHub::connectionChanged, this, &FpvController::urlChanged);
}

FpvController::~FpvController()
{
    QMetaObject::invokeMethod(m_stream, &FpvStream::stop, Qt::BlockingQueuedConnection);
    m_thread.quit();
    m_thread.wait();
    s_instance = nullptr;
}

bool FpvController::available() const { return VideoDecoder::available(); }

QString FpvController::sourceName() const
{
    const QJsonObject o = settings();
    const QString chosen = o.value(u"source"_s).toString();
    if (chosen == "rtsp"_L1 || chosen == "auto"_L1 || chosen == "dji-usb"_L1 || chosen == "dji-live"_L1) return chosen;
    // The standard is the live stream of DJI Fly. Up to 2.2.3 it was "auto", which was not written: who gave
    // the address of a camera on the network keeps it
    const QString ip = o.value(u"ip"_s).toString().trimmed();
    return ip.isEmpty() || QHostAddress(ip).isLoopback() || ip == "localhost"_L1 ? u"dji-live"_s : u"auto"_s;
}

FpvController::Source FpvController::source() const
{
    const QString source = sourceName();
    if (source == "dji-live"_L1) return Source::DjiLive;
    if (source == "dji-usb"_L1) return Source::DjiScreen;
    if (source == "rtsp"_L1 || !m_hub) return Source::Rtsp;
    const auto s = m_hub->snapshot();
    return s && s->connected && s->connectionType == QLatin1String(LinkManager::kDjiTcp) ? Source::DjiLive : Source::Rtsp;
}

/// The DJI camera's picture, width over height, from the angles of view in its telemetry; 0 not known.
double FpvController::pictureAspect() const
{
    const auto s = m_hub ? m_hub->snapshot() : nullptr;
    if (!s || linktype::protocolOf(s->connectionType) != linktype::Protocol::Dji || !s->cameraFovTime || wallMs() - s->cameraFovTime > 5000 || s->cameraHfov <= 0 || s->cameraVfov <= 0) return 0;
    constexpr double half = std::numbers::pi / 360;
    return std::tan(s->cameraHfov * half) / std::tan(s->cameraVfov * half);
}

void FpvController::tellAspect()
{
    const double a = pictureAspect();
    if (a == 0 || std::abs(a - m_aspect) < 0.01) return;   // telemetry lost: as it was
    m_aspect = a;
    QMetaObject::invokeMethod(m_stream, [s = m_stream, a] { s->setPictureAspect(a); }, Qt::QueuedConnection);
}

QString FpvController::url() const
{
    if (const Source from = source(); from != Source::Rtsp) return QLatin1String(from == Source::DjiLive ? DjiLive::kUrl : AdbScreen::kUrl);
    const QJsonObject o = settings();
    auto text = [&](const QString &key, const QString &def) {
        const QString v = o.value(key).toString().trimmed();
        return v.isEmpty() ? def : v;
    };
    const QString ip = text(u"ip"_s, u"192.168.144.25"_s);
    QString path = text(u"path"_s, u"/main.264"_s);
    if (!path.startsWith('/'_L1)) path.prepend('/'_L1);
    const int port = o.value(u"port"_s).toVariant().toInt();
    return u"rtsp://%1:%2%3"_s.arg(ip).arg(port > 0 && port < 65536 ? port : 8554).arg(path);
}

int FpvController::fps() const
{
    const int v = settings().value(u"fps"_s).toVariant().toInt();
    return v > 0 ? std::clamp(v, 1, 60) : 30;
}

QString FpvController::tip() const
{
    if (connecting()) return u"FPV Camera — connecting, click to cancel"_s;
    if (m_mode == 0) return u"FPV Camera — click to start stream"_s;
    if (m_mode == 1) return u"FPV Camera active — click for AR overlay"_s;
    return u"AR Mode active — click to stop"_s;
}

void FpvController::click()
{
    if (connecting()) {
        stop();
    } else if (m_connecting) {   // for the background: shown when it comes
        m_quiet = false;
        emit changed();
        showStatus(m_hint.isEmpty() ? u"Connecting to camera..."_s : m_hint, false, !m_hint.isEmpty());
    } else if (m_mode == 0 && m_connected) {
        m_mode = 1;
        emit changed();
    } else if (m_mode == 0) {
        start();
    } else if (m_mode == 1) {
        m_mode = 2;
        emit changed();
        // Without knowing where the camera looks nothing is drawn over the picture: say why
        QString why;
        quint64 serial = 0;
        const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
        const bool known = f && CameraGeoController::s_instance && CameraGeoController::s_instance->lookOf(*f, &why);
        showStatus(known || why.isEmpty() ? u"AR overlay active"_s : why, !known && !why.isEmpty());
    } else if (m_background) {
        m_mode = 0;   // PEOPLE AND VEHICLES goes on looking
        emit changed();
    } else {
        stop();
    }
}

void FpvController::settingsChanged()
{
    emit urlChanged();
    if ((!m_connecting && !m_connected) || (url() == m_startedUrl && fps() == m_startedFps)) return;
    LOG_I("fpv") << "settings changed: from" << m_startedUrl << "to" << url();
    // Back to the 3D view until the new one comes: DJI Fly may have to be told to start it
    const bool seen = m_mode != 0 || connecting();
    m_mode = 0;
    m_aspectTimer.stop();
    m_info.clear();
    start(!seen);
}

void FpvController::setBackground(bool on)
{
    if (on == m_background) return;
    m_background = on;
    if (on) {
        if (available()) m_retryTimer.start();
        if (available() && !m_connecting && !m_connected) start(true);
    } else {
        m_retryTimer.stop();
        if (m_mode == 0) stop();
    }
}

void FpvController::start(bool quiet)
{
    m_quiet = quiet;
    if (!available()) {
        showStatus(u"FPV not available: this build has no video decoder"_s, true);
        return;
    }
    m_connecting = true;
    m_connected = false;
    m_hint.clear();
    emit changed();
    if (!quiet) showStatus(u"Connecting to camera..."_s);
    tellAspect();
    if (source() == Source::DjiScreen) m_aspectTimer.start();
    m_startedUrl = url();
    m_startedFps = fps();
    ++m_run;
    QMetaObject::invokeMethod(m_stream, [s = m_stream, url = m_startedUrl, fps = m_startedFps, run = m_run] { s->start(url, fps, run); }, Qt::QueuedConnection);
}

void FpvController::stop()
{
    if (!m_connecting && !m_connected && m_mode == 0) return;
    QMetaObject::invokeMethod(m_stream, &FpvStream::stop, Qt::QueuedConnection);
    const bool unseen = m_mode == 0 && !connecting();
    m_connecting = m_connected = m_quiet = false;
    m_mode = 0;
    m_aspectTimer.stop();
    m_info.clear();
    emit changed();
    if (!unseen) showStatus(u"Stream stopped"_s);
}

void FpvController::showStatus(const QString &text, bool error, bool keep)
{
    m_status = text;
    m_statusError = error;
    emit statusChanged();
    if (keep) m_statusTimer.stop();
    else m_statusTimer.start();
}

} // namespace corv
