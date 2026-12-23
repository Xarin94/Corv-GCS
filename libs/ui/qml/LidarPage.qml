// SETUP → TOOLS → LIDAR (#subtab-lidar of index.html, LidarController.js):
// the Livox Mid-360 link, the navigation-quality gate, recording and the
// status; the mount relative to the autopilot IMU with its preview, the
// filters and the display. The logic is in LidarController (singleton Lidar).
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: page
    contentWidth: width
    contentHeight: flow.implicitHeight + 48
    clip: true
    ScrollBar.vertical: ScrollBar { }

    readonly property var c: Lidar.cfg
    readonly property bool dji: c.source === "dji"
    readonly property bool meshed: dji && c.drawAs !== "points"

    // A .cfg-row of the Electron page: the label over its controls
    component Field: Column {
        property string label
        default property alias content: slot.data
        width: parent ? parent.width : 320
        spacing: 5
        CfgLabel { width: parent.width; text: Theme.tr(parent.label); wrapMode: Text.Wrap; visible: text.length > 0 }
        Row { id: slot; spacing: 6 }
    }
    component Num: CfgInput {
        property string key
        property string tip
        numeric: true
        width: 96
        text: String(page.c[key])
        onCommitted: (t) => Lidar.setField(key, t)
        HoverTip { text: parent.tip }
    }

    Flow {
        id: flow
        x: Theme.pageGap; y: Theme.pageGap
        width: page.width - 2 * Theme.pageGap
        spacing: 21

        SetupPanel {
            title: page.dji ? "LIDAR · DJI OBSTACLE MAP" : "LIDAR · LIVOX MID-360"
            Field {
                label: "SOURCE"
                CfgSelect {
                    width: 300
                    options: [{ value: "livox", label: "Livox Mid-360 on the network" }, { value: "dji", label: "DJI aircraft, obstacle map of its telemetry" }]
                    value: page.c.source
                    onPicked: (v) => Lidar.setField("source", v)
                }
            }
            Field {
                label: "POINT CLOUD"
                CfgCheck {
                    width: 300
                    text: "Connect to the LiDAR and draw the 3D map"
                    checked: Lidar.enabled
                    onToggled: (on) => { Lidar.setEnabled(on); checked = Qt.binding(() => Lidar.enabled) }
                }
            }
            Field {
                visible: page.dji
                label: "DIRECTIONS"
                CfgSelect {
                    width: 300
                    options: [{ value: "all", label: "All around (cameras and LiDAR)" }, { value: "front", label: "Field of the LiDAR only (60° ahead)" }]
                    value: page.c.djiFrontOnly ? "front" : "all"
                    onPicked: (v) => Lidar.setField("djiFrontOnly", v === "front")
                }
            }
            Field {
                visible: page.dji
                label: "DRAW ONLY WHILE TURNING SLOWER THAN (°/s)"
                Num { key: "djiMaxTurn"; tip: "In a fast turn the map and the heading arrive apart, and the points land in the wrong direction. 0 = always draw" }
            }
            Field {
                visible: !page.dji
                label: "LIDAR IP"
                CfgInput { width: 160; text: page.c.lidarIp; placeholderText: "192.168.1.1XX (XX = S/N)"; onCommitted: (t) => Lidar.setField("lidarIp", t) }
            }
            Field {
                visible: !page.dji
                label: "HOST IP (POINT DESTINATION)"
                CfgSelect {
                    width: 300
                    options: Lidar.hostOptions
                    value: page.c.hostIp
                    onPicked: (v) => Lidar.setField("hostIp", v)
                }
            }
            Field {
                visible: !page.dji
                label: "POINT FORMAT"
                CfgSelect {
                    width: 300
                    options: [{ value: "1", label: "Cartesian 32-bit (mm) · ~24 Mbit/s" }, { value: "2", label: "Cartesian 16-bit (cm) · ~14 Mbit/s" }]
                    value: String(page.c.dataType)
                    onPicked: (v) => Lidar.setField("dataType", v)
                }
            }
            Field {
                visible: !page.dji
                label: "TELEMETRY LAG (ms)"
                Num { key: "lagMs"; tip: "How much later than the point packets the telemetry reaches the GCS" }
            }
            Field {
                label: "ACCUMULATE ONLY WITH"
                Column {
                    spacing: 6
                    CfgSelect {
                        width: 300
                        options: [{ value: "3", label: "GPS 3D fix or better" }, { value: "4", label: "DGPS or better" },
                                  { value: "5", label: "RTK float or better" }, { value: "6", label: "RTK fixed" }]
                        value: String(page.c.minFix)
                        onPicked: (v) => Lidar.setField("minFix", v)
                    }
                    Row {
                        spacing: 6
                        CfgLabel { anchors.verticalCenter: parent.verticalCenter; text: qsTr("SATS ≥") }
                        Num { key: "minSats"; width: 70; tip: "Minimum satellites" }
                        CfgLabel { anchors.verticalCenter: parent.verticalCenter; text: qsTr("HDOP ≤") }
                        Num { key: "maxHdop"; width: 70; tip: "Maximum HDOP" }
                    }
                    CfgCheck {
                        visible: !page.dji
                        width: 300
                        text: "EKF healthy (position flags + variances)"
                        checked: !!page.c.requireEkf
                        onToggled: (on) => Lidar.setField("requireEkf", on)
                    }
                }
            }
            Field {
                label: "LIVE POINTS (NOT GEOREFERENCED) FADE AFTER (s)"
                Num { key: "liveSeconds"; ToolTip.text: qsTr("Without a usable position the scan is still shown around the aircraft, then fades"); ToolTip.visible: hovered; ToolTip.delay: 600 }
            }
            Field {
                label: "RECORD RAW POINTS (.PLY)"
                CfgCheck {
                    width: 300
                    text: "Stream every point to data/lidar/raw-*.ply"
                    checked: !!page.c.recordRaw
                    onToggled: (on) => Lidar.setField("recordRaw", on)
                }
            }
            Row {
                spacing: 6
                GcsButton { width: 157; height: 29; text: "CLEAR MAP"; onClicked: Lidar.clearMap() }
                GcsButton { width: 157; height: 29; text: "SAVE MAP .PLY"; onClicked: Lidar.saveMap() }
            }
            Field {
                label: "STATUS"
                Text {
                    width: 320
                    text: Theme.tr(Lidar.statusText)
                    textFormat: Text.StyledText
                    wrapMode: Text.Wrap
                    color: Theme.textMutedBright
                    font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                    lineHeight: 1.5
                }
            }
            CfgNote {
                opacity: 0.6
                font.pixelSize: Theme.px(11)
                text: page.dji ? qsTr("Only in flight, and the height of the aircraft only: 72 directions of 5° around it, ten times a second, plus the ground below. It is the map DJI makes from its cameras and its LiDAR, not the points of the LiDAR. Yaw and climb slowly to fill the cloud.")
                               : qsTr("Livox SDK2 over UDP: the LiDAR must reach this host on ports 56101 / 56201 / 56301 / 56401 through the LAN bridge. Raise SR_POSITION and SR_EXTRA1 to 10 Hz for a sharper map.")
            }
        }

        SetupPanel {
            title: page.dji ? "FILTERS" : "MOUNT & FILTERS"
            Field {
                visible: !page.dji
                label: "MOUNT ATTITUDE VS IMU (ROLL / PITCH / YAW °)"
                Column {
                    spacing: 6
                    Row {
                        spacing: 6
                        Num { id: mRoll; key: "mountRoll" }
                        Num { id: mPitch; key: "mountPitch" }
                        Num { id: mYaw; key: "mountYaw" }
                    }
                    CfgSelect {
                        width: 300
                        options: [{ value: "", label: "Preset…" }, { value: "0,0,0", label: "Upright, connector aft (Z up)" },
                                  { value: "180,0,0", label: "Inverted under the belly (Z down)" }, { value: "180,0,90", label: "Inverted, rotated 90°" },
                                  { value: "0,-45,0", label: "Upright, nose-down 45°" }, { value: "0,-90,0", label: "Forward-looking (Z fwd)" }]
                        value: ""
                        onPicked: (v) => { if (v) Lidar.applyPreset(v); currentIndex = 0 }
                    }
                }
            }
            Field {
                visible: !page.dji
                label: "LEVER ARM IMU → LIDAR (X FWD / Y RIGHT / Z DOWN, m)"
                Num { id: lX; key: "leverX"; tip: "X forward" }
                Num { id: lY; key: "leverY"; tip: "Y right" }
                Num { id: lZ; key: "leverZ"; tip: "Z down" }
            }
            Field {
                visible: !page.dji
                label: "MOUNT PREVIEW"
                Rectangle {
                    width: 320; height: 210
                    radius: 4
                    color: Theme.bgRecessed
                    border.color: Theme.borderSubtle
                    border.width: Theme.hairline
                    HoverTip { text: "The vehicle (nose forward, fin on top), the LiDAR at its lever arm with its axes (X red, Y green, Z blue) and the zone it scans" }
                    // From the inputs as they are typed, before they are applied
                    MountPreview {
                        anchors.fill: parent
                        ink: Theme.textMutedBright
                        mount: [parseFloat(mRoll.text) || 0, parseFloat(mPitch.text) || 0, parseFloat(mYaw.text) || 0]
                        lever: [parseFloat(lX.text) || 0, parseFloat(lY.text) || 0, parseFloat(lZ.text) || 0]
                        zone: ({ type: "band", elMin: -7, elMax: 52 })
                        caption: "Livox Mid-360 · 360° × −7…+52°"
                    }
                }
            }
            Field {
                visible: !page.dji
                label: "MIN RANGE — DISCARD CLOSER THAN (m)"
                Num { key: "minRange"; tip: "Returns closer than this are false echoes from the airframe" }
                CfgNote { width: 200; anchors.verticalCenter: parent.verticalCenter; text: qsTr("rudder, landing gear, antennas in the field of view") }
            }
            Field {
                label: "MAX RANGE (m)"
                Num { key: "maxRange"; tip: "Maximum range" }
            }
            Field {
                label: "VOXEL SIZE (m) / MAX POINTS"
                Num { key: "voxel"; tip: "One point kept per voxel" }
                Num { key: "maxPoints"; width: 120; tip: "Map capacity" }
            }
            Field {
                visible: !page.dji
                label: "NOISE FILTER"
                CfgCheck {
                    width: 300
                    text: "Drop points the LiDAR tags as noise"
                    checked: !!page.c.dropNoise
                    onToggled: (on) => Lidar.setField("dropNoise", on)
                }
            }
            Field {
                visible: page.dji
                label: "READINGS THAT HAVE TO AGREE"
                Num { key: "djiConfirm"; width: 70; tip: "One reading can be wrong: a point is the mean of its zone, and is kept when this many at different moments have fallen in it. 1 = keep every one" }
                CfgNote { width: 224; anchors.verticalCenter: parent.verticalCenter; text: qsTr("for the points; the mesh has its MIN SAMPLES") }
            }
            Field {
                visible: page.dji
                label: "DRAW AS"
                CfgSelect {
                    width: 300
                    tip: "The mesh averages the returns by zones and joins those of nearby heights with the slope they show: from one height a low strip, from more the fronts and the roofs"
                    options: [{ value: "points", label: "Points" }, { value: "mesh", label: "3D mesh, averaged from the points" },
                              { value: "both", label: "Points and 3D mesh" }]
                    value: page.c.drawAs
                    onPicked: (v) => Lidar.setField("drawAs", v)
                }
            }
            Field {
                visible: page.meshed
                label: "MESH CELL (m) / MIN SAMPLES"
                Num { key: "meshCell"; width: 70; tip: "Size of the voxels the points are averaged in. Another one makes the mesh again from the points kept" }
                Num { key: "meshSamples"; width: 70; tip: "How much a zone must have been seen to be drawn, three readings counting one: more leaves out what was seen only in passing" }
            }
            Field {
                visible: page.meshed
                label: "MESH FROM A FIELD OF (°)"
                Num { key: "djiMeshField"; width: 70; tip: "360 = all around. Less: only these directions, half on each side of the nose, and the ground below make the mesh: the LiDAR of the aircraft sees 60°, the rest comes from the cameras" }
                CfgNote { width: 224; anchors.verticalCenter: parent.verticalCenter; text: qsTr("0.5 to 25 m, and never while turning faster than 10°/s") }
            }
            Field {
                visible: page.meshed
                label: "MESH COLOR"
                CfgSelect {
                    width: 300
                    options: [{ value: "height", label: "Height" }, { value: "distance", label: "Distance from the vehicle" },
                              { value: "rough", label: "Roughness" }, { value: "gray", label: "Grey lines" }]
                    value: page.c.meshColor
                    onPicked: (v) => Lidar.setField("meshColor", v)
                }
            }
            Field {
                label: "COLOR BY / POINT SIZE (px)"
                Column {
                    spacing: 6
                    Row {
                        spacing: 6
                        CfgSelect {
                            width: 200
                            options: [{ value: "height", label: "Height" }, { value: "intensity", label: "Reflectivity" }]
                            value: page.c.colorMode
                            onPicked: (v) => Lidar.setField("colorMode", v)
                        }
                        Num { key: "pointSize"; width: 70; tip: "Point size in pixels" }
                    }
                    CfgCheck {
                        width: 300
                        text: "Draw through the terrain mesh (the 30 m elevation model is coarser than the LiDAR)"
                        checked: !!page.c.overTerrain
                        onToggled: (on) => Lidar.setField("overTerrain", on)
                    }
                }
            }
            CfgNote {
                visible: !page.dji
                opacity: 0.6
                font.pixelSize: Theme.px(11)
                text: qsTr("Angles are ZYX Euler of the LiDAR body relative to the aircraft body (FRD). The Mid-360 sees 360° × (−7°…+52°): mounted flat under the belly it is blind straight down, tilt it to close the gap.")
            }
        }
    }
}
