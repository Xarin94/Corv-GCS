// Main frameless application window — Spatial Cockpit (Zero-Chrome):
//   - FLIGHT DATA runs 100% full-bleed across the entire window behind the floating top islands
//     (Command Pill · Dynamic Flight Island · Focus Density) and floating bottom Tactical Action Dock.
//   - FLIGHT PLAN, SETUP, and SYS CONFIG sit cleanly between top chrome and bottom dock.
//   - Ctrl+K opens the global CommandPalette from any workspace.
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

    function openSetup(pageName) {
        setupPage.current = pageName
        header.currentTab = 2
    }
    function openLinkSetup() { openSetup(Vehicle.linkType === "LTE" ? "CELLULAR LINK" : "CONNECTION") }

    // 100% Full-Bleed Flight Data workspace (renders behind floating islands & dock!)
    FlightDataView {
        id: flightView
        objectName: "flightView"
        anchors.fill: parent
        visible: header.currentTab === 0
        windowHeight: win.height
        windowTop: 0
        z: 0
        onBattRequested: batteryPanel.open = !batteryPanel.open
        onGnssRequested: win.openSetup("RTK / GPS INJECT")
        onLinkRequested: win.openLinkSetup()
    }

    // Framed workspaces (Flight Plan, Setup, Sys Config) safely clear top islands & bottom dock
    Item {
        id: content
        x: 0
        y: Theme.chromeTop
        width: parent.width
        height: parent.height - Theme.chromeTop - Theme.cmdBarH
        z: 2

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

    // Floating Spatial Top Chrome + Dynamic Flight Island
    HeaderBar {
        id: header
        objectName: "header"
        window: win
        width: parent.width
        z: 20
        onToggleTheme: {
            Theme.light = !Theme.light
            flightView.scene.lightTheme = Theme.light
        }
        onToggleSatellite: flightView.scene.schematic = !flightView.scene.schematic
        onToggleCamera: flightView.scene.thirdPerson = !flightView.scene.thirdPerson
        onToggleTrajectory: flightView.scene.trajectory = !flightView.scene.trajectory
        onToggleHorizonLock: flightView.hud.pitchLocked = !flightView.hud.pitchLocked
        onOpenUpdate: updateDialog.open = true
        onPaletteRequested: commandPalette.open ? commandPalette.close() : commandPalette.show()
        onLinkRequested: win.openLinkSetup()
        onGnssRequested: win.openSetup("RTK / GPS INJECT")
        battOpen: batteryPanel.open
        onBattRequested: batteryPanel.open = !batteryPanel.open
        onEkfRequested: {
            if (header.currentTab === 0 && flightView.lensOpen && flightView.lensTab === "ekf") {
                flightView.closeLens()
            } else {
                header.currentTab = 0
                flightView.openLens("ekf")
            }
        }
    }

    // The BATT menu, anchored directly under the Dynamic Island's BATT chip
    BatteryPanel {
        id: batteryPanel
        objectName: "batteryPanel"
        z: 25
        x: Math.max(8, Math.min(parent.width - width - 8, header.battX - 12))
        y: Theme.chromeTop + 4
        onCloseRequested: open = false
        onThresholdsRequested: {
            open = false
            header.currentTab = 0
            flightView.openLens("options")
        }
    }

    // Bottom Tactical Action Dock (floating pill over Flight Data; clean bar on other tabs)
    CommandBar {
        id: commandBar
        floating: header.currentTab === 0
        x: 0
        y: parent.height - Theme.cmdBarH
        width: parent.width
        height: Theme.cmdBarH
        z: 20
        onConfirmRequested: (action) => confirmSlider.show(action)
        onArmRequested: armDialog.show(Vehicle.armed,
                                       !Vehicle.groundSpeedOnly && ((Vehicle.homeSet && Vehicle.altRel > 2) || Vehicle.groundspeed > 1.5 || Vehicle.airspeed > 1.5),
                                       Vehicle.preArm === 1)
    }

    // Floating LOG REPLAY scrubber pod centred above the Tactical Action Dock
    ReplayTimeline {
        objectName: "replayTimeline"
        visible: Replay.loaded
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.cmdBarH + 10
        z: 50
    }

    // Slide-to-confirm for TAKEOFF, RESTART, and LAND, centred directly over the dock
    ConfirmSlider {
        id: confirmSlider
        objectName: "confirmSlider"
        x: Math.round(Theme.clamp(12, commandBar.commandCenterX - width / 2, parent.width - width - 12))
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.cmdBarH + 10
        z: 60
    }

    // Global Command Palette (Ctrl+K)
    CommandPalette {
        id: commandPalette
        objectName: "commandPalette"
        z: 92
        onOpenTab: (i) => header.openTab(i)
        onOpenSetup: (pageName) => win.openSetup(pageName)
        onOpenLens: (tabKey) => { header.currentTab = 0; flightView.openLens(tabKey) }
        onToggleTheme: { Theme.light = !Theme.light; flightView.scene.lightTheme = Theme.light }
        onToggleBattery: batteryPanel.open = !batteryPanel.open
        onToggleCamera: flightView.scene.thirdPerson = !flightView.scene.thirdPerson
        onToggleSchematic: flightView.scene.schematic = !flightView.scene.schematic
        onToggleHorizonLock: flightView.hud.pitchLocked = !flightView.hud.pitchLocked
        onToggleTrajectory: flightView.scene.trajectory = !flightView.scene.trajectory
        onConfirmAction: (action) => confirmSlider.show(action)
        onArmRequested: armDialog.show(Vehicle.armed,
                                       !Vehicle.groundSpeedOnly && ((Vehicle.homeSet && Vehicle.altRel > 2) || Vehicle.groundspeed > 1.5 || Vehicle.airspeed > 1.5),
                                       Vehicle.preArm === 1)
        onClearTrail: { Gcs.clearTrails(); flightView.scene.clearTrail() }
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
