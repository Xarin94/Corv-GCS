#include "scene/CameraFootprint.h"

#include <QMutex>
#include <QMutexLocker>

namespace corv::groundPicture {

namespace {
QMutex g_lock;
CameraFootprintPtr g_footprint;
} // namespace

CameraFootprintPtr get()
{
    QMutexLocker l(&g_lock);
    return g_footprint;
}

void set(CameraFootprintPtr footprint)
{
    QMutexLocker l(&g_lock);
    g_footprint = std::move(footprint);
}

} // namespace corv::groundPicture
