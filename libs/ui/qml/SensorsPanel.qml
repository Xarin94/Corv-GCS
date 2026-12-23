// SENSORS lateral drawer: one card per kind of sensor the vehicle has, its readings over a one-minute trace.
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls.Basic
import Corv.Ui

LeftBar {
    id: bar
    title: "SENSORS"
    window: "LAST 60 s"

    Text {
        Layout.fillWidth: true
        visible: Sensors.cards.length === 0
        text: Theme.tr("WAITING FOR SENSOR DATA")
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        font.weight: Font.Medium
        font.letterSpacing: 0.9
    }

    Flickable {
        id: flick
        Layout.fillWidth: true
        Layout.fillHeight: true
        contentHeight: col.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            width: 5
            policy: ScrollBar.AsNeeded
            contentItem: Rectangle { radius: 2.5; color: Theme.textDim; opacity: 0.5 }
            background: Item {}
        }

        Column {
            id: col
            width: flick.width
            spacing: 8

            Repeater {
                model: Sensors.cards.length
                delegate: Rectangle {
                    id: card
                    required property int index
                    readonly property var info: Sensors.cards[index] || ({ title: "", note: "", rows: [], trace: [], traceName: "" })
                    width: col.width
                    height: body.implicitHeight + 18
                    radius: Theme.radiusMd
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle
                    border.width: 1

                    Column {
                        id: body
                        x: 10
                        y: 9
                        width: parent.width - 20
                        spacing: 4

                        Text {
                            text: Theme.tr(card.info.title)
                            color: Theme.textMain
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.px(11)
                            font.weight: Font.Bold
                            font.letterSpacing: 1
                        }
                        Text {
                            width: parent.width
                            visible: text.length > 0
                            text: Theme.tr(card.info.note)
                            wrapMode: Text.Wrap
                            color: Theme.textDim
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.px(10)
                        }
                        Repeater {
                            model: card.info.rows.length   // the number alone: the rows stay, their values change
                            delegate: Item {
                                id: line
                                required property int index
                                readonly property var modelData: card.info.rows[index] || ({ k: "", v: "", unit: "", status: "" })
                                readonly property color tone: modelData.status === "critical" ? Theme.statusRed
                                                            : modelData.status === "warning" ? Theme.accentOrange : Theme.textMain
                                width: body.width
                                height: Theme.px(16)
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: (line.modelData.status ? "▲ " : "") + Theme.tr(line.modelData.k)
                                    color: line.modelData.status ? line.tone : Theme.textMuted
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(10)
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 0.5
                                }
                                Text {
                                    anchors.right: unit.left
                                    anchors.rightMargin: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: Theme.tr(line.modelData.v)
                                    textFormat: Text.PlainText
                                    color: line.tone
                                    font.family: Theme.fontData
                                    font.pixelSize: Theme.px(12)
                                }
                                Text {
                                    id: unit
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 36
                                    text: line.modelData.unit
                                    color: Theme.textDim
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(10)
                                }
                            }
                        }

                        // The last minute of one of them, between its own least and most
                        Item {
                            id: plot
                            readonly property var trace: card.info.trace
                            readonly property real least: trace.length ? Math.min(...trace) : 0
                            readonly property real most: trace.length ? Math.max(...trace) : 0
                            visible: trace.length > 1
                            width: parent.width
                            height: 42
                            onTraceChanged: if (bar.visible) line60.requestPaint()
                            function label(v) { return v.toFixed(most - least < 0.1 ? 3 : most - least < 1 || Math.abs(most) < 10 ? 2 : 1) }
                            Text {
                                id: name
                                text: Theme.tr(card.info.traceName)
                                color: Theme.textDim
                                font.family: Theme.fontUi
                                font.pixelSize: Theme.px(9)
                            }
                            Text {
                                anchors.right: parent.right
                                text: plot.label(plot.least) + " – " + plot.label(plot.most)
                                color: Theme.textDim
                                font.family: Theme.fontData
                                font.pixelSize: Theme.px(9)
                            }
                            Canvas {
                                id: line60
                                y: 13
                                width: parent.width
                                height: 28
                                readonly property color ink: Theme.accentBlue
                                onInkChanged: requestPaint()
                                onPaint: {
                                    const ctx = getContext("2d")
                                    ctx.clearRect(0, 0, width, height)
                                    const t = plot.trace
                                    if (t.length < 2) return
                                    const span = plot.most - plot.least
                                    ctx.strokeStyle = ink
                                    ctx.lineWidth = 1.5
                                    ctx.lineJoin = "round"
                                    ctx.beginPath()
                                    for (let i = 0; i < t.length; ++i) {
                                        // The newest at the right edge, a minute across
                                        const x = width - (t.length - 1 - i) * width / 239
                                        const y = span > 0 ? height - 2 - (t[i] - plot.least) / span * (height - 4) : height / 2
                                        if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                                    }
                                    ctx.stroke()
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
