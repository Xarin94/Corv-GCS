// CameraGeoController.h - CAMERA GEOLOCATION (QML singleton "CamGeo"): a click on
// the FPV picture becomes a point on the ground, on the maps and in a list.
//
// The camera looks where the gimbal does, for a vehicle that sends its attitude
// (with the angle of view of FRAME PREVIEW); else it is fixed to the airframe (SYS
// CONFIG -> CAMERA GEOLOCATION: mount angles, angle of view, lens distortion). The
// video delay is of both. The frame on screen is
// matched with the vehicle's pose when it was taken (its arrival minus the delay,
// from a PoseHistory fed by every telemetry update), the ray through the clicked
// pixel is marched over the elevation data (or a flat ground at the home
// altitude) and the point is kept as a mark: "P1", "P2"... with its estimated
// error. Marks are saved (camera-marks) and drawn on the mini-map, in the 3D view
// and, projected back with the pose of each new frame, on the picture itself: a
// mark that stays on its object while the vehicle moves says the settings are right.
// GUI thread, except the pose history.
#pragma once

#include "scene/CameraLook.h"
#include "scene/VideoFrame.h"
#include "video/CameraGeo.h"
#include "vehicle/PoseHistory.h"

#include <QObject>
#include <QPointF>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <memory>
#include <vector>

namespace corv {

class VehicleHub;

class CameraGeoController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(CamGeo)
    QML_SINGLETON
    /// A click on the picture places a mark (SYS CONFIG -> CAMERA GEOLOCATION -> CLICK TO LOCATE).
    Q_PROPERTY(bool enabled READ enabled NOTIFY settingsChanged)
    /// [{id, label, lat, lon, alt, error, range, time, ground, latText, lonText, errorText, rangeText, timeText}], newest first
    Q_PROPERTY(QVariantList marks READ marks NOTIFY marksChanged)
    Q_PROPERTY(int count READ count NOTIFY marksChanged)
    Q_PROPERTY(int selectedId READ selectedId WRITE select NOTIFY marksChanged)
    /// The marks in the frame on screen: [{id, label, u, v, selected}], u and v 0..1 of the frame
    Q_PROPERTY(QVariantList overlay READ overlay NOTIFY overlayChanged)
    /// Width / height of the frame on screen, 0 without video
    Q_PROPERTY(double frameAspect READ frameAspect NOTIFY overlayChanged)
    /// The last fix or why there was none, for SYS CONFIG
    Q_PROPERTY(QString lastText READ lastText NOTIFY lastChanged)
    /// Samples a second in the pose history over the last 2 s, for SYS CONFIG
    Q_PROPERTY(double attitudeHz READ attitudeHz NOTIFY lastChanged)
    Q_PROPERTY(double positionHz READ positionHz NOTIFY lastChanged)

public:
    CameraGeoController(VehicleHub *hub, QObject *parent);
    ~CameraGeoController() override;
    static CameraGeoController *s_instance;
    static CameraGeoController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    /// SYS CONFIG -> CAMERA GEOLOCATION, read from camera-geo.
    struct Config {
        bool enabled = true;
        camgeo::CameraModel camera;
        double latencyMs = 150;
        double attitudeSigmaDeg = 1;
        double terrainSigmaM = 10;
        double maxRangeM = 5000;
        bool flatGround = false;   // a plane at the home altitude instead of the elevation data
    };
    static Config config();

    bool enabled() const { return m_cfg.enabled; }
    QVariantList marks() const;
    int count() const { return int(m_marks.size()); }
    int selectedId() const { return m_selected; }
    QVariantList overlay() const { return m_overlay; }
    double frameAspect() const { return m_frameAspect; }
    QString lastText() const { return m_lastText; }
    /// Where the camera was and looked when a frame was taken, for AR. Nullopt: *why says what is missing.
    std::optional<CameraLook> lookOf(const VideoFrame &f, QString *why = nullptr) const;
    /// When the frame was taken: its arrival less the video delay.
    qint64 takenMs(const VideoFrame &f) const;
    /// The ground at a point of a frame, u and v 0..1 from the top left (PEOPLE AND VEHICLES): on the
    /// elevation data, or flat at the home altitude where there is none. Nullopt: *why says why.
    std::optional<camgeo::Fix> groundAt(const VideoFrame &f, double u, double v, QString *why) const;
    /// Where a place is in a frame, 0..1 from the top left. Nullopt behind the camera, or not known.
    std::optional<QPointF> project(const VideoFrame &f, double lat, double lon, double alt) const;
    double attitudeHz() const { return m_attHz; }
    double positionHz() const { return m_posHz; }

    /// A click at (x, y) of a view of w x h showing the picture (cropped to cover it).
    Q_INVOKABLE bool locateView(double x, double y, double w, double h);
    /// A point of the frame on screen, u and v 0..1 from the top left. True: a mark was placed.
    Q_INVOKABLE bool locateFrame(double u, double v);
    /// Frame coordinates to the view's pixels (the crop of the picture).
    Q_INVOKABLE QPointF frameToView(double u, double v, double w, double h) const;
    Q_INVOKABLE void select(int id);
    Q_INVOKABLE void remove(int id);
    Q_INVOKABLE void clear();
    /// "lat, lon" of a mark to the clipboard.
    Q_INVOKABLE void copy(int id);
    /// The mark becomes GCS OPTIONS -> TARGET (distance and direction in the command bar).
    Q_INVOKABLE void setAsTarget(int id);

signals:
    void settingsChanged();
    void marksChanged();
    void overlayChanged();
    void lastChanged();

private:
    struct Mark {
        int id = 0;
        double lat = 0, lon = 0, alt = 0;
        double errorM = 0, range = 0;
        qint64 time = 0;            // wall ms of the frame
        bool flat = false;          // on the flat ground, not the elevation data
    };
    /// The camera of a frame: where it was and looked, and its lens.
    struct View {
        camgeo::CameraPose pose;
        camgeo::CameraModel camera;
    };
    struct Pending {
        View view;
        double u, v, aspect;
        qint64 frameMs;
        qint64 since;
    };

    void reload();
    /// Nullopt while the gimbal of a vehicle that has one is silent.
    std::optional<View> viewOf(const PoseHistory::Pose &p) const;
    std::optional<camgeo::Fix> solve(const View &view, double u, double v, double aspect, camgeo::Miss *miss, bool flat) const;
    void place(const camgeo::Fix &fix, qint64 frameMs, bool flat);
    void retryPending();
    void tick();
    void save() const;
    void load();
    void publish();
    void setLast(const QString &text);
    const Mark *find(int id) const;

    VehicleHub *m_hub;
    std::shared_ptr<PoseHistory> m_history;   // fed on the link thread
    Config m_cfg;
    std::vector<Mark> m_marks;    // oldest first
    int m_nextId = 1;
    int m_selected = 0;
    QVariantList m_overlay;
    double m_frameAspect = 0;
    quint64 m_frameSerial = 0;
    QString m_lastText;
    std::vector<Pending> m_pending;
    QTimer m_tick, m_retry, m_status;
    double m_attHz = 0, m_posHz = 0;
};

} // namespace corv
