// WsForwardServer.h - the WebSocket output of TELEMETRY FORWARD: MAVLink to a page in the
// browser (ArduConfigurator), which cannot open UDP, TCP or a serial port that is taken.
//
// One binary message per MAVLink frame, both ways. What it lets in is a web page's word
// for the vehicle, so: it listens on 127.0.0.1 only, and a browser is let in by the Origin
// it cannot forge, that of ArduConfigurator or of a page served by this computer. A program
// (no Origin) runs here already. What may reach the vehicle is LinkManager::sendToArduPilot.
#pragma once

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QString>

class QWebSocket;
class QWebSocketServer;

namespace corv {

class WsForwardServer : public QObject
{
    Q_OBJECT
public:
    explicit WsForwardServer(QObject *parent = nullptr);
    ~WsForwardServer() override;

    /// False when the port is taken; port 0 takes a free one.
    bool listen(quint16 port, QString *error);
    quint16 port() const;
    int clients() const { return int(m_clients.size()); }
    /// To every client. One that does not read any more is dropped, its backlog would grow for ever.
    void send(const QByteArray &frame);

    static bool originAllowed(const QString &origin);

signals:
    void received(const QByteArray &data);
    void clientsChanged();
    /// A page of this origin was turned away.
    void refused(const QString &origin);

private:
    void accept();

    QWebSocketServer *m_server;
    QList<QWebSocket *> m_clients;
};

} // namespace corv
