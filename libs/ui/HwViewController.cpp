#include "ui/HwViewController.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Settings.h"
#include "link/LinkManager.h"
#include "link/MavFtp.h"
#include "link/MessageBus.h"
#include "vehicle/CommandSender.h"
#include "vehicle/FlightModes.h"
#include "vehicle/ParamMeta.h"
#include "vehicle/ParamStore.h"
#include "vehicle/VehicleHub.h"
#include "vehicle/VehicleState.h"

#include <QPointer>
#include <algorithm>

using namespace Qt::StringLiterals;

namespace corv {

HwViewController *HwViewController::s_instance = nullptr;

namespace {
constexpr int kArduPilot = 3;            // MAV_AUTOPILOT_ARDUPILOTMEGA
constexpr double kSettleMs = 12000;      // by then the traffic of the ports has been read twice
constexpr double kListenMs = 2500;       // what comes by itself is heard by then
constexpr double kRoundMs = 4000;        // between two reads of the counters
constexpr double kCanTurnMs = 9000;      // on each bus, when there are several: a node speaks every second
constexpr double kCanRenewMs = 2500;     // the vehicle stops forwarding after 5 s
constexpr int kGiveUp = 2;               // failures in a row: the firmware has not that file
const QString kUarts = u"@SYS/uarts.txt"_s;

// Asked for once a second where they do not come
const uint32_t kAsk[] = {MAVLINK_MSG_ID_SYS_STATUS, MAVLINK_MSG_ID_GPS_RAW_INT, MAVLINK_MSG_ID_GPS2_RAW, MAVLINK_MSG_ID_SCALED_IMU,
                         MAVLINK_MSG_ID_SCALED_IMU2, MAVLINK_MSG_ID_SCALED_IMU3, MAVLINK_MSG_ID_SCALED_PRESSURE, MAVLINK_MSG_ID_SCALED_PRESSURE2,
                         MAVLINK_MSG_ID_SCALED_PRESSURE3, MAVLINK_MSG_ID_DISTANCE_SENSOR, MAVLINK_MSG_ID_AIRSPEED, MAVLINK_MSG_ID_OPTICAL_FLOW,
                         MAVLINK_MSG_ID_BATTERY_STATUS, MAVLINK_MSG_ID_RPM, MAVLINK_MSG_ID_EFI_STATUS, MAVLINK_MSG_ID_GENERATOR_STATUS,
                         MAVLINK_MSG_ID_WINCH_STATUS, MAVLINK_MSG_ID_GIMBAL_DEVICE_ATTITUDE_STATUS, MAVLINK_MSG_ID_RC_CHANNELS,
                         MAVLINK_MSG_ID_SERVO_OUTPUT_RAW, MAVLINK_MSG_ID_RELAY_STATUS, MAVLINK_MSG_ID_POWER_STATUS, MAVLINK_MSG_ID_MCU_STATUS,
                         MAVLINK_MSG_ID_MEMINFO, MAVLINK_MSG_ID_ESC_TELEMETRY_1_TO_4};

QVariantMap box(const hw::Node &n)
{
    return {{u"id"_s, n.id}, {u"kind"_s, n.kind}, {u"title"_s, n.title}, {u"name"_s, n.name}, {u"detail"_s, n.detail},
            {u"state"_s, int(n.state)}, {u"why"_s, n.why}, {u"reading"_s, n.reading}};
}
QVariantList factsOf(const hw::Node &n)
{
    QVariantList out;
    for (const hw::Fact &f : n.facts) out << QVariantMap{{u"name"_s, f.name}, {u"value"_s, f.value}, {u"param"_s, f.param}};
    return out;
}
} // namespace

HwViewController::HwViewController(LinkManager *link, MessageBus *bus, CommandSender *cmd, ParamStore *params, VehicleHub *hub, QObject *parent)
    : QObject(parent), m_link(link), m_cmd(cmd), m_params(params), m_hub(hub)
{
    s_instance = this;
    m_ftp = std::make_unique<MavFtpClient>([this](const QByteArray &payload, int sys, int comp) {
        mavlink_message_t m;
        mavlink_msg_file_transfer_protocol_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, 0, uint8_t(sys), uint8_t(comp),
                                                reinterpret_cast<const uint8_t *>(payload.constData()));
        m_link->sendTo(uint8_t(sys), m);
    });
    bus->subscribe(MAVLINK_MSG_ID_FILE_TRANSFER_PROTOCOL, this, [this](const MavMessage &mm) {
        if (!m_ftp->busy() || mm.sysid() != m_sys) return;
        mavlink_file_transfer_protocol_t f;
        mavlink_msg_file_transfer_protocol_decode(&mm.msg, &f);
        m_ftp->onPacket(QByteArray(reinterpret_cast<const char *>(f.payload), int(sizeof f.payload)));
    });
    // Always: the version and the components are told once, or long before the page opens
    for (const uint32_t id : hw::Live::messages())
        bus->subscribe(id, this, [this](const MavMessage &m) { m_live[m.sysid()].ingest(m.msg, monoMs()); });
    bus->subscribe(MAVLINK_MSG_ID_COMMAND_ACK, this, [this](const MavMessage &m) {
        if (m_canBus < 0 || m.sysid() != m_sys || mavlink_msg_command_ack_get_command(&m.msg) != MAV_CMD_CAN_FORWARD) return;
        // Only a bus the vehicle does forward can be said to be silent
        QMap<int, double> &heard = m_live[m_sys].canHeard;
        if (mavlink_msg_command_ack_get_result(&m.msg) == MAV_RESULT_ACCEPTED) {
            if (!heard.contains(m_canBus)) heard[m_canBus] = monoMs();
        } else {
            heard.remove(m_canBus);
        }
    });
    // READ ALL has the file transfer for itself
    connect(params, &ParamStore::readChanged, this, [this] {
        if (m_params->reading() && m_ftp->busy()) m_ftp->cancel(u"reading the parameters"_s);
    });
    m_hideSilent = Settings::instance().value(u"hw-hide-silent"_s, u"1"_s).toString() != "0"_L1;
    connect(params, &ParamStore::changed, this, [this] { if (m_active) rebuild(); });
    connect(hub, &VehicleHub::selectedVehicleChanged, this, [this](int) {
        giveBack();
        m_signature.clear();
        setSelected({});
        if (m_active) tick();
    }, Qt::QueuedConnection);
    m_timer.setInterval(1000);
    connect(&m_timer, &QTimer::timeout, this, &HwViewController::tick);
}

HwViewController::~HwViewController() = default;

bool HwViewController::alive() const
{
    const auto s = m_hub->snapshot();
    return s->connected && s->mode != "REPLAY"_L1 && s->autopilotType == kArduPilot && wallMs() - s->lastHeartbeatTime < 5000;
}

void HwViewController::setActive(bool on)
{
    if (on == m_active) return;
    m_active = on;
    if (on) {
        m_timer.start();
        tick();
    } else {
        m_timer.stop();
        giveBack();
    }
    emit activeChanged();
}

void HwViewController::setSelected(const QString &id)
{
    if (id == m_selected) return;
    m_selected = id;
    emit selectedChanged();
    if (m_active) rebuild();
}

void HwViewController::reset()
{
    giveBack();
    m_live.clear();
    m_signature.clear();
    if (m_active) tick();
}

/// Leaves the vehicle as it was: rates, file transfer, CAN forwarding.
void HwViewController::giveBack()
{
    if (m_ftp->busy()) m_ftp->cancel(u"page closed"_s);
    stopCan();
    for (const uint32_t id : std::as_const(m_rates)) m_cmd->resetMessageIntervalFor(m_sys, m_comp, id);
    m_rates.clear();
    m_asked = false;
    m_openAt = -1;
    m_heard.clear();
    m_files.clear();
    m_nextRound = 0;
    m_readAt.clear();
    m_failed.clear();
    m_canCounts.clear();
    if (const auto it = m_live.find(m_sys); it != m_live.end()) {
        it->askedAt = -1;
        it->uarts.reset();
        it->cans.clear();
        it->can.clear();
        it->canHeard.clear();
    }
}

void HwViewController::setHideSilent(bool on)
{
    if (on == m_hideSilent) return;
    m_hideSilent = on;
    Settings::instance().setValue(u"hw-hide-silent"_s, on ? u"1"_s : u"0"_s);
    emit hideSilentChanged();
    if (m_active) rebuild();
}

bool HwViewController::armed() const { return m_hub->snapshot()->armed; }

/// What can be set of a box: the parameters it is described with, those of the port it is on, and the
/// others with its prefix.
void HwViewController::setSettings(const hw::Node *box, const hw::Node *port)
{
    QVariantList out;
    QSet<QString> seen;
    const auto section = [&](const QString &title, const QString &of, const QVariantList &rows) {
        if (!rows.isEmpty()) out << QVariantMap{{u"title"_s, title}, {u"port"_s, of}, {u"rows"_s, rows}};
    };
    const auto described = [&](const hw::Node &n) {
        QVariantList rows;
        for (const hw::Fact &f : n.facts) {
            if (f.param.isEmpty() || seen.contains(f.param) || !m_params->find(f.param)) continue;
            seen << f.param;
            rows << QVariantMap{{u"name"_s, f.param}, {u"label"_s, f.name}};
        }
        return rows;
    };
    const auto others = [&](const hw::Node &n) {
        QVariantList rows;
        for (const QString &g : n.groups)
            for (auto it = m_params->all().lower_bound(g); it != m_params->all().end() && it->first.startsWith(g); ++it) {
                if (seen.contains(it->first)) continue;
                seen << it->first;
                rows << QVariantMap{{u"name"_s, it->first}, {u"label"_s, QString()}};
            }
        return rows;
    };
    if (box) section(u"SETTINGS"_s, {}, described(*box));
    if (port) section(u"PORT"_s, port->title, described(*port));
    if (box) section(u"OTHER PARAMETERS"_s, {}, others(*box));
    if (port) section(u"OTHER PARAMETERS"_s, port->title, others(*port));
    if (out == m_settings) return;
    m_settings = out;
    emit settingsChanged();
}

void HwViewController::ask(double now)
{
    if (m_asked) return;
    if (m_openAt < 0) m_openAt = now;
    if (now - m_openAt < kListenMs) return;
    m_asked = true;
    hw::Live &live = m_live[m_sys];
    live.now = now;
    for (const uint32_t id : kAsk) {
        if (live.get(id)) continue;
        // The simulator has no processor to report, and says so with a text
        if (id == MAVLINK_MSG_ID_MCU_STATUS && m_params->find(u"SIM_SPEEDUP"_s)) continue;
        m_rates << id;
        m_cmd->setMessageIntervalFor(m_sys, m_comp, id, 1);
    }
    live.askedAt = now;
}

void HwViewController::pollFiles(double now)
{
    if (m_ftp->busy() || m_params->reading()) return;
    if (m_files.isEmpty()) {
        if (now < m_nextRound) return;
        m_nextRound = now + kRoundMs;
        m_files << kUarts;
        for (int n = 1; n <= 2; ++n)
            if (const ParamValue *v = m_params->find(u"CAN_P%1_DRIVER"_s.arg(n)); v && v->value > 0) m_files << u"@SYS/can%1_stats.txt"_s.arg(n - 1);
        m_files.removeIf([this](const QString &f) { return m_failed.value(f) >= kGiveUp; });
        if (m_files.isEmpty()) return;
    }
    const QString path = m_files.takeFirst();
    MavFtpClient::Options o;
    o.targetSystem = m_sys;
    o.targetComponent = m_comp;
    o.timeoutMs = 2000;
    o.retries = 2;
    QPointer<HwViewController> self(this);
    m_ftp->readFile(path, o, {}, [self, path](bool ok, const QByteArray &data, const QString &code, const QString &) {
        if (self) self->fileRead(path, ok, data, code);
    });
}

void HwViewController::fileRead(const QString &path, bool ok, const QByteArray &data, const QString &code)
{
    const double now = monoMs();
    if (!ok || data.isEmpty()) {
        if (code == "CANCELLED"_L1 || code == "BUSY"_L1) return;
        if (++m_failed[path] == kGiveUp) LOG_I("hwview") << path << "not available:" << code;
        return;
    }
    m_failed.remove(path);
    const double before = m_readAt.value(path, -1);
    m_readAt[path] = now;
    hw::Live &live = m_live[m_sys];
    // The first read counts from the start of the vehicle, or from whoever read it before: it only sets the start
    if (path == kUarts) {
        const auto uarts = hw::parseUarts(data, before > 0 ? (now - before) / 1000 : 0);
        if (before > 0 && !uarts.isEmpty()) live.uarts = uarts;
        else m_nextRound = now + 1500;
    } else {
        const int port = path.at(8).digitValue() + 1;   // @SYS/can0_stats.txt is CAN1
        const auto counts = hw::parseCanStats(data);
        const auto old = m_canCounts.value(port);
        m_canCounts[port] = counts;
        if (before <= 0 || !counts.contains(u"rx_received"_s)) return;
        const double s = std::max(0.1, (now - before) / 1000);
        const auto rate = [&](const QString &name) { return counts.value(name) >= old.value(name) ? double(counts.value(name) - old.value(name)) / s : 0.0; };
        live.cans[port] = {rate(u"tx_success"_s), rate(u"rx_received"_s), counts.value(u"rx_errors"_s)};
    }
}

void HwViewController::listenCan(double now)
{
    // DroneCAN ports only: the frames of the others mean something else
    QList<int> buses;
    for (int n = 1; n <= 3; ++n) {
        const ParamValue *d = m_params->find(u"CAN_P%1_DRIVER"_s.arg(n));
        if (!d || d->value < 1) continue;
        const ParamValue *proto = m_params->find(u"CAN_D%1_PROTOCOL"_s.arg(int(d->value)));
        if (proto && int(proto->value) == 1) buses << n - 1;
    }
    if (buses.isEmpty() || m_hub->snapshot()->armed) {
        stopCan();
        // What is not listened to is not known, rather than gone
        hw::Live &live = m_live[m_sys];
        live.canHeard.clear();
        live.can.clear();
        return;
    }
    if (m_canBus < 0 || !buses.contains(m_canBus) || (buses.size() > 1 && now - m_canSince > kCanTurnMs)) {
        const qsizetype at = buses.indexOf(m_canBus);
        m_canBus = buses.at((at + 1) % buses.size());
        m_canSince = now;
        m_canSent = 0;
    }
    if (m_canSent && now - m_canSent < kCanRenewMs) return;
    m_canSent = now;
    mavlink_message_t m;
    const uint16_t ids[16] = {DroneCanNodes::kGetNodeInfo, DroneCanNodes::kNodeStatus};
    mavlink_msg_can_filter_modify_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, uint8_t(m_sys), uint8_t(m_comp), uint8_t(m_canBus + 1), CAN_FILTER_REPLACE, 2, ids);
    m_link->sendTo(uint8_t(m_sys), m);
    mavlink_msg_command_long_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, uint8_t(m_sys), uint8_t(m_comp), MAV_CMD_CAN_FORWARD, 0, float(m_canBus + 1), 0, 0, 0, 0, 0, 0);
    m_link->sendTo(uint8_t(m_sys), m);
}

void HwViewController::stopCan()
{
    if (m_canBus < 0) return;
    const int bus = m_canBus;
    m_canBus = -1;
    m_canSent = 0;
    if (!m_link) return;
    mavlink_message_t m;
    mavlink_msg_command_long_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, uint8_t(m_sys), uint8_t(m_comp), MAV_CMD_CAN_FORWARD, 0, 0, 0, 0, 0, 0, 0, 0);
    m_link->sendTo(uint8_t(m_sys), m);
    const uint16_t none[16] = {};
    mavlink_msg_can_filter_modify_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, uint8_t(m_sys), uint8_t(m_comp), uint8_t(bus + 1), CAN_FILTER_REPLACE, 0, none);
    m_link->sendTo(uint8_t(m_sys), m);
}

void HwViewController::tick()
{
    const auto s = m_hub->snapshot();
    if (alive()) {
        if (m_sys != s->systemId || m_comp != s->componentId) {
            giveBack();
            m_sys = s->systemId;
            m_comp = s->componentId;
        }
        const double now = monoMs();
        m_live[m_sys].autopilot = m_comp;
        if (m_reason.isEmpty()) {
            ask(now);
            pollFiles(now);
            listenCan(now);
        }
    }
    rebuild();
}

void HwViewController::rebuild()
{
    const auto s = m_hub->snapshot();
    const int have = m_params->received(), total = m_params->total();
    QString reason;
    bool canRead = false;
    if (!s->connected) reason = u"Connect a vehicle: its parameters say what is attached to it"_s;
    else if (s->autopilotType != kArduPilot) reason = u"The functional view reads the parameters of ArduPilot"_s;
    else if (m_params->reading()) reason = u"Reading the parameters…"_s;
    else if (total <= 0 || have < total * 0.95) {
        reason = u"The tree is drawn from the parameters of the vehicle: read them all first"_s;
        canRead = true;
    }
    if (!reason.isEmpty()) {
        if (reason == m_reason && canRead == m_canRead) return;
        m_reason = reason;
        m_canRead = canRead;
        m_buses.clear();
        m_inner.clear();
        setSettings(nullptr, nullptr);
        m_signature.clear();
        m_liveMap.clear();
        m_detail.clear();
        emit treeChanged();
        emit liveChanged();
        return;
    }

    const QString cls = s->vehicleType > 0 ? modes::vehicleTypeName(s->vehicleType) : QString();
    hw::Input in;
    in.param = [this](const QString &n) -> std::optional<double> {
        const ParamValue *v = m_params->find(n);
        return v ? std::optional<double>(v->value) : std::nullopt;
    };
    in.label = [cls](const QString &n, double v) {
        const ParamInfo *i = ParamMeta::instance().find(n, cls);
        return i ? i->valueLabel(v) : QString();
    };
    in.bits = [cls](const QString &n, double v) {
        const ParamInfo *i = ParamMeta::instance().find(n, cls);
        return i ? i->bitsLabel(qint64(v)) : QString();
    };
    in.firmware = (ParamMeta::firmwareOf(cls) + ' '_L1 + s->firmwareVersion).trimmed();
    in.vehicleType = cls;
    in.systemId = s->systemId;
    in.componentId = s->componentId;
    in.armed = s->armed;
    in.alive = alive();
    hw::Live &live = m_live[s->systemId];
    live.now = monoMs();
    const hw::Map map = hw::build(in, live);

    // The boxes themselves change seldom, what is in them every second
    QString signature;
    QVariantList buses, inner;
    int silent = 0;
    // Left out: dead since the page opened, or a port not in use. Never the one being looked at
    const auto shown = [&](const QString &key, const hw::Node &n) {
        // The first seconds do not count: until the traffic of the ports is known, a box may be green for another's data
        if (n.state == hw::State::Ok && m_openAt >= 0 && live.now - m_openAt > kSettleMs) m_heard << key;
        if (!n.idle && (n.state != hw::State::Dead || m_heard.contains(key))) return true;
        ++silent;
        return !m_hideSilent || key == m_selected;
    };
    QVariantMap all;
    all[map.fc.id] = box(map.fc);
    const hw::Node *chosen = m_selected == map.fc.id ? &map.fc : nullptr, *chosenPort = nullptr;
    for (const hw::Inner &x : map.inner) {
        const QString key = u"in/"_s + x.node.id;
        all[key] = box(x.node);
        if (key == m_selected) chosen = &x.node;
        inner << QVariantMap{{u"key"_s, key}, {u"type"_s, hw::busTypeId(x.type)}, {u"number"_s, x.number}};
        signature += key + ','_L1;
    }
    for (const hw::Bus &b : map.buses) {
        all[b.node.id] = box(b.node);
        if (b.node.id == m_selected) chosen = &b.node;
        QStringList devices;
        for (const hw::Node &d : b.devices) {
            // One device may be on two buses (a receiver on its port and in the RC input): the box is of both
            const QString key = b.node.id + '/'_L1 + d.id;
            all[key] = box(d);
            if (key == m_selected) chosen = &d, chosenPort = &b.node;
            if (shown(key, d)) devices << key;
        }
        // A bus stays for what is on it
        const bool alone = devices.isEmpty();
        const int before = silent;
        if (!shown(b.node.id, b.node) && alone) continue;
        if (!alone) silent = before;
        signature += b.node.id + ':'_L1 + devices.join(','_L1);
        buses << QVariantMap{{u"id"_s, b.node.id}, {u"type"_s, hw::busTypeId(b.type)}, {u"number"_s, b.number}, {u"devices"_s, devices}};
        signature += ';'_L1;
    }
    // A device given another driver is another box: its port stays open instead
    if (!chosen && m_selected.contains('/'_L1)) {
        const QString port = m_selected.section('/'_L1, 0, 0);
        QMetaObject::invokeMethod(this, [this, port] { setSelected(m_liveMap.contains(port) ? port : QString()); }, Qt::QueuedConnection);
    }
    QVariantMap detail;
    if (chosen) {
        detail = box(*chosen);
        detail[u"facts"_s] = factsOf(*chosen);
        if (chosen == &map.fc) {
            QVariantList sensors, systems;
            for (const hw::Node &n : map.sensors) sensors << box(n);
            for (const hw::Node &n : map.systems) systems << box(n);
            detail[u"sensors"_s] = sensors;
            detail[u"systems"_s] = systems;
        }
    }
    setSettings(chosen, chosenPort);
    m_liveMap = all;
    m_detail = detail;
    m_counts = {{u"ok"_s, map.ok}, {u"dead"_s, map.dead}, {u"unknown"_s, map.unknown}, {u"params"_s, have}, {u"total"_s, total}, {u"sensors"_s, map.inner.size()}, {u"silent"_s, silent}};
    // The contents first: a box finds its own as soon as it is made
    emit liveChanged();
    if (signature != m_signature || !m_reason.isEmpty()) {
        m_signature = signature;
        m_buses = buses;
        m_inner = inner;
        m_reason.clear();
        m_canRead = false;
        emit treeChanged();
    }
}

} // namespace corv
