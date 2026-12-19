#include "scene/GroundContacts.h"

#include <QMutex>

namespace corv::groundContacts {

namespace {
QMutex g_lock;
GroundContactsPtr g_contacts = std::make_shared<const std::vector<GroundContact>>();
} // namespace

GroundContactsPtr get()
{
    QMutexLocker l(&g_lock);
    return g_contacts;
}

void set(GroundContactsPtr contacts)
{
    QMutexLocker l(&g_lock);
    g_contacts = contacts ? std::move(contacts) : std::make_shared<const std::vector<GroundContact>>();
}

} // namespace corv::groundContacts
