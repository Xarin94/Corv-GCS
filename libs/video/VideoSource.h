// VideoSource.h - where the FPV pictures come from, for FpvStream: an RTSP camera
// (RtspClient), the live stream of DJI Fly (DjiLive) or the screen of its controller
// (AdbScreen), both on the USB cable.
// Asynchronous, on the thread of its owner.
#pragma once

#include "video/Rtp.h"

#include <QObject>

namespace corv {

class VideoSource : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

    virtual void start() = 0;
    /// Closes without finished().
    virtual void stop() = 0;

    virtual VideoCodec codec() const = 0;
    /// "tcp", "udp" or "usb" once playing.
    virtual QString transport() const = 0;
    /// Bytes of video received so far.
    virtual qint64 received() const = 0;

signals:
    /// Not playing yet, and what has to be done for it.
    void waiting(const QString &hint);
    void playing();
    void accessUnit(const corv::AccessUnit &au, qint64 timestampUs);
    /// The connection could not be made, was refused or ended (error empty: closed by the camera).
    void finished(const QString &error);
};

} // namespace corv
