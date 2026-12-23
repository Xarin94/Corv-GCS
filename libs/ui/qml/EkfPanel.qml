// EKF STATUS lateral drawer: estimator source & pill flags above three Bento telemetry chart cards.
import QtQuick
import QtQuick.Layouts
import Corv.Ui

LeftBar {
    id: bar
    title: "EKF STATUS"
    window: "LAST 20 s"

    component Chip: Row {
        property var chip
        readonly property string tone: chip.status === "warning" ? "#F59E0B" : chip.status === "critical" ? "#F87171" : ""
        spacing: 4
        Text {
            text: (parent.tone ? "▲ " : "") + parent.chip.k
            color: parent.tone || Theme.textDim
            font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.DemiBold; font.letterSpacing: 0.5
        }
        Text {
            text: parent.chip.v
            color: parent.tone || Theme.textMutedBright
            font.family: Theme.fontData; font.pixelSize: Theme.px(10)
        }
    }

    component Flag: Rectangle {
        property string label
        property string level
        readonly property color c: level === "good" ? Theme.accentGreen : level === "warning" ? Theme.accentOrange
                                 : level === "critical" ? Theme.statusRed : Theme.textMuted
        implicitWidth: ft.implicitWidth + 12
        implicitHeight: 20
        radius: Theme.radiusXs
        color: Qt.rgba(c.r, c.g, c.b, 0.10)
        border.width: 1
        border.color: Qt.rgba(c.r, c.g, c.b, 0.35)
        Text {
            id: ft
            anchors.centerIn: parent
            text: (parent.level === "good" ? "✓ " : parent.level === "critical" ? "✕ " : parent.level === "warning" ? "▲ " : "• ")
                  + parent.label
            color: parent.level === "good" ? Theme.textMutedBright : parent.c
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(10)
            font.weight: Font.DemiBold
            font.letterSpacing: 0.5
        }
    }

    Text {
        Layout.fillWidth: true
        text: Theme.tr(Ekf.sourceText)
        elide: Text.ElideRight
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        font.weight: Font.Medium
        font.letterSpacing: 0.9
    }

    Flow {
        Layout.fillWidth: true
        spacing: 4
        visible: Ekf.flags.length > 0
        Repeater {
            model: Ekf.flags
            delegate: Flag { required property var modelData; label: modelData.label; level: modelData.state }
        }
    }

    // The three cards share the height there is; on a short screen they keep what they need, and scroll
    Flickable {
        id: flick
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentWidth: width
        contentHeight: cards.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        interactive: contentHeight > height
        ColumnLayout {
        id: cards
        width: flick.width
        height: Math.max(flick.height, implicitHeight)
        spacing: 8
    Repeater {
        model: 3
        delegate: Rectangle {
            id: cardWrap
            required property int index
            readonly property var info: Ekf.cards[index] || ({ title: "", unit: "", chips: [], legend: [] })
            Layout.fillWidth: true
            Layout.fillHeight: true
            Layout.preferredHeight: 1
            Layout.minimumHeight: cardCol.implicitHeight + 2 * cardCol.anchors.margins
            radius: Theme.radiusMd
            color: Theme.bgElevated
            border.color: Theme.borderSubtle
            border.width: 1

            ColumnLayout {
                id: cardCol
                anchors.fill: parent
                anchors.margins: Theme.compact ? 8 : 10
                spacing: 3

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        text: Theme.tr(cardWrap.info.title)
                        color: Theme.textMain
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.px(11)
                        font.weight: Font.Bold
                        font.letterSpacing: 1
                    }
                    Item { Layout.fillWidth: true }
                    Repeater {
                        model: cardWrap.info.chips.filter(c => !c.low)
                        delegate: Chip { required property var modelData; chip: modelData }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    Text {
                        Layout.fillWidth: true
                        text: cardWrap.info.unit
                        elide: Text.ElideRight
                        color: Theme.textDim
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.px(10)
                    }
                    Repeater {
                        model: cardWrap.info.chips.filter(c => c.low)
                        delegate: Chip { required property var modelData; chip: modelData }
                    }
                }
                EkfChart {
                    card: cardWrap.index
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: Theme.compact ? 40 : 54
                }
                Flow {
                    Layout.fillWidth: true
                    spacing: 10
                    Repeater {
                        model: cardWrap.info.legend
                        delegate: Row {
                            required property var modelData
                            spacing: 4
                            Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 2.5; radius: 1.25; color: parent.modelData.color }
                            Text {
                                text: Theme.tr(parent.modelData.name)
                                color: Theme.textMuted
                                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.DemiBold
                            }
                            Text {
                                width: Math.max(implicitWidth, 32)
                                text: Theme.tr(parent.modelData.value)
                                color: Theme.textMain
                                font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                            }
                        }
                    }
                }
            }
        }
    }
        }
    }
}
