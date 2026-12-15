#include "link/dji/DumlParser.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QtEndian>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
constexpr int kHeader = 11, kMinFrame = 13;
constexpr qsizetype kMaxLine = 16 * 1024;   // a log line of the bridge can be long; a frame's is under 2.3 kB
} // namespace

uint8_t DumlParser::crc8(const uint8_t *data, qsizetype len)
{
    uint8_t c = 0x77;
    for (qsizetype i = 0; i < len; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) c = uint8_t(c & 1 ? (c >> 1) ^ 0x8C : c >> 1);
    }
    return c;
}

uint16_t DumlParser::crc16(const uint8_t *data, qsizetype len)
{
    uint16_t c = 0x3692;
    for (qsizetype i = 0; i < len; ++i) {
        c ^= data[i];
        for (int b = 0; b < 8; ++b) c = uint16_t(c & 1 ? (c >> 1) ^ 0x8408 : c >> 1);
    }
    return c;
}

void DumlParser::push(const QByteArray &bytes)
{
    m_rx += bytes;
    qsizetype pos = 0;
    while (pos < m_rx.size()) {
        const uint8_t b = uint8_t(m_rx[pos]);
        qsizetype used = 0;
        if (b == 0x55 && m_format != Format::Ndjson) used = binary(pos);
        else if (b == '{' && m_format != Format::Binary) used = line(pos);
        if (used < 0) break;
        pos += used > 0 ? used : 1;
    }
    m_rx.remove(0, pos);
}

qsizetype DumlParser::binary(qsizetype pos)
{
    const auto *p = reinterpret_cast<const uint8_t *>(m_rx.constData()) + pos;
    const qsizetype n = m_rx.size() - pos;
    if (n < 4) return -1;
    if (crc8(p, 3) != p[3]) return 0;
    const int len = p[1] | ((p[2] & 0x03) << 8);
    if (len < kMinFrame) return 0;
    if (n < len) return -1;
    if (crc16(p, len - 2) != qFromLittleEndian<quint16>(p + len - 2)) {
        ++m_bad;
        return 0;
    }
    DumlFrame f;
    f.sender = p[4];
    f.receiver = p[5];
    f.seq = qFromLittleEndian<quint16>(p + 6);
    f.type = p[8];
    f.set = p[9];
    f.id = p[10];
    f.payload = m_rx.mid(pos + kHeader, len - kMinFrame);
    m_format = Format::Binary;
    ++m_ok;
    if (m_onFrame) m_onFrame(f);
    return len;
}

qsizetype DumlParser::line(qsizetype pos)
{
    const qsizetype end = m_rx.indexOf('\n', pos);
    if (end < 0) return m_rx.size() - pos > kMaxLine ? 0 : -1;
    const QJsonDocument doc = QJsonDocument::fromJson(m_rx.mid(pos, end - pos));
    if (!doc.isObject()) {
        // A cut line; before the format is known it may be a '{' among binary bytes
        if (m_format == Format::Unknown) return 0;
        ++m_bad;
        return end + 1 - pos;
    }
    m_format = Format::Ndjson;
    const QJsonObject o = doc.object();
    // "raw", "log" and "mark" lines carry no frame
    if (o.value("kind"_L1).toString() == "duml"_L1) {
        DumlFrame f;
        f.sender = uint8_t(o.value("snd"_L1).toInt());
        f.receiver = uint8_t(o.value("rcv"_L1).toInt());
        f.seq = uint16_t(o.value("seq"_L1).toInt());
        f.type = uint8_t(o.value("type"_L1).toInt());
        f.set = uint8_t(o.value("set"_L1).toInt());
        f.id = uint8_t(o.value("id"_L1).toInt());
        f.payload = QByteArray::fromHex(o.value("hex"_L1).toString().toLatin1());
        ++m_ok;
        if (m_onFrame) m_onFrame(f);
    }
    return end + 1 - pos;
}

} // namespace corv
