// WsForwardServer: the WebSocket output of TELEMETRY FORWARD. Only pages of ArduConfigurator and of
// this computer are let in, only from this computer; frames go through whole, both ways.
#include "ui/WsForwardServer.h"

#include <QNetworkInterface>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QWebSocket>

using namespace corv;
using namespace Qt::StringLiterals;

class TstWsForward : public QObject
{
    Q_OBJECT

private slots:
    void origins_data()
    {
        QTest::addColumn<QString>("origin");
        QTest::addColumn<bool>("allowed");
        QTest::newRow("program") << QString() << true;
        QTest::newRow("site") << u"https://arduconfigurator.com"_s << true;
        QTest::newRow("local page") << u"http://localhost:5173"_s << true;
        QTest::newRow("local address") << u"http://127.0.0.1:4173"_s << true;
        QTest::newRow("local v6") << u"http://[::1]:4173"_s << true;
        QTest::newRow("any site") << u"https://example.com"_s << false;
        QTest::newRow("site not encrypted") << u"http://arduconfigurator.com"_s << false;
        QTest::newRow("look-alike") << u"https://arduconfigurator.com.example.com"_s << false;
        QTest::newRow("look-alike 2") << u"https://xarduconfigurator.com"_s << false;
        QTest::newRow("look-alike 3") << u"http://localhost.example.com"_s << false;
        QTest::newRow("other port") << u"https://arduconfigurator.com:8443"_s << false;
        QTest::newRow("user info") << u"https://localhost@example.com"_s << false;
        QTest::newRow("file or sandbox") << u"null"_s << false;
        QTest::newRow("extension") << u"chrome-extension://localhost"_s << false;
    }

    /// On the handshake itself, not on originAllowed() alone.
    void origins()
    {
        QFETCH(QString, origin);
        QFETCH(bool, allowed);
        WsForwardServer server;
        QString error;
        QVERIFY2(server.listen(0, &error), qPrintable(error));
        QSignalSpy refused(&server, &WsForwardServer::refused);
        QWebSocket client(origin);
        QSignalSpy connected(&client, &QWebSocket::connected), closed(&client, &QWebSocket::disconnected);
        client.open(QUrl(u"ws://127.0.0.1:%1"_s.arg(server.port())));
        if (allowed) {
            QTRY_COMPARE(server.clients(), 1);
            QTRY_COMPARE(connected.count(), 1);
            QCOMPARE(refused.count(), 0);
        } else {
            QTRY_COMPARE(refused.count(), 1);
            QTRY_COMPARE(client.state(), QAbstractSocket::UnconnectedState);
            QCOMPARE(connected.count(), 0);
            QCOMPARE(server.clients(), 0);
        }
    }

    void framesBothWays()
    {
        WsForwardServer server;
        QString error;
        QVERIFY(server.listen(0, &error));
        QWebSocket a, b;
        QSignalSpy toA(&a, &QWebSocket::binaryMessageReceived), toB(&b, &QWebSocket::binaryMessageReceived);
        QSignalSpy got(&server, &WsForwardServer::received);
        const QUrl url(u"ws://127.0.0.1:%1/any/path"_s.arg(server.port()));
        a.open(url);
        b.open(url);
        QTRY_COMPARE(server.clients(), 2);
        const QByteArray frame = QByteArray::fromHex("fd0900000001010000000000000002035100040300ff");
        server.send(frame);
        server.send(frame);
        QTRY_COMPARE(toA.count(), 2);   // a message for each frame, not joined
        QTRY_COMPARE(toB.count(), 2);
        QCOMPARE(toA.first().first().toByteArray(), frame);
        a.sendBinaryMessage(frame);
        QTRY_COMPARE(got.count(), 1);
        QCOMPARE(got.first().first().toByteArray(), frame);
        a.sendTextMessage(u"text is not MAVLink"_s);
        a.close();
        QTRY_COMPARE(server.clients(), 1);
        QCOMPARE(got.count(), 1);
        b.sendBinaryMessage(QByteArray(200 * 1024, 'x'));   // far over a frame: the client goes
        QTRY_COMPARE(server.clients(), 0);
        QCOMPARE(got.count(), 1);
    }

    void thisComputerOnlyAndPortTaken()
    {
        WsForwardServer server, second;
        QString error;
        QVERIFY(server.listen(0, &error));
        QVERIFY(!second.listen(server.port(), &error));
        QVERIFY(!error.isEmpty());
        for (const QHostAddress &address : QNetworkInterface::allAddresses()) {
            if (address.isLoopback() || address.protocol() != QAbstractSocket::IPv4Protocol) continue;
            // The server itself must not answer: a program is let in with no origin, so only the address keeps it out
            QWebSocket ws;
            QSignalSpy connected(&ws, &QWebSocket::connected), failed(&ws, &QWebSocket::errorOccurred);
            ws.open(QUrl(u"ws://%1:%2"_s.arg(address.toString()).arg(server.port())));
            (void)QTest::qWaitFor([&] { return !connected.isEmpty() || !failed.isEmpty(); }, 2000);
            QVERIFY2(connected.isEmpty(), qPrintable(address.toString()));
            QCOMPARE(server.clients(), 0);
            // A bare TCP connection opens on the macOS runners of GitHub: said, with a port nobody listens on beside it
            QTcpSocket s, control;
            s.connectToHost(address, server.port());
            if (!s.waitForConnected(500)) continue;
            QTcpServer closed;
            QVERIFY(closed.listen(QHostAddress::LocalHost));
            const quint16 unused = closed.serverPort();
            closed.close();
            control.connectToHost(address, unused);
            const bool any = control.waitForConnected(500);
            qInfo() << "TCP opens on" << address << "from" << s.localAddress() << s.localPort() << "to" << s.peerPort()
                    << "- on a port nobody listens on:" << any;
            QVERIFY2(any, "only the port of the server opens: it is reachable from the network");
        }
    }
};

QTEST_GUILESS_MAIN(TstWsForward)
#include "tst_wsforward.moc"
