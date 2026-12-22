// VehicleHub.h - owner of the multi-vehicle states (rule 2 of the guide: "lo stato si
// legge, non si interroga").
//
// Lives on the link thread next to LinkManager: every incoming message is
// demultiplexed by MAVLink sysid into its own StateMapper + VehicleState slot,
// sharing one SceneOrigin so switching the active vehicle never rebuilds 3D
// terrain chunks. When only one vehicle is present it is automatically selected
// as the primary vehicle by default.
//
// Publishes two lock-free/immutable snapshots:
//  - snapshot(): the currently selected (primary) VehicleState, read by HUD,
//    CommandBar, TelemetryRail, VehicleModel and SceneItem camera/ownship;
//  - fleetSnapshot(): every controlled vehicle with its assigned colour, pose
//    and continuous trail, read by MapItem, PlanMapItem and SceneItem.
// Setters are thread-safe: they are posted to the link thread.
#pragma once

#include "vehicle/DemoFlight.h"
#include "vehicle/SceneOrigin.h"
#include "vehicle/StateMapper.h"
#include "vehicle/VehicleState.h"

#include <QColor>
#include <QHash>
#include <QMutex>
#include <QObject>
#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <vector>

QT_FORWARD_DECLARE_CLASS(QTimer)

namespace corv {

class LinkManager;

class VehicleHub : public QObject
{
    Q_OBJECT
public:
    explicit VehicleHub(LinkManager *link, QObject *parent = nullptr);

    /// The latest state of the selected (primary) vehicle. Any thread; never null.
    std::shared_ptr<const VehicleState> snapshot() const;

    /// Immutable list of all controlled vehicles (sorted by sysid) with colour & trail. Any thread; never null.
    std::shared_ptr<const FleetSnapshot> fleetSnapshot() const;

    /// Currently selected primary vehicle sysid (or 1 before any vehicle is heard). Any thread.
    int selectedSystemId() const { return m_selectedAtomic.load(); }

    /// Select the active primary vehicle by MAVLink sysid. Thread-safe.
    void selectVehicle(int sysId);

    /// Clear recorded flight trails for all controlled vehicles. Thread-safe.
    void clearTrails();

    /// LOG REPLAY: the whole flight of each SYS ID in the log, drawn from the load on. A seek leaves
    /// them alone; leaving the REPLAY mode or clearTrails() drops them. Thread-safe.
    void setRecordedTrails(std::map<int, std::vector<TrailPoint>> trails);

    /// Palette color for a controlled vehicle slot index (never red, which is reserved for active trail & ADS-B).
    static QColor paletteColor(int slotIndex);

    /// Change the active state on the link thread (demo flight, FREEZE tests, ADS-B, settings). Publishes after.
    void mutate(std::function<void(VehicleState &)> fn);

    void setMode(const QString &mode);
    void setAdsbEnabled(bool on);
    /// SYS CONFIG -> BATTERY GAUGE: volts per cell empty and full, cell count (0 = automatic).
    void setBatteryGauge(double cellEmpty, double cellFull, int cells);
    /// SYS CONFIG -> ALTITUDE OFFSET: added to every altitude drawn (m), until it is set back to 0.
    void setAltitudeOffset(double metres);
    /// What a sub's depth is measured from: the water (else the ground) at a point. Before the first message.
    void setSurface(std::function<std::optional<double>(double lat, double lon)> fn);
    void setRelativeNav(const RelativeNav::Settings &s);
    /// SYS CONFIG -> RESET ESTIMATE: the relative position and the dead-reckoned track start again from zero.
    void resetRelativeNav();
    void resetTelemetry();
    /// A stream opened: its first valid position becomes the scene origin.
    void awaitSceneOriginFix();
    void setSceneOrigin(double lat, double lon);
    /// Start the demo flight (60 Hz on the link thread while LIVE and not connected).
    void startDemo(DemoFlight::TerrainFn terrain);

signals:
    void commandAck(int command, int result);
    void statusText(int severity, const QString &text);
    void lastHomeChanged(double lat, double lon);
    void connectionChanged(bool connected, const QString &type);
    /// A new vehicle sysid was discovered on a live link.
    void vehicleDiscovered(int sysId, int compId);
    /// The list of controlled vehicles (or their metadata) changed.
    void vehiclesChanged();
    /// The selected primary vehicle sysid changed.
    void selectedVehicleChanged(int sysId);
    /// After every publish (link thread). Cheap listeners only.
    void published();

private:
    struct LinkInfo {
        QString type;
        QString kind;
        double kbps = 0;
        qint64 lastStatsMs = 0;
    };

    struct VehicleSlot {
        int sysId = 1;
        QColor color;
        std::unique_ptr<StateMapper> mapper;
        VehicleState state;
        std::shared_ptr<std::vector<TrailPoint>> trail = std::make_shared<std::vector<TrailPoint>>();
        int trailVersion = 0;
        bool wasRelative = false;
    };

    struct RecordedTrail {
        std::shared_ptr<const std::vector<TrailPoint>> points;
        double shift = 0;   // m added to the logged altitudes, see alignRecordedTrail()
    };

    void onMessage(const MavMessage &m);
    std::shared_ptr<const std::vector<TrailPoint>> recordedTrail(int sysId, const VehicleState &s) const;
    void alignRecordedTrail(const MavMessage &m, const VehicleState &s);
    VehicleSlot *ensureVehicle(int sysId, int compId, int linkId, bool *created = nullptr);
    QColor pickNextColor() const;
    void updateFlightTimer(VehicleState &s, qint64 now);
    void sampleTrail(VehicleSlot &slot);
    void ensurePrimarySelection();
    VehicleState &activeState();
    void resetBaseVehicle();
    void clearVehicles();
    void allLinksGone();
    StateMapper::Hooks hooksFor(int sysId);
    void publish();
    template <typename F>
    void post(F &&f);

    LinkManager *m_link;
    SceneOrigin m_sharedOrigin;
    StateMapper m_baseMapper;   // used only when no vehicle slot exists yet (FREEZE tests)
    VehicleState m_baseState;
    std::map<int, VehicleSlot> m_vehicles;
    std::map<int, RecordedTrail> m_recorded;
    QHash<int, LinkInfo> m_openLinks;
    int m_selectedSysId = 0;
    std::atomic<int> m_selectedAtomic{1};

    // Shared settings applied to every existing and newly discovered vehicle
    QString m_mode = QStringLiteral("LIVE");
    bool m_adsbEnabled = true;
    double m_cellEmpty = StateMapper::kCellEmptyV;
    double m_cellFull = StateMapper::kCellFullV;
    int m_fixedCells = 0;
    double m_offsetAlt = 0;
    RelativeNav::Settings m_relNavSettings;
    std::function<std::optional<double>(double, double)> m_surfaceFn;
    std::vector<TrafficEntry> m_sharedTraffic;
    std::int64_t m_lastTrafficPurge = 0;

    mutable QMutex m_snapLock;
    std::shared_ptr<const VehicleState> m_snapshot;
    std::shared_ptr<const FleetSnapshot> m_fleetSnapshot;

    std::unique_ptr<DemoFlight> m_demo;
    QTimer *m_demoTimer = nullptr;
    qint64 m_demoLast = 0;
};

} // namespace corv
