// Precision slider control: 4 px pill track with active progress fill,
// circular tactile thumb, and tabular IBM Plex Mono readout.
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: s
    property real from: 0
    property real to: 1
    property real stepSize: 0.01
    property real value: 0
    property string valueText: value.toFixed(2)
    property bool bound: false
    signal moved(real value)

    implicitHeight: 18
    implicitWidth: 185

    Slider {
        id: sl
        x: 0
        width: s.width - valueLabel.width - 10
        anchors.verticalCenter: parent.verticalCenter
        height: 18
        from: s.from
        to: s.to
        stepSize: s.stepSize
        value: s.value
        padding: 0
        onMoved: { if (!s.bound) s.value = value; s.moved(value) }
        background: Rectangle {
            x: 0
            y: (sl.height - height) / 2
            width: sl.width
            height: 4
            radius: 2
            color: Theme.bgTrack
            Rectangle {
                width: sl.visualPosition * parent.width
                height: parent.height
                radius: 2
                color: Theme.accentBlue
            }
        }
        handle: Rectangle {
            x: sl.visualPosition * (sl.width - width)
            y: (sl.height - height) / 2
            width: 14
            height: 14
            radius: 7
            color: "#F8FAFC"
            border.color: Theme.accentBlue
            border.width: 2
        }
    }
    Text {
        id: valueLabel
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(40, implicitWidth)
        horizontalAlignment: Text.AlignRight
        text: s.valueText
        color: Theme.textMain
        font.family: Theme.fontData
        font.pixelSize: Theme.px(11)
    }
}
