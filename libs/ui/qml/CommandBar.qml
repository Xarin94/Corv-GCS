// Bottom command bar, inputs only (what the vehicle reports is in the top bar and on the HUD):
//   left    altitude reference (MSL, ellipsoid, home, terrain) and flight time
//   centre  mode, TAKEOFF / AUTO / hold, RTL / LAND, always in the same slots
//   right   speed, then ARM / DISARM apart from everything else
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Corv.Ui

Rectangle {
    id: bar
    height: Theme.cmdBarH
    color: Theme.bgBar
    signal armRequested()
    /// TAKEOFF / LAND: the slide-to-confirm panel (Main) sends them; RTL and the modes go at once
    signal confirmRequested(string action)
    /// Horizontal centre of the guidance/recovery command cluster, for anchoring ConfirmSlider directly above it
    readonly property real commandCenterX: fitBox.x + (cmdGroup.x + cmdGroup.width / 2) * fitBox.fit

    readonly property bool linked: Vehicle.connected
    readonly property bool hasState: linked || Replay.loaded
    readonly property bool canCommand: linked && !Replay.loaded && !Vehicle.receiveOnly
    // The widths the shortened forms start at grow with TEXT SIZE (the same at 100 %)
    readonly property real ts: Theme.textScale
    readonly property bool compact: width < 1280 * ts   // field labels hidden
    readonly property bool tight: width < 1160 * ts     // pre-arm text and the type's quick mode hidden
    readonly property bool phone: width < 940 * ts      // no mission speed field
    readonly property real btnH: Theme.mobile ? 44 : 38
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

    // Whatever the screen and TEXT SIZE, everything stays on it, ARM included: once the shortened
    // forms are not enough, the row is drawn smaller to the width there is
    Item {
        id: fitBox
        anchors.fill: parent
        anchors.topMargin: 1
        anchors.leftMargin: bar.phone ? 8 : 12
        anchors.rightMargin: bar.phone ? 8 : 12
        readonly property real fit: Math.min(1, width / Math.max(1, mainRow.implicitWidth))
    RowLayout {
        id: mainRow
        width: fitBox.width / fitBox.fit
        height: fitBox.height / fitBox.fit
        scale: fitBox.fit
        transformOrigin: Item.TopLeft
        spacing: bar.tight ? 4 : bar.compact ? 6 : 10

        // ── ALTITUDE REFERENCE and the flight timer ──
        Column {
            id: stateCol
            Layout.alignment: Qt.AlignVCenter
            spacing: 4
            // Altitude reference: a carousel, named after the one in use
            Rectangle {
                id: altBtn
                objectName: "btnAltRef"
                width: Math.round((bar.tight ? 88 : 128) * bar.ts)
                height: Theme.mobile ? 30 : 24
                radius: Theme.radiusSm
                enabled: !Vehicle.relativeMode
                opacity: enabled ? 1 : 0.5
                color: altMouse.pressed ? Theme.veil(0.12) : altMouse.containsMouse ? Theme.veil(0.08) : Theme.veil(0.04)
                border.width: 1
                border.color: altMouse.containsMouse ? Theme.borderHover : Theme.borderInput
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: Theme.mobile ? 6 : 4
                    text: Vehicle.relativeMode ? "REL" : bar.tight ? AltRef.tag : AltRef.name
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 3
                    spacing: 4
                    Repeater {
                        model: 4
                        Rectangle {
                            required property int index
                            width: index === AltRef.mode ? 10 : 3; height: 3; radius: 1.5
                            color: index === AltRef.mode ? Theme.accentBlue : Theme.textDim
                            Behavior on width { NumberAnimation { duration: 120 } }
                        }
                    }
                }
                MouseArea {
                    id: altMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: AltRef.next()
                }
                HoverTip { text: AltRef.tip }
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
                    font.pixelSize: Theme.px(11)
                    font.features: { "tnum": 1 }
                    HoverTip { text: "Flight time (runs while armed)" }
                }
            }
        }

        // As wide as the right group is wider than the left: the commands stand in the middle of the window
        Item {
            visible: bar.width >= 1500
            Layout.preferredWidth: actGrp.width + safetyBox.width + 2 * mainRow.spacing + 1 - stateCol.width
        }
        Item { Layout.fillWidth: true; Layout.minimumWidth: 4 }

        // ── GUIDANCE & RECOVERY COMMANDS: spatially fixed slots + active mode illumination ──
        Row {
            id: cmdGroup
            Layout.alignment: Qt.AlignVCenter
            spacing: bar.tight ? 4 : 6

            DarkCombo {
                id: modeBox
                objectName: "cmdMode"
                width: Math.round((bar.tight ? 104 : bar.compact ? 116 : 134) * bar.ts)
                height: bar.btnH
                enabled: bar.canCommand
                HoverTip { text: Vehicle.receiveOnly ? Vehicle.refusal : "Flight mode" }
                model: bar.canCommand ? Vehicle.availableModes : []
                displayText: bar.hasState ? Vehicle.flightMode : "--"
                onActivated: (i) => Gcs.setMode(model[i])
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(13)
                font.weight: Font.Bold
                itemHeight: Math.max(Theme.px(26), Theme.touchMin)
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
                implicitHeight: bar.btnH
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
                implicitHeight: bar.btnH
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
                implicitHeight: bar.btnH
                text: "FBWA"
                accent: Theme.accentBlue
                activeMode: bar.hasState && Vehicle.flightMode === "FBWA"
                tooltip: "Fly By Wire A"
                onClicked: Gcs.setMode("FBWA")
            }
            CmdButton {
                objectName: "cmdPoshold"
                visible: bar.canCommand && !bar.tight && Vehicle.vehicleTypeName === "Copter"
                implicitHeight: bar.btnH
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
                implicitHeight: bar.btnH
                enabled: bar.canCommand
                text: "RTL"
                accent: Theme.accentOrange
                activeMode: bar.hasState && ["RTL", "SMART_RTL", "QRTL", "AUTO_RTL"].indexOf(Vehicle.flightMode) >= 0
                tooltip: "Return to Launch (immediate)"
                onClicked: Gcs.returnToLaunch()
            }
            CmdButton {
                implicitHeight: bar.btnH
                enabled: bar.canCommand
                text: "LAND"
                accent: Theme.accentOrange
                activeMode: bar.hasState && ["LAND", "QLAND", "SURFACE"].indexOf(Vehicle.flightMode) >= 0
                tooltip: "Land: slide to confirm"
                onClicked: bar.confirmRequested("land")
            }
        }

        Item { Layout.fillWidth: true; Layout.minimumWidth: 4 }

        // ── MISSION SPEED ──
        Row {
            id: actGrp
            visible: !bar.phone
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
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.0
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
                font.pixelSize: Theme.px(13)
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
                font.family: Theme.fontData; font.pixelSize: Theme.px(11)
            }
            CmdButton {
                implicitHeight: bar.btnH
                minWidth: bar.tight ? 40 : 46
                enabled: bar.canCommand
                text: speedSent.running ? "OK" : "SET"
                accent: speedSent.running ? Theme.accentGreen : "white"
                tooltip: "Send DO_CHANGE_SPEED"
                onClicked: actGrp.sendSpeed()
            }
        }

        VDiv {}

        // ── SAFETY: pre-arm readiness + ARM / DISARM ──
        Rectangle {
            id: safetyBox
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
                            font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.9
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
                    implicitHeight: bar.btnH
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
}
