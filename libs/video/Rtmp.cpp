#include "video/Rtmp.h"

#include <QtEndian>
#include <algorithm>
#include <cstring>

using namespace Qt::StringLiterals;

namespace corv {

namespace {

const QByteArray kStart("\0\0\0\1", 4);
constexpr int kHandshake = 1536;
constexpr quint32 kWindow = 2500000;       // bytes after which the publisher waits for an acknowledgement
constexpr quint32 kExtended = 0xFFFFFF;

quint32 be(const QByteArray &b, qsizetype at, int bytes)
{
    quint32 v = 0;
    for (int i = 0; i < bytes; ++i) v = (v << 8) | quint8(b[at + i]);
    return v;
}
QByteArray put(quint32 v, int bytes)
{
    QByteArray b(bytes, '\0');
    for (int i = bytes - 1; i >= 0; --i, v >>= 8) b[i] = char(v);
    return b;
}

// AMF0, the few kinds the answers have
QByteArray key(const char *s) { return put(quint32(std::strlen(s)), 2) + s; }
QByteArray text(const char *s) { return '\2' + key(s); }
QByteArray number(double v)
{
    QByteArray b(8, '\0');
    qToBigEndian(v, b.data());
    return '\0' + b;
}
const QByteArray kNull("\5", 1), kEnd("\0\0\x09", 3);
QByteArray status(const char *code)
{
    return '\3' + key("level") + text("status") + key("code") + text(code) + key("description") + text("ok") + kEnd;
}

} // namespace

bool RtmpSession::fail(const QString &why)
{
    m_error = why;
    m_publishing = false;
    m_buf.clear();
    return false;
}

bool RtmpSession::push(const QByteArray &bytes)
{
    if (!m_error.isEmpty()) return false;
    m_buf += bytes;
    m_in += bytes.size();
    if (m_stage == 0) {
        if (!m_buf.isEmpty() && m_buf[0] != '\3') return fail(u"not an RTMP stream"_s);
        if (m_buf.size() < 1 + kHandshake) return true;
        // S0, S1 (time and zero, then anything) and S2, which is C1 sent back
        const QByteArray c1 = m_buf.mid(1, kHandshake);
        send('\3' + QByteArray(kHandshake, '\0') + c1);
        m_buf.remove(0, 1 + kHandshake);
        m_stage = 1;
    }
    if (m_stage == 1) {
        if (m_buf.size() < kHandshake) return true;
        m_buf.remove(0, kHandshake);
        m_stage = 2;
    }
    while (chunk()) {}
    if (!m_error.isEmpty()) return false;
    if (m_in - m_acknowledged >= kWindow / 4) {
        m_acknowledged = m_in;
        write(3, 0, put(quint32(m_in), 4));
    }
    return true;
}

bool RtmpSession::chunk()
{
    const qsizetype have = m_buf.size();
    if (have < 1) return false;
    const int format = quint8(m_buf[0]) >> 6;
    int id = quint8(m_buf[0]) & 63;
    qsizetype at = 1;
    if (id < 2) {
        const int more = id + 1;
        if (have < at + more) return false;
        id = 64 + quint8(m_buf[1]) + (more == 2 ? 256 * quint8(m_buf[2]) : 0);
        at += more;
    }
    static constexpr int kHeader[4] = {11, 7, 3, 0};
    if (have < at + kHeader[format]) return false;
    if (!m_chunks.contains(id)) {
        if (format == 3 || m_chunks.size() >= kMaxChunkStreams) return fail(u"the RTMP stream is damaged"_s);
        m_chunks.insert(id, {});
    }
    // Nothing is kept of a chunk until all of it is here
    Chunks c = m_chunks.value(id);
    quint32 time = 0;
    if (format < 3) {
        time = be(m_buf, at, 3);
        c.extended = time == kExtended;
        if (format < 2) {
            c.length = be(m_buf, at + 3, 3);
            c.type = quint8(m_buf[at + 6]);
        }
        if (format == 0) c.stream = qFromLittleEndian<quint32>(m_buf.constData() + at + 7);
    }
    at += kHeader[format];
    if (c.extended) {
        if (have < at + 4) return false;
        if (format < 3) time = be(m_buf, at, 4);
        at += 4;
    }
    if (c.length > kMaxMessage) return fail(u"the RTMP stream is damaged"_s);
    if (!c.begun) {
        if (format == 0) {
            c.timestamp = time;
            c.delta = 0;
        } else {
            if (format < 3) c.delta = time;
            c.timestamp += c.delta;
        }
        c.begun = true;
    }
    const qsizetype take = std::min<qsizetype>(m_chunkSize, qsizetype(c.length) - c.data.size());
    if (take < 0) return fail(u"the RTMP stream is damaged"_s);
    if (have < at + take) return false;
    m_chunks[id].data.clear();   // c has the only copy: appended in place
    c.data += QByteArrayView(m_buf).sliced(at, take);
    m_buf.remove(0, at + take);
    if (c.data.size() < qsizetype(c.length)) {
        m_chunks[id] = std::move(c);
        return true;
    }
    Chunks next = c;
    next.data.clear();
    next.begun = false;
    m_chunks[id] = std::move(next);
    return message(c);
}

bool RtmpSession::message(const Chunks &m)
{
    const QByteArray &d = m.data;
    switch (m.type) {
    case 1:   // size of the chunks from here on
        if (d.size() < 4 || !(be(d, 0, 4) & 0x7FFFFFFF)) return fail(u"the RTMP stream is damaged"_s);
        m_chunkSize = std::min(be(d, 0, 4) & 0x7FFFFFFF, kExtended);
        return true;
    case 4:   // ping: the same time back
        if (d.size() >= 6 && be(d, 0, 2) == 6) write(4, 0, put(7, 2) + d.mid(2, 4));
        return true;
    case 9:
        return !m_publishing || video(d, m.timestamp);
    case 17:   // a command in AMF3 has a byte in front of the same AMF0
        return command(d.mid(1), m.stream);
    case 20:
        return command(d, m.stream);
    default:   // sound, metadata, acknowledgements
        return true;
    }
}

bool RtmpSession::command(const QByteArray &d, quint32 stream)
{
    // A string, the name, and a number, which the answer repeats
    if (d.size() < 3 || d[0] != '\2') return true;
    const qsizetype length = be(d, 1, 2), at = 3 + length;
    if (d.size() < at + 9 || d[at] != '\0') return true;
    const QByteArray name = d.mid(3, length), transaction = d.mid(at, 9);
    if (name == "connect") {
        write(5, 0, put(kWindow, 4));
        write(6, 0, put(kWindow, 4) + '\2');
        write(20, 0, text("_result") + transaction + '\3' + key("fmsVer") + text("FMS/3,0,1,123") + key("capabilities") + number(31) + kEnd
                         + status("NetConnection.Connect.Success"));
    } else if (name == "createStream") {
        write(20, 0, text("_result") + transaction + kNull + number(1));
    } else if (name == "releaseStream" || name == "FCPublish") {
        write(20, 0, text("_result") + transaction + kNull + kNull);
    } else if (name == "publish") {
        write(20, stream, text("onStatus") + number(0) + kNull + status("NetStream.Publish.Start"));
        m_publishing = true;
        if (published) published();
    } else if (name == "deleteStream" || name == "FCUnpublish" || name == "closeStream") {
        m_publishing = false;
    }
    return true;
}

bool RtmpSession::video(const QByteArray &d, quint32 timestamp)
{
    if (d.size() < 5) return true;
    m_videoBytes += d.size();
    const int head = quint8(d[0]);
    if ((head & 0x80) || (head & 15) != 7) return fail(u"the live stream is not in H.264"_s);
    const int packet = quint8(d[1]);
    if (packet == 0) {   // AVCDecoderConfigurationRecord: the parameter sets
        if (d.size() < 11) return true;
        QByteArray sets;
        const int lengthBytes = (quint8(d[9]) & 3) + 1;
        qsizetype at = 10;
        for (const int mask : {31, 255}) {   // SPS, then PPS
            if (at >= d.size()) return true;
            for (int n = quint8(d[at++]) & mask; n > 0; --n) {
                if (at + 2 > d.size()) return true;
                const qsizetype size = be(d, at, 2);
                if (at + 2 + size > d.size()) return true;
                sets += kStart + d.mid(at + 2, size);
                at += 2 + size;
            }
        }
        m_lengthBytes = lengthBytes;
        m_paramSets = sets;
        return true;
    }
    if (packet != 1 || m_paramSets.isEmpty()) return true;
    AccessUnit au;
    au.rtpTimestamp = timestamp * 90;
    QByteArray units;
    for (qsizetype at = 5; at + m_lengthBytes < d.size();) {
        const qsizetype size = be(d, at, m_lengthBytes);
        at += m_lengthBytes;
        if (size == 0 || at + size > d.size()) return true;   // cut short: not a picture
        au.key = au.key || (quint8(d[at]) & 31) == 5;
        units += kStart;
        units += QByteArrayView(d).sliced(at, size);
        at += size;
    }
    if (units.isEmpty()) return true;
    au.data = au.key ? m_paramSets + units : units;
    if (picture) picture(au, qint64(timestamp) * 1000);
    return true;
}

void RtmpSession::write(int type, quint32 stream, const QByteArray &payload)
{
    // On chunk stream 2 what is of the protocol, on 3 the rest; the other side reads chunks of 128 bytes
    const int id = type < 8 ? 2 : 3;
    QByteArray b = char(id) + put(0, 3) + put(quint32(payload.size()), 3) + char(type);
    QByteArray little(4, '\0');
    qToLittleEndian(stream, little.data());
    b += little;
    for (qsizetype at = 0; at < payload.size(); at += 128) {
        if (at) b += char(0xC0 | id);
        b += payload.mid(at, 128);
    }
    send(b);
}

} // namespace corv
