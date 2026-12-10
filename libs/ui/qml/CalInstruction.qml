// Live calibration prompt banner with semantic left accent bar (running/ok/error).
import QtQuick

Rectangle {
    id: box
    property string text: ""
    property string kind: ""
    width: parent ? parent.width : 324
    height: label.implicitHeight + 18
    radius: Theme.radiusSm
    color: Theme.bgRecessed
    border.color: Theme.borderSubtle
    border.width: 1
    Rectangle {
        x: 0; y: 4
        width: 3
        height: parent.height - 8
        radius: 1.5
        color: box.kind === "running" ? Theme.accentOrange : box.kind === "ok" ? Theme.accentGreen
             : box.kind === "error" ? Theme.accentRed : Theme.accentBlue
    }
    Text {
        id: label
        x: 14
        y: 9
        width: parent.width - 24
        text: Theme.tr(box.text)
        wrapMode: Text.Wrap
        color: box.kind === "error" ? Theme.statusRed : Theme.textMain
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(13)
        font.weight: Font.Medium
        lineHeight: 1.25
    }
}
