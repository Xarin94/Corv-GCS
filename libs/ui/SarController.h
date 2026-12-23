// SarController.h - SAR SURVEY (QML singleton "Sar"): the ground the camera has shown well
// enough is marked on the terrain with green bands, so that a search leaves no gap and goes
// over nothing twice.
//
// SYS CONFIG -> SAR SURVEY switches it on and sets the ground resolution asked for, in cm a
// pixel, and the width of the picture being looked at (with the FPV stream on, the stream's).
// Where the camera looks and how wide it sees is what FRAME PREVIEW uses: the gimbal of a
// vehicle that sends its attitude, else the fixed camera of CAMERA GEOLOCATION. Five times a
// second SarCoverage works out, off the GUI thread, the resolution of every cell of ground in the
// picture; the cells that reach the minimum go to the 3D view (sarOverlay). It keeps the best
// resolution each cell was seen at: another minimum repaints the map, no flight needed.
//
// The map lasts until RESET MAP on the flight screen, through a lost link, another vehicle or
// the switch going off and on; not through a restart of the program. GUI thread.
#pragma once

#include "video/SarCoverage.h"

#include <QFutureWatcher>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <memory>
#include <vector>

namespace corv {

class FramePreviewController;
class VehicleHub;

class SarController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Sar)
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY settingsChanged)
    /// Ground resolution a place must be seen at, or finer, to count as checked, cm a pixel
    Q_PROPERTY(double resolution READ resolution WRITE setResolution NOTIFY settingsChanged)
    /// Width of the picture when the FPV stream does not tell, pixels
    Q_PROPERTY(int pictureWidth READ pictureWidth WRITE setPictureWidth NOTIFY settingsChanged)
    /// The strip of the flight screen: accum | hold, what it is doing, the ground checked
    Q_PROPERTY(QString stripState READ stripState NOTIFY statusChanged)
    Q_PROPERTY(QString stripLabel READ stripLabel NOTIFY statusChanged)
    Q_PROPERTY(QString stripCount READ stripCount NOTIFY statusChanged)
    /// For SYS CONFIG: the camera in use and what it resolves now
    Q_PROPERTY(QString cameraText READ cameraText NOTIFY statusChanged)
    Q_PROPERTY(double checkedM2 READ checkedM2 NOTIFY statusChanged)

public:
    SarController(VehicleHub *hub, FramePreviewController *preview, QObject *parent);
    ~SarController() override;
    static SarController *s_instance;
    static SarController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    static constexpr double kMinCm = 0.5, kMaxCm = 100, kDefaultCm = 10;
    static constexpr int kMinWidth = 160, kMaxWidth = 20000, kDefaultWidth = 1920;

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    double resolution() const { return m_cm; }
    void setResolution(double cm);
    int pictureWidth() const { return m_width; }
    void setPictureWidth(int px);
    QString stripState() const { return m_state; }
    QString stripLabel() const { return m_label; }
    QString stripCount() const { return m_count; }
    QString cameraText() const { return m_camera; }
    double checkedM2() const { return m_checked; }

    /// RESET MAP: asks, then forgets what was checked.
    Q_INVOKABLE void resetMap();
    /// ... without asking.
    Q_INVOKABLE void clear();
    /// The best resolution a point was seen at, cm a pixel; -1: never seen (tests).
    Q_INVOKABLE double seenAt(double lat, double lon);

signals:
    void settingsChanged();
    void statusChanged();

private:
    struct Job;
    struct Done;
    void tick();
    void start(std::unique_ptr<Job> job);
    void finished();
    void hold(const QString &why);
    void show(const QString &state, const QString &label);
    void save() const;

    VehicleHub *m_hub;
    FramePreviewController *m_preview;
    bool m_enabled = false;
    double m_cm = kDefaultCm;
    int m_width = kDefaultWidth;
    std::shared_ptr<SarCoverage> m_map;     // of the job while one runs
    QFutureWatcher<std::shared_ptr<Done>> m_job;
    bool m_busy = false;                    // from start() to finished(): no result is ever skipped
    bool m_repaint = false;                 // every tile again: another minimum
    bool m_anchored = false;
    qint64 m_restUntil = 0;                 // a quarter of a core at most, whatever the view
    QTimer m_tick;
    QString m_state = QStringLiteral("hold"), m_label, m_count, m_camera;
    double m_checked = 0;
};

} // namespace corv
