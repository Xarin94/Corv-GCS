// Spatial Cockpit top floating chrome:
//   left    Brand + Ctrl+K Command Palette pill · Workspace segmented pill
//   centre  Dynamic Flight Island (Armed · Mode · Mission WP · HealthChips + auto-alert action banner)
//   right   Focus Density switcher (Zen · Ops · Eng) · Multi-Vehicle · Update · Theme
// Transparent over the full-bleed 3D Flight Data scene; subtle solid backdrop on Plan / Setup / Sys Config.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Item {
    id: header
    property var window: null
    property int currentTab: 0
    readonly property var tabs: ["FLIGHT DATA", "FLIGHT PLAN", "SETUP", "SYS CONFIG"]
    readonly property var tabLabels: ["Flight", "Plan", "Setup", "Config"]
    property bool battOpen: false
    /// Left edge of the BATT chip in window coordinates, for anchoring BatteryPanel underneath
    readonly property real battX: island.x + islandRow.x + health.x + health.battX
    signal toggleTheme()
    signal toggleSatellite()
    signal toggleCamera()
    signal toggleTrajectory()
    signal toggleHorizonLock()
    signal openUpdate()
    signal linkRequested()
    signal gnssRequested()
    signal battRequested()
    signal ekfRequested()
    signal paletteRequested()

    height: Theme.chromeTop
    readonly property bool flightScreen: currentTab === 0
    readonly property bool narrow: width < 1360
    readonly property bool veryNarrow: width < 1180
    readonly property bool hasState: Vehicle.connected || Replay.loaded
    readonly property bool hasMission: hasState && Vehicle.missionCount > 0
    readonly property bool canCommand: Vehicle.connected && !Replay.loaded && !Vehicle.receiveOnly

    // Solid bar only on non-flight workspaces; on Flight Data the sky/terrain flows full-bleed behind the floating pills
    Rectangle {
        visible: !header.flightScreen
        anchors.fill: parent
        color: Theme.bgBar
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: Theme.hairline
            color: Theme.borderTab
        }
    }

    // Background drag area for the frameless window
    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: 114
        onPressed: if (header.window) header.window.startSystemMove()
        onDoubleClicked: if (header.window) {
            header.window.visibility === Window.Maximized ? header.window.showNormal() : header.window.showMaximized()
        }
    }

    function openTab(i) { if (i !== 1 || Plan.missionsSupported) currentTab = i }
    Connections {
        target: Plan
        function onPlatformChanged() { if (!Plan.missionsSupported && header.currentTab === 1) header.currentTab = 0 }
    }
    Component.onCompleted: if (!Plan.missionsSupported && currentTab === 1) currentTab = 0
    Shortcut { sequence: "Ctrl+1"; onActivated: header.openTab(0) }
    Shortcut { sequence: "Ctrl+2"; onActivated: header.openTab(1) }
    Shortcut { sequence: "Ctrl+3"; onActivated: header.openTab(2) }
    Shortcut { sequence: "Ctrl+4"; onActivated: header.openTab(3) }

    // ── LEFT FLOATING CLUSTER: Brand + Ctrl+K Command Pill · Workspace Switcher Pill ──
    Row {
        id: leftCluster
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        z: 5

        // Brand & Command Palette trigger pill
        Rectangle {
            id: cmdPill
            objectName: "btnCommandPalette"
            anchors.verticalCenter: parent.verticalCenter
            width: cmdRow.implicitWidth + 18
            height: 36
            radius: Theme.radiusPill
            color: cmdMouse.containsMouse ? Theme.toggleBgHover : Theme.glassIsland
            border.color: cmdMouse.containsMouse ? Theme.borderHover : Theme.borderIsland
            border.width: 1
            Behavior on color { ColorAnimation { duration: 120 } }

            Row {
                id: cmdRow
                anchors.centerIn: parent
                spacing: 7

                Canvas {
                    width: 15; height: 15
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property color strokeCol: Theme.accentBlue
                    onStrokeColChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.strokeStyle = strokeCol.toString()
                        ctx.lineWidth = 1.8
                        ctx.beginPath()
                        ctx.moveTo(7.5, 1.2)
                        ctx.lineTo(13.8, 13.0)
                        ctx.lineTo(7.5, 9.8)
                        ctx.lineTo(1.2, 13.0)
                        ctx.closePath()
                        ctx.stroke()
                    }
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "CORV"
                    color: Theme.textMain
                    font.family: Theme.fontDisplay
                    font.pixelSize: 13
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                }

                Rectangle {
                    visible: !header.veryNarrow
                    anchors.verticalCenter: parent.verticalCenter
                    width: kbdTxt.implicitWidth + 10
                    height: 19
                    radius: Theme.radiusPill
                    color: Theme.bgControl
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Text {
                        id: kbdTxt
                        anchors.centerIn: parent
                        text: "Ctrl+K"
                        color: Theme.textMuted
                        font.family: Theme.fontData
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                    }
                }
            }

            MouseArea {
                id: cmdMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.paletteRequested()
            }
            HoverTip { text: "Open Command Palette — search commands, views, setup pages and parameters (Ctrl+K)" }
        }

        // Segmented Workspace Switcher Pill
        Rectangle {
            id: tabPill
            anchors.verticalCenter: parent.verticalCenter
            width: tabRow.implicitWidth + 8
            height: 36
            radius: Theme.radiusPill
            color: Theme.glassIsland
            border.color: Theme.borderIsland
            border.width: 1

            Row {
                id: tabRow
                anchors.centerIn: parent
                spacing: 2

                Repeater {
                    model: header.tabs
                    delegate: Item {
                        id: tabBtn
                        required property string modelData
                        required property int index
                        readonly property bool active: header.currentTab === index
                        readonly property bool off: index === 1 && !Plan.missionsSupported
                        opacity: off ? 0.35 : 1
                        width: label.implicitWidth + (header.veryNarrow ? 16 : 22)
                        height: 28

                        Rectangle {
                            anchors.fill: parent
                            radius: Theme.radiusPill
                            color: tabBtn.active ? Theme.accentBlue : (tabMouse.containsMouse && !tabBtn.off ? Theme.hoverWash : "transparent")
                            Behavior on color { ColorAnimation { duration: 130 } }
                        }

                        Text {
                            id: label
                            anchors.centerIn: parent
                            text: Theme.tr(header.tabLabels[tabBtn.index])
                            color: tabBtn.active ? Theme.inkOnAccent : tabMouse.containsMouse ? Theme.textMain : Theme.textMutedBright
                            font.family: Theme.fontUi
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: tabMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: tabBtn.off ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                            onClicked: header.openTab(tabBtn.index)
                        }
                        ToolTip.visible: off && tabMouse.containsMouse
                        ToolTip.text: Theme.tr(Plan.noMissionReason)
                        ToolTip.delay: 400
                    }
                }
            }
        }
    }

    // ── CENTER: DYNAMIC FLIGHT ISLAND (Mode · Mission · HealthChips + Auto-Alert Escalation) ──
    Rectangle {
        id: island
        objectName: "dynamicIsland"
        readonly property int alertLevel: Vehicle.connected ? health.maxAlertLevel : 0
        readonly property color alertTone: alertLevel >= 2 ? Theme.statusRed : Theme.accentOrange
        readonly property real idealX: Math.round((header.width - width) / 2)
        readonly property real minX: leftCluster.x + leftCluster.width + 10
        readonly property real maxX: rightRow.x - width - 10

        x: Math.max(minX, Math.min(idealX, maxX))
        anchors.verticalCenter: parent.verticalCenter
        width: islandRow.implicitWidth + 18
        height: 40
        radius: Theme.radiusPill
        color: Theme.glassIslandStrong
        border.width: alertLevel >= 1 ? 1.5 : 1
        border.color: alertLevel >= 1 ? Qt.rgba(alertTone.r, alertTone.g, alertTone.b, 0.78) : Theme.borderIsland
        z: 6
        Behavior on border.color { ColorAnimation { duration: 180 } }

        Row {
            id: islandRow
            anchors.centerIn: parent
            spacing: 8

            // Armed & Flight Mode pill (hidden on very narrow screens so health chips always breathe)
            Row {
                visible: !header.veryNarrow
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 8; height: 8; radius: 4
                    color: !header.hasState ? Theme.textDim
                         : Vehicle.armed ? Theme.accentGreen : Theme.modeColor(Vehicle.modeClass)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: header.hasState ? Theme.tr(Vehicle.flightMode) : qsTr("No Vehicle")
                    color: header.hasState ? Theme.textMain : Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: 12
                    font.weight: Font.Bold
                }

                // Active mission waypoint progress chip inside the island
                Rectangle {
                    visible: header.hasMission && !header.narrow
                    anchors.verticalCenter: parent.verticalCenter
                    width: wpTxt.implicitWidth + 12
                    height: 22
                    radius: Theme.radiusPill
                    color: Theme.bgControl
                    Text {
                        id: wpTxt
                        anchors.centerIn: parent
                        text: "WP " + Vehicle.missionSeq + "/" + Vehicle.missionCount
                        color: Theme.textMutedBright
                        font.family: Theme.fontData
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        font.features: { "tnum": 1 }
                    }
                }
            }

            Rectangle {
                visible: !header.veryNarrow
                anchors.verticalCenter: parent.verticalCenter
                width: 1; height: 18
                color: Theme.borderSubtle
            }

            // System health: LINK · GNSS · BATT · EKF
            HealthChips {
                id: health
                objectName: "healthChips"
                anchors.verticalCenter: parent.verticalCenter
                compact: header.width < 1560
                tight: header.width < 1340
                battOpen: header.battOpen
                onLinkRequested: header.linkRequested()
                onGnssRequested: header.gnssRequested()
                onBattRequested: header.battRequested()
                onEkfRequested: header.ekfRequested()
            }
        }
    }

    // Dynamic Flight Island auto-escalation action strip (appears only on caution/warning during flight)
    Rectangle {
        id: alertStrip
        objectName: "islandAlertStrip"
        readonly property bool shown: header.flightScreen && health.maxAlertLevel >= 1 && health.alertSummary.length > 0 && !header.battOpen && Vehicle.connected
        visible: shown
        anchors.horizontalCenter: island.horizontalCenter
        y: island.y + island.height + 6
        width: alertRow.implicitWidth + 20
        height: 32
        radius: Theme.radiusPill
        color: health.maxAlertLevel >= 2
               ? (Theme.light ? Qt.rgba(220 / 255, 38 / 255, 38 / 255, 0.94) : Qt.rgba(127 / 255, 29 / 255, 29 / 255, 0.94))
               : (Theme.light ? Qt.rgba(180 / 255, 83 / 255, 9 / 255, 0.94) : Qt.rgba(120 / 255, 53 / 255, 15 / 255, 0.94))
        border.width: 1
        border.color: health.maxAlertLevel >= 2 ? Theme.statusRed : Theme.accentOrange
        z: 7

        Row {
            id: alertRow
            anchors.centerIn: parent
            spacing: 10

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "⚠  " + health.alertSummary
                color: "#FFFFFF"
                font.family: Theme.fontUi
                font.pixelSize: 12
                font.weight: Font.Bold
            }

            Rectangle {
                visible: header.canCommand && Vehicle.armed && (health.alertSource === "batt" || health.alertSource === "ekf")
                anchors.verticalCenter: parent.verticalCenter
                width: rtlAct.implicitWidth + 14
                height: 22
                radius: Theme.radiusPill
                color: "#FFB020"
                Text {
                    id: rtlAct
                    anchors.centerIn: parent
                    text: qsTr("RTL Now")
                    color: "#0B0D0F"
                    font.family: Theme.fontUi
                    font.pixelSize: 11
                    font.weight: Font.Bold
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: Gcs.returnToLaunch()
                }
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: inspAct.implicitWidth + 14
                height: 22
                radius: Theme.radiusPill
                color: Qt.rgba(1, 1, 1, 0.18)
                Text {
                    id: inspAct
                    anchors.centerIn: parent
                    text: health.alertSource === "batt" ? qsTr("Cells")
                        : health.alertSource === "ekf" ? qsTr("Open EKF")
                        : health.alertSource === "gnss" ? qsTr("GNSS")
                        : qsTr("Link")
                    color: "#FFFFFF"
                    font.family: Theme.fontUi
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (health.alertSource === "batt") header.battRequested()
                        else if (health.alertSource === "ekf") header.ekfRequested()
                        else if (health.alertSource === "gnss") header.gnssRequested()
                        else header.linkRequested()
                    }
                }
            }
        }
    }

    // ── RIGHT FLOATING CLUSTER: Update · Multi-Vehicle · Theme ──
    Row {
        id: rightRow
        anchors.right: parent.right
        anchors.rightMargin: 122      // Clears the frosted window controls pill cleanly
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8
        z: 5

        // Update notice pill
        Rectangle {
            id: updateBtn
            visible: Updates.notice
            anchors.verticalCenter: parent.verticalCenter
            width: updText.implicitWidth + 18
            height: 32
            radius: Theme.radiusPill
            color: updMouse.containsMouse ? Theme.accentA(0.24) : Theme.accentA(0.14)
            border.color: Theme.accentA(0.55)
            border.width: 1
            Text {
                id: updText
                anchors.centerIn: parent
                text: (Updates.state === "downloading" ? (Updates.progress * 100).toFixed(0) + "%"
                       : header.narrow ? "↑" : qsTr("Update ") + Updates.latest)
                color: Theme.accentIce
                font.family: Theme.fontUi
                font.pixelSize: 11
                font.weight: Font.DemiBold
            }
            MouseArea {
                id: updMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.openUpdate()
            }
        }

        // Active Vehicle SYS ID dropdown selector
        Rectangle {
            id: vehSelector
            objectName: "vehicleSelector"
            anchors.verticalCenter: parent.verticalCenter
            readonly property bool hasVehicles: Vehicle.vehicleCount > 0
            visible: UiPrefs.showVehicleId || Vehicle.vehicleCount > 1
            width: vehBtnRow.implicitWidth + 18
            height: 36
            radius: Theme.radiusPill
            color: vehPopup.visible ? Theme.bgActiveTab : (vehMouse.containsMouse && hasVehicles ? Theme.toggleBgHover : Theme.glassIsland)
            border.color: vehPopup.visible ? Theme.borderAccentMid
                        : (vehMouse.containsMouse && hasVehicles ? Theme.borderHover : Theme.borderIsland)
            border.width: 1
            Behavior on color { ColorAnimation { duration: 120 } }

            Row {
                id: vehBtnRow
                anchors.centerIn: parent
                spacing: 6

                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9; height: 9; radius: 2
                    color: vehSelector.hasVehicles ? Vehicle.assignedColor : Theme.textDim
                    opacity: vehSelector.hasVehicles ? 1.0 : 0.45
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: vehSelector.hasVehicles ? ("ID " + Vehicle.systemId)
                                                  : (Vehicle.connected ? ("ID " + Vehicle.systemId) : "NO MAV")
                    color: vehSelector.hasVehicles ? Theme.textMain : Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: 12
                    font.weight: Font.DemiBold
                }

                Rectangle {
                    visible: Vehicle.vehicleCount > 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: countLbl.implicitWidth + 8
                    height: 16; radius: 8
                    color: Theme.accentA(0.22)
                    Text {
                        id: countLbl
                        anchors.centerIn: parent
                        text: String(Vehicle.vehicleCount)
                        color: Theme.accentIce
                        font.family: Theme.fontData
                        font.pixelSize: 10
                        font.weight: Font.Bold
                    }
                }

                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10; height: 10
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.1, cap: "round" }]
                    rotation: vehPopup.visible ? 180 : 0
                    Behavior on rotation { NumberAnimation { duration: 130 } }
                    color: vehSelector.hasVehicles ? Theme.textMuted : Theme.textDim
                }
            }

            MouseArea {
                id: vehMouse
                anchors.fill: parent
                hoverEnabled: true
                enabled: vehSelector.hasVehicles
                cursorShape: vehSelector.hasVehicles ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: vehPopup.visible ? vehPopup.close() : vehPopup.open()
            }

            HoverTip {
                text: vehSelector.hasVehicles
                      ? qsTr("Select primary vehicle SYS ID")
                      : qsTr("No vehicle connected")
            }

            Popup {
                id: vehPopup
                x: Math.min(0, vehSelector.width - width)
                y: vehSelector.height + 6
                width: 236
                padding: 5
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                background: Rectangle {
                    color: Theme.bgPopup
                    border.color: Theme.borderHover
                    border.width: 1
                    radius: Theme.radiusLg
                }

                contentItem: Column {
                    spacing: 3
                    Repeater {
                        model: Vehicle.vehicles
                        delegate: Rectangle {
                            id: vRow
                            required property var modelData
                            required property int index
                            width: 226
                            height: 32
                            radius: Theme.radiusSm
                            color: modelData.selected
                                   ? Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.14)
                                   : (vRowMouse.containsMouse ? Theme.bgControlHover : "transparent")
                            border.width: modelData.selected ? 1 : 0
                            border.color: Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.45)

                            Row {
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10; height: 10; radius: 2
                                    color: vRow.modelData.color
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "ID " + vRow.modelData.sysId
                                    color: Theme.textMain
                                    font.family: Theme.fontData
                                    font.pixelSize: 12
                                    font.weight: Font.Bold
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.typeName
                                    color: Theme.textMuted
                                    font.family: Theme.fontUi
                                    font.pixelSize: 11
                                    elide: Text.ElideRight
                                    width: 78
                                }
                            }

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 5
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 6; height: 6; radius: 3
                                    color: vRow.modelData.selected ? "#FF3B30"
                                         : (vRow.modelData.alive ? Theme.accentGreen : Theme.statusRed)
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.selected ? "PRIMARY" : (vRow.modelData.armed ? "ARM" : (vRow.modelData.alive ? "LIVE" : "LOST"))
                                    color: vRow.modelData.selected ? "#FF6B63"
                                         : (vRow.modelData.armed ? Theme.accentOrange : Theme.textDim)
                                    font.family: Theme.fontUi
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                }
                            }

                            MouseArea {
                                id: vRowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    Gcs.selectVehicle(vRow.modelData.sysId)
                                    vehPopup.close()
                                }
                            }
                        }
                    }
                }
            }
        }

        // Theme switch circular glass button
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 36; height: 36; radius: 18
            color: thmMouse.containsMouse ? Theme.toggleBgHover : Theme.glassIsland
            border.color: thmMouse.containsMouse ? Theme.borderHover : Theme.borderIsland
            border.width: 1
            SvgIcon {
                anchors.centerIn: parent
                width: 16; height: 16
                parts: Icons.theme
                color: Theme.textMain
            }
            MouseArea {
                id: thmMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.toggleTheme()
            }
            HoverTip { text: Theme.light ? "Switch to Obsidian (Dark) mode" : "Switch to Daylight (Light) mode" }
        }
    }
}
