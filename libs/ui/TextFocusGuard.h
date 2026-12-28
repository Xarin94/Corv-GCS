// TextFocusGuard.h - the touch keyboard goes away with the text field's focus.
//
// Qt Quick leaves the focus on a TextField until another focusable control takes it: a tap on
// the 3D view, the map, a card or an empty area leaves it there, even once its page is no longer
// shown. On Windows the focused field also asks for the input panel, and Qt answers with an
// invisible system caret in the window; only QInputMethod::hide() destroys that caret again, a
// change of focus does not. With a finger there is not even a caret: Windows knows of the field
// from the UI Automation focus event Qt raises when the field gets the focus, and Qt raises none
// when the focus goes to an item with no accessible interface (the page, the window). As long as
// Windows takes a text field for focused, a tablet (Legion Go, Surface) brings the touch keyboard
// back on every tap, anywhere in the window.
//
// The guard does three things:
// - a press (mouse, finger, pen) that lands outside the focused text item clears that item's
//   focus; the press itself goes on to what is under it;
// - a text item that is no longer shown (its page was left, by a tab, a shortcut or the program)
//   or was disabled loses the focus: Qt Quick would keep it, or give it back later;
// - whenever the window's focus ends up on something that takes no text (Enter in a field that
//   drops its focus, a dialog closing, a page unloaded, a press away), it hides the input panel
//   and tells Windows that the window, not a field, has the focus.
#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickItem>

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
    // The focus went from a text item to something else, and the system was told
    void textLeft();

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    void focusChanged();
    void hidePanelUnlessTyping();
    void dropUnusable(QQuickItem *text);
    void leaveText();

    QQuickWindow *m_window;
    QPointer<QQuickItem> m_text;   // the text item that has, or last had, the focus
    bool m_typing = false;         // the window's focus is on a text item
};

} // namespace corv
