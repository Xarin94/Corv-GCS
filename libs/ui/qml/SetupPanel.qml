// Bento card container for Setup subpages: matte obsidian-graphite surface,
// Space Grotesk section title, and subtle architectural hairline.
import QtQuick

Rectangle {
    id: panel
    property string title
    default property alias body: inner.data
    width: 360
    height: inner.implicitHeight + 68
    radius: Theme.radiusLg
    color: Theme.bgSurface
    border.color: Theme.borderPanel
    border.width: Theme.hairline

    Text {
        x: 18
        y: 16
        text: Theme.tr(panel.title)
        color: Theme.textMain
        font.family: Theme.fontDisplay
        font.pixelSize: Theme.px(12)
        font.weight: Font.Bold
        font.letterSpacing: 1.6
    }
    Rectangle { x: 18; y: 42; width: panel.width - 36; height: Theme.hairline; color: Theme.borderSubtle }
    Column {
        id: inner
        x: 18
        y: 54
        width: panel.width - 36
        spacing: 10
    }
}
