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
};

/// What a class of the network is here: 1 a person, 2 a vehicle, 0 neither.
int detectionCategory(const QString &className);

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
    /// The networks in a folder. False: *error says what is missing.
    bool open(const QString &folder, bool gpu, QString *error);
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
