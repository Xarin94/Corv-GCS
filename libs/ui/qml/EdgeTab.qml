// Minimalist lateral pull-tab handle on the left/right edges (EKF STATUS, FFT, GCS OPTIONS):
// stays tucked along the viewport edge, brightening cleanly on hover or when open.
import QtQuick

Rectangle {
    id: tab
    property string label
    property bool rightEdge: false
    property bool open: false
    property bool primary: false
    property string tip: ""
    signal clicked()
    HoverTip { text: tab.tip }

    width: primary ? 28 : 24
    height: col.implicitHeight + (primary ? 24 : 18)
    color: mouse.containsMouse ? Theme.toggleBgHover : (primary ? Theme.glassHudStrong : Theme.toggleBg)
    border.color: open ? Theme.borderAccentMid : (primary ? Theme.borderHover : Theme.borderInput)
    border.width: 1
    topLeftRadius: rightEdge ? Theme.radiusMd : 0
    bottomLeftRadius: rightEdge ? Theme.radiusMd : 0
    topRightRadius: rightEdge ? 0 : Theme.radiusMd
    bottomRightRadius: rightEdge ? 0 : Theme.radiusMd
    Behavior on color { ColorAnimation { duration: 140 } }

    // Active indicator bar when drawer is open (or subtle accent on the primary operational tab)
    Rectangle {
        visible: tab.open || tab.primary
        x: tab.rightEdge ? 0 : parent.width - width
        y: 8
        width: 2
        height: parent.height - 16
        radius: 1
        color: Theme.accentBlue
        opacity: tab.open ? 1.0 : 0.45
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
                color: tab.open || mouse.containsMouse ? Theme.textMain : (tab.primary ? Theme.textNav : Theme.textMuted)
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(tab.primary ? 10 : 9.5)
                font.weight: tab.primary || tab.open ? Font.Bold : Font.DemiBold
                font.letterSpacing: tab.primary ? 1.5 : 1.2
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
