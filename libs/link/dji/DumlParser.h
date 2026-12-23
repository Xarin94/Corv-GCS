// DumlParser.h - DJI DUML v1 frames from the bridge on the controller. Link thread.
//
// The Android bridge (Dji-mavlink) listens to DJI Fly's local DUML stream and
// sends every valid frame to the PC, in one of two forms recognised here:
//   Bluetooth serial   the frames as they are, one after the other
//   USB (TCP) / Wi-Fi  NDJSON, a line per frame with the payload in hex
//
// Frame: 0x55 | length:10 version:6 | CRC-8 of the first 3 | sender | receiver |
//        sequence:u16 | type | command set | command id | payload | CRC-16
// type: bit 7 a reply, bits 5-6 the acknowledge wanted, bits 0-2 the encryption.
//
// The bridge drops what is late, so a frame can arrive cut: the CRCs reject it
// and the search goes on from the next 0x55.
#pragma once

#include <QByteArray>
#include <cstdint>
#include <functional>

namespace corv {

struct DumlFrame {
    uint8_t sender = 0, receiver = 0;
    uint16_t seq = 0;
    uint8_t type = 0, set = 0, id = 0;
    QByteArray payload;

    bool isReply() const { return (type & 0x80) != 0; }
    bool isEncrypted() const { return (type & 0x07) != 0; }
};

class DumlParser
{
public:
    using FrameFn = std::function<void(const DumlFrame &)>;
    enum class Format { Unknown, Binary, Ndjson };

    explicit DumlParser(FrameFn onFrame) : m_onFrame(std::move(onFrame)) {}

    void push(const QByteArray &bytes);

    Format format() const { return m_format; }
    quint64 framesOk() const { return m_ok; }
    quint64 framesBad() const { return m_bad; }   // a good header with a bad CRC-16, or a bad line

    static uint8_t crc8(const uint8_t *data, qsizetype len);
    static uint16_t crc16(const uint8_t *data, qsizetype len);

private:
    /// What stands at `pos`: the bytes used, 0 to skip one, -1 to wait for more.
    qsizetype binary(qsizetype pos);
    qsizetype line(qsizetype pos);

    FrameFn m_onFrame;
    QByteArray m_rx;
    Format m_format = Format::Unknown;   // settled by the first valid item
    quint64 m_ok = 0, m_bad = 0;
};

} // namespace corv
