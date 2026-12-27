// DjiLive.h - the camera's own picture from a DJI controller over the USB cable, without
// the figures and buttons of DJI Fly: its live stream (Transmission -> Live Streaming
// Platforms -> RTMP), sent to this program instead of a web site.
//
// The address written once in DJI Fly is kUrl: 127.0.0.1 is the controller itself, and
// `adb reverse` brings that port here. The server listens on this computer only.
//
// DJI Fly does not try again when its stream is refused or cut. So the server, once made,
// goes on taking the stream while nobody looks at it: stop() only stops handing it on, and
// start() takes it up at the next key frame, half a second at most.
#pragma once

#include "video/Rtmp.h"
#include "video/VideoSource.h"

#include <QPointer>
#include <QStringList>
#include <QTcpServer>
#include <QTimer>
#include <memory>

QT_FORWARD_DECLARE_CLASS(QProcess)
QT_FORWARD_DECLARE_CLASS(QTcpSocket)

namespace corv {

class DjiLive : public VideoSource
{
    Q_OBJECT
public:
    static constexpr const char *kUrl = "rtmp://127.0.0.1:1935/live/dji";
    static constexpr quint16 kPort = 1935;
    static constexpr int kCableMs = 4000;      // the cable is tried again, until the stream comes
    static constexpr int kSilentMs = 5000;     // a stream without video for so long is over

    explicit DjiLive(QObject *parent = nullptr);
    ~DjiLive() override;

    /// Tests: any free port, another program in place of adb.
    void setPort(quint16 port) { m_port = port; }
    void setCommand(const QString &program, const QStringList &arguments) { m_program = program; m_arguments = arguments; }
    quint16 port() const { return m_server.serverPort(); }

    void start() override;
    /// The stream is still taken from DJI Fly, and not handed on.
    void stop() override;
    VideoCodec codec() const override { return VideoCodec::H264; }
    QString transport() const override { return QStringLiteral("usb"); }
    qint64 received() const override { return m_received; }

private:
    void onConnection();
    void onPublished();
    void drop(const QString &error);
    void connectCable();
    void onCable(const QString &error);

    quint16 m_port = kPort;
    QString m_program;
    QStringList m_arguments;
    QTcpServer m_server;
    QTimer m_cable, m_silent;
    QPointer<QProcess> m_adb;
    /// Who publishes, or is about to: the last one to connect.
    QTcpSocket *m_socket = nullptr;
    std::shared_ptr<RtmpSession> m_session;
    QString m_hint;
    qint64 m_received = 0;
    bool m_wanted = false, m_playing = false;
};

} // namespace corv
