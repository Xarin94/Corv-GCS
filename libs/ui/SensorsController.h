// SensorsController.h - SENSORS bar ("Sensors" QML singleton): the readings of the
// vehicle's own sensors, in the place of the EKF STATUS bar on the left edge.
//
// One card per kind of sensor, only those the vehicle has (SensorReadings, which says
// what is read from which message), and under it the last minute of one figure, kept
// with the bar closed too. Four times a second.
//
// Opened on an ArduPilot link, it asks at 2 Hz for the messages that are not coming,
// once, and gives them back on close. With several vehicles each keeps its readings and the
// bar shows those of the selected one. GUI thread.
#pragma once

#include "vehicle/SensorReadings.h"

#include <QHash>
#include <QObject>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <deque>

namespace corv {

class CommandSender;
class MessageBus;
class VehicleHub;

class SensorsController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Sensors)
    QML_SINGLETON
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(bool shown READ shown WRITE setShown NOTIFY shownChanged)
    /// [{title, note, rows: [{k, v, unit, status}], trace: [numbers], traceName}]
    Q_PROPERTY(QVariantList cards READ cards NOTIFY cardsChanged)

public:
    SensorsController(MessageBus *bus, CommandSender *cmd, VehicleHub *hub, QObject *parent);
    static SensorsController *s_instance;
    static SensorsController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    bool enabled() const { return m_enabled; }
    void setEnabled(bool on);
    bool shown() const { return m_shown; }
    void setShown(bool on);
    QVariantList cards() const { return m_cards; }
    /// A new link is a new vehicle.
    void reset();

signals:
    void enabledChanged();
    void shownChanged();
    void cardsChanged();

private:
    void tick();
    void manageRates(double now);
    void giveBack();
    SensorReadings &readings();   // of the selected vehicle

    CommandSender *m_cmd;
    VehicleHub *m_hub;
    QHash<int, SensorReadings> m_readings;         // by system id
    bool m_enabled = false, m_shown = true;
    QVariantList m_cards;
    QHash<QString, std::deque<double>> m_traces;   // by card and figure
    QList<uint32_t> m_asked;                       // of m_askedSys
    int m_askedSys = 0, m_askedComp = 1;
    bool m_askDone = false;
    double m_openAt = -1;                          // open on this link since; -1: not open
    QTimer m_timer;
};

} // namespace corv
