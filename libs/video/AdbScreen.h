// AdbScreen.h - the live view of a DJI controller over the USB cable: its screen,
// which the controller itself encodes in H.264 (`adb exec-out screenrecord`).
//
// The video of the radio link is closed to other programs, so this is the picture
// DJI Fly shows, with its buttons on it. Nothing is sent to DJI Fly or to the aircraft.
//
// screenrecord stops by itself after three minutes: before that a second one is
// started, which takes over at its first key frame, so that no picture is missed.
#pragma once

#include "video/VideoSource.h"

#include <QElapsedTimer>
#include <QRect>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <memory>

namespace corv {

/// Cuts an Annex B byte stream into NAL units. A unit is complete when the next one
/// begins, so a picture comes out one frame period after it was encoded.
class AnnexBSplitter
{
public:
    /// nal: without its start code; last: the next unit begins another picture.
    using Sink = std::function<void(const QByteArray &nal, bool last)>;
    void push(const QByteArray &bytes, const Sink &sink);

private:
    QByteArray m_buf;
    qsizetype m_scan = 0;
};

/// The camera's picture on DJI Fly's screen: under the status bar, as wide as the
/// screen in video (16:9) and between two bands in photo mode (4:3). aspect: the
/// picture's as the aircraft gives it, 0 not known. The whole screen on a screen
/// that is not the 16:10 of the RC Pro 2, where this was measured.
QRect djiFlyPicture(const QSize &screen, double aspect);

class AdbScreen : public VideoSource
{
    Q_OBJECT
public:
    static constexpr const char *kUrl = "dji-usb:screen";
    static constexpr int kLimitS = 180;        // the longest screenrecord of Android 11
    static constexpr int kRenewMs = 170000;

    explicit AdbScreen(QObject *parent = nullptr);
    ~AdbScreen() override;

    /// Tests: another program in place of adb, and an earlier change of recorder.
    void setCommand(const QString &program, const QStringList &arguments) { m_program = program; m_arguments = arguments; }
    void setRenewMs(int ms) { m_renew.setInterval(ms); }

    void start() override;
    void stop() override;
    VideoCodec codec() const override { return VideoCodec::H264; }
    QString transport() const override { return QStringLiteral("usb"); }
    qint64 received() const override { return m_received; }

private:
    struct Recorder;
    std::shared_ptr<Recorder> record();
    void onBytes(Recorder *r);
    void onPicture(Recorder *r, const AccessUnit &au);
    void onEnded(Recorder *r);
    void end(const QString &error);

    QString m_program;
    QStringList m_arguments;
    std::shared_ptr<Recorder> m_current, m_next;
    QTimer m_renew;
    QElapsedTimer m_clock;
    qint64 m_received = 0;
    bool m_closed = false;
};

} // namespace corv
