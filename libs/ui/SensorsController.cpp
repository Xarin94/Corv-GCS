#include "ui/SensorsController.h"

#include "core/Clock.h"
#include "core/Settings.h"
#include "link/MessageBus.h"
#include "vehicle/CommandSender.h"
#include "vehicle/Ecosystem.h"
#include "vehicle/VehicleHub.h"
#include "vehicle/VehicleState.h"

#include <QVariantMap>

using namespace Qt::StringLiterals;

namespace corv {

SensorsController *SensorsController::s_instance = nullptr;

namespace {
const char *const kEnabledKey = "sensors-enabled";
constexpr std::size_t kTrace = 240;        // a minute
constexpr int kArduPilot = 3;              // MAV_AUTOPILOT_ARDUPILOTMEGA
constexpr double kListenMs = 4000;         // what comes by itself is heard by then
constexpr double kAskHz = 2;

// What ArduPilot can be asked for; it refuses those its firmware or its hardware has not
const uint32_t kAsk[] = {MAVLINK_MSG_ID_RAW_IMU, MAVLINK_MSG_ID_SCALED_IMU2, MAVLINK_MSG_ID_SCALED_IMU3, MAVLINK_MSG_ID_SCALED_PRESSURE,
                         MAVLINK_MSG_ID_SCALED_PRESSURE2, MAVLINK_MSG_ID_SCALED_PRESSURE3, MAVLINK_MSG_ID_AIRSPEED, MAVLINK_MSG_ID_VIBRATION,
                         MAVLINK_MSG_ID_GPS_RAW_INT, MAVLINK_MSG_ID_GPS2_RAW, MAVLINK_MSG_ID_DISTANCE_SENSOR, MAVLINK_MSG_ID_RANGEFINDER,
                         MAVLINK_MSG_ID_OPTICAL_FLOW, MAVLINK_MSG_ID_WIND, MAVLINK_MSG_ID_HYGROMETER_SENSOR, MAVLINK_MSG_ID_WATER_DEPTH,
                         MAVLINK_MSG_ID_BATTERY_STATUS, MAVLINK_MSG_ID_POWER_STATUS, MAVLINK_MSG_ID_HWSTATUS, MAVLINK_MSG_ID_GENERATOR_STATUS,
                         MAVLINK_MSG_ID_RPM, MAVLINK_MSG_ID_EFI_STATUS, MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4, MAVLINK_MSG_ID_ESC_TELEMETRY_5_TO_8,
                         MAVLINK_MSG_ID_SYS_STATUS, MAVLINK_MSG_ID_MCU_STATUS, MAVLINK_MSG_ID_MEMINFO};
} // namespace

SensorsController::SensorsController(MessageBus *bus, CommandSender *cmd, VehicleHub *hub, QObject *parent) : QObject(parent), m_cmd(cmd), m_hub(hub)
{
    s_instance = this;
    m_enabled = Settings::instance().value(QLatin1String(kEnabledKey)).toString() == "1"_L1;
    for (const uint32_t id : SensorReadings::messages())
        bus->subscribe(id, this, [this](const MavMessage &m) { m_readings[m.sysid()].ingest(m.msg, monoMs()); });
    connect(hub, &VehicleHub::selectedVehicleChanged, this, [this](int) {
        giveBack();
        m_traces.clear();
        tick();
    }, Qt::QueuedConnection);
    m_timer.setInterval(250);
    connect(&m_timer, &QTimer::timeout, this, &SensorsController::tick);
    m_timer.start();
}

void SensorsController::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    Settings::instance().setValue(QLatin1String(kEnabledKey), on ? u"1"_s : u"0"_s);
    tick();
    emit enabledChanged();
}

void SensorsController::setShown(bool on)
{
    if (on == m_shown) return;
    m_shown = on;
    emit shownChanged();
}

void SensorsController::reset()
{
    m_readings.clear();
    m_traces.clear();
    m_asked.clear();
    m_askDone = false;
    m_openAt = -1;
    tick();
}

SensorReadings &SensorsController::readings() { return m_readings[m_hub->snapshot()->systemId]; }

void SensorsController::giveBack()
{
    for (const uint32_t id : std::as_const(m_asked)) m_cmd->resetMessageIntervalFor(m_askedSys, m_askedComp, id);
    m_asked.clear();
    m_askDone = false;
    m_openAt = -1;
}

void SensorsController::manageRates(double now)
{
    const auto s = m_hub->snapshot();
    const bool ardupilot = s->connected && s->mode != "REPLAY"_L1 && s->autopilotType == kArduPilot && wallMs() - s->lastHeartbeatTime < 3000;
    if (!ardupilot) return;
    if (!m_enabled) {
        giveBack();
        return;
    }
    if (m_askDone) return;
    if (m_openAt < 0) m_openAt = now;
    if (now - m_openAt < kListenMs) return;
    m_askDone = true;
    m_askedSys = s->systemId;
    m_askedComp = s->componentId;
    for (const uint32_t id : kAsk) {
        if (readings().heard(id, now)) continue;
        m_asked << id;
        m_cmd->setMessageIntervalFor(m_askedSys, m_askedComp, id, kAskHz);
    }
}

void SensorsController::tick()
{
    const double now = monoMs();
    manageRates(now);
    const auto s = m_hub->snapshot();
    const QList<SensorReadings::Card> cards = readings().cards(now, {s->mode == "REPLAY"_L1, ecosystemOf(*s).smoothedVibration});
    const bool open = m_enabled && m_shown;
    QVariantList out;
    for (const SensorReadings::Card &c : cards) {
        QVariantList rows, line;
        if (c.figure) {
            std::deque<double> &trace = m_traces[c.title + c.figureName];
            trace.push_back(*c.figure);
            if (trace.size() > kTrace) trace.pop_front();
            if (open)
                for (const double v : trace) line << v;
        }
        if (!open) continue;
        for (const SensorReadings::Row &r : c.rows) rows << QVariantMap{{u"k"_s, r.name}, {u"v"_s, r.value}, {u"unit"_s, r.unit}, {u"status"_s, r.status}};
        out << QVariantMap{{u"title"_s, c.title}, {u"note"_s, c.note}, {u"rows"_s, rows}, {u"traceName"_s, c.figureName}, {u"trace"_s, line}};
    }
    if (!open) return;
    m_cards = out;
    emit cardsChanged();
}

} // namespace corv
