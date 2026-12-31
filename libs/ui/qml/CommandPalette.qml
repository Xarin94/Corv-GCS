// Global spatial Command Palette (Ctrl+K): instant fuzzy search across flight commands,
// view/density controls, all workspaces and 23 setup pages, plus direct ArduPilot parameter jump.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Item {
    id: pal
    property bool open: false
    property int selectedIndex: 0
    signal openTab(int index)
    signal openSetup(string pageName)
    signal openLens(string tabKey)
    signal toggleTheme()
    signal toggleBattery()
    signal toggleCamera()
    signal toggleSchematic()
    signal toggleHorizonLock()
    signal toggleTrajectory()
    signal confirmAction(string action)
    signal armRequested()
    signal clearTrail()

    anchors.fill: parent
    visible: open

    function show() {
        open = true
        searchField.text = ""
        selectedIndex = 0
        searchField.forceActiveFocus()
    }
    function close() {
        open = false
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: pal.open ? pal.close() : pal.show()
    }
    Shortcut {
        sequence: "Escape"
        enabled: pal.open
        onActivated: pal.close()
    }

    readonly property var staticEntries: [
        // Flight & Safety Commands
        { cat: "Command", title: "Return to Launch (RTL)", hint: "Immediate recovery", kind: "rtl" },
        { cat: "Command", title: "Set Mode: AUTO", hint: "Follow uploaded mission", kind: "mode", arg: "AUTO" },
        { cat: "Command", title: "Set Mode: GUIDED", hint: "Guided navigation", kind: "mode", arg: "GUIDED" },
        { cat: "Command", title: "Set Mode: FBWA", hint: "Plane fly-by-wire A", kind: "mode", arg: "FBWA" },
        { cat: "Command", title: "Set Mode: POSHOLD", hint: "Copter position hold", kind: "mode", arg: "POSHOLD" },
        { cat: "Command", title: "Set Mode: LOITER", hint: "Loiter / hold", kind: "mode", arg: "LOITER" },
        { cat: "Command", title: "Set Mode: STABILIZE", hint: "Manual stabilized", kind: "mode", arg: "STABILIZE" },
        { cat: "Command", title: "Takeoff (Slide to Confirm)", hint: "Launch aircraft", kind: "confirm", arg: "takeoff" },
        { cat: "Command", title: "Land (Slide to Confirm)", hint: "Initiate landing", kind: "confirm", arg: "land" },
        { cat: "Command", title: "Arm / Disarm Vehicle", hint: "Safety arming dialog", kind: "arm" },
        { cat: "Command", title: "Set Home Here", hint: "Update vehicle home", kind: "setHome" },
        { cat: "Command", title: "Clear 3D & Map Trail", hint: "Reset flown path", kind: "clearTrail" },
        { cat: "Command", title: "Read Mission from Vehicle", hint: "Download active waypoints", kind: "readMission" },
        { cat: "Command", title: "Cycle Altitude Reference (MSL / HAE / Home / AGL)", hint: "Switch altitude datum", kind: "altRef" },

        // View Controls
        { cat: "View", title: "Toggle 1st / 3rd Person Camera", hint: "Shortcut C", kind: "cam" },
        { cat: "View", title: "Toggle Satellite / Synthetic Vision", hint: "Shortcut M", kind: "schematic" },
        { cat: "View", title: "Toggle Horizon Lock", hint: "Shortcut T", kind: "horizon" },
        { cat: "View", title: "Toggle Predicted Trajectory", hint: "Shortcut P", kind: "traj" },
        { cat: "View", title: "Toggle Dark / Daylight Theme", hint: "Obsidian / Daylight", kind: "theme" },
        { cat: "View", title: "Battery Cells & Pack Inspector", hint: "Per-cell voltage & spread", kind: "batt" },

        // Engineering & Diagnostics Lens
        { cat: "Lens", title: "Open GCS Options & Overlays", hint: "Overlays, Target, RTL, Log", kind: "lens", arg: "options" },
        { cat: "Lens", title: "Open EKF Status (20 s)", hint: "Innovations, GPS & DCM", kind: "lens", arg: "ekf" },
        { cat: "Lens", title: "Open Sensors Live", hint: "IMU, Compass, Baro, GNSS", kind: "lens", arg: "sensors" },
        { cat: "Lens", title: "Open Vibration FFT", hint: "Spectrum & waterfall", kind: "lens", arg: "fft" },
        { cat: "Lens", title: "Open ADS-B Traffic Table", hint: "Nearby aircraft", kind: "lens", arg: "traffic" },
        { cat: "Lens", title: "Open Cellular LTE Telemetry", hint: "Serving mast & RF", kind: "lens", arg: "lte" },

        // Workspaces
        { cat: "Workspace", title: "Flight Data (3D / HUD)", hint: "Ctrl+1", kind: "tab", arg: 0 },
        { cat: "Workspace", title: "Flight Plan (Mission Editor)", hint: "Ctrl+2", kind: "tab", arg: 1 },
        { cat: "Workspace", title: "Vehicle Setup & Hardware", hint: "Ctrl+3", kind: "tab", arg: 2 },
        { cat: "Workspace", title: "System Configuration (GCS)", hint: "Ctrl+4", kind: "tab", arg: 3 },

        // All 23 Setup Pages
        { cat: "Setup", title: "Functional View (Interactive Hardware Map)", hint: "Buses, sensors & live state", kind: "setup", arg: "FUNCTIONAL VIEW" },
        { cat: "Setup", title: "Connection (Serial / UDP / TCP)", hint: "Vehicle link", kind: "setup", arg: "CONNECTION" },
        { cat: "Setup", title: "Cellular Link (LTEtelem)", hint: "Encrypted relay", kind: "setup", arg: "CELLULAR LINK" },
        { cat: "Setup", title: "Telemetry Forward", hint: "UDP / Serial / LTM / WS", kind: "setup", arg: "TELEMETRY FORWARD" },
        { cat: "Setup", title: "RTK / GPS Inject", hint: "NTRIP caster · Serial base", kind: "setup", arg: "RTK / GPS INJECT" },
        { cat: "Setup", title: "Parameters (Full List & Bitmask)", hint: "Read / write autopilot params", kind: "setup", arg: "PARAMETERS" },
        { cat: "Setup", title: "PID Tuning", hint: "Rate & attitude gains", kind: "setup", arg: "PID TUNING" },
        { cat: "Setup", title: "Extended Tuning", hint: "Navigation & limits", kind: "setup", arg: "EXT TUNING" },
        { cat: "Setup", title: "Vibrations", hint: "IMU vibration & clipping", kind: "setup", arg: "VIBRATIONS" },
        { cat: "Setup", title: "Accelerometer Calibration", hint: "6 positions · Level · Simple", kind: "setup", arg: "ACCELEROMETER" },
        { cat: "Setup", title: "Compass Calibration (3D Sphere)", hint: "Onboard mag cal", kind: "setup", arg: "COMPASS" },
        { cat: "Setup", title: "Gyro / Barometer Calibration", hint: "Offsets & ground pressure", kind: "setup", arg: "GYRO / BARO" },
        { cat: "Setup", title: "Radio Calibration", hint: "RC input ranges", kind: "setup", arg: "RADIO CAL" },
        { cat: "Setup", title: "Joystick / Gamepad RC", hint: "Gamepad override", kind: "setup", arg: "JOYSTICK / RC" },
        { cat: "Setup", title: "Camera & FPV Stream", hint: "RTSP / DJI · Geolocation", kind: "setup", arg: "CAMERA" },
        { cat: "Setup", title: "Flight Modes Mapping", hint: "RC switch assignments", kind: "setup", arg: "FLIGHT MODES" },
        { cat: "Setup", title: "Failsafe Settings", hint: "Battery · RC · GCS", kind: "setup", arg: "FAILSAFE" },
        { cat: "Setup", title: "Servo / Relay Outputs", hint: "Output functions & test", kind: "setup", arg: "SERVO / RELAY" },
        { cat: "Setup", title: "Drone ID (Remote ID)", hint: "Wi-Fi broadcast", kind: "setup", arg: "DRONE ID" },
        { cat: "Setup", title: "Log Download (.bin DataFlash)", hint: "SD card logs & replay", kind: "setup", arg: "LOG DOWNLOAD" },
        { cat: "Setup", title: "Simulation (ArduPilot SITL)", hint: "One-click simulator", kind: "setup", arg: "SIMULATION" },
        { cat: "Setup", title: "LiDAR (Livox Mid-360)", hint: "Point cloud", kind: "setup", arg: "LIDAR" },
        { cat: "Setup", title: "ROS (rosbridge)", hint: "Averaged surface", kind: "setup", arg: "ROS" }
    ]

    readonly property var filteredEntries: {
        const raw = searchField.text.trim()
        const q = raw.toLowerCase()
        let out = []
        for (let i = 0; i < staticEntries.length; ++i) {
            const e = staticEntries[i]
            if (!q || e.title.toLowerCase().indexOf(q) >= 0 || e.cat.toLowerCase().indexOf(q) >= 0 || e.hint.toLowerCase().indexOf(q) >= 0) {
                out.push(e)
            }
        }
        if (raw.length >= 2) {
            out.push({
                cat: "Parameter",
                title: qsTr("Search parameter \"%1\"").arg(raw.toUpperCase()),
                hint: qsTr("Open Parameters filtered to %1").arg(raw.toUpperCase()),
                kind: "param",
                arg: raw.toUpperCase()
            })
        }
        return out
    }

    onFilteredEntriesChanged: {
        if (selectedIndex >= filteredEntries.length) selectedIndex = Math.max(0, filteredEntries.length - 1)
    }

    function execute(entry) {
        if (!entry) return
        close()
        switch (entry.kind) {
        case "rtl": Gcs.returnToLaunch(); break
        case "mode": Gcs.setMode(entry.arg); break
        case "confirm": confirmAction(entry.arg); break
        case "arm": armRequested(); break
        case "setHome": Gcs.setHome(); break
        case "clearTrail": clearTrail(); break
        case "readMission": Plan.readFromVehicle(); break
        case "altRef": AltRef.next(); break
        case "cam": openTab(0); toggleCamera(); break
        case "schematic": openTab(0); toggleSchematic(); break
        case "horizon": openTab(0); toggleHorizonLock(); break
        case "traj": openTab(0); toggleTrajectory(); break
        case "theme": toggleTheme(); break
        case "batt": toggleBattery(); break
        case "lens": openTab(0); openLens(entry.arg); break
        case "tab": openTab(entry.arg); break
        case "setup": openSetup(entry.arg); break
        case "param":
            Params.catalogFilter = entry.arg
            Params.tableFilter = entry.arg
            openSetup("PARAMETERS")
            break
        }
    }

    // Scrim backdrop
    Rectangle {
        anchors.fill: parent
        color: Theme.light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.28) : Qt.rgba(0, 0, 0, 0.56)
        MouseArea {
            anchors.fill: parent
            onClicked: pal.close()
        }
    }

    // Floating Spatial Palette Card
    Rectangle {
        id: card
        width: Math.min(580, parent.width - 48)
        height: Math.min(460, searchRow.height + listView.contentHeight + footerRow.height + 24)
        anchors.horizontalCenter: parent.horizontalCenter
        y: Math.max(76, Math.round(parent.height * 0.14))
        radius: Theme.radiusXl
        color: Theme.glassIslandStrong
        border.color: Theme.borderIsland
        border.width: 1
        clip: true

        // Swallow mouse events inside card
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

        Column {
            anchors.fill: parent

            // Search input row
            Item {
                id: searchRow
                width: parent.width
                height: 52

                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 16
                    anchors.rightMargin: 14
                    spacing: 10

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "⌘"
                        color: Theme.accentBlue
                        font.family: Theme.fontDisplay
                        font.pixelSize: 16
                        font.weight: Font.Bold
                    }

                    TextField {
                        id: searchField
                        objectName: "commandPaletteInput"
                        anchors.verticalCenter: parent.verticalCenter
                        width: parent.width - 78
                        placeholderText: qsTr("Search commands, setup pages, views, or ArduPilot parameters...")
                        placeholderTextColor: Theme.textDim
                        color: Theme.textMain
                        font.family: Theme.fontUi
                        font.pixelSize: 13
                        font.weight: Font.Medium
                        background: Item {}
                        Keys.onDownPressed: {
                            if (pal.filteredEntries.length > 0) {
                                pal.selectedIndex = (pal.selectedIndex + 1) % pal.filteredEntries.length
                                listView.positionViewAtIndex(pal.selectedIndex, ListView.Contain)
                            }
                        }
                        Keys.onUpPressed: {
                            if (pal.filteredEntries.length > 0) {
                                pal.selectedIndex = (pal.selectedIndex - 1 + pal.filteredEntries.length) % pal.filteredEntries.length
                                listView.positionViewAtIndex(pal.selectedIndex, ListView.Contain)
                            }
                        }
                        Keys.onReturnPressed: pal.execute(pal.filteredEntries[pal.selectedIndex])
                        Keys.onEnterPressed: pal.execute(pal.filteredEntries[pal.selectedIndex])
                        Keys.onEscapePressed: pal.close()
                    }

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 36; height: 22; radius: Theme.radiusSm
                        color: Theme.bgControl
                        border.color: Theme.borderSubtle
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: "ESC"
                            color: Theme.textMuted
                            font.family: Theme.fontData
                            font.pixelSize: 10
                            font.weight: Font.Bold
                        }
                        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: pal.close() }
                    }
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: 1
                    color: Theme.borderSection
                }
            }

            // Results list
            ListView {
                id: listView
                width: parent.width
                height: Math.min(340, Math.max(44, contentHeight))
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                topMargin: 6
                bottomMargin: 6
                model: pal.filteredEntries
                ScrollBar.vertical: ScrollBar {
                    width: 4
                    policy: ScrollBar.AsNeeded
                    contentItem: Rectangle { radius: 2; color: Theme.veil(0.22) }
                    background: Item {}
                }
                delegate: Item {
                    id: rowItem
                    required property var modelData
                    required property int index
                    readonly property bool sel: index === pal.selectedIndex
                    width: listView.width
                    height: 38

                    Rectangle {
                        x: 8
                        y: 2
                        width: parent.width - 16
                        height: parent.height - 4
                        radius: Theme.radiusMd
                        color: rowItem.sel ? Theme.accentA(0.18) : (rowMouse.containsMouse ? Theme.hoverWash : "transparent")
                        border.width: rowItem.sel ? 1 : 0
                        border.color: Theme.accentA(0.45)

                        Row {
                            x: 10
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 10

                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: catLbl.implicitWidth + 12
                                height: 20
                                radius: Theme.radiusPill
                                color: rowItem.modelData.cat === "Command" ? Theme.orangeA(0.18)
                                     : rowItem.modelData.cat === "Parameter" ? Theme.greenA(0.18)
                                     : Theme.accentA(0.16)
                                Text {
                                    id: catLbl
                                    anchors.centerIn: parent
                                    text: Theme.tr(rowItem.modelData.cat)
                                    color: rowItem.modelData.cat === "Command" ? Theme.accentOrange
                                         : rowItem.modelData.cat === "Parameter" ? Theme.accentGreen
                                         : Theme.accentBlue
                                    font.family: Theme.fontUi
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                }
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: Theme.tr(rowItem.modelData.title)
                                color: Theme.textMain
                                font.family: Theme.fontUi
                                font.pixelSize: 13
                                font.weight: rowItem.sel ? Font.DemiBold : Font.Medium
                            }
                        }

                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            text: Theme.tr(rowItem.modelData.hint)
                            color: Theme.textMuted
                            font.family: Theme.fontData
                            font.pixelSize: 11
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onEntered: pal.selectedIndex = rowItem.index
                        onClicked: pal.execute(rowItem.modelData)
                    }
                }
            }

            // Footer hint strip
            Item {
                id: footerRow
                width: parent.width
                height: 32
                Rectangle { anchors.top: parent.top; width: parent.width; height: 1; color: Theme.borderSection }
                Text {
                    x: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("↑↓ Navigate   ·   Enter Execute   ·   Ctrl+K Toggle")
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: 11
                }
                Text {
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.verticalCenter: parent.verticalCenter
                    text: pal.filteredEntries.length + " " + qsTr("actions")
                    color: Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: 11
                }
            }
        }
    }
}
