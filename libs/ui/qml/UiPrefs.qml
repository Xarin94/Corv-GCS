// Which optional parts of the interface are shown. Every entry of `items` is one switch under
// GCS OPTIONS → INTERFACE; SIMPLIFIED INTERFACE sets them all to the preset `simpleShow` at once
// (and back to everything shown). A hidden part keeps working: shortcuts stay, an active tool stays
// in sight, and a drawer left open is closed. Remembered between sessions ("ui-items").
pragma Singleton
import QtQuick
import Corv.Ui

QtObject {
    id: p

    // key · label · tip · whether the simplified interface keeps it
    readonly property var items: [
        { key: "navDetail", label: "NAVIGATION DETAILS", simpleShow: false,
          tip: "Latitude and longitude, cross-track error and time to the waypoint in the NAVIGATION card (the mission bar, home and target stay)" },
        { key: "tapes", label: "SPEED AND ALTITUDE TAPES", simpleShow: false,
          tip: "The speed and altitude tapes of the HUD; the FLIGHT card on the right then shows both figures" },
        { key: "viewTools", label: "HORIZON AND TRAJECTORY BUTTONS", simpleShow: false,
          tip: "The horizon-lock and predicted-trajectory buttons of the view tools (keys T and P still work; a button that is on stays visible)" },
        { key: "fps", label: "FPS COUNTER", simpleShow: false,
          tip: "The frames per second under the view tools" },
        { key: "edgeTabs", label: "EKF · SENSORS · FFT TABS", simpleShow: false,
          tip: "The three engineering drawers on the left edge (the EKF chip in the top bar still opens EKF STATUS)" },
        { key: "altRef", label: "ALTITUDE REFERENCE BUTTON", simpleShow: false,
          tip: "The MSL / HAE / REL / AGL button of the bottom bar" },
        { key: "missionSpeed", label: "MISSION SPEED FIELD", simpleShow: false,
          tip: "The SPD field and SET button of the bottom bar" },
        { key: "vehicleId", label: "VEHICLE ID SELECTOR", simpleShow: false,
          tip: "The vehicle chip of the top bar (it shows by itself as soon as more than one vehicle is connected)" },
        { key: "sideAdvanced", label: "TARGET · RTL · LOG SECTIONS", simpleShow: false,
          tip: "The TARGET, RTL OPTIONS and MESSAGE LOG sections of this panel" }
    ]

    /// key -> bool, only for the entries the operator has set; anything missing is shown
    property var state: ({})
    property bool ready: false
    /// Spatial Cockpit focus density: "zen" (pure HUD), "ops" (essential KPI + map), "eng" (engineering lens open)
    property string density: "ops"

    function setDensity(mode) {
        if (mode !== "zen" && mode !== "ops" && mode !== "eng") return
        density = mode
        if (ready) Gcs.setSetting("ui-density", mode)
    }

    function shown(key) {
        const v = state[key]
        return v === undefined ? true : !!v
    }
    function setShown(key, on) {
        const s = Object.assign({}, state)
        s[key] = on
        state = s
        save()
    }
    /// True while every switch is at the simplified preset
    readonly property bool simplified: items.every(i => shown(i.key) === i.simpleShow)
    function setSimplified(on) {
        const s = {}
        for (const i of items) s[i.key] = on ? i.simpleShow : true
        state = s
        save()
    }
    function save() {
        if (ready) Gcs.setSetting("ui-items", JSON.stringify(state))
    }

    readonly property bool showNavDetail: shown("navDetail")
    readonly property bool showTapes: shown("tapes")
    readonly property bool showViewTools: shown("viewTools")
    readonly property bool showFps: shown("fps")
    readonly property bool showEdgeTabs: shown("edgeTabs")
    readonly property bool showAltRef: shown("altRef")
    readonly property bool showMissionSpeed: shown("missionSpeed")
    readonly property bool showVehicleId: shown("vehicleId")
    readonly property bool showSideAdvanced: shown("sideAdvanced")

    Component.onCompleted: {
        try { state = JSON.parse(Gcs.setting("ui-items", "{}")) || {} } catch (e) { state = {} }
        const d = Gcs.setting("ui-density", "ops")
        if (d === "zen" || d === "ops" || d === "eng") density = d
        ready = true
    }
}
