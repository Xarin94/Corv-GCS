#include "ui/WsForwardServer.h"

#include <QHostAddress>
#include <QUrl>
#include <QWebSocket>
#include <QWebSocketCorsAuthenticator>
#include <QWebSocketServer>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr qint64 kMaxBacklog = 4 * 1024 * 1024;
constexpr quint64 kMaxIncoming = 64 * 1024;   // a MAVLink frame is under 300 bytes
} // namespace

WsForwardServer::WsForwardServer(QObject *parent)
    : QObject(parent), m_server(new QWebSocketServer(u"CORV GCS"_s, QWebSocketServer::NonSecureMode, this))
{
    connect(m_server, &QWebSocketServer::originAuthenticationRequired, this, [this](QWebSocketCorsAuthenticator *a) {
        const bool ok = originAllowed(a->origin());
        a->setAllowed(ok);
        if (!ok) emit refused(a->origin());
    });
    connect(m_server, &QWebSocketServer::newConnection, this, &WsForwardServer::accept);
}

WsForwardServer::~WsForwardServer()
{
    m_server->disconnect(this);
    m_server->close();
    for (QWebSocket *c : std::as_const(m_clients)) {
        c->disconnect(this);
        c->close(QWebSocketProtocol::CloseCodeGoingAway);
    }
}

bool WsForwardServer::originAllowed(const QString &origin)
{
    if (origin.isEmpty()) return true;   // not a browser: they always say it
    const QUrl url(origin, QUrl::StrictMode);
    if (!url.isValid()) return false;
    if (url.scheme() == "https"_L1 && url.host() == "arduconfigurator.com"_L1 && url.port(443) == 443) return true;
    if (url.scheme() != "http"_L1 && url.scheme() != "https"_L1) return false;
    return url.host() == "localhost"_L1 || url.host() == "127.0.0.1"_L1 || url.host() == "::1"_L1;
}

bool WsForwardServer::listen(quint16 port, QString *error)
{
    if (m_server->listen(QHostAddress::LocalHost, port)) return true;
    if (error) *error = m_server->errorString();
    return false;
}

quint16 WsForwardServer::port() const { return m_server->serverPort(); }

void WsForwardServer::accept()
{
    while (QWebSocket *c = m_server->nextPendingConnection()) {
        c->setParent(this);
        c->setMaxAllowedIncomingMessageSize(kMaxIncoming);
        connect(c, &QWebSocket::binaryMessageReceived, this, &WsForwardServer::received);
        connect(c, &QWebSocket::disconnected, this, [this, c] {
            m_clients.removeOne(c);
            c->deleteLater();
            emit clientsChanged();
        });
        m_clients.append(c);
        emit clientsChanged();
    }
}

void WsForwardServer::send(const QByteArray &frame)
{
    const QList<QWebSocket *> clients = m_clients;   // abort() takes one out of the list
    for (QWebSocket *c : clients) {
        if (c->bytesToWrite() > kMaxBacklog) c->abort();
        else c->sendBinaryMessage(frame);
    }
}

} // namespace corv
