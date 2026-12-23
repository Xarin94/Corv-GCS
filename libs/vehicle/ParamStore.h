// ParamStore.h - each vehicle's parameters as the GCS knows them (STATE.parameters
// and the logic of ParametersPageController.js / TabController.js), isolated per MAVLink sysid.
//
// Every PARAM_VALUE lands in its sender sysid's cache, whoever asked for it.
// READ ALL takes the whole list of the selected vehicle over MAVLink FTP
// (@PARAM/param.pck: seconds) and falls back to PARAM_REQUEST_LIST when the
// vehicle has no FTP, refuses the file or the transfer stalls. Switching the
// selected vehicle immediately switches the exposed parameter map to that
// vehicle's cached parameters without re-downloading. GUI thread.
#pragma once

#include "vehicle/CommandSender.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <functional>
#include <map>
#include <memory>

namespace corv {

class LinkManager;
class MavFtpClient;
class MessageBus;
class VehicleHub;

struct ParamValue {
    double value = 0;
    int type = 9;      // MAV_PARAM_TYPE (ArduPilot reports REAL32 for everything)
    int index = -1;
};

class ParamStore : public QObject
{
    Q_OBJECT
public:
    ParamStore(LinkManager *link, MessageBus *bus, CommandSender *cmd, VehicleHub *hub, QObject *parent = nullptr);
    ~ParamStore() override;

    static ParamStore *s_instance;

    const std::map<QString, ParamValue> &all() const;
    const ParamValue *find(const QString &name) const;
    QStringList names() const;
    int total() const;
    int received() const;

    // READ ALL
    bool reading() const { return m_reading; }
    QString readText() const { return m_readText; }
    double readFraction() const { return m_readFraction; }
    void readAll();
    void cancelRead();

    // Single reads (the catalog)
    void enqueueFetch(const QStringList &names);
    void setFetchTimeout(int ms) { m_fetchTimeoutMs = ms; }
    int fetchTimeout() const { return m_fetchTimeoutMs; }
    /// "", "pending", "ok", "fail"
    QString fetchState(const QString &name) const { return m_fetchState.value(name); }
    QString queueText() const;
    bool queueBusy() const { return m_queueBusy; }
    bool queueError() const { return !m_queueBusy && m_queueFailed > 0; }

    // Writes, to the vehicle selected when they start: the rest of a list too, if another is selected meanwhile
    void write(const QString &name, double value, std::function<void(bool ok, double value)> done = {});
    void writeMany(const QList<QPair<QString, double>> &list, std::function<void(int written, int total)> done);
    /// NAME,VALUE per line, sorted (Mission Planner's .param format).
    bool saveFile(const QString &path, QString *error = nullptr) const;
    /// Every line written to the vehicle in turn; names are learned even if a write fails.
    void loadFile(const QString &path, std::function<void(int written, int total, const QString &error)> done);

signals:
    /// The list changed (values, entries, or active vehicle); listeners coalesce.
    void changed();
    void readChanged();
    void queueChanged();

private:
    struct VehicleParams {
        std::map<QString, ParamValue> params;
        int total = 0;
    };

    VehicleParams &cacheFor(int sysId);
    const VehicleParams *cacheFor(int sysId) const;
    int activeSysId() const;
    void onSelectedVehicleChanged(int sysId);
    void onParamValue(int sysId, const QString &name, double value, int type, int index, int count);
    void ingestPack(int sysId, const QList<std::tuple<QString, double, int>> &params, int total);
    void startStream();
    void readPack(int tries);
    void streamTick();
    void setRead(bool reading, const QString &text, double fraction);
    void drainQueue();
    void flushLearned();
    bool isMavlink() const;
    void writeTo(CommandSender::Target to, const QString &name, double value, std::function<void(bool ok, double value)> done);
    bool present(int sysId) const;

    LinkManager *m_link;
    MessageBus *m_bus;
    CommandSender *m_cmd;
    VehicleHub *m_hub;
    std::unique_ptr<MavFtpClient> m_ftp;
    QHash<int, VehicleParams> m_byVehicle;
    int m_ftpTargetSys = 0;
    int m_streamTargetSys = 0;

    bool m_reading = false;
    bool m_streamRead = false;   // PARAM_REQUEST_LIST running
    QSet<int> m_streamSeen;      // places of the list that came
    QTimer m_streamTimer;        // what did not is asked again
    qint64 m_streamHeard = 0;
    int m_streamQuiet = 0;       // rounds in a row that brought nothing
    QString m_readText;
    double m_readFraction = 0;
    qint64 m_readStarted = 0;

    QStringList m_queue;
    QHash<QString, QString> m_fetchState;
    bool m_queueBusy = false;
    int m_queueDone = 0, m_queueFailed = 0;
    int m_fetchTimeoutMs = 4000;

    QStringList m_toLearn;
    QTimer m_learnTimer;
    QTimer m_changedTimer;   // coalesces bursts of PARAM_VALUE into one changed()
};

} // namespace corv
