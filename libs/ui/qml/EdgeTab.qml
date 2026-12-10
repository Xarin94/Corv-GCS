// Minimalist lateral pull-tab handle on the left/right edges (EKF STATUS, FFT, GCS OPTIONS):
// stays tucked along the viewport edge, brightening cleanly on hover or when open.
import QtQuick

Rectangle {
    id: tab
    property string label
    property bool rightEdge: false
    property bool open: false
    property string tip: ""
    signal clicked()
    HoverTip { text: tab.tip }

    width: 26
    height: col.implicitHeight + 24
    color: mouse.containsMouse ? Theme.toggleBgHover : Theme.toggleBg
    border.color: open ? Theme.borderAccentMid : Theme.borderInput
    border.width: 1
    topLeftRadius: rightEdge ? Theme.radiusMd : 0
    bottomLeftRadius: rightEdge ? Theme.radiusMd : 0
    topRightRadius: rightEdge ? 0 : Theme.radiusMd
    bottomRightRadius: rightEdge ? 0 : Theme.radiusMd
    Behavior on color { ColorAnimation { duration: 140 } }

    // Active indicator bar when drawer is open
    Rectangle {
        visible: tab.open
        x: tab.rightEdge ? 0 : parent.width - width
        y: 8
        width: 2
        height: parent.height - 16
        radius: 1
        color: Theme.accentBlue
    }

    Column {
        id: col
        anchors.centerIn: parent
        spacing: 8
        Item {
            width: 12
            height: txt.implicitWidth
            anchors.horizontalCenter: parent.horizontalCenter
            Text {
                id: txt
                anchors.centerIn: parent
                rotation: tab.rightEdge ? 90 : -90
                text: Theme.tr(tab.label)
                color: tab.open || mouse.containsMouse ? Theme.textMain : Theme.textMuted
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(10)
                font.weight: Font.DemiBold
                font.letterSpacing: 1.5
            }
        }
        SvgIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 10
            height: 10
            viewBox: 12
            readonly property bool pointLeft: tab.rightEdge ? !tab.open : tab.open
            parts: [{ d: pointLeft ? "M8 2.5L4 6l4 3.5" : "M4 2.5L8 6 4 9.5", stroke: 1.8, cap: "round", join: "round" }]
            color: tab.open ? Theme.accentBlue : (mouse.containsMouse ? Theme.textMain : Theme.textDim)
        }
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: tab.clicked()
    }
}
