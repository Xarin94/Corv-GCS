// FpvController.h - the FPV camera button and its view ("Fpv" QML singleton; port
// of FPVController.js).
//
// The button cycles three states: the stream full screen (CAMERA), the isolines, the
// route, the trajectory and the traffic over it from where the camera looks (AR), off. The stream itself is an FpvStream on the video
// thread; the source, address, port, path and frame rate are those of SETUP ->
// CAMERA (fpv-settings). With source "auto" it is the live stream of DJI Fly,
// the camera's picture alone, while the telemetry of its controller comes over the USB
// cable, the RTSP camera otherwise.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QTimer>

namespace corv {

class FpvStream;
class VehicleHub;

class FpvController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Fpv)
    QML_SINGLETON
    /// 0 off, 1 camera, 2 AR
    Q_PROPERTY(int mode READ mode NOTIFY changed)
    Q_PROPERTY(bool active READ active NOTIFY changed)
    Q_PROPERTY(bool connecting READ connecting NOTIFY changed)
    Q_PROPERTY(bool connected READ connected NOTIFY changed)
    /// What the button does next, for its tooltip
    Q_PROPERTY(QString tip READ tip NOTIFY changed)
    /// "1920×1080 · H264 · VAAPI" while streaming
    Q_PROPERTY(QString streamInfo READ streamInfo NOTIFY changed)
    /// The line in the middle of the view; empty after 4 s
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool statusError READ statusError NOTIFY statusChanged)
    /// The stream address the settings give
    Q_PROPERTY(QString url READ url NOTIFY urlChanged)
    /// "dji-live", "rtsp", "auto" or "dji-usb": the one chosen, or the standard one
    Q_PROPERTY(QString source READ sourceName NOTIFY urlChanged)
    Q_PROPERTY(bool available READ available CONSTANT)

public:
    FpvController(const VehicleHub *hub, QObject *parent);
    ~FpvController() override;
    static FpvController *s_instance;
    static FpvController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    int mode() const { return m_mode; }
    bool active() const { return m_mode != 0; }
    bool connecting() const { return m_connecting && !m_quiet; }
    bool connected() const { return m_connected; }
    QString tip() const;
    QString streamInfo() const { return m_info; }
    QString status() const { return m_status; }
    bool statusError() const { return m_statusError; }
    QString url() const;
    QString sourceName() const;
    /// Connecting, and what the pilot has to do for it; empty otherwise.
    QString hint() const { return m_connecting ? m_hint : QString(); }
    bool available() const;

    /// The FPV button of the flight screen's view tools.
    Q_INVOKABLE void click();
    Q_INVOKABLE void stop();
    /// PEOPLE AND VEHICLES is on: the stream runs behind any view, and is tried again when it ends.
    void setBackground(bool on);
    /// fpv-settings changed in SETUP -> CAMERA: a stream that is on, or being connected, starts again from there.
    void settingsChanged();

signals:
    void changed();
    void statusChanged();
    void urlChanged();

private:
    void start(bool quiet = false);
    /// keep: until the next one, not for 4 s
    void showStatus(const QString &text, bool error = false, bool keep = false);
    enum class Source { Rtsp, DjiLive, DjiScreen };
    Source source() const;
    int fps() const;
    double pictureAspect() const;
    void tellAspect();

    const VehicleHub *m_hub;
    QThread m_thread;
    FpvStream *m_stream;
    int m_mode = 0;
    bool m_connecting = false, m_connected = false;
    bool m_background = false;
    bool m_quiet = false;            // connecting for the background: nothing on screen about it
    QString m_info, m_status, m_hint;
    bool m_statusError = false;
    QTimer m_statusTimer, m_aspectTimer, m_retryTimer;
    double m_aspect = 0;
    QString m_startedUrl;            // what the stream was started with
    int m_startedFps = 0;
    int m_run = 0;                   // the signals of an earlier start are not this one's
};

} // namespace corv
