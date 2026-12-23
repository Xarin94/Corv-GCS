// SETUP → VEHICLE SETUP → DRONE ID: Remote ID (OpenDroneID, ASTM F3411 /
// ASD-STAN EN 4709-002). The broadcast on the Wi-Fi of the board switched on and
// off (DID_ENABLE, DID_WIFI_MODE of the S31 ArduPilot port), the identity sent to
// the vehicle and read back (RemoteId: OPEN_DRONE_ID_* messages and
// @SYS/persistent.parm) and every DID_ parameter (SetupCfg).
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: page
    contentWidth: width
    contentHeight: flow.implicitHeight + 2 * Theme.pageGap
    clip: true
    ScrollBar.vertical: ScrollBar { }

    readonly property var names: ["DID_ENABLE", "DID_MAVPORT", "DID_CANDRIVER", "DID_OPTIONS", "DID_BARO_ACC", "DID_EU_CAT",
                                  "DID_EU_CLASS", "DID_OPL_TYPE", "DID_WIFI_MODE", "DID_WIFI_TX", "DID_WIFI_PWR"]
    function p(name) { return SetupCfg.paramRev >= 0 ? SetupCfg.param(name) : undefined }
    readonly property var enableNow: p("DID_ENABLE")
    readonly property var wifiNow: p("DID_WIFI_MODE")
    readonly property var optionsNow: p("DID_OPTIONS")
    readonly property var txNow: p("DID_WIFI_TX")
    readonly property var stored: RemoteId.stored
    readonly property var opCheck: RemoteId.checkOperatorId(opIn.text)

    readonly property var uaTypes: [{ value: "0", label: "Undeclared" }, { value: "1", label: "Aeroplane (fixed wing)" },
        { value: "2", label: "Helicopter or multirotor" }, { value: "3", label: "Gyroplane" }, { value: "4", label: "Hybrid lift (VTOL)" },
        { value: "5", label: "Ornithopter" }, { value: "6", label: "Glider" }, { value: "7", label: "Kite" }, { value: "8", label: "Free balloon" },
        { value: "9", label: "Captive balloon" }, { value: "10", label: "Airship" }, { value: "11", label: "Free fall / parachute" },
        { value: "12", label: "Rocket" }, { value: "13", label: "Tethered powered aircraft" }, { value: "14", label: "Ground obstacle" },
        { value: "15", label: "Other" }]
    readonly property var idTypes: [{ value: "1", label: "Serial number (ANSI/CTA-2063-A)" }, { value: "2", label: "CAA registration" },
                                    { value: "3", label: "UTM assigned UUID" }, { value: "4", label: "Specific session ID" }]

    // A value row: label above the text when it does not fit beside it
    component InfoRow: Column {
        property string label
        property string value: "--"
        property color valueColor: Theme.textMain
        width: parent ? parent.width : 320
        spacing: 2
        CfgLabel { text: Theme.tr(parent.label) }
        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: Theme.tr(parent.value)
            color: parent.valueColor
            font.family: Theme.fontData
            font.pixelSize: Theme.px(11)
        }
    }

    // Read once when the page opens on a vehicle whose DID_ parameters are not known yet
    onVisibleChanged: if (visible && Vehicle.connected && enableNow === undefined) readAll()
    function readAll() {
        SetupCfg.readParams(names, "DRONE ID")
        RemoteId.readStored()
    }

    readonly property string stateText: {
        if (!Vehicle.connected) return "No vehicle connected"
        if (enableNow === undefined) return "Not read yet (READ DRONE ID PARAMS)"
        if (enableNow < 0.5) return "OFF"
        if (wifiNow === undefined) return "ON · external transmitter (DID_MAVPORT / DID_CANDRIVER)"
        if (wifiNow === 1) return "ON · Wi-Fi Remote ID, no Wi-Fi telemetry"
        if (wifiNow === 2) return "ON · Wi-Fi Remote ID and telemetry"
        return "ON · no Wi-Fi broadcast (DID_WIFI_MODE 0): external transmitter only"
    }
    readonly property bool broadcasting: enableNow === 1 && wifiNow !== undefined && wifiNow > 0

    onOptionsNowChanged: if (optionsNow !== undefined) {
        enforceChk.checked = (optionsNow & 1) !== 0
        nonGpsChk.checked = (optionsNow & 2) !== 0
        lockChk.checked = (optionsNow & 4) !== 0
    }
    onTxNowChanged: if (txNow !== undefined) {
        nanChk.checked = (txNow & 1) !== 0
        beaconChk.checked = (txNow & 2) !== 0
    }
    onStoredChanged: {
        if (!stored.any) return
        if (stored.uasId && !uasIn.activeFocus) uasIn.text = stored.uasId
        if (stored.idType > 0) idSel.value = String(stored.idType)
        if (stored.uasId) uaSel.value = String(stored.uaType)
        if (stored.operatorId && !opIn.activeFocus) opIn.text = stored.operatorId
        if (stored.selfId && !selfIn.activeFocus) selfIn.text = stored.selfId
    }

    function writeAll() {
        const opts = (Math.round(optionsNow || 0) & ~15) | (enforceChk.checked ? 1 : 0) | (nonGpsChk.checked ? 2 : 0) | (lockChk.checked ? 4 : 0)
        const all = {
            DID_ENABLE: enableSel.value, DID_MAVPORT: mavSel.value, DID_CANDRIVER: canSel.value, DID_OPTIONS: opts,
            DID_BARO_ACC: baroIn.text, DID_EU_CAT: catSel.value, DID_EU_CLASS: classSel.value, DID_OPL_TYPE: oplSel.value,
            DID_WIFI_MODE: wifiSel.value, DID_WIFI_TX: (nanChk.checked ? 1 : 0) | (beaconChk.checked ? 2 : 0), DID_WIFI_PWR: pwrIn.text
        }
        // Only what this firmware has: an S31 build without Wi-Fi Remote ID, or another board, lacks some
        const values = {}
        for (const k in all) if (page.p(k) !== undefined) values[k] = all[k]
        if (Object.keys(values).length === 0) {
            SetupCfg.readParams(names, "DRONE ID")
            return
        }
        SetupCfg.writeParams(values, "DRONE ID", "Written %1 Drone ID parameters")
    }

    Flow {
        id: flow
        x: Theme.pageGap; y: Theme.pageGap
        width: page.width - 2 * Theme.pageGap
        spacing: 21

        SetupPanel {
            title: "BROADCAST ON THIS BOARD"
            InfoRow { label: "STATE"; value: page.stateText; valueColor: page.broadcasting ? Theme.accentGreen : Theme.textMain }
            ParamSelect {
                id: wifiSel
                label: "WI-FI USE"
                param: "DID_WIFI_MODE"
                fallback: "2"
                fieldWidth: 200
                options: [{ value: "0", label: "Telemetry only" }, { value: "1", label: "Remote ID only" },
                          { value: "2", label: "Telemetry and Remote ID" }]
            }
            CfgCheck { id: nanChk; width: parent.width; text: "WI-FI NAN"; checked: true; onToggled: (v) => checked = v; tip: "Neighbour Awareness Networking frames: phones with Wi-Fi Aware" }
            CfgCheck { id: beaconChk; width: parent.width; text: "WI-FI BEACON"; checked: true; onToggled: (v) => checked = v; tip: "Remote ID in the beacons of the board: every phone that scans Wi-Fi" }
            ParamField { id: pwrIn; label: "TX POWER (dBm)"; param: "DID_WIFI_PWR"; decimals: 0; fallback: "17"; fieldWidth: 80 }
            Row {
                spacing: 6
                GcsButton {
                    width: 157; height: 29; primary: true
                    text: "ENABLE BROADCAST"
                    enabled: Vehicle.connected && !RemoteId.busy
                    onClicked: RemoteId.setBroadcast(true, wifiSel.value === "1" ? 1 : 2)
                }
                GcsButton {
                    width: 157; height: 29
                    text: "DISABLE BROADCAST"
                    enabled: Vehicle.connected && !RemoteId.busy
                    onClicked: RemoteId.setBroadcast(false, 0)
                }
            }
            CfgNote {
                text: Theme.tr("ENABLE writes DID_ENABLE 1 and the Wi-Fi use above, DISABLE writes 0 to both; the board applies them at the next reboot, offered right after. Remote ID only leaves the Wi-Fi without telemetry: keep another link (USB, radio, LTE). In the EU the limit is 20 dBm EIRP, antenna gain included.")
            }
        }

        SetupPanel {
            title: "IDENTITY"
            CfgRow { label: "UA TYPE"; CfgSelect { id: uaSel; width: 200; options: page.uaTypes; value: "2"; onPicked: (v) => value = v } }
            CfgRow { label: "ID TYPE"; CfgSelect { id: idSel; width: 200; options: page.idTypes; value: "1"; onPicked: (v) => value = v } }
            CfgRow {
                label: page.stored.locked ? "UAS ID (LOCKED)" : "UAS ID"
                CfgInput { id: uasIn; width: 200; maximumLength: 20; enabled: !page.stored.locked; placeholderText: qsTr("Serial number, 20 characters at most") }
            }
            CfgRow {
                label: "OPERATOR ID"
                CfgInput { id: opIn; width: 200; maximumLength: 20; placeholderText: "ITA...-xxx" }
            }
            CfgNote {
                visible: !page.opCheck.empty
                text: Theme.tr(page.opCheck.message)
                color: page.opCheck.checksumOk ? Theme.accentGreen
                     : (page.opCheck.tooLong || (page.opCheck.checked && !page.opCheck.checksumOk)) ? Theme.statusRed : Theme.textMuted
            }
            CfgRow {
                label: "SELF ID"
                CfgInput { id: selfIn; width: 200; maximumLength: 23; placeholderText: qsTr("Optional, 23 characters") }
            }
            InfoRow {
                label: "ON THE VEHICLE"
                value: !page.stored.read ? "Not read yet"
                     : !page.stored.supported ? "Nothing stored, or kept only until the next boot"
                     : !page.stored.any ? "Nothing stored"
                     : ["UAS ID " + (page.stored.uasId || "--") + (page.stored.locked ? " (locked)" : ""),
                        "operator ID " + (page.stored.operatorId || "--"), "self ID " + (page.stored.selfId || "--")].join(" · ")
            }
            Row {
                spacing: 6
                GcsButton { width: 104; height: 29; text: "READ"; enabled: Vehicle.connected && !RemoteId.busy; onClicked: RemoteId.readStored() }
                GcsButton {
                    width: 104; height: 29; primary: true
                    text: "SEND"
                    enabled: Vehicle.connected && !RemoteId.busy
                    onClicked: RemoteId.sendIds(Number(idSel.value), Number(uaSel.value), uasIn.text, opIn.text, selfIn.text)
                }
                GcsButton {
                    width: 104; height: 29
                    text: "FORGET"
                    tip: "Remove the identity stored on the vehicle (DID_OPTIONS bit 3)"
                    enabled: Vehicle.connected && !RemoteId.busy
                    onClicked: RemoteId.forgetStored()
                }
            }
            CfgNote {
                visible: RemoteId.status.length > 0
                text: Theme.tr(RemoteId.status)
                color: RemoteId.statusOk ? Theme.accentGreen : Theme.textMuted
            }
            CfgNote {
                text: Theme.tr("Type the operator registration number with its 3 secret characters (-xxx): they check it here and are never sent. The vehicle keeps the identity across reboots; an empty field leaves what it has.")
            }
        }

        SetupPanel {
            title: "CLASSIFICATION AND OPERATOR"
            ParamSelect {
                id: catSel
                label: "EU CATEGORY"
                param: "DID_EU_CAT"
                fallback: "0"
                options: [{ value: "0", label: "Undeclared" }, { value: "1", label: "Open" }, { value: "2", label: "Specific" },
                          { value: "3", label: "Certified" }]
            }
            ParamSelect {
                id: classSel
                label: "EU CLASS"
                param: "DID_EU_CLASS"
                fallback: "0"
                options: [{ value: "0", label: "Undeclared (privately built)" }, { value: "1", label: "C0" }, { value: "2", label: "C1" },
                          { value: "3", label: "C2" }, { value: "4", label: "C3" }, { value: "5", label: "C4" }, { value: "6", label: "C5" },
                          { value: "7", label: "C6" }]
            }
            ParamSelect {
                id: oplSel
                label: "OPERATOR LOCATION"
                param: "DID_OPL_TYPE"
                fallback: "1"
                options: [{ value: "0", label: "Sent by the GCS" }, { value: "1", label: "Takeoff point" }]
            }
            CfgCheck { id: enforceChk; width: parent.width; text: "BLOCK ARMING UNTIL REMOTE ID IS COMPLETE"; onToggled: (v) => checked = v; tip: "DID_OPTIONS bit 0" }
            CfgCheck { id: nonGpsChk; width: parent.width; text: "ACCEPT A POSITION WITHOUT GPS"; onToggled: (v) => checked = v; tip: "DID_OPTIONS bit 1: no emergency status when flying without a GPS fix" }
            CfgCheck {
                id: lockChk
                width: parent.width
                text: "LOCK THE UAS ID AT ITS FIRST RECEPTION"
                onToggled: (v) => checked = v
                tip: "DID_OPTIONS bit 2: afterwards only erasing the NVS partition of the board changes it"
            }
            CfgNote {
                text: Theme.tr("This GCS does not send its own position: with Sent by the GCS another ground station must send it, else the vehicle has no operator location. Takeoff point uses the position at arming.")
            }
        }

        SetupPanel {
            title: "EXTERNAL TRANSMITTER"
            ParamSelect {
                id: enableSel
                label: "REMOTE ID (DID_ENABLE)"
                param: "DID_ENABLE"
                fallback: "0"
                options: [{ value: "0", label: "Disabled" }, { value: "1", label: "Enabled" }]
            }
            ParamSelect {
                id: mavSel
                label: "MAVLINK PORT"
                param: "DID_MAVPORT"
                fallback: "-1"
                options: [{ value: "-1", label: "None" }, { value: "0", label: "Serial0" }, { value: "1", label: "Serial1" },
                          { value: "2", label: "Serial2" }, { value: "3", label: "Serial3" }, { value: "4", label: "Serial4" },
                          { value: "5", label: "Serial5" }, { value: "6", label: "Serial6" }]
            }
            ParamSelect {
                id: canSel
                label: "DRONECAN DRIVER"
                param: "DID_CANDRIVER"
                fallback: "0"
                options: [{ value: "0", label: "None" }, { value: "1", label: "Driver 1" }, { value: "2", label: "Driver 2" }]
            }
            ParamField { id: baroIn; label: "BARO ACCURACY (m, -1 unknown)"; param: "DID_BARO_ACC"; decimals: 1; fallback: "-1"; fieldWidth: 80 }
            CfgNote {
                text: Theme.tr("For a Remote ID module on a serial port or on CAN. With the Wi-Fi broadcast of the board they stay at None.")
            }
        }

        Column {
            width: flow.width
            spacing: 10
            Row {
                spacing: 6
                GcsButton { width: 220; height: 29; text: "READ DRONE ID PARAMS"; enabled: Vehicle.connected; onClicked: page.readAll() }
                GcsButton { width: 220; height: 29; primary: true; text: "WRITE DRONE ID PARAMS"; enabled: Vehicle.connected; onClicked: page.writeAll() }
            }
            CfgNote { width: 460; text: Theme.tr(SetupCfg.status["DRONE ID"] ? SetupCfg.status["DRONE ID"].text : "") }
        }
    }
}
