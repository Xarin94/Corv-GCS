// Adaptive boolean control: renders a Tesla-style pill switch when paired with a label,
// or a crisp 16 px rounded checkbox when used standalone inside compact data tables.
import QtQuick

Item {
    id: c
    property bool checked: false
    property string text: ""
    property real fontSize: Theme.px(11)
    property string tip: ""
    signal toggled(bool checked)

    readonly property bool hasLabel: text.length > 0
    implicitHeight: hasLabel ? Math.max(26, label.implicitHeight, Theme.touchMin) : Math.max(24, Theme.touchMin)
    implicitWidth: hasLabel ? 40 + label.implicitWidth : 18
    opacity: enabled ? 1 : 0.45

    // Pill toggle switch (labelled setting rows)
    Rectangle {
        id: pill
        visible: c.hasLabel
        width: 30; height: 16
        radius: 8
        anchors.verticalCenter: parent.verticalCenter
        color: c.checked ? Theme.accentBlue : Theme.bgControl
        border.color: c.checked ? Theme.accentBlue : (mouse.containsMouse ? Theme.borderHover : Theme.borderInput)
        border.width: 1
        Behavior on color { ColorAnimation { duration: 130 } }

        Rectangle {
            width: 12; height: 12
            radius: 6
            y: 2
            x: c.checked ? 16 : 2
            color: c.checked ? "#FFFFFF" : Theme.textMuted
            Behavior on x { NumberAnimation { duration: 130; easing.type: Easing.OutCubic } }
        }
    }

    // Compact rounded checkbox (table cells without text)
    Rectangle {
        visible: !c.hasLabel
        width: 16; height: 16
        anchors.centerIn: parent
        radius: 4
        color: c.checked ? Theme.accentBlue : Theme.inputBg
        border.color: c.checked ? Theme.accentBlue : (mouse.containsMouse ? Theme.borderHover : Theme.borderInput)
        border.width: 1
        SvgIcon {
            anchors.centerIn: parent
            width: 11; height: 11
            visible: c.checked
            parts: [{ d: "M5 12.5l4.2 4.2L19 7", stroke: 2.8, cap: "round" }]
            color: "#FFFFFF"
        }
    }

    Text {
        id: label
        visible: c.hasLabel
        x: 38
        width: Math.max(0, c.width - 38)
        anchors.verticalCenter: parent.verticalCenter
        text: Theme.tr(c.text)
        wrapMode: Text.Wrap
        color: c.checked || mouse.containsMouse ? Theme.textMain : Theme.textMutedBright
        font.family: Theme.fontUi
        font.pixelSize: Math.round(c.fontSize)
        font.weight: Font.Medium
        font.letterSpacing: 0.3
        lineHeight: 1.25
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: c.enabled
        cursorShape: c.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: { c.checked = !c.checked; c.toggled(c.checked) }
    }
    HoverTip { text: c.tip }
}
