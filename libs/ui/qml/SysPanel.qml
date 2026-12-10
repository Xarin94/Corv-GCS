// Bento card container inside SYS CONFIG: matte graphite surface,
// crisp Space Grotesk header, and clean row spacing.
import QtQuick

Rectangle {
    id: panel
    property string title
    default property alias body: inner.data
    width: 366
    height: inner.implicitHeight + 16 + header.height + 12 + 10 + 2 * Theme.hairline
    radius: Theme.radiusLg
    color: Theme.bgSurface
    border.color: Theme.borderPanel
    border.width: Theme.hairline

    Item {
        id: header
        x: 18
        y: 15
        width: parent.width - 36
        height: 26
        Text {
            text: Theme.tr(panel.title)
            color: Theme.textMain
            font.family: Theme.fontDisplay
            font.pixelSize: Theme.px(12)
            font.weight: Font.Bold
            font.letterSpacing: 1.6
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.hairline; color: Theme.borderSubtle }
    }
    Column {
        id: inner
        x: header.x
        y: header.y + header.height + 12
        width: header.width
        spacing: 2
    }
}
