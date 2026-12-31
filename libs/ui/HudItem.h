// HudItem.h - flight instruments drawn over the 3D view (port of js/hud/HUDRenderer.js).
//
// Conformal symbology for a 60 degree vertical field of view: pitch ladder
// and horizon, flight path marker (air-relative, AoA/SSA), ground-track
// diamond, boresight, heading tape with track diamond and nav bug, bank scale
// with sky pointer and slip/skid, speed and altitude tapes, VSI, flight mode
// annunciator, navigation compass and the message list.
//
// Colours follow FAA AC 25-11B (tables 5-1 and 5-2) and the Airbus PFD: scales
// green, present values white, targets and guidance cyan, ground tan; amber
// and red are left to alerts. Disarmed, the symbology is a steady grey; over
// the light-theme schematic view it is dark.
//
// The guide's rule for the HUD cost ("HUD, strumenti e grafici"): a
// QQuickPaintedItem paints in software and uploads a texture, so the HUD is
// not one full-window canvas but a set of instruments, each an item of its
// own size (HudInstruments.h), repainted only when what it shows moves by at
// least a pixel. What only moves is moved by the scene graph: the ladder and
// the sky pointer are painted once and rotated with the roll, the markers are
// translated. HudItem computes the frame once (pose from PoseSmoother at frame
// rate, the 1.8.5 fix; the rest from the latest VehicleState snapshot) and
// hands it to every instrument.
//
// cpuMs / cpuMsMax: the instruments' paint time per frame, mean and worst over
// the last second (the 2 ms ceiling of phase 4); also in the debug log.
#pragma once

#include "vehicle/PoseSmoother.h"
#include "vehicle/VehicleState.h"

#include <QColor>
#include <QElapsedTimer>
#include <QQuickItem>
#include <atomic>
#include <memory>
#include <optional>
#include <vector>

namespace corv {

class VehicleHub;
class HudInstrument;
class HudMessages;

/// What every instrument draws from, computed once per frame on the GUI thread.
struct HudFrame {
    std::shared_ptr<const VehicleState> s;
    Pose pose;
    QColor color;                  // scales and symbols: green armed, grey disarmed
    QColor target;                 // what the autopilot flies to (cyan)
    bool armed = false;
    double nowMs = 0;              // wall clock of the frame
    double W = 0, H = 0;           // HUD size
    double leftInset = 18;         // Unobstructed flight corridor left margin (clears CAS / left drawers)
    double rightInset = 20;        // Unobstructed flight corridor right margin (clears telemetry rail)
    double topInset = 0;           // Top margin clearing floating spatial chrome (Dynamic Island)
    double bottomLeft = 0;         // the compass stays right of this
    double bottomInset = 0;        // free height under the compass
    bool tapesOn = true;           // the speed and altitude tapes (off in the simplified interface)
    double maxAgl = -1;            // the height that may be flown here, m above the ground (-1: no limit)
    bool maxFirm = true;           // ... set by a prohibition, not by a conditional zone
    std::optional<LatLon> gcsTarget;   // GCS OPTIONS -> TARGET
    int altReference = 0;          // altref::Mode of the altitude tape
    std::optional<double> ground;  // terrain under the vehicle, m MSL
    bool onEllipsoid = false;      // the vehicle's own heights are above the ellipsoid
    double altShift = 0;           // from MSL to that reference, m
    double missionSpeed = -1;      // of the mission on the vehicle, m/s (-1: not known)
    double pxPerDeg = 12, pxPerRad = 12 * 57.29577951308232;
    bool pitchLocked = false;
    double pitchShift = 0;         // ladder shift reference (0 in horizon lock)
    bool navFresh = false;         // NAV_CONTROLLER_OUTPUT younger than 3 s
    double cageX = 0, cageY = 0;
    double projectAngle(double rad) const;
};

class HudItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(double fovDeg READ fovDeg WRITE setFovDeg NOTIFY fovDegChanged)
    Q_PROPERTY(bool pitchLocked READ pitchLocked WRITE setPitchLocked NOTIFY pitchLockedChanged)
    Q_PROPERTY(double smoothing READ smoothing WRITE setSmoothing NOTIFY smoothingChanged)
    /// Lateral insets of the unobstructed primary flight corridor (left drawers / CAS, right telemetry cards)
    Q_PROPERTY(double leftInset READ leftInset WRITE setLeftInset NOTIFY leftInsetChanged)
    Q_PROPERTY(double rightInset READ rightInset WRITE setRightInset NOTIFY rightInsetChanged)
    Q_PROPERTY(double topInset READ topInset WRITE setTopInset NOTIFY topInsetChanged)
    /// Where the message list stands: its left edge, and the height kept free under it at the bottom
    /// (the flight view keeps it over the mini-map, following the map when a left drawer opens)
    Q_PROPERTY(double messagesLeft READ messagesLeft WRITE setMessagesLeft NOTIFY messagesLeftChanged)
    Q_PROPERTY(double messagesBottom READ messagesBottom WRITE setMessagesBottom NOTIFY messagesBottomChanged)
    /// Room of the navigation compass, bottom centre: nothing of it left of bottomLeft, bottomInset free under it
    Q_PROPERTY(double bottomLeft READ bottomLeft WRITE setBottomLeft NOTIFY bottomLeftChanged)
    Q_PROPERTY(double bottomInset READ bottomInset WRITE setBottomInset NOTIFY bottomInsetChanged)
    /// Draw the speed and altitude tapes
    Q_PROPERTY(bool tapesEnabled READ tapesEnabled WRITE setTapesEnabled NOTIFY tapesEnabledChanged)
    /// The height limit marked on the altitude tape and the mission's speed on the speed tape (-1: none)
    Q_PROPERTY(double maxAgl MEMBER m_maxAgl NOTIFY limitsChanged)
    Q_PROPERTY(bool maxFirm MEMBER m_maxFirm NOTIFY limitsChanged)
    Q_PROPERTY(double missionSpeed MEMBER m_missionSpeed NOTIFY limitsChanged)
    /// What the altitude tape is measured from (AltRef.mode), and whether the vehicle flies on ellipsoid heights
    Q_PROPERTY(int altReference MEMBER m_altReference NOTIFY limitsChanged)
    Q_PROPERTY(bool onEllipsoid MEMBER m_onEllipsoid NOTIFY limitsChanged)
    /// The target set in GCS OPTIONS, for the compass
    Q_PROPERTY(bool targetActive MEMBER m_targetActive NOTIFY limitsChanged)
    Q_PROPERTY(double targetLat MEMBER m_targetLat NOTIFY limitsChanged)
    Q_PROPERTY(double targetLon MEMBER m_targetLon NOTIFY limitsChanged)
    /// Where the mode line ends, HUD y: what else comes up at the top centre goes under it
    Q_PROPERTY(double modeLineBottom READ modeLineBottom NOTIFY modeLineBottomChanged)
    /// Both tapes have room and are drawn: speed and altitude need no other place on the screen
    Q_PROPERTY(bool tapesShown READ tapesShown NOTIFY tapesShownChanged)
    /// Light-theme schematic view underneath: the symbology turns dark
    Q_PROPERTY(bool lightScene READ lightScene WRITE setLightScene NOTIFY lightSceneChanged)
    Q_PROPERTY(double cpuMs READ cpuMs NOTIFY statsChanged)
    Q_PROPERTY(double cpuMsMax READ cpuMsMax NOTIFY statsChanged)
    Q_PROPERTY(int repaintsPerSecond READ repaintsPerSecond NOTIFY statsChanged)
public:
    explicit HudItem(QQuickItem *parent = nullptr);
    ~HudItem() override;

    static void setHub(VehicleHub *hub);

    double fovDeg() const { return m_fovDeg; }
    void setFovDeg(double v);
    bool pitchLocked() const { return m_pitchLocked; }
    void setPitchLocked(bool v);
    double smoothing() const { return m_tau; }
    void setSmoothing(double v);
    double leftInset() const { return m_leftInset; }
    void setLeftInset(double v);
    double rightInset() const { return m_rightInset; }
    void setRightInset(double v);
    double topInset() const { return m_topInset; }
    void setTopInset(double v);
    double messagesLeft() const { return m_messagesLeft; }
    void setMessagesLeft(double v);
    double messagesBottom() const { return m_messagesBottom; }
    void setMessagesBottom(double v);
    double bottomLeft() const { return m_bottomLeft; }
    void setBottomLeft(double v);
    double bottomInset() const { return m_bottomInset; }
    void setBottomInset(double v);
    bool tapesEnabled() const { return m_tapesEnabled; }
    void setTapesEnabled(bool v);
    double modeLineBottom() const { return m_modeLineBottom; }
    bool tapesShown() const { return m_tapesShown; }
    bool lightScene() const { return m_lightScene; }
    void setLightScene(bool v);
    double cpuMs() const { return m_cpuMs; }
    double cpuMsMax() const { return m_cpuMsMax; }
    int repaintsPerSecond() const { return m_repaintsPerSecond; }

    /// A line in the message list (over the mini-map), as pushHudMessage().
    Q_INVOKABLE void pushMessage(const QString &text, const QString &level = QStringLiteral("info"));

    /// Instruments report their paint time here (render thread).
    void addPaintTime(qint64 ns)
    {
        m_paintNs.fetch_add(ns, std::memory_order_relaxed);
        m_paints.fetch_add(1, std::memory_order_relaxed);
    }

signals:
    void fovDegChanged();
    void pitchLockedChanged();
    void smoothingChanged();
    void leftInsetChanged();
    void rightInsetChanged();
    void topInsetChanged();
    void messagesLeftChanged();
    void messagesBottomChanged();
    void bottomLeftChanged();
    void bottomInsetChanged();
    void tapesEnabledChanged();
    void limitsChanged();
    void tapesShownChanged();
    void modeLineBottomChanged();
    void lightSceneChanged();
    void statsChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &value) override;

private:
    /// The HUD for a frame shown at nowMs (wall clock).
    void frame(double nowMs);
    void takeStats();

    static VehicleHub *s_hub;
    PoseSmoother m_smoother;
    double m_fovDeg = 60;
    bool m_pitchLocked = false;
    double m_tau = 0.075;
    double m_leftInset = 18;
    double m_rightInset = 20;
    double m_topInset = 0;
    double m_messagesLeft = 0;
    double m_messagesBottom = 60;
    bool m_lightScene = false;
    double m_bottomLeft = 0;
    double m_bottomInset = 0;
    bool m_tapesEnabled = true;
    double m_maxAgl = -1;
    bool m_maxFirm = true;
    double m_missionSpeed = -1;
    int m_altReference = 0;
    bool m_onEllipsoid = false;
    bool m_targetActive = false;
    double m_targetLat = 0, m_targetLon = 0;
    bool m_tapesShown = true;
    double m_modeLineBottom = 40;
    bool m_prevArmed = false;
    int m_prevSystemId = -1;
    QElapsedTimer m_clock;

    // The roll frame: an empty item at the HUD centre rotated with -roll; the
    // ladder and the sky pointer live in it, clipped below the heading tape
    QQuickItem *m_ladderClip = nullptr;
    QQuickItem *m_rollFrame = nullptr;
    QQuickItem *m_speedClip = nullptr;
    QQuickItem *m_altClip = nullptr;
    std::vector<HudInstrument *> m_instruments;
    HudMessages *m_messages = nullptr;
    QMetaObject::Connection m_frameConn;

    // Paint time accounting: per frame from the render thread, rolled up here once a second
    std::atomic<qint64> m_paintNs{0};
    std::atomic<int> m_paints{0};
    QElapsedTimer m_statClock;
    double m_frameSumMs = 0, m_frameMaxMs = 0;
    int m_frames = 0, m_repaints = 0;
    double m_cpuMs = 0, m_cpuMsMax = 0;
    int m_repaintsPerSecond = 0;
    int m_logCountdown = 5;   // first line 5 s after start, then every 30 s
};

} // namespace corv
