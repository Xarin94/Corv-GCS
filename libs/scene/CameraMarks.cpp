#include "scene/CameraMarks.h"

#include <QMutex>

namespace corv::cameraMarks {

namespace {
QMutex g_lock;
CameraMarksPtr g_marks = std::make_shared<const std::vector<CameraMark>>();
} // namespace

CameraMarksPtr get()
{
    QMutexLocker l(&g_lock);
    return g_marks;
}

void set(CameraMarksPtr marks)
{
    QMutexLocker l(&g_lock);
    g_marks = marks ? std::move(marks) : std::make_shared<const std::vector<CameraMark>>();
}

} // namespace corv::cameraMarks
