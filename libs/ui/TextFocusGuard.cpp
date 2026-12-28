#include "ui/TextFocusGuard.h"

#include <QAccessible>
#include <QEvent>
#include <QEventPoint>
#include <QGuiApplication>
#include <QInputMethod>
#include <QPointerEvent>
#include <QQuickItem>
#include <QQuickWindow>

#ifdef Q_OS_WIN
#include <windows.h>
#include <inputpaneinterop.h>
#include <windows.ui.viewmanagement.h>
#include <wrl/client.h>
#include <wrl/wrappers/corewrappers.h>
#pragma comment(lib, "runtimeobject")
#endif

namespace corv {

namespace {
#ifdef Q_OS_WIN
/// Closes the touch keyboard of a window, if it is open (Windows 10 and later).
void hideTouchKeyboard(HWND hwnd)
{
    using namespace Microsoft::WRL;
    using namespace ABI::Windows::UI::ViewManagement;
    ComPtr<IInputPaneInterop> interop;
    ComPtr<IInputPane2> pane;
    if (FAILED(RoGetActivationFactory(Wrappers::HStringReference(RuntimeClass_Windows_UI_ViewManagement_InputPane).Get(), IID_PPV_ARGS(&interop)))) return;
    if (FAILED(interop->GetForWindow(hwnd, IID_PPV_ARGS(&pane)))) return;
    boolean hidden = false;
    pane->TryHide(&hidden);
}
#endif
} // namespace

TextFocusGuard::TextFocusGuard(QQuickWindow *window)
    : QObject(window), m_window(window)
{
    if (!m_window) return;
    m_window->installEventFilter(this);
    // The focus can leave a field without a press: Enter (CfgInput drops its focus), code, a
    // dialog or page going away. Hide the panel then too, or the caret stays behind.
    connect(m_window, &QQuickWindow::activeFocusItemChanged, this, &TextFocusGuard::focusChanged);
    focusChanged();
}

bool TextFocusGuard::takesText(const QQuickItem *item)
{
    return item && item->flags().testFlag(QQuickItem::ItemAcceptsInputMethod)
        && item->inputMethodQuery(Qt::ImEnabled).toBool();
}

void TextFocusGuard::focusChanged()
{
    QQuickItem *item = m_window->activeFocusItem();
    const bool was = m_typing;
    m_typing = takesText(item);
    if (m_typing && item != m_text) {
        if (m_text) m_text->disconnect(this);
        m_text = item;
        // Queued: both come in the middle of a change that goes through the whole page
        const auto check = [this, item] { dropUnusable(item); };
        connect(item, &QQuickItem::visibleChanged, this, check, Qt::QueuedConnection);
        connect(item, &QQuickItem::enabledChanged, this, check, Qt::QueuedConnection);
    }
    hidePanelUnlessTyping();
    if (was && !m_typing) leaveText();
}

/// A field out of sight, or disabled, keeps its focus for when it comes back: it must not
void TextFocusGuard::dropUnusable(QQuickItem *text)
{
    if (m_text == text && text->hasFocus() && !(text->isVisible() && text->isEnabled())) text->setFocus(false, Qt::OtherFocusReason);
}

void TextFocusGuard::leaveText()
{
#ifdef Q_OS_WIN
    // Not while another window is in front: its keyboard is not ours to close
    if (m_window->isActive()) {
#if QT_CONFIG(accessibility)
        QAccessibleEvent focus(m_window, QAccessible::Focus);
        QAccessible::updateAccessibility(&focus);
#endif
        hideTouchKeyboard(reinterpret_cast<HWND>(m_window->winId()));
    }
#endif
    emit textLeft();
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
