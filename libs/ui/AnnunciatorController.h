// AnnunciatorController.h - vehicle health annunciators, the CAS strip
// ("Annunciators" QML singleton): the port of js/ui/AnnunciatorPanel.js.
//
// Grades the conditions Mission Planner flags on its HUD and shows them as
// flashing glyphs in the column inboard of the airspeed tape:
//
//   WARNING (red, from the top)   faults and interference that threaten the
//                                 flight: failsafe, EKF, vibration, IMU /
//                                 compass / baro / GPS health, GPS jamming /
//                                 spoofing / glitch, RC loss, motor, battery,
//                                 fence, link loss.
//   CAUTION (amber, from the bottom, above the mini-map) degraded but not yet
//                                 dangerous: calibrations, pre-arm, HDOP, 2D
//                                 fix, terrain, logging, LiDAR, optical flow,
//                                 proximity, weak link, low battery.
//
// Sources: SYS_STATUS sensor bits, HEARTBEAT system_status, EKF_STATUS_REPORT,
// VIBRATION, GPS_RAW_INT, GNSS_INTEGRITY, MAG_CAL_*, RADIO_STATUS (all read from
// the vehicle snapshot) plus STATUSTEXT matches, held 10 s because they are
// events. In the demo flight a random annunciator lights for a few seconds at a
// time. A click silences one until the next connection; silencing a warning
// also silences its caution twin, not the other way round. 10 Hz, GUI thread.
//
// PROXIMITY (yellow) is not a fault: a rangefinder or a proximity sensor has something in
// reach (Proximity.h), and the card tells each direction and its distance as they come. A
// click hides the directions in reach now, each until it is out of reach.
//
// The cards of the battery, the EKF, the GPS and the link carry the figure and, in QML
// (AnnunciatorCard), the buttons to act on it: there is no second message for them elsewhere.
#pragma once

#include "gpu/FrameTicker.h"
#include "vehicle/Proximity.h"

#include <QAbstractListModel>
#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QSet>
#include <QTimer>
#include <QVariantList>
#include <map>

namespace corv {

class VehicleHub;
struct VehicleState;

/// The cards lit, one row each: a value that changes updates its card, it does not make a new
/// one (its flashing, its tooltip and a button being pressed would start over).
class AnnunciatorModel : public QAbstractListModel
{
    Q_OBJECT
public:
    using QAbstractListModel::QAbstractListModel;
    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(m_items.size()); }
    QVariant data(const QModelIndex &index, int) const override { return m_items.value(index.row()); }
    QHash<int, QByteArray> roleNames() const override { return {{Qt::UserRole, "modelData"}}; }
    void sync(const QVariantList &list);

private:
    QVariantList m_items;
};

class AnnunciatorController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Annunciators)
    QML_SINGLETON
    Q_PROPERTY(QVariantList warnings READ warnings NOTIFY listChanged)
    Q_PROPERTY(QVariantList cautions READ cautions NOTIFY listChanged)
    Q_PROPERTY(QAbstractItemModel *warningModel READ warningModel CONSTANT)
    Q_PROPERTY(QAbstractItemModel *cautionModel READ cautionModel CONSTANT)

public:
    AnnunciatorController(VehicleHub *hub, QObject *parent);
    static AnnunciatorController *s_instance;
    static AnnunciatorController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    QVariantList warnings() const { return m_warnings; }
    QVariantList cautions() const { return m_cautions; }
    QAbstractItemModel *warningModel() { return &m_warningModel; }
    QAbstractItemModel *cautionModel() { return &m_cautionModel; }

    /// What a card shows under its name.
    enum class Value { None, Link, Gps, Hdop, Battery, Ekf, Near };

    /// Click: off until the next connection ("near": until what is in reach now is not).
    Q_INVOKABLE void silence(const QString &id);
    /// The parts of a glyph for SvgIcon (24 × 24).
    Q_INVOKABLE QVariantList glyph(const QString &icon) const;

    void update();

signals:
    void listChanged();

private:
    QSet<QString> evaluate(std::int64_t now);
    void stepDemo(std::int64_t now);
    void stepNear(const VehicleState &s, std::int64_t now);
    QString valueText(Value kind, const VehicleState &s) const;
    void onStatusText(const QString &text);

    VehicleHub *m_hub;
    PacedTimer m_timer;   // on the 3D view's frames while it paces them (RENDER FPS CAP)
    QHash<QString, std::int64_t> m_timed;   // STATUSTEXT holds: id -> expiry
    QSet<QString> m_silenced;
    std::int64_t m_lastClipSum = -1, m_lastClipChange = 0;
    struct Near {
        ProximityReading reading;
        std::int64_t seen = 0;
    };
    std::map<int, Near> m_near;     // by direction; held kNearHoldMs
    QSet<int> m_nearHidden;         // clicked away, still in reach
    QSet<QString> m_loggedOn;
    QString m_demoId;
    std::int64_t m_demoUntil = 0, m_demoNextAt = 0;
    QVariantList m_warnings, m_cautions;
    AnnunciatorModel m_warningModel, m_cautionModel;
};

} // namespace corv
