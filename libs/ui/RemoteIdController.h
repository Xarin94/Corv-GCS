// RemoteIdController.h - SETUP → DRONE ID (QML singleton "RemoteId").
//
// The Remote ID identity goes to the vehicle as the GCS messages of ArduPilot's
// AP_OpenDroneID: OPEN_DRONE_ID_BASIC_ID (UA type, ID type, UAS ID),
// OPEN_DRONE_ID_OPERATOR_ID and OPEN_DRONE_ID_SELF_ID. A vehicle with the
// Wi-Fi broadcast of the S31 ArduPilot port keeps them across reboots and
// shows them in @SYS/persistent.parm, read back here over MAVFTP; another
// vehicle forgets them at its next boot. The EU operator registration number
// is checked here with its secret characters, which never leave the GCS.
//
// The DID_ parameters are read and written by the page through SetupCfg;
// setBroadcast() writes DID_ENABLE and DID_WIFI_MODE and offers the reboot
// DID_WIFI_MODE needs. GUI thread.
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QVariantMap>
#include <memory>

namespace corv {

class CommandSender;
class LinkManager;
class MavFtpClient;
class MessageBus;
class ParamStore;
class VehicleHub;

class RemoteIdController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(RemoteId)
    QML_SINGLETON
    /// What the vehicle keeps: {read, any, locked, idType, uaType, uasId, operatorId, selfId}
    Q_PROPERTY(QVariantMap stored READ stored NOTIFY storedChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(bool statusOk READ statusOk NOTIFY statusChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY statusChanged)

public:
    RemoteIdController(LinkManager *link, MessageBus *bus, CommandSender *cmd, ParamStore *params, VehicleHub *hub,
                       QObject *parent = nullptr);
    ~RemoteIdController() override;

    static RemoteIdController *s_instance;
    static RemoteIdController *create(QQmlEngine *, QJSEngine *) { QJSEngine::setObjectOwnership(s_instance, QJSEngine::CppOwnership); return s_instance; }

    /// The operator ID as typed: {empty, euFormat, checked, checksumOk, tooLong, broadcast, message}
    Q_INVOKABLE QVariantMap checkOperatorId(const QString &text) const;
    /// @SYS/persistent.parm over MAVFTP into `stored`.
    Q_INVOKABLE void readStored();
    /// The three identity messages, repeated, then read back.
    Q_INVOKABLE void sendIds(int idType, int uaType, const QString &uasId, const QString &operatorId, const QString &selfId);
    /// DID_ENABLE and DID_WIFI_MODE (on: `mode` 1 or 2; off: 0 and 0), then the reboot.
    Q_INVOKABLE void setBroadcast(bool on, int mode);
    /// DID_OPTIONS bit 3: the vehicle removes the stored Basic ID (unless locked), operator ID and self ID.
    Q_INVOKABLE void forgetStored();

    QVariantMap stored() const { return m_stored; }
    QString status() const { return m_status; }
    bool statusOk() const { return m_statusOk; }
    bool busy() const { return m_busy; }

signals:
    void storedChanged();
    void statusChanged();

private:
    bool connected() const;
    void setStatus(const QString &text, bool ok, bool busy = false);
    void sendRound(uint8_t target, int idType, int uaType, const QByteArray &uasId, const QByteArray &operatorId, const QByteArray &selfId);
    void offerReboot(const QString &why);

    LinkManager *m_link;
    MessageBus *m_bus;
    CommandSender *m_cmd;
    ParamStore *m_params;
    VehicleHub *m_hub;
    std::unique_ptr<MavFtpClient> m_ftp;
    uint8_t m_ftpTarget = 0;
    QVariantMap m_stored;
    QString m_status;
    bool m_statusOk = false;
    bool m_busy = false;
};

} // namespace corv
