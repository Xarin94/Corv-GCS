// TextFocusGuard: a press away from the focused text field clears its focus (the touch keyboard
// of a Windows tablet came back on every tap), one on the field keeps it, a read-only text is left alone.
#include "ui/TextFocusGuard.h"

#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QTest>

using namespace corv;

class TstTextFocus : public QObject
{
    Q_OBJECT

    QQmlEngine m_engine;
    QQuickItem *m_root = nullptr;

    QQuickItem *item(const char *name) { return m_root->findChild<QQuickItem *>(QString::fromLatin1(name)); }

    bool load(QQuickWindow &w)
    {
        QQmlComponent c(&m_engine);
        c.setData(R"(
import QtQuick
Item {
    width: 400; height: 300
    TextInput { objectName: "field"; x: 10; y: 10; width: 120; height: 30; text: "10" }
    TextEdit { objectName: "log"; x: 10; y: 60; width: 120; height: 60; readOnly: true; text: "PreArm: GPS" }
    Rectangle { objectName: "scene"; x: 200; y: 100; width: 180; height: 180; color: "black" }
}
)", QUrl());
        m_root = qobject_cast<QQuickItem *>(c.create());
        if (!m_root) {
            qWarning() << c.errors();
            return false;
        }
        m_root->setParent(&w);
        m_root->setParentItem(w.contentItem());
        w.resize(400, 300);
        w.show();
        w.requestActivate();
        return QTest::qWaitForWindowActive(&w);
    }

private slots:
    void mousePressAwayClearsFocus()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        QVERIFY(field->hasActiveFocus());

        // On the field itself: the focus stays
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(40, 25));
        QVERIFY(field->hasActiveFocus());
        // On the scene: gone
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(290, 190));
        QVERIFY(!field->hasActiveFocus());
        QVERIFY(v.activeFocusItem() != field);
    }

    void touchAwayClearsFocus()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QPointingDevice *touch = QTest::createTouchDevice();
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        QTest::touchEvent(&v, touch).press(0, QPoint(290, 190));
        QTest::touchEvent(&v, touch).release(0, QPoint(290, 190));
        QVERIFY(!field->hasActiveFocus());
    }

    void hiddenFieldLosesFocusOnAnyPress()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        field->setVisible(false);   // its page was left
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(40, 25));
        QVERIFY(!field->hasFocus());
    }

    void readOnlyTextIsLeftAlone()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QQuickItem *log = item("log");
        log->forceActiveFocus();
        QVERIFY(log->hasActiveFocus());
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(290, 190));
        QVERIFY(log->hasActiveFocus());
    }
};

QTEST_MAIN(TstTextFocus)
#include "tst_textfocus.moc"
