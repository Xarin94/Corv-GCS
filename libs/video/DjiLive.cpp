#include "video/DjiLive.h"

#include "core/Adb.h"
#include "core/DebugLog.h"

#include <QProcess>
#include <QTcpSocket>
#include <utility>

using namespace Qt::StringLiterals;

namespace corv {

DjiLive::DjiLive(QObject *parent) : VideoSource(parent)
{
    connect(&m_server, &QTcpServer::newConnection, this, &DjiLive::onConnection);
    m_cable.setInterval(kCableMs);
    m_cable.callOnTimeout(this, &DjiLive::connectCable);
    m_silent.setSingleShot(true);
    m_silent.setInterval(kSilentMs);
    m_silent.callOnTimeout(this, [this] { drop(u"the live stream of DJI Fly has stopped"_s); });
}

DjiLive::~DjiLive()
{
    m_wanted = false;
    if (m_adb) {
        m_adb->disconnect(this);
        m_adb->kill();
        m_adb->waitForFinished(500);
    }
    drop({});
}

void DjiLive::start()
{
    m_wanted = true;
    m_playing = false;
    m_received = 0;
    m_hint.clear();
    // As for a camera on the network, nothing is emitted before start() returns
    QTimer::singleShot(0, this, [this] {
        if (!m_wanted || m_playing) return;
        if (!m_server.isListening() && !m_server.listen(QHostAddress::LocalHost, m_port)) {
            m_wanted = false;
            LOG_W("fpv") << "live stream of DJI Fly:" << m_server.errorString();
            emit finished(u"port %1 is in use by another program"_s.arg(m_port));
            return;
        }
        if (m_session && m_session->isPublishing()) return onPublished();
        m_cable.start();
        connectCable();
    });
}

void DjiLive::stop()
{
    m_wanted = m_playing = false;
    m_cable.stop();
}

/// `adb reverse tcp:PORT tcp:PORT`. Again and again: it is forgotten when the cable is taken out.
void DjiLive::connectCable()
{
    if (m_adb) return;
    if (m_program.isEmpty()) {
        m_program = adb::program();
        const QString rule = u"tcp:%1"_s.arg(m_server.serverPort());
        m_arguments = {u"reverse"_s, rule, rule};
    }
    if (m_program.isEmpty()) return onCable(u"adb not found: install the Android platform-tools"_s);
    auto *p = new QProcess(this);
    m_adb = p;
    connect(p, &QProcess::finished, this, [this, p](int code, QProcess::ExitStatus how) {
        p->deleteLater();
        m_adb.clear();
        const bool ok = how == QProcess::NormalExit && code == 0;
        onCable(ok ? QString() : adb::explain(QString::fromUtf8(p->readAllStandardError())));
    });
    connect(p, &QProcess::errorOccurred, this, [this, p](QProcess::ProcessError e) {
        if (e != QProcess::FailedToStart) return;
        p->deleteLater();
        m_adb.clear();
        onCable(u"adb could not be started"_s);
    }, Qt::QueuedConnection);
    p->start(m_program, m_arguments, QIODevice::ReadOnly);
    QTimer::singleShot(kCableMs * 2, p, &QProcess::kill);
}

void DjiLive::onCable(const QString &error)
{
    if (!m_wanted || m_playing) return;
    const QString hint = error.isEmpty() ? u"Start the live stream in DJI Fly: Transmission, Live Streaming Platforms, RTMP"_s : error;
    if (hint == m_hint) return;
    m_hint = hint;
    LOG_I("fpv") << "live stream of DJI Fly:" << (error.isEmpty() ? u"waiting on port %1"_s.arg(m_server.serverPort()) : error);
    emit waiting(hint);
}

void DjiLive::onConnection()
{
    while (QTcpSocket *s = m_server.nextPendingConnection()) {
        // After the cable was out the old connection can seem alive: the last one counts
        if (m_socket) drop({});
        m_socket = s;
        s->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        m_session = std::make_shared<RtmpSession>();
        m_session->send = [s](const QByteArray &b) { s->write(b); };
        m_session->published = [this] { onPublished(); };
        m_session->picture = [this](const AccessUnit &au, qint64 t) {
            m_silent.start();
            if (m_playing) emit accessUnit(au, t);
        };
        connect(s, &QTcpSocket::readyRead, this, [this, s] {
            if (s != m_socket) return;
            const auto session = m_session;   // a picture may end this source
            const qint64 before = session->videoBytes();
            const bool ok = session->push(s->readAll());
            m_received += session->videoBytes() - before;
            if (!ok && s == m_socket) drop(session->error());
        });
        connect(s, &QTcpSocket::disconnected, this, [this, s] { if (s == m_socket) drop({}); });
        m_silent.start();
    }
}

void DjiLive::onPublished()
{
    LOG_I("fpv") << "live stream of DJI Fly:" << (m_wanted ? "playing" : "taken, not shown");
    if (!m_wanted || m_playing) return;
    m_playing = true;
    m_cable.stop();
    emit playing();
}

/// The connection is over: closed by DJI Fly (error empty), or not worth keeping.
void DjiLive::drop(const QString &error)
{
    m_silent.stop();
    if (QTcpSocket *s = std::exchange(m_socket, nullptr)) {
        s->disconnect(this);
        s->abort();
        s->deleteLater();
    }
    if (m_session) {
        m_session->send = [](const QByteArray &) {};   // it may be the one calling
        LOG_I("fpv") << "live stream of DJI Fly: connection closed" << error;
    }
    m_session.reset();
    // One that comes and goes without a stream ends nothing: the next may be the right one
    if (!m_wanted || (!m_playing && error.isEmpty())) return;
    stop();
    emit finished(error);
}

} // namespace corv
