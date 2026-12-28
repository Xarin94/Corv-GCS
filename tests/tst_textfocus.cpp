// TextFocusGuard: a press away from the focused text field clears its focus (the touch keyboard
// of a Windows tablet came back on every tap), one on the field keeps it, a read-only text is left
// alone; the input panel is hidden whenever the focus leaves the text, also without a press (Enter).
#include "ui/TextFocusGuard.h"

#include <QPointingDevice>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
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
    TextInput { objectName: "entry"; x: 140; y: 10; width: 120; height: 30; text: "5"; onAccepted: focus = false }
    Rectangle { objectName: "button"; x: 270; y: 10; width: 60; height: 30; activeFocusOnTab: true }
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

    // A page left by a shortcut or by the program: no press comes to clear the focus
    void hiddenFieldLosesFocusWithoutAPress()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy left(&guard, &TextFocusGuard::textLeft);
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        QCOMPARE(left.count(), 0);
        field->setVisible(false);
        QTRY_VERIFY(!field->hasFocus());
        QCOMPARE(left.count(), 1);
        field->setVisible(true);   // back on the page: not selected again
        QCoreApplication::processEvents();
        QVERIFY(!field->hasActiveFocus());
    }

    // The speed field goes off with the link: it must not take the focus when the link is back
    void disabledFieldDoesNotGetFocusBack()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        field->setEnabled(false);
        QTRY_VERIFY(!field->hasFocus());
        field->setEnabled(true);
        QCoreApplication::processEvents();
        QVERIFY(!field->hasActiveFocus());
    }

    void leavingTheTextIsToldOnce()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy left(&guard, &TextFocusGuard::textLeft);
        item("field")->forceActiveFocus();
        item("entry")->forceActiveFocus();   // from a field to another: still typing
        QCOMPARE(left.count(), 0);
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(290, 190));
        QCOMPARE(left.count(), 1);
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(290, 200));
        QCOMPARE(left.count(), 1);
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

    // CfgInput drops its focus on Enter: no press follows, the panel must go all the same
    void enterThatDropsFocusHidesPanel()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy hidden(&guard, &TextFocusGuard::inputPanelHidden);
        QQuickItem *entry = item("entry");
        entry->forceActiveFocus();
        QVERIFY(entry->hasActiveFocus());
        QCOMPARE(hidden.count(), 0);
        QTest::keyClick(&v, Qt::Key_Return);
        QVERIFY(!entry->hasActiveFocus());
        QVERIFY(hidden.count() >= 1);
    }

    void focusMovedByCodeHidesPanel()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy hidden(&guard, &TextFocusGuard::inputPanelHidden);
        item("field")->forceActiveFocus();
        QCOMPARE(hidden.count(), 0);
        item("button")->forceActiveFocus();   // a dialog's OK button, a page taking the focus
        QVERIFY(hidden.count() >= 1);
    }

    void focusFromFieldToFieldKeepsPanel()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy hidden(&guard, &TextFocusGuard::inputPanelHidden);
        item("field")->forceActiveFocus();
        item("entry")->forceActiveFocus();
        QVERIFY(item("entry")->hasActiveFocus());
        QCOMPARE(hidden.count(), 0);
    }

    void pressAwayHidesPanel()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy hidden(&guard, &TextFocusGuard::inputPanelHidden);
        item("field")->forceActiveFocus();
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(40, 25));   // on the field: keeps typing
        QCOMPARE(hidden.count(), 0);
        QTest::mouseClick(&v, Qt::LeftButton, {}, QPoint(290, 190));
        QVERIFY(hidden.count() >= 1);
    }

    void fieldDestroyedHidesPanel()
    {
        QQuickWindow v;
        if (!load(v)) QSKIP("no active window on this platform");
        TextFocusGuard guard(&v);
        QSignalSpy hidden(&guard, &TextFocusGuard::inputPanelHidden);
        QQuickItem *field = item("field");
        field->forceActiveFocus();
        delete field;   // its page unloaded while the keyboard was up
        QTest::touchEvent(&v, QTest::createTouchDevice()).press(0, QPoint(290, 190));
        QVERIFY(hidden.count() >= 1);
    }
};

QTEST_MAIN(TstTextFocus)
#include "tst_textfocus.moc"
