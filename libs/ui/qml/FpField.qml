// Schema-driven field of the Flight Plan inspector & popovers: clean uppercase label
// paired with a select, Tesla-style pill switch, or tabular numeric input.
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: f
    property var field: ({})
    property bool compact: false
    property real selectWidth: 136
    signal edited(string key, var value)

    readonly property bool off: !!field.disabled
    width: parent ? parent.width : 280
    implicitHeight: compact ? 22 : 26
    opacity: off ? 0.4 : 1

    Text {
        id: lbl
        anchors.verticalCenter: parent.verticalCenter
        width: Math.min(implicitWidth, f.width - ctl.width - 8)
        elide: Text.ElideRight
        text: Theme.tr(String(f.field.label || "")).toUpperCase()
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(10)
        font.weight: Font.Medium
        font.letterSpacing: 0.5
    }

    Item {
        id: ctl
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: f.field.type === "select" ? f.selectWidth : f.field.type === "check" ? 32 : num.width + (f.field.unit ? 5 + unit.width : 0)
        height: f.field.type === "check" ? 18 : 22

        CfgSelect {
            visible: f.field.type === "select"
            enabled: !f.off
            anchors.fill: parent
            fontSize: Theme.px(10.5)
            options: f.field.options || []
            value: (f.field.options && f.field.options[f.field.current]) ? f.field.options[f.field.current].value : ""
            onPicked: (v) => f.edited(f.field.key, v)
        }

        // Pill toggle switch
        Rectangle {
            visible: f.field.type === "check"
            width: 32
            height: 18
            radius: 9
            color: f.field.checked ? Theme.accentBlue : Theme.bgControl
            border.color: f.field.checked ? Theme.accentBlue : Theme.borderInput
            border.width: 1
            Behavior on color { ColorAnimation { duration: 140 } }
            Rectangle {
                width: 12; height: 12; radius: 6
                x: f.field.checked ? parent.width - width - 3 : 3
                y: 3
                color: "#FFFFFF"
                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            }
            MouseArea {
                anchors.fill: parent
                enabled: !f.off
                cursorShape: Qt.PointingHandCursor
                onClicked: f.edited(f.field.key, !f.field.checked)
            }
        }

        CfgInput {
            id: num
            visible: f.field.type === "number"
            enabled: !f.off
            width: f.compact ? 60 : 68
            height: 22
            fontSize: Theme.px(11)
            numeric: true
            leftPadding: 6
            rightPadding: 6
            horizontalAlignment: TextInput.AlignRight
            text: f.field.value !== undefined ? f.field.value : ""
            placeholderText: f.field.placeholder || ""
            onCommitted: (t) => f.edited(f.field.key, t)
        }
        Text {
            id: unit
            visible: f.field.type === "number" && !!f.field.unit
            anchors.left: num.right
            anchors.leftMargin: 5
            anchors.verticalCenter: parent.verticalCenter
            width: f.field.unit ? Math.max(22, implicitWidth) : 0
            text: Theme.tr(f.field.unit || "")
            color: Theme.textDim
            font.family: Theme.fontData
            font.pixelSize: Theme.px(10)
        }
    }

    HoverHandler { id: hov }
    ToolTip.visible: hov.hovered && !!f.field.title
    ToolTip.text: Theme.tr(f.field.title || "")
    ToolTip.delay: 600
}
