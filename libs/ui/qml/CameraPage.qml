// SETUP → VEHICLE SETUP → CAMERA: where the FPV picture comes from (FpvController) and how
// the camera sits on the vehicle, for the points located on it (CameraGeoController).
// Values persist in fpv-settings and camera-geo (SysConfig.h).
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Flickable {
    id: page
    objectName: "cameraPage"
    contentWidth: width
    contentHeight: flow.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar { }

    readonly property bool rtsp: Fpv.source === "rtsp" || Fpv.source === "auto"
    readonly property bool djiLive: Fpv.source === "dji-live" || Fpv.source === "auto"

    component Val: Text {
        width: parent ? parent.width : 185
        wrapMode: Text.Wrap
        color: Theme.textMain
        font.family: Theme.fontData
        font.pixelSize: 11
        lineHeight: 1.4
    }
    component NumField: CfgInput {
        width: 96
        numeric: true
    }
    /// A number of CAMERA GEOLOCATION: [label, field, default, min, max, tip]
    component GeoRow: SysRow {
        id: geoRow
        required property var spec
        label: spec[0]
        tip: spec[5]
        NumField {
            id: geoField
            text: page.jsonNum("camera-geo", geoRow.spec[1], geoRow.spec[2])
            onCommitted: (t) => {
                const v = parseFloat(t.replace(",", "."))
                if (!isNaN(v)) SysConfig.setJsonField("camera-geo", geoRow.spec[1], Math.max(geoRow.spec[3], Math.min(geoRow.spec[4], v)))
                text = page.jsonNum("camera-geo", geoRow.spec[1], geoRow.spec[2])
            }
            // Changed from elsewhere (a test, another field's clamp): shown at once
            Connections {
                target: SysConfig
                function onJsonFieldChanged(key) { if (key === "camera-geo") geoField.text = page.jsonNum("camera-geo", geoRow.spec[1], geoRow.spec[2]) }
            }
        }
    }

    function jsonNum(key, field, def) { return String(SysConfig.jsonField(key, field, def)) }

    Flow {
        id: flow
        x: 24; y: 24
        width: page.width - 48
        spacing: 21

        SysPanel {
            title: "FPV CAMERA STREAM"
            objectName: "fpvPanel"
            SysRow {
                label: "SOURCE"
                CfgSelect {
                    width: parent.width
                    options: [{ value: "dji-live", label: "DJI Fly live stream (USB)" },
                              { value: "rtsp", label: "RTSP camera" },
                              { value: "auto", label: "Auto" },
                              { value: "dji-usb", label: "DJI controller screen (USB)" }]
                    value: Fpv.source
                    onPicked: (v) => SysConfig.setJsonField("fpv-settings", "source", v)
                }
            }
            SysRow {
                visible: page.rtsp
                label: "IP ADDRESS"
                CfgInput { width: parent.width; text: String(SysConfig.jsonField("fpv-settings", "ip", "192.168.144.25")); onCommitted: (t) => SysConfig.setJsonField("fpv-settings", "ip", t) }
            }
            SysRow {
                visible: page.rtsp
                label: "RTSP PORT"
                NumField { text: page.jsonNum("fpv-settings", "port", 8554); onCommitted: (t) => { const v = parseInt(t); if (!isNaN(v)) SysConfig.setJsonField("fpv-settings", "port", v) } }
            }
            SysRow {
                visible: page.rtsp
                label: "STREAM PATH"
                CfgInput { width: parent.width; text: String(SysConfig.jsonField("fpv-settings", "path", "/main.264")); onCommitted: (t) => SysConfig.setJsonField("fpv-settings", "path", t) }
            }
            SysRow {
                label: "TARGET FPS"
                NumField { text: page.jsonNum("fpv-settings", "fps", 30); onCommitted: (t) => { const v = parseInt(t); if (!isNaN(v)) SysConfig.setJsonField("fpv-settings", "fps", Math.max(1, Math.min(60, v))) } }
            }
            SysRow {
                label: "ADDRESS"
                stack: true
                // Read only, and can be copied: for DJI Fly it is the one to write there
                TextEdit {
                    width: parent.width
                    text: Fpv.url
                    readOnly: true
                    selectByMouse: true
                    wrapMode: TextEdit.WrapAnywhere
                    color: Theme.textMain
                    selectionColor: Theme.accentBlue
                    font.family: Theme.fontData
                    font.pixelSize: 11
                }
            }
            SysRow {
                label: "STREAM"
                Val {
                    text: Theme.tr(!Fpv.available ? "this build has no video decoder"
                        : Fpv.connected ? Fpv.streamInfo : Fpv.connecting ? "connecting…" : "off")
                }
            }
            SysRow {
                visible: page.djiLive
                note: "DJI Fly live stream: the camera's picture alone, without the figures of DJI Fly. 1. Connect the controller with the USB cable and press FPV, at the bottom right of the flight screen. 2. In DJI Fly, Transmission, Live Streaming Platforms, RTMP: write the address above and start the stream."
            }
            SysRow {
                visible: Fpv.source === "auto"
                note: "Auto: the live stream of DJI Fly while the telemetry of its controller comes over the USB cable, the RTSP camera otherwise."
            }
            SysRow {
                visible: Fpv.source === "dji-usb"
                note: "DJI controller screen: nothing to start in DJI Fly, which has to stay in front, but its figures and buttons are on the picture."
            }
            SysRow {
                visible: page.rtsp
                note: "RTSP camera: the network adapter needs a static IP in the camera's subnet, 192.168.144.x for SIYI."
            }
            SysRow { note: "TARGET FPS is the most frames shown a second: a stream that sends more is decoded in full and thinned out." }
        }

        SysPanel {
            title: "CAMERA GEOLOCATION"
            objectName: "camGeoPanel"
            SysRow {
                label: "CLICK TO LOCATE"
                CfgCheck {
                    width: parent.width
                    text: "A click on the picture marks the ground"
                    checked: CamGeo.enabled
                    onToggled: (c) => SysConfig.setJsonField("camera-geo", "enabled", c)
                }
            }
            SysRow { sub: "MOUNT · FIXED TO THE AIRFRAME" }
            GeoRow { spec: ["TILT (°)", "pitch", 0, -90, 90, "The optical axis against the nose: up +, down −. 0 looks ahead, −90 straight down"] }
            GeoRow { spec: ["PAN (°)", "yaw", 0, -180, 180, "The optical axis to the right of the nose +, to the left −"] }
            GeoRow { spec: ["ROLL (°)", "roll", 0, -180, 180, "The picture turned clockwise +, seen from behind the camera"] }
            SysRow { sub: "LENS" }
            GeoRow { spec: ["HORIZONTAL FOV (°)", "hfov", 81, 1, 170, "Angle of view across the picture at the zoom in use. SIYI A8 mini: 81°. With a distortion term, the one of the focal length: 2·atan(width / 2·fx)"] }
            GeoRow { spec: ["DISTORTION K1", "k1", 0, -1, 1, "Radial distortion on the normalised image coordinates (OpenCV k1): negative for barrel, 0 for none"] }
            SysRow { sub: "TIMING AND GROUND" }
            GeoRow { spec: ["VIDEO DELAY (ms)", "latency", 150, 0, 3000, "How much later the picture arrives than the telemetry: the frame is matched with the attitude and position of that moment"] }
            SysRow {
                label: "GROUND"
                tip: "Where the ray from the camera stops"
                CfgSelect {
                    id: geoGround
                    width: parent.width
                    options: [{ value: "terrain", label: "Elevation data (GLO-30)" },
                              { value: "home", label: "Flat, at the home altitude" }]
                    value: String(SysConfig.jsonField("camera-geo", "ground", "terrain"))
                    onPicked: (v) => SysConfig.setJsonField("camera-geo", "ground", v)
                    Connections {
                        target: SysConfig
                        function onJsonFieldChanged(key) { if (key === "camera-geo") geoGround.value = String(SysConfig.jsonField("camera-geo", "ground", "terrain")) }
                    }
                }
            }
            GeoRow { spec: ["MAX RANGE (m)", "maxRange", 5000, 100, 30000, "Beyond this distance a click on the picture finds no ground"] }
            SysRow { sub: "ERROR ESTIMATE" }
            GeoRow { spec: ["ATTITUDE (±°)", "attSigma", 1, 0, 20, "How far off the camera's pointing may be (attitude, mount, delay): the point is located again tilted and panned by this much"] }
            GeoRow { spec: ["TERRAIN (±m)", "terrainSigma", 10, 0, 200, "Height error of the elevation data: GLO-30 about 4 m in the open, more under trees (SRTM about 10 m)"] }
            SysRow {
                label: "TELEMETRY"
                stack: true
                Val {
                    text: CamGeo.attitudeHz > 0 || CamGeo.positionHz > 0
                          ? qsTr("attitude %1 Hz · position %2 Hz").arg(CamGeo.attitudeHz.toFixed(0)).arg(CamGeo.positionHz.toFixed(0))
                          : qsTr("no telemetry")
                }
            }
            SysRow { label: "LAST POINT"; stack: true; Val { objectName: "camGeoLast"; text: Theme.tr(CamGeo.lastText || "—") } }
            SysRow {
                label: "MARKS"
                Row {
                    spacing: 10
                    Val { width: 40; anchors.verticalCenter: parent.verticalCenter; text: String(CamGeo.count) }
                    GcsButton { text: "DELETE ALL"; visible: CamGeo.count > 0; onClicked: CamGeo.clear() }
                }
            }
            SysRow { note: "With the FPV stream on, a click on the picture follows the ray through that pixel down to the ground and marks the point (P1, P2...) on the maps and in the list on the flight screen. The marks are drawn back on the picture with the pose of every frame: one that stays on its object while the vehicle turns and climbs says the mount, angle of view and delay are right; one that slides ahead of the motion or lags behind it means the delay is off. The error radius adds the attitude and terrain errors above, not the GPS's." }
        }
    }
}
