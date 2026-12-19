// DjiSession.h - DJI telemetry adapter (Air 3S and the drones of its generation).
// Link thread.
//
// Like MspSession, a ProtocolSession: it decodes the vehicle's own protocol and hands
// on synthetic MAVLink, so nothing downstream knows DUML exists. Unlike MSP there is
// nothing to ask for: DJI's flight controller pushes its state and this only listens.
// There is no code here to build a DUML frame, on purpose. What differs from one
// aircraft to another is in DjiAircraft, how the messages are told from those of an
// autopilot in DjiNames.
//
//   03:43 OSD general   ~10 Hz  HEARTBEAT, ATTITUDE, GLOBAL_POSITION_INT, VFR_HUD,
//                               GPS_RAW_INT, WIND, STATUSTEXT, AUTOPILOT_VERSION (the aircraft type)
//   03:44 home point     ~2 Hz  HOME_POSITION (and the altitude above sea level)
//   0D:02 battery        ~1 Hz  SYS_STATUS, BATTERY_STATUS
//   0D:03 cell voltages         BATTERY_STATUS
//   0D:01 battery data sheet    SMART_BATTERY_INFO
//   03:51 battery, as the flight controller sees it: the time left, and the
//                               charge while 0D:02 does not come
//   04:05 gimbal                GIMBAL_DEVICE_ATTITUDE_STATUS, GIMBAL_MANAGER_INFORMATION (its limits)
//   02:87 camera lens   ~2 Hz   CAMERA_FOV_STATUS, CAMERA_SETTINGS (which camera, and its zoom)
//   02:8A part of the sensor in use: width, height, mode, and real focal length (exact FOV)
//   02:80 camera status 10 Hz   CAMERA_CAPTURE_STATUS, STORAGE_INFORMATION, mode for CAMERA_SETTINGS
//   02:84 media saved           CAMERA_IMAGE_CAPTURED
//   02:81 camera settings       CAMERA_FOV_STATUS (older 91 B layout); 104 B exposure layout
//   09:08, 09:75, 51:04 radio   RADIO_STATUS, link quality (SYS_STATUS.drop_rate_comm)
//   06:AE RC sticks/switches    RC_CHANNELS
//   11:08 AirSense ADS-B        ADSB_VEHICLE
//   24:08 obstacle map  10 Hz   OBSTACLE_DISTANCE, DISTANCE_SENSOR (above; below while the flight log
//                               does not have it); in flight only
//   03:D7, 03:8F flight log     DISTANCE_SENSOR (the sensor under the aircraft); SERVO_OUTPUT_RAW, ESC_TELEMETRY_1_TO_4 (the four motors);
//                               SCALED_IMU, SCALED_IMU2 (with the compass), SCALED_PRESSURE, VIBRATION;
//                               the DOPs and accuracies of GPS_RAW_INT; the load of SYS_STATUS;
//                               DEBUG_VECT, NAMED_VALUE_* (the navigation filter, see dji::)
//   00:10 temperatures          MCU_STATUS
//
// The layouts are not published by DJI: docs/dji.md says where each field comes
// from and which are confirmed. A frame whose values make no sense is dropped and
// counted, never shown: another model may well use another layout.
#pragma once

#include "link/ProtocolSession.h"
#include "link/dji/DjiAircraft.h"
#include "link/dji/DjiNames.h"
#include "link/dji/DumlParser.h"

#include <QHash>
#include <QList>
#include <QString>
#include <array>
#include <functional>
#include <optional>

namespace corv {

class DjiSession : public ProtocolSession
{
public:
    using ClockFn = std::function<qint64()>;

    /// `systemId`: the MAVLink one the messages carry, DJI aircraft having none.
    explicit DjiSession(MessageFn message, uint8_t systemId = dji::kFirstSystemId, ClockFn clock = {});

    void push(const QByteArray &bytes) override { m_parser.push(bytes); }
    QString trouble(const QString &link, qint64 bytes, quint64 decoded) const override;
    QString diagnostics() const override;

    void onFrame(const DumlFrame &f);

    const DumlParser &parser() const { return m_parser; }
    quint64 osdFrames() const { return m_osdOk; }       // OSD frames understood
    quint64 rejected() const { return m_rejected; }     // known commands with values that make no sense
    /// The commands heard and their payload lengths, most frequent first: "03:43 x98 85B, ..."
    QString summary(int most = 14) const;

private:
    struct Heard {
        quint64 count = 0;
        qsizetype length = 0;
    };

    void osd(const QByteArray &p);
    void home(const QByteArray &p);
    void batteryDynamic(const QByteArray &p, bool reply);
    void batteryCells(const QByteArray &p, bool reply);
    void batteryFlight(const QByteArray &p);
    void batterySheet(const QByteArray &p, bool reply);
    void camera(const QByteArray &p);
    void cameraStatus(const QByteArray &p);
    void cameraFileSaved(const QByteArray &p);
    void lens(const QByteArray &p);
    void sensorArea(const QByteArray &p);
    void emitFov(double hfovDeg, int camera);
    void radioQuality(const QByteArray &p);
    void radioBars(int bars);
    void emitRadioStatus();
    void rcChannels(const QByteArray &p);
    void adsb(const QByteArray &p);
    void gimbal(const QByteArray &p);
    void obstacles(const QByteArray &p);
    void groundSensor(const QByteArray &record);
    void emitDistance(bool up, int mm);
    void flightLog(const QByteArray &p);
    void record(int type, quint32 tick, const QByteArray &data);
    void motors(const QByteArray &record);
    void imu(int which, quint32 tick, const QByteArray &record);
    void vibration(quint32 tick, const std::array<double, 3> &acc);
    void gnss(quint32 tick, const QByteArray &record);
    void satellites(const QByteArray &record);
    void filter(quint32 tick, const QByteArray &record);
    void filterAgainstGnss();
    void temperatures(const QByteArray &p);
    void emitVect(const char *name, double x, double y, double z);
    void emitNamed(const char *name, double value);

    void events(int action, int startFail, int droneType);
    void emitHeartbeat();
    void emitVersion();
    void emitGps(double vn, double ve);
    void emitSysStatus();
    void emitBattery();
    void emitBatteryInfo();
    void say(uint8_t severity, const QString &text);
    void reject(const char *what, const QByteArray &p);
    void emitMsg(const mavlink_message_t &m) { if (m_message) m_message(m); }
    /// True when `everyMs` went by since the last time it was.
    bool due(qint64 &last, qint64 everyMs) const;

    MessageFn m_message;
    uint8_t m_sys;
    ClockFn m_clock;
    DumlParser m_parser;
    mavlink_status_t m_tx{};   // a sequence of its own
    QHash<quint16, Heard> m_heard;
    quint64 m_osdOk = 0, m_rejected = 0;

    // Last OSD
    bool m_hasOsd = false;
    quint32 m_state = 0;
    int m_mode = 0;
    bool m_armed = false, m_inAir = false, m_rcLost = false;
    bool m_hasPosition = false, m_gpsUsed = false;
    qint32 m_lat = 0, m_lon = 0;
    double m_height = 0;          // m above the take-off point
    double m_yaw = 0;             // deg from the north
    qint64 m_osdAt = 0;
    int m_sats = 255;             // 255 = not known
    int m_action = 0, m_startFail = 0;
    int m_droneType = 0;
    const dji::Aircraft *m_aircraft = nullptr;   // null: not in the table
    quint32 m_warned = 0;

    // Flight log: the aircraft's clock at the last record taken of each type
    QHash<int, quint32> m_logTick;
    struct Gnss {
        quint32 tick = 0;
        double lat = 0, lon = 0;      // rad
        std::array<double, 3> vel{};  // NED, m/s
        double hdop = 0, vdop = 0, hAcc = 0, vAcc = 0, velAcc = 0;
        int fix = 0, sats = 0;
        qint64 at = 0;                // arrival; 0 = never
    } m_gnss, m_gnssBefore;
    struct Filter {
        quint32 tick = 0;
        std::array<double, 3> pos{}, vel{};
        double height = 0;            // less the barometer's, m; NaN = not known
    };
    std::optional<Filter> m_filter;   // waiting for the GNSS reading after it
    struct Reference {
        double lat = 0, lon = 0, north = 0, east = 0;
    };
    std::optional<Reference> m_filterZero;   // where the filter's zero is on the GNSS
    std::optional<double> m_baroAlt;
    qint64 m_baroAt = 0;
    std::optional<quint32> m_vibeTick;
    std::array<double, 3> m_vibeMean{}, m_vibeVar{};
    double m_cpuLoad = 0;         // %
    qint64 m_cpuAt = 0;

    // Motors
    uint16_t m_escCount = 0;

    // The ground below: when the sensor's own record last came, and when a distance last went out
    // (0: none since the last "nothing there" for want of readings)
    qint64 m_groundRecordAt = 0, m_groundSentAt = 0;

    // Home
    bool m_homeSet = false;
    qint32 m_homeLat = 0, m_homeLon = 0;
    double m_homeAlt = 0;         // m above sea level

    // Battery
    int m_packMv = 0, m_currentMa = -1, m_percent = -1, m_cells = 0;
    int m_fullMah = 0, m_leftMah = -1, m_cycles = -1;
    double m_zoom = 0;
    int m_lensAt35 = 0;           // 02:87: its 35 mm equivalent, tenths of mm; 0 = not heard
    quint32 m_zoomHint = 0;
    double m_pictureRatio = 9.0 / 16;   // height over width: 3/4 for photos, 9/16 for video (02:8A)
    double m_sensorHfov = 0, m_sensorVfov = 0;   // exact optical FOV from 02:8A (w, h, focal_um)
    quint32 m_sensorFocalUm = 0;
    int m_cameraMode = 0;         // 0 = photo (CAMERA_MODE_IMAGE), 1 = video (CAMERA_MODE_VIDEO)
    int m_photoBusy = -1, m_videoRec = -1, m_recSec = -1;
    quint32 m_sdFreeMiB = 0;
    int m_lastPhoto = -1;         // number of the last picture saved
    qint64 m_pictureAt = 0, m_captureAt = 0, m_storageAt = 0;

    // Radio link quality (09:08 / 09:75 / 51:04)
    int m_radioLocalPct = -1, m_radioRemotePct = -1;   // 0..100, -1 = not heard
    int m_linkQuality = -1;                            // 0..100, -1 = not heard
    qint64 m_radioAt = 0, m_radioEmitAt = 0, m_rcAt = 0;

    std::optional<double> m_tempC;
    int m_secondsLeft = 0;
    QList<quint16> m_cellMv;

    // When each was last sent or heard
    qint64 m_heartbeatAt = 0, m_hudAt = 0, m_gpsAt = 0, m_windAt = 0, m_homeAt = 0, m_gimbalAt = 0, m_limitsAt = 0, m_infoAt = 0, m_fovAt = 0, m_motorsAt = 0, m_pressureAt = 0, m_vibeAt = 0, m_versionAt = 0;
    qint64 m_batteryHeard = 0, m_cellsHeard = 0;   // 0D:02, 0D:03
    qint64 m_chargeAt = 0;                         // the charge, from either source
};

} // namespace corv
