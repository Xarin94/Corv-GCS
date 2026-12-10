// Enlarged tactile vision toggle button inside the header's segmented capsule (38×34 px):
// distinct key surface, generous hit target, 19 px vector icon, and crisp active accent pill.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property var icon: null
    property string label: ""
    property bool active: false
    property color accent: Theme.accentBlue
    property string tooltip: ""
    signal clicked()

    readonly property color fg: active ? Theme.textMain : (mouse.containsMouse ? Theme.textMain : Theme.textMutedBright)
    width: 38
    height: 34
    radius: Theme.radiusSm
    color: active ? Qt.rgba(accent.r, accent.g, accent.b, mouse.containsMouse ? 0.24 : 0.16)
         : (mouse.containsMouse ? Theme.bgControlHover : Theme.bgControl)
    border.color: active ? Qt.rgba(accent.r, accent.g, accent.b, 0.60)
                : (mouse.containsMouse ? Theme.borderHover : Theme.borderSubtle)
    border.width: 1
    Behavior on color { ColorAnimation { duration: 120 } }

    SvgIcon {
        visible: b.icon !== null
        anchors.centerIn: parent
        width: 19
        height: 19
        parts: b.icon ? b.icon : []
        color: b.active && !Qt.colorEqual(b.accent, Theme.accentBlue) ? b.accent : b.fg
    }
    Text {
        visible: b.label.length > 0
        anchors.centerIn: parent
        text: Theme.tr(b.label)
        color: b.fg
        font.family: Theme.fontData
        font.pixelSize: Theme.px(12)
        font.weight: Font.Bold
        font.letterSpacing: 0.5
    }
    Rectangle {
        visible: b.active
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        anchors.horizontalCenter: parent.horizontalCenter
        width: 8
        height: 2
        radius: 1
        color: b.accent
    }
    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: b.clicked()
    }
    ToolTip.visible: tooltip.length > 0 && mouse.containsMouse
    ToolTip.delay: 450
    ToolTip.text: Theme.tr(tooltip)
}
