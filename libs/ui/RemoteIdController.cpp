#include "ui/RemoteIdController.h"

#include "core/DebugLog.h"
#include "link/LinkManager.h"
#include "link/MavFtp.h"
#include "link/Mavlink.h"
#include "link/MessageBus.h"
#include "ui/DialogHub.h"
#include "vehicle/CommandSender.h"
#include "vehicle/ParamStore.h"
#include "vehicle/RemoteId.h"
#include "vehicle/VehicleHub.h"
#include "vehicle/VehicleState.h"

#include <QPointer>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace corv {

namespace {

const QString kStoredFile = u"@SYS/persistent.parm"_s;
// The static messages are sent this many times, this far apart: a lost one is
// covered by the next, and the vehicle stores a value only when it changes
constexpr int kRounds = 3;
constexpr int kRoundGapMs = 300;
// After the last round: time for the vehicle to store them before reading back
constexpr int kReadBackDelayMs = 1500;

constexpr uint32_t kForgetStoredIds = 1U << 3;

// ASCII text in a fixed MAVLink field (NUL padded); false if a character is not printable ASCII
bool toField(const QString &text, int size, QByteArray &out)
{
    out = QByteArray(size, '\0');
    if (text.size() > size) return false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const ushort c = text[i].unicode();
        if (c < 0x20 || c > 0x7E) return false;
        out[i] = char(c);
    }
    return true;
}

} // namespace

RemoteIdController *RemoteIdController::s_instance = nullptr;

RemoteIdController::RemoteIdController(LinkManager *link, MessageBus *bus, CommandSender *cmd, ParamStore *params,
                                       VehicleHub *hub, QObject *parent)
    : QObject(parent), m_link(link), m_bus(bus), m_cmd(cmd), m_params(params), m_hub(hub)
{
    s_instance = this;
    m_ftp = std::make_unique<MavFtpClient>([this](const QByteArray &payload, int sys, int comp) {
        mavlink_message_t m;
        mavlink_msg_file_transfer_protocol_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, 0, uint8_t(sys), uint8_t(comp),
                                                reinterpret_cast<const uint8_t *>(payload.constData()));
        if (m_link) m_link->sendTo(uint8_t(sys), m);
    });
    // Every FTP answer reaches both clients (this and the parameter download):
    // this one takes them only while it reads, from the vehicle it reads
    m_bus->subscribe(MAVLINK_MSG_ID_FILE_TRANSFER_PROTOCOL, this, [this](const MavMessage &mm) {
        if (!m_ftp->busy() || mm.msg.sysid != m_ftpTarget) return;
        mavlink_file_transfer_protocol_t f;
        mavlink_msg_file_transfer_protocol_decode(&mm.msg, &f);
        m_ftp->onPacket(QByteArray(reinterpret_cast<const char *>(f.payload), int(sizeof f.payload)));
    });
    // What was read is the identity of one vehicle, and its lock
    connect(m_hub, &VehicleHub::selectedVehicleChanged, this, [this](int) {
        if (m_ftp->busy()) m_ftp->cancel(u"another vehicle selected"_s);
        m_stored.clear();
        setStatus({}, false);
        emit storedChanged();
    }, Qt::QueuedConnection);
}

RemoteIdController::~RemoteIdController() = default;

bool RemoteIdController::connected() const
{
    const auto s = m_hub->snapshot();
    return s->connected && linktype::speaksMavlink(s->connectionType);
}

void RemoteIdController::setStatus(const QString &text, bool ok, bool busy)
{
    m_status = text;
    m_statusOk = ok;
    m_busy = busy;
    emit statusChanged();
}

QVariantMap RemoteIdController::checkOperatorId(const QString &text) const
{
    const remoteid::OperatorId o = remoteid::parseOperatorId(text);
    return QVariantMap{{u"empty"_s, o.empty},           {u"euFormat"_s, o.euFormat},     {u"checked"_s, o.checked},
                       {u"checksumOk"_s, o.checksumOk}, {u"tooLong"_s, o.tooLong},       {u"broadcast"_s, o.broadcast},
                       {u"message"_s, o.message}};
}

void RemoteIdController::readStored()
{
    if (!connected()) {
        setStatus(u"No MAVLink vehicle connected"_s, false);
        return;
    }
    if (m_params->reading()) {
        setStatus(u"The parameter download is using the file transfer: read again when it ends"_s, false);
        return;
    }
    if (m_ftp->busy()) return;
    setStatus(u"Reading the identity stored on the vehicle..."_s, false, true);
    MavFtpClient::Options o;
    o.targetSystem = m_cmd->targetSystem();
    m_ftpTarget = uint8_t(o.targetSystem);
    o.targetComponent = m_cmd->targetComponent();
    o.timeoutMs = 1500;
    o.retries = 3;
    QPointer<RemoteIdController> self(this);
    m_ftp->readFile(kStoredFile, o, {}, [self](bool ok, const QByteArray &data, const QString &code, const QString &text) {
        if (!self) return;
        if (!ok) {
            // A vehicle without a persistent store has no such file (NAK) or no FTP
            self->m_stored = QVariantMap{{u"read"_s, true}, {u"any"_s, false}, {u"supported"_s, false}};
            LOG_I("remoteid") << "persistent.parm not read:" << code << text;
            // The status first: a listener of storedChanged (the read-back after SEND) may replace it
            self->setStatus(code == "NAK"_L1
                                ? u"Nothing stored on the vehicle (or a firmware that does not keep the identity across reboots)"_s
                                : u"No answer to the file transfer (%1)"_s.arg(text),
                            false);
            emit self->storedChanged();
            return;
        }
        const remoteid::StoredIds s = remoteid::parsePersistentParams(data);
        self->m_stored = QVariantMap{{u"read"_s, true},          {u"supported"_s, true},       {u"any"_s, s.any},
                                     {u"locked"_s, s.locked},    {u"idType"_s, s.idType},      {u"uaType"_s, s.uaType},
                                     {u"uasId"_s, s.uasId},      {u"operatorId"_s, s.operatorId}, {u"selfId"_s, s.selfId}};
        self->setStatus(s.any ? u"Identity read from the vehicle"_s : u"No identity stored on the vehicle"_s, true);
        emit self->storedChanged();
    });
}

void RemoteIdController::sendRound(uint8_t target, int idType, int uaType, const QByteArray &uasId, const QByteArray &operatorId,
                                   const QByteArray &selfId)
{
    if (!connected()) return;
    const uint8_t none[20] = {};
    mavlink_message_t m;
    if (!uasId.isEmpty()) {
        mavlink_msg_open_drone_id_basic_id_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, target, 0, none, uint8_t(idType),
                                                uint8_t(uaType), reinterpret_cast<const uint8_t *>(uasId.constData()));
        m_link->send(m);
    }
    if (!operatorId.isEmpty()) {
        mavlink_msg_open_drone_id_operator_id_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, target, 0, none,
                                                   MAV_ODID_OPERATOR_ID_TYPE_CAA, operatorId.constData());
        m_link->send(m);
    }
    if (!selfId.isEmpty()) {
        mavlink_msg_open_drone_id_self_id_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, target, 0, none,
                                               MAV_ODID_DESC_TYPE_TEXT, selfId.constData());
        m_link->send(m);
    }
}

void RemoteIdController::sendIds(int idType, int uaType, const QString &uasIdText, const QString &operatorIdText,
                                 const QString &selfIdText)
{
    if (!connected()) {
        setStatus(u"No MAVLink vehicle connected"_s, false);
        return;
    }
    QByteArray uasId, operatorId, selfId;
    const QString uas = uasIdText.trimmed();
    if (!uas.isEmpty() && (idType <= MAV_ODID_ID_TYPE_NONE || idType > MAV_ODID_ID_TYPE_SPECIFIC_SESSION_ID)) {
        setStatus(u"Choose the ID type of the UAS ID"_s, false);
        return;
    }
    if (!toField(uas, 20, uasId)) {
        setStatus(u"UAS ID: at most 20 ASCII characters"_s, false);
        return;
    }
    const remoteid::OperatorId op = remoteid::parseOperatorId(operatorIdText);
    if (op.tooLong || (op.checked && !op.checksumOk)) {
        setStatus(u"Operator ID: "_s + op.message, false);
        return;
    }
    if (!toField(op.broadcast, 20, operatorId)) {
        setStatus(u"Operator ID: at most 20 ASCII characters"_s, false);
        return;
    }
    if (!toField(selfIdText.trimmed(), 23, selfId)) {
        setStatus(u"Self ID: at most 23 ASCII characters"_s, false);
        return;
    }
    // An empty field is not sent: the vehicle keeps what it has
    if (uas.isEmpty()) uasId.clear();
    if (op.empty) operatorId.clear();
    if (selfIdText.trimmed().isEmpty()) selfId.clear();
    if (uasId.isEmpty() && operatorId.isEmpty() && selfId.isEmpty()) {
        setStatus(u"Nothing to send: fill in the UAS ID, the operator ID or the self ID"_s, false);
        return;
    }
    if (m_stored.value(u"locked"_s).toBool() && !uasId.isEmpty() && uas != m_stored.value(u"uasId"_s).toString())
        DialogHub::toast(u"The UAS ID is locked on the vehicle: it keeps %1"_s.arg(m_stored.value(u"uasId"_s).toString()));

    setStatus(u"Sending the identity..."_s, false, true);
    QPointer<RemoteIdController> self(this);
    // Every round to the same vehicle: an identity can be locked on the one that gets it
    const uint8_t target = uint8_t(m_cmd->targetSystem());
    for (int i = 0; i < kRounds; ++i) {
        QTimer::singleShot(i * kRoundGapMs, this, [self, target, idType, uaType, uasId, operatorId, selfId] {
            if (self) self->sendRound(target, idType, uaType, uasId, operatorId, selfId);
        });
    }
    LOG_I("remoteid") << "identity sent: UAS ID" << uas << "operator ID" << op.broadcast << "self ID" << selfIdText.trimmed();
    // Read back what the vehicle stored
    QTimer::singleShot((kRounds - 1) * kRoundGapMs + kReadBackDelayMs, this, [self, target, uas, op, selfIdText] {
        if (!self || self->m_cmd->targetSystem() != target) return;   // another vehicle selected: not its identity
        const QString sentSelf = selfIdText.trimmed();
        self->setStatus(u"Sent. Reading back..."_s, false);
        auto conn = std::make_shared<QMetaObject::Connection>();
        *conn = connect(self.data(), &RemoteIdController::storedChanged, self.data(), [self, conn, uas, op, sentSelf] {
            disconnect(*conn);
            const QVariantMap s = self->m_stored;
            if (!s.value(u"supported"_s).toBool()) {
                self->setStatus(u"Sent. This vehicle does not keep the identity across reboots: send it after every boot"_s, true);
                return;
            }
            const bool okUas = uas.isEmpty() || s.value(u"locked"_s).toBool() || s.value(u"uasId"_s).toString() == uas;
            const bool okOp = op.empty || s.value(u"operatorId"_s).toString() == op.broadcast;
            const bool okSelf = sentSelf.isEmpty() || s.value(u"selfId"_s).toString() == sentSelf;
            if (okUas && okOp && okSelf) self->setStatus(u"Sent and stored on the vehicle"_s, true);
            else self->setStatus(u"Sent, but the vehicle stored something else: read it and send again"_s, false);
        });
        self->readStored();
        // readStored() did not start a transfer: no storedChanged will come
        if (!self->m_ftp->busy()) disconnect(*conn);
    });
}

void RemoteIdController::offerReboot(const QString &why)
{
    QPointer<RemoteIdController> self(this);
    DialogHub::confirm(why + u"\n\nReboot the autopilot now?"_s, [self](bool ok) {
        if (!self || !ok) return;
        if (self->m_hub->snapshot()->armed) {
            DialogHub::toast(u"The vehicle is armed: reboot it after landing"_s);
            return;
        }
        self->m_cmd->rebootAutopilot();
    });
}

void RemoteIdController::setBroadcast(bool on, int mode)
{
    if (!connected()) {
        setStatus(u"No MAVLink vehicle connected"_s, false);
        return;
    }
    if (on && !m_params->find(u"DID_WIFI_MODE"_s)) {
        setStatus(u"This firmware has no Wi-Fi Remote ID (DID_WIFI_MODE): read the parameters first, or use an external transmitter"_s, false);
        return;
    }
    if (on && mode != 1 && mode != 2) mode = 2;
    const QList<QPair<QString, double>> list{{u"DID_ENABLE"_s, on ? 1.0 : 0.0}, {u"DID_WIFI_MODE"_s, on ? double(mode) : 0.0}};
    setStatus(on ? u"Enabling the broadcast..."_s : u"Disabling the broadcast..."_s, false, true);
    QPointer<RemoteIdController> self(this);
    m_params->writeMany(list, [self, on, mode](int written, int total) {
        if (!self) return;
        if (written < total) {
            self->setStatus(u"%1 of %2 parameters written: try again"_s.arg(written).arg(total), false);
            return;
        }
        self->setStatus(on ? u"Broadcast enabled: it starts after a reboot"_s : u"Broadcast disabled: it stops after a reboot"_s, true);
        self->offerReboot(on ? (mode == 1 ? u"Remote ID broadcast on. After the reboot the Wi-Fi carries no telemetry: keep another link (USB, radio, LTE)."_s
                                          : u"Remote ID broadcast on, with the Wi-Fi telemetry (channel 6)."_s)
                             : u"Remote ID broadcast off: the Wi-Fi carries the telemetry only."_s);
    });
}

void RemoteIdController::forgetStored()
{
    if (!connected()) {
        setStatus(u"No MAVLink vehicle connected"_s, false);
        return;
    }
    const ParamValue *opts = m_params->find(u"DID_OPTIONS"_s);
    if (!opts) {
        setStatus(u"Read the parameters first (DID_OPTIONS)"_s, false);
        return;
    }
    QPointer<RemoteIdController> self(this);
    const uint32_t value = uint32_t(opts->value) | kForgetStoredIds;
    DialogHub::confirm(u"Remove the UAS ID (unless locked), the operator ID and the self ID stored on the vehicle?"_s, [self, value](bool ok) {
        if (!self || !ok) return;
        self->setStatus(u"Removing the stored identity..."_s, false, true);
        self->m_params->writeMany({{u"DID_OPTIONS"_s, double(value)}}, [self](int written, int) {
            if (!self) return;
            if (!written) {
                self->setStatus(u"DID_OPTIONS not written: try again"_s, false);
                return;
            }
            // The vehicle clears the bit itself once done
            QTimer::singleShot(kReadBackDelayMs, self.data(), [self] {
                if (!self) return;
                self->m_params->enqueueFetch({u"DID_OPTIONS"_s});
                self->readStored();
            });
        });
    });
}

} // namespace corv
