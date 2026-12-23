// System health in the top bar: LINK, GNSS, BATT and EKF, read left to right and always in the same
// place, as the status strip of DJI Pilot 2. Dark cockpit: neutral while nominal, amber for a
// caution, red for a warning. A click opens what is behind each one.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Row {
    id: bar
    spacing: 2
    signal linkRequested()
    signal gnssRequested()
    signal battRequested()
    signal ekfRequested()
    property bool battOpen: false
    /// Left edge of the BATT chip, for its menu under the bar (Main)
    readonly property real battX: battChip.x
    property bool compact: false     // chip details shortened
    property bool tight: false       // chip details hidden

    readonly property bool linked: Vehicle.connected
    readonly property bool hasState: linked || Replay.loaded
    readonly property bool lte: Vehicle.linkType === "LTE"
    readonly property bool hasGps: hasState && !(lte && Vehicle.gpsReceiver === 0)

    // Five-step signal meter (Vehicle.signalBars: 0..5, -1 without a reading)
    component SignalBars: Row {
        id: sb
        property int bars: -1
        property color tone: Theme.textMutedBright
        spacing: 2
        Repeater {
            model: 5
            delegate: Rectangle {
                required property int index
                anchors.bottom: parent.bottom
                width: 3
                height: 5 + index * 2.6
                radius: 1
                color: sb.bars > index ? sb.tone : Theme.bgTrack
            }
        }
    }

    // One health indicator: a glyph, a small title, the value and its detail. Neutral when nominal
    // (dark cockpit), tinted amber (caution) or red (warning) only when it needs the operator.
    component StatusChip: Rectangle {
        id: chip
        property string title
        property string value
        property string detail
        property string shortDetail: detail
        property int level: 0               // -1 no data, 0 nominal, 1 caution, 2 warning
        property string tip
        property bool clickable: false
        default property alias lead: leadBox.data
        signal clicked()

        readonly property bool tinted: level >= 1
        readonly property color tone: level < 0 ? Theme.textDim : Theme.levelColor(level)
        readonly property color glyphTone: level < 0 ? Theme.textDim : level === 0 ? Theme.textMutedBright : tone
        readonly property string shownDetail: bar.tight ? "" : bar.compact ? shortDetail : detail

        implicitWidth: chipRow.implicitWidth + 18
        implicitHeight: 42
        radius: Theme.radiusSm
        color: tinted ? Qt.rgba(tone.r, tone.g, tone.b, chipHover.hovered && clickable ? 0.22 : 0.15)
             : (chipHover.hovered && clickable ? Theme.hoverWash : "transparent")
        border.width: 1
        border.color: tinted ? Qt.rgba(tone.r, tone.g, tone.b, chipHover.hovered && clickable ? 0.85 : 0.62)
                    : (chipHover.hovered && clickable ? Theme.borderInput : "transparent")
        Behavior on color { ColorAnimation { duration: 160 } }

        Row {
            id: chipRow
            x: 9
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            Item {
                id: leadBox
                anchors.verticalCenter: parent.verticalCenter
                width: childrenRect.width
                height: childrenRect.height
            }
            Column {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 1
                Text {
                    text: Theme.tr(chip.title)
                    color: chip.tinted ? chip.tone : Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                    font.weight: Font.Bold
                    font.letterSpacing: 1.0
                }
                Row {
                    spacing: 6
                    Text {
                        id: chipVal
                        text: Theme.tr(chip.value)
                        color: chip.level < 0 ? Theme.textMuted : chip.level === 0 ? Theme.textMain : chip.tone
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(13)
                        font.weight: Font.DemiBold
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        visible: chip.shownDetail.length > 0
                        anchors.baseline: chipVal.baseline
                        text: chip.shownDetail
                        color: Theme.textDim
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(11)
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
        HoverHandler { id: chipHover; cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor }
        TapHandler { enabled: chip.clickable; onTapped: chip.clicked() }
        HoverTip { text: chip.tip }
    }

    StatusChip {
        id: linkChip
        objectName: "chipLink"
        readonly property bool hb: bar.linked && Vehicle.heartbeatAlive
        readonly property int bars: bar.linked && (!Vehicle.receiveOnly || Vehicle.rssi >= 0) ? Vehicle.signalBars : -1
        title: "LINK"
        value: !bar.linked ? "DISCONNECTED"
             : !hb ? "NO DATA"
             : Vehicle.rssi >= 0 && Vehicle.signalInPercent ? "LQ " + Math.round(Vehicle.linkQuality) + "%"
             : Vehicle.rssi >= 0 ? (bar.lte ? Math.round(Vehicle.rssiDbm) + " dBm" : "RSSI " + Vehicle.rssi + (Vehicle.remRssi >= 0 ? "/" + Vehicle.remRssi : ""))
             : Vehicle.linkQuality > 0 && !Vehicle.receiveOnly ? "LQ " + Math.round(Vehicle.linkQuality) + "%"
             : Vehicle.linkType
        detail: hb ? Vehicle.linkType + " " + (Vehicle.linkKbps >= 100 ? Math.round(Vehicle.linkKbps) : Vehicle.linkKbps.toFixed(1)) + " kbps" : ""
        shortDetail: hb ? Vehicle.linkType : ""
        // The meter is green with live data; the chip lights only without data (amber) or without a link (red)
        level: !bar.linked ? 2 : !hb ? 1 : 0
        clickable: true
        tip: "Telemetry link: signal, link type and data rate. Click to open connection settings"
        onClicked: bar.linkRequested()
        SignalBars { bars: linkChip.bars; tone: linkChip.level === 0 ? Theme.accentGreen : linkChip.glyphTone }
    }

    StatusChip {
        id: gnssChip
        objectName: "chipGnss"
        readonly property bool fresh: bar.hasGps && !Vehicle.gpsStale
        title: Vehicle.gpsReceiver === 2 ? "GNSS 2" : "GNSS"
        value: !bar.hasState ? "--" : !fresh ? "NO GPS" : Theme.tr(Vehicle.gpsFixName).toUpperCase()
        // A fix with no satellites: their number is not known (some DJI drones)
        readonly property string sats: (Vehicle.gpsNumSat > 0 || Vehicle.gpsFix < 2 ? Vehicle.gpsNumSat : "--") + " sat"
        detail: fresh ? sats + " · HDOP " + (Vehicle.gpsHdop < 99 ? Vehicle.gpsHdop.toFixed(1) : "--") : ""
        shortDetail: fresh ? sats : ""
        level: !bar.hasState || (bar.lte && Vehicle.gpsReceiver === 0) ? -1
             : !fresh || Vehicle.gpsFix < 2 ? 2
             : Vehicle.gpsFix === 2 || (Vehicle.gpsHdop > 2 && Vehicle.gpsHdop < 99.9) ? 1 : 0
        clickable: true
        tip: "Satellite positioning: fix type, satellites and HDOP. Click for RTK / GPS settings"
        onClicked: bar.gnssRequested()
        SvgIcon { width: 16; height: 16; parts: Icons.gps; color: gnssChip.glyphTone }
    }

    StatusChip {
        id: battChip
        objectName: "chipBatt"
        title: BatteryState.cells > 0 ? "BATT " + BatteryState.cells + "S" : "BATT"
        value: !bar.hasState ? "--"
             : BatteryState.pct >= 0 ? BatteryState.pct + "%"
             : Vehicle.batteryVoltage > 0 ? Vehicle.batteryVoltage.toFixed(1) + " V" : "--"
        readonly property string volts: Vehicle.batteryVoltage > 0 ? Vehicle.batteryVoltage.toFixed(1) + " V" : ""
        detail: !bar.hasState ? ""
              : (BatteryState.pct >= 0 ? volts : "") + (Vehicle.batteryCurrent > 0 ? (BatteryState.pct >= 0 && volts ? " · " : "") + Vehicle.batteryCurrent.toFixed(1) + " A" : "")
        shortDetail: bar.hasState && BatteryState.pct >= 0 ? volts : ""
        level: !bar.hasState || !BatteryState.known ? -1 : BatteryState.level
        clickable: true
        tip: bar.battOpen ? "" : qsTr("Battery: charge, pack voltage and current%1. WARN %2 · CRIT %3 — click for the cells")
                 .arg(BatteryState.vCell > 0 ? " · " + BatteryState.vCell.toFixed(2) + " V/cell" : "")
                 .arg(BatteryState.thresholdText(SysConfig.batWarnV)).arg(BatteryState.thresholdText(SysConfig.batCritV))
        onClicked: bar.battRequested()
        // Mini pack gauge
        Item {
            width: 20; height: 11
            Rectangle {
                width: 18; height: 11
                radius: 2
                color: "transparent"
                border.width: 1.2
                border.color: battChip.glyphTone
                Rectangle {
                    x: 2; y: 2
                    height: parent.height - 4
                    width: BatteryState.pct >= 0 ? Math.max(1, (parent.width - 4) * Math.min(100, BatteryState.pct) / 100) : 0
                    radius: 1
                    color: battChip.glyphTone
                }
            }
            Rectangle { x: 18.5; y: 3.5; width: 1.5; height: 4; radius: 0.5; color: battChip.glyphTone }
        }
    }

    StatusChip {
        id: ekfChip
        objectName: "chipEkf"
        readonly property real v: Vehicle.ekfVariance
        readonly property bool known: bar.linked && !isNaN(v)
        // A vehicle that sends no variances (DJI): how far its filter is from the GNSS, with no judgement
        readonly property real apart: Vehicle.ekfDistance
        readonly property bool live: bar.linked && !known && !isNaN(apart)
        title: "EKF"
        value: live ? "LIVE" : !known ? "--" : v > 0.8 ? "BAD" : v > 0.5 ? "HIGH" : "OK"
        detail: live ? "Δ " + apart.toFixed(1) + " m" : known ? v.toFixed(2) : ""
        shortDetail: ""
        level: !known ? -1 : v > 0.8 ? 2 : v > 0.5 ? 1 : 0
        clickable: true
        tip: live ? "Navigation filter: how far its position is from the GNSS. DJI sends no variances to judge it by. Click for EKF STATUS"
                  : "Navigation filter: the largest EKF variance (0.5 caution, 0.8 warning). Click for EKF STATUS"
        onClicked: bar.ekfRequested()
        SvgIcon { width: 16; height: 16; parts: Annunciators.glyph("ekf"); color: ekfChip.glyphTone }
    }
}
