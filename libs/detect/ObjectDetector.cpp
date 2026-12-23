#include "detect/ObjectDetector.h"

#include "core/DebugLog.h"

#include <QDir>
#include <QFile>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <map>

#ifdef CORV_HAVE_NCNN
#include <ncnn/cpu.h>
#include <ncnn/gpu.h>
#include <ncnn/net.h>
#ifdef _OPENMP
#include <omp.h>
#endif
#ifdef Q_OS_WIN
#include <qt_windows.h>
#elif defined(Q_OS_LINUX)
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#endif
#endif

using namespace Qt::StringLiterals;

namespace corv {

int detectionCategory(const QString &n)
{
    static const QStringList people = {u"person"_s, u"pedestrian"_s, u"people"_s};
    static const QStringList vehicles = {u"bicycle"_s, u"car"_s, u"motorcycle"_s, u"motor"_s, u"bus"_s, u"truck"_s, u"van"_s,
                                         u"tricycle"_s, u"awning-tricycle"_s, u"vehicle"_s};
    return people.contains(n) ? 1 : vehicles.contains(n) ? 2 : 0;
}

namespace {
constexpr double kVanM = 7.5;       // the longer side of the box of a van, seen askew
constexpr double kLorryConf = 0.8;  // of a `vehicle` longer than that: sheds come out at 0.5-0.7
bool isLarge(const QString &n) { return n == "bus"_L1 || n == "truck"_L1; }
bool isAnyVehicle(const QString &n) { return n == "vehicle"_L1; }
} // namespace

bool plausibleSize(const Detection &b, double w, double h)
{
    const double longer = std::max(w, h), shorter = std::min(w, h);
    if (b.person) return longer >= 0.4 && longer <= 2.8;
    // Seen askew the box of a long vehicle is nearly square: its shorter side can be large too
    if (isLarge(b.name)) return longer >= 3 && longer <= 20 && shorter <= 9;
    if (isAnyVehicle(b.name) && longer > kVanM) return longer <= 20 && shorter <= 9;
    return longer >= 1 && longer <= kVanM;
}

double sureConfidence(const QString &n, bool fromDrones)
{
    if (fromDrones) return detectionCategory(n) == 1 ? 0.5 : 0.6;
    return isLarge(n) ? 0.5 : 0.35;
}

bool sureDetection(const Detection &b, double longerM)
{
    if (isAnyVehicle(b.name) && longerM > kVanM) return b.conf >= kLorryConf;
    return b.conf >= (b.sure > 0 ? b.sure : sureConfidence(b.name, isAnyVehicle(b.name)));
}

std::vector<int> tileStarts(int length, int tile, int overlap)
{
    if (length <= tile) return {0};
    const int n = int(std::ceil(double(length - overlap) / (tile - overlap)));
    std::vector<int> out;
    for (int i = 0; i < n; ++i) out.push_back(int(std::lround(double(i) * (length - tile) / (n - 1))));
    return out;
}

std::vector<Detection> mergeDetections(std::vector<Detection> found, double share)
{
    std::stable_sort(found.begin(), found.end(), [](const Detection &a, const Detection &b) { return a.conf > b.conf; });
    const auto area = [](const Detection &b) { return std::max(1e-6, (b.x2 - b.x1) * (b.y2 - b.y1)); };
    std::vector<Detection> kept;
    for (const Detection &f : found) {
        bool joined = false;
        for (Detection &k : kept) {
            if (k.person != f.person) continue;
            const double w = std::min(k.x2, f.x2) - std::max(k.x1, f.x1), h = std::min(k.y2, f.y2) - std::max(k.y1, f.y1);
            if (w <= 0 || h <= 0 || w * h / std::min(area(k), area(f)) < share) continue;
            k.x1 = std::min(k.x1, f.x1);
            k.y1 = std::min(k.y1, f.y1);
            k.x2 = std::max(k.x2, f.x2);
            k.y2 = std::max(k.y2, f.y2);
            joined = true;
            break;
        }
        if (!joined) kept.push_back(f);
    }
    return kept;
}

#ifdef CORV_HAVE_NCNN

namespace {

constexpr float kNmsIou = 0.5f;
constexpr int kMaxBoxes = 300;
constexpr float kGrey = 114.f;

/// The planes of the decoder as R G B bytes.
std::vector<unsigned char> toRgb(const VideoFrame &f)
{
    std::vector<unsigned char> out(std::size_t(f.width) * f.height * 3);
    // 16.16 fixed point, the coefficients of shaders/video.frag
    const double ky = f.fullRange ? 1.0 : 1.164383;
    const double kr = f.fullRange ? (f.bt709 ? 1.5748 : 1.402) : (f.bt709 ? 1.792741 : 1.596027);
    const double kgu = f.fullRange ? (f.bt709 ? 0.187324 : 0.344136) : (f.bt709 ? 0.213249 : 0.391762);
    const double kgv = f.fullRange ? (f.bt709 ? 0.468124 : 0.714136) : (f.bt709 ? 0.532909 : 0.812968);
    const double kb = f.fullRange ? (f.bt709 ? 1.8556 : 1.772) : (f.bt709 ? 2.112402 : 2.017232);
    const int Y = int(ky * 65536), R = int(kr * 65536), GU = int(kgu * 65536), GV = int(kgv * 65536), B = int(kb * 65536);
    const int black = f.fullRange ? 0 : 16;
    const int sx = f.chromaWidth < f.width ? 1 : 0, sy = f.chromaHeight < f.height ? 1 : 0;
    const auto *py = reinterpret_cast<const unsigned char *>(f.y.constData());
    const auto *pu = reinterpret_cast<const unsigned char *>(f.u.constData());
    const auto *pv = f.interleaved ? pu + 1 : reinterpret_cast<const unsigned char *>(f.v.constData());
    const int step = f.interleaved ? 2 : 1;
    const auto clip = [](int v) { return static_cast<unsigned char>(std::clamp(v >> 16, 0, 255)); };
    for (int r = 0; r < f.height; ++r) {
        const unsigned char *y = py + std::size_t(r) * f.width;
        const std::size_t c = std::size_t(std::min(r >> sy, f.chromaHeight - 1)) * f.chromaWidth * step;
        unsigned char *o = out.data() + std::size_t(r) * f.width * 3;
        for (int x = 0; x < f.width; ++x, o += 3) {
            const int i = std::min(x >> sx, f.chromaWidth - 1) * step;
            const int u = pu[c + i] - 128, v = pv[c + i] - 128, l = (y[x] - black) * Y + 32768;
            o[0] = clip(l + R * v);
            o[1] = clip(l - GU * u - GV * v);
            o[2] = clip(l + B * u);
        }
    }
    return out;
}

/// What follows the last convolution, which turns the numbers of the network into boxes, marked to
/// run on the CPU (ncnn's layer parameter 31, bit 16: no Vulkan). On a Radeon 880M that was drawing
/// the interface too, about one picture in ten came back from the GPU with a box in the wrong place.
QByteArray boxesOnCpu(const QByteArray &param)
{
    QList<QByteArray> lines = param.split('\n');
    qsizetype last = -1;
    for (qsizetype i = 0; i < lines.size(); ++i)
        if (lines[i].startsWith("Convolution")) last = i;
    for (qsizetype i = last + 1; last >= 0 && i < lines.size(); ++i)
        if (const QByteArray l = lines[i].trimmed(); !l.isEmpty()) lines[i] = l + " 31=16";
    return lines.join('\n');
}

/// The threads of ncnn give way to everything else: the picture on screen and the link come first.
/// They are OpenMP's, kept from one call to the next for the thread that calls.
void lowPriority(int threads)
{
    const auto lower = [] {
#ifdef Q_OS_WIN
        SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_LOWEST);
#elif defined(Q_OS_LINUX)
        setpriority(PRIO_PROCESS, id_t(syscall(SYS_gettid)), 10);
#endif
    };
#ifdef _OPENMP
#pragma omp parallel num_threads(threads)
    lower();
#else
    Q_UNUSED(threads);
    lower();
#endif
}

struct Network {
    ncnn::Net net;
    int w = 0, h = 0;
    QString name;
    std::map<int, QString> classes;   // only people and vehicles
    bool fromDrones = false;          // trained on pictures from drones: see sureConfidence
    std::string in, out;

    bool load(const QString &dir, bool gpu, QString *error)
    {
        QFile meta(dir + u"/metadata.yaml"_s);
        if (!meta.open(QIODevice::ReadOnly)) {
            *error = u"no metadata.yaml in %1"_s.arg(QDir::toNativeSeparators(dir));
            return false;
        }
        const QString text = QString::fromUtf8(meta.readAll()).remove('\r'_L1);
        static const QRegularExpression size(u"imgsz:\\s*\\n\\s*-\\s*(\\d+)\\s*\\n\\s*-\\s*(\\d+)"_s);
        static const QRegularExpression cls(u"\\n  (\\d+):\\s*['\"]?([^'\"\\n]+)"_s);
        const auto m = size.match(text);
        if (!m.hasMatch()) {
            *error = u"no input size in the metadata.yaml of %1"_s.arg(QDir::toNativeSeparators(dir));
            return false;
        }
        h = m.captured(1).toInt();
        w = m.captured(2).toInt();
        const qsizetype names = text.indexOf("\nnames:"_L1);
        if (names >= 0) {
            for (auto it = cls.globalMatch(text, names); it.hasNext();) {
                const auto c = it.next();
                const QString n = c.captured(2).trimmed();
                if (detectionCategory(n)) classes[c.captured(1).toInt()] = n;
                if (isAnyVehicle(n)) fromDrones = true;
            }
        }
        if (classes.empty()) {
            *error = u"this network knows neither people nor vehicles"_s;
            return false;
        }
        name = QDir(dir).dirName().section('_'_L1, 0, 0);
        net.opt.use_vulkan_compute = gpu;
        // Some cores are left to the interface and the link. With the GPU one thread is enough for
        // the last layers: more only spin while they wait for it
        net.opt.num_threads = gpu ? 1 : std::clamp(ncnn::get_big_cpu_count() / 2, 1, 4);
        QFile param(dir + u"/model.ncnn.param"_s);
        const QString bin = dir + u"/model.ncnn.bin"_s;
        QByteArray layers = param.open(QIODevice::ReadOnly) ? param.readAll() : QByteArray();
        if (gpu) layers = boxesOnCpu(layers);
        if (layers.isEmpty() || !QFile::exists(bin) || net.load_param_mem(layers.constData())
            || net.load_model(QFile::encodeName(bin).constData())) {
            *error = u"the network in %1 cannot be read"_s.arg(QDir::toNativeSeparators(dir));
            return false;
        }
        in = net.input_names().front();
        out = net.output_names().front();
        return true;
    }

    /// A pass over input, which is w x h. Boxes in picture pixels: x * s + ox, y * s + oy.
    bool run(ncnn::Mat input, double conf, double s, double ox, double oy, std::vector<Detection> &found)
    {
        const float norm[3] = {1 / 255.f, 1 / 255.f, 1 / 255.f};
        input.substract_mean_normalize(nullptr, norm);
        ncnn::Extractor ex = net.create_extractor();
        ncnn::Mat o;
        if (ex.input(in.c_str(), input) || ex.extract(out.c_str(), o) || o.dims != 2 || o.h < 5) return false;
        struct Box {
            float x1, y1, x2, y2, p;
            int cls;
        };
        std::vector<Box> boxes;
        for (int i = 0; i < o.w; ++i) {
            int best = -1;
            float p = float(conf);
            for (int c = 4; c < o.h; ++c) {
                if (const float v = o.row(c)[i]; v > p) {
                    p = v;
                    best = c - 4;
                }
            }
            if (best < 0 || !classes.contains(best)) continue;
            const float cx = o.row(0)[i], cy = o.row(1)[i], bw = o.row(2)[i] / 2, bh = o.row(3)[i] / 2;
            boxes.push_back({cx - bw, cy - bh, cx + bw, cy + bh, p, best});
        }
        std::stable_sort(boxes.begin(), boxes.end(), [](const Box &a, const Box &b) { return a.p > b.p; });
        std::vector<Box> kept;
        for (const Box &b : boxes) {
            const auto covered = [&b](const Box &k) {
                if (k.cls != b.cls) return false;
                const float iw = std::min(k.x2, b.x2) - std::max(k.x1, b.x1), ih = std::min(k.y2, b.y2) - std::max(k.y1, b.y1);
                if (iw <= 0 || ih <= 0) return false;
                const float i = iw * ih;
                return i / ((k.x2 - k.x1) * (k.y2 - k.y1) + (b.x2 - b.x1) * (b.y2 - b.y1) - i) > kNmsIou;
            };
            if (std::any_of(kept.begin(), kept.end(), covered)) continue;
            kept.push_back(b);
            if (int(kept.size()) >= kMaxBoxes) break;
        }
        for (const Box &b : kept) {
            const QString &cn = classes.at(b.cls);
            found.push_back({b.x1 * s + ox, b.y1 * s + oy, b.x2 * s + ox, b.y2 * s + oy, b.p, detectionCategory(cn) == 1, cn, sureConfidence(cn, fromDrones)});
        }
        return true;
    }
};

} // namespace

struct ObjectDetector::Private {
    std::unique_ptr<Network> whole, tiles;   // tiles null: one network for both
    bool gpu = false;
};

bool ObjectDetector::available() { return true; }

bool ObjectDetector::open(const QString &folder, Device device, QString *error)
{
    close();
    QStringList dirs;
    for (const QFileInfo &i : QDir(folder).entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name))
        if (QFile::exists(i.filePath() + u"/model.ncnn.param"_s)) dirs << i.filePath();
    if (dirs.isEmpty()) {
        *error = u"No detection network in %1"_s.arg(QDir::toNativeSeparators(folder));
        return false;
    }
    // ncnn's kinds: 0 a card of its own, 1 integrated, 2 virtual, 3 Vulkan made in software (Mesa's
    // llvmpipe, where there is no graphics driver), many times slower than ncnn on the CPU
    const int kind = device != Device::Cpu && ncnn::get_gpu_count() > 0 ? ncnn::get_gpu_info(ncnn::get_default_gpu_index()).type() : 3;
    d->gpu = kind == 0 || (device == Device::Gpu && kind != 3);
    std::vector<std::unique_ptr<Network>> nets;
    for (const QString &dir : std::as_const(dirs)) {
        auto n = std::make_unique<Network>();
        if (!n->load(dir, d->gpu, error)) return false;
        nets.push_back(std::move(n));
    }
    std::sort(nets.begin(), nets.end(), [](const auto &a, const auto &b) { return a->w * a->h < b->w * b->h; });
    d->whole = std::move(nets.front());
    if (nets.size() > 1) d->tiles = std::move(nets.back());
    const Network &t = d->tiles ? *d->tiles : *d->whole;
    lowPriority(d->whole->net.opt.num_threads);
    LOG_I("detect") << description() << "whole picture" << d->whole->w << "x" << d->whole->h << "tiles" << t.w << "x" << t.h;
    return true;
}

void ObjectDetector::close()
{
    d->whole.reset();
    d->tiles.reset();
}

bool ObjectDetector::isOpen() const { return d->whole != nullptr; }

QString ObjectDetector::description() const
{
    return d->whole ? u"%1 · %2"_s.arg(d->whole->name, d->gpu ? u"GPU"_s : u"CPU"_s) : QString();
}

std::vector<Detection> ObjectDetector::detect(const VideoFrame &f)
{
    if (!d->whole || f.width < 32 || f.height < 32) return {};
    const std::vector<unsigned char> rgb = toRgb(f);
    std::vector<Detection> found;

    Network &w = *d->whole;
    {
        const double r = std::min(double(w.w) / f.width, double(w.h) / f.height);
        const int nw = std::min(w.w, int(std::lround(f.width * r))), nh = std::min(w.h, int(std::lround(f.height * r)));
        const int left = (w.w - nw) / 2, top = (w.h - nh) / 2;
        const ncnn::Mat small = ncnn::Mat::from_pixels_resize(rgb.data(), ncnn::Mat::PIXEL_RGB, f.width, f.height, nw, nh);
        ncnn::Mat in;
        ncnn::copy_make_border(small, in, top, w.h - nh - top, left, w.w - nw - left, ncnn::BORDER_CONSTANT, kGrey);
        w.run(in, m_conf, 1 / r, -left / r, -top / r, found);
    }
    if (f.width > w.w || f.height > w.h) {
        Network &t = d->tiles ? *d->tiles : w;
        for (const int y : tileStarts(f.height, t.h, kOverlapPx)) {
            for (const int x : tileStarts(f.width, t.w, kOverlapPx)) {
                const int cw = std::min(t.w, f.width - x), ch = std::min(t.h, f.height - y);
                const ncnn::Mat part = ncnn::Mat::from_pixels_roi(rgb.data(), ncnn::Mat::PIXEL_RGB, f.width, f.height, x, y, cw, ch);
                ncnn::Mat in = part;
                if (cw < t.w || ch < t.h) ncnn::copy_make_border(part, in, 0, t.h - ch, 0, t.w - cw, ncnn::BORDER_CONSTANT, kGrey);
                t.run(in, m_conf, 1, x, y, found);
            }
        }
    }
    for (Detection &b : found) {
        b.x1 = std::clamp(b.x1, 0.0, double(f.width));
        b.x2 = std::clamp(b.x2, 0.0, double(f.width));
        b.y1 = std::clamp(b.y1, 0.0, double(f.height));
        b.y2 = std::clamp(b.y2, 0.0, double(f.height));
    }
    return mergeDetections(std::move(found), kMergeShare);
}

#else   // no ncnn in this build

struct ObjectDetector::Private {};
bool ObjectDetector::available() { return false; }
bool ObjectDetector::open(const QString &, Device, QString *error)
{
    *error = u"this build has no detection of people and vehicles (ncnn)"_s;
    return false;
}
void ObjectDetector::close() {}
bool ObjectDetector::isOpen() const { return false; }
QString ObjectDetector::description() const { return {}; }
std::vector<Detection> ObjectDetector::detect(const VideoFrame &) { return {}; }

#endif

ObjectDetector::ObjectDetector() : d(std::make_unique<Private>()) {}
ObjectDetector::~ObjectDetector() { close(); }

} // namespace corv
