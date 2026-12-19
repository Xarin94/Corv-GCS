// Bottom I/O VEHICLE STATE & COMMAND console (NASA-STD-3001 / STANAG 4586 / MIL-STD-1472H):
// Strict left-to-right Input/Output partitioning:
//   OUTPUTS (Left):  1. FLIGHT STATE (ARMED/DISARMED + mission clock)
//                    2. SYSTEM HEALTH (LINK · GNSS · BATT · EKF — dark-cockpit neutral, click-to-drill-down)
//   INPUTS  (Right): 3. GUIDANCE & RECOVERY (mode selector + spatially fixed TAKEOFF/AUTO/HOLD | RTL/LAND)
//                    4. SPEED COMMAND (DO_CHANGE_SPEED)
//                    5. PROPULSION SAFETY INTERLOCK (PRE-ARM + isolated ARM / DISARM)
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Corv.Ui

Rectangle {
    id: bar
    height: Theme.cmdBarH
    color: Theme.bgBar
    signal armRequested()
    signal linkRequested()
    signal gnssRequested()
    signal battRequested()
    signal ekfRequested()
    /// TAKEOFF / LAND: the slide-to-confirm panel (Main) sends them; RTL and the modes go at once
    signal confirmRequested(string action)
    /// Horizontal centre of the guidance/recovery command cluster, for anchoring ConfirmSlider directly above it
    readonly property real commandCenterX: mainRow.x + cmdGroup.x + cmdGroup.width / 2
    /// Left edge of the BATT chip, for its menu above the bar (Main)
    readonly property real battX: mainRow.x + healthRow.x + battChip.x
    property bool battOpen: false

    readonly property bool linked: Vehicle.connected
    readonly property bool hasState: linked || Replay.loaded
    readonly property bool canCommand: linked && !Replay.loaded && !Vehicle.receiveOnly
    readonly property bool lte: Vehicle.linkType === "LTE"
    readonly property bool hasGps: hasState && !(lte && Vehicle.gpsReceiver === 0)
    readonly property bool compact: width < 1500     // chip details shortened, field labels hidden
    readonly property bool tight: width < 1360       // chip details, pre-arm text and the type's quick mode hidden
    // Airborne (as the ARM dialog judges it): TAKEOFF is offered only on aircraft on the ground
    readonly property bool airborne: hasState && Vehicle.armed && !Vehicle.groundSpeedOnly
        && ((Vehicle.homeSet && Vehicle.altRel > 2) || Vehicle.groundspeed > 1.5 || Vehicle.airspeed > 1.5)

    property bool flash: true
    Timer { interval: 550; repeat: true; running: bar.linked && Vehicle.preArm === 2; onTriggered: bar.flash = !bar.flash; onRunningChanged: if (!running) bar.flash = true }

    // Hairline separating the workspace from the bar
    Rectangle {
        anchors.top: parent.top
        width: parent.width
        height: 1
        color: Theme.borderTab
    }

    component VDiv: Rectangle {
        Layout.preferredWidth: 1
        Layout.preferredHeight: 30
        Layout.alignment: Qt.AlignVCenter
        color: Theme.borderTab
    }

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
        property bool alwaysTinted: false
        property color forcedTone: "transparent"
        property string tip
        property bool clickable: false
        default property alias lead: leadBox.data
        signal clicked()

        readonly property bool tinted: alwaysTinted || level >= 1
        readonly property color tone: forcedTone.a > 0 ? forcedTone : (level < 0 ? Theme.textDim : Theme.levelColor(level))
        readonly property color glyphTone: forcedTone.a > 0 ? tone : (level < 0 ? Theme.textDim : level === 0 ? Theme.textMutedBright : tone)
        readonly property string shownDetail: bar.tight ? "" : bar.compact ? shortDetail : detail

        implicitWidth: chipRow.implicitWidth + 18
        implicitHeight: 40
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
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.0
                }
                Row {
                    spacing: 6
                    Text {
                        id: chipVal
                        text: Theme.tr(chip.value)
                        color: chip.forcedTone.a > 0 ? (chip.level === 0 ? Theme.textMain : chip.tone)
                             : (chip.level < 0 ? Theme.textMuted : chip.level === 0 ? Theme.textMain : chip.tone)
                        font.family: Theme.fontData
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        font.features: { "tnum": 1 }
                    }
                    Text {
                        visible: chip.shownDetail.length > 0
                        anchors.baseline: chipVal.baseline
                        text: chip.shownDetail
                        color: Theme.textDim
                        font.family: Theme.fontData
                        font.pixelSize: 11
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }
        HoverHandler { id: chipHover; cursorShape: chip.clickable ? Qt.PointingHandCursor : Qt.ArrowCursor }
        TapHandler { enabled: chip.clickable; onTapped: chip.clicked() }
        HoverTip { text: chip.tip }
    }

    RowLayout {
        id: mainRow
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.leftMargin: 12
        anchors.rightMargin: 12
        spacing: bar.tight ? 4 : bar.compact ? 6 : 10

        // ── 1. FLIGHT STATE: armed / disarmed and the flight timer ──
        Column {
            Layout.alignment: Qt.AlignVCenter
            spacing: 4
            Rectangle {
                id: stateBadge
                objectName: "cmdArmState"
                readonly property bool live: bar.hasState && Vehicle.armed
                width: Math.max(bar.tight ? 70 : 78, stateTxt.implicitWidth + 16)
                height: 20
                radius: Theme.radiusPill
                // ARMED: inverse fill, the strongest mark short of an alert colour; DISARMED: a quiet outline
                color: live ? Theme.textMain : Vehicle.demo ? Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.14) : "transparent"
                border.width: live ? 0 : 1
                border.color: Vehicle.demo ? Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.5) : Theme.borderInput
                Text {
                    id: stateTxt
                    anchors.centerIn: parent
                    text: Theme.tr(stateBadge.live ? "ARMED" : Vehicle.demo ? "DEMO" : "DISARMED")
                    color: stateBadge.live ? Theme.bgBar : Vehicle.demo ? Theme.accentBlue : Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: 10
                    font.weight: Font.Bold
                    font.letterSpacing: 1.1
                }
                HoverTip { text: "Arming state (ARM / DISARM at the far right)" }
            }
            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 5
                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 11; height: 11
                    parts: Icons.clock
                    color: Theme.textDim
                }
                Text {
                    objectName: "cmdFlightTime"
                    anchors.verticalCenter: parent.verticalCenter
                    text: Vehicle.flightTime.startsWith("00:") ? Vehicle.flightTime.substring(3) : Vehicle.flightTime
                    color: Vehicle.armed ? Theme.textMain : Theme.textMuted
                    font.family: Theme.fontData
                    font.pixelSize: 11
                    font.features: { "tnum": 1 }
                    HoverTip { text: "Flight time (runs while armed)" }
                }
            }
        }

        VDiv {}

        // ── 2. SYSTEM HEALTH: link · GNSS · battery · navigation filter ──
        Row {
            id: healthRow
            Layout.alignment: Qt.AlignVCenter
            spacing: 2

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
                // Green when connected with live data, orange when connected with no data, red when disconnected
                alwaysTinted: true
                forcedTone: !bar.linked ? Theme.accentRed : !hb ? Theme.accentOrange : Theme.accentGreen
                level: !bar.linked ? 2 : !hb ? 1 : 0
                clickable: true
                tip: "Telemetry link: signal, link type and data rate. Click to open connection settings"
                onClicked: bar.linkRequested()
                SignalBars { bars: linkChip.bars; tone: linkChip.glyphTone }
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

        Item { Layout.fillWidth: true; Layout.minimumWidth: 4 }

        // ── 3. GUIDANCE & RECOVERY COMMANDS: spatially fixed slots + active mode illumination ──
        Row {
            id: cmdGroup
            Layout.alignment: Qt.AlignVCenter
            spacing: bar.tight ? 4 : 6

            DarkCombo {
                id: modeBox
                objectName: "cmdMode"
                width: bar.tight ? 104 : bar.compact ? 116 : 134
                height: 36
                enabled: bar.canCommand
                HoverTip { text: Vehicle.receiveOnly ? Vehicle.refusal : "Flight mode" }
                model: bar.canCommand ? Vehicle.availableModes : []
                displayText: bar.hasState ? Vehicle.flightMode : "--"
                onActivated: (i) => Gcs.setMode(model[i])
                font.family: Theme.fontUi
                font.pixelSize: 13
                font.weight: Font.Bold
                itemHeight: 26
                popupMinWidth: Math.max(width, 160)
                popupMaxHeight: 420
                contentItem: Row {
                    leftPadding: 10
                    spacing: 7
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7; height: 7; radius: 3.5
                        color: bar.hasState ? Theme.modeColor(Vehicle.modeClass) : Theme.textDim
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        width: modeBox.width - 38
                        text: Theme.tr(modeBox.displayText)
                        font: modeBox.font
                        color: bar.hasState ? Theme.textMain : Theme.textMuted
                        verticalAlignment: Text.AlignVCenter
                        elide: Text.ElideRight
                    }
                }
                indicator: SvgIcon {
                    x: modeBox.width - width - 8
                    anchors.verticalCenter: parent.verticalCenter
                    width: 11; height: 11
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.2, cap: "round" }]
                    color: Theme.textMuted
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.cmdSelect
                    border.width: 1
                    border.color: bar.hasState ? Qt.rgba(Theme.modeColor(Vehicle.modeClass).r, Theme.modeColor(Vehicle.modeClass).g, Theme.modeColor(Vehicle.modeClass).b, 0.45) : Theme.borderInput
                }
            }

            // TAKEOFF keeps its fixed spatial slot while airborne (dimmed rather than removed)
            // so adjacent flight controls never jump position mid-liftoff (NASA-STD-3001 spatial consistency)
            CmdButton {
                objectName: "cmdTakeoff"
                visible: !bar.tight || !bar.airborne
                implicitHeight: 36
                enabled: bar.canCommand && !bar.airborne
                activeMode: bar.hasState && (Vehicle.flightMode === "TAKEOFF" || Vehicle.flightMode === "QTAKEOFF")
                text: "TAKEOFF"
                tooltip: bar.airborne ? "Takeoff (available on the ground only)" : "Takeoff: slide to confirm"
                onClicked: bar.confirmRequested("takeoff")
            }
            // In AUTO the same slot becomes RESTART (the mission again from a chosen item, slide to
            // confirm); wide enough for either word so the buttons beside it never move
            CmdButton {
                id: autoBtn
                objectName: "cmdAuto"
                readonly property bool restart: bar.canCommand && Vehicle.flightMode === "AUTO"
                implicitHeight: 36
                minWidth: restartWidth.advanceWidth + 32
                enabled: bar.canCommand
                text: restart ? "RESTART" : "AUTO"
                accent: Theme.accentGreen
                activeMode: bar.hasState && Vehicle.flightMode === "AUTO"
                tooltip: restart ? "Restart the mission from a chosen item: slide to confirm" : "Start AUTO mission"
                onClicked: restart ? bar.confirmRequested("restart") : Gcs.setMode("AUTO")
                TextMetrics {
                    id: restartWidth
                    text: Theme.tr("RESTART")
                    font.family: Theme.fontUi
                    font.pixelSize: autoBtn.fontSize
                    font.weight: Font.Bold
                    font.letterSpacing: 0.08 * autoBtn.fontSize
                }
            }
            CmdButton {
                objectName: "cmdFbwa"
                visible: bar.canCommand && !bar.tight && Vehicle.vehicleTypeName === "Plane"
                implicitHeight: 36
                text: "FBWA"
                accent: Theme.accentBlue
                activeMode: bar.hasState && Vehicle.flightMode === "FBWA"
                tooltip: "Fly By Wire A"
                onClicked: Gcs.setMode("FBWA")
            }
            CmdButton {
                objectName: "cmdPoshold"
                visible: bar.canCommand && !bar.tight && Vehicle.vehicleTypeName === "Copter"
                implicitHeight: 36
                text: "POSHOLD"
                accent: Theme.accentBlue
                activeMode: bar.hasState && (Vehicle.flightMode === "POSHOLD" || Vehicle.flightMode === "LOITER")
                tooltip: "Position Hold"
                onClicked: Gcs.setMode("POSHOLD")
            }

            // Subtle functional clearance separating normal guidance from contingency recovery (RTL · LAND)
            Rectangle {
                visible: !bar.tight
                anchors.verticalCenter: parent.verticalCenter
                width: 1
                height: 20
                color: Theme.borderSubtle
            }

            CmdButton {
                implicitHeight: 36
                enabled: bar.canCommand
                text: "RTL"
                accent: Theme.accentOrange
                activeMode: bar.hasState && ["RTL", "SMART_RTL", "QRTL", "AUTO_RTL"].indexOf(Vehicle.flightMode) >= 0
                tooltip: "Return to Launch (immediate)"
                onClicked: Gcs.returnToLaunch()
            }
            CmdButton {
                implicitHeight: 36
                enabled: bar.canCommand
                text: "LAND"
                accent: Theme.accentOrange
                activeMode: bar.hasState && ["LAND", "QLAND", "SURFACE"].indexOf(Vehicle.flightMode) >= 0
                tooltip: "Land: slide to confirm"
                onClicked: bar.confirmRequested("land")
            }
        }

        VDiv {}

        // ── 4. MISSION SPEED ──
        Row {
            id: actGrp
            Layout.alignment: Qt.AlignVCenter
            spacing: 5

            function sendSpeed() {
                const v = parseFloat(speed.text)
                if (!bar.canCommand || !(v > 0)) return
                Gcs.setMissionSpeed(v)
                speedSent.restart()
            }
            Timer { id: speedSent; interval: 1500 }

            Text {
                visible: !bar.compact
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("SPD")
                color: Theme.textMuted
                font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 1.0
            }
            TextField {
                id: speed
                anchors.verticalCenter: parent.verticalCenter
                width: bar.tight ? 42 : 48
                height: 36
                text: "10"
                enabled: bar.canCommand
                opacity: enabled ? 1 : 0.45
                selectByMouse: true
                padding: 0
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.textMain
                font.family: Theme.fontData
                font.pixelSize: 13
                validator: DoubleValidator { bottom: 0.5; top: 100; decimals: 1 }
                onAccepted: actGrp.sendSpeed()
                HoverHandler { id: spdHover }
                ToolTip.visible: spdHover.hovered
                ToolTip.delay: 500
                ToolTip.text: qsTr("Target cruise / ground speed (m/s)")
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.inputBg
                    border.width: 1
                    border.color: speed.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                }
            }
            Text {
                visible: !bar.compact
                anchors.verticalCenter: parent.verticalCenter
                text: "m/s"
                color: Theme.textDim
                font.family: Theme.fontData; font.pixelSize: 11
            }
            CmdButton {
                implicitHeight: 36
                minWidth: bar.tight ? 40 : 46
                enabled: bar.canCommand
                text: speedSent.running ? "OK" : "SET"
                accent: speedSent.running ? Theme.accentGreen : "white"
                tooltip: "Send DO_CHANGE_SPEED"
                onClicked: actGrp.sendSpeed()
            }
        }

        VDiv {}

        // ── 5. SAFETY: pre-arm readiness + ARM / DISARM ──
        Rectangle {
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: safetyRow.implicitWidth + 8
            implicitHeight: 44
            radius: Theme.radiusMd
            color: Theme.bgRecessed
            border.color: Theme.borderSubtle
            border.width: 1

            Row {
                id: safetyRow
                x: 4
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Item {
                    objectName: "cmdPreArm"
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property int st: bar.linked ? Vehicle.preArm : 0
                    readonly property color tone: st === 1 ? Theme.accentGreen : st === 2 ? Theme.statusRed : Theme.textDim
                    width: preArmRow.implicitWidth + 12
                    height: 36
                    Row {
                        id: preArmRow
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 7; height: 7; radius: 3.5
                            color: parent.parent.tone
                            opacity: parent.parent.st === 2 && !bar.flash ? 0.3 : 1
                        }
                        Text {
                            visible: !bar.tight
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.parent.st === 0 ? "PRE-ARM" : parent.parent.st === 1 ? "READY" : "CHECK"
                            color: parent.parent.st === 0 ? Theme.textDim : parent.parent.tone
                            font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.9
                        }
                    }
                    HoverTip {
                        text: parent.st === 0 ? "Pre-arm: Unknown" : parent.st === 1 ? "Pre-arm: OK"
                              : Vehicle.preArmText.length > 0 ? Vehicle.preArmText : "Pre-arm: Check failed"
                    }
                }

                CmdButton {
                    objectName: "cmdArm"
                    anchors.verticalCenter: parent.verticalCenter
                    minWidth: bar.tight ? 72 : 84
                    implicitHeight: 36
                    enabled: bar.canCommand
                    text: Vehicle.armed ? "DISARM" : "ARM"
                    accent: Vehicle.armed ? Theme.statusRed : Theme.accentGreen
                    prominent: true
                    bold: true
                    fontSize: Theme.fsSm
                    tooltip: Vehicle.armed ? "DISARM the vehicle (currently ARMED)" : "ARM the vehicle (currently DISARMED)"
                    onClicked: bar.armRequested()
                }
            }
        }
    }
}
