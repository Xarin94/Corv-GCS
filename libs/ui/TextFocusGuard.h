// TextFocusGuard.h - the touch keyboard goes away with the text field's focus.
//
// Qt Quick leaves the focus on a TextField until another focusable control takes it: a tap on
// the 3D view, the map, a card or an empty area leaves it there, even once its page is no longer
// shown. On Windows the focused field also asks for the input panel, and Qt answers with an
// invisible system caret in the window; only QInputMethod::hide() destroys that caret again, a
// change of focus does not. While the caret lives, a Windows tablet (Legion Go, Surface) brings
// the touch keyboard back on every tap, anywhere in the window.
//
// The guard does two things:
// - a press (mouse, finger, pen) that lands outside the focused text item clears that item's
//   focus; the press itself goes on to what is under it;
// - whenever the window's focus ends up on something that takes no text (Enter in a field that
//   drops its focus, a dialog closing, a page unloaded, a press away), it hides the input panel.
#pragma once

#include <QObject>

class QQuickItem;
class QQuickWindow;

namespace corv {

class TextFocusGuard : public QObject
{
    Q_OBJECT
public:
    explicit TextFocusGuard(QQuickWindow *window);

    // An item that takes text from the keyboard: a read-only one (the message log) brings none
    static bool takesText(const QQuickItem *item);

signals:
    // The guard asked the platform to hide the input panel (on Windows: the caret is destroyed)
    void inputPanelHidden();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void hidePanelUnlessTyping();

    QQuickWindow *m_window;
};

} // namespace corv
