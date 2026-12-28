// Multi-vehicle support tests:
//   - mav::targetSystem() extraction for unicast vs broadcast messages
//   - automatic default primary selection whenever 1 vehicle is present (and on link close)
//   - multi-vehicle telemetry isolation, distinct non-red list colors, shared SceneOrigin, and per-vehicle trails
//   - multi-peer UDP unicast routing, GPS_RTCM_DATA broadcast to all vehicles, and duplicate SYS ID rejection
//   - ParamStore per-vehicle parameter cache isolation and instant swap on selectVehicle()
#include "link/LinkManager.h"
#include "link/Mavlink.h"
#include "link/MavlinkParser.h"
#include "link/MessageBus.h"
#include "vehicle/CommandSender.h"
#include "vehicle/ParamStore.h"
#include "vehicle/VehicleHub.h"

#include <QNetworkDatagram>
#include <QSignalSpy>
#include <QTest>
#include <QUdpSocket>
#include <cmath>
#include <cstring>

using namespace corv;
using namespace Qt::StringLiterals;

namespace {

mavlink_message_t makeHeartbeat(uint8_t sysId, uint8_t type = MAV_TYPE_QUADROTOR, uint32_t customMode = 0, bool armed = false)
{
    mavlink_message_t m{};
    uint8_t baseMode = MAV_MODE_FLAG_CUSTOM_MODE_ENABLED;
    if (armed) baseMode |= MAV_MODE_FLAG_SAFETY_ARMED;
    mavlink_msg_heartbeat_pack(sysId, MAV_COMP_ID_AUTOPILOT1, &m, type, MAV_AUTOPILOT_ARDUPILOTMEGA,
                               baseMode, customMode, MAV_STATE_ACTIVE);
    return m;
}

mavlink_message_t makeGlobalPos(uint8_t sysId, double lat, double lon, double altMsl, double relAlt = 50.0)
{
    mavlink_message_t m{};
    mavlink_msg_global_position_int_pack(sysId, MAV_COMP_ID_AUTOPILOT1, &m, 1000,
                                         int32_t(std::lround(lat * 1e7)), int32_t(std::lround(lon * 1e7)),
                                         int32_t(std::lround(altMsl * 1000.0)), int32_t(std::lround(relAlt * 1000.0)),
                                         0, 0, 0, 0);
    return m;
}

mavlink_message_t makeHomePos(uint8_t sysId, double lat, double lon, double altMsl)
{
    mavlink_message_t m{};
    const float q[4] = {1, 0, 0, 0};
    mavlink_msg_home_position_pack(sysId, MAV_COMP_ID_AUTOPILOT1, &m,
                                   int32_t(std::lround(lat * 1e7)), int32_t(std::lround(lon * 1e7)),
                                   int32_t(std::lround(altMsl * 1000.0)),
                                   0, 0, 0, q, 0, 0, 0, 0);
    return m;
}

mavlink_message_t makeParamValue(uint8_t sysId, const char *name, float val, uint16_t count = 2, uint16_t idx = 0)
{
    mavlink_message_t m{};
    char id[16] = {};
    const std::size_t n = std::min<std::size_t>(std::strlen(name), 16);
    std::memcpy(id, name, n);
    mavlink_msg_param_value_pack(sysId, MAV_COMP_ID_AUTOPILOT1, &m, id, val, MAV_PARAM_TYPE_REAL32, count, idx);
    return m;
}

void injectMsg(LinkManager &link, const mavlink_message_t &msg, int linkId)
{
    MavMessage mm;
    mm.msg = msg;
    mm.linkId = linkId;
    link.injectLive(mm, u"ep-%1"_s.arg(linkId), u"UDP :%1"_s.arg(14549 + linkId));
}

bool decodeFirstFrame(const QByteArray &datagram, mavlink_message_t &out)
{
    mavlink_status_t st{};
    for (char c : datagram) {
        if (mavlink_frame_char_buffer(&out, &st, uint8_t(c), &out, &st) == MAVLINK_FRAMING_OK)
            return true;
    }
    return false;
}

} // namespace

class TstMultiVehicle : public QObject
{
    Q_OBJECT

private slots:
    void targetSystemExtraction()
    {
        mavlink_message_t cmd{};
        mavlink_msg_command_long_pack(255, 190, &cmd, 7, 1, MAV_CMD_COMPONENT_ARM_DISARM, 0, 1, 0, 0, 0, 0, 0, 0);
        QCOMPARE(int(mav::targetSystem(cmd)), 7);

        mavlink_message_t pr{};
        mavlink_msg_param_request_read_pack(255, 190, &pr, 3, 1, "SR0_EXTRA1", -1);
        QCOMPARE(int(mav::targetSystem(pr)), 3);

        mavlink_message_t rc{};
        uint16_t ch[8] = {};
        mavlink_msg_rc_channels_override_pack(255, 190, &rc, 9, 1, ch[0], ch[1], ch[2], ch[3], ch[4], ch[5], ch[6], ch[7],
                                              0, 0, 0, 0, 0, 0, 0, 0, 0, 0);
        QCOMPARE(int(mav::targetSystem(rc)), 9);

        mavlink_message_t rtcm{};
        uint8_t data[180] = {0xD3, 0x00, 0x04};
        mavlink_msg_gps_rtcm_data_pack(255, 190, &rtcm, 0, 3, data);
        QCOMPARE(int(mav::targetSystem(rtcm)), 0);

        const mavlink_message_t hb = makeHeartbeat(5);
        QCOMPARE(int(mav::targetSystem(hb)), 0);
    }

    void defaultSingleVehiclePrimaryAndFallback()
    {
        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);

        QVERIFY(hub.fleetSnapshot()->empty());
        QCOMPARE(hub.selectedSystemId(), 1);

        // Single vehicle (SYS 7) connects on link 1 -> automatically selected as primary
        emit link.linkOpened(1, QLatin1String(LinkManager::kMavlinkUdp), u"UDP"_s, u"UDP :14550"_s);
        injectMsg(link, makeHeartbeat(7, MAV_TYPE_FIXED_WING), 1);

        QCOMPARE(hub.selectedSystemId(), 7);
        QCOMPARE(hub.snapshot()->systemId, 7);
        QCOMPARE(hub.snapshot()->vehicleType, int(MAV_TYPE_FIXED_WING));
        QCOMPARE(int(hub.fleetSnapshot()->size()), 1);
        QVERIFY(hub.fleetSnapshot()->front().selected);

        // Second vehicle (SYS 3) connects on link 2 -> SYS 7 stays primary until switched or closed
        emit link.linkOpened(2, QLatin1String(LinkManager::kMavlinkUdp), u"UDP"_s, u"UDP :14551"_s);
        injectMsg(link, makeHeartbeat(3, MAV_TYPE_QUADROTOR), 2);
        QCOMPARE(int(hub.fleetSnapshot()->size()), 2);
        QCOMPARE(hub.selectedSystemId(), 7);

        // Link 1 closes -> only SYS 3 remains, so SYS 3 automatically becomes the primary vehicle
        emit link.linkClosed(1);
        QCOMPARE(int(hub.fleetSnapshot()->size()), 1);
        QCOMPARE(hub.selectedSystemId(), 3);
        QCOMPARE(hub.snapshot()->systemId, 3);
        QVERIFY(hub.fleetSnapshot()->front().selected);
    }

    void fleetIsolationSharedOriginAndTrails()
    {
        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);

        emit link.linkOpened(1, QLatin1String(LinkManager::kMavlinkUdp), u"UDP"_s, u"UDP :14550"_s);
        injectMsg(link, makeHeartbeat(1, MAV_TYPE_FIXED_WING), 1);
        injectMsg(link, makeHeartbeat(2, MAV_TYPE_QUADROTOR), 1);

        // Both vehicles get distinct non-red assigned list colors
        auto fleet = hub.fleetSnapshot();
        QCOMPARE(int(fleet->size()), 2);
        const QColor c1 = (*fleet)[0].color;
        const QColor c2 = (*fleet)[1].color;
        QVERIFY(c1 != c2);
        QVERIFY(c1 != QColor(255, 59, 48));
        QVERIFY(c2 != QColor(255, 59, 48));

        // Home positions ~2 km apart share the same SceneOrigin without bumping sceneOriginEpoch
        injectMsg(link, makeHomePos(1, 47.2600, 11.3400, 580.0), 1);
        const int epochAfterV1Home = hub.snapshot()->sceneOriginEpoch;
        const LatLon originAfterV1 = hub.snapshot()->sceneOrigin;

        injectMsg(link, makeHomePos(2, 47.2720, 11.3550, 590.0), 1);
        QCOMPARE(hub.snapshot()->sceneOriginEpoch, epochAfterV1Home);

        // Feed distinct trajectories to SYS 1 (alt 700 m) and SYS 2 (alt 850 m)
        injectMsg(link, makeGlobalPos(1, 47.2600, 11.3400, 700.0), 1);
        injectMsg(link, makeGlobalPos(1, 47.2610, 11.3410, 705.0), 1);
        injectMsg(link, makeGlobalPos(2, 47.2720, 11.3550, 850.0), 1);
        injectMsg(link, makeGlobalPos(2, 47.2730, 11.3560, 860.0), 1);

        QCOMPARE(hub.selectedSystemId(), 1);
        QVERIFY(std::abs(hub.snapshot()->rawAlt - 705.0) < 0.01);

        fleet = hub.fleetSnapshot();
        QCOMPARE(int((*fleet)[0].trail->size()), 2);
        QCOMPARE(int((*fleet)[1].trail->size()), 2);

        // Switch primary selection to SYS 2: snapshot immediately swaps, SceneOrigin stays identical
        hub.selectVehicle(2);
        QCOMPARE(hub.selectedSystemId(), 2);
        QCOMPARE(hub.snapshot()->systemId, 2);
        QCOMPARE(hub.snapshot()->vehicleType, int(MAV_TYPE_QUADROTOR));
        QVERIFY(std::abs(hub.snapshot()->rawAlt - 860.0) < 0.01);
        QCOMPARE(hub.snapshot()->sceneOriginEpoch, epochAfterV1Home);
        QCOMPARE(hub.snapshot()->sceneOrigin.lat, originAfterV1.lat);
        QCOMPARE(hub.snapshot()->sceneOrigin.lon, originAfterV1.lon);

        fleet = hub.fleetSnapshot();
        QVERIFY(!(*fleet)[0].selected);
        QVERIFY((*fleet)[1].selected);
    }

    void udpMultiPeerRoutingBroadcastAndDuplicateSysId()
    {
        // Pick a free UDP port on localhost
        quint16 gcsPort = 0;
        {
            QUdpSocket probe;
            QVERIFY(probe.bind(QHostAddress::LocalHost, 0));
            gcsPort = probe.localPort();
        }

        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);
        QSignalSpy warnSpy(&link, &LinkManager::linkWarning);

        link.open(QLatin1String(LinkManager::kMavlinkUdp), {}, gcsPort);
        QTRY_VERIFY(!link.activeLinks().isEmpty());

        QUdpSocket peer1, peer2, roguePeer;
        QVERIFY(peer1.bind(QHostAddress::LocalHost, 0));
        QVERIFY(peer2.bind(QHostAddress::LocalHost, 0));
        QVERIFY(roguePeer.bind(QHostAddress::LocalHost, 0));

        // Peer 1 sends SYS 1, Peer 2 sends SYS 2 on the same GCS UDP port
        const QByteArray hb1 = MavlinkParser::serialize(makeHeartbeat(1, MAV_TYPE_FIXED_WING));
        const QByteArray hb2 = MavlinkParser::serialize(makeHeartbeat(2, MAV_TYPE_QUADROTOR));
        QVERIFY(peer1.writeDatagram(hb1, QHostAddress::LocalHost, gcsPort) == hb1.size());
        QVERIFY(peer2.writeDatagram(hb2, QHostAddress::LocalHost, gcsPort) == hb2.size());

        QTRY_COMPARE(int(hub.fleetSnapshot()->size()), 2);

        // Drain any initial GCS heartbeat datagrams
        while (peer1.hasPendingDatagrams()) peer1.receiveDatagram();
        while (peer2.hasPendingDatagrams()) peer2.receiveDatagram();

        // Unicast command to SYS 2 must reach ONLY peer2, not peer1
        mavlink_message_t cmd2{};
        mavlink_msg_command_long_pack(mav::kGcsSystemId, mav::kGcsComponentId, &cmd2, 2, 1,
                                      MAV_CMD_REQUEST_AUTOPILOT_CAPABILITIES, 0, 1, 0, 0, 0, 0, 0, 0);
        link.send(cmd2);

        QTRY_VERIFY(peer2.hasPendingDatagrams());
        bool gotCmdOnPeer2 = false;
        while (peer2.hasPendingDatagrams()) {
            QByteArray dg;
            dg.resize(int(peer2.pendingDatagramSize()));
            peer2.readDatagram(dg.data(), dg.size());
            mavlink_message_t rx{};
            if (decodeFirstFrame(dg, rx) && rx.msgid == MAVLINK_MSG_ID_COMMAND_LONG) gotCmdOnPeer2 = true;
        }
        QVERIFY(gotCmdOnPeer2);

        bool gotCmdOnPeer1 = false;
        while (peer1.hasPendingDatagrams()) {
            QByteArray dg;
            dg.resize(int(peer1.pendingDatagramSize()));
            peer1.readDatagram(dg.data(), dg.size());
            mavlink_message_t rx{};
            if (decodeFirstFrame(dg, rx) && rx.msgid == MAVLINK_MSG_ID_COMMAND_LONG) gotCmdOnPeer1 = true;
        }
        QVERIFY(!gotCmdOnPeer1);

        // GPS_RTCM_DATA broadcast must reach ALL vehicles (both peer1 and peer2)
        mavlink_message_t rtcm{};
        uint8_t rtcmPayload[180] = {0xD3, 0x00, 0x02, 0x4C, 0xE0};
        mavlink_msg_gps_rtcm_data_pack(mav::kGcsSystemId, mav::kGcsComponentId, &rtcm, 0, 5, rtcmPayload);
        link.sendBroadcast(rtcm);

        auto waitForMsg = [](QUdpSocket &sock, uint32_t msgId) {
            for (int attempt = 0; attempt < 25; ++attempt) {
                while (sock.hasPendingDatagrams()) {
                    QByteArray dg;
                    dg.resize(int(sock.pendingDatagramSize()));
                    sock.readDatagram(dg.data(), dg.size());
                    mavlink_message_t rx{};
                    if (decodeFirstFrame(dg, rx) && rx.msgid == msgId) return true;
                }
                QTest::qWait(10);
            }
            return false;
        };
        QVERIFY(waitForMsg(peer1, MAVLINK_MSG_ID_GPS_RTCM_DATA));
        QVERIFY(waitForMsg(peer2, MAVLINK_MSG_ID_GPS_RTCM_DATA));

        // Duplicate SYS ID 1 from roguePeer must be rejected with a linkWarning and never overwrite SYS 1's vehicleType
        const QByteArray rogueHb = MavlinkParser::serialize(makeHeartbeat(1, MAV_TYPE_GROUND_ROVER));
        QVERIFY(roguePeer.writeDatagram(rogueHb, QHostAddress::LocalHost, gcsPort) == rogueHb.size());

        QTRY_VERIFY(warnSpy.count() >= 1);
        QVERIFY(warnSpy.first().first().toString().contains(u"SYS ID 1"_s));
        hub.selectVehicle(1);
        QCOMPARE(hub.snapshot()->vehicleType, int(MAV_TYPE_FIXED_WING));

        link.disconnectLink();
    }

    /// The radio and the cellular module of a link speak with a SYS ID of their own (51 / 68), the same on every
    /// link: what they say is of the vehicles on that link, and two of them are not a duplicate.
    void radioAndModuleOfEachLink()
    {
        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);
        QSignalSpy warnSpy(&link, &LinkManager::linkWarning);
        const auto radio = [](uint8_t rssi) {
            mavlink_message_t m{};
            mavlink_msg_radio_status_pack(51, 68, &m, rssi, 150, 100, 40, 40, 0, 0);
            return m;
        };
        const auto module = [](uint32_t eci) {
            mavlink_message_t m{};
            const uint32_t nbEarfcn[4] = {};
            const uint16_t nbPci[4] = {65535, 65535, 65535, 65535};
            const int16_t nbRsrp[4] = {32767, 32767, 32767, 32767};
            mavlink_msg_corv_cell_info_pack(51, 68, &m, eci, 100, 6300, 2, nbEarfcn, 222, 10, 12, -90, -60, nbPci, nbRsrp, -9, 14, 20, 4, 0);
            return m;
        };
        const auto of = [&hub](int sysId) {
            hub.selectVehicle(sysId);
            return hub.snapshot();
        };
        injectMsg(link, radio(77), 1);   // before any vehicle: nobody's, and not a vehicle
        QCOMPARE(int(hub.fleetSnapshot()->size()), 0);
        injectMsg(link, makeHeartbeat(1), 1);
        injectMsg(link, makeHeartbeat(2), 2);
        injectMsg(link, radio(200), 1);
        injectMsg(link, module(256 * 1000 + 1), 1);
        injectMsg(link, radio(80), 2);
        injectMsg(link, module(256 * 2000 + 2), 2);
        QCOMPARE(int(hub.fleetSnapshot()->size()), 2);
        QCOMPARE(of(1)->rssi, std::optional<int>(200));
        QCOMPARE(of(2)->rssi, std::optional<int>(80));
        QVERIFY(of(1)->cell.valid);
        QCOMPARE(int(of(1)->cell.enb), 1000);
        QCOMPARE(int(of(2)->cell.enb), 2000);
        QCOMPARE(of(1)->linkId, 1);
        QCOMPARE(warnSpy.count(), 0);

        // A vehicle that has 51 for itself keeps its own link, whatever the radios of the others say
        injectMsg(link, makeHeartbeat(51), 3);
        injectMsg(link, radio(120), 1);
        QCOMPARE(of(51)->linkId, 3);
        QVERIFY(!of(51)->rssi);
        QCOMPARE(of(1)->rssi, std::optional<int>(120));
        QCOMPARE(warnSpy.count(), 0);
    }

    /// TELEMETRY FORWARD -> WebSocket: ArduPilot vehicles only, and only their own frames, both ways.
    void arduPilotForward()
    {
        quint16 port = 0, djiPort = 0;
        {
            QUdpSocket a, b;
            QVERIFY(a.bind(QHostAddress::LocalHost, 0) && b.bind(QHostAddress::LocalHost, 0));
            port = a.localPort();
            djiPort = b.localPort();
        }
        MessageBus bus;
        LinkManager link(&bus);
        QSignalSpy all(&link, &LinkManager::rawFrame), ardu(&link, &LinkManager::arduPilotFrame);
        link.open(QLatin1String(LinkManager::kMavlinkUdp), {}, port);
        QTRY_VERIFY(!link.activeLinks().isEmpty());

        QUdpSocket copter, px4;
        QVERIFY(copter.bind(QHostAddress::LocalHost, 0) && px4.bind(QHostAddress::LocalHost, 0));
        const auto from = [&](QUdpSocket &s, const mavlink_message_t &m) { s.writeDatagram(MavlinkParser::serialize(m), QHostAddress::LocalHost, port); };
        mavlink_message_t hbPx4{}, hbGimbal{};
        mavlink_msg_heartbeat_pack(2, MAV_COMP_ID_AUTOPILOT1, &hbPx4, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_PX4, 0, 0, MAV_STATE_ACTIVE);
        mavlink_msg_heartbeat_pack(1, MAV_COMP_ID_GIMBAL, &hbGimbal, MAV_TYPE_GIMBAL, MAV_AUTOPILOT_INVALID, 0, 0, MAV_STATE_ACTIVE);

        from(copter, makeGlobalPos(1, 45, 9, 100));   // before its heartbeat: not known what it is
        QTRY_COMPARE(all.count(), 1);
        QCOMPARE(ardu.count(), 0);
        from(copter, makeHeartbeat(1));
        from(copter, hbGimbal);                        // a component without an autopilot changes nothing
        from(copter, makeGlobalPos(1, 45, 9, 100));
        QTRY_COMPARE(all.count(), 4);
        QCOMPARE(ardu.count(), 3);
        QCOMPARE(ardu.last().at(0).toInt(), 1);
        QCOMPARE(ardu.last().at(1).toByteArray(), all.last().at(0).toByteArray());
        from(px4, hbPx4);
        from(px4, makeGlobalPos(2, 45, 9, 100));
        QTRY_COMPARE(all.count(), 6);
        QCOMPARE(ardu.count(), 3);

        const auto param = [](uint8_t target) {
            mavlink_message_t m{};
            mavlink_msg_param_request_read_pack(255, 190, &m, target, 1, "SR0_EXTRA1", -1);
            return MavlinkParser::serialize(m);
        };
        const auto params = [](QUdpSocket &s) {        // how many PARAM_REQUEST_READ have come
            QTest::qWait(150);
            int n = 0;
            while (s.hasPendingDatagrams()) {
                mavlink_message_t rx{};
                if (decodeFirstFrame(s.receiveDatagram().data(), rx) && rx.msgid == MAVLINK_MSG_ID_PARAM_REQUEST_READ) ++n;
            }
            return n;
        };
        link.sendToArduPilot(1, param(1));
        QCOMPARE(params(copter), 1);
        QCOMPARE(params(px4), 0);
        link.sendToArduPilot(1, param(2));             // for another vehicle
        link.sendToArduPilot(2, param(2));             // not an ArduPilot
        link.sendToArduPilot(3, param(3));             // nobody
        link.sendToArduPilot(1, "not MAVLink");
        QCOMPARE(params(copter), 0);
        QCOMPARE(params(px4), 0);
        link.setGcsMuted(true);
        link.sendToArduPilot(1, param(1));
        QCOMPARE(params(copter), 0);
        link.setGcsMuted(false);

        // The SYS ID taken over by another kind of autopilot
        mavlink_msg_heartbeat_pack(1, MAV_COMP_ID_AUTOPILOT1, &hbPx4, MAV_TYPE_QUADROTOR, MAV_AUTOPILOT_GENERIC, 0, 0, MAV_STATE_ACTIVE);
        from(copter, hbPx4);
        QTRY_COMPARE(all.count(), 7);
        QCOMPARE(ardu.count(), 3);
        link.sendToArduPilot(1, param(1));
        QCOMPARE(params(copter), 0);
        link.disconnectLink();
    }

    void paramStorePerVehicleIsolation()
    {
        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);
        CommandSender cmd(&link, &bus, &hub);
        ParamStore store(&link, &bus, &cmd, &hub);

        emit link.linkOpened(1, QLatin1String(LinkManager::kMavlinkUdp), u"UDP"_s, u"UDP :14550"_s);
        injectMsg(link, makeHeartbeat(1, MAV_TYPE_FIXED_WING), 1);
        injectMsg(link, makeHeartbeat(2, MAV_TYPE_QUADROTOR), 1);
        QCOMPARE(hub.selectedSystemId(), 1);

        // SYS 1 and SYS 2 send different values for the same parameter name simultaneously
        injectMsg(link, makeParamValue(1, "RTL_ALT", 12000.0f, 1, 0), 1);
        injectMsg(link, makeParamValue(2, "RTL_ALT", 4500.0f, 1, 0), 1);

        QTRY_VERIFY(store.find(u"RTL_ALT"_s) != nullptr);
        QCOMPARE(store.find(u"RTL_ALT"_s)->value, 12000.0);

        // Switching to SYS 2 immediately swaps ParamStore to SYS 2's cached parameters
        hub.selectVehicle(2);
        QTRY_VERIFY(store.find(u"RTL_ALT"_s) != nullptr && store.find(u"RTL_ALT"_s)->value == 4500.0);

        // Switching back to SYS 1 restores SYS 1's cached parameters
        hub.selectVehicle(1);
        QTRY_VERIFY(store.find(u"RTL_ALT"_s) != nullptr && store.find(u"RTL_ALT"_s)->value == 12000.0);
    }

    // LOG REPLAY: the whole flight is there from the load on, and a seek (resetTelemetry) leaves it alone
    void recordedTrailOutlivesSeek()
    {
        MessageBus bus;
        LinkManager link(&bus);
        VehicleHub hub(&link);
        const auto replay = [&](const mavlink_message_t &msg) {
            MavMessage mm;
            mm.msg = msg;
            mm.replay = true;
            link.injectReplay(mm);
        };
        std::vector<TrailPoint> flight;
        for (int i = 0; i < 100; ++i) flight.push_back({47.0 + i * 1e-4, 11.0, 600.f});
        flight.push_back(flight.back());   // parked: thinned out but for the last

        link.setReplayActive(true);
        hub.setMode(u"REPLAY"_s);
        hub.setRecordedTrails({{1, flight}, {2, {{47.0, 11.1, 700.f}, {47.1, 11.1, 700.f}}}});
        hub.resetTelemetry();
        QVERIFY(hub.fleetSnapshot()->empty());
        const auto whole = hub.snapshot()->recordedTrail;
        QVERIFY(whole);
        QCOMPARE(int(whole->size()), 101);

        for (int seek = 0; seek < 3; ++seek) {
            replay(makeHeartbeat(1));
            replay(makeGlobalPos(1, 47.0 + seek * 3e-3, 11.0, 600.0));
            QCOMPARE(int(hub.fleetSnapshot()->size()), 1);
            QCOMPARE(hub.snapshot()->recordedTrail, whole);
            QCOMPARE(hub.fleetSnapshot()->front().trail, whole);
            hub.resetTelemetry();
            QCOMPARE(hub.snapshot()->recordedTrail, whole);
        }

        // The second vehicle of the log has its own
        replay(makeHeartbeat(1));
        replay(makeHeartbeat(2));
        hub.selectVehicle(2);
        QCOMPARE(int(hub.snapshot()->recordedTrail->size()), 2);

        hub.setMode(u"LIVE"_s);
        QVERIFY(!hub.snapshot()->recordedTrail);
        hub.setMode(u"REPLAY"_s);
        QVERIFY(!hub.snapshot()->recordedTrail);
    }
};

QTEST_GUILESS_MAIN(TstMultiVehicle)
#include "tst_multivehicle.moc"
