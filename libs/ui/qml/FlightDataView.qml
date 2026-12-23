// FLIGHT DATA screen — full-bleed 3D / FPV view with the HUD, the alert (CAS) column on its left
// and the 2D map PiP bottom-left; the right TELEMETRY column groups every live value by
// function in glass cards over the scene (FLIGHT · NAVIGATION · TRAFFIC · CELLULAR LINK); the rotor
// load floats right of the mini-map, with no card and no title;
// vehicle health (battery included) and commands are in the bottom bar (CommandBar). Left edge: the EKF STATUS · SENSORS · FFT · GCS OPTIONS drawers.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui
import Corv.Gpu

Item {
    id: view
    property alias scene: scene
    property alias hud: hud
    property bool sidebarOpen: false
    /// Where the instruments beside the mini-map end (ROTOR LOAD, gimbal), 0 without any: the BATT menu goes past them
    readonly property real floatRight: rotorFloat.visible ? rotorFloat.x + rotorFloat.width : 0
    property bool loaded: false
    property bool swapped: false
    // A phone or tablet: one view at a time, the 3D with its HUD or the 2D map, switched
    // by the 2D / 3D button on top of the view tools; no picture-in-picture corner
    readonly property bool single: Theme.mobile || Theme.compact
    property bool zoneBlink: false
    Timer {
        interval: 400
        repeat: true
        running: GeoZones.overHeight
        onTriggered: view.zoneBlink = !view.zoneBlink
        onRunningChanged: if (!running) view.zoneBlink = false
    }
    property real windowHeight: 900
    property real windowTop: 0

    // Mutual exclusion across the 4 left-edge slide-out drawers
    onSidebarOpenChanged: if (sidebarOpen) { Ekf.enabled = false; Sensors.enabled = false; Fft.enabled = false }
    Connections {
        target: Ekf
        function onEnabledChanged() { if (Ekf.enabled) view.sidebarOpen = false }
    }
    Connections {
        target: Sensors
        function onEnabledChanged() { if (Sensors.enabled) view.sidebarOpen = false }
    }
    Connections {
        target: Fft
        function onEnabledChanged() { if (Fft.enabled) view.sidebarOpen = false }
    }

    readonly property bool leftBarOpen: Ekf.enabled || Sensors.enabled || Fft.enabled
    readonly property real leftDrawerW: leftBarOpen ? Theme.ekfBarW : (sidebarOpen ? side.width : 0)
    onVisibleChanged: { Ekf.shown = visible; Sensors.shown = visible; Fft.shown = visible }
    Component.onCompleted: { Ekf.shown = visible; Sensors.shown = visible; Fft.shown = visible }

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
    Shortcut { sequence: "V"; enabled: view.visible; onActivated: view.swapped = !view.swapped }

    function cell(i) {
        const raw = SysConfig.hudCells[i]
        if (!raw) return { label: "", value: "---", unit: "", color: "" }
        // Automatic switch for ArduRover & ArduSub: Airspeed/TAS is replaced by Ground Speed
        const swapAsToGs = Vehicle.groundSpeedOnly && raw.field === "as"
        const gsCell = swapAsToGs && SysConfig.hudCells[1] && SysConfig.hudCells[1].field === "gs" ? SysConfig.hudCells[1] : null
        const field = swapAsToGs ? "gs" : raw.field
        const label = swapAsToGs ? (gsCell ? gsCell.label : "Ground Spd") : raw.label
        const m = (gsCell ? gsCell.multiplier : raw.multiplier) || 1
        let unit = swapAsToGs ? (gsCell ? gsCell.unit : (raw.unit || "m/s")) : raw.unit
        if (field === "alt" && unit) unit = unit.replace("MSL", AltRef.tag)   // the button on the bottom bar
        let v = "---", col = ""
        switch (field) {
        case "as": v = (Vehicle.airspeed * m).toFixed(1); break
        case "gs": v = (Vehicle.groundspeed * m).toFixed(1); break
        case "vs": v = (Vehicle.climb * m).toFixed(1); break
        case "gload": {
            const g = Vehicle.gLoad
            v = (g * m).toFixed(1)
            col = g >= -1 && g <= 4 ? Theme.hudTextSub : g >= -2 && g <= 6 ? Theme.accentOrange : Theme.statusRed
            break
        }
        case "alt": v = String(Math.round(AltRef.value * m)); break
        case "agl":
            v = isNaN(Vehicle.terrainAgl) ? "---" : String(Math.round(Vehicle.terrainAgl * m))
            if (GeoZones.overHeight) col = view.zoneBlink ? Theme.statusRed : Theme.accentOrange
            break
        case "lidar": {
            const r = Vehicle.rangefinder
            if (!isNaN(r) && r > 0) {
                v = (r * m).toFixed(2)
                col = r < 1 ? Theme.statusRed : r <= 10 ? Theme.accentOrange : ""
            } else if (Vehicle.rangefinderNoContact) {
                return { label: label, value: Theme.tr("NO CONTACT"), unit: "", color: Theme.textMuted }
            }
            break
        }
        case "roll": v = (Vehicle.rollDeg * m).toFixed(1); break
        case "pitch": v = (Vehicle.pitchDeg * m).toFixed(1); break
        case "yaw": v = ((((Vehicle.headingDeg + 360) % 360) * m)).toFixed(0).padStart(3, "0"); break
        case "battV": v = (Vehicle.batteryVoltage * m).toFixed(1); break
        case "battA": v = (Vehicle.batteryCurrent * m).toFixed(1); break
        case "battPct": v = Vehicle.batteryRemaining < 0 ? "---" : String(Math.round(Vehicle.batteryRemaining * m)); break
        case "gpsSat": v = String(Vehicle.gpsNumSat * m); break
        case "gpsHdop": v = (Vehicle.gpsHdop * m).toFixed(1); break
        case "linkQ": v = String(Math.round(Vehicle.linkQuality * m)); break
        case "vibX": v = (Vehicle.vibX * m).toFixed(1); break
        case "vibY": v = (Vehicle.vibY * m).toFixed(1); break
        case "vibZ": v = (Vehicle.vibZ * m).toFixed(1); break
        case "aoa": v = (Vehicle.aoaDeg * m).toFixed(1); break
        case "ssa": v = (Vehicle.ssaDeg * m).toFixed(1); break
        case "rtkBaseline": v = (Vehicle.rtkBaseline * m).toFixed(0); break
        case "rtkAccuracy": v = (Vehicle.rtkAccuracy * m).toFixed(0); break
        }
        return { label: label, value: v, unit: unit, color: col }
    }

    component TfcRow: Item {
        id: tr
        property var cells: ["", "", ""]
        property bool header: false
        property bool first: false
        property bool empty: false
        property bool last: false
        property real rowPad: 4
        height: rowText.implicitHeight + (last ? 0 : rowPad)
        Row {
            id: rowText
            width: parent.width
            Repeater {
                model: 3
                delegate: Text {
                    required property int index
                    width: rowText.width * (view.single ? [0.37, 0.28, 0.35][index] : index === 0 ? 0.46 : 0.27)
                    horizontalAlignment: index === 0 ? Text.AlignLeft : Text.AlignRight
                    text: tr.header ? Theme.tr(tr.cells[index]) : tr.cells[index]
                    elide: Text.ElideRight
                    font.family: tr.header ? Theme.fontUi : Theme.fontData
                    font.pixelSize: Theme.px(tr.header ? 9 : 11)
                    font.weight: tr.header ? Font.Bold : Font.Medium
                    font.letterSpacing: tr.header ? 0.7 : 0
                    font.features: { "tnum": 1 }
                    color: tr.header || tr.empty ? Theme.textMuted : tr.first ? Theme.textMain : Theme.textMutedBright
                    opacity: tr.empty ? 0.45 : 1
                }
            }
        }
        Rectangle {
            visible: !tr.last && tr.header
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.veil(0.08)
        }
    }

    // One functional group of the telemetry column: a smoked-glass card floating over the 3D
    // scene, with a header that folds it; as wide as the column. A foldable card (TRAFFIC, CELLULAR
    // LINK) folds to its title by itself while the column is too short for every card open, and a
    // click on the title opens it then (the column scrolls).
    component RailSection: Rectangle {
        id: rs
        property string title
        property bool foldable: false
        property bool expanded: true        // the operator's choice, with room enough
        property bool openWhenTight: false  // the operator's choice, while the column is short
        readonly property bool open: foldable && rail.tight ? openWhenTight : expanded
        readonly property real fullHeight: rsHead.height + rsCol.implicitHeight + 10
        property alias badge: rsBadge.sourceComponent
        default property alias body: rsCol.data

        width: parent ? parent.width : 0
        height: rsHead.height + (open ? rsCol.implicitHeight + 10 : 0)
        radius: view.single ? 0 : Theme.radiusMd
        color: view.single ? "transparent" : Theme.glassHud
        border.color: Theme.borderGlass
        border.width: view.single ? 0 : 1
        clip: true
        Rectangle {   // single view: a line between the sections of the side bar
            visible: view.single
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.borderSection
        }

        Item {
            id: rsHead
            width: parent.width
            height: 26
            Row {
                x: 10
                anchors.verticalCenter: parent.verticalCenter
                spacing: 5
                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9; height: 9
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.3, cap: "round" }]
                    rotation: rs.open ? 0 : -90
                    Behavior on rotation { NumberAnimation { duration: 140 } }
                    color: Theme.textMuted
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Theme.tr(rs.title)
                    color: Theme.hudTextSub
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(10)
                    font.weight: Font.Bold
                    font.letterSpacing: 0.8
                }
            }
            Loader {
                id: rsBadge
                anchors.right: parent.right
                anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
            }
            Rectangle {
                visible: rs.open
                anchors.bottom: parent.bottom
                x: 10
                width: parent.width - 20
                height: 1
                color: Theme.borderSection
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (rs.foldable && rail.tight) rs.openWhenTight = !rs.openWhenTight
                    else rs.expanded = !rs.expanded
                }
            }
        }

        Column {
            id: rsCol
            visible: rs.open
            x: 9
            y: rsHead.height + 5
            width: rs.width - 18
            spacing: 5
        }
    }

    // A datum of the single-view side bar (a phone or tablet): label left, value and unit right,
    // one under the other in place of the two-column cells
    component StackRow: Item {
        id: sr
        property string label
        property string value
        property string unit
        property color valueColor: Theme.hudTextSub
        property bool primary: false
        width: parent ? parent.width : 0
        height: Math.round((primary ? 27 : 23) * Theme.textScale)
        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - srVal.width - 6
            elide: Text.ElideRight
            text: Theme.tr(sr.label)
            color: Theme.textMuted
            font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.6
            font.capitalization: Font.AllUppercase
        }
        Row {
            id: srVal
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 3
            Text {
                id: srNum
                anchors.verticalCenter: parent.verticalCenter
                text: sr.value
                color: sr.valueColor
                font.family: Theme.fontData; font.pixelSize: Theme.px(sr.primary ? 17 : 14); font.weight: Font.DemiBold; font.features: { "tnum": 1 }
            }
            Text {
                visible: sr.unit.length > 0
                anchors.baseline: srNum.baseline
                text: sr.unit
                color: Theme.textMuted
                font.family: Theme.fontData; font.pixelSize: Theme.px(9)
            }
        }
    }

    // Label · value · unit row of the rail; an optional arrow shows a bearing relative to the nose
    component RailRow: Item {
        id: rr
        property string label
        property string value
        property string unit
        property color valueColor: Theme.textMain
        property real arrow: NaN
        property color arrowColor: Theme.textMutedBright
        property string tip
        width: parent ? parent.width : 0
        height: 20
        Text {
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(rr.label)
            color: Theme.textMuted
            font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.8
        }
        Row {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5
            SvgIcon {
                visible: !isNaN(rr.arrow)
                anchors.verticalCenter: parent.verticalCenter
                width: 13; height: 13
                parts: [{ d: "M12 2.5 L18 18.5 L12 14.5 L6 18.5 Z", fill: true }]
                color: rr.arrowColor
                rotation: isNaN(rr.arrow) ? 0 : rr.arrow
            }
            Text {
                id: rrVal
                anchors.verticalCenter: parent.verticalCenter
                text: rr.value
                color: rr.valueColor
                font.family: Theme.fontData; font.pixelSize: Theme.px(12); font.weight: Font.Medium; font.features: { "tnum": 1 }
            }
            Text {
                visible: rr.unit.length > 0
                anchors.baseline: rrVal.baseline
                text: rr.unit
                color: Theme.textMuted
                font.family: Theme.fontData; font.pixelSize: Theme.px(10)
            }
        }
        HoverTip { text: rr.tip }
    }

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

    // ── Full-width 3D / FPV view and HUD (extends behind the left drawers and the right cards) ──
    Item {
        id: flight
        x: 0
        width: view.width
        height: view.height
        clip: true

        readonly property bool smallHovered: view.swapped ? sceneHover.hovered : mapHover.hovered
        readonly property real hoverH: Math.round(Math.sqrt(Theme.winW * Theme.winH / (5 * 260 / 180)))
        readonly property real hoverW: Math.round(hoverH * 260 / 180)

        // PiP Corner Frame (bottom-left, glides clear when a left drawer opens)
        Rectangle {
            id: miniFrame
            x: view.leftDrawerW + Theme.gutter
            visible: !view.single
            width: view.single ? 0 : flight.smallHovered ? flight.hoverW : Theme.minimapW
            height: view.single ? 0 : flight.smallHovered ? flight.hoverH : Theme.minimapH
            y: flight.height - Theme.gutter - height
            z: 5
            radius: Theme.radiusLg
            color: "#0B0D0F"
            Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
            Behavior on height { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        }

        SceneItem {
            id: scene
            objectName: "scene"
            x: view.swapped ? miniFrame.x + 2 : 0
            y: view.swapped ? miniFrame.y + 2 : 0
            width: view.swapped ? miniFrame.width - 4 : flight.width
            height: view.swapped ? miniFrame.height - 4 : flight.height
            z: view.swapped ? 6 : 0
            visible: !(view.single && view.swapped)
            fovDeg: hud.fovDeg
            terrainRadius: SysConfig.terrainRadius
            satelliteRadius: SysConfig.satelliteRadius
            smoothing: SysConfig.smoothingTau
            brightness: SysConfig.mapBrightness
            quality: SysConfig.renderQuality
            lightTerrain: SysConfig.terrainDetail === "light"
            uiScale: Theme.uiScale
            videoMode: Fpv.mode
            horizonLock: hud.pitchLocked
            lookKeys: !view.swapped && Fpv.mode === 0   // the picture is turned by the camera only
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
                }
                else if (locating) CamGeo.locateView(x, y, width, height)
            }
            HoverHandler {
                id: sceneHover
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
                cursorShape: view.swapped ? Qt.PointingHandCursor : (Target.picking || scene.locating ? Qt.CrossCursor : Qt.ArrowCursor)
            }
            // AR shows the predicted trajectory too; leaving it, the switch is as it was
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
            x: view.swapped ? 0 : miniFrame.x + 2
            y: view.swapped ? 0 : miniFrame.y + 2
            width: view.swapped ? flight.width : miniFrame.width - 4
            height: view.swapped ? flight.height : miniFrame.height - 4
            z: view.swapped ? 0 : 6
            visible: !view.single || view.swapped
            objectName: "miniMap"
            panEnabled: view.swapped
            onClicked: if (!view.swapped) view.swapped = true
            HoverHandler {
                id: mapHover
                acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
                cursorShape: view.swapped ? Qt.ArrowCursor : Qt.PointingHandCursor
            }
        }

        // PiP label chip (with explicit vector swap affordance icon)
        Rectangle {
            visible: !view.single
            x: miniFrame.x + 8
            y: miniFrame.y + 8
            z: 8
            width: pipRow.implicitWidth + 12
            height: 20
            radius: Theme.radiusXs
            color: Theme.glassHudStrong
            border.color: Theme.borderGlass
            border.width: 1
            Row {
                id: pipRow
                anchors.centerIn: parent
                spacing: 5
                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10; height: 10
                    viewBox: 16
                    parts: [{ d: "M10 2h4v4M14 2L9.5 6.5M6 14H2v-4M2 14l4.5-4.5", stroke: 1.7, cap: "round", join: "round" }]
                    color: Theme.textMuted
                }
                Text {
                    id: pipLbl
                    anchors.verticalCenter: parent.verticalCenter
                    text: view.swapped ? "3D VIEW" : "2D MAP"
                    color: Theme.textMutedBright
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(9)
                    font.weight: Font.Bold
                    font.letterSpacing: 1
                }
            }
        }

        // Map zoom capsule: anchored at the stationary bottom-left of the PiP (never shifts when PiP
        // expands up-right on hover), or bottom-left beside the PiP when swapped to full-screen 2D map.
        Row {
            id: mapZoom
            objectName: "mapZoom"
            readonly property real btnSize: view.single ? 46 : view.swapped ? 32 : 26
            visible: !view.single || view.swapped
            opacity: view.swapped || mapHover.hovered || mzStripHover.hovered ? 1.0 : 0.82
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
                    radius: Theme.radiusSm
                    opacity: usable ? 1 : 0.38
                    color: mzHover.hovered && usable ? Theme.toggleBgHover : Theme.toggleBg
                    border.color: mzHover.hovered && usable ? Theme.borderHover : Theme.borderInput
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
            visible: !view.single
            x: miniFrame.x
            y: miniFrame.y
            width: miniFrame.width
            height: miniFrame.height
            z: 7
            radius: Theme.radiusLg
            color: "transparent"
            border.color: flight.smallHovered ? Theme.veil(0.28) : Theme.veil(0.14)
            border.width: 1
        }

        // ROTOR LOAD (or SAIL · RUDDER) floating at the bottom, right of the mini-map, with no card
        // and no title: the flap indicator beside the motors when an output carries flaps (SHOW
        // ROTOR LOAD), and the camera gimbal when the vehicle has one
        Row {
            id: rotorFloat
            objectName: "rotorFloat"
            // On a phone an open drawer leaves no room for it beside the speed tape
            visible: (rotor.shown || gimbal.shown) && !(view.single && view.leftDrawerW > 0)
            x: miniFrame.x + miniFrame.width + Theme.gutter + (view.swapped ? mapZoom.width + 10 : 0)
            y: miniFrame.y + miniFrame.height - height
            z: 7
            spacing: 18
            Column {
                visible: rotor.flapShown
                anchors.bottom: parent.bottom
                spacing: 2
                OutlinedText {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("FLAPS")
                    color: Theme.hudTextLbl
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                FlapIndicatorItem {
                    width: 220
                    height: Math.round(width * 0.44)
                    percent: rotor.flapPercent
                }
            }
            RotorLoadItem {
                id: rotor
                objectName: "rotorLoad"
                anchors.bottom: parent.bottom
                width: sail ? 300 : heli ? 250 : power ? 130 : 170
                height: 150
                visible: shown
            }
            // Camera gimbal: its tilt drawn, tilt and pan in figures, red at their ends
            GimbalItem {
                id: gimbal
                objectName: "gimbal"
                anchors.bottom: parent.bottom
                width: 172
                height: 170
                visible: shown
            }
        }

        // CAMERA GEOLOCATION marks over FPV stream
        Item {
            id: camMarksOverlay
            objectName: "camMarksOverlay"
            x: scene.x
            y: scene.y
            width: scene.width
            height: scene.height
            z: 1.5
            visible: Fpv.mode > 0 && !view.swapped && CamGeo.overlay.length > 0
            Repeater {
                model: CamGeo.overlay
                delegate: Item {
                    id: cm
                    required property var modelData
                    readonly property point p: CamGeo.frameToView(modelData.u, modelData.v, camMarksOverlay.width, camMarksOverlay.height)
                    readonly property color c: modelData.selected ? Theme.accentBlue : Theme.modeManual
                    x: p.x
                    y: p.y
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
                        width: cmLbl.implicitWidth + 10
                        height: 18
                        radius: Theme.radiusXs
                        color: Qt.rgba(9 / 255, 11 / 255, 16 / 255, 0.82)
                        border.color: Qt.rgba(cm.c.r, cm.c.g, cm.c.b, 0.5)
                        border.width: 1
                        Text {
                            id: cmLbl
                            anchors.centerIn: parent
                            text: cm.modelData.label
                            color: cm.c
                            font.family: Theme.fontData
                            font.pixelSize: Theme.px(11)
                            font.bold: true
                        }
                    }
                }
            }
        }

        // High-visibility Basic-T HUD (inset-aware so side readouts clear CAS and the telemetry column)
        HudItem {
            id: hud
            anchors.fill: parent
            z: 1
            visible: (!scene.thirdPerson || Fpv.mode > 0) && !(view.single && view.swapped)
            leftInset: Math.max(38, view.leftDrawerW + Theme.gutter)
            // Low windows bring the view tools up to the height of the instruments: they stay clear of them
            rightInset: rail.width + (view.single ? viewTools.width + 24 : view.height < 740 ? 72 : 20)
            // The compass stands between what is at the bottom left and the view tools, over the strips
            bottomLeft: camMarksPanel.visible ? camMarksPanel.x + camMarksPanel.width
                      : rotorFloat.visible ? rotorFloat.x + rotorFloat.width
                      : miniFrame.x + (view.swapped ? miniFrame.width + mapZoom.width + 10 : miniFrame.width)
            bottomInset: flight.stripLift + (lidarStrip.visible ? 40 : 0) + (rosStrip.visible ? 40 : 0) + (sarStrip.visible ? 40 : 0)
            maxAgl: GeoZones.maxAgl
            maxFirm: GeoZones.maxFirm
            missionSpeed: Plan.missionSpeed
            altReference: AltRef.mode
            onEllipsoid: AltRef.onEllipsoid
            targetActive: Target.active
            targetLat: Target.lat
            targetLon: Target.lon
            messagesLeft: view.single ? view.leftDrawerW + 38 : miniFrame.x   // beside the tabs of the drawers
            messagesBottom: (view.single && rotorFloat.visible ? rotorFloat.height : miniFrame.height) + Theme.gutter + 20
            smoothing: SysConfig.smoothingTau
            lightScene: scene.schematic && scene.lightTheme
            readonly property real lookAngle: Math.acos(Math.max(-1, Math.min(1, Math.cos(scene.lookYaw) * Math.cos(scene.lookPitch))))
            opacity: 1 - Math.max(0, Math.min(1, (lookAngle - 55 * Math.PI / 180) / (25 * Math.PI / 180)))
            transform: Matrix4x4 { matrix: view.hudLookMatrix(scene.lookYaw, scene.lookPitch, hud.width, hud.height, hud.fovDeg) }
        }

        // Top-left Crew Alerting System (CAS / WCA) stack, bounded cleanly above the mini-map
        Flickable {
            id: casScroll
            z: 4
            x: Math.max(38, view.leftDrawerW + Theme.gutter)
            y: Theme.gutter
            width: Theme.annunW
            height: Math.min(casCol.implicitHeight, Math.max(96, (view.single && rotorFloat.visible ? rotorFloat.y : miniFrame.y) - Theme.gutter * 2 - 8))
            contentWidth: width
            contentHeight: casCol.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height
            Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

            Column {
                id: casCol
                width: parent.width
                spacing: 6
                AnnunciatorColumn {
                    id: annunCol
                    width: Theme.annunW
                    height: implicitHeight
                }
                ZoneAnnunciators {
                    width: Theme.annunW
                }
            }
        }

        // CAMERA GEOLOCATION marks panel, at the bottom right of the mini-map (and of the rotor load)
        Rectangle {
            id: camMarksPanel
            objectName: "camMarksPanel"
            visible: CamGeo.count > 0 && !Replay.loaded
            readonly property real rowH: Theme.fsSm + 12
            x: rotorFloat.visible ? rotorFloat.x + rotorFloat.width + Theme.gutter
                                  : miniFrame.x + miniFrame.width + Theme.gutter + (view.swapped ? mapZoom.btnSize + 10 : 0)
            z: 7
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.gutter
            width: Math.min(flight.width - x - rail.width - 80, 390)
            height: cmCol.implicitHeight + 18
            radius: Theme.radiusMd
            color: Theme.glassHudStrong
            border.color: Theme.borderInput
            border.width: 1
            Column {
                id: cmCol
                x: 12; y: 9
                width: camMarksPanel.width - 24
                spacing: 5
                Item {
                    width: parent.width
                    height: 18
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: Theme.tr("CAMERA MARKS") + "  " + CamGeo.count
                        color: Theme.textMuted
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.8
                    }
                    Text {
                        id: cmClear
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        text: Theme.tr("CLEAR")
                        color: cmClearHover.hovered ? Theme.statusRed : Theme.textDim
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.DemiBold
                        HoverHandler { id: cmClearHover; cursorShape: Qt.PointingHandCursor }
                        TapHandler { onTapped: CamGeo.clear() }
                    }
                }
                ListView {
                    id: cmList
                    objectName: "camMarksList"
                    width: parent.width
                    height: Math.min(count, 4) * camMarksPanel.rowH
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    model: CamGeo.marks
                    delegate: Rectangle {
                        id: mr
                        required property var modelData
                        readonly property bool sel: modelData.id === CamGeo.selectedId
                        width: cmList.width
                        height: camMarksPanel.rowH
                        radius: Theme.radiusXs
                        color: sel ? Theme.accentA(0.16) : mrHover.hovered ? Theme.veil(0.05) : "transparent"
                        HoverHandler { id: mrHover }
                        TapHandler { onTapped: CamGeo.select(mr.sel ? 0 : mr.modelData.id) }
                        Row {
                            x: 6
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 8
                            Text { width: 28; text: mr.modelData.label; color: mr.sel ? Theme.accentBlue : Theme.modeManual; font.family: Theme.fontData; font.pixelSize: Theme.px(11); font.bold: true }
                            Text {
                                text: mr.modelData.latText + "  " + mr.modelData.lonText
                                color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                                HoverTip { text: mr.modelData.timeText + " · " + mr.modelData.rangeText + " · " + mr.modelData.alt.toFixed(0) + " m AMSL" }
                            }
                            Text {
                                text: mr.modelData.errorText + (mr.modelData.ground === "flat" ? " ▱" : "")
                                color: mr.modelData.error >= 0 && mr.modelData.error <= 25 ? Theme.textMuted : Theme.accentOrange
                                font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                        Row {
                            anchors.right: parent.right
                            anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 4
                            Repeater {
                                model: [["⌖", "Set as GCS target", Theme.accentOrange], ["⧉", "Copy coordinates", Theme.accentBlue], ["✕", "Delete", Theme.statusRed]]
                                delegate: Text {
                                    id: mb
                                    required property var modelData
                                    required property int index
                                    width: 20
                                    horizontalAlignment: Text.AlignHCenter
                                    text: modelData[0]
                                    color: mbHover.hovered ? modelData[2] : Theme.textDim
                                    font.pixelSize: Theme.px(12)
                                    HoverHandler { id: mbHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler {
                                        onTapped: {
                                            const id = mr.modelData.id
                                            if (mb.index === 0) CamGeo.setAsTarget(id)
                                            else if (mb.index === 1) CamGeo.copy(id)
                                            else CamGeo.remove(id)
                                        }
                                    }
                                    ToolTip.visible: mbHover.hovered
                                    ToolTip.text: Theme.tr(modelData[1])
                                    ToolTip.delay: 500
                                }
                            }
                        }
                    }
                }
            }
        }

        // Center-top transient notifications: under the HUD's mode line, one below
        // the other.
        readonly property real bannerBaseY: hud.visible ? hud.modeLineBottom + 12 : 20

        ModeBanner {
            id: modeBanner
            muted: hud.visible   // the HUD frames a new mode by itself
            z: 8
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY
        }

        // FPV stream status pill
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
            color: Theme.glassHudStrong
            border.color: Fpv.statusError ? Theme.redA(0.55) : Theme.borderAccentMid
            border.width: 1
            Text {
                id: fpvText
                anchors.centerIn: parent
                text: Theme.tr(Fpv.status)
                color: Fpv.statusError ? Theme.statusRed : Theme.textMain
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.DemiBold; font.letterSpacing: 0.9
            }
        }

        // Armed inside a UAS geographical zone alert banner
        Rectangle {
            id: zoneArm
            z: 8
            readonly property var a: GeoZones.armAlert
            visible: !!a.title
            anchors.horizontalCenter: parent.horizontalCenter
            y: flight.bannerBaseY + (modeBanner.visible ? 42 : 0) + (fpvPill.visible ? 40 : 0)
            width: Math.max(zaTitle.implicitWidth, zaDetail.implicitWidth) + 40
            height: zaCol.implicitHeight + 18
            radius: Theme.radiusMd
            color: a.level === "warn" ? Qt.rgba(0.45, 0.05, 0.06, 0.92) : Qt.rgba(0.38, 0.24, 0.02, 0.92)
            border.color: a.level === "warn" ? Theme.accentRed : Theme.accentOrange
            border.width: 1
            Column {
                id: zaCol
                anchors.centerIn: parent
                spacing: 3
                Text {
                    id: zaTitle
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Theme.tr(zoneArm.a.title || "")
                    color: Theme.textMain
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.fsMd; font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                Text {
                    id: zaDetail
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: Theme.tr(zoneArm.a.detail || "")
                    color: Theme.textMutedBright
                    font.family: Theme.fontUi; font.pixelSize: Theme.fsXs
                }
            }
            MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: GeoZones.closeArmAlert() }
            HoverTip { text: "Click to close" }
        }

        // LiDAR and ROS live strips (lifted cleanly above ReplayTimeline when a log is open)
        readonly property real stripLift: Replay.loaded ? 56 : 0
        SensorStrip {
            id: lidarStrip
            z: 8
            visible: Lidar.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14 + flight.stripLift
            title: "LIDAR"
            state: Lidar.stripState
            label: Lidar.stripLabel
            count: Lidar.stripCount
            // The mesh is of the obstacle map of a DJI aircraft only
            readonly property bool dji: Lidar.cfg.source === "dji" && !Lidar.demo
            buttons: [{ text: "CLEAR MAP", tip: "Clear the accumulated map" }, { text: "SAVE", tip: "Save the points of the map as .ply" }]
                     .concat(dji ? [{ text: Lidar.drawLabel, minWidth: 62, on: Lidar.cfg.drawAs !== "points",
                                      tip: "Draw the map as points, as a 3D mesh averaged from them, or both" }] : [])
            onClicked: (i) => i === 0 ? Lidar.clearMap() : i === 1 ? Lidar.saveMap() : Lidar.cycleDraw()
        }
        SensorStrip {
            id: rosStrip
            z: 8
            visible: Ros.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: (lidarStrip.visible ? 54 : 14) + flight.stripLift
            title: "ROS"
            state: Ros.stripState
            label: Ros.stripLabel
            count: Ros.stripText
            buttons: [{ text: Ros.colorLabel, minWidth: 46, on: Ros.colorMode === "distance", rough: Ros.colorMode === "rough",
                        tip: "Colour: grey lines; or a solid surface, red (near) to blue (far) by distance from the vehicle; or a solid surface by roughness: blue where it departs from its local plane no more than on average, red well above that" },
                      { text: Ros.shown ? "VIEW ON" : "VIEW OFF", off: !Ros.shown, tip: "Show or hide the surface (it keeps accumulating)" },
                      { text: "CLEAR", tip: "Clear the averaged surface" }]
            onClicked: (i) => i === 0 ? Ros.cycleColor() : i === 1 ? Ros.toggleView() : Ros.clearSurface()
        }

        SensorStrip {
            id: sarStrip
            objectName: "sarStrip"
            z: 8
            visible: Sar.enabled
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14 + (lidarStrip.visible ? 40 : 0) + (rosStrip.visible ? 40 : 0) + flight.stripLift
            title: "SAR"
            state: Sar.stripState
            label: Sar.stripLabel
            count: Sar.stripCount
            buttons: [{ text: "RESET MAP", tip: "Forget the ground checked so far and start the search again" }]
            onClicked: Sar.resetMap()
        }

        // View tools: what the 3D view shows, one column beside the telemetry (the header keeps to status)
        Rectangle {
            id: viewTools
            objectName: "viewTools"
            z: 8
            x: rail.x - width - 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.gutter
            width: toolCol.implicitWidth + 6
            height: toolCol.implicitHeight + 8
            radius: Theme.radiusMd
            color: Theme.glassHudStrong
            border.color: Theme.borderGlass
            border.width: 1
            Grid {
                id: toolCol
                x: 3
                y: 4
                spacing: 2
                horizontalItemAlignment: Grid.AlignHCenter
                // Two columns where the view is too short for one (a phone at a large UI SCALE)
                columns: view.single && view.height < 8 * (Theme.iconBtn + 2) + 2 * Theme.gutter ? 2 : 1
                // The 2D map, where it takes the place of the 3D view: what turns or fills the 3D one is not there
                readonly property bool map: view.single && view.swapped
                SquareButton {
                    visible: view.single
                    objectName: "btnMapView"
                    label: view.swapped ? "2D" : "3D"
                    active: view.swapped
                    tooltip: "2D map or 3D view (V)"
                    onClicked: view.swapped = !view.swapped
                }
                SquareButton {
                    visible: !toolCol.map
                    objectName: "btnFpv"
                    icon: Icons.fpv
                    active: Fpv.active || Fpv.connecting
                    accent: Fpv.mode === 2 ? Theme.accentGreen : Theme.accentBlue
                    opacity: Fpv.connecting ? 0.6 : 1
                    tooltip: Fpv.tip
                    onClicked: Fpv.click()
                }
                SquareButton { icon: Icons.satellite; active: !scene.schematic; tooltip: "Satellite imagery (M) — off: schematic isoline view"; onClicked: scene.schematic = !scene.schematic }
                SquareButton { visible: !toolCol.map; label: scene.thirdPerson ? "3P" : "1P"; active: scene.thirdPerson; tooltip: "Toggle 1st/3rd person camera (C)"; onClicked: scene.thirdPerson = !scene.thirdPerson }
                SquareButton { visible: !toolCol.map; icon: Icons.tilt; active: hud.pitchLocked; tooltip: "Horizon-lock view — pitch always level (T)"; onClicked: hud.pitchLocked = !hud.pitchLocked }
                SquareButton { visible: !toolCol.map; icon: Icons.trajectory; active: scene.trajectory; tooltip: "Predicted trajectory corridor (P)"; onClicked: scene.trajectory = !scene.trajectory }
                Text {
                    objectName: "fpsText"
                    visible: !toolCol.map
                    width: Theme.iconBtn
                    horizontalAlignment: Text.AlignHCenter
                    text: (scene.fps > 0 ? scene.fps.toFixed(0) : "--") + " fps"
                    color: Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(9)
                }
            }
        }

        // RELOADING MAP indicator pill
        Rectangle {
            z: 9
            objectName: "reloadIndicator"
            readonly property var l: scene.load
            readonly property bool wanted: view.loaded && !Vehicle.relativeMode && l.covered === false && !l.hgtMissing
            property bool shown: false
            onWantedChanged: reloadTimer.restart()
            Timer { id: reloadTimer; interval: parent.wanted ? 250 : 500; onTriggered: parent.shown = parent.wanted }
            visible: shown
            anchors.centerIn: parent
            width: reloadText.implicitWidth + 44
            height: 38
            radius: Theme.radiusPill
            color: Theme.glassHudStrong
            border.color: Theme.borderInput
            border.width: 1
            Text {
                id: reloadText
                anchors.centerIn: parent
                text: qsTr("RELOADING MAP...")
                color: Theme.textMain
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.DemiBold; font.letterSpacing: 0.8
            }
        }
    }

    // ── Right TELEMETRY column: functional smoked-glass subsystem cards (NASA OpenMCT / Airbus EIS):
    //   1. FLIGHT      — Aviation 2-column Speed/Load (left) | Altitude/Clearance (right) matrix
    //   2. NAVIGATION  — Mission progress, active waypoint, cross-track, home, target, coordinates
    //   3. TRAFFIC     — Nearest ADS-B contacts
    //   4. CELLULAR    — Serving LTE cell & RF link telemetry
    // The rotor load floats right of the mini-map, with no card and no title.
    Item {
        id: rail
        objectName: "telemetryRail"
        x: view.width - width - (view.single ? 0 : 14)
        y: view.single ? 0 : 12
        width: view.single ? Theme.sideBarW : Theme.rightRailW
        height: view.height - (view.single ? 0 : 24)
        z: 12

        Rectangle {   // single view: the side bar's own panel, a line on its left
            visible: view.single
            anchors.fill: parent
            color: Theme.glassPanel
            Rectangle { width: 1; height: parent.height; color: Theme.borderSubtle }
        }

        // Progressive disclosure: FLIGHT and NAVIGATION stay open; secondary cards fold to their headers when short
        readonly property real fullNeed: 8 + [flightSec, navSec, trafficSec, cellSec]
            .reduce((sum, c) => sum + (c.visible ? c.fullHeight + 8 : 0), 0)
        readonly property bool tight: fullNeed > height
        readonly property bool hasMission: (Vehicle.connected || Replay.loaded) && Vehicle.missionCount > 0
        readonly property real missionFrac: !hasMission ? 0
            : Vehicle.missionCount <= 1 ? (Vehicle.missionSeq > 0 ? 1 : 0)
            : Math.max(0, Math.min(1, Vehicle.missionSeq / (Vehicle.missionCount - 1)))
        readonly property bool navActive: Vehicle.hasNav && Vehicle.wpDist > 0
            && ["AUTO", "GUIDED", "RTL", "SMART_RTL", "QRTL", "AUTO_RTL"].indexOf(Vehicle.flightMode) >= 0

        Flickable {
            // From the bottom up, no taller than the cards: over them a click or a drag is the view's
            anchors.bottom: parent.bottom
            width: parent.width
            height: view.single ? parent.height : Math.min(parent.height, contentHeight)   // the side bar fills from the top
            contentWidth: width
            contentHeight: railCol.implicitHeight + 8
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            ScrollBar.vertical: ScrollBar {
                width: 3
                policy: ScrollBar.AsNeeded
                contentItem: Rectangle { radius: 1.5; color: Theme.veil(0.18) }
                background: Item {}
            }

            Column {
                id: railCol
                width: rail.width
                spacing: view.single ? 0 : 10

                // ── FLIGHT: Basic-T 2-column matrix (Left: Speed/Load [0,1,2] · Right: Altitude/AGL [3,4,5]) ──
                // For ArduRover & ArduSub (`Vehicle.groundSpeedOnly`), Cell 0 automatically switches from
                // Airspeed/TAS to Ground Speed, and a duplicate Ground Speed in Cell 1 collapses cleanly.
                RailSection {
                    id: flightSec
                    objectName: "railFlight"
                    title: "FLIGHT"
                    readonly property bool singleGsMode: Vehicle.groundSpeedOnly
                        && SysConfig.hudCells.length >= 2
                        && SysConfig.hudCells[0].field === "as"
                        && SysConfig.hudCells[1].field === "gs"
                    /// The speed and the altitude are not repeated here while the HUD tapes show them: which of
                    /// the left cells and of the right ones that is, -1 when either has none (the two go
                    /// together, so the columns stay level). A cell in another unit stays.
                    readonly property bool tapes: hud.visible && hud.tapesShown && !singleGsMode && leftTwin >= 0 && rightTwin >= 0
                    readonly property int leftTwin: twin([0, 1, 2], Vehicle.vehicleTypeName === "Plane" ? "as" : "gs")
                    readonly property int rightTwin: twin([3, 4, 5], "alt")
                    function twin(cells, field) {
                        const c = SysConfig.hudCells
                        const i = cells.findIndex(k => c[k] && c[k].field === field && (c[k].multiplier || 1) === 1)
                        return i < 0 ? -1 : cells[i]
                    }

                    Column {
                        visible: view.single
                        width: parent.width
                        spacing: 0
                        Repeater {
                            model: (flightSec.singleGsMode ? [0, 2, 3, 4, 5] : [0, 3, 1, 4, 2, 5])
                                .filter(i => !flightSec.tapes || (i !== flightSec.leftTwin && i !== flightSec.rightTwin))
                            delegate: StackRow {
                                required property int modelData
                                readonly property var c: view.cell(modelData)
                                primary: !flightSec.tapes && (modelData === 0 || modelData === 3)
                                label: c.label
                                value: c.value
                                unit: c.unit
                                valueColor: c.color.length ? c.color : (primary ? Theme.hudText : Theme.hudTextSub)
                            }
                        }
                    }

                    Row {
                        id: flightCols
                        visible: !view.single
                        width: parent.width
                        spacing: 6
                        readonly property real cw: (width - 6) / 2

                        // Left column: Speed & Load ([0, 1, 2], or [0=GS, 2] on ArduRover / ArduSub)
                        Column {
                            width: flightCols.cw
                            spacing: 6
                            DataCell {
                                visible: !flightSec.tapes || flightSec.leftTwin !== 0
                                readonly property var c: view.cell(0)
                                width: parent.width
                                height: flightSec.singleGsMode ? Math.max(implicitHeight, rightFlightCol.implicitHeight - cellLeftBottom.implicitHeight - 6) : implicitHeight
                                primary: !flightSec.tapes
                                compact: flightSec.tapes
                                label: c.label
                                value: c.value
                                unit: c.unit
                                valueColor: c.color ? c.color : Theme.hudText
                            }
                            DataCell {
                                visible: !flightSec.singleGsMode && (!flightSec.tapes || flightSec.leftTwin !== 1)
                                readonly property var c: view.cell(1)
                                width: parent.width
                                compact: true
                                label: c.label
                                value: c.value
                                unit: c.unit
                                valueColor: c.color ? c.color : Theme.hudTextSub
                            }
                            DataCell {
                                id: cellLeftBottom
                                visible: !flightSec.tapes || flightSec.leftTwin !== 2
                                readonly property var c: view.cell(2)
                                width: parent.width
                                compact: true
                                label: c.label
                                value: c.value
                                unit: c.unit
                                valueColor: c.color ? c.color : Theme.hudTextSub
                            }
                        }

                        // Right column: Altitude & Clearance ([3, 4, 5])
                        Column {
                            id: rightFlightCol
                            width: flightCols.cw
                            spacing: 6
                            Repeater {
                                model: [3, 4, 5]
                                delegate: DataCell {
                                    required property int modelData
                                    visible: !flightSec.tapes || flightSec.rightTwin !== modelData
                                    readonly property var c: view.cell(modelData)
                                    width: rightFlightCol.width
                                    primary: modelData === 3 && !flightSec.tapes
                                    compact: !primary
                                    label: c.label
                                    value: c.value
                                    unit: c.unit
                                    valueColor: c.color ? c.color : (modelData === 3 ? Theme.hudText : Theme.hudTextSub)
                                }
                            }
                        }
                    }

                    // Attitude strip: only when the HUD, which already shows it, is hidden (3rd person view)
                    Repeater {
                        model: view.single && !hud.visible ? [
                            ["ROLL", Vehicle.rollDeg.toFixed(1) + "°"],
                            ["PITCH", Vehicle.pitchDeg.toFixed(1) + "°"],
                            ["HDG", (((Vehicle.headingDeg + 360) % 360)).toFixed(0).padStart(3, "0") + "°"],
                            ["V/S", (Vehicle.climb >= 0 ? "+" : "") + Vehicle.climb.toFixed(1)]] : []
                        delegate: StackRow {
                            required property var modelData
                            label: modelData[0]
                            value: modelData[1]
                            unit: modelData[0] === "V/S" ? "m/s" : ""
                        }
                    }
                    Rectangle {
                        visible: !hud.visible && !view.single
                        width: parent.width
                        height: 38
                        radius: Theme.radiusSm
                        color: Theme.glassCell
                        border.color: Theme.borderSubtle
                        border.width: 1
                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 4
                            anchors.rightMargin: 4
                            Repeater {
                                model: [
                                    ["ROLL", Vehicle.rollDeg.toFixed(1) + "°"],
                                    ["PITCH", Vehicle.pitchDeg.toFixed(1) + "°"],
                                    ["HDG", (((Vehicle.headingDeg + 360) % 360)).toFixed(0).padStart(3, "0") + "°"],
                                    ["V/S", (Vehicle.climb >= 0 ? "+" : "") + Vehicle.climb.toFixed(1)]
                                ]
                                delegate: Column {
                                    required property var modelData
                                    width: parent.width / 4
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text {
                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: parent.modelData[0]
                                        color: Theme.textMuted
                                        font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.7
                                    }
                                    Text {
                                        width: parent.width
                                        horizontalAlignment: Text.AlignHCenter
                                        text: parent.modelData[1]
                                        color: Theme.hudTextSub
                                        font.family: Theme.fontData; font.pixelSize: Theme.px(11); font.features: { "tnum": 1 }
                                    }
                                }
                            }
                        }
                    }
                }

                // ── NAVIGATION: mission progress, active waypoint, home, target, position ──
                RailSection {
                    id: navSec
                    objectName: "railNav"
                    title: "NAVIGATION"
                    readonly property color mCol: Vehicle.flightMode === "AUTO" ? Theme.accentGreen : Theme.accentBlue

                    RailRow {
                        objectName: "railMission"
                        label: "MISSION"
                        value: rail.hasMission ? "WP " + Vehicle.missionSeq + " / " + Vehicle.missionCount : qsTr("none")
                        valueColor: rail.hasMission ? Theme.textMain : Theme.textDim
                        unit: rail.hasMission ? "· " + Math.round(rail.missionFrac * 100) + "%" : ""
                        tip: rail.hasMission ? qsTr("Mission progress: waypoint %1 of %2").arg(Vehicle.missionSeq).arg(Vehicle.missionCount)
                                             : qsTr("No mission on the vehicle")
                    }

                    // Progress track with a tick per waypoint (up to 24)
                    Rectangle {
                        id: msnTrack
                        visible: rail.hasMission
                        width: parent.width
                        height: 6
                        radius: 3
                        color: Theme.bgTrack
                        Rectangle {
                            height: parent.height
                            width: Math.max(rail.missionFrac > 0 ? 6 : 0, parent.width * rail.missionFrac)
                            radius: 3
                            color: navSec.mCol
                            Behavior on width { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                        }
                        Repeater {
                            model: Vehicle.missionCount > 2 && Vehicle.missionCount <= 24 ? Vehicle.missionCount - 2 : 0
                            delegate: Rectangle {
                                required property int index
                                x: Math.round(msnTrack.width * (index + 1) / (Vehicle.missionCount - 1))
                                width: 1
                                height: msnTrack.height
                                color: Theme.glassHud
                            }
                        }
                    }

                    RailRow {
                        objectName: "railWp"
                        visible: rail.navActive
                        label: "TO WP"
                        value: view.fmtDist(Vehicle.wpDist)
                        tip: "Distance to the active waypoint (NAV_CONTROLLER_OUTPUT)"
                    }
                    RailRow {
                        objectName: "railEte"
                        visible: rail.navActive && Vehicle.groundspeed > 0.5
                        label: "TIME TO WP"
                        value: view.fmtTime(Vehicle.wpDist / Vehicle.groundspeed)
                        tip: "Time to the active waypoint at the present ground speed"
                    }
                    RailRow {
                        visible: rail.navActive
                        label: "CROSS-TRACK"
                        value: (Vehicle.xtrackError >= 0 ? "+" : "−") + Math.abs(Vehicle.xtrackError).toFixed(1)
                        unit: "m"
                        valueColor: Math.abs(Vehicle.xtrackError) > 50 ? Theme.accentOrange : Theme.textMain
                        tip: "Distance from the planned track to the active waypoint"
                    }
                    RailRow {
                        objectName: "railHome"
                        label: "HOME"
                        value: (Vehicle.connected || Replay.loaded) && Vehicle.homeSet ? view.fmtDist(Vehicle.homeDistance) : "--"
                        arrow: Vehicle.homeSet ? view.relBearing(Vehicle.homeBearing) : NaN
                        tip: "Straight-line distance to home; the arrow points home, relative to the nose"
                    }
                    RailRow {
                        objectName: "railTarget"
                        visible: Target.active
                        label: "TARGET"
                        value: view.fmtDist(Target.distance)
                        valueColor: Theme.accentOrange
                        arrow: Target.relativeBearing
                        arrowColor: Theme.accentOrange
                        tip: "Distance to the GCS target; the arrow points at it, relative to the nose"
                    }

                    Rectangle { width: parent.width; height: 1; color: Theme.borderSection }

                    // The narrow side bar of a phone: one under the other, in full
                    Repeater {
                        model: view.single && !Vehicle.relativeMode ? [["LAT", Vehicle.lat.toFixed(6)], ["LON", Vehicle.lon.toFixed(6)]] : []
                        delegate: RailRow {
                            required property var modelData
                            label: modelData[0]
                            value: modelData[1]
                        }
                    }
                    // Compact side-by-side LAT · LON in GPS mode; 3-axis velocity rows in relative mode
                    Row {
                        visible: !Vehicle.relativeMode && !view.single
                        width: parent.width
                        spacing: 8
                        Repeater {
                            model: [["LAT", Vehicle.lat.toFixed(6)], ["LON", Vehicle.lon.toFixed(6)]]
                            delegate: Row {
                                required property var modelData
                                required property int index
                                width: (parent.width - 8) / 2
                                spacing: 5
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: parent.modelData[0]
                                    color: Theme.textMuted
                                    font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.7
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width - 26
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideRight
                                    text: parent.modelData[1]
                                    color: Theme.textMain
                                    font.family: Theme.fontData; font.pixelSize: Theme.px(11); font.weight: Font.Medium; font.features: { "tnum": 1 }
                                }
                            }
                        }
                    }

                    Repeater {
                        model: Vehicle.relativeMode ? [["VN · NORTH", Vehicle.vn], ["VE · EAST", Vehicle.ve], ["VD · DOWN", Vehicle.vd]] : []
                        delegate: RailRow {
                            required property var modelData
                            label: modelData[0]
                            value: (modelData[1] >= 0 ? "+" : "−") + Math.abs(modelData[1]).toFixed(2)
                            unit: "m/s"
                        }
                    }
                }

                // ── TRAFFIC: the nearest ADS-B aircraft ──
                RailSection {
                    id: trafficSec
                    objectName: "railTraffic"
                    foldable: true
                    visible: SysConfig.adsbEnabled && !Replay.loaded
                    title: "TRAFFIC"
                    readonly property int n: Math.min(4, Vehicle.nearestTraffic.length)
                    badge: Component {
                        Text {
                            text: Vehicle.nearestTraffic.length > 0 ? Vehicle.nearestTraffic.length + " ADS-B" : "ADS-B"
                            color: Theme.textDim
                            font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                        }
                    }

                    Text {
                        visible: trafficSec.n === 0
                        text: qsTr("No traffic reported")
                        color: Theme.textDim
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                    }
                    Column {
                        id: tfcCol
                        visible: trafficSec.n > 0
                        width: parent.width
                        spacing: 4
                        TfcRow { width: tfcCol.width; rowPad: 4; header: true; cells: ["CALLSIGN", "ALT (m)", "DIST (km)"] }
                        Repeater {
                            model: trafficSec.n
                            delegate: TfcRow {
                                required property int index
                                readonly property var t: Vehicle.nearestTraffic[index]
                                width: tfcCol.width
                                rowPad: 4
                                first: index === 0
                                last: index === trafficSec.n - 1
                                cells: t ? [t.callsign, t.alt, t.dist] : ["---", "---", "---"]
                            }
                        }
                    }
                }

                // ── CELLULAR LINK: serving cell of the LTE module (CORV_CELL_INFO) ──
                RailSection {
                    id: cellSec
                    objectName: "railCell"
                    foldable: true
                    readonly property var cr: Lte.cellRows
                    readonly property color cellColor: cr.changed ? Theme.accentOrange : Theme.textMain
                    visible: !Replay.loaded && !!cr.live
                    title: "CELLULAR LINK"
                    Repeater {
                        model: [["LTE CELL", cellSec.cr.cell, ""], ["FREQ · PCI", cellSec.cr.band, ""], ["RSSI", cellSec.cr.rssi, "dBm"],
                                ["RSRP · SINR", cellSec.cr.sig, "dBm · dB"], ["NEIGHBOURS", cellSec.cr.nb, ""],
                                ["CELL CHANGES", cellSec.cr.ho, ""], ["MAST DIST", cellSec.cr.dist, cellSec.cr.distUnit || ""]]
                        delegate: RailRow {
                            required property var modelData
                            label: modelData[0]
                            value: modelData[1] !== undefined ? String(modelData[1]) : "--"
                            unit: modelData[2]
                            valueColor: cellSec.cellColor
                        }
                    }
                }
            }
        }
    }

    // ── All 4 Hidden Lateral Slide-Out Drawers on the Left Edge (EKF STATUS · SENSORS · FFT · GCS OPTIONS) ──
    EkfPanel {
        x: Ekf.enabled ? 0 : -width
        visible: x > -width
        height: view.height
        z: 14
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
    }
    SensorsPanel {
        x: Sensors.enabled ? 0 : -width
        visible: x > -width
        height: view.height
        z: 14
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
    }
    FftPanel {
        x: Fft.enabled ? 0 : -width
        visible: x > -width
        height: view.height
        z: 14
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
    }
    GcsSidebar {
        id: side
        x: view.sidebarOpen ? 0 : -width
        y: 0
        height: view.height
        z: 14
        visible: x > -width
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
        onClearTrail: { Gcs.clearTrails(); miniMap.clearTrail(); scene.clearTrail() }
        onCloseRequested: view.sidebarOpen = false
    }

    Column {
        x: view.leftDrawerW
        // Drawn smaller where the four tabs do not fit (a phone at a large UI SCALE)
        readonly property real fit: Math.min(1, (view.height - 12) / Math.max(1, implicitHeight))
        scale: fit
        transformOrigin: Item.TopLeft
        y: Math.max(Math.min(Theme.gutter, view.height - height * fit - 6), Math.min(Math.round((view.height - height * fit) / 2), miniFrame.y - height * fit - 10))
        z: 16
        spacing: 6
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }

        // Operational drawer first (prominent), separated from engineering diagnostics
        EdgeTab {
            label: "GCS OPTIONS"
            primary: true
            tip: view.sidebarOpen ? "Close GCS OPTIONS" : "Open GCS OPTIONS"
            open: view.sidebarOpen
            onClicked: view.sidebarOpen = !view.sidebarOpen
        }
        Rectangle { width: 16; height: 1; x: 4; color: Theme.borderInput }
        EdgeTab {
            label: "EKF STATUS"
            tip: Ekf.enabled ? "Close EKF STATUS" : "Open EKF STATUS"
            open: Ekf.enabled
            onClicked: Ekf.enabled = !Ekf.enabled
        }
        EdgeTab {
            label: "SENSORS"
            tip: Sensors.enabled ? "Close SENSORS" : "Open SENSORS"
            open: Sensors.enabled
            onClicked: Sensors.enabled = !Sensors.enabled
        }
        EdgeTab {
            label: "FFT"
            tip: Fft.enabled ? "Close FFT" : "Open FFT"
            open: Fft.enabled
            onClicked: Fft.enabled = !Fft.enabled
        }
    }

    Connections {
        target: Gcs
        function onHudMessage(text, level) { hud.pushMessage(text, level) }
    }
}
