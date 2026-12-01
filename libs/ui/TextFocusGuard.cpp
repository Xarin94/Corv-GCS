#include "ui/TextFocusGuard.h"

#include <QEvent>
#include <QEventPoint>
#include <QGuiApplication>
#include <QInputMethod>
#include <QPointerEvent>
#include <QQuickItem>
#include <QQuickWindow>

namespace corv {

TextFocusGuard::TextFocusGuard(QQuickWindow *window)
    : QObject(window), m_window(window)
{
    if (m_window) m_window->installEventFilter(this);
}

bool TextFocusGuard::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window) return false;
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::TouchBegin && type != QEvent::TabletPress) return false;

    QQuickItem *focus = m_window->activeFocusItem();
    // Only an item that takes text: a read-only one (the message log) brings no keyboard
    if (!focus || !focus->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)
        || !focus->inputMethodQuery(Qt::ImEnabled).toBool())
        return false;
    const auto *pe = static_cast<const QPointerEvent *>(event);
    if (pe->points().isEmpty()) return false;
    // Window and scene coordinates are the same for the window's own events
    const QPointF at = pe->points().constFirst().scenePosition();
    if (focus->isVisible() && focus->contains(focus->mapFromScene(at))) return false;

    // Not clearFocus on the root item: the root is a focus scope and would hand the focus back
    focus->setFocus(false, Qt::MouseFocusReason);
    QGuiApplication::inputMethod()->hide();
    return false;
}

} // namespace corv
