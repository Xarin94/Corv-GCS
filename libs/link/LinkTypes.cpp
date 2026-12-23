#include "link/LinkTypes.h"

namespace corv::linktype {

const QList<LinkType> &all()
{
    static const QList<LinkType> types = {
        {"mavlink-serial", Protocol::Mavlink, Medium::Serial, "MAVLink Serial", "", 57600, ""},
        {"mavlink-udp", Protocol::Mavlink, Medium::Udp, "MAVLink UDP", "0.0.0.0", 14550, ""},
        {"mavlink-tcp", Protocol::Mavlink, Medium::Tcp, "MAVLink TCP", "127.0.0.1", 5760, ""},
        {"mavlink-lte", Protocol::Mavlink, Medium::Relay, "MAVLink LTE", "", 0, ""},
        {"msp-serial", Protocol::Msp, Medium::Serial, "MSP Serial (INAV / Betaflight)", "", 115200, ""},
        {"msp-tcp", Protocol::Msp, Medium::Tcp, "MSP TCP (INAV SITL)", "127.0.0.1", 5760, ""},
        {"dji-serial", Protocol::Dji, Medium::Serial, "DJI Bluetooth / serial", "", 0,
         "Telemetry from the bridge app on the DJI controller, as a Bluetooth serial port. The link only listens: nothing is sent to the aircraft."},
#ifndef Q_OS_ANDROID   // through adb, which a phone or tablet does not have
        {"dji-tcp", Protocol::Dji, Medium::Tcp, "DJI USB (ADB)", "127.0.0.1", 14652,
         "USB cable to the DJI controller, with USB debugging on and CORV Sniffer open. The FPV button shows its live view over the same cable. The link only listens: nothing is sent to the aircraft."},
#endif
        {"dji-udp", Protocol::Dji, Medium::Udp, "DJI Wi-Fi (UDP)", "", 14651,
         "Write this PC's address and port in the bridge app. The link only listens: nothing is sent to the aircraft."},
    };
    return types;
}

const LinkType *find(const QString &id)
{
    for (const LinkType &t : all())
        if (id == QLatin1String(t.id)) return &t;
    return nullptr;
}

Protocol protocolOf(const QString &id)
{
    const LinkType *t = find(id);
    return t ? t->protocol : Protocol::None;
}

} // namespace corv::linktype
