// Floating popover card inside the Flight Plan dock (Route Settings, Camera & Gimbal, Radio Link).
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: pop
    property string title
    default property alias body: inner.data
    signal closeRequested()

    x: 8
    y: 8
    width: parent ? parent.width - 16 : 310
    height: Math.min(inner.implicitHeight + head.height + 2, (parent ? parent.height : 600) - 16)
    z: 30
    radius: Theme.radiusLg
    color: Theme.bgPopup
    border.color: Theme.borderHover
    border.width: 1

    Rectangle {
        z: -1
        anchors.fill: parent
        anchors.margins: -8
        anchors.topMargin: 4
        anchors.bottomMargin: -14
        radius: Theme.radiusLg + 4
        color: Qt.rgba(0, 0, 0, 0.48)
    }
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = false }

    Item {
        id: head
        x: 1
        width: parent.width - 2
        height: 36
        Text {
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(pop.title)
            color: Theme.textMain
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.px(12)
            font.weight: Font.Bold
            font.letterSpacing: 1.6
        }
        FpIconButton {
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            glyph: "×"
            tip: "Close"
            onClicked: pop.closeRequested()
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
    }
    Flickable {
        id: flick
        x: 1
        y: head.height
        width: parent.width - 2
        height: parent.height - head.height - 1
        contentHeight: inner.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { width: 5 }
        Column {
            id: inner
            width: flick.width
        }
    }
}
