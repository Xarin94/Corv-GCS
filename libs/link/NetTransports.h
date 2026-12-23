// NetTransports.h - UDP and TCP links.
#pragma once

#include "link/Transport.h"

#include <QHash>
#include <QHostAddress>
#include <QTcpSocket>
#include <QUdpSocket>

class QEventLoop;

namespace corv {

/// Listens on a UDP port; tracks all active remote peers for multi-vehicle routing and broadcast.
class UdpTransport : public Transport
{
    Q_OBJECT
public:
    UdpTransport(quint16 port, QString protocol = QStringLiteral("MAVLink"), QObject *parent = nullptr);
    ~UdpTransport() override;

    bool open(QString *error) override;
    void close() override;
    qint64 write(const QByteArray &bytes) override;
    qint64 writeTo(const QByteArray &bytes, const QString &peer) override;
    QString currentPeer() const override { return m_currentPeer; }
    bool canSend() const override { return !m_peers.isEmpty(); }
    QString describe() const override { return QStringLiteral("%1 UDP listen :%2").arg(m_protocol).arg(m_port); }
    /// The medium; the protocol instead where it is not MAVLink, as SerialTransport.
    QString kind() const override { return m_protocol == QLatin1String("MAVLink") ? QStringLiteral("UDP") : m_protocol; }

private:
    struct Peer {
        QHostAddress address;
        quint16 port = 0;
        qint64 lastSeenMs = 0;
    };
    void prunePeers(qint64 now);

    QUdpSocket *m_sock = nullptr;
    quint16 m_port;
    QString m_protocol;
    QHash<QString, Peer> m_peers;
    QString m_currentPeer;
};

/// TCP client (SITL on 5760): six attempts two seconds apart, SITL may still be binding. The
/// events of the thread go on meanwhile: the vehicles on the other links must not lose theirs.
class TcpTransport : public Transport
{
    Q_OBJECT
public:
    TcpTransport(QString host, quint16 port, QString protocol = QStringLiteral("MAVLink"), QObject *parent = nullptr);
    ~TcpTransport() override;

    /// The port is one of the Android device on the USB cable: open() runs `adb forward`
    /// first. Not fatal when that fails: the port may have been forwarded by other means.
    void setOverUsb(bool on) { m_overUsb = on; }

    bool open(QString *error) override;
    void close() override;
    qint64 write(const QByteArray &bytes) override;
    QString describe() const override { return QStringLiteral("%1 TCP %2:%3").arg(m_protocol, m_host).arg(m_port); }
    QString kind() const override { return m_protocol == QLatin1String("MAVLink") ? QStringLiteral("TCP") : m_protocol; }

    static constexpr int kAttempts = 6;
    static constexpr int kConnectMs = 3000;
    static constexpr int kRetryMs = 2000;

    static constexpr int kAdbMs = 15000;   // the first time the adb server has to start

private:
    QString forwardUsb(QEventLoop &loop);

    bool m_overUsb = false, m_gotBytes = false;
    QTcpSocket *m_sock = nullptr;
    QEventLoop *m_openLoop = nullptr;
    QString m_host;
    quint16 m_port;
    QString m_protocol;
    bool m_closing = false;
};

} // namespace corv
