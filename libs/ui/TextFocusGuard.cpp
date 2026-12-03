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
    if (!m_window) return;
    m_window->installEventFilter(this);
    // The focus can leave a field without a press: Enter (CfgInput drops its focus), code, a
    // dialog or page going away. Hide the panel then too, or the caret stays behind.
    connect(m_window, &QQuickWindow::activeFocusItemChanged, this, &TextFocusGuard::hidePanelUnlessTyping);
}

bool TextFocusGuard::takesText(const QQuickItem *item)
{
    return item && item->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)
        && item->inputMethodQuery(Qt::ImEnabled).toBool();
}

void TextFocusGuard::hidePanelUnlessTyping()
{
    if (takesText(m_window->activeFocusItem())) return;
    QGuiApplication::inputMethod()->hide();
    emit inputPanelHidden();
}

bool TextFocusGuard::eventFilter(QObject *watched, QEvent *event)
{
    if (watched != m_window) return false;
    const QEvent::Type type = event->type();
    if (type != QEvent::MouseButtonPress && type != QEvent::TouchBegin && type != QEvent::TabletPress) return false;

    QQuickItem *focus = m_window->activeFocusItem();
    if (!takesText(focus)) {
        // Nothing is being typed: a caret left from before must not survive this tap
        hidePanelUnlessTyping();
        return false;
    }
    const auto *pe = static_cast<const QPointerEvent *>(event);
    if (pe->points().isEmpty()) return false;
    // Window and scene coordinates are the same for the window's own events
    const QPointF at = pe->points().constFirst().scenePosition();
    if (focus->isVisible() && focus->contains(focus->mapFromScene(at))) return false;

    // Not clearFocus on the root item: the root is a focus scope and would hand the focus back.
    // The focus change hides the panel (activeFocusItemChanged).
    focus->setFocus(false, Qt::MouseFocusReason);
    return false;
}

} // namespace corv
