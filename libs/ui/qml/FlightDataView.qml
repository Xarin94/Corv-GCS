// FLIGHT DATA screen — Spatial Cockpit (Zero-Chrome Full-Bleed):
//   - 100% full-bleed 3D / FPV / 2D Map canvas extending behind all floating islands
//   - 3 Focus Density modes (Zen · Ops · Eng) controlled from the top-right pill or Ctrl+K
//   - Bottom-left: floating 2D Map PiP + Rotor Load / Gimbal / Camera Marks
//   - Bottom-right: Direct-Manipulation Essential KPI Pod (click Speed for cruise speed,
//     click Altitude to cycle MSL/HAE/Home/AGL) + labeled horizontal View Tools pill
//   - Left: Unified Engineering & GCS Lens (Options · EKF · Sensors · FFT · ADS-B · LTE)
//     replacing the four rotated vertical edge tabs.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui
import Corv.Gpu

Item {
    id: view
    property alias scene: scene
    property alias hud: hud
    property bool sidebarOpen: false
    property bool lensOpen: false
    property string lensTab: "options"    // "options" | "ekf" | "sensors" | "fft" | "traffic" | "lte"
    property bool speedEditorOpen: false
    /// Where the instruments beside the mini-map end (ROTOR LOAD, gimbal), 0 without any
    readonly property real floatRight: rotorFloat.visible ? rotorFloat.x + rotorFloat.width : 0
    property bool loaded: false
    property bool swapped: false
    property bool zoneBlink: false
    property bool collisionBlink: true
    property real windowHeight: 900
    property real windowTop: 0

    readonly property var colAlert: Vehicle.collisionAlert
    readonly property bool collisionActive: !!colAlert.active && !Replay.loaded
    readonly property bool compactKpi: width < 1340
    readonly property bool canCommand: Vehicle.connected && !Replay.loaded && !Vehicle.receiveOnly
    readonly property bool hasMission: (Vehicle.connected || Replay.loaded) && Vehicle.missionCount > 0
    readonly property bool navActive: Vehicle.hasNav && Vehicle.wpDist > 0
        && ["AUTO", "GUIDED", "RTL", "SMART_RTL", "QRTL", "AUTO_RTL"].indexOf(Vehicle.flightMode) >= 0

    Timer {
        interval: 400
        repeat: true
        running: GeoZones.overHeight
        onTriggered: view.zoneBlink = !view.zoneBlink
        onRunningChanged: if (!running) view.zoneBlink = false
    }
    Timer {
        interval: 380
        repeat: true
        running: view.collisionActive
        onTriggered: view.collisionBlink = !view.collisionBlink
        onRunningChanged: if (!running) view.collisionBlink = true
    }

    // Unified Engineering & GCS Lens state orchestration (keeps Ekf/Sensors/Fft controllers in sync)
    property bool _syncingLens: false
    function openLens(tab) {
        if (_syncingLens) return
        _syncingLens = true
        lensTab = tab
        lensOpen = true
        sidebarOpen = (tab === "options")
        Ekf.enabled = (tab === "ekf")
        Sensors.enabled = (tab === "sensors")
        Fft.enabled = (tab === "fft")
        _syncingLens = false
    }
    function closeLens() {
        if (_syncingLens) return
        _syncingLens = true
        lensOpen = false
        sidebarOpen = false
        Ekf.enabled = false
        Sensors.enabled = false
        Fft.enabled = false
        _syncingLens = false
    }

    onSidebarOpenChanged: {
        if (_syncingLens) return
        if (sidebarOpen) openLens("options")
        else if (lensTab === "options" && lensOpen) closeLens()
    }
    Connections {
        target: Ekf
        function onEnabledChanged() {
            if (view._syncingLens) return
            if (Ekf.enabled) view.openLens("ekf")
            else if (view.lensTab === "ekf" && view.lensOpen) view.closeLens()
        }
    }
    Connections {
        target: Sensors
        function onEnabledChanged() {
            if (view._syncingLens) return
            if (Sensors.enabled) view.openLens("sensors")
            else if (view.lensTab === "sensors" && view.lensOpen) view.closeLens()
        }
    }
    Connections {
        target: Fft
        function onEnabledChanged() {
            if (view._syncingLens) return
            if (Fft.enabled) view.openLens("fft")
            else if (view.lensTab === "fft" && view.lensOpen) view.closeLens()
        }
    }

    readonly property real leftDrawerW: lensOpen ? (lensPanel.width + 16) : 0
    onVisibleChanged: { Ekf.shown = visible; Sensors.shown = visible; Fft.shown = visible }
    Component.onCompleted: {
        Ekf.shown = visible; Sensors.shown = visible; Fft.shown = visible
    }

    function hudLookMatrix(yaw, pitch, w, h, fovDeg) {
        if (yaw === 0 && pitch === 0) return Qt.matrix4x4()
        const f = (h / 2) / Math.tan((fovDeg || 60) * Math.PI / 360)
        const ay = -yaw, ax = pitch
        const cy = Math.cos(ay), sy = Math.sin(ay), cx = Math.cos(ax), sx = Math.sin(ax)
        const toCentre = Qt.matrix4x4(1, 0, 0, w / 2, 0, 1, 0, h / 2, 0, 0, 1, 0, 0, 0, 0, 1)
        const persp = Qt.matrix4x4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, -1 / f, 1)
        const push = Qt.matrix4x4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, f, 0, 0, 0, 1)
        const rotX = Qt.matrix4x4(1, 0, 0, 0, 0, cx, -sx, 0, 0, sx, cx, 0, 0, 0, 0, 1)
        const rotY = Qt.matrix4x4(cy, 0, sy, 0, 0, 1, 0, 0, -sy, 0, cy, 0, 0, 0, 0, 1)
        const pull = Qt.matrix4x4(1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, -f, 0, 0, 0, 1)
        const fromCentre = Qt.matrix4x4(1, 0, 0, -w / 2, 0, 1, 0, -h / 2, 0, 0, 1, 0, 0, 0, 0, 1)
        const m = toCentre.times(persp).times(push).times(rotX).times(rotY).times(pull).times(fromCentre)
        return Qt.matrix4x4(m.m11, m.m12, m.m13, m.m14, m.m21, m.m22, m.m23, m.m24, 0, 0, 0, 0, m.m41, m.m42, m.m43, m.m44)
    }

    Shortcut { sequence: "T"; enabled: view.visible; onActivated: hud.pitchLocked = !hud.pitchLocked }
    Shortcut { sequence: "P"; enabled: view.visible; onActivated: scene.trajectory = !scene.trajectory }
    Shortcut { sequence: "M"; enabled: view.visible; onActivated: scene.schematic = !scene.schematic }
    Shortcut { sequence: "C"; enabled: view.visible; onActivated: scene.thirdPerson = !scene.thirdPerson }

    function fmtDist(m) {
        if (!isFinite(m)) return "--"
        return Math.abs(m) >= 1000 ? (m / 1000).toFixed(m >= 10000 ? 1 : 2) + " km" : Math.round(m) + " m"
    }
    function fmtTime(s) {
        if (!isFinite(s) || s > 359999) return "--"
        const t = Math.round(s), h = Math.floor(t / 3600), m = Math.floor(t / 60) % 60
        return (h > 0 ? h + ":" + String(m).padStart(2, "0") : String(m)) + ":" + String(t % 60).padStart(2, "0")
    }
    function relBearing(b) { return isFinite(b) ? b - Vehicle.headingDeg : NaN }

    // ── FULL-BLEED 3D / FPV / 2D MAP CANVAS ──
    Item {
        id: flight
        anchors.fill: parent
        clip: true

        readonly property bool smallHovered: view.swapped ? sceneHover.hovered : mapHover.hovered
        readonly property real restMiniW: view.lensOpen ? Math.min(220, Theme.minimapW) : (view.width < 1300 ? 226 : 284)
        readonly property real restMiniH: Math.round(restMiniW * 0.66)
        readonly property real hoverW: Math.min(360, Math.round(restMiniW * 1.24))
        readonly property real hoverH: Math.round(hoverW * 0.66)
        readonly property bool showMiniFrame: true

        // PiP Corner Frame (bottom-left, glides clear when Engineering Lens opens, hides in Zen mode)
        Rectangle {
            id: miniFrame
            visible: flight.showMiniFrame
            x: view.leftDrawerW + 14
            width: flight.smallHovered ? flight.hoverW : flight.restMiniW
            height: flight.smallHovered ? flight.hoverH : flight.restMiniH
            readonly property bool clearsDock: (x + width) > (flight.width / 2 - 300)
            y: flight.height - (clearsDock ? Theme.cmdBarH + 10 : 14) - height
            z: 5
            radius: Theme.radiusLg
            color: "#0B0D0F"
            Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            Behavior on y { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
            Behavior on height { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        }

        SceneItem {
            id: scene
            objectName: "scene"
            x: view.swapped ? miniFrame.x + 2 : 0
            y: view.swapped ? miniFrame.y + 2 : 0
            width: view.swapped ? miniFrame.width - 4 : flight.width
            height: view.swapped ? miniFrame.height - 4 : flight.height
            z: view.swapped ? 6 : 0
            fovDeg: hud.fovDeg
            terrainRadius: SysConfig.terrainRadius
            satelliteRadius: SysConfig.satelliteRadius
            smoothing: SysConfig.smoothingTau
            brightness: SysConfig.mapBrightness
            quality: SysConfig.renderQuality
            videoMode: Fpv.mode
            horizonLock: hud.pitchLocked
            lookKeys: !view.swapped && Fpv.mode === 0
            readonly property bool locating: !view.swapped && Fpv.mode > 0 && CamGeo.enabled
            onClicked: (x, y) => {
                if (view.swapped) view.swapped = false
                else if (Target.picking) {
                    const hit = scene.pickGround(x, y)
                    if (hit.ok) {
                        Target.setCoords(hit.lat, hit.lon)
                        Gcs.notify("Target set: " + hit.lat.toFixed(5) + ", " + hit.lon.toFixed(5))
                    } else {
                        Gcs.notify("Click on the terrain to place the target", "warning")
                    }
                } else if (locating) CamGeo.locateView(x, y, width, height)
            }
            HoverHandler {
                id: sceneHover
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
                cursorShape: view.swapped ? Qt.PointingHandCursor : (Target.picking || scene.locating ? Qt.CrossCursor : Qt.ArrowCursor)
            }
            property bool arOwnsTrajectory: false
            Connections {
                target: Fpv
                function onChanged() {
                    if (Fpv.mode === 2 && !scene.trajectory) {
                        scene.arOwnsTrajectory = true
                        scene.trajectory = true
                    } else if (Fpv.mode !== 2 && scene.arOwnsTrajectory) {
                        scene.trajectory = false
                        scene.arOwnsTrajectory = false
                    }
                }
            }
            property bool restored: false
            Component.onCompleted: {
                let v = {}
                try { v = JSON.parse(Gcs.setting("view-state", "{}")) || {} } catch (e) { }
                if (v.satellite !== undefined) schematic = !v.satellite
                if (v.thirdPerson !== undefined) thirdPerson = !!v.thirdPerson
                if (v.trajectory !== undefined) trajectory = !!v.trajectory
                if (v.lightTheme !== undefined) {
                    lightTheme = !!v.lightTheme
                    Theme.light = lightTheme
                }
                if (v.horizonLock !== undefined) hud.pitchLocked = !!v.horizonLock
                restored = true
            }
            function saveView() {
                if (!restored) return
                Gcs.setSetting("view-state", JSON.stringify({ satellite: !schematic, thirdPerson: thirdPerson,
                                                              horizonLock: hud.pitchLocked, trajectory: trajectory && !arOwnsTrajectory, lightTheme: lightTheme }))
            }
            onSettingsChanged: saveView()
            Connections { target: hud; function onPitchLockedChanged() { scene.saveView() } }
        }

        MapItem {
            id: miniMap
            visible: view.swapped || flight.showMiniFrame
            x: view.swapped ? 0 : miniFrame.x + 2
            y: view.swapped ? 0 : miniFrame.y + 2
            width: view.swapped ? flight.width : miniFrame.width - 4
            height: view.swapped ? flight.height : miniFrame.height - 4
            z: view.swapped ? 0 : 6
            objectName: "miniMap"
            panEnabled: view.swapped
            onClicked: if (!view.swapped) view.swapped = true
            HoverHandler {
                id: mapHover
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
                cursorShape: view.swapped ? Qt.ArrowCursor : Qt.PointingHandCursor
            }
        }

        // PiP label chip
        Rectangle {
            visible: flight.showMiniFrame
            x: miniFrame.x + 8
            y: miniFrame.y + 8
            z: 8
            width: pipRow.implicitWidth + 14
            height: 22
            radius: Theme.radiusPill
            color: Theme.glassIslandStrong
            border.color: Theme.borderIsland
            border.width: 1
            Row {
                id: pipRow
                anchors.centerIn: parent
                spacing: 5
                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10; height: 10; viewBox: 16
                    parts: [{ d: "M10 2h4v4M14 2L9.5 6.5M6 14H2v-4M2 14l4.5-4.5", stroke: 1.7, cap: "round", join: "round" }]
                    color: Theme.textMuted
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: view.swapped ? qsTr("3D View") : qsTr("2D Map")
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
            }
        }

        // Map zoom controls
        Row {
            id: mapZoom
            objectName: "mapZoom"
            readonly property real btnSize: view.swapped ? 32 : 26
            visible: flight.showMiniFrame
            opacity: view.swapped || mapHover.hovered || mzStripHover.hovered ? 1.0 : 0.85
            Behavior on opacity { NumberAnimation { duration: 140 } }
            x: view.swapped ? miniFrame.x + miniFrame.width + 10 : miniFrame.x + 8
            y: view.swapped ? miniFrame.y + miniFrame.height - mapZoom.btnSize : miniFrame.y + miniFrame.height - mapZoom.btnSize - 8
            z: 9
            spacing: 4
            HoverHandler { id: mzStripHover }
            Repeater {
                model: ["−", "+", "◎"]
                delegate: Rectangle {
                    id: mz
                    required property string modelData
                    required property int index
                    readonly property bool usable: index < 2 || !miniMap.follow
                    visible: index < 2 || view.swapped
                    width: mapZoom.btnSize
                    height: mapZoom.btnSize
                    radius: Theme.radiusPill
                    opacity: usable ? 1 : 0.38
                    color: mzHover.hovered && usable ? Theme.toggleBgHover : Theme.glassIslandStrong
                    border.color: mzHover.hovered && usable ? Theme.borderHover : Theme.borderIsland
                    border.width: 1
                    Text {
                        anchors.centerIn: parent
                        text: mz.modelData
                        color: Theme.textMain
                        font.family: Theme.fontUi
                        font.pixelSize: Math.round(mapZoom.btnSize * 0.56)
                        font.weight: Font.DemiBold
                    }
                    HoverHandler { id: mzHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler {
                        gesturePolicy: TapHandler.ReleaseWithinBounds
                        onTapped: {
                            if (mz.index === 0) miniMap.zoomOut()
                            else if (mz.index === 1) miniMap.zoomIn()
                            else miniMap.recentre()
                        }
                    }
                    ToolTip.visible: mzHover.hovered && mz.index === 2
                    ToolTip.text: qsTr("Centre on the vehicle")
                    ToolTip.delay: 500
                }
            }
        }

        // PiP border bezel
        Rectangle {
            visible: flight.showMiniFrame
            x: miniFrame.x; y: miniFrame.y
            width: miniFrame.width; height: miniFrame.height
            z: 7
            radius: Theme.radiusLg
            color: "transparent"
            border.color: flight.smallHovered ? Theme.borderHover : Theme.borderIsland
            border.width: 1
        }

        // ROTOR LOAD / FLAPS / GIMBAL floating cleanly beside the mini-map
        Row {
            id: rotorFloat
            objectName: "rotorFloat"
            visible: rotor.shown || gimbal.shown
            x: miniFrame.x + miniFrame.width + 14 + (view.swapped ? mapZoom.width + 10 : 0)
            y: miniFrame.y + miniFrame.height - height
            z: 7
            spacing: 16
            Column {
                visible: rotor.flapShown
                anchors.bottom: parent.bottom
                spacing: 2
                OutlinedText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("FLAPS")
                    color: Theme.hudTextLbl
                    font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                FlapIndicatorItem {
                    width: 200
                    height: Math.round(width * 0.44)
                    percent: rotor.flapPercent
                }
            }
            RotorLoadItem {
                id: rotor
                objectName: "rotorLoad"
                anchors.bottom: parent.bottom
                width: sail ? 280 : heli ? 230 : power ? 120 : 160
                height: 140
                visible: shown
            }
            GimbalItem {
                id: gimbal
                objectName: "gimbal"
                anchors.bottom: parent.bottom
                width: 164
                height: 162
                visible: shown
            }
        }

        // CAMERA GEOLOCATION marks over FPV stream
        Item {
            id: camMarksOverlay
            objectName: "camMarksOverlay"
            x: scene.x; y: scene.y; width: scene.width; height: scene.height
            z: 1.5
            visible: Fpv.mode > 0 && !view.swapped && CamGeo.overlay.length > 0
            Repeater {
                model: CamGeo.overlay
                delegate: Item {
                    id: cm
                    required property var modelData
                    readonly property point p: CamGeo.frameToView(modelData.u, modelData.v, camMarksOverlay.width, camMarksOverlay.height)
                    readonly property color c: modelData.selected ? Theme.accentBlue : Theme.modeManual
                    x: p.x; y: p.y
                    Rectangle { x: -10; y: -10; width: 20; height: 20; radius: 10; color: "transparent"; border.color: Qt.rgba(0, 0, 0, 0.8); border.width: 4 }
                    Rectangle { x: -10; y: -10; width: 20; height: 20; radius: 10; color: "transparent"; border.color: cm.c; border.width: 2 }
                    Repeater {
                        model: [[-16, -0.75, 7, 1.5], [9, -0.75, 7, 1.5], [-0.75, -16, 1.5, 7], [-0.75, 9, 1.5, 7]]
                        delegate: Rectangle {
                            required property var modelData
                            x: modelData[0]; y: modelData[1]; width: modelData[2]; height: modelData[3]
                            color: cm.c
                        }
                    }
                    Rectangle {
                        x: 12; y: -24
                        width: cmLbl.implicitWidth + 10; height: 18; radius: Theme.radiusXs
                        color: Qt.rgba(9 / 255, 11 / 255, 16 / 255, 0.86)
                        border.color: Qt.rgba(cm.c.r, cm.c.g, cm.c.b, 0.5); border.width: 1
                        Text { id: cmLbl; anchors.centerIn: parent; text: cm.modelData.label; color: cm.c; font.family: Theme.fontData; font.pixelSize: 11; font.bold: true }
                    }
                }
            }
        }

        // Conformal Basic-T HUD (100% full-bleed geometry, topInset clears Dynamic Flight Island!)
        HudItem {
            id: hud
            anchors.fill: parent
            z: 1
            visible: !scene.thirdPerson || Fpv.mode > 0
            topInset: Theme.chromeTop + 4
            leftInset: Math.max(24, view.leftDrawerW + 14)
            rightInset: 24
            bottomLeft: camMarksPanel.visible ? camMarksPanel.x + camMarksPanel.width
                      : rotorFloat.visible ? rotorFloat.x + rotorFloat.width
                      : flight.showMiniFrame ? miniFrame.x + miniFrame.width + (view.swapped ? mapZoom.width + 10 : 0)
                      : 20
            bottomInset: Theme.cmdBarH + 14 + flight.stripLift + (lidarStrip.visible ? 40 : 0) + (rosStrip.visible ? 40 : 0) + (sarStrip.visible ? 40 : 0)
            tapesEnabled: UiPrefs.showTapes
            maxAgl: GeoZones.maxAgl
            maxFirm: GeoZones.maxFirm
            missionSpeed: Plan.missionSpeed
            altReference: AltRef.mode
            onEllipsoid: AltRef.onEllipsoid
            targetActive: Target.active
            targetLat: Target.lat
            targetLon: Target.lon
            messagesLeft: view.leftDrawerW + 16
            messagesBottom: (flight.showMiniFrame ? miniFrame.height + 28 : Theme.cmdBarH + 20)
            smoothing: SysConfig.smoothingTau
            lightScene: scene.schematic && scene.lightTheme
            readonly property real lookAngle: Math.acos(Math.max(-1, Math.min(1, Math.cos(scene.lookYaw) * Math.cos(scene.lookPitch))))
            opacity: 1 - Math.max(0, Math.min(1, (lookAngle - 55 * Math.PI / 180) / (25 * Math.PI / 180)))
            transform: Matrix4x4 { matrix: view.hudLookMatrix(scene.lookYaw, scene.lookPitch, hud.width, hud.height, hud.fovDeg) }
        }

        // Top-left Crew Alerting System (CAS / WCA) stack, cleanly below top floating pills
        Flickable {
            id: casScroll
            z: 4
            x: view.leftDrawerW + 14
            y: Theme.chromeTop + 10
            width: Theme.annunW
            height: Math.min(casCol.implicitHeight, Math.max(96, (flight.showMiniFrame ? miniFrame.y : view.height - 80) - y - 12))
            contentWidth: width
            contentHeight: casCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

            Column {
                id: casCol
                width: parent.width
                spacing: 6
                AnnunciatorColumn { id: annunCol; width: Theme.annunW; height: implicitHeight }
                ZoneAnnunciators { width: Theme.annunW }
            }
        }

        // CAMERA GEOLOCATION marks panel
        Rectangle {
            id: camMarksPanel
            objectName: "camMarksPanel"
            visible: CamGeo.count > 0 && !Replay.loaded
            readonly property real rowH: Theme.fsSm + 12
            x: rotorFloat.visible ? rotorFloat.x + rotorFloat.width + 12
                                  : (flight.showMiniFrame ? miniFrame.x + miniFrame.width + 12 + (view.swapped ? mapZoom.btnSize + 10 : 0) : 14)
            z: 7
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.cmdBarH + 14
            width: Math.min(flight.width - x - kpiPod.width - 36, 380)
            height: cmCol.implicitHeight + 18
            radius: Theme.radiusLg
            color: Theme.glassIslandStrong
            border.color: Theme.borderIsland
            border.width: 1
            Column {
                id: cmCol
                x: 12; y: 9; width: camMarksPanel.width - 24; spacing: 5
                Item {
                    width: parent.width; height: 18
                    Text { anchors.verticalCenter: parent.verticalCenter; text: Theme.tr("Camera Marks") + "  " + CamGeo.count; color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold }
                    Text {
                        anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                        text: Theme.tr("Clear"); color: cmClearHover.hovered ? Theme.statusRed : Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.DemiBold
                        HoverHandler { id: cmClearHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: CamGeo.clear() }
                    }
                }
                ListView {
                    id: cmList
                    objectName: "camMarksList"
                    width: parent.width; height: Math.min(count, 4) * camMarksPanel.rowH; clip: true
                    boundsBehavior: Flickable.StopAtBounds; model: CamGeo.marks
                    delegate: Rectangle {
                        id: mr
                        required property var modelData
                        readonly property bool sel: modelData.id === CamGeo.selectedId
                        width: cmList.width; height: camMarksPanel.rowH; radius: Theme.radiusXs
                        color: sel ? Theme.accentA(0.16) : mrHover.hovered ? Theme.veil(0.05) : "transparent"
                        HoverHandler { id: mrHover }
                        TapHandler { onTapped: CamGeo.select(mr.sel ? 0 : mr.modelData.id) }
                        Row {
                            x: 6; anchors.verticalCenter: parent.verticalCenter; spacing: 8
                            Text { width: 28; text: mr.modelData.label; color: mr.sel ? Theme.accentBlue : Theme.modeManual; font.family: Theme.fontData; font.pixelSize: 11; font.bold: true }
                            Text {
                                text: mr.modelData.latText + "  " + mr.modelData.lonText
                                color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 11
                                HoverTip { text: mr.modelData.timeText + " · " + mr.modelData.rangeText + " · " + mr.modelData.alt.toFixed(0) + " m AMSL" }
                            }
                            Text {
                                text: mr.modelData.errorText + (mr.modelData.ground === "flat" ? " ▱" : "")
                                color: mr.modelData.error >= 0 && mr.modelData.error <= 25 ? Theme.textMuted : Theme.accentOrange
                                font.family: Theme.fontData; font.pixelSize: 10; anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        Row {
                            anchors.right: parent.right; anchors.rightMargin: 4; anchors.verticalCenter: parent.verticalCenter; spacing: 4
                            Repeater {
                                model: [["⌖", "Set as GCS target", Theme.accentOrange], ["⧉", "Copy coordinates", Theme.accentBlue], ["✕", "Delete", Theme.statusRed]]
                                delegate: Text {
                                    id: mb
                                    required property var modelData
                                    required property int index
                                    width: 20; horizontalAlignment: Text.AlignHCenter; text: modelData[0]
                                    color: mbHover.hovered ? modelData[2] : Theme.textDim; font.pixelSize: 12
                                    HoverHandler { id: mbHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler {
                                        onTapped: {
                                            const id = mr.modelData.id
                                            if (mb.index === 0) CamGeo.setAsTarget(id)
                                            else if (mb.index === 1) CamGeo.copy(id)
                                            else CamGeo.remove(id)
                                        }
                                    }
                                    ToolTip.visible: mbHover.hovered; ToolTip.text: Theme.tr(modelData[1]); ToolTip.delay: 500
                                }
                            }
                        }
                    }
                }
            }
        }

        // Center-top transient notifications: cleanly below Dynamic Island & HUD mode line
        readonly property real bannerBaseY: Math.max(Theme.chromeTop + 42, hud.visible ? hud.modeLineBottom + 12 : Theme.chromeTop + 42)

        ModeBanner {
            id: modeBanner
            muted: hud.visible
            z: 8
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY
        }

        Rectangle {
            id: fpvPill
            z: 9
            objectName: "fpvStatus"
            visible: Fpv.status.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY + (modeBanner.visible ? 42 : 0)
            width: fpvText.implicitWidth + 32
            height: 32
            radius: Theme.radiusPill
            color: Theme.glassIslandStrong
            border.color: Fpv.statusError ? Theme.redA(0.55) : Theme.borderAccentMid
            border.width: 1
            Text {
                id: fpvText
                anchors.centerIn: parent
                text: Theme.tr(Fpv.status)
                color: Fpv.statusError ? Theme.statusRed : Theme.textMain
                font.family: Theme.fontUi; font.pixelSize: 12; font.weight: Font.DemiBold
            }
        }

        Rectangle {
            id: zoneArm
            z: 8
            readonly property var a: GeoZones.armAlert
            visible: !!a.title
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY + (modeBanner.visible ? 42 : 0) + (fpvPill.visible ? 40 : 0)
            width: Math.max(zaTitle.implicitWidth, zaDetail.implicitWidth) + 40
            height: zaCol.implicitHeight + 18
            radius: Theme.radiusLg
            color: a.level === "warn" ? Qt.rgba(0.45, 0.05, 0.06, 0.94) : Qt.rgba(0.38, 0.24, 0.02, 0.94)
            border.color: a.level === "warn" ? Theme.accentRed : Theme.accentOrange
            border.width: 1
            Column {
                id: zaCol
                anchors.centerIn: parent; spacing: 3
                Text { id: zaTitle; anchors.horizontalCenter: parent.horizontalCenter; text: Theme.tr(zoneArm.a.title || ""); color: "#FFFFFF"; font.family: Theme.fontDisplay; font.pixelSize: Theme.fsMd; font.weight: Font.Bold }
                Text { id: zaDetail; anchors.horizontalCenter: parent.horizontalCenter; text: Theme.tr(zoneArm.a.detail || ""); color: "#E2E8F0"; font.family: Theme.fontUi; font.pixelSize: Theme.fsXs }
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: GeoZones.closeArmAlert() }
            HoverTip { text: "Click to close" }
        }

        // Flashing Red ADS-B Collision Alert Banner (public repo: callsign, other alt, ΔH, signed ΔV + approaching / − receding)
        Rectangle {
            id: collisionBanner
            objectName: "collisionAlertBanner"
            visible: view.collisionActive
            z: 14
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY + (modeBanner.visible ? 42 : 0) + (fpvPill.visible ? 40 : 0) + (zoneArm.visible ? zoneArm.height + 8 : 0)
            width: colAlertRow.implicitWidth + 30
            height: 48
            radius: Theme.radiusLg
            color: view.collisionBlink ? Qt.rgba(0.72, 0.06, 0.08, 0.96) : Qt.rgba(0.32, 0.04, 0.05, 0.92)
            border.width: 2
            border.color: view.collisionBlink ? "#FF4D4D" : "#B91C1C"
            Behavior on color { ColorAnimation { duration: 140 } }

            Row {
                id: colAlertRow
                anchors.centerIn: parent
                spacing: 14

                // Arrival direction arrow + flashing red warning icon
                Row {
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 8
                    SvgIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 18; height: 18
                        parts: [{ d: "M12 2.5 L18.5 18.5 L12 14.5 L5.5 18.5 Z", fill: true }]
                        color: view.collisionBlink ? "#FFFFFF" : "#FCA5A5"
                        rotation: view.collisionActive ? view.relBearing(view.colAlert.bearing) : 0
                    }
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text {
                            text: qsTr("TRAFFIC COLLISION") + "  ·  " + (view.colAlert.callsign || "---")
                            color: "#FFFFFF"
                            font.family: Theme.fontDisplay
                            font.pixelSize: 13
                            font.weight: Font.Bold
                            font.letterSpacing: 0.6
                        }
                        Text {
                            readonly property real dh: view.colAlert.deltaH || 0
                            readonly property real dv: view.colAlert.closingSpeed || 0
                            readonly property real altOther: view.colAlert.alt || 0
                            readonly property real distM: view.colAlert.dist || 0
                            text: "ALT " + Math.round(altOther) + " m   ·   ΔH "
                                  + (dh >= 0 ? "+" : "−") + Math.round(Math.abs(dh)) + " m   ·   ΔV "
                                  + (dv >= 0 ? "+" : "−") + Math.abs(dv).toFixed(1) + " m/s ("
                                  + (dv >= 0 ? qsTr("approaching") : qsTr("receding")) + ")   ·   "
                                  + view.fmtDist(distM)
                            color: "#FEE2E2"
                            font.family: Theme.fontData
                            font.pixelSize: 12
                            font.weight: Font.DemiBold
                            font.features: { "tnum": 1 }
                        }
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: view.openLens("traffic")
            }
            HoverTip { text: "ADS-B collision alert — click to open Traffic list" }
        }

        // LiDAR / ROS / SAR live strips (lifted cleanly above the floating Tactical Action Dock + Replay)
        readonly property real stripLift: Theme.cmdBarH + 8 + (Replay.loaded ? 56 : 0)
        SensorStrip {
            id: lidarStrip; z: 8; visible: Lidar.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: flight.stripLift
            title: "LIDAR"; state: Lidar.stripState; label: Lidar.stripLabel; count: Lidar.stripCount
            readonly property bool dji: Lidar.cfg.source === "dji" && !Lidar.demo
            buttons: [{ text: "CLEAR MAP", tip: "Clear the accumulated map" }, { text: "SAVE", tip: "Save the points of the map as .ply" }]
                     .concat(dji ? [{ text: Lidar.drawLabel, minWidth: 62, on: Lidar.cfg.drawAs !== "points", tip: "Draw as points, mesh, or both" }] : [])
            onClicked: (i) => i === 0 ? Lidar.clearMap() : i === 1 ? Lidar.saveMap() : Lidar.cycleDraw()
        }
        SensorStrip {
            id: rosStrip; z: 8; visible: Ros.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: flight.stripLift + (lidarStrip.visible ? 42 : 0)
            title: "ROS"; state: Ros.stripState; label: Ros.stripLabel; count: Ros.stripText
            buttons: [{ text: Ros.colorLabel, minWidth: 46, on: Ros.colorMode === "distance", rough: Ros.colorMode === "rough", tip: "Surface colour mode" },
                      { text: Ros.shown ? "VIEW ON" : "VIEW OFF", off: !Ros.shown, tip: "Show or hide surface" },
                      { text: "CLEAR", tip: "Clear averaged surface" }]
            onClicked: (i) => i === 0 ? Ros.cycleColor() : i === 1 ? Ros.toggleView() : Ros.clearSurface()
        }
        SensorStrip {
            id: sarStrip; objectName: "sarStrip"; z: 8; visible: Sar.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: flight.stripLift + (lidarStrip.visible ? 42 : 0) + (rosStrip.visible ? 42 : 0)
            title: "SAR"; state: Sar.stripState; label: Sar.stripLabel; count: Sar.stripCount
            buttons: [{ text: "RESET MAP", tip: "Reset search coverage" }]
            onClicked: Sar.resetMap()
        }

        // RELOADING MAP indicator pill
        Rectangle {
            z: 9; objectName: "reloadIndicator"
            readonly property var l: scene.load
            readonly property bool wanted: view.loaded && !Vehicle.relativeMode && l.covered === false && !l.hgtMissing
            property bool shown: false
            onWantedChanged: reloadTimer.restart()
            Timer { id: reloadTimer; interval: parent.wanted ? 250 : 500; onTriggered: parent.shown = parent.wanted }
            visible: shown
            anchors.centerIn: parent
            width: reloadText.implicitWidth + 44; height: 38; radius: Theme.radiusPill
            color: Theme.glassIslandStrong; border.color: Theme.borderIsland; border.width: 1
            Text { id: reloadText; anchors.centerIn: parent; text: qsTr("Reloading map..."); color: Theme.textMain; font.family: Theme.fontUi; font.pixelSize: 12; font.weight: Font.DemiBold }
        }
    }

    // ── BOTTOM-RIGHT: DIRECT-MANIPULATION ENRICHED KPI POD + LABELED VIEW TOOLS PILL ──
    Column {
        id: rightBottomCluster
        objectName: "telemetryRail"
        anchors.right: parent.right
        anchors.rightMargin: 14
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 12
        spacing: 8
        z: 12

        // Inline Cruise Speed Direct-Manipulation Popover (opens when clicking Speed KPI)
        Rectangle {
            id: speedPopover
            visible: view.speedEditorOpen && view.canCommand
            anchors.right: parent.right
            width: spdPopRow.implicitWidth + 24
            height: 44
            radius: Theme.radiusPill
            color: Theme.glassIslandStrong
            border.color: Theme.borderAccentMid
            border.width: 1

            function sendCruise() {
                const v = parseFloat(cruiseInput.text.replace(",", "."))
                if (!view.canCommand || !(v > 0)) return
                Gcs.setMissionSpeed(v)
                speedSent.restart()
                view.speedEditorOpen = false
            }
            Timer { id: speedSent; interval: 1500 }

            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

            Row {
                id: spdPopRow
                anchors.centerIn: parent
                spacing: 8

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Cruise Speed")
                    color: Theme.textMutedBright
                    font.family: Theme.fontUi; font.pixelSize: 12; font.weight: Font.DemiBold
                }
                TextField {
                    id: cruiseInput
                    anchors.verticalCenter: parent.verticalCenter
                    width: 54; height: 28
                    text: Plan.missionSpeed > 0 ? Plan.missionSpeed.toFixed(0) : "10"
                    selectByMouse: true
                    padding: 0
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    color: Theme.textMain
                    font.family: Theme.fontData; font.pixelSize: 13; font.weight: Font.Bold
                    validator: DoubleValidator { bottom: 0.5; top: 100; decimals: 1 }
                    onAccepted: speedPopover.sendCruise()
                    background: Rectangle {
                        radius: Theme.radiusSm; color: Theme.inputBg
                        border.width: 1; border.color: cruiseInput.activeFocus ? Theme.accentBlue : Theme.borderInput
                    }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "m/s"
                    color: Theme.textMuted; font.family: Theme.fontData; font.pixelSize: 11
                }
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 48; height: 28; radius: Theme.radiusPill
                    color: Theme.accentBlue
                    Text { anchors.centerIn: parent; text: qsTr("Set"); color: Theme.inkOnAccent; font.family: Theme.fontUi; font.pixelSize: 12; font.weight: Font.Bold }
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: speedPopover.sendCruise() }
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "✕"
                    color: Theme.textMuted; font.pixelSize: 12
                    MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: view.speedEditorOpen = false }
                }
            }
        }

        // Floating Horizontal Labeled View Controls Pill (no cryptic vertical icons!)
        Rectangle {
            id: viewToolsPill
            objectName: "viewTools"
            anchors.right: parent.right
            width: vtRow.implicitWidth + 10
            height: 34
            radius: Theme.radiusPill
            color: Theme.glassIsland
            border.color: Theme.borderIsland
            border.width: 1

            component ViewChip: Rectangle {
                id: vc
                property string label
                property bool active: false
                property color tone: Theme.accentBlue
                property string tip: ""
                property bool hasDot: false
                property color dotColor: Theme.accentOrange
                signal clicked()
                implicitWidth: vcRow.implicitWidth + 14
                height: 26
                radius: Theme.radiusPill
                color: active ? Qt.rgba(tone.r, tone.g, tone.b, 0.22) : (vm.containsMouse ? Theme.hoverWash : "transparent")
                border.width: active ? 1 : 0
                border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.65)
                Row {
                    id: vcRow
                    anchors.centerIn: parent
                    spacing: 5
                    Rectangle { visible: vc.hasDot; anchors.verticalCenter: parent.verticalCenter; width: 6; height: 6; radius: 3; color: vc.dotColor }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Theme.tr(vc.label)
                        color: vc.active ? vc.tone : (vm.containsMouse ? Theme.textMain : Theme.textMutedBright)
                        font.family: Theme.fontUi
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                }
                MouseArea { id: vm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: vc.clicked() }
                HoverTip { text: vc.tip }
            }

            Row {
                id: vtRow
                anchors.centerIn: parent
                spacing: 3

                ViewChip {
                    label: scene.thirdPerson ? "3P" : "1P"
                    active: scene.thirdPerson
                    tip: "Toggle 1st / 3rd person camera (C)"
                    onClicked: scene.thirdPerson = !scene.thirdPerson
                }
                ViewChip {
                    label: scene.schematic ? "Map" : "Sat"
                    active: scene.schematic
                    tip: "Satellite imagery / Synthetic isoline chart (M)"
                    onClicked: scene.schematic = !scene.schematic
                }
                ViewChip {
                    objectName: "btnFpv"
                    label: "FPV"
                    active: Fpv.active || Fpv.connecting
                    tone: Fpv.mode === 2 ? Theme.accentGreen : Theme.accentBlue
                    opacity: Fpv.connecting ? 0.6 : 1
                    tip: Fpv.tip
                    onClicked: Fpv.click()
                }
                ViewChip {
                    visible: UiPrefs.showViewTools || scene.trajectory
                    label: "Traj"
                    active: scene.trajectory
                    tip: "Predicted trajectory corridor (P)"
                    onClicked: scene.trajectory = !scene.trajectory
                }
                ViewChip {
                    visible: UiPrefs.showViewTools || hud.pitchLocked
                    label: "Lock"
                    active: hud.pitchLocked
                    tip: "Horizon-lock view — pitch always level (T)"
                    onClicked: hud.pitchLocked = !hud.pitchLocked
                }
                ViewChip {
                    label: "Lens"
                    active: view.lensOpen
                    hasDot: Vehicle.nearestTraffic.length > 0 && !view.lensOpen
                    dotColor: Theme.accentBlue
                    tip: "Open Engineering & GCS Lens (Options · EKF · Sensors · FFT · ADS-B · LTE)"
                    onClicked: view.lensOpen ? view.closeLens() : view.openLens(view.lensTab)
                }
                Text {
                    objectName: "fpsText"
                    visible: UiPrefs.showFps && !view.compactKpi
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: 4; rightPadding: 4
                    text: (scene.fps > 0 ? scene.fps.toFixed(0) : "--") + " fps"
                    color: Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: 10
                }
            }
        }

        // Enriched Direct-Manipulation KPI Pod (GS · IAS · V/S · ALT · AGL · G-Load/LiDAR · Home · WP · Time)
        Rectangle {
            id: kpiPod
            anchors.right: parent.right
            width: kpiRow.implicitWidth + 24
            height: 76
            radius: Theme.radiusXl
            color: Theme.glassIslandStrong
            border.color: Theme.borderIsland
            border.width: 1

            MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

            Row {
                id: kpiRow
                anchors.centerIn: parent
                spacing: view.compactKpi ? 12 : 16

                // 1. SPEED CELL (Primary GS/IAS + complementary speed & V/S; click to set cruise speed)
                Item {
                    id: spdKpi
                    width: spdCol.implicitWidth
                    height: 60
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property bool useAir: !Vehicle.groundSpeedOnly && Vehicle.vehicleTypeName === "Plane" && Vehicle.airspeed > 0.5
                    readonly property real val: useAir ? Vehicle.airspeed : Vehicle.groundspeed

                    Column {
                        id: spdCol
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Row {
                            spacing: 4
                            Text {
                                text: spdKpi.useAir ? qsTr("Airspeed") : qsTr("Ground")
                                color: spdHover.hovered && view.canCommand ? Theme.accentBlue : Theme.textMuted
                                font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.DemiBold
                            }
                            Text {
                                visible: view.canCommand && UiPrefs.showMissionSpeed
                                text: "✎"
                                color: Theme.accentBlue
                                font.pixelSize: 10
                            }
                        }
                        Row {
                            spacing: 3
                            Text {
                                id: spdNum
                                text: spdKpi.val.toFixed(1)
                                color: Theme.textMain
                                font.family: Theme.fontFlight; font.pixelSize: 21; font.weight: Font.Bold; font.features: { "tnum": 1 }
                            }
                            Text {
                                anchors.baseline: spdNum.baseline
                                text: "m/s"
                                color: Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 11
                            }
                        }
                        Row {
                            spacing: 6
                            Text {
                                visible: !Vehicle.groundSpeedOnly
                                text: spdKpi.useAir ? ("GS " + Vehicle.groundspeed.toFixed(1)) : ("IAS " + Vehicle.airspeed.toFixed(1))
                                color: Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                            Text {
                                text: "V/S " + (Vehicle.climb >= 0 ? "+" : "−") + Math.abs(Vehicle.climb).toFixed(1)
                                color: Theme.textMutedBright
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                        }
                    }
                    HoverHandler { id: spdHover; cursorShape: view.canCommand ? Qt.PointingHandCursor : Qt.ArrowCursor }
                    TapHandler { enabled: view.canCommand; onTapped: view.speedEditorOpen = !view.speedEditorOpen }
                    HoverTip {
                        text: (view.canCommand ? qsTr("Click to change cruise speed · ") : "")
                              + "GS " + Vehicle.groundspeed.toFixed(1) + " m/s · IAS " + Vehicle.airspeed.toFixed(1)
                              + " m/s · V/S " + (Vehicle.climb >= 0 ? "+" : "") + Vehicle.climb.toFixed(1)
                              + " m/s"
                    }
                }

                Rectangle { width: 1; height: 46; anchors.verticalCenter: parent.verticalCenter; color: Theme.borderSubtle }

                // 2. ALTITUDE & CLEARANCE CELL (Primary AltRef + AGL + G-Load / LiDAR; click to cycle AltRef)
                Item {
                    id: altKpi
                    width: altCol.implicitWidth
                    height: 60
                    anchors.verticalCenter: parent.verticalCenter
                    readonly property string aglTxt: isNaN(Vehicle.terrainAgl) ? "--" : String(Math.round(Vehicle.terrainAgl))
                    readonly property bool hasLidar: !isNaN(Vehicle.rangefinder) && Vehicle.rangefinder > 0
                    readonly property color gCol: Vehicle.gLoad >= -1 && Vehicle.gLoad <= 4 ? Theme.textMutedBright
                                                : Vehicle.gLoad >= -2 && Vehicle.gLoad <= 6 ? Theme.accentOrange : Theme.statusRed

                    Column {
                        id: altCol
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Row {
                            spacing: 5
                            Text {
                                text: Vehicle.relativeMode ? "REL" : (AltRef.tag + " ↻")
                                color: Vehicle.relativeMode ? Theme.textMuted : Theme.accentBlue
                                font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold
                            }
                            Text {
                                text: "· " + altKpi.aglTxt + " AGL"
                                color: GeoZones.overHeight ? (view.zoneBlink ? Theme.statusRed : Theme.accentOrange) : Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 11; font.features: { "tnum": 1 }
                            }
                        }
                        Row {
                            spacing: 3
                            Text {
                                id: altNum
                                text: String(Math.round(AltRef.value))
                                color: Theme.textMain
                                font.family: Theme.fontFlight; font.pixelSize: 21; font.weight: Font.Bold; font.features: { "tnum": 1 }
                            }
                            Text {
                                anchors.baseline: altNum.baseline
                                text: "m"
                                color: Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 11
                            }
                        }
                        Row {
                            spacing: 7
                            Text {
                                text: Vehicle.gLoad.toFixed(1) + " G"
                                color: altKpi.gCol
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                            Text {
                                visible: altKpi.hasLidar
                                text: "LiDAR " + Vehicle.rangefinder.toFixed(1) + "m"
                                color: Vehicle.rangefinder < 1 ? Theme.statusRed : Vehicle.rangefinder <= 10 ? Theme.accentOrange : Theme.textMutedBright
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                        }
                    }
                    HoverHandler { cursorShape: Vehicle.relativeMode ? Qt.ArrowCursor : Qt.PointingHandCursor }
                    TapHandler { enabled: !Vehicle.relativeMode; onTapped: AltRef.next() }
                    HoverTip { text: AltRef.tip + (altKpi.hasLidar ? " · LiDAR " + Vehicle.rangefinder.toFixed(2) + " m" : "") }
                }

                Rectangle { visible: !view.compactKpi; width: 1; height: 46; anchors.verticalCenter: parent.verticalCenter; color: Theme.borderSubtle }

                // 3. NAVIGATION · WAYPOINT · ATTITUDE · FLIGHT TIME
                Item {
                    visible: !view.compactKpi
                    width: navCol.implicitWidth
                    height: 60
                    anchors.verticalCenter: parent.verticalCenter

                    Column {
                        id: navCol
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 3

                        // Row 1: Home / Target bearing + distance
                        Row {
                            spacing: 6
                            SvgIcon {
                                visible: Vehicle.homeSet || Target.active
                                anchors.verticalCenter: parent.verticalCenter
                                width: 12; height: 12
                                parts: [{ d: "M12 2.5 L18 18.5 L12 14.5 L6 18.5 Z", fill: true }]
                                color: Target.active ? Theme.accentOrange : Theme.accentBlue
                                rotation: Target.active ? Target.relativeBearing : (Vehicle.homeSet ? view.relBearing(Vehicle.homeBearing) : 0)
                            }
                            Text {
                                objectName: "railTarget"
                                visible: Target.active
                                anchors.verticalCenter: parent.verticalCenter
                                text: "TGT " + view.fmtDist(Target.distance)
                                color: Theme.accentOrange
                                font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.Bold; font.features: { "tnum": 1 }
                            }
                            Text {
                                objectName: "railHome"
                                visible: !Target.active
                                anchors.verticalCenter: parent.verticalCenter
                                text: "HOME " + ((Vehicle.connected || Replay.loaded) && Vehicle.homeSet ? view.fmtDist(Vehicle.homeDistance) : "--")
                                color: Theme.textMain
                                font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.Bold; font.features: { "tnum": 1 }
                            }
                        }

                        // Row 2: Active Waypoint + ETA + XTK (or Heading + Pitch/Roll when idle/3P)
                        Row {
                            spacing: 6
                            Text {
                                visible: view.navActive
                                text: "WP " + view.fmtDist(Vehicle.wpDist)
                                      + (Vehicle.groundspeed > 0.5 ? (" · " + view.fmtTime(Vehicle.wpDist / Vehicle.groundspeed)) : "")
                                color: Theme.textMutedBright
                                font.family: Theme.fontData; font.pixelSize: 11; font.features: { "tnum": 1 }
                            }
                            Text {
                                visible: !view.navActive
                                text: "HDG " + (((Vehicle.headingDeg + 360) % 360)).toFixed(0).padStart(3, "0") + "°"
                                      + " · R " + Vehicle.rollDeg.toFixed(0) + "° P " + Vehicle.pitchDeg.toFixed(0) + "°"
                                color: Theme.textMutedBright
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                        }

                        // Row 3: Flight Timer + XTK or ADS-B count
                        Row {
                            spacing: 6
                            SvgIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 11; height: 11
                                parts: Icons.clock
                                color: Theme.textMuted
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: Vehicle.flightTime.startsWith("00:") ? Vehicle.flightTime.substring(3) : Vehicle.flightTime
                                color: Vehicle.armed ? Theme.textMain : Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 11; font.weight: Font.DemiBold; font.features: { "tnum": 1 }
                            }
                            Text {
                                visible: view.navActive
                                anchors.verticalCenter: parent.verticalCenter
                                text: "· XTK " + (Vehicle.xtrackError >= 0 ? "+" : "−") + Math.abs(Vehicle.xtrackError).toFixed(0) + "m"
                                color: Math.abs(Vehicle.xtrackError) > 50 ? Theme.accentOrange : Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: 10; font.features: { "tnum": 1 }
                            }
                            Text {
                                visible: !view.navActive && Vehicle.nearestTraffic.length > 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: "· " + Vehicle.nearestTraffic.length + " ADS-B"
                                color: view.collisionActive ? Theme.statusRed : Theme.accentBlue
                                font.family: Theme.fontData; font.pixelSize: 10; font.weight: Font.Bold
                            }
                        }
                    }

                    HoverTip {
                        text: (Vehicle.relativeMode ? "Relative mode" : (Vehicle.lat.toFixed(5) + ", " + Vehicle.lon.toFixed(5)))
                              + (view.navActive ? (" · WP " + view.fmtDist(Vehicle.wpDist) + " · XTK " + Vehicle.xtrackError.toFixed(1) + " m") : "")
                              + " · Roll " + Vehicle.rollDeg.toFixed(1) + "° · Pitch " + Vehicle.pitchDeg.toFixed(1) + "°"
                    }
                }
            }
        }
    }

    // ── LEFT: UNIFIED FLOATING ENGINEERING & GCS LENS ──
    // Replaces the 4 rotated vertical edge tabs (GCS OPTIONS, EKF STATUS, SENSORS, FFT)
    // plus hosts ADS-B Traffic and Cellular LTE in one crisp horizontally-tabbed frosted card!
    Rectangle {
        id: lensPanel
        objectName: "engineeringLens"
        x: view.lensOpen ? 12 : -(width + 24)
        y: Theme.chromeTop + 8
        width: Math.max(336, Theme.ekfBarW)
        height: view.height - Theme.chromeTop - 22
        radius: Theme.radiusXl
        color: Theme.glassIslandStrong
        border.color: Theme.borderIsland
        border.width: 1
        clip: true
        z: 15
        visible: x > -(width + 20)
        Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }

        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

        // Top horizontal segmented tab header + close button
        Item {
            id: lensHead
            width: parent.width
            height: 44

            Row {
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3

                Repeater {
                    model: [
                        { key: "options", label: "Options" },
                        { key: "ekf", label: "EKF" },
                        { key: "sensors", label: "Sensors" },
                        { key: "fft", label: "FFT" },
                        { key: "traffic", label: "ADS-B" },
                        { key: "lte", label: "LTE" }
                    ]
                    delegate: Rectangle {
                        id: lt
                        required property var modelData
                        readonly property bool active: view.lensTab === modelData.key
                        width: ltTxt.implicitWidth + 12
                        height: 26
                        radius: Theme.radiusPill
                        color: active ? Theme.accentBlue : (ltMouse.containsMouse ? Theme.hoverWash : "transparent")
                        Behavior on color { ColorAnimation { duration: 120 } }

                        Text {
                            id: ltTxt
                            anchors.centerIn: parent
                            text: Theme.tr(lt.modelData.label)
                            color: lt.active ? Theme.inkOnAccent : (ltMouse.containsMouse ? Theme.textMain : Theme.textMutedBright)
                            font.family: Theme.fontUi
                            font.pixelSize: 11
                            font.weight: Font.DemiBold
                        }

                        MouseArea {
                            id: ltMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: view.openLens(lt.modelData.key)
                        }
                    }
                }
            }

            Rectangle {
                anchors.right: parent.right
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                width: 26; height: 26; radius: 13
                color: lensCloseMouse.containsMouse ? Theme.hoverWash : "transparent"
                Text { anchors.centerIn: parent; text: "✕"; color: lensCloseMouse.containsMouse ? Theme.textMain : Theme.textMuted; font.pixelSize: 11 }
                MouseArea { id: lensCloseMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: view.closeLens() }
            }

            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width; height: 1
                color: Theme.borderSection
            }
        }

        // Lens Content Area
        Item {
            y: lensHead.height
            width: parent.width
            height: parent.height - lensHead.height
            clip: true

            GcsSidebar {
                id: side
                visible: view.lensTab === "options"
                embedded: true
                width: parent.width
                height: parent.height
                color: "transparent"
                onClearTrail: { Gcs.clearTrails(); miniMap.clearTrail(); scene.clearTrail() }
                onCloseRequested: view.closeLens()
            }

            EkfPanel {
                visible: view.lensTab === "ekf"
                width: parent.width
                height: parent.height
                color: "transparent"
            }

            SensorsPanel {
                visible: view.lensTab === "sensors"
                width: parent.width
                height: parent.height
                color: "transparent"
            }

            FftPanel {
                visible: view.lensTab === "fft"
                width: parent.width
                height: parent.height
                color: "transparent"
            }

            // ADS-B Traffic Lens Tab
            Item {
                visible: view.lensTab === "traffic"
                anchors.fill: parent

                Column {
                    x: 16; y: 14
                    width: parent.width - 32
                    spacing: 10

                    Row {
                        width: parent.width
                        spacing: 8
                        Text {
                            text: qsTr("ADS-B Traffic")
                            color: Theme.textMain
                            font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: Vehicle.nearestTraffic.length > 0 ? ("(" + Vehicle.nearestTraffic.length + ")") : ""
                            color: Theme.accentBlue
                            font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.Bold
                        }
                    }

                    Text {
                        visible: Vehicle.nearestTraffic.length === 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: SysConfig.adsbEnabled ? qsTr("No nearby ADS-B aircraft reported.") : qsTr("ADS-B traffic is disabled in GCS Options / Sys Config.")
                        color: Theme.textMuted
                        font.family: Theme.fontUi; font.pixelSize: 12
                    }

                    Column {
                        visible: Vehicle.nearestTraffic.length > 0
                        width: parent.width
                        spacing: 6

                        Row {
                            width: parent.width
                            Text { width: parent.width * 0.44; text: qsTr("Callsign"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold }
                            Text { width: parent.width * 0.28; horizontalAlignment: Text.AlignRight; text: qsTr("Alt (m)"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold }
                            Text { width: parent.width * 0.28; horizontalAlignment: Text.AlignRight; text: qsTr("Dist (km)"); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold }
                        }
                        Rectangle { width: parent.width; height: 1; color: Theme.borderSection }

                        Repeater {
                            model: Math.min(12, Vehicle.nearestTraffic.length)
                            delegate: Rectangle {
                                required property int index
                                readonly property var t: Vehicle.nearestTraffic[index]
                                width: parent.width
                                height: 30
                                radius: Theme.radiusSm
                                color: index === 0 ? Theme.orangeA(0.12) : Theme.bgRecessed
                                border.width: 1
                                border.color: index === 0 ? Theme.orangeA(0.4) : Theme.borderSubtle

                                Row {
                                    x: 10
                                    width: parent.width - 20
                                    anchors.verticalCenter: parent.verticalCenter
                                    Text { width: parent.width * 0.44; text: t ? t.callsign : "---"; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.Bold; elide: Text.ElideRight }
                                    Text { width: parent.width * 0.28; horizontalAlignment: Text.AlignRight; text: t ? String(t.alt) : "---"; color: Theme.textMutedBright; font.family: Theme.fontData; font.pixelSize: 12 }
                                    Text { width: parent.width * 0.28; horizontalAlignment: Text.AlignRight; text: t ? String(t.dist) : "---"; color: index === 0 ? Theme.accentOrange : Theme.textMain; font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.DemiBold }
                                }
                            }
                        }
                    }
                }
            }

            // Cellular LTE Lens Tab
            Item {
                id: lteTab
                visible: view.lensTab === "lte"
                anchors.fill: parent
                readonly property var cr: Lte.cellRows

                Column {
                    x: 16; y: 14
                    width: parent.width - 32
                    spacing: 10

                    Text {
                        text: qsTr("Cellular LTE Link")
                        color: Theme.textMain
                        font.family: Theme.fontDisplay; font.pixelSize: 13; font.weight: Font.Bold
                    }

                    Text {
                        visible: !lteTab.cr.live
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: qsTr("No live cellular telemetry reported. Connect an LTEtelem module under Setup → Cellular Link.")
                        color: Theme.textMuted
                        font.family: Theme.fontUi; font.pixelSize: 12
                    }

                    Column {
                        visible: !!lteTab.cr.live
                        width: parent.width
                        spacing: 6
                        Repeater {
                            model: [
                                ["Serving Cell", lteTab.cr.cell, ""],
                                ["Freq · PCI", lteTab.cr.band, ""],
                                ["RSSI", lteTab.cr.rssi, " dBm"],
                                ["RSRP · SINR", lteTab.cr.sig, " dBm · dB"],
                                ["Neighbours", lteTab.cr.nb, ""],
                                ["Handovers", lteTab.cr.ho, ""],
                                ["Mast Distance", lteTab.cr.dist, " " + (lteTab.cr.distUnit || "")]
                            ]
                            delegate: Rectangle {
                                required property var modelData
                                width: parent.width; height: 32; radius: Theme.radiusSm
                                color: Theme.bgRecessed; border.width: 1; border.color: Theme.borderSubtle
                                Text { x: 10; anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(modelData[0]); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 12; font.weight: Font.Medium }
                                Text { anchors.right: parent.right; anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter; text: (modelData[1] !== undefined ? String(modelData[1]) : "--") + modelData[2]; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 12; font.weight: Font.DemiBold }
                            }
                        }
                    }
                }
            }
        }
    }

    // Quick Left-Edge Side Handle Button to open/close the Lateral Lens rapidly (no rotated text!)
    Rectangle {
        id: lensSideToggle
        objectName: "lensSideToggle"
        x: view.lensOpen ? (lensPanel.x + lensPanel.width + 2) : 0
        y: Math.max(Theme.chromeTop + 76, Math.min(Math.round((view.height - height) / 2), miniFrame.y - height - 16))
        width: 30
        height: 68
        topRightRadius: Theme.radiusLg
        bottomRightRadius: Theme.radiusLg
        topLeftRadius: view.lensOpen ? Theme.radiusSm : 0
        bottomLeftRadius: view.lensOpen ? Theme.radiusSm : 0
        color: sideToggleMouse.containsMouse ? Theme.toggleBgHover : Theme.glassIslandStrong
        border.color: view.collisionActive ? Theme.statusRed : (view.lensOpen || sideToggleMouse.containsMouse ? Theme.borderHover : Theme.borderIsland)
        border.width: 1
        z: 16
        Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: 120 } }

        // Accent vertical indicator
        Rectangle {
            x: 3
            y: 16
            width: 3
            height: parent.height - 32
            radius: 1.5
            color: view.collisionActive ? Theme.statusRed : (view.lensOpen ? Theme.accentBlue : Theme.textMuted)
            opacity: view.lensOpen || view.collisionActive ? 1.0 : 0.45
        }

        Column {
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: 2
            spacing: 6

            // Alert / traffic dot when Lens is closed
            Rectangle {
                visible: !view.lensOpen && (view.collisionActive || Vehicle.nearestTraffic.length > 0 || (Vehicle.connected && Vehicle.ekfVariance > 0.5))
                anchors.horizontalCenter: parent.horizontalCenter
                width: 7; height: 7; radius: 3.5
                color: view.collisionActive || (Vehicle.connected && Vehicle.ekfVariance > 0.8) ? Theme.statusRed
                     : (Vehicle.connected && Vehicle.ekfVariance > 0.5) ? Theme.accentOrange : Theme.accentBlue
            }

            SvgIcon {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 14; height: 14; viewBox: 12
                parts: [{ d: view.lensOpen ? "M8 2.5 L4 6 L8 9.5" : "M4 2.5 L8 6 L4 9.5", stroke: 2.0, cap: "round", join: "round" }]
                color: view.lensOpen || sideToggleMouse.containsMouse ? Theme.textMain : Theme.textMutedBright
            }
        }

        MouseArea {
            id: sideToggleMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: view.lensOpen ? view.closeLens() : view.openLens(view.collisionActive ? "traffic" : view.lensTab)
        }
        HoverTip { text: view.lensOpen ? "Close lateral panel (Options · EKF · Sensors · FFT · ADS-B · LTE)" : "Open lateral panel (Options · EKF · Sensors · FFT · ADS-B · LTE)" }
    }

    Connections {
        target: Gcs
        function onHudMessage(text, level) { hud.pushMessage(text, level) }
    }
}
