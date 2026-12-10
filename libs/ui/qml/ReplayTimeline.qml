// Floating SpaceX-style LOG REPLAY scrubber capsule above the bottom command console.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: tl
    width: Math.min(520, Theme.winW - 260)
    height: 42
    radius: Theme.radiusLg
    color: Qt.rgba(12 / 255, 15 / 255, 22 / 255, 0.94)
    border.width: 1
    border.color: Theme.borderInput

    component LrtButton: Rectangle {
        id: b
        property string label
        property real labelSize: Theme.px(11)
        signal clicked()
        width: 28; height: 26; radius: Theme.radiusSm
        color: m.containsMouse ? Theme.cmdButtonHover : Theme.cmdButton
        border.width: 1
        border.color: m.containsMouse ? Theme.borderHover : Theme.borderInput
        Text {
            anchors.centerIn: parent
            text: Theme.tr(b.label)
            color: Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: b.labelSize
        }
        MouseArea { id: m; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: b.clicked() }
    }
    component Time: Text {
        width: 44
        horizontalAlignment: Text.AlignHCenter
        color: Theme.textMutedBright
        font.family: Theme.fontData
        font.pixelSize: Theme.px(11)
        font.features: { "tnum": 1 }
    }

    Row {
        x: 12
        height: parent.height
        spacing: 8
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: repTxt.implicitWidth + 12
            height: 20
            radius: Theme.radiusXs
            color: Qt.rgba(76 / 255, 154 / 255, 1, 0.14)
            border.color: Qt.rgba(76 / 255, 154 / 255, 1, 0.4)
            border.width: 1
            Text {
                id: repTxt
                anchors.centerIn: parent
                text: qsTr("REPLAY")
                color: Theme.accentIce
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(10)
                font.weight: Font.Bold
                font.letterSpacing: 1.2
            }
        }
        LrtButton {
            objectName: "replayPlay"
            anchors.verticalCenter: parent.verticalCenter
            label: Replay.playing ? "❚❚" : "▶"
            ToolTip.visible: false
            onClicked: Replay.playPause()
        }
        Time { anchors.verticalCenter: parent.verticalCenter; text: Replay.currentText }
        Slider {
            id: scrub
            anchors.verticalCenter: parent.verticalCenter
            width: tl.width - 12 - 8 * 5 - (repTxt.implicitWidth + 12) - 28 - 44 - 44 - 28 - 18
            from: 0; to: 1
            value: Replay.fraction
            live: true
            onMoved: Replay.scrub(value)
            background: Rectangle {
                x: scrub.leftPadding
                y: scrub.topPadding + scrub.availableHeight / 2 - height / 2
                width: scrub.availableWidth
                height: 4
                radius: 2
                color: Qt.rgba(1, 1, 1, 0.10)
                Rectangle {
                    width: scrub.visualPosition * parent.width
                    height: parent.height
                    radius: 2
                    color: Theme.accentBlue
                }
            }
            handle: Rectangle {
                x: scrub.leftPadding + scrub.visualPosition * (scrub.availableWidth - width)
                y: scrub.topPadding + scrub.availableHeight / 2 - height / 2
                width: 12; height: 12; radius: 6
                color: "#FFFFFF"
                border.color: Theme.accentBlue
                border.width: 2
                scale: scrub.hovered || scrub.pressed ? 1.15 : 1
            }
        }
        Time { anchors.verticalCenter: parent.verticalCenter; text: Replay.totalText }
    }
    LrtButton {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: 26
        label: "×"
        labelSize: 15
        HoverTip { text: "Unload log" }
        onClicked: Replay.unload()
    }
}
