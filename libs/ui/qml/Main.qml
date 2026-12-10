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
    // A phone or tablet has its screen, whatever its size: no least window, no frame to drop
    minimumWidth: Theme.mobile ? 0 : 1100
    minimumHeight: Theme.mobile ? 0 : 700
    visible: true
    flags: Theme.mobile ? Qt.Window : Qt.Window | Qt.FramelessWindowHint
    color: Theme.bg
    title: "CORV GCS v" + Gcs.version

    Component.onCompleted: {
        // SYS CONFIG -> APPLICATION -> UI SCALE (uiScale) and TEXT SIZE (uiTextScale), which also
        // set them when changed. A phone (short side under 500 points) starts smaller: the screen's
        // size, since on Android the window still has its declared size here
        Theme.defaultUiScale = Theme.mobile && Math.min(Screen.width, Screen.height) < 500 ? "0.85" : "1"
        Theme.uiScale = Theme.uiScaleOf(SysConfig.value("uiScale", Theme.defaultUiScale))
        Theme.textScale = Theme.textScaleOf(SysConfig.value("uiTextScale", Theme.defaultTextScale))
    }

    // The whole interface at UI SCALE: laid out at the window's size divided by it, then drawn
    // scaled to the window. Theme.winW / winH are that logical size, what every layout sees.
    Item {
        id: ui
        width: win.width / Theme.uiScale
        height: win.height / Theme.uiScale
        scale: Theme.uiScale
        transformOrigin: Item.TopLeft
        onWidthChanged: Theme.winW = width
        onHeightChanged: Theme.winH = height
        Component.onCompleted: { Theme.winW = width; Theme.winH = height; fitOverlay() }

        // The popups (lists of the selects, tooltips) live in the window's overlay, outside this
        // item: the same scale and logical size for it. The window sizes the overlay to itself
        // on every resize, so the size is put back after it.
        readonly property Item overlayItem: Overlay.overlay
        function fitOverlay() {
            const o = overlayItem
            if (!o) return
            o.transformOrigin = Item.TopLeft
            o.scale = Theme.uiScale
            if (Math.abs(o.width - width) > 0.5) o.width = width
            if (Math.abs(o.height - height) > 0.5) o.height = height
        }
        Connections {
            target: ui.overlayItem
            function onWidthChanged() { ui.fitOverlay() }
            function onHeightChanged() { ui.fitOverlay() }
        }
        Connections {
            target: Theme
            function onUiScaleChanged() { ui.fitOverlay() }
        }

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
            mapView: flightView.swapped
            onToggleMapView: flightView.swapped = !flightView.swapped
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
                windowHeight: ui.height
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
            onBattRequested: {
                flightView.sidebarOpen = !(header.currentTab === 0 && flightView.sidebarOpen)
                header.currentTab = 0
            }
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
            visible: !Theme.mobile
            window: win
            width: parent.width
            z: 100
        }

        // Frameless window resize edges (none on a phone or tablet)
        MouseArea { z: 101; enabled: !Theme.mobile; anchors.right: parent.right; anchors.bottom: parent.bottom; width: 8; height: 8; cursorShape: Qt.SizeFDiagCursor; onPressed: win.startSystemResize(Qt.RightEdge | Qt.BottomEdge) }
        MouseArea { z: 101; enabled: !Theme.mobile; anchors.right: parent.right; y: 36; width: 3; height: parent.height - 44; cursorShape: Qt.SizeHorCursor; onPressed: win.startSystemResize(Qt.RightEdge) }
        MouseArea { z: 101; enabled: !Theme.mobile; anchors.left: parent.left; y: 36; width: 3; height: parent.height - 44; cursorShape: Qt.SizeHorCursor; onPressed: win.startSystemResize(Qt.LeftEdge) }
        MouseArea { z: 101; enabled: !Theme.mobile; anchors.bottom: parent.bottom; x: 8; width: parent.width - 16; height: 3; cursorShape: Qt.SizeVerCursor; onPressed: win.startSystemResize(Qt.BottomEdge) }
    }
}
