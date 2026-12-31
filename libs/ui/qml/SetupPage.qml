// SETUP workspace: 232 px vertical navigation rail on the left (COMMS, VEHICLE SETUP,
// TUNING, TOOLS) with collapsible titanium group headers and pill-highlighted entries.
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: page
    property string current: "CONNECTION"
    onCurrentChanged: SetupCfg.page = current
    Component.onCompleted: SetupCfg.page = current

    component StatusDot: Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: 6; height: 6; radius: 3
        color: Theme.accentGreen
        Rectangle { anchors.centerIn: parent; width: 12; height: 12; radius: 6; color: Theme.greenA(0.22); z: -1 }
    }

    readonly property var sections: ({ "CONNECTION": "connection", "CELLULAR LINK": "lte-link", "TELEMETRY FORWARD": "tel-forward", "RTK / GPS INJECT": "rtk-gps",
                                       "ACCELEROMETER": "accel-cal", "COMPASS": "compass-cal", "GYRO / BARO": "sensor-cal", "RADIO CAL": "radio-cal",
                                       "JOYSTICK / RC": "joystick", "FLIGHT MODES": "flight-modes", "FAILSAFE": "failsafe", "SERVO / RELAY": "servo-relay",
                                       "DRONE ID": "drone-id", "CAMERA": "camera", "FUNCTIONAL VIEW": "functional-view",
                                       "PID TUNING": "pid-tuning", "EXT TUNING": "ext-tuning", "VIBRATIONS": "vibration", "PARAMETERS": "parameters",
                                       "LOG DOWNLOAD": "log-download", "SIMULATION": "simulation", "LIDAR": "lidar", "ROS": "ros" })
    function reason(name) { return Plan.platformId.length > 0 ? Plan.setupReason(sections[name] || "") : "" }
    Connections {
        target: Plan
        function onPlatformChanged() { if (page.reason(page.current).length > 0) page.current = "CONNECTION" }
    }

    function busy(name) {
        switch (name) {
        case "ACCELEROMETER": return Calibration.accelActive
        case "COMPASS": return Calibration.magActive
        case "RTK / GPS INJECT": return Rtk.connected
        case "TELEMETRY FORWARD": return TelForward.outputs.length > 0
        case "CELLULAR LINK": return Lte.online
        case "JOYSTICK / RC": return Joystick.enabled
        case "LOG DOWNLOAD": return Logs.downloading
        case "LIDAR": return Lidar.active
        case "CAMERA": return Fpv.connected
        case "ROS": return Ros.active
        case "DRONE ID": return SetupCfg.paramRev >= 0 && SetupCfg.param("DID_ENABLE") === 1 && (SetupCfg.param("DID_WIFI_MODE") || 0) > 0
        }
        return false
    }
    function groupBusy(items) { return items.some(it => busy(it[0])) }

    // Default specialized TOOLS group folded on first run so primary setup groups stay prominent
    property var collapsed: { try { return JSON.parse(Gcs.setting("setup-nav-collapsed", "{\"tools\":true}")) || {} } catch (e) { return { tools: true } } }
    readonly property var primaryPages: ({ "CONNECTION": true, "FLIGHT MODES": true, "FAILSAFE": true, "PARAMETERS": true })
    function setCollapsed(key, fold) {
        const c = Object.assign({}, collapsed)
        c[key] = fold
        collapsed = c
        Gcs.setSetting("setup-nav-collapsed", JSON.stringify(c))
    }

    readonly property var groups: [
        { name: "COMMS", items: [["CONNECTION", "Vehicle link · Serial / UDP / TCP"], ["CELLULAR LINK", "LTEtelem module · relay · E2E AES-256"],
                                 ["TELEMETRY FORWARD", "MAVLink mirror · UDP / Serial / LTM"], ["RTK / GPS INJECT", "NTRIP caster · Serial base"]] },
        { name: "VEHICLE SETUP", items: [["FUNCTIONAL VIEW", "Buses, sensors and outputs · live state"], ["ACCELEROMETER", "6 positions · Level · Simple"], ["COMPASS", "Onboard mag cal · 3D sphere"],
                                         ["GYRO / BARO", "Gyro offsets · Ground pressure"], ["RADIO CAL", "RC input range"],
                                         ["CAMERA", "FPV stream · Geolocation"], ["JOYSTICK / RC", "Gamepad override"], ["FLIGHT MODES", "Mode switch mapping"],
                                         ["FAILSAFE", "Battery · RC · GCS"], ["SERVO / RELAY", "Output functions"],
                                         ["DRONE ID", "Remote ID · Wi-Fi broadcast"]] },
        { name: "TUNING", items: [["PID TUNING", "Rate & attitude gains"], ["EXT TUNING", "Extended tuning"],
                                  ["VIBRATIONS", "IMU vibration & clipping"], ["PARAMETERS", "Full parameter list"]] },
        { name: "TOOLS", items: [["LOG DOWNLOAD", "SD card logs · DataFlash .bin"], ["SIMULATION", "SITL launcher"],
                                 ["LIDAR", "Livox Mid-360 · point cloud"], ["ROS", "rosbridge · averaged surface"]] }
    ]

    // ── Left vertical navigation rail with instant filter & visual Functional View spotlight ──
    Rectangle {
        id: nav
        width: 244
        height: parent.height
        color: Theme.bgDrawer
        Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.borderAccent }

        // Quick Filter Box at top of Setup navigation
        Item {
            id: filterBox
            width: parent.width - 1
            height: 48
            Rectangle {
                x: 10; y: 10
                width: parent.width - 20
                height: 30
                radius: Theme.radiusPill
                color: Theme.inputBg
                border.width: 1
                border.color: navFilter.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                TextField {
                    id: navFilter
                    anchors.fill: parent
                    anchors.leftMargin: 10
                    anchors.rightMargin: navFilter.text.length > 0 ? 24 : 10
                    placeholderText: qsTr("Filter setup pages...")
                    placeholderTextColor: Theme.textDim
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: 12
                    verticalAlignment: TextInput.AlignVCenter
                    background: Item {}
                }
                Text {
                    visible: navFilter.text.length > 0
                    anchors.right: parent.right
                    anchors.rightMargin: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: "✕"
                    color: Theme.textMuted
                    font.pixelSize: 11
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: navFilter.text = "" }
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSection }
        }

        Flickable {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: filterBox.bottom
            anchors.bottom: parent.bottom
            anchors.rightMargin: 2
            contentHeight: navCol.implicitHeight + 16
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                width: 4
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle { radius: 2; color: Theme.veil(0.16) }
                background: Item {}
            }
            Column {
                id: navCol
                width: nav.width - 4
                topPadding: 8
                spacing: 4
                Repeater {
                    model: page.groups
                    delegate: Column {
                        id: grp
                        required property var modelData
                        readonly property string key: ({ "COMMS": "comms", "VEHICLE SETUP": "vehicle", "TUNING": "tuning", "TOOLS": "tools" })[modelData.name]
                        readonly property string q: navFilter.text.trim().toLowerCase()
                        readonly property var shownItems: {
                            if (!q) return modelData.items
                            return modelData.items.filter(it => it[0].toLowerCase().indexOf(q) >= 0 || it[1].toLowerCase().indexOf(q) >= 0)
                        }
                        visible: shownItems.length > 0
                        property bool open: q.length > 0 || !page.collapsed[key]
                        opacity: modelData.items.every(it => page.reason(it[0]).length > 0) ? 0.38 : 1
                        width: navCol.width
                        spacing: 2

                        Item {
                            width: parent.width
                            height: 28
                            Row {
                                x: 16
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                SvgIcon {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10; height: 10
                                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.3, cap: "round" }]
                                    rotation: grp.open ? 0 : -90
                                    Behavior on rotation { NumberAnimation { duration: 140 } }
                                    color: Theme.groupAmber
                                }
                                Text {
                                    text: Theme.tr(grp.modelData.name)
                                    color: Theme.groupAmber
                                    font.family: Theme.fontUi
                                    font.pixelSize: 10
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.8
                                }
                            }
                            StatusDot { anchors.right: parent.right; anchors.rightMargin: 14; visible: page.groupBusy(grp.modelData.items) }
                            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: page.setCollapsed(grp.key, grp.open) }
                        }

                        Repeater {
                            model: grp.open ? grp.shownItems : []
                            delegate: Item {
                                id: navEntry
                                required property var modelData
                                readonly property bool active: page.current === modelData[0]
                                readonly property string why: page.reason(modelData[0])
                                opacity: why.length > 0 ? 0.38 : 1
                                width: navCol.width
                                height: navCard.height

                                Rectangle {
                                    id: navCard
                                    x: 8
                                    width: parent.width - 16
                                    height: navTitle.implicitHeight + navDesc.implicitHeight + 14
                                    radius: Theme.radiusMd
                                    color: navEntry.active ? Theme.bgActiveTab : (navMouse.containsMouse && navEntry.why.length === 0 ? Theme.hoverWash : "transparent")
                                    border.color: navEntry.active ? Theme.borderInput : "transparent"
                                    border.width: 1

                                    Rectangle {
                                        visible: navEntry.active
                                        x: 0
                                        y: 8
                                        width: 2.5
                                        height: parent.height - 16
                                        radius: 1.25
                                        color: Theme.accentBlue
                                    }
                                    Text {
                                        id: navTitle
                                        x: 12
                                        y: 6
                                        width: parent.width - 28
                                        elide: Text.ElideRight
                                        text: Theme.tr(navEntry.modelData[0])
                                        color: navEntry.active ? Theme.textMain
                                             : (navMouse.containsMouse ? Theme.textMutedBright : (page.primaryPages[navEntry.modelData[0]] ? Theme.textNav : Theme.textMuted))
                                        font.family: Theme.fontUi
                                        font.pixelSize: page.primaryPages[navEntry.modelData[0]] ? 11.5 : 11
                                        font.weight: navEntry.active || page.primaryPages[navEntry.modelData[0]] ? Font.DemiBold : Font.Medium
                                        font.letterSpacing: 0.6
                                    }
                                    Text {
                                        id: navDesc
                                        x: 12
                                        anchors.top: navTitle.bottom
                                        anchors.topMargin: 1
                                        width: parent.width - 28
                                        wrapMode: Text.Wrap
                                        text: Theme.tr(navEntry.modelData[1])
                                        color: Theme.textDim
                                        font.family: Theme.fontUi
                                        font.pixelSize: 10
                                        font.letterSpacing: 0.2
                                    }
                                    StatusDot { anchors.right: parent.right; anchors.rightMargin: 10; visible: page.busy(navEntry.modelData[0]) }
                                }
                                MouseArea {
                                    id: navMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: navEntry.why.length === 0 ? Qt.PointingHandCursor : Qt.ArrowCursor
                                    onClicked: if (navEntry.why.length === 0) page.current = navEntry.modelData[0]
                                }
                                ToolTip.visible: why.length > 0 && navMouse.containsMouse
                                ToolTip.text: Theme.tr(why)
                                ToolTip.delay: 400
                            }
                        }
                    }
                }
            }
        }
    }

    // ── Active subpage content ──
    Item {
        id: content
        x: nav.width
        width: parent.width - nav.width
        height: parent.height

        Row {
            visible: page.current === "CONNECTION"
            x: Math.max(28, (content.width - (360 * 2 + 24)) / 2)
            y: 28
            spacing: 24
            ConnectionPanel { }
            SetupPanel {
                title: "FIRMWARE INFO"
                Repeater {
                    model: [["AUTOPILOT", Vehicle.connected ? Vehicle.autopilotName : "--"],
                            ["VEHICLE TYPE", Vehicle.connected ? Vehicle.vehicleTypeName : "--"],
                            ["SYSTEM ID", Vehicle.connected ? String(Vehicle.systemId) : "--"]]
                    delegate: Rectangle {
                        required property var modelData
                        width: parent.width
                        height: 46
                        radius: Theme.radiusSm
                        color: Theme.bgRecessed
                        border.color: Theme.borderSubtle
                        border.width: 1
                        CfgLabel {
                            x: 12; y: 7
                            font.pixelSize: 10
                            font.letterSpacing: 1
                            text: Theme.tr(parent.modelData[0])
                        }
                        Text {
                            x: 12; y: 23
                            text: Theme.tr(parent.modelData[1])
                            color: Vehicle.connected ? Theme.textMain : Theme.textDim
                            font.family: Theme.fontData
                            font.pixelSize: 12
                            font.weight: Font.Medium
                        }
                    }
                }
            }
        }

        // Subpages are instantiated on first open and kept alive so form state persists across switches
        component LazyPage: Loader {
            property string pageName
            property bool everShown: false
            property bool inset: false
            x: inset ? 24 : 0
            y: inset ? 24 : 0
            width: inset ? parent.width - 48 : parent.width
            height: inset ? parent.height - 48 : parent.height
            visible: page.current === pageName
            onVisibleChanged: if (visible) everShown = true
            Component.onCompleted: if (visible) everShown = true
            active: everShown
        }

        LazyPage { pageName: "ACCELEROMETER"; source: "AccelCalPage.qml" }
        LazyPage { pageName: "COMPASS"; source: "CompassCalPage.qml" }
        LazyPage { pageName: "GYRO / BARO"; source: "SensorCalPage.qml" }
        LazyPage { pageName: "RTK / GPS INJECT"; source: "RtkPage.qml" }
        LazyPage { pageName: "TELEMETRY FORWARD"; source: "TelForwardPage.qml" }
        LazyPage { pageName: "CELLULAR LINK"; source: "CellularLinkPage.qml" }
        LazyPage { pageName: "JOYSTICK / RC"; source: "JoystickPage.qml" }
        LazyPage { pageName: "FLIGHT MODES"; source: "FlightModesPage.qml" }
        LazyPage { pageName: "FAILSAFE"; source: "FailsafePage.qml" }
        LazyPage { pageName: "PID TUNING"; source: "PidTuningPage.qml" }
        LazyPage { pageName: "EXT TUNING"; source: "ExtTuningPage.qml" }
        LazyPage { pageName: "RADIO CAL"; source: "RadioCalPage.qml" }
        LazyPage { pageName: "VIBRATIONS"; source: "VibrationPage.qml" }
        LazyPage { pageName: "SERVO / RELAY"; source: "ServoRelayPage.qml" }
        LazyPage { pageName: "DRONE ID"; source: "DroneIdPage.qml" }
        LazyPage { pageName: "FUNCTIONAL VIEW"; source: "FunctionalViewPage.qml"; onLoaded: item.openParam.connect((name) => { Params.tableFilter = name; page.current = "PARAMETERS" }) }
        LazyPage { pageName: "CAMERA"; source: "CameraPage.qml" }
        LazyPage { pageName: "LIDAR"; source: "LidarPage.qml" }
        LazyPage { pageName: "ROS"; source: "RosPage.qml" }
        LazyPage { pageName: "SIMULATION"; source: "SimulationPage.qml" }
        LazyPage { pageName: "LOG DOWNLOAD"; source: "LogDownloadPage.qml"; inset: true }
        LazyPage { pageName: "PARAMETERS"; source: "ParametersPage.qml"; inset: true }
    }
}
