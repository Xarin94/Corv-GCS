// ContactsController.h - GCS OPTIONS -> PEOPLE AND VEHICLES ("Contacts" QML singleton).
//
// The pictures of the FPV stream go through ObjectDetector on a thread of their own, the
// latest one each time: none waits. The foot of each box is a point of the picture, put on
// the ground as CAMERA GEOLOCATION does with a click (gimbal, zoom and position of the
// moment the picture was taken, elevation data), and ContactTracker keeps the contacts from
// a picture to the next. The 3D view draws them (GroundContacts).
// While it is on the stream runs behind any view (FpvController::setBackground).
#pragma once

#include "detect/ContactTracker.h"
#include "detect/ObjectDetector.h"
#include "detect/ScreenGraphics.h"
#include "scene/CameraLook.h"
#include "scene/VideoFrame.h"

#include <QObject>
#include <QQmlEngine>
#include <QThread>
#include <QTimer>
#include <atomic>
#include <optional>

namespace corv {

class FpvController;

/// On the detection thread.
class DetectWorker : public QObject
{
    Q_OBJECT
public:
    static constexpr int kRestMs = 150, kMaxRestMs = 2000;
    explicit DetectWorker(QObject *parent = nullptr);
    /// The least pause between two analyses. Any thread.
    void setRest(int ms) { m_restMs = ms; }
    int rest() const { return m_restMs; }

public slots:
    void start(const QString &folder);
    void stop();

signals:
    void ready(const QString &description);
    void failed(const QString &error);
    void analysed(corv::VideoFramePtr frame, const std::vector<corv::Detection> &found, int ms);

private:
    void next();

    ObjectDetector m_detector;
    std::atomic<int> m_restMs{kRestMs};
    QTimer *m_timer;
    quint64 m_serial = 0;
};

class ContactsController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Contacts)
    QML_SINGLETON
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    /// What it is doing, or what is missing
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    /// Kept now, in sight or not
    Q_PROPERTY(int people READ people NOTIFY statusChanged)
    Q_PROPERTY(int vehicles READ vehicles NOTIFY statusChanged)
public:
    ContactsController(FpvController *fpv, QObject *parent);
    ~ContactsController() override;
    static ContactsController *s_instance;
    static ContactsController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    bool available() const { return ObjectDetector::available(); }
    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    QString status() const { return m_status; }
    int people() const { return m_people; }
    int vehicles() const { return m_vehicles; }
    Q_INVOKABLE void clear();
    /// Visual / debug-server test hook: publishes synthetic ground contacts directly.
    Q_INVOKABLE void setTestContacts(const QVariantList &items);

    /// Where an object of this box touches the ground, in the picture: the foot of the box seen
    /// level, its middle seen from straight above.
    static double footOf(const Detection &box, double depressionDeg);

signals:
    void changed();
    void statusChanged();

private:
    void apply();
    void onAnalysed(const VideoFramePtr &frame, const std::vector<Detection> &found, int ms);
    void publish(std::int64_t seen);
    void tick();
    /// The interface comes first: longer pauses while it does not keep its pace.
    void giveWay();
    void setStatus(const QString &text);

    FpvController *m_fpv;
    QThread m_thread;
    DetectWorker *m_worker;
    ContactTracker m_tracker;
    ScreenGraphics m_graphics;        // figures and buttons of the controller, on the picture
    double m_aspect = 0;              // of the last picture
    QTimer m_tick;
    bool m_enabled = false;
    QString m_network, m_error, m_why, m_status;
    int m_people = 0, m_vehicles = 0;
    bool m_gimbal = false;            // of the last picture
    std::optional<CameraLook> m_look; // of the last picture
    long long m_frames = 0;           // drawn by the interface, at the last tick
    double m_framesAtBest = 0;        // in a tick, fading: the pace it can keep
    int m_analyses = 0;               // since the last tick
    std::int64_t m_lastMs = 0;        // wall clock of the last analysis
};

} // namespace corv
