#include "vehicle/ParamStore.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "link/LinkManager.h"
#include "link/MavFtp.h"
#include "link/Mavlink.h"
#include "link/MessageBus.h"
#include "vehicle/CommandSender.h"
#include "vehicle/ParamCatalog.h"
#include "vehicle/VehicleHub.h"

#include <QFile>
#include <QPointer>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>
#include <cmath>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

ParamStore *ParamStore::s_instance = nullptr;

namespace {
constexpr int kInterRequestGapMs = 80;
const QString kParamFile = u"@PARAM/param.pck"_s;
const std::map<QString, ParamValue> kEmptyParams;
} // namespace

ParamStore::ParamStore(LinkManager *link, MessageBus *bus, CommandSender *cmd, VehicleHub *hub, QObject *parent)
    : QObject(parent), m_link(link), m_bus(bus), m_cmd(cmd), m_hub(hub)
{
    s_instance = this;
    m_ftp = std::make_unique<MavFtpClient>([this](const QByteArray &payload, int sys, int comp) {
        mavlink_message_t m;
        mavlink_msg_file_transfer_protocol_pack(mav::kGcsSystemId, mav::kGcsComponentId, &m, 0, uint8_t(sys), uint8_t(comp),
                                                reinterpret_cast<const uint8_t *>(payload.constData()));
        if (m_link) m_link->sendTo(uint8_t(sys), m);
    });

    m_bus->subscribe(MAVLINK_MSG_ID_PARAM_VALUE, this, [this](const MavMessage &mm) {
        mavlink_param_value_t pv;
        mavlink_msg_param_value_decode(&mm.msg, &pv);
        onParamValue(mm.msg.sysid, mav::fieldString(pv.param_id, 16).trimmed(), pv.param_value, pv.param_type, pv.param_index, pv.param_count);
    });
    m_bus->subscribe(MAVLINK_MSG_ID_FILE_TRANSFER_PROTOCOL, this, [this](const MavMessage &mm) {
        if (m_ftpTargetSys > 0 && mm.msg.sysid != m_ftpTargetSys) return;
        mavlink_file_transfer_protocol_t f;
        mavlink_msg_file_transfer_protocol_decode(&mm.msg, &f);
        m_ftp->onPacket(QByteArray(reinterpret_cast<const char *>(f.payload), int(sizeof f.payload)));
    });

    if (m_hub) {
        connect(m_hub, &VehicleHub::selectedVehicleChanged, this, &ParamStore::onSelectedVehicleChanged, Qt::QueuedConnection);
        connect(m_hub, &VehicleHub::connectionChanged, this, [this](bool connected) {
            if (connected) return;
            cancelRead();
            m_byVehicle.clear();
            m_queue.clear();
            m_fetchState.clear();
            m_queueBusy = false;
            m_queueDone = m_queueFailed = 0;
            setRead(false, {}, 0);
            emit queueChanged();
            emit changed();
        }, Qt::QueuedConnection);
    }

    m_learnTimer.setSingleShot(true);
    m_learnTimer.setInterval(1000);
    connect(&m_learnTimer, &QTimer::timeout, this, &ParamStore::flushLearned);
    m_streamTimer.setInterval(400);
    connect(&m_streamTimer, &QTimer::timeout, this, &ParamStore::streamTick);
    m_changedTimer.setSingleShot(true);
    m_changedTimer.setInterval(200);
    connect(&m_changedTimer, &QTimer::timeout, this, &ParamStore::changed);
}

ParamStore::~ParamStore()
{
    flushLearned();
    if (s_instance == this) s_instance = nullptr;
}

int ParamStore::activeSysId() const
{
    return m_hub ? m_hub->selectedSystemId() : 1;
}

ParamStore::VehicleParams &ParamStore::cacheFor(int sysId)
{
    return m_byVehicle[sysId];
}

const ParamStore::VehicleParams *ParamStore::cacheFor(int sysId) const
{
    const auto it = m_byVehicle.constFind(sysId);
    return it == m_byVehicle.cend() ? nullptr : &it.value();
}

const std::map<QString, ParamValue> &ParamStore::all() const
{
    const VehicleParams *vp = cacheFor(activeSysId());
    return vp ? vp->params : kEmptyParams;
}

const ParamValue *ParamStore::find(const QString &name) const
{
    const auto &m = all();
    const auto it = m.find(name);
    return it == m.end() ? nullptr : &it->second;
}

QStringList ParamStore::names() const
{
    const auto &m = all();
    QStringList l;
    l.reserve(qsizetype(m.size()));
    for (const auto &kv : m) l << kv.first;
    return l;
}

int ParamStore::total() const
{
    const VehicleParams *vp = cacheFor(activeSysId());
    return vp ? vp->total : 0;
}

int ParamStore::received() const
{
    return int(all().size());
}

bool ParamStore::isMavlink() const
{
    return m_hub && linktype::speaksMavlink(m_hub->snapshot()->connectionType);
}

void ParamStore::onSelectedVehicleChanged(int sysId)
{
    if (m_reading && (m_ftpTargetSys != sysId && m_streamTargetSys != sysId)) {
        if (m_ftp->busy()) m_ftp->cancel(u"switched active vehicle"_s);
        m_ftpTargetSys = 0;
        m_streamRead = false;
        m_streamTargetSys = 0;
        m_streamTimer.stop();
    }
    m_queue.clear();
    m_fetchState.clear();
    m_queueBusy = false;
    m_queueDone = m_queueFailed = 0;

    const int got = received();
    const int tot = total();
    if (got > 0) setRead(false, tot > 0 ? u"%1/%2"_s.arg(got).arg(tot) : u"%1"_s.arg(got), tot > 0 ? double(got) / tot : 1.0);
    else setRead(false, {}, 0);

    emit queueChanged();
    emit changed();
}

void ParamStore::flushLearned()
{
    if (m_toLearn.isEmpty()) return;
    ParamCatalog::instance().learn(m_toLearn);
    m_toLearn.clear();
}

void ParamStore::onParamValue(int sysId, const QString &name, double value, int type, int index, int count)
{
    if (name.isEmpty()) return;
    VehicleParams &vp = cacheFor(sysId);
    vp.params[name] = {value, type, index};
    if (count > 0) vp.total = count;

    // Every name any vehicle reports is remembered for the catalog of a later, offline session
    m_toLearn << name;
    if (!m_learnTimer.isActive()) m_learnTimer.start();

    if (sysId != activeSysId()) return;

    if (m_streamRead && m_streamTargetSys == sysId) {
        if (index >= 0 && index < count && !m_streamSeen.contains(index)) {
            m_streamSeen.insert(index);
            m_streamHeard = qint64(monoMs());
            m_streamQuiet = 0;
        }
        const int got = int(m_streamSeen.size());
        const int tot = vp.total;
        setRead(got < tot, u"%1/%2"_s.arg(got).arg(tot), tot ? double(got) / tot : 0);
        if (tot > 0 && got >= tot) {
            m_streamRead = false;
            m_streamTargetSys = 0;
            m_streamTimer.stop();
            LOG_I("param") << "parameter list read one by one (sys" << sysId << "):" << got << "in" << (monoMs() - m_readStarted) << "ms";
        }
    }
    if (!m_changedTimer.isActive()) m_changedTimer.start();
}

void ParamStore::setRead(bool reading, const QString &text, double fraction)
{
    m_reading = reading;
    m_readText = text;
    m_readFraction = std::clamp(fraction, 0.0, 1.0);
    emit readChanged();
}

void ParamStore::ingestPack(int sysId, const QList<std::tuple<QString, double, int>> &params, int tot)
{
    VehicleParams &vp = cacheFor(sysId);
    vp.params.clear();
    int i = 0;
    QStringList learned;
    for (const auto &[name, value, type] : params) {
        vp.params[name] = {value, type, i++};
        learned << name;
    }
    vp.total = tot ? tot : int(params.size());
    ParamCatalog::instance().learn(learned);
    if (sysId == activeSysId()) emit changed();
}

void ParamStore::startStream()
{
    const int sysId = activeSysId();
    VehicleParams &vp = cacheFor(sysId);
    vp.params.clear();
    vp.total = 0;
    m_streamTargetSys = sysId;
    m_streamRead = true;
    m_streamSeen.clear();
    m_streamQuiet = 0;
    m_streamHeard = qint64(monoMs());
    m_streamTimer.start();
    setRead(true, u"0/?"_s, 0);
    emit changed();
    m_cmd->requestAllParameters();
}

/// The list went quiet before its end: PARAM_VALUEs get lost on a radio, and nothing repeats them.
void ParamStore::streamTick()
{
    constexpr int kQuietMs = 1500, kBatch = 20, kRounds = 12;
    if (!m_streamRead || m_streamTargetSys != activeSysId()) {
        m_streamRead = false;
        m_streamTimer.stop();
        return;
    }
    const qint64 now = qint64(monoMs());
    if (now - m_streamHeard < kQuietMs) return;
    m_streamHeard = now;
    const int tot = total();
    if (++m_streamQuiet > kRounds) {
        m_streamRead = false;
        m_streamTargetSys = 0;
        m_streamTimer.stop();
        const int got = int(m_streamSeen.size());
        LOG_W("param") << "parameter list incomplete:" << got << "of" << tot;
        setRead(false, tot ? u"%1/%2 · incomplete"_s.arg(got).arg(tot) : u"no answer from the vehicle"_s,
                tot ? double(got) / tot : 0);
        return;
    }
    if (tot <= 0) {
        m_cmd->requestAllParameters();
        return;
    }
    int asked = 0;
    for (int i = 0; i < tot && asked < kBatch; ++i) {
        if (m_streamSeen.contains(i)) continue;
        m_cmd->requestParameterIndex(i);
        ++asked;
    }
}

void ParamStore::readAll()
{
    if (m_reading) return;
    m_readStarted = monoMs();
    if (!isMavlink()) {
        startStream();
        return;
    }
    readPack(0);
}

void ParamStore::readPack(int tries)
{
    setRead(true, u"FTP · opening…"_s, 0);
    MavFtpClient::Options o;
    o.targetSystem = m_cmd->targetSystem();
    o.targetComponent = m_cmd->targetComponent();
    m_ftpTargetSys = o.targetSystem;
    const int targetSys = o.targetSystem;
    QPointer<ParamStore> self(this);
    LOG_I("ftp") << "parameter download requested (sys" << o.targetSystem << ")";
    m_ftp->readFile(
        kParamFile, o,
        [self, targetSys](const MavFtpClient::Progress &p) {
            if (!self || targetSys != self->activeSysId()) return;
            const ftp::ParamPack part = ftp::decodeParamPack(self->m_ftp->partial());
            const QString kb = QString::number(p.bytes / 1024.0, 'f', 1);
            self->setRead(true, part.total ? u"%1/%2 · FTP %3 kB"_s.arg(part.count).arg(part.total).arg(kb) : u"FTP %1 kB"_s.arg(kb),
                          part.total ? double(part.count) / part.total : 0);
        },
        [self, tries, targetSys](bool ok, const QByteArray &data, const QString &code, const QString &text) {
            if (!self) return;
            self->m_ftpTargetSys = 0;
            if (ok) {
                const ftp::ParamPack pack = ftp::decodeParamPack(data);
                if (pack.ok && pack.complete) {
                    QList<std::tuple<QString, double, int>> list;
                    list.reserve(pack.params.size());
                    for (const auto &p : pack.params) list.append({p.name, p.value, p.type});
                    self->ingestPack(targetSys, list, pack.total);
                    const double s = (monoMs() - self->m_readStarted) / 1000.0;
                    LOG_I("ftp") << "parameters (sys" << targetSys << "):" << pack.count << "in" << data.size() << "B," << s << "s";
                    if (targetSys == self->activeSysId())
                        self->setRead(false, u"%1/%2 · FTP %3 s"_s.arg(pack.total).arg(pack.total).arg(s, 0, 'f', 1), 1);
                    return;
                }
                LOG_W("ftp") << "parameter file not decodable:" << (pack.error.isEmpty() ? u"%1/%2 entries"_s.arg(pack.count).arg(pack.total) : pack.error);
                if (tries == 0 && targetSys == self->activeSysId()) {
                    self->readPack(1);
                    return;
                }
            } else {
                LOG_W("param") << "FTP download failed (" << code << "):" << text << "- reading one by one";
                if (code == "CANCELLED"_L1) {
                    if (targetSys == self->activeSysId()) self->setRead(false, text, 0);
                    return;
                }
            }
            if (targetSys != self->activeSysId()) return;
            self->startStream();
            self->setRead(true, u"no FTP · one by one…"_s, 0);
        });
}

void ParamStore::cancelRead()
{
    if (m_ftp->busy()) m_ftp->cancel(u"cancelled by the operator"_s);
    m_ftpTargetSys = 0;
    if (m_streamRead) {
        m_streamRead = false;
        m_streamTargetSys = 0;
        m_streamTimer.stop();
        const int tot = total();
        setRead(false, u"%1/%2 · stopped"_s.arg(received()).arg(tot), tot ? double(received()) / tot : 0);
    }
}

// ── Single reads ─────────────────────────────────────────────────────────────

void ParamStore::enqueueFetch(const QStringList &names)
{
    int added = 0;
    for (const QString &raw : names) {
        const QString name = ParamCatalog::sanitize(raw);
        if (name.isEmpty() || m_fetchState.value(name) == "pending"_L1 || m_queue.contains(name)) continue;
        m_queue << name;
        m_fetchState[name] = u"pending"_s;
        ++added;
    }
    if (!added) return;
    emit queueChanged();
    if (!m_queueBusy) {
        m_queueBusy = true;
        m_queueDone = m_queueFailed = 0;
        drainQueue();
    }
}

void ParamStore::drainQueue()
{
    if (m_queue.isEmpty()) {
        m_queueBusy = false;
        emit queueChanged();
        return;
    }
    emit queueChanged();
    const QString name = m_queue.first();
    const int reqSys = activeSysId();
    QPointer<ParamStore> self(this);
    m_cmd->fetchParameter(name, m_fetchTimeoutMs, 2, [self, name, reqSys](bool ok, float, int) {
        if (!self || reqSys != self->activeSysId()) return;
        self->m_fetchState[name] = ok ? u"ok"_s : u"fail"_s;
        if (ok) {
            ++self->m_queueDone;
            ParamCatalog::instance().learn({name});
        } else {
            ++self->m_queueFailed;
        }
        if (!self->m_queue.isEmpty() && self->m_queue.first() == name) self->m_queue.removeFirst();
        emit self->changed();
        emit self->queueChanged();
        QTimer::singleShot(self->m_queue.isEmpty() ? 0 : kInterRequestGapMs, self, &ParamStore::drainQueue);
    });
}

QString ParamStore::queueText() const
{
    if (m_queueBusy && !m_queue.isEmpty()) {
        const int queued = int(m_queue.size()) - 1;
        return u"Reading %1%2"_s.arg(m_queue.first(), queued > 0 ? u" — %1 queued"_s.arg(queued) : QString());
    }
    if (m_queueDone || m_queueFailed)
        return m_queueFailed ? u"%1 read, %2 no reply (raise the timeout)"_s.arg(m_queueDone).arg(m_queueFailed)
                             : u"%1 read"_s.arg(m_queueDone);
    return {};
}

// ── Writes ───────────────────────────────────────────────────────────────────

void ParamStore::write(const QString &name, double value, std::function<void(bool, double)> done)
{
    writeTo(m_cmd->target(), name, value, std::move(done));
}

void ParamStore::writeTo(CommandSender::Target to, const QString &name, double value, std::function<void(bool, double)> done)
{
    const auto &known = cacheFor(to.sys).params;
    const auto it = known.find(name);
    const int type = it != known.end() ? it->second.type : MAV_PARAM_TYPE_REAL32;
    QPointer<ParamStore> self(this);
    m_cmd->setParameter(name, float(value), type, [self, to, name, type, done](bool ok, float v) {
        if (self && ok) {
            auto &e = self->cacheFor(to.sys).params[name];
            e.value = v;
            e.type = type;
            if (to.sys == self->activeSysId()) emit self->changed();
        }
        if (done) done(ok, v);
    }, to);
}

bool ParamStore::present(int sysId) const
{
    if (!m_hub) return true;
    const auto fleet = m_hub->fleetSnapshot();
    return std::any_of(fleet->cbegin(), fleet->cend(), [sysId](const FleetVehicle &v) { return v.systemId == sysId; });
}

void ParamStore::writeMany(const QList<QPair<QString, double>> &list, std::function<void(int, int)> done)
{
    struct Run {
        QList<QPair<QString, double>> list;
        CommandSender::Target to;   // every one of them, whichever vehicle is selected meanwhile
        int next = 0, written = 0;
        std::function<void(int, int)> done;
        std::function<void()> step;
    };
    auto run = std::make_shared<Run>();
    run->list = list;
    run->to = m_cmd->target();
    run->done = std::move(done);
    QPointer<ParamStore> self(this);
    std::weak_ptr<Run> weak = run;
    run->step = [self, weak] {
        auto r = weak.lock();
        if (!r || !self) return;
        const bool gone = r->next > 0 && r->next < r->list.size() && !self->present(r->to.sys);
        if (gone) LOG_W("param") << "SYS ID" << r->to.sys << "gone:" << (r->list.size() - r->next) << "parameters not written";
        if (gone || r->next >= r->list.size()) {
            if (r->done) r->done(r->written, int(r->list.size()));
            r->step = nullptr;
            return;
        }
        const auto item = r->list[r->next++];
        self->writeTo(r->to, item.first, item.second, [r](bool ok, double) {
            if (ok) ++r->written;
            else LOG_W("param") << "failed to write" << r->list[r->next - 1].first;
            if (r->step) r->step();
        });
    };
    run->step();
}

bool ParamStore::saveFile(const QString &path, QString *error) const
{
    QSaveFile f(path);
    f.setDirectWriteFallback(true);   // an Android document (content://) has no folder to write a temporary into
    if (!f.open(QIODevice::WriteOnly)) {
        if (error) *error = f.errorString();
        return false;
    }
    QStringList lines;
    for (const auto &[name, p] : all()) lines << name + ','_L1 + ParamCatalog::formatValue(p.value, p.type);
    f.write(lines.join('\n'_L1).toUtf8());
    if (!f.commit()) {
        if (error) *error = f.errorString();
        return false;
    }
    return true;
}

void ParamStore::loadFile(const QString &path, std::function<void(int, int, const QString &)> done)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (done) done(0, 0, f.errorString());
        return;
    }
    QList<QPair<QString, double>> list;
    QStringList names;
    static const QRegularExpression sep(u"[,\\s]+"_s);
    for (const QString &raw : QString::fromUtf8(f.readAll()).split('\n'_L1)) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith('#'_L1)) continue;
        const QStringList parts = line.split(sep, Qt::SkipEmptyParts);
        if (parts.isEmpty()) continue;
        names << parts[0];
        bool ok = false;
        const double v = parts.size() >= 2 ? parts[1].toDouble(&ok) : 0;
        if (ok && std::isfinite(v)) list.append({parts[0].trimmed().toUpper(), v});
    }
    ParamCatalog::instance().learn(names);
    writeMany(list, [done](int written, int total) {
        if (done) done(written, total, {});
    });
}

} // namespace corv
