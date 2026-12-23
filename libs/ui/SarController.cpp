#include "ui/SarController.h"

#include "core/Clock.h"
#include "core/Geo.h"
#include "core/Settings.h"
#include "scene/SarOverlay.h"
#include "scene/VideoFrame.h"
#include "terrain/Hgt.h"
#include "ui/DialogHub.h"
#include "ui/FramePreviewController.h"
#include "vehicle/VehicleHub.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QtConcurrent/QtConcurrentRun>
#include <algorithm>
#include <cmath>
#include <optional>

using namespace Qt::StringLiterals;

namespace corv {

SarController *SarController::s_instance = nullptr;

namespace {
constexpr int kTickMs = 200;
constexpr qint64 kFrameFreshMs = 3000;
const QString kKey = u"sar-survey"_s;

// The elevation data without a lock for each point: the tile in use is kept for the length of a job
class Ground
{
public:
    std::optional<double> operator()(double lat, double lon)
    {
        const int a = int(std::floor(lat)), b = int(std::floor(lon));
        if (!m_asked || a != m_lat || b != m_lon) {
            m_tile = HgtStore::instance().get(a, b);
            m_lat = a;
            m_lon = b;
            m_asked = true;
        }
        return m_tile ? m_tile->elevation(lat, lon) : std::nullopt;
    }

private:
    std::shared_ptr<const HgtTile> m_tile;
    int m_lat = 0, m_lon = 0;
    bool m_asked = false;
};

sarOverlay::PatchPtr paint(const SarCoverage::Tile &t, double cm)
{
    static_assert(SarCoverage::kTile == sarOverlay::kTile && SarCoverage::kCellM == sarOverlay::kCellM);
    constexpr int N = SarCoverage::kTile;
    const double limit = std::floor(cm * 10 + 1e-6);   // mm
    auto p = std::make_shared<sarOverlay::Patch>();
    p->tx = t.tx;
    p->ty = t.ty;
    for (int j = 0; j < N; ++j)
        for (int i = 0; i < N; ++i) p->px[std::size_t((N - 1 - j) * N + i)] = t.gsd[std::size_t(j * N + i)] <= limit ? 255 : 0;
    return p;
}

QString area(double m2)
{
    const QLocale en(QLocale::English);
    if (m2 < 10000) return u"%1 m²"_s.arg(en.toString(qint64(std::llround(m2))));
    if (m2 < 1e6) return u"%1 ha"_s.arg(en.toString(m2 / 1e4, 'f', 1));
    return u"%1 km²"_s.arg(en.toString(m2 / 1e6, 'f', 2));
}
QString cm(double v) { return u"%1 cm/px"_s.arg(QString::number(v, 'f', v < 10 && std::abs(v - std::round(v)) > 0.05 ? 1 : 0)); }
} // namespace

struct SarController::Job {
    std::optional<SarCoverage::Look> look;   // none: only paint again
    double cm = 0;
    bool all = false;
};
struct SarController::Done {
    SarCoverage::Result result;
    bool looked = false;
    bool anchored = false;
    sarOverlay::Anchor anchor;
    std::vector<sarOverlay::PatchPtr> patches;
    double checked = 0, cm = 0;
    qint64 tookMs = 0;
    std::shared_ptr<SarCoverage> map;
};

SarController::SarController(VehicleHub *hub, FramePreviewController *preview, QObject *parent)
    : QObject(parent), m_hub(hub), m_preview(preview), m_map(std::make_shared<SarCoverage>())
{
    s_instance = this;
    const QJsonObject o = Settings::instance().json(kKey).toObject();
    m_enabled = o.value(u"enabled"_s).toBool(false);
    m_cm = std::clamp(o.value(u"resolution"_s).toDouble(kDefaultCm), kMinCm, kMaxCm);
    m_width = std::clamp(o.value(u"width"_s).toInt(kDefaultWidth), kMinWidth, kMaxWidth);
    m_tick.setInterval(kTickMs);
    connect(&m_tick, &QTimer::timeout, this, &SarController::tick);
    connect(&m_job, &QFutureWatcher<std::shared_ptr<Done>>::finished, this, &SarController::finished);
    m_count = area(0);
    sarOverlay::setOn(m_enabled);
    if (m_enabled) m_tick.start();
}

SarController::~SarController()
{
    m_job.waitForFinished();
    sarOverlay::setOn(false);
    s_instance = nullptr;
}

void SarController::save() const
{
    Settings::instance().setJson(kKey, QJsonObject{{u"enabled"_s, m_enabled}, {u"resolution"_s, m_cm}, {u"width"_s, m_width}});
}

void SarController::setEnabled(bool on)
{
    if (on == m_enabled) return;
    m_enabled = on;
    save();
    sarOverlay::setOn(on);
    if (on) {
        m_tick.start();
        tick();
    } else {
        m_tick.stop();
        if (m_preview) m_preview->releaseFov();
        m_camera.clear();
        show(u"hold"_s, QString());
    }
    emit settingsChanged();
}

void SarController::setResolution(double v)
{
    if (!std::isfinite(v)) return;
    v = std::clamp(v, kMinCm, kMaxCm);
    if (v == m_cm) return;
    m_cm = v;
    save();
    m_repaint = true;   // the whole map against the new minimum, with the next job
    emit settingsChanged();
    if (!m_busy) start(std::make_unique<Job>());
}

void SarController::setPictureWidth(int px)
{
    px = std::clamp(px, kMinWidth, kMaxWidth);
    if (px == m_width) return;
    m_width = px;
    save();
    emit settingsChanged();
}

void SarController::resetMap()
{
    if (m_checked <= 0) {
        clear();
        return;
    }
    DialogHub::confirm(u"Reset the SAR map? The %1 already checked will be forgotten."_s.arg(area(m_checked)), [this](bool ok) {
        if (ok) clear();
    });
}

void SarController::clear()
{
    // A job that is running ends on the old map, and finished() lets it go
    m_map = std::make_shared<SarCoverage>();
    m_anchored = false;
    m_repaint = false;
    m_checked = 0;
    m_count = area(0);
    sarOverlay::clear();
    emit statusChanged();
}

double SarController::seenAt(double lat, double lon)
{
    m_job.waitForFinished();
    const auto g = m_map->at(lat, lon);
    return g ? *g * 100 : -1;
}

void SarController::show(const QString &state, const QString &label)
{
    if (state == m_state && label == m_label) return;
    m_state = state;
    m_label = label;
    emit statusChanged();
}

void SarController::hold(const QString &why) { show(u"hold"_s, why.toUpper().replace("CM/PX"_L1, "cm/px"_L1)); }

void SarController::tick()
{
    if (!m_enabled || m_busy || !m_hub || !m_preview || wallMs() < m_restUntil) return;
    const auto s = m_hub->snapshot();
    if (!s) return;
    QString why;
    const auto shot = m_preview->shotOf(*s, wallMs(), &why);
    m_preview->requestFov(*s);
    if (!shot) {
        hold(why);
        if (m_repaint) start(std::make_unique<Job>());
        return;
    }
    auto job = std::make_unique<Job>();
    job->look = SarCoverage::Look{shot->camera, shot->pose, shot->aspect, m_width};
    quint64 serial = 0;
    const VideoFramePtr f = VideoMailbox::instance().latest(&serial);
    if (f && f->width > 0 && wallMs() - f->arrivalMs < kFrameFreshMs) job->look->widthPx = f->width;
    m_camera = u"%1 · %2 px · FOV %3°"_s.arg(shot->gimbal ? u"Gimbal"_s : u"Fixed camera"_s).arg(job->look->widthPx).arg(shot->camera.hfovDeg, 0, 'f', 0);
    start(std::move(job));
}

void SarController::start(std::unique_ptr<Job> job)
{
    m_busy = true;
    job->cm = m_cm;
    job->all = std::exchange(m_repaint, false);
    m_job.setFuture(QtConcurrent::run([map = m_map, job = std::shared_ptr<Job>(std::move(job))] {
        auto d = std::make_shared<Done>();
        const qint64 began = wallMs();
        d->map = map;
        d->cm = job->cm;
        if (job->look) {
            Ground ground;
            d->result = map->look(*job->look, std::ref(ground));
            d->looked = true;
        }
        d->anchored = map->anchored();
        d->anchor = {map->anchorLat(), map->anchorLon(), kMetersPerDegLat * std::cos(map->anchorLat() * kDeg)};
        for (const SarCoverage::Tile *t : map->takeChanged(job->all)) d->patches.push_back(paint(*t, job->cm));
        if (!d->patches.empty()) d->checked = map->checkedM2(job->cm / 100);
        d->tookMs = wallMs() - began;
        return d;
    }));
}

void SarController::finished()
{
    m_busy = false;
    const auto d = m_job.result();
    if (d) m_restUntil = wallMs() + 3 * d->tookMs;
    if (!d || d->map != m_map) return;   // the map was reset meanwhile
    if (d->anchored && !m_anchored) {
        sarOverlay::start(d->anchor);
        m_anchored = true;
    }
    if (!d->patches.empty()) {
        m_checked = d->checked;
        m_count = area(m_checked);
        sarOverlay::put(std::move(d->patches));
        emit statusChanged();
    }
    if (!d->looked || !m_enabled) return;
    const double now = d->result.centreGsdM * 100;
    using O = SarCoverage::Outcome;
    switch (d->result.outcome) {
    case O::Ok:
        // What the middle of the picture resolves; looking ahead, the near part alone may be fine enough
        if (d->result.finestGsdM * 100 > d->cm) hold(u"Too coarse · %1"_s.arg(cm(d->result.finestGsdM * 100)));
        else if (now > d->cm) show(u"accum"_s, u"NEAR PART ONLY · %1"_s.arg(cm(now)));
        else show(u"accum"_s, now > 0 ? u"SEARCHING · %1"_s.arg(cm(now)) : u"SEARCHING"_s);
        break;
    case O::OnGround: hold(u"On the ground"_s); break;
    case O::NoData: hold(u"No elevation data here"_s); break;
    case O::NoGround: hold(u"The camera sees no ground near enough"_s); break;
    case O::Full: show(u"full"_s, u"MAP FULL"_s); break;
    }
}

} // namespace corv
