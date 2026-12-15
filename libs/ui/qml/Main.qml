// Main frameless application window: unified 52 px top bar, full-width 3D/workspace
// viewport (FLIGHT DATA docks its telemetry rail on the right), and the solid 58 px
// bottom bar: vehicle state & health on the left, commands and ARM on the right.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Window {
    id: win
    width: 1600
    height: 920
    minimumWidth: 1100
    minimumHeight: 700
    visible: true
    flags: Qt.Window | Qt.FramelessWindowHint
    color: Theme.bg
    title: "CORV GCS v" + Gcs.version

    onWidthChanged: Theme.winW = width
    onHeightChanged: Theme.winH = height
    Component.onCompleted: { Theme.winW = width; Theme.winH = height }

    HeaderBar {
        id: header
        objectName: "header"
        window: win
        width: parent.width
        z: 20
        fps: flightView.scene.fps
        satellite: !flightView.scene.schematic
        horizonLock: flightView.hud.pitchLocked
        firstPerson: !flightView.scene.thirdPerson
        trajectory: flightView.scene.trajectory
        onToggleCamera: flightView.scene.thirdPerson = !flightView.scene.thirdPerson
        onToggleTrajectory: flightView.scene.trajectory = !flightView.scene.trajectory
        onToggleSatellite: flightView.scene.schematic = !flightView.scene.schematic
        onToggleHorizonLock: flightView.hud.pitchLocked = !flightView.hud.pitchLocked
        onToggleTheme: {
            Theme.light = !Theme.light
            flightView.scene.lightTheme = Theme.light
        }
        onOpenUpdate: updateDialog.open = true
    }

    Item {
        id: content
        x: 0
        y: Theme.chromeTop
        width: parent.width
        height: parent.height - Theme.chromeTop - Theme.cmdBarH

        FlightDataView {
            id: flightView
            objectName: "flightView"
            anchors.fill: parent
            visible: header.currentTab === 0
            windowHeight: win.height
            windowTop: content.y
        }
        FlightPlanPage {
            objectName: "planPage"
            anchors.fill: parent
            visible: header.currentTab === 1
            shown: visible && !library.visible
        }
        SetupPage {
            id: setupPage
            objectName: "setupPage"
            anchors.fill: parent
            visible: header.currentTab === 2
        }
        SysConfigPage {
            anchors.fill: parent
            visible: header.currentTab === 3
            scene: flightView.scene
        }
    }

    // The BATT menu, over the chip that opens it
    BatteryPanel {
        id: batteryPanel
        objectName: "batteryPanel"
        z: 21
        readonly property real atChip: Math.max(8, Math.min(parent.width - width - 8, commandBar.battX - 12))
        readonly property real beside: flightView.floatRight + 14
        // Over its chip, unless it would hide the rotor and gimbal schematics and there is room past them
        x: header.currentTab === 0 && beside > atChip && beside + width < parent.width - 310 ? beside : atChip
        y: commandBar.y - height - 8
        onCloseRequested: open = false
        onThresholdsRequested: {
            open = false
            header.currentTab = 0
            flightView.sidebarOpen = true
        }
    }

    // Solid full-width bottom bar: flight state, system health, commands, safety
    CommandBar {
        id: commandBar
        x: 0
        y: parent.height - Theme.cmdBarH
        width: parent.width
        height: Theme.cmdBarH
        z: 20
        onConfirmRequested: (action) => confirmSlider.show(action)
        onLinkRequested: {
            setupPage.current = Vehicle.linkType === "LTE" ? "CELLULAR LINK" : "CONNECTION"
            header.currentTab = 2
        }
        onGnssRequested: {
            setupPage.current = "RTK / GPS INJECT"
            header.currentTab = 2
        }
        battOpen: batteryPanel.open
        onBattRequested: batteryPanel.open = !batteryPanel.open
        onEkfRequested: {
            Ekf.enabled = !(header.currentTab === 0 && Ekf.enabled)
            header.currentTab = 0
        }
        onArmRequested: armDialog.show(Vehicle.armed,
                                       !Vehicle.groundSpeedOnly && ((Vehicle.homeSet && Vehicle.altRel > 2) || Vehicle.groundspeed > 1.5 || Vehicle.airspeed > 1.5),
                                       Vehicle.preArm === 1)
    }

    // Floating LOG REPLAY scrubber pod centred above the solid bottom bar
    ReplayTimeline {
        objectName: "replayTimeline"
        visible: Replay.loaded
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.cmdBarH + 12
        z: 50
    }

    // Slide-to-confirm for TAKEOFF and LAND, centred directly over the bar's command group
    ConfirmSlider {
        id: confirmSlider
        objectName: "confirmSlider"
        x: Math.round(Theme.clamp(12, commandBar.commandCenterX - width / 2, parent.width - width - 12))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.cmdBarH + 10
        z: 60
    }

    MissionLibrary {
        id: library
        anchors.fill: parent
        z: 90
    }
    Dialogs {
        z: 95
    }
    UpdateDialog {
        id: updateDialog
        objectName: "updateDialog"
        z: 97
    }
    ArmDialog {
        id: armDialog
        objectName: "armDialog"
        anchors.fill: parent
        z: 96
    }

    LoadingOverlay {
        objectName: "loadingOverlay"
        anchors.fill: parent
        z: 99
        load: flightView.scene.load
        relative: Vehicle.relativeMode
        satellite: !flightView.scene.schematic
        onDoneChanged: flightView.loaded = done
    }

    TitleBar {
        window: win
        width: parent.width
        z: 100
    }

    // Frameless window resize edges
    MouseArea { z: 101; anchors.right: parent.right; anchors.bottom: parent.bottom; width: 8; height: 8; cursorShape: Qt.SizeFDiagCursor; onPressed: win.startSystemResize(Qt.RightEdge | Qt.BottomEdge) }
    MouseArea { z: 101; anchors.right: parent.right; y: 36; width: 3; height: parent.height - 44; cursorShape: Qt.SizeHorCursor; onPressed: win.startSystemResize(Qt.RightEdge) }
    MouseArea { z: 101; anchors.left: parent.left; y: 36; width: 3; height: parent.height - 44; cursorShape: Qt.SizeHorCursor; onPressed: win.startSystemResize(Qt.LeftEdge) }
    MouseArea { z: 101; anchors.bottom: parent.bottom; x: 8; width: parent.width - 16; height: 3; cursorShape: Qt.SizeVerCursor; onPressed: win.startSystemResize(Qt.BottomEdge) }
}
