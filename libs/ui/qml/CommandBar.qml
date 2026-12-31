// Spatial Cockpit bottom Tactical Action Dock:
// - On Flight Data (`floating: true`): completely transparent perimeter with a single sleek
//   centered floating pill island for Guidance · Amber Recovery (RTL/LAND) · Safety (ARM/DISARM).
//   Altitude Reference & Cruise Speed live via Direct Manipulation on the KPI Pod of FlightDataView.
// - On Plan / Setup / Sys Config (`floating: false`): clean solid bar housing the same centered dock
//   plus altitude reference & flight timer on the left so safety controls stay 1 click away everywhere.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Corv.Ui

Item {
    id: bar
    property bool floating: true
    height: Theme.cmdBarH
    signal armRequested()
    /// TAKEOFF / LAND / RESTART: the slide-to-confirm panel (Main) sends them; RTL goes at once
    signal confirmRequested(string action)
    /// Horizontal centre of the guidance/recovery command cluster, for anchoring ConfirmSlider above it
    readonly property real commandCenterX: dockPill.x + dockPill.width / 2

    readonly property bool linked: Vehicle.connected
    readonly property bool hasState: linked || Replay.loaded
    readonly property bool canCommand: linked && !Replay.loaded && !Vehicle.receiveOnly
    readonly property bool compact: width < 1300
    readonly property bool tight: width < 1140
    readonly property bool airborne: hasState && Vehicle.armed && !Vehicle.groundSpeedOnly
        && ((Vehicle.homeSet && Vehicle.altRel > 2) || Vehicle.groundspeed > 1.5 || Vehicle.airspeed > 1.5)

    property bool flash: true
    Timer {
        interval: 550; repeat: true
        running: bar.linked && Vehicle.preArm === 2
        onTriggered: bar.flash = !bar.flash
        onRunningChanged: if (!running) bar.flash = true
    }

    // Solid bar background ONLY on non-flight tabs (Plan / Setup / Sys Config)
    Rectangle {
        visible: !bar.floating
        anchors.fill: parent
        color: Theme.bgBar
        Rectangle {
            anchors.top: parent.top
            width: parent.width
            height: 1
            color: Theme.borderTab
        }
    }

    // Left compact Reference & Flight Timer (shown on non-flight tabs; on Flight Data they live on the KPI Pod)
    Row {
        visible: !bar.floating
        x: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        Rectangle {
            id: altBtn
            objectName: "btnAltRef"
            visible: UiPrefs.showAltRef
            anchors.verticalCenter: parent.verticalCenter
            width: altTxt.implicitWidth + 20
            height: 30
            radius: Theme.radiusPill
            enabled: !Vehicle.relativeMode
            opacity: enabled ? 1 : 0.5
            color: altMouse.containsMouse ? Theme.toggleBgHover : Theme.bgControl
            border.width: 1
            border.color: altMouse.containsMouse ? Theme.borderHover : Theme.borderSubtle
            Text {
                id: altTxt
                anchors.centerIn: parent
                text: Vehicle.relativeMode ? "REL" : AltRef.name + " ↻"
                color: Theme.textMain
                font.family: Theme.fontUi
                font.pixelSize: 11
                font.weight: Font.DemiBold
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
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5
            SvgIcon {
                anchors.verticalCenter: parent.verticalCenter
                width: 12; height: 12
                parts: Icons.clock
                color: Theme.textDim
            }
            Text {
                objectName: "cmdFlightTime"
                anchors.verticalCenter: parent.verticalCenter
                text: Vehicle.flightTime.startsWith("00:") ? Vehicle.flightTime.substring(3) : Vehicle.flightTime
                color: Vehicle.armed ? Theme.textMain : Theme.textMuted
                font.family: Theme.fontData
                font.pixelSize: 12
                font.weight: Font.Medium
                font.features: { "tnum": 1 }
                HoverTip { text: "Flight time (runs while armed)" }
            }
        }
    }

    // ── CENTERED FLOATING TACTICAL ACTION DOCK ──
    Rectangle {
        id: dockPill
        objectName: "tacticalDock"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: bar.floating ? 12 : Math.round((parent.height - height) / 2)
        width: dockRow.implicitWidth + 16
        height: 50
        radius: 25
        color: Theme.glassIslandStrong
        border.color: Theme.borderIsland
        border.width: 1

        // Swallow mouse events so clicks on the dock never reach the 3D scene behind it
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

        Row {
            id: dockRow
            anchors.centerIn: parent
            spacing: bar.tight ? 5 : 7

            // 1. Flight Mode Selector
            DarkCombo {
                id: modeBox
                objectName: "cmdMode"
                anchors.verticalCenter: parent.verticalCenter
                width: bar.tight ? 102 : bar.compact ? 114 : 128
                height: 36
                enabled: bar.canCommand
                HoverTip { text: Vehicle.receiveOnly ? Vehicle.refusal : "Flight mode" }
                model: bar.canCommand ? Vehicle.availableModes : []
                displayText: bar.hasState ? Vehicle.flightMode : "--"
                onActivated: (i) => Gcs.setMode(model[i])
                font.family: Theme.fontUi
                font.pixelSize: 13
                font.weight: Font.Bold
                itemHeight: 28
                popupMinWidth: Math.max(width, 168)
                popupMaxHeight: 420
                contentItem: Row {
                    leftPadding: 11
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
                    x: modeBox.width - width - 9
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10; height: 10
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.2, cap: "round" }]
                    color: Theme.textMuted
                }
                background: Rectangle {
                    radius: 18
                    color: Theme.cmdSelect
                    border.width: 1
                    border.color: bar.hasState
                        ? Qt.rgba(Theme.modeColor(Vehicle.modeClass).r, Theme.modeColor(Vehicle.modeClass).g, Theme.modeColor(Vehicle.modeClass).b, 0.5)
                        : Theme.borderInput
                }
            }

            // 2. Contextual Guidance Controls (TAKEOFF · AUTO/RESTART · FBWA/POSHOLD)
            CmdButton {
                objectName: "cmdTakeoff"
                anchors.verticalCenter: parent.verticalCenter
                visible: !bar.airborne || !bar.compact
                implicitHeight: 36
                pill: true
                enabled: bar.canCommand && !bar.airborne
                activeMode: bar.hasState && (Vehicle.flightMode === "TAKEOFF" || Vehicle.flightMode === "QTAKEOFF")
                text: "Takeoff"
                tooltip: bar.airborne ? "Takeoff (available on the ground only)" : "Takeoff: slide to confirm"
                onClicked: bar.confirmRequested("takeoff")
            }

            CmdButton {
                id: autoBtn
                objectName: "cmdAuto"
                anchors.verticalCenter: parent.verticalCenter
                readonly property bool restart: bar.canCommand && Vehicle.flightMode === "AUTO"
                implicitHeight: 36
                pill: true
                minWidth: restartWidth.advanceWidth + 28
                enabled: bar.canCommand
                text: restart ? "Restart" : "Auto"
                accent: Theme.accentGreen
                activeMode: bar.hasState && Vehicle.flightMode === "AUTO"
                tooltip: restart ? "Restart the mission from a chosen item: slide to confirm" : "Start AUTO mission"
                onClicked: restart ? bar.confirmRequested("restart") : Gcs.setMode("AUTO")
                TextMetrics {
                    id: restartWidth
                    text: Theme.tr("Restart")
                    font.family: Theme.fontUi
                    font.pixelSize: autoBtn.fontSize
                    font.weight: Font.Bold
                    font.letterSpacing: 0.08 * autoBtn.fontSize
                }
            }

            CmdButton {
                objectName: "cmdFbwa"
                anchors.verticalCenter: parent.verticalCenter
                visible: bar.canCommand && !bar.tight && Vehicle.vehicleTypeName === "Plane"
                implicitHeight: 36
                pill: true
                text: "FBWA"
                accent: Theme.accentBlue
                activeMode: bar.hasState && Vehicle.flightMode === "FBWA"
                tooltip: "Fly By Wire A"
                onClicked: Gcs.setMode("FBWA")
            }

            CmdButton {
                objectName: "cmdPoshold"
                anchors.verticalCenter: parent.verticalCenter
                visible: bar.canCommand && !bar.tight && Vehicle.vehicleTypeName === "Copter"
                implicitHeight: 36
                pill: true
                text: "PosHold"
                accent: Theme.accentBlue
                activeMode: bar.hasState && (Vehicle.flightMode === "POSHOLD" || Vehicle.flightMode === "LOITER")
                tooltip: "Position Hold"
                onClicked: Gcs.setMode("POSHOLD")
            }

            // 3. Dedicated Amber Contingency / Recovery Capsule (RTL · LAND)
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: recRow.implicitWidth + 8
                height: 38
                radius: 19
                color: Theme.orangeA(0.11)
                border.color: Theme.orangeA(0.36)
                border.width: 1

                Row {
                    id: recRow
                    anchors.centerIn: parent
                    spacing: 4

                    CmdButton {
                        anchors.verticalCenter: parent.verticalCenter
                        implicitHeight: 30
                        pill: true
                        enabled: bar.canCommand
                        text: "RTL"
                        accent: Theme.accentOrange
                        bold: true
                        activeMode: bar.hasState && ["RTL", "SMART_RTL", "QRTL", "AUTO_RTL"].indexOf(Vehicle.flightMode) >= 0
                        tooltip: "Return to Launch (immediate)"
                        onClicked: Gcs.returnToLaunch()
                    }
                    CmdButton {
                        anchors.verticalCenter: parent.verticalCenter
                        implicitHeight: 30
                        pill: true
                        enabled: bar.canCommand
                        text: "Land"
                        accent: Theme.accentOrange
                        activeMode: bar.hasState && ["LAND", "QLAND", "SURFACE"].indexOf(Vehicle.flightMode) >= 0
                        tooltip: "Land: slide to confirm"
                        onClicked: bar.confirmRequested("land")
                    }
                }
            }

            // Visual clearance before Safety / Arm
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 1; height: 22
                color: Theme.borderSubtle
            }

            // 4. Isolated Safety Pod: Pre-arm indicator + ARM / DISARM
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Item {
                    objectName: "cmdPreArm"
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property int st: bar.linked ? Vehicle.preArm : 0
                    readonly property color tone: st === 1 ? Theme.accentGreen : st === 2 ? Theme.statusRed : Theme.textDim
                    width: preArmRow.implicitWidth + 8
                    height: 34
                    Row {
                        id: preArmRow
                        anchors.centerIn: parent
                        spacing: 5
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 8; height: 8; radius: 4
                            color: parent.parent.tone
                            opacity: parent.parent.st === 2 && !bar.flash ? 0.3 : 1
                        }
                        Text {
                            visible: !bar.compact
                            anchors.verticalCenter: parent.verticalCenter
                            text: parent.parent.st === 0 ? "Pre-arm" : parent.parent.st === 1 ? "Ready" : "Check"
                            color: parent.parent.st === 0 ? Theme.textDim : parent.parent.tone
                            font.family: Theme.fontUi
                            font.pixelSize: 12
                            font.weight: Font.Bold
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
                    pill: true
                    enabled: bar.canCommand
                    text: Vehicle.armed ? "Disarm" : "Arm"
                    accent: Vehicle.armed ? Theme.statusRed : Theme.accentGreen
                    prominent: true
                    bold: true
                    fontSize: 12
                    tooltip: Vehicle.armed ? "DISARM the vehicle (currently ARMED)" : "ARM the vehicle (currently DISARMED)"
                    onClicked: bar.armRequested()
                }
            }
        }
    }
}
