// Unified 48 px Aerospace Top Bar: brand mark on the left, segmented pill navigation
// in the centre-left, and vision controls + FPS + update pill on the right.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: header
    property var window: null
    property int currentTab: 0
    readonly property var tabs: compactBar ? ["FLIGHT", "PLAN", "SETUP", "CONFIG"] : ["FLIGHT DATA", "FLIGHT PLAN", "SETUP", "SYS CONFIG"]
    property real fps: 0
    // FLIGHT DATA shows the 2D map in place of the 3D view (FlightDataView.swapped)
    property bool mapView: false
    signal toggleMapView()
    property bool satellite: true
    property bool firstPerson: true
    property bool horizonLock: false
    property bool trajectory: false
    signal toggleSatellite()
    signal toggleCamera()
    signal toggleHorizonLock()
    signal toggleTrajectory()
    signal toggleTheme()
    signal openUpdate()

    height: Theme.chromeTop
    color: Theme.glassToolbar
    // Narrow windows: the FPS tag goes and the update pill shortens, so nothing overlaps the tabs
    readonly property bool narrow: width < 1380
    // A phone or small tablet: the mark without the name, short tab names, no window buttons to clear
    readonly property bool compactBar: width < 1100

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: Theme.hairline
        color: Theme.borderTab
    }

    // Background drag area for the frameless window
    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: Theme.mobile ? 0 : 114
        enabled: !Theme.mobile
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

    // ── Brand mark ──
    Row {
        id: brand
        x: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        // Minimal geometric telemetry diamond/chevron mark
        Canvas {
            id: brandCanvas
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            readonly property color strokeCol: Theme.textMain
            onStrokeColChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = strokeCol.toString()
                ctx.lineWidth = 1.6
                ctx.beginPath()
                ctx.moveTo(8, 1.5)
                ctx.lineTo(14.5, 13.5)
                ctx.lineTo(8, 10.2)
                ctx.lineTo(1.5, 13.5)
                ctx.closePath()
                ctx.stroke()
            }
        }

        Row {
            visible: !header.compactBar
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5
            Text {
                text: "CORV"
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(15)
                font.weight: Font.Bold
                font.letterSpacing: 3
            }
            Text {
                text: "GCS"
                color: Theme.textDim
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(13)
                font.weight: Font.Medium
                font.letterSpacing: 2
                anchors.baseline: parent.children[0].baseline
            }
        }
    }
    Item {
        x: brand.x
        y: brand.y - 4
        width: brand.width
        height: brand.height + 8
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: Qt.openUrlExternally("https://www.corvsystems.com") }
        HoverTip { text: "www.corvsystems.com" }
    }

    // Subtle vertical divider
    Rectangle {
        id: brandDiv
        x: brand.x + brand.width + (header.compactBar ? 10 : 16)
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 18
        color: Theme.borderSubtle
    }

    // ── Segmented Navigation Track (Tesla / SpaceX style) ──
    Rectangle {
        id: navTrack
        x: brandDiv.x + (header.compactBar ? 10 : 16)
        anchors.verticalCenter: parent.verticalCenter
        width: tabRow.implicitWidth + 8
        height: 38
        radius: Theme.radiusMd
        color: Theme.bgRecessed
        border.color: Theme.borderSubtle
        border.width: 1

        Row {
            id: tabRow
            x: 4
            y: 4
            spacing: 3
            Repeater {
                model: header.tabs
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    readonly property bool active: header.currentTab === index
                    readonly property bool off: index === 1 && !Plan.missionsSupported
                    opacity: off ? 0.35 : 1
                    width: label.implicitWidth + (header.compactBar ? 18 : 28)
                    height: 30
                    radius: Theme.radiusSm
                    color: active ? Theme.bgActiveTab : (tabMouse.containsMouse && !off ? Theme.hoverWash : "transparent")
                    border.width: active ? 1 : 0
                    border.color: Theme.borderInput
                    Behavior on color { ColorAnimation { duration: 130 } }

                    ToolTip.visible: off && tabMouse.containsMouse
                    ToolTip.text: Theme.tr(Plan.noMissionReason)
                    ToolTip.delay: 400

                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            visible: parent.parent.active
                            anchors.verticalCenter: parent.verticalCenter
                            width: 5
                            height: 5
                            radius: 2.5
                            color: Theme.accentBlue
                        }
                        Text {
                            id: label
                            text: Theme.tr(parent.parent.modelData)
                            color: parent.parent.active ? Theme.textMain : (tabMouse.containsMouse ? Theme.textMutedBright : Theme.textMuted)
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.px(12)
                            font.weight: parent.parent.active ? Font.DemiBold : Font.Medium
                            font.letterSpacing: 1.1
                        }
                    }

                    MouseArea {
                        id: tabMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: parent.off ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                        onClicked: header.openTab(parent.index)
                    }
                }
            }
        }
    }

    // ── Right cluster: Update pill · FPS readout · Vision controls capsule ──
    Row {
        anchors.right: parent.right
        anchors.rightMargin: Theme.mobile ? 10 : 116      // Clears the 3 frameless window buttons cleanly
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        // Update notice pill
        Rectangle {
            id: updateBtn
            visible: Updates.notice
            anchors.verticalCenter: parent.verticalCenter
            width: updText.implicitWidth + 20
            height: 26
            radius: Theme.radiusPill
            color: updMouse.containsMouse ? Qt.rgba(76 / 255, 154 / 255, 1, 0.22) : Qt.rgba(76 / 255, 154 / 255, 1, 0.12)
            border.color: Qt.rgba(76 / 255, 154 / 255, 1, 0.55)
            border.width: 1
            Text {
                id: updText
                anchors.centerIn: parent
                text: (Updates.state === "downloading" ? (header.narrow ? "" : qsTr("DOWNLOADING ")) + (Updates.progress * 100).toFixed(0) + " %"
                       : header.narrow ? qsTr("UPDATE") : qsTr("UPDATE ") + Updates.latest)
                color: Theme.accentIce
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(11)
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
            }
            MouseArea {
                id: updMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.openUpdate()
            }
        }

        // Subtle FPS telemetry tag (shown on FLIGHT DATA where the 3D viewport renders)
        Rectangle {
            visible: header.currentTab === 0 && !header.narrow
            anchors.verticalCenter: parent.verticalCenter
            width: fpsText.implicitWidth + 14
            height: 26
            radius: Theme.radiusSm
            color: Theme.bgRecessed
            border.color: Theme.borderSubtle
            border.width: 1
            Text {
                id: fpsText
                anchors.centerIn: parent
                text: (header.fps > 0 ? header.fps.toFixed(0) : "--") + " FPS"
                color: Theme.textDim
                font.family: Theme.fontData
                font.pixelSize: Theme.px(10)
                font.letterSpacing: 0.5
            }
        }

        // Active Vehicle SYS ID dropdown selector (right next to FPS)
        Rectangle {
            id: vehSelector
            objectName: "vehicleSelector"
            anchors.verticalCenter: parent.verticalCenter
            readonly property bool hasVehicles: Vehicle.vehicleCount > 0
            width: vehBtnRow.implicitWidth + 18
            height: 26
            radius: Theme.radiusSm
            color: vehPopup.visible ? Theme.bgActiveTab : (vehMouse.containsMouse && hasVehicles ? Theme.bgControlHover : Theme.bgRecessed)
            border.color: vehPopup.visible ? Theme.borderAccentMid
                        : (vehMouse.containsMouse && hasVehicles ? Theme.borderHover : Theme.borderSubtle)
            border.width: 1
            Behavior on color { ColorAnimation { duration: 120 } }

            Row {
                id: vehBtnRow
                anchors.centerIn: parent
                spacing: 6

                // Color square matching this vehicle's assigned list color
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9
                    height: 9
                    radius: 1.5
                    color: vehSelector.hasVehicles ? Vehicle.assignedColor : Theme.textDim
                    opacity: vehSelector.hasVehicles ? 1.0 : 0.45
                    border.width: 1
                    border.color: Qt.rgba(1, 1, 1, 0.32)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: vehSelector.hasVehicles ? ("ID " + Vehicle.systemId)
                                                  : (Vehicle.connected ? ("ID " + Vehicle.systemId) : "NO MAV")
                    color: vehSelector.hasVehicles ? Theme.textMain : Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(11)
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.5
                }

                Rectangle {
                    visible: Vehicle.vehicleCount > 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: countLbl.implicitWidth + 8
                    height: 15
                    radius: 7.5
                    color: Qt.rgba(76 / 255, 154 / 255, 1, 0.20)
                    border.color: Qt.rgba(76 / 255, 154 / 255, 1, 0.45)
                    border.width: 1
                    Text {
                        id: countLbl
                        anchors.centerIn: parent
                        text: String(Vehicle.vehicleCount)
                        color: Theme.accentIce
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(9)
                        font.weight: Font.Bold
                    }
                }

                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10
                    height: 10
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.1, cap: "round" }]
                    rotation: vehPopup.visible ? 180 : 0
                    Behavior on rotation { NumberAnimation { duration: 130 } }
                    color: vehSelector.hasVehicles ? Theme.textMuted : Theme.textDim
                    opacity: vehSelector.hasVehicles ? 1.0 : 0.45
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
                      ? qsTr("Select primary vehicle SYS ID (selected vehicle uses red trail & 3D model)")
                      : qsTr("No vehicle connected — primary SYS ID selected automatically on connection")
            }

            Popup {
                id: vehPopup
                x: Math.min(0, vehSelector.width - width)
                y: vehSelector.height + 4
                width: 228
                padding: 4
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                background: Rectangle {
                    color: Theme.bgPopup
                    border.color: Theme.borderHover
                    border.width: 1
                    radius: Theme.radiusMd
                }

                contentItem: Column {
                    spacing: 2
                    Repeater {
                        model: Vehicle.vehicles
                        delegate: Rectangle {
                            id: vRow
                            required property var modelData
                            required property int index
                            width: 220
                            height: 30
                            radius: Theme.radiusXs
                            color: modelData.selected
                                   ? Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.14)
                                   : (vRowMouse.containsMouse ? Theme.bgControlHover : "transparent")
                            border.width: modelData.selected ? 1 : 0
                            border.color: Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.45)

                            Row {
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                // Assigned vehicle square color (matches map square & trail color)
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10
                                    height: 10
                                    radius: 1.5
                                    color: vRow.modelData.color
                                    border.width: 1
                                    border.color: Qt.rgba(1, 1, 1, 0.38)
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "ID " + vRow.modelData.sysId
                                    color: Theme.textMain
                                    font.family: Theme.fontData
                                    font.pixelSize: Theme.px(11)
                                    font.weight: Font.Bold
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.typeName
                                    color: Theme.textMuted
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(10)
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
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: vRow.modelData.selected ? "#FF3B30"
                                         : (vRow.modelData.alive ? Theme.accentGreen : Theme.statusRed)
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.selected ? "PRIMARY" : (vRow.modelData.armed ? "ARM" : (vRow.modelData.alive ? "LIVE" : "LOST"))
                                    color: vRow.modelData.selected ? "#FF6B63"
                                         : (vRow.modelData.armed ? Theme.accentOrange : Theme.textDim)
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(9)
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.6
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

        // Vision & Theme Controls Capsule: 3D/FPV viewport toggles appear only on FLIGHT DATA
        // (Control-Display Integration: no hidden-target toggles on FLIGHT PLAN / SETUP / SYS CONFIG)
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: visionRow.implicitWidth + 8
            height: 42
            radius: Theme.radiusMd
            color: Theme.bgRecessed
            border.color: Theme.borderSubtle
            border.width: 1

            Row {
                id: visionRow
                x: 4
                y: 4
                spacing: 4
                SquareButton {
                    visible: header.currentTab === 0
                    objectName: "btnFpv"
                    icon: Icons.fpv
                    active: Fpv.active || Fpv.connecting
                    accent: Fpv.mode === 2 ? Theme.accentOrange : Theme.accentBlue
                    opacity: Fpv.connecting ? 0.6 : 1
                    tooltip: Fpv.tip
                    onClicked: Fpv.click()
                }
                SquareButton {
                    visible: header.currentTab === 0
                    objectName: "btnMapView"
                    label: header.mapView ? "2D" : "3D"
                    active: header.mapView
                    tooltip: "2D map or 3D view (V)"
                    onClicked: header.toggleMapView()
                }
                SquareButton { visible: header.currentTab === 0; icon: Icons.satellite; active: header.satellite; tooltip: "Satellite imagery (M) — off: schematic isoline view"; onClicked: header.toggleSatellite() }
                SquareButton { visible: header.currentTab === 0 && !(Theme.mobile && header.mapView); label: header.firstPerson ? "1P" : "3P"; active: !header.firstPerson; tooltip: "Toggle 1st/3rd person camera (C)"; onClicked: header.toggleCamera() }
                SquareButton { visible: header.currentTab === 0 && !(Theme.mobile && header.mapView); icon: Icons.tilt; active: header.horizonLock; tooltip: "Horizon-lock view — pitch always level (T)"; onClicked: header.toggleHorizonLock() }
                SquareButton { visible: header.currentTab === 0 && !(Theme.mobile && header.mapView); icon: Icons.trajectory; active: header.trajectory; tooltip: "Predicted trajectory corridor (P)"; onClicked: header.toggleTrajectory() }
                SquareButton { icon: Icons.theme; active: Theme.light; tooltip: Theme.light ? "Switch to Black (Dark) mode" : "Switch to White (Light) mode"; onClicked: header.toggleTheme() }
            }
        }
    }
}
