// Compact inline system health indicators inside the Dynamic Flight Island:
// LINK · GNSS · BATT · EKF. Dark-cockpit convention: neutral when nominal,
// amber on caution (1), red on warning (2). Click any chip to open its detail.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Row {
    id: bar
    spacing: 4
    signal linkRequested()
    signal gnssRequested()
    signal battRequested()
    signal ekfRequested()
    property bool battOpen: false
    /// Left edge of the BATT chip, for anchoring BatteryPanel directly underneath
    readonly property real battX: battChip.x
    property bool compact: false
    property bool tight: false

    readonly property bool linked: Vehicle.connected
    readonly property bool hasState: linked || Replay.loaded
    readonly property bool lte: Vehicle.linkType === "LTE"
    readonly property bool hasGps: hasState && !(lte && Vehicle.gpsReceiver === 0)

    // Aggregate alert state for Dynamic Flight Island escalation
    readonly property int maxAlertLevel: Math.max(linkChip.level, gnssChip.level, battChip.level, ekfChip.level)
    readonly property string alertSource: {
        if (battChip.level >= 2) return "batt"
        if (ekfChip.level >= 2) return "ekf"
        if (linkChip.level >= 2 && Vehicle.connected) return "link"
        if (gnssChip.level >= 2 && hasState) return "gnss"
        if (battChip.level === 1) return "batt"
        if (ekfChip.level === 1) return "ekf"
        if (linkChip.level === 1) return "link"
        if (gnssChip.level === 1) return "gnss"
        return ""
    }
    readonly property string alertSummary: {
        switch (alertSource) {
        case "batt": return qsTr("Battery") + " " + battChip.value + (battChip.volts ? " · " + battChip.volts : "")
        case "ekf":  return qsTr("EKF variance") + " " + (ekfChip.known ? ekfChip.v.toFixed(2) : ekfChip.value)
        case "link": return qsTr("Link") + " " + linkChip.value
        case "gnss": return qsTr("GNSS") + " " + gnssChip.value
        default:     return ""
        }
    }

    component SignalBars: Row {
        id: sb
        property int bars: -1
        property color tone: Theme.textMutedBright
        spacing: 1.5
        Repeater {
            model: 5
            delegate: Rectangle {
                required property int index
                anchors.bottom: parent.bottom
                width: 2.5
                height: 4 + index * 2.2
                radius: 1
                color: sb.bars > index ? sb.tone : Theme.bgTrack
            }
        }
    }

    component SpatialChip: Rectangle {
        id: chip
        property string value
        property string detail: ""
        property string shortDetail: detail
        property int level: 0               // -1 no data, 0 nominal, 1 caution, 2 warning
        property string tip: ""
        property bool clickable: true
        default property alias lead: leadBox.data
        signal clicked()

        readonly property bool tinted: level >= 1
        readonly property color tone: level < 0 ? Theme.textDim : Theme.levelColor(level)
        readonly property color glyphTone: level < 0 ? Theme.textDim : level === 0 ? Theme.textMutedBright : tone
        readonly property string shownDetail: bar.tight ? "" : bar.compact ? shortDetail : detail

        implicitWidth: chipRow.implicitWidth + 14
        implicitHeight: 30
        radius: Theme.radiusPill
        color: tinted ? Qt.rgba(tone.r, tone.g, tone.b, chipHover.hovered ? 0.28 : 0.18)
             : (chipHover.hovered ? Theme.hoverWash : "transparent")
        border.width: tinted || chipHover.hovered ? 1 : 0
        border.color: tinted ? Qt.rgba(tone.r, tone.g, tone.b, 0.72) : Theme.borderSubtle
        Behavior on color { ColorAnimation { duration: 140 } }

        Row {
            id: chipRow
            anchors.centerIn: parent
            spacing: 5
            Item {
                id: leadBox
                anchors.verticalCenter: parent.verticalCenter
                width: childrenRect.width
                height: childrenRect.height
            }
            Text {
                id: chipVal
                anchors.verticalCenter: parent.verticalCenter
                text: Theme.tr(chip.value)
                color: chip.level < 0 ? Theme.textMuted : chip.level === 0 ? Theme.textMain : chip.tone
                font.family: Theme.fontData
                font.pixelSize: 12
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            Text {
                visible: chip.shownDetail.length > 0
                anchors.verticalCenter: parent.verticalCenter
                text: chip.shownDetail
                color: chip.tinted ? chip.tone : Theme.textMuted
                font.family: Theme.fontData
                font.pixelSize: 11
                font.features: { "tnum": 1 }
            }
        }
        HoverHandler { id: chipHover; cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor }
        TapHandler { enabled: chip.clickable; onTapped: chip.clicked() }
        HoverTip { text: chip.tip }
    }

    SpatialChip {
        id: linkChip
        objectName: "chipLink"
        readonly property bool hb: bar.linked && Vehicle.heartbeatAlive
        readonly property int bars: bar.linked && (!Vehicle.receiveOnly || Vehicle.rssi >= 0) ? Vehicle.signalBars : -1
        value: !bar.linked ? "OFF"
             : !hb ? "NO DATA"
             : Vehicle.rssi >= 0 && Vehicle.signalInPercent ? Math.round(Vehicle.linkQuality) + "%"
             : Vehicle.rssi >= 0 ? (bar.lte ? Math.round(Vehicle.rssiDbm) + "dBm" : "R" + Vehicle.rssi)
             : Vehicle.linkQuality > 0 && !Vehicle.receiveOnly ? Math.round(Vehicle.linkQuality) + "%"
             : Vehicle.linkType
        detail: hb ? Vehicle.linkType : ""
        shortDetail: ""
        level: !bar.linked ? 2 : !hb ? 1 : 0
        tip: "Telemetry link: signal, link type and data rate. Click to open connection settings"
        onClicked: bar.linkRequested()
        SignalBars { bars: linkChip.bars; tone: linkChip.level === 0 ? Theme.accentGreen : linkChip.glyphTone }
    }

    SpatialChip {
        id: gnssChip
        objectName: "chipGnss"
        readonly property bool fresh: bar.hasGps && !Vehicle.gpsStale
        value: !bar.hasState ? "--" : !fresh ? "NO GPS" : Theme.tr(Vehicle.gpsFixName).toUpperCase().replace(" FIXED", "")
        readonly property string sats: (Vehicle.gpsNumSat > 0 || Vehicle.gpsFix < 2 ? Vehicle.gpsNumSat : "--") + "s"
        detail: fresh ? sats : ""
        shortDetail: ""
        level: !bar.hasState || (bar.lte && Vehicle.gpsReceiver === 0) ? -1
             : !fresh || Vehicle.gpsFix < 2 ? 2
             : Vehicle.gpsFix === 2 || (Vehicle.gpsHdop > 2 && Vehicle.gpsHdop < 99.9) ? 1 : 0
        tip: "Satellite positioning: fix type, satellites and HDOP. Click for RTK / GPS settings"
        onClicked: bar.gnssRequested()
        SvgIcon { width: 14; height: 14; parts: Icons.gps; color: gnssChip.glyphTone }
    }

    SpatialChip {
        id: battChip
        objectName: "chipBatt"
        value: !bar.hasState ? "--"
             : BatteryState.pct >= 0 ? BatteryState.pct + "%"
             : Vehicle.batteryVoltage > 0 ? Vehicle.batteryVoltage.toFixed(1) + "V" : "--"
        readonly property string volts: Vehicle.batteryVoltage > 0 ? Vehicle.batteryVoltage.toFixed(1) + "V" : ""
        detail: !bar.hasState ? "" : (BatteryState.pct >= 0 ? volts : "")
        shortDetail: ""
        level: !bar.hasState || !BatteryState.known ? -1 : BatteryState.level
        tip: bar.battOpen ? "" : qsTr("Battery: charge, pack voltage and current%1. WARN %2 · CRIT %3 — click for the cells")
                 .arg(BatteryState.vCell > 0 ? " · " + BatteryState.vCell.toFixed(2) + " V/cell" : "")
                 .arg(BatteryState.thresholdText(SysConfig.batWarnV)).arg(BatteryState.thresholdText(SysConfig.batCritV))
        onClicked: bar.battRequested()
        Item {
            width: 18; height: 10
            Rectangle {
                width: 16; height: 10; radius: 2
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
            Rectangle { x: 16.5; y: 3; width: 1.5; height: 4; radius: 0.5; color: battChip.glyphTone }
        }
    }

    SpatialChip {
        id: ekfChip
        objectName: "chipEkf"
        readonly property real v: Vehicle.ekfVariance
        readonly property bool known: bar.linked && !isNaN(v)
        readonly property real apart: Vehicle.ekfDistance
        readonly property bool live: bar.linked && !known && !isNaN(apart)
        value: live ? "EKF" : !known ? "EKF --" : v > 0.8 ? "EKF BAD" : v > 0.5 ? "EKF HIGH" : "EKF OK"
        detail: live ? apart.toFixed(0) + "m" : known && v > 0.5 ? v.toFixed(2) : ""
        shortDetail: ""
        level: !known ? -1 : v > 0.8 ? 2 : v > 0.5 ? 1 : 0
        tip: live ? "Navigation filter: how far its position is from the GNSS. Click for EKF STATUS"
                  : "Navigation filter: largest EKF variance (0.5 caution, 0.8 warning). Click for EKF STATUS"
        onClicked: bar.ekfRequested()
        SvgIcon { width: 14; height: 14; parts: Annunciators.glyph("ekf"); color: ekfChip.glyphTone }
    }
}
