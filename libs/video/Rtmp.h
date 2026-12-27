// Rtmp.h - the receiving side of RTMP, as far as one program that publishes one live
// video needs it (DJI Fly, ffmpeg, OBS): handshake, chunks, the commands up to
// `publish`, and its H.264 pictures as Annex-B access units. Sound is left out.
// No sockets: testable on its own.
#pragma once

#include "video/Rtp.h"

#include <QByteArray>
#include <QHash>
#include <QString>
#include <functional>

namespace corv {

class RtmpSession
{
public:
    static constexpr quint32 kMaxMessage = 8 * 1024 * 1024;
    static constexpr int kMaxChunkStreams = 64;

    std::function<void(const QByteArray &)> send;                          // to the publisher
    std::function<void()> published;                                       // it may send its video now
    std::function<void(const AccessUnit &, qint64 timestampUs)> picture;

    /// Bytes from the publisher. False: not RTMP, or a video this program does not take; error() says which.
    bool push(const QByteArray &bytes);
    QString error() const { return m_error; }
    bool isPublishing() const { return m_publishing; }
    /// Of the video, sound and headers not counted.
    qint64 videoBytes() const { return m_videoBytes; }

private:
    struct Chunks {
        quint32 timestamp = 0, delta = 0, length = 0, stream = 0;
        int type = 0;
        bool extended = false, begun = false;
        QByteArray data;
    };
    bool fail(const QString &why);
    /// One chunk off m_buf. False: it is not all there yet, or an error.
    bool chunk();
    bool message(const Chunks &m);
    bool command(const QByteArray &amf, quint32 stream);
    bool video(const QByteArray &d, quint32 timestamp);
    void write(int type, quint32 stream, const QByteArray &payload);

    QByteArray m_buf;
    int m_stage = 0;                 // 0, 1: handshake; 2: chunks
    quint32 m_chunkSize = 128;
    QHash<int, Chunks> m_chunks;
    qint64 m_in = 0, m_acknowledged = 0, m_videoBytes = 0;
    bool m_publishing = false;
    QByteArray m_paramSets;          // Annex B
    int m_lengthBytes = 4;           // in front of each NAL unit
    QString m_error;
};

} // namespace corv
