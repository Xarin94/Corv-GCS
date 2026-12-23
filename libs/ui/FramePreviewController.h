// FramePreviewController.h - FRAME PREVIEW (QML singleton "FramePreview"): the edge
// of what the camera sees, drawn on the ground in the 3D view and on the mini-map.
//
// Where the camera points: the gimbal's attitude, for a vehicle that sends it, else the
// airframe's with the fixed mount of SYS CONFIG -> CAMERA GEOLOCATION. How wide it sees: the angles the vehicle reports
// (CAMERA_FOV_STATUS, zoom included), else those of its camera
// (Ecosystem::cameraHfovDeg) or of that page, narrowed by the zoom typed in. ArduPilot sends those angles (CAM1_HFOV, CAM1_VFOV) only when asked to: asked
// while the preview is on. The rays along the border of the picture are marched over the elevation data
// (camgeo::frameOutline) ten times a second and handed to the maps as a
// CameraFootprint. GUI thread.
#pragma once

#include "video/CameraGeo.h"

#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <optional>

namespace corv {

class CommandSender;
class VehicleHub;
struct VehicleState;

class FramePreviewController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(FramePreview)
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    /// Typed in, for a camera that does not report its angle of view
    Q_PROPERTY(double zoom READ zoom WRITE setZoom NOTIFY changed)
    /// The angles of view come from the vehicle
    Q_PROPERTY(bool reported READ reported NOTIFY viewChanged)
    Q_PROPERTY(double hfov READ hfov NOTIFY viewChanged)
    Q_PROPERTY(double vfov READ vfov NOTIFY viewChanged)
    /// "WIDE · 1.8×", empty when not known
    Q_PROPERTY(QString camera READ camera NOTIFY viewChanged)
    /// What is drawn, or why nothing is
    Q_PROPERTY(QString status READ status NOTIFY viewChanged)
public:
    struct View {
        double hfov = 0, vfov = 0;   // deg
        bool reported = false;
        QString camera;              // which one and its zoom, when the vehicle says so
    };

    FramePreviewController(VehicleHub *hub, CommandSender *cmd, QObject *parent);
    ~FramePreviewController() override;
    static FramePreviewController *s_instance;
    static FramePreviewController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    double zoom() const { return m_zoom; }
    void setZoom(double zoom);
    bool reported() const { return m_view.reported; }
    double hfov() const { return m_view.hfov; }
    double vfov() const { return m_view.vfov; }
    QString camera() const { return m_view.camera; }
    QString status() const { return m_status; }

    /// The camera's angles of view now, for the gimbal schematic too.
    View viewOf(const VehicleState &s) const;
    /// Where the camera is and looks now, and its lens: for SAR SURVEY too.
    struct Shot {
        camgeo::CameraPose pose;
        camgeo::CameraModel camera;
        double aspect = 16.0 / 9.0;
        bool gimbal = false;      // else fixed to the airframe (SYS CONFIG -> CAMERA GEOLOCATION)
    };
    std::optional<Shot> shotOf(const VehicleState &s, std::int64_t now, QString *why) const;
    /// SAR SURVEY needs the angle of view too, while the preview is off.
    void requestFov(const VehicleState &s) { if (!viewOf(s).reported) askForFov(s); }
    void releaseFov() { if (!m_enabled) giveBack(); }

signals:
    void changed();
    void viewChanged();

private:
    void tick();
    void askForFov(const VehicleState &s);
    void giveBack();
    void show(const View &view, const QString &status);

    VehicleHub *m_hub;
    CommandSender *m_cmd;
    int m_asked = 0;               // times on this link, to m_askedSys
    int m_askedSys = 0, m_askedComp = 1;
    std::int64_t m_askedAt = 0;
    bool m_enabled = false;
    double m_zoom = 1;
    View m_view;
    QString m_status;
    QTimer m_tick;
};

} // namespace corv
