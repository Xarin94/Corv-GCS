#include "video/AdbScreen.h"

#include "core/Adb.h"
#include "core/DebugLog.h"

#include <QProcess>
#include <algorithm>
#include <cmath>
#include <utility>

using namespace Qt::StringLiterals;

namespace corv {

void AnnexBSplitter::push(const QByteArray &bytes, const Sink &sink)
{
    m_buf += bytes;
    qsizetype from = 0;
    for (;;) {
        const qsizetype at = m_buf.indexOf(QByteArrayView("\0\0\1", 3), m_scan);
        if (at < 0) {
            m_scan = std::max(from, m_buf.size() - 2);
            break;
        }
        if (m_buf.size() < at + 5) {   // the next unit's first two bytes tell whether a picture ends here
            m_scan = at;
            break;
        }
        const int type = quint8(m_buf[at + 3]) & 0x1f;
        // Parameter sets, SEI and delimiters come before a picture; first_mb_in_slice 0 begins one
        const bool begins = (type >= 6 && type <= 9) || ((type == 1 || type == 5) && (quint8(m_buf[at + 4]) & 0x80));
        qsizetype end = at;
        while (end > from && m_buf[end - 1] == '\0') --end;   // the zero of a four-byte start code
        if (end > from) {
            const int own = quint8(m_buf[from]) & 0x1f;
            sink(m_buf.mid(from, end - from), begins && (own == 1 || own == 5));
        }
        from = m_scan = at + 3;
    }
    if (from > 0) {
        m_buf.remove(0, from);
        m_scan -= from;
    }
}

QRect djiFlyPicture(const QSize &screen, double aspect)
{
    const int w = screen.width(), h = screen.height();
    if (w <= 0 || h <= 0 || std::abs(double(w) / h - 1.6) > 0.01) return {0, 0, w, h};
    const int top = int(std::lround(h * 0.1)) & ~1;   // 120 of 1200 rows
    const int height = (h - top) & ~1;
    const int width = aspect > 0 && aspect < 1.55 ? int(std::lround(height * 4.0 / 3.0)) & ~1 : w;
    return {((w - width) / 2) & ~1, top, width, height};
}

/// One screenrecord on the controller. Goes away with its process.
struct AdbScreen::Recorder {
    Recorder() : process(new QProcess) {}
    ~Recorder()
    {
        // It may be the one calling, and deleted while it runs it would hold up the video thread
        process->disconnect();
        if (process->state() == QProcess::NotRunning) {
            process->deleteLater();
            return;
        }
        QObject::connect(process, &QProcess::finished, process, &QObject::deleteLater);
        process->kill();   // screenrecord ends at its next write
    }
    QProcess *process;
    AnnexBSplitter splitter;
    std::unique_ptr<Depacketizer> units;   // puts the parameter sets in front of every key frame
    quint32 picture = 0;
    bool delivered = false;
};

AdbScreen::AdbScreen(QObject *parent) : VideoSource(parent)
{
    m_renew.setSingleShot(true);
    m_renew.setInterval(kRenewMs);
    m_renew.callOnTimeout(this, [this] { if (m_current && !m_next) m_next = record(); });
}

AdbScreen::~AdbScreen() { stop(); }

void AdbScreen::start()
{
    m_clock.start();
    if (m_program.isEmpty()) {
        m_program = adb::program();
        m_arguments = {u"exec-out"_s, u"screenrecord"_s, u"--output-format=h264"_s, u"--bit-rate=12000000"_s,
                       u"--time-limit=%1"_s.arg(kLimitS), u"-"_s};
    }
    // As for a camera on the network, nothing is emitted before start() returns
    QTimer::singleShot(0, this, [this] {
        if (m_closed) return;
        if (m_program.isEmpty()) return end(u"adb not found: install the Android platform-tools"_s);
        emit playing();
        if (!m_closed) m_current = record();
    });
}

void AdbScreen::stop()
{
    m_closed = true;
    m_renew.stop();
    m_current.reset();
    m_next.reset();
}

void AdbScreen::end(const QString &error)
{
    stop();
    emit finished(error);
}

std::shared_ptr<AdbScreen::Recorder> AdbScreen::record()
{
    const auto shared = std::make_shared<Recorder>();
    Recorder *r = shared.get();
    r->units = std::make_unique<Depacketizer>(VideoCodec::H264, [this, r](const AccessUnit &au) { onPicture(r, au); });
    connect(r->process, &QProcess::readyReadStandardOutput, this, [this, r] { onBytes(r); });
    connect(r->process, &QProcess::finished, this, [this, r] { onEnded(r); });
    connect(r->process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) end(u"adb could not be started"_s);
    }, Qt::QueuedConnection);
    r->process->start(m_program, m_arguments, QIODevice::ReadOnly);
    m_renew.start();
    return shared;
}

void AdbScreen::onBytes(Recorder *r)
{
    // Whoever gets a picture may stop this source: the recorder lives to the end of the loop
    const auto keep = r == m_current.get() ? m_current : m_next;
    const QByteArray bytes = r->process->readAllStandardOutput();
    m_received += bytes.size();
    r->splitter.push(bytes, [&](const QByteArray &nal, bool last) {
        if (r != m_current.get() && r != m_next.get()) return;
        r->units->push(nal, r->picture, last);
        if (last) ++r->picture;
    });
}

void AdbScreen::onPicture(Recorder *r, const AccessUnit &au)
{
    if (m_next && r == m_next.get()) {
        m_current = std::exchange(m_next, nullptr);   // its first picture, a key frame: the older one ends here
        LOG_D("fpv") << "controller screen: next recorder";
    }
    if (r != m_current.get()) return;
    r->delivered = true;
    emit accessUnit(au, m_clock.nsecsElapsed() / 1000);
}

void AdbScreen::onEnded(Recorder *r)
{
    const QString message = QString::fromUtf8(r->process->readAllStandardError());
    if (m_next && r == m_next.get()) {
        // The current one still runs: another try before its time is up
        LOG_W("fpv") << "controller screen: the next recorder failed:" << message.trimmed();
        m_next.reset();
        m_renew.start(2000);
        m_renew.setInterval(kRenewMs);
        return;
    }
    if (r != m_current.get() || m_next) return;   // the next one is about to take over
    // Ended before its time (the screen was turned or switched off): once more. With the
    // cable out the new one fails at once, without a picture
    if (r->delivered) m_current = record();
    else end(message.trimmed().isEmpty() ? u"the controller sent no picture"_s : adb::explain(message));
}

} // namespace corv
