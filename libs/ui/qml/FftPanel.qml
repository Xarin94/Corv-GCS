// VIBRATION FFT lateral drawer: dominant harmonics card, segmented GYRO | ACC pill switch,
// live PSD spectrum with 10 s peak hold, and 60 s spectrogram waterfall.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Corv.Ui

LeftBar {
    id: bar
    title: "VIBRATION FFT"
    window: "LAST 2 s"

    component Small: Text {
        color: Theme.textMuted
        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.DemiBold; font.letterSpacing: 0.5
    }
    component SectionTitle: Text {
        color: Theme.textMain
        font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 1
    }

    // ── Dominant harmonic lines card ──
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: peakGrid.implicitHeight + 16
        radius: Theme.radiusMd
        color: Theme.bgElevated
        border.color: Theme.borderSubtle
        border.width: 1

        GridLayout {
            id: peakGrid
            x: 10; y: 8
            width: parent.width - 20
            columns: 2
            columnSpacing: 10
            rowSpacing: 6
            Repeater {
                model: Fft.peaks
                delegate: Item {
                    id: peak
                    required property var modelData
                    required property int index
                    Layout.columnSpan: 2
                    Layout.fillWidth: true
                    implicitHeight: peakCol.implicitHeight
                    Text {
                        width: 38
                        text: Theme.tr(peak.modelData.label)
                        color: Theme.textDim
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1
                    }
                    Column {
                        id: peakCol
                        x: 44
                        width: parent.width - x
                        spacing: 1
                        Text {
                            width: parent.width
                            visible: !!peak.modelData.none
                            text: Theme.tr(peak.modelData.none || "")
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
                        }
                        Text {
                            width: parent.width
                            visible: !!peak.modelData.main
                            textFormat: Text.StyledText
                            text: Theme.tr(peak.modelData.main || "")
                            wrapMode: Text.Wrap
                            color: Theme.textMain
                            font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                        }
                        Text {
                            width: parent.width
                            visible: !!peak.modelData.more
                            text: Theme.tr(peak.modelData.more || "")
                            wrapMode: Text.Wrap
                            color: peak.modelData.moreDim ? Theme.textDim : Theme.textMuted
                            font.family: peak.modelData.moreDim ? Theme.fontUi : Theme.fontData
                            font.pixelSize: Theme.px(10)
                        }
                    }
                }
            }
        }
    }

    // ── Live Spectrum Card ──
    Rectangle {
        Layout.fillWidth: true
        implicitHeight: specCol.implicitHeight + 20
        radius: Theme.radiusMd
        color: Theme.bgElevated
        border.color: Theme.borderSubtle
        border.width: 1

        ColumnLayout {
            id: specCol
            x: 10; y: 10
            width: parent.width - 20
            spacing: 4

            RowLayout {
                Layout.fillWidth: true
                SectionTitle { text: qsTr("SPECTRUM · NOW") }
                Item { Layout.fillWidth: true }
                // Segmented GYRO | ACC pill control
                Rectangle {
                    implicitWidth: seg.implicitWidth + 4
                    implicitHeight: 24
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.width: 1
                    border.color: Theme.borderSubtle
                    Row {
                        id: seg
                        x: 2; y: 2
                        spacing: 2
                        Repeater {
                            model: [["gyro", "GYRO"], ["accel", "ACC"]]
                            delegate: Rectangle {
                                required property var modelData
                                readonly property bool active: Fft.sensor === modelData[0]
                                width: segText.implicitWidth + 14
                                height: 20
                                radius: Theme.radiusXs
                                color: active ? Theme.bgActiveTab : "transparent"
                                border.width: active ? 1 : 0
                                border.color: Theme.borderInput
                                Text {
                                    id: segText
                                    anchors.centerIn: parent
                                    text: Theme.tr(parent.modelData[1])
                                    color: parent.active ? Theme.textMain : (segMouse.containsMouse ? Theme.textMutedBright : Theme.textDim)
                                    font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.8
                                }
                                MouseArea { id: segMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: Fft.sensor = parent.modelData[0] }
                            }
                        }
                    }
                }
            }
            Flow {
                Layout.fillWidth: true
                spacing: 8
                Text {
                    text: Theme.tr(Fft.sourceText)
                    color: Theme.textMuted
                    font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                }
                CfgSelect {
                    visible: Fft.streams.length > 0
                    enabled: Fft.streams.length > 1
                    width: Math.min(bar.width - 48, 220)
                    implicitHeight: 22
                    fontSize: Theme.px(9.5)
                    tip: "IMU samples of the log the spectrum is computed from"
                    options: Fft.streams
                    value: Fft.stream
                    onPicked: (v) => Fft.selectStream(v)
                }
            }
            Text {
                Layout.fillWidth: true
                text: Theme.tr(Fft.unit)
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
            }
            SpectrumView {
                id: live
                mode: "live"
                Layout.fillWidth: true
                Layout.preferredHeight: Theme.clamp(104, 19 * Theme.vh, 176)
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                Row { spacing: 4; Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 10; height: 2.5; radius: 1; color: "#4C9AFF" } Small { text: qsTr("NOW") } }
                Row { spacing: 4; Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 10; height: 2.5; radius: 1; color: "#F59E0B" } Small { text: qsTr("PEAK 10 s") } }
                Item { Layout.fillWidth: true }
                Text { text: live.readout; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
            }
        }
    }

    // ── Waterfall Card ──
    Rectangle {
        Layout.fillWidth: true
        Layout.fillHeight: true
        radius: Theme.radiusMd
        color: Theme.bgElevated
        border.color: Theme.borderSubtle
        border.width: 1

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 10
            spacing: 4
            SectionTitle { text: qsTr("WATERFALL · LAST 60 s") }
            Text {
                text: qsTr("frequency down, time to the right, colour = level")
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
            }
            SpectrumView {
                id: wf
                mode: "waterfall"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 110
            }
            RowLayout {
                Layout.fillWidth: true
                spacing: 6
                Rectangle {
                    width: 68; height: 6; radius: 3
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.00; color: Qt.rgba(0, 0, 4 / 255, 1) }
                        GradientStop { position: 0.14; color: Qt.rgba(40 / 255, 11 / 255, 84 / 255, 1) }
                        GradientStop { position: 0.29; color: Qt.rgba(101 / 255, 21 / 255, 110 / 255, 1) }
                        GradientStop { position: 0.43; color: Qt.rgba(159 / 255, 42 / 255, 99 / 255, 1) }
                        GradientStop { position: 0.57; color: Qt.rgba(212 / 255, 72 / 255, 66 / 255, 1) }
                        GradientStop { position: 0.71; color: Qt.rgba(245 / 255, 125 / 255, 21 / 255, 1) }
                        GradientStop { position: 0.86; color: Qt.rgba(250 / 255, 193 / 255, 39 / 255, 1) }
                        GradientStop { position: 1.00; color: Qt.rgba(252 / 255, 1, 164 / 255, 1) }
                    }
                }
                Text { text: wf.rangeText; color: Theme.textMuted; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                Item { Layout.fillWidth: true }
                Text { text: wf.readout; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
            }
        }
    }
}
