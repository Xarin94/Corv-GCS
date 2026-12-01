// TextFocusGuard.h - a press outside the text field that has the keyboard focus takes it away.
//
// Qt Quick leaves the focus on a TextField until another focusable control takes it: a tap on
// the 3D view, the map, a card or an empty area leaves it there, even once its page is no longer
// shown. On a Windows tablet (Legion Go, Surface) the text caret then stays live in the window
// and every tap, anywhere, brings the touch keyboard back. The guard watches the presses of the
// window (mouse, finger, pen) and, when one lands outside the focused text item, clears that
// item's focus and hides the input panel. The press itself goes on to what is under it.
#pragma once

#include <QObject>

class QQuickWindow;

namespace corv {

class TextFocusGuard : public QObject
{
    Q_OBJECT
public:
    explicit TextFocusGuard(QQuickWindow *window);

protected:
    bool eventFilter(QObject *watched, QEvent *event) override;

private:
    QQuickWindow *m_window;
};

} // namespace corv
