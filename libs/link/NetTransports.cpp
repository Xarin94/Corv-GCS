#include "link/NetTransports.h"

#include "core/Adb.h"
#include "core/Clock.h"
#include "core/DebugLog.h"

#include <QEventLoop>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr qint64 kUdpPeerTtlMs = 60000;
} // namespace

UdpTransport::UdpTransport(quint16 port, QString protocol, QObject *parent)
    : Transport(parent), m_port(port), m_protocol(std::move(protocol))
{
}

UdpTransport::~UdpTransport() { close(); }

bool UdpTransport::open(QString *error)
{
    m_sock = new QUdpSocket(this);
    if (!m_sock->bind(QHostAddress::AnyIPv4, m_port, QUdpSocket::ShareAddress | QUdpSocket::ReuseAddressHint)) {
        if (error) *error = m_sock->errorString();
        delete m_sock;
        m_sock = nullptr;
        return false;
    }
    LOG_I("mavlink") << "UDP listening on port" << m_port;
    connect(m_sock, &QUdpSocket::readyRead, this, [this] {
        while (m_sock && m_sock->hasPendingDatagrams()) {
            QByteArray d;
            d.resize(int(m_sock->pendingDatagramSize()));
            QHostAddress from;
            quint16 fromPort = 0;
            m_sock->readDatagram(d.data(), d.size(), &from, &fromPort);
            const QString key = u"%1:%2"_s.arg(from.toString()).arg(fromPort);
            if (!m_peers.contains(key))
                LOG_I("mavlink") << u"UDP peer discovered %1 on :%2"_s.arg(key).arg(m_port);
            m_peers[key] = Peer{from, fromPort, wallMs()};
            m_currentPeer = key;
            emit received(d);
            m_currentPeer.clear();
        }
    });
    return true;
}

void UdpTransport::close()
{
    if (!m_sock) return;
    m_sock->close();
    m_sock->deleteLater();
    m_sock = nullptr;
    m_peers.clear();
    m_currentPeer.clear();
    emit closed(u"UDP socket closed"_s);
}

void UdpTransport::prunePeers(qint64 now)
{
    if (m_peers.size() <= 1) return;
    QString newestKey;
    qint64 newestTs = -1;
    for (auto it = m_peers.cbegin(); it != m_peers.cend(); ++it) {
        if (it->lastSeenMs > newestTs) {
            newestTs = it->lastSeenMs;
            newestKey = it.key();
        }
    }
    for (auto it = m_peers.begin(); it != m_peers.end();) {
        if (it.key() != newestKey && now - it->lastSeenMs > kUdpPeerTtlMs) it = m_peers.erase(it);
        else ++it;
    }
}

qint64 UdpTransport::write(const QByteArray &bytes)
{
    if (!m_sock || m_peers.isEmpty()) return -1;
    prunePeers(wallMs());
    qint64 last = -1;
    for (auto it = m_peers.cbegin(); it != m_peers.cend(); ++it)
        last = m_sock->writeDatagram(bytes, it->address, it->port);
    return last;
}

qint64 UdpTransport::writeTo(const QByteArray &bytes, const QString &peer)
{
    if (!m_sock || m_peers.isEmpty()) return -1;
    if (!peer.isEmpty()) {
        const auto it = m_peers.constFind(peer);
        if (it != m_peers.cend()) return m_sock->writeDatagram(bytes, it->address, it->port);
    }
    return write(bytes);
}

TcpTransport::TcpTransport(QString host, quint16 port, QString protocol, QObject *parent)
    : Transport(parent), m_host(std::move(host)), m_port(port), m_protocol(std::move(protocol))
{
}

TcpTransport::~TcpTransport() { close(); }

/// `adb forward tcp:PORT tcp:PORT`, waited for in open()'s loop; empty, or why it failed.
QString TcpTransport::forwardUsb(QEventLoop &loop)
{
    const QString exe = adb::program();
    if (exe.isEmpty()) return u"adb not found: install the Android platform-tools"_s;
    const QString rule = u"tcp:%1"_s.arg(m_port);
    QProcess p;
    QTimer::singleShot(kAdbMs, &p, &QProcess::kill);
    connect(&p, &QProcess::finished, &loop, &QEventLoop::quit);
    connect(&p, &QProcess::errorOccurred, &loop, &QEventLoop::quit, Qt::QueuedConnection);
    p.start(exe, {u"forward"_s, rule, rule}, QIODevice::ReadOnly);
    if (p.state() != QProcess::NotRunning) loop.exec();
    if (p.state() != QProcess::NotRunning) return u"disconnected while connecting"_s;   // close() ended the loop
    if (p.error() == QProcess::FailedToStart) return u"adb could not be started"_s;
    if (p.exitStatus() != QProcess::NormalExit) return u"adb does not answer"_s;
    return p.exitCode() == 0 ? QString() : adb::explain(QString::fromUtf8(p.readAllStandardError()));
}

bool TcpTransport::open(QString *error)
{
    // Never a blocking wait: this thread serves every link
    QEventLoop loop;
    m_openLoop = &loop;
    QPointer<TcpTransport> self(this);
    QTimer timer;
    timer.setSingleShot(true);
    connect(&timer, &QTimer::timeout, &loop, &QEventLoop::quit);
    QString usb;
    if (m_overUsb) {
        usb = forwardUsb(loop);
        if (!self) return false;
        if (!usb.isEmpty()) LOG_W("link") << "adb forward" << m_port << "failed:" << usb;
    }
    // Without the cable nothing will start to listen meanwhile: one try
    const int attempts = usb.isEmpty() ? kAttempts : 1;
    for (int attempt = 1;; ++attempt) {
        if (m_closing) { m_openLoop = nullptr; return false; }
        m_sock = new QTcpSocket(this);
        m_sock->setSocketOption(QAbstractSocket::LowDelayOption, 1);
        connect(m_sock, &QTcpSocket::connected, &loop, &QEventLoop::quit);
        connect(m_sock, &QTcpSocket::errorOccurred, &loop, &QEventLoop::quit, Qt::QueuedConnection);
        timer.start(kConnectMs);
        m_sock->connectToHost(m_host, m_port);
        if (m_sock->state() != QAbstractSocket::ConnectedState) loop.exec();
        if (!self) return false;
        if (m_closing) { m_openLoop = nullptr; return false; }
        if (m_sock->state() == QAbstractSocket::ConnectedState) break;
        const QString why = m_sock->error() == QAbstractSocket::UnknownSocketError ? u"no answer"_s : m_sock->errorString();
        LOG_I("mavlink") << u"TCP attempt %1/%2 failed: %3"_s.arg(attempt).arg(attempts).arg(why);
        delete m_sock;
        m_sock = nullptr;
        if (attempt == attempts) {
            m_openLoop = nullptr;
            if (error) *error = usb.isEmpty() ? why : usb;
            return false;
        }
        timer.start(kRetryMs);
        loop.exec();
        if (!self) return false;
    }
    m_openLoop = nullptr;
    m_sock->disconnect(&loop);
    LOG_I("mavlink") << u"TCP connected to %1:%2"_s.arg(m_host).arg(m_port);
    connect(m_sock, &QTcpSocket::readyRead, this, [this] {
        m_gotBytes = true;
        emit received(m_sock->readAll());
    });
    // Data may already be buffered if the peer sent immediately on accept; deliver once the caller wires received()
    if (m_sock->bytesAvailable() > 0) {
        QMetaObject::invokeMethod(this, [this] {
            if (m_sock && m_sock->bytesAvailable() > 0) emit received(m_sock->readAll());
        }, Qt::QueuedConnection);
    }
    // The vehicle side closing the link must end the connection (fixes the
    // Electron version, where STATE.connected stayed true)
    connect(m_sock, &QTcpSocket::disconnected, this, [this] {
        if (m_closing) return;
        // adb accepts the connection whatever there is on the controller, then closes it
        if (m_overUsb && !m_gotBytes) emit warning(u"DJI controller: nothing answers on port %1. Is CORV Sniffer open on it?"_s.arg(m_port));
        emit closed(u"TCP closed"_s);
    });
    connect(m_sock, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError e) {
        if (m_closing || e == QAbstractSocket::RemoteHostClosedError) return;
        LOG_W("mavlink") << "TCP error:" << m_sock->errorString();
    });
    return true;
}

void TcpTransport::close()
{
    m_closing = true;
    if (m_openLoop) m_openLoop->quit();
    if (!m_sock) return;
    m_sock->abort();
    m_sock->deleteLater();
    m_sock = nullptr;
}

qint64 TcpTransport::write(const QByteArray &bytes)
{
    return m_sock && m_sock->state() == QAbstractSocket::ConnectedState ? m_sock->write(bytes) : -1;
}

} // namespace corv
