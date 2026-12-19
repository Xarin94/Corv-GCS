// VideoFrame.h - a decoded camera frame on its way from the video thread to the
// 3D view (guide, "Video FPV": copied in memory, uploaded as planes, converted to
// RGB in the shader). No graphics API here.
#pragma once

#include <QByteArray>
#include <QMutex>
#include <QMutexLocker>
#include <QRect>
#include <QSize>
#include <cstring>
#include <memory>

namespace corv {

/// Planar 8-bit YUV: Y, then U and V of their own size (4:2:0, 4:2:2 or 4:4:4), or
/// one interleaved UV plane (NV12, what the hardware decoders hand out). Rows tight.
struct VideoFrame {
    int width = 0, height = 0;
    int chromaWidth = 0, chromaHeight = 0;
    bool interleaved = false;          // uv holds U V pairs, v is empty
    bool fullRange = false;            // JPEG levels instead of 16..235
    bool bt709 = false;                // else BT.601
    qint64 ptsUs = 0;                  // the camera's time stamp
    qint64 arrivalMs = 0;              // wall clock (ms) when its last packet arrived: CAMERA GEOLOCATION
    QByteArray y, u, v;

    QSize size() const { return {width, height}; }

    /// A part of the picture, r inside it and on even coordinates.
    VideoFrame cropped(const QRect &r) const
    {
        if (r == QRect(0, 0, width, height)) return *this;
        const auto cut = [](const QByteArray &p, int stride, int x, int top, int bytes, int rows) {
            QByteArray out(qsizetype(bytes) * rows, Qt::Uninitialized);
            for (int i = 0; i < rows; ++i)
                std::memcpy(out.data() + qsizetype(i) * bytes, p.constData() + qsizetype(top + i) * stride + x, size_t(bytes));
            return out;
        };
        const int sx = chromaWidth < width ? 2 : 1, sy = chromaHeight < height ? 2 : 1, n = interleaved ? 2 : 1;
        VideoFrame f = *this;
        f.width = r.width();
        f.height = r.height();
        f.chromaWidth = r.width() / sx;
        f.chromaHeight = r.height() / sy;
        f.y = cut(y, width, r.x(), r.y(), r.width(), r.height());
        f.u = cut(u, chromaWidth * n, r.x() / sx * n, r.y() / sy, f.chromaWidth * n, f.chromaHeight);
        if (!interleaved) f.v = cut(v, chromaWidth, r.x() / sx, r.y() / sy, f.chromaWidth, f.chromaHeight);
        return f;
    }
};
using VideoFramePtr = std::shared_ptr<const VideoFrame>;

/// The latest frame: the video thread puts it, the render thread takes it.
class VideoMailbox
{
public:
    static VideoMailbox &instance()
    {
        static VideoMailbox m;
        return m;
    }
    void put(VideoFramePtr f)
    {
        QMutexLocker l(&m_lock);
        m_frame = std::move(f);
        ++m_serial;
    }
    /// The frame and its serial; null before the first and after clear().
    VideoFramePtr latest(quint64 *serial) const
    {
        QMutexLocker l(&m_lock);
        *serial = m_serial;
        return m_frame;
    }
    void clear() { put(nullptr); }

private:
    mutable QMutex m_lock;
    VideoFramePtr m_frame;
    quint64 m_serial = 0;
};

} // namespace corv
