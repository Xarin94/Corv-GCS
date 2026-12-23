// ObjectDetector.h - people and vehicles in a picture: a YOLO network exported to ncnn
// (port of detector.py of pi-uavrecon).
//
// The picture at its own resolution in square tiles of the network's size, overlapping by
// 96 pixels, so that a small object keeps its pixels; plus the whole picture scaled down,
// for what is larger than a tile. Boxes of one object cut at the edge of a tile are joined.
//
// The networks are folders as `yolo export format=ncnn` writes them (model.ncnn.param,
// model.ncnn.bin, metadata.yaml), any number in one folder: the smallest input sees the
// whole picture, the largest the tiles. Their classes are taken by name (COCO, VisDrone).
// The program comes without any: their licence is the user's to choose.
// Not thread safe: one thread opens and uses it.
#pragma once

#include "scene/VideoFrame.h"

#include <QString>
#include <memory>
#include <vector>

namespace corv {

struct Detection {
    double x1 = 0, y1 = 0, x2 = 0, y2 = 0;   // pixels of the picture
    double conf = 0;
    bool person = false;                     // else a vehicle
    QString name;                            // the network's class: car, truck, person...
    double sure = 0;                         // confidence that makes a contact; 0: by the class
};

/// What a class of the network is here: 1 a person, 2 a vehicle, 0 neither.
int detectionCategory(const QString &className);

/// Whether a box of these sides, in metres at the distance of its ground point, can be what the
/// network says. From above, roofs are taken for lorries and sheds for cars: they are larger.
bool plausibleSize(const Detection &box, double widthM, double heightM);
/// Sure enough to make a contact: more is asked of lorries and buses, the names roofs go by, and of
/// a `vehicle`, whatever its kind, longer than a van. longerM: its longer side on the ground, if known.
bool sureDetection(const Detection &box, double longerM = 0);
/// What a class asks for, in a network trained on pictures from drones or not. The first kind knows
/// people and vehicles only (classes person and vehicle), finds far more of them and is surer of all.
double sureConfidence(const QString &className, bool fromDrones);

/// Starts of tiles of `tile` pixels over `length`, next ones sharing at least `overlap`.
std::vector<int> tileStarts(int length, int tile, int overlap);

/// Boxes of one category that overlap by `share` of the smaller one are one object.
std::vector<Detection> mergeDetections(std::vector<Detection> found, double share);

class ObjectDetector
{
public:
    static constexpr int kOverlapPx = 96;
    static constexpr double kMergeShare = 0.5;

    ObjectDetector();
    ~ObjectDetector();

    /// False in a build without ncnn.
    static bool available();
    enum class Device {
        Auto,   // a graphics card of its own, else the CPU: an integrated GPU has the interface and the
                // video to draw, and on battery both fell from 60 to 11 frames a second
        Gpu, Cpu
    };
    /// The networks in a folder. False: *error says what is missing.
    bool open(const QString &folder, Device device, QString *error);
    void close();
    bool isOpen() const;
    /// "yolo26n · GPU"
    QString description() const;

    void setConfidence(double v) { m_conf = v; }
    std::vector<Detection> detect(const VideoFrame &frame);

private:
    struct Private;
    std::unique_ptr<Private> d;
    double m_conf = 0.35;   // under it nothing is reported
};

} // namespace corv
