// Left slide-out telemetry drawer shell (EKF STATUS & VIBRATION FFT):
// obsidian surface, Space Grotesk header, and clean time-window pill badge.
import QtQuick
import QtQuick.Layouts

Rectangle {
    id: bar
    default property alias content: col.data
    property string title
    property string window
    width: Theme.ekfBarW
    color: Theme.bgDrawer
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.borderAccent }

    ColumnLayout {
        id: col
        x: 14
        y: 12
        width: parent.width - 28
        height: parent.height - 24
        spacing: 8
        RowLayout {
            Layout.fillWidth: true
            Text {
                text: Theme.tr(bar.title)
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(13)
                font.weight: Font.Bold
                font.letterSpacing: 1.6
            }
            Item { Layout.fillWidth: true }
            Rectangle {
                implicitWidth: winTxt.implicitWidth + 12
                implicitHeight: 20
                radius: Theme.radiusPill
                color: Theme.bgControl
                border.color: Theme.borderSubtle
                border.width: 1
                Text {
                    id: winTxt
                    anchors.centerIn: parent
                    text: Theme.tr(bar.window)
                    color: Theme.textMuted
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(10)
                }
            }
        }
    }
}
