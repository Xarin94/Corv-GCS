// HwViewController.h - SETUP -> FUNCTIONAL VIEW ("HwView" QML singleton): what is
// connected to the autopilot, bus by bus, and whether data goes through (HwMap).
//
// It draws from the parameters, all of them, and from what the vehicle says while the page
// is open, once a second:
//  - the messages of each sensor, asked at 1 Hz where they do not come by themselves and
//    given back on leaving;
//  - the bytes of the serial ports and the frames of the CAN buses (@SYS/uarts.txt and
//    @SYS/canN_stats.txt over MAVLink FTP), which the firmware counts since the last read;
//  - the nodes of the DroneCAN buses, listening to their NodeStatus (MAV_CMD_CAN_FORWARD with
//    a filter, one bus at a time). Nothing is sent on the bus, and never while armed.
// GUI thread.
#pragma once

#include "vehicle/HwMap.h"

#include <QElapsedTimer>
#include <QHash>
#include <QObject>
#include <QSet>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>
#include <QVariantMap>
#include <memory>

namespace corv {

class CommandSender;
class LinkManager;
class MavFtpClient;
class MessageBus;
class ParamStore;
class VehicleHub;

class HwViewController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(HwView)
    QML_SINGLETON
    /// The page is on screen.
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    /// Why there is nothing to draw; empty: the tree is there.
    Q_PROPERTY(QString reason READ reason NOTIFY treeChanged)
    Q_PROPERTY(bool canRead READ canRead NOTIFY treeChanged)
    /// [{id, type, number, devices: [{id}]}]: changes only when a box comes or goes.
    Q_PROPERTY(QVariantList buses READ buses NOTIFY treeChanged)
    /// Of each box, by id: {kind, title, name, detail, state (0 unknown, 1 ok, 2 dead), why, reading}
    /// The sensors on the board: [{key, type, number}], the boxes on the other side of the autopilot.
    Q_PROPERTY(QVariantList inner READ inner NOTIFY treeChanged)
    /// The boxes nothing comes from are left out, and the ports not in use. One that has been heard
    /// since the page opened stays: that it went silent is worth seeing.
    Q_PROPERTY(bool hideSilent READ hideSilent WRITE setHideSilent NOTIFY hideSilentChanged)
    /// The parameters of the selected box, to be set: [{title, port, rows: [{name, label}]}]. Changes with the box, not with the values.
    Q_PROPERTY(QVariantList settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(bool armed READ armed NOTIFY liveChanged)
    Q_PROPERTY(QVariantMap live READ live NOTIFY liveChanged)
    /// {ok, dead, unknown, params, total, silent (boxes hideSilent leaves out)}
    Q_PROPERTY(QVariantMap counts READ counts NOTIFY liveChanged)
    /// The box whose panel is open: "" none, "fc" the autopilot.
    Q_PROPERTY(QString selected READ selected WRITE setSelected NOTIFY selectedChanged)
    /// Of the selected box: that of `live` and facts [{name, value, param}]; of the autopilot sensors and systems too.
    Q_PROPERTY(QVariantMap detail READ detail NOTIFY liveChanged)

public:
    HwViewController(LinkManager *link, MessageBus *bus, CommandSender *cmd, ParamStore *params, VehicleHub *hub, QObject *parent);
    ~HwViewController() override;
    static HwViewController *s_instance;
    static HwViewController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    bool active() const { return m_active; }
    void setActive(bool on);
    QString reason() const { return m_reason; }
    bool canRead() const { return m_canRead; }
    QVariantList buses() const { return m_buses; }
    QVariantList inner() const { return m_inner; }
    bool hideSilent() const { return m_hideSilent; }
    void setHideSilent(bool on);
    QVariantList settings() const { return m_settings; }
    bool armed() const;
    QVariantMap live() const { return m_liveMap; }
    QVariantMap counts() const { return m_counts; }
    QString selected() const { return m_selected; }
    void setSelected(const QString &id);
    QVariantMap detail() const { return m_detail; }
    /// A new link is a new vehicle.
    void reset();

signals:
    void activeChanged();
    void treeChanged();
    void liveChanged();
    void selectedChanged();
    void hideSilentChanged();
    void settingsChanged();

private:
    void tick();
    void rebuild();
    void ask(double now);
    void pollFiles(double now);
    void fileRead(const QString &path, bool ok, const QByteArray &data, const QString &code);
    void listenCan(double now);
    void stopCan();
    void giveBack();
    bool alive() const;
    void setSettings(const hw::Node *box, const hw::Node *port);

    LinkManager *m_link;
    CommandSender *m_cmd;
    ParamStore *m_params;
    VehicleHub *m_hub;
    std::unique_ptr<MavFtpClient> m_ftp;
    QHash<int, hw::Live> m_live;       // by system id

    bool m_active = false, m_canRead = false;
    QString m_reason, m_selected, m_signature;
    QVariantList m_buses, m_inner, m_settings;
    bool m_hideSilent = true;
    QSet<QString> m_heard;             // the boxes that have been active since the page opened
    QVariantMap m_liveMap, m_counts, m_detail;
    QTimer m_timer;

    // Of the vehicle the page is open on
    int m_sys = 0, m_comp = 1;
    double m_openAt = -1;
    bool m_asked = false;
    QList<uint32_t> m_rates;
    QStringList m_files;               // still to read in this round
    double m_nextRound = 0;
    QHash<QString, double> m_readAt;   // the last good read of each file
    QHash<QString, int> m_failed;      // in a row
    QHash<int, QMap<QString, quint64>> m_canCounts;
    int m_canBus = -1;                 // forwarded now, 0-based
    double m_canSince = 0, m_canSent = 0;
};

} // namespace corv
