// UAS geographical zone legend pill on the Flight Plan map.
import QtQuick
import Corv.Ui

Rectangle {
    id: lg
    width: col.implicitWidth + 20
    height: col.implicitHeight + 16
    radius: Theme.radiusMd
    color: Qt.rgba(10 / 255, 13 / 255, 19 / 255, 0.88)
    border.color: Theme.borderInput
    border.width: 1

    component Banded: Canvas {
        property color tone
        width: 18; height: 10
        onPaint: {
            const c = getContext("2d")
            c.fillStyle = tone
            c.fillRect(0, 0, width, height)
            c.strokeStyle = "rgba(0,0,0,0.85)"
            c.lineWidth = 2.2
            for (let x = -height; x < width; x += 6) {
                c.beginPath(); c.moveTo(x, height); c.lineTo(x + height, 0); c.stroke()
            }
        }
    }
    component Lbl: Text {
        color: Theme.textMutedBright
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
    }

    Column {
        id: col
        x: 10; y: 8
        spacing: 5
        Text { text: qsTr("UAS ZONES"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.2 }
        Row { spacing: 7; Banded { tone: "#EF4444" } Lbl { text: qsTr("No-fly / authorisation") } }
        Row { spacing: 7; Banded { tone: "#A855F7" } Lbl { text: qsTr("Conditions apply") } }
        Row {
            spacing: 7
            Row {
                Repeater {
                    model: [[15, "#ff541a"], [30, "#ff8c1a"], [60, "#ffc41a"], [90, "#e2e81e"], [120, "#8cde3c"]]
                    delegate: Rectangle {
                        required property var modelData
                        width: 22; height: 12
                        color: modelData[1]
                        Text { anchors.centerIn: parent; text: Theme.tr(parent.modelData[0]); color: "#090B0F"; font.family: Theme.fontData; font.pixelSize: Theme.px(8); font.bold: true }
                    }
                }
            }
            Lbl { text: qsTr("max m AGL") }
        }
    }
}
