// Transport.h - a byte pipe to the vehicle. Lives on the link thread.
#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

namespace corv {

class Transport : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    /// Returns once open, or false with *error set. One that has to wait (TCP, the relay) runs the events of the
    /// thread meanwhile: the caller may be called again before this returns.
    virtual bool open(QString *error) = 0;
    virtual void close() = 0;
    /// Write to the pipe (or broadcast to all active peers on a multi-peer transport such as UDP).
    virtual qint64 write(const QByteArray &bytes) = 0;
    /// Write to a specific peer on a multi-peer transport; single-peer transports ignore `peer`.
    virtual qint64 writeTo(const QByteArray &bytes, const QString &peer)
    {
        Q_UNUSED(peer);
        return write(bytes);
    }
    /// Key ("ip:port") of the peer that sent the chunk currently being delivered via received(); empty on point-to-point pipes.
    virtual QString currentPeer() const { return {}; }
    /// False while there is nowhere to send (UDP before the first packet arrived).
    virtual bool canSend() const { return true; }
    /// "MAVLink serial COM5 @ 57600" style, for the debug log.
    virtual QString describe() const = 0;
    /// "SERIAL", "UDP", "TCP", "LTE": the link type shown in the status bar.
    virtual QString kind() const = 0;

signals:
    void received(const QByteArray &bytes);
    /// The far side or the OS closed the pipe; reason for the log.
    void closed(const QString &reason);
    /// Something the user has to know while the pipe opens or closes.
    void warning(const QString &text);
};

} // namespace corv
