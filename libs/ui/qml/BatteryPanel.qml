// The BATT menu of the command bar: each battery the vehicle reports with its cells one by one
// (BATTERY_STATUS), the spread between them, and what it knows of charge, capacity and temperature.
// Stays open over any tab until the chip or the cross closes it.
import QtQuick
import Corv.Ui

Rectangle {
    id: panel
    property bool open: false
    signal thresholdsRequested()
    signal closeRequested()

    visible: open
    width: 340
    height: Math.min(col.implicitHeight + 26, Theme.winH - Theme.chromeTop - Theme.cmdBarH - 16)   // it scrolls on a short screen
    radius: Theme.radiusLg
    color: Theme.bgPopup
    border.color: Theme.borderHover
    border.width: 1

    property var packs: []
    function refresh() { packs = Vehicle.batteryPacks() }
    onOpenChanged: if (open) refresh()
    // Four times a second is plenty to read
    Timer { interval: 250; repeat: true; running: panel.open; onTriggered: panel.refresh() }

    function known(v) { return v !== undefined && !isNaN(v) && v >= 0 }
    function cellColor(v) {
        return v <= SysConfig.batCritV ? Theme.accentRed : v <= SysConfig.batWarnV ? Theme.accentOrange : Theme.accentGreen
    }
    function duration(s) {
        const m = Math.floor(s / 60)
        return m >= 60 ? Math.floor(m / 60) + " h " + (m % 60) + " min" : m + " min " + (s % 60) + " s"
    }

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

    component Kv: Item {
        property string k
        property string v
        visible: v.length > 0
        width: 148
        height: 18
        Text { anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(parent.k); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Medium; font.letterSpacing: 0.7 }
        Text { anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter; text: parent.v; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: Theme.px(11) }
    }

    Flickable {
    anchors.fill: parent
    contentWidth: width
    contentHeight: col.implicitHeight + 26
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    interactive: contentHeight > height
    Column {
        id: col
        x: 14
        y: 12
        width: parent.width - 28
        spacing: 10

        Item {
            width: parent.width
            height: 20
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("BATTERY")
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(12)
                font.weight: Font.Bold
                font.letterSpacing: 0.8
            }
            FpIconButton {
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                glyph: "×"
                tip: "Close"
                onClicked: panel.closeRequested()
            }
        }

        Text {
            visible: panel.packs.length === 0
            width: parent.width
            wrapMode: Text.Wrap
            text: qsTr("No battery data from the vehicle")
            color: Theme.textMuted
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
        }

        Repeater {
            // By count, so that the cells are not made anew at every reading
            model: panel.packs.length
            delegate: Column {
                id: pk
                required property int index
                readonly property var b: panel.packs[index] || ({ cells: [] })
                readonly property var cells: b.cells || []
                readonly property int count: cells.length > 0 ? cells.length : (b.cellCount || 0)
                readonly property real low: cells.length ? Math.min.apply(null, cells) : 0
                readonly property real high: cells.length ? Math.max.apply(null, cells) : 0
                width: col.width
                spacing: 7

                Rectangle { visible: pk.index > 0; width: parent.width; height: 1; color: Theme.borderSubtle }

                Item {
                    width: parent.width
                    height: 24
                    Text {
                        id: volts
                        anchors.baseline: parent.bottom
                        anchors.baselineOffset: -4
                        text: pk.b.voltage > 0 ? pk.b.voltage.toFixed(2) + " V" : "--"
                        color: Theme.textMain
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(20)
                        font.weight: Font.Bold
                    }
                    Text {
                        anchors.left: volts.right
                        anchors.leftMargin: 10
                        anchors.baseline: volts.baseline
                        text: [pk.count > 0 ? pk.count + "S" : "", panel.known(pk.b.current) ? pk.b.current.toFixed(1) + " A" : ""].filter(t => t.length).join(" · ")
                        color: Theme.textMutedBright
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(12)
                    }
                    Text {
                        anchors.right: parent.right
                        anchors.baseline: volts.baseline
                        // The first one as the chip has it: from the voltage when the vehicle gives no percentage
                        readonly property int pct: pk.index === 0 ? BatteryState.pct : pk.b.remaining === undefined ? -1 : pk.b.remaining
                        text: (panel.packs.length > 1 ? "#" + ((pk.b.id || 0) + 1) + "  " : "") + (pct >= 0 ? pct + "%" : "")
                        color: pk.index === 0 ? BatteryState.stateCol : Theme.textMain
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(16)
                        font.weight: Font.Bold
                    }
                }

                // The cells: the bar from empty to full (SYS CONFIG -> BATTERY GAUGE)
                Grid {
                    objectName: "battCells"
                    visible: pk.cells.length > 0
                    width: parent.width
                    columns: 2
                    columnSpacing: 16
                    rowSpacing: 5
                    Repeater {
                        model: pk.cells.length
                        delegate: Item {
                            id: ce
                            required property int index
                            readonly property real v: pk.cells[index] || 0
                            readonly property real frac: Math.max(0, Math.min(1, (v - SysConfig.batMinV) / BatteryState.vSpan))
                            // The weakest one, once it stands out
                            readonly property bool weak: pk.high - pk.low >= 0.03 && v === pk.low
                            width: (pk.width - 16) / 2
                            height: 18
                            Text {
                                width: 18
                                anchors.verticalCenter: parent.verticalCenter
                                text: ce.index + 1
                                color: ce.weak ? Theme.accentOrange : Theme.textDim
                                font.family: Theme.fontData
                                font.pixelSize: Theme.px(10)
                                font.bold: ce.weak
                            }
                            Rectangle {
                                x: 18
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 18 - 54
                                height: 6
                                radius: 3
                                color: Theme.bgRecessed
                                Rectangle { width: Math.max(3, parent.width * ce.frac); height: parent.height; radius: 3; color: panel.cellColor(ce.v) }
                            }
                            Text {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                text: ce.v.toFixed(3) + " V"
                                color: panel.cellColor(ce.v) === Theme.accentGreen ? Theme.textMain : panel.cellColor(ce.v)
                                font.family: Theme.fontData
                                font.pixelSize: Theme.px(11)
                            }
                        }
                    }
                }
                Text {
                    visible: pk.cells.length === 0
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: (pk.count > 0 && pk.b.voltage > 0 ? (pk.b.voltage / pk.count).toFixed(2) + " " + qsTr("V per cell on average.") + " " : "")
                          + qsTr("The vehicle does not report the single cells.")
                    color: Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(11)
                }

                Grid {
                    width: parent.width
                    columns: 2
                    columnSpacing: 16
                    rowSpacing: 2
                    Kv { k: "CELL SPREAD"; v: pk.cells.length > 1 ? Math.round((pk.high - pk.low) * 1000) + " mV" : "" }
                    Kv { k: "USED"; v: panel.known(pk.b.consumed) ? pk.b.consumed + " mAh" : "" }
                    Kv { k: "CAPACITY"; v: pk.b.capacity > 0 ? pk.b.capacity + " mAh" : "" }
                    Kv { k: "TEMPERATURE"; v: pk.b.temperature !== undefined && !isNaN(pk.b.temperature) ? pk.b.temperature.toFixed(1) + " °C" : "" }
                    Kv { k: "TIME LEFT"; v: pk.b.seconds > 0 ? panel.duration(pk.b.seconds) : "" }
                    Kv { k: "CYCLES"; v: panel.known(pk.b.cycles) ? String(pk.b.cycles) : "" }
                }
            }
        }

        Item {
            width: parent.width
            height: 26
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "WARN " + SysConfig.batWarnV.toFixed(2) + " · CRIT " + SysConfig.batCritV.toFixed(2) + " V"
                color: Theme.textDim
                font.family: Theme.fontData
                font.pixelSize: Theme.px(10)
            }
            Rectangle {
                anchors.right: parent.right
                width: 112
                height: 26
                radius: Theme.radiusSm
                color: th.containsMouse ? Theme.gcsButtonHover : Theme.gcsButton
                border.width: 1
                border.color: th.containsMouse ? Theme.borderHover : Theme.borderInput
                Text {
                    anchors.centerIn: parent
                    text: qsTr("THRESHOLDS")
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.8
                }
                MouseArea { id: th; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: panel.thresholdsRequested() }
            }
        }
    }
    }
}
