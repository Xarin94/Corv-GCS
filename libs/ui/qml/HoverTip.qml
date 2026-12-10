// Minimalist dark-obsidian tooltip with crisp 1 px border and readable IBM Plex Sans text.
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: tip
    property string text
    anchors.fill: parent
    HoverHandler { id: hover }
    ToolTip {
        visible: hover.hovered && tip.text.length > 0
        delay: 500
        y: -height - 6
        padding: 8
        leftPadding: 10
        rightPadding: 10
        width: Math.min(implicitWidth, 340)
        background: Rectangle {
            radius: Theme.radiusSm
            color: Theme.bgPopup
            border.color: Theme.borderHover
            border.width: 1
        }
        contentItem: Text {
            text: Theme.tr(tip.text)
            wrapMode: Text.Wrap
            color: Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
            lineHeight: 1.25
        }
    }
}
