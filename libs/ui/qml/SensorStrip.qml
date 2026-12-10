// Minimalist over-scene sensor telemetry pill (LIDAR & ROS live accumulation strips).
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: strip
    property string title
    property string state: "search"
    property string label
    property string count
    property var buttons: []
    signal clicked(int index)

    readonly property color stateColor: state === "hold" || state === "search" ? Theme.accentOrange
                                      : state === "error" ? Theme.statusRed
                                      : state === "full" ? Theme.accentBlue : Theme.accentGreen

    implicitWidth: row.implicitWidth + 24
    implicitHeight: 34
    radius: Theme.radiusPill
    color: Qt.rgba(10 / 255, 13 / 255, 19 / 255, 0.86)
    border.color: Theme.borderInput
    border.width: 1

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 10
        Rectangle {
            id: led
            anchors.verticalCenter: parent.verticalCenter
            width: 6.5; height: 6.5; radius: 3.25
            color: strip.stateColor
            SequentialAnimation on opacity {
                running: strip.state === "search" && strip.visible
                loops: Animation.Infinite
                onRunningChanged: if (!running) led.opacity = 1
                NumberAnimation { from: 1; to: 0.25; duration: 500 }
                NumberAnimation { from: 0.25; to: 1; duration: 500 }
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(strip.title)
            color: Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
            font.weight: Font.Bold
            font.letterSpacing: 1.8
        }
        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 1; height: 14; color: Theme.borderSubtle }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(84, implicitWidth)
            text: Theme.tr(strip.label)
            color: strip.stateColor
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
            font.weight: Font.DemiBold
            font.letterSpacing: 0.8
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(76, implicitWidth)
            horizontalAlignment: Text.AlignRight
            text: Theme.tr(strip.count)
            color: Theme.textMutedBright
            font.family: Theme.fontData
            font.pixelSize: Theme.px(11)
        }
        Repeater {
            model: strip.buttons
            delegate: Rectangle {
                id: btn
                required property var modelData
                required property int index
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(btnText.implicitWidth + 16, modelData.minWidth || 0)
                height: 22
                radius: Theme.radiusPill
                opacity: modelData.off ? 0.5 : 1
                color: modelData.on || modelData.rough ? Qt.rgba(76 / 255, 154 / 255, 1, 0.22)
                     : (btnHover.hovered ? Theme.bgControlHover : Theme.bgControl)
                border.width: 1
                border.color: modelData.on ? Theme.borderAccentMid : modelData.rough ? Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.6) : Theme.borderInput
                Text {
                    id: btnText
                    anchors.centerIn: parent
                    text: Theme.tr(btn.modelData.text)
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                }
                HoverHandler { id: btnHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: strip.clicked(btn.index) }
                ToolTip.visible: !!btn.modelData.tip && btnHover.hovered
                ToolTip.text: Theme.tr(btn.modelData.tip || "")
                ToolTip.delay: 500
            }
        }
    }
}
