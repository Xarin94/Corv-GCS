// Design tokens of the interface. Neutral graphite (or white) surfaces, one blue accent for what is
// selected, and the alert colours kept for alerts, as on a flight deck (FAA AC 25-11B table 5-1,
// 14 CFR 25.1322): red is a warning, amber a caution, green an engaged or normal state.
// Supports instant Black (Obsidian Dark) / White (Daylight Light) mode switching (`Theme.light`).
pragma Singleton
import QtQuick

QtObject {
    id: t
    property real winW: 1600
    property real winH: 900
    property bool light: false   // false = Black (Dark), true = White (Light)

    readonly property real vw: winW / 100
    readonly property real vh: winH / 100
    function clamp(lo, v, hi) { return Math.max(lo, Math.min(hi, v)) }
    function tr(s) { return typeof s === "string" && s.length > 0 ? qsTr(s) : s }

    // A phone or tablet: touch, no hover, no window frame (Main.qml), the light 3D defaults (main.cpp)
    // (--mobile: the same layout on a desktop, for tests)
    readonly property bool mobile: Qt.platform.os === "android" || Qt.platform.os === "ios" || Qt.application.arguments.indexOf("--mobile") >= 0
    // A screen too short for the desktop layout (a phone on its side: ~430 points)
    readonly property bool compact: winH < 620
    // SYS CONFIG -> APPLICATION -> TEXT SIZE: every size of text times this (Main.qml sets it
    // from the uiTextScale setting; 1 on a desktop, larger on a phone)
    property real textScale: 1
    // The scale the whole interface is drawn at (Main.qml scales its root item; winW / winH are
    // then the logical size the layouts see): the device's base times SYS CONFIG -> APPLICATION ->
    // UI SCALE (uiZoom). The base is 0.7 on a phone, where the desktop's sizes were too large: its
    // 100 % is what 70 % of the desktop looked like there.
    property real uiBase: 1
    property real uiZoom: 1
    readonly property real uiScale: uiBase * uiZoom
    function uiZoomOf(s) { const v = parseFloat(s); return isFinite(v) && v >= 0.5 && v <= 1.6 ? v : 1 }
    readonly property string defaultTextScale: mobile ? "1.15" : "1"
    function textScaleOf(s) { const v = parseFloat(s); return isFinite(v) && v >= 0.8 && v <= 1.6 ? v : 1 }
    /// A size of text written in the QML (pixels at 100 %), at TEXT SIZE.
    function px(n) { return Math.round(n * textScale) }
    // The least height of a control a finger presses (0: as drawn)
    readonly property real touchMin: mobile ? 34 : 0
    // The side of a square icon button (view tools, theme)
    readonly property real iconBtn: mobile ? 42 : 36

    // Fluid typographic scale (integer pixel sizes for QFont::pixelSize)
    readonly property int fs2xs: px(clamp(9, Math.min(0.56 * vw, 1.05 * vh), 11))
    readonly property int fsXs: px(clamp(10, Math.min(0.66 * vw, 1.25 * vh), 13))
    readonly property int fsSm: px(clamp(11, Math.min(0.76 * vw, 1.42 * vh), 14))
    readonly property int fsMd: px(clamp(12, Math.min(0.86 * vw, 1.62 * vh), 16))
    readonly property int fsLg: px(clamp(14, Math.min(1.08 * vw, 2.05 * vh), 22))
    readonly property int fsXl: px(clamp(18, Math.min(1.48 * vw, 2.80 * vh), 30))
    readonly property int fs2xl: px(clamp(26, Math.min(2.45 * vw, 4.65 * vh), 48))

    // Spatial layout metrics
    readonly property real gutter: clamp(12, 1.05 * vw, 22)
    readonly property real chromeTop: 52          // Unified single-row top navigation & vision bar
    readonly property real cmdBarH: 58            // Solid full-width bottom vehicle status & command bar
    readonly property real leftRailW: 0
    // Right telemetry column: sized for the 2-column aviation Speed | Altitude matrix and Propulsion card
    readonly property real rightRailW: clamp(272, 18.2 * vw, 344)
    // The side bar of a phone or tablet (one view at a time): the data stacked in one column
    readonly property real sideBarW: Math.round(clamp(168, 16 * vw, 220) * Math.max(1, textScale / 1.15))
    // The mini-map at rest (hover makes it larger still); touch screens have no hover, so this is the size they see
    readonly property real minimapW: clamp(280, 22.0 * vw, 460)
    readonly property real minimapH: clamp(194, 15.2 * vw, 318)
    readonly property real annunW: clamp(178, 12.8 * vw, 244)
    readonly property real ekfBarW: Math.round(clamp(308, 20.5 * vw, 410) * Math.max(1, textScale))
    readonly property real hairline: 1
    // Margin of the SETUP pages (12 on a short screen, where two panels of 360 then fit side by side)
    readonly property real pageGap: compact ? 12 : 24
    // SETUP's navigation column
    readonly property real setupNavW: compact ? 184 : 232

    // Corner radii
    readonly property real radiusXs: 3
    readonly property real radiusSm: 5
    readonly property real radiusMd: 7
    readonly property real radiusLg: 10
    readonly property real radiusPill: 999

    // Surfaces — Black (Obsidian) vs White (Daylight) hierarchy
    readonly property color bg: light ? "#EEF0F2" : "#0E1012"
    readonly property color bgBar: light ? "#FFFFFF" : "#15181B"
    readonly property color bgDrawer: light ? "#F8F9FA" : "#15181B"
    readonly property color bgElevated: light ? "#FFFFFF" : "#1A1D21"
    readonly property color bgSurface: light ? "#FFFFFF" : "#181B1F"
    readonly property color bgSurfaceHover: light ? "#EDF0F3" : "#22262B"
    readonly property color bgRecessed: light ? "#F1F3F5" : "#111316"
    readonly property color bgTrack: light ? "#D9DDE2" : "#2C3137"
    readonly property color bgActiveTab: light ? "#E4EEFB" : "#23282E"
    readonly property color bgControl: light ? "#ECEFF2" : "#24282D"
    readonly property color bgControlHover: light ? "#DFE3E8" : "#2F343B"
    readonly property color bgModal: light ? "#FFFFFF" : "#1A1D21"
    readonly property color bgPopup: light ? "#FFFFFF" : "#1C2024"

    // Semantic & state accents (high contrast in both Black and White modes)
    readonly property color accentBlue: light ? "#0B66D6" : "#4DA3FF"
    readonly property color accentCyan: accentBlue
    readonly property color accentIce: light ? "#0A4A9C" : "#D6E9FF"
    readonly property color accentGreen: light ? "#12833D" : "#3DD68C"
    readonly property color hudGreen: light ? "#12833D" : "#3DD68C"
    readonly property color accentOrange: light ? "#B45F06" : "#FFB020"
    readonly property color accentActive: accentOrange
    readonly property color modeManual: light ? "#475569" : "#C3CAD3"
    readonly property color accentRed: light ? "#C81E1E" : "#FF4D4D"
    readonly property color statusRed: light ? "#C81E1E" : "#FF6B6B"

    // Text hierarchy
    readonly property color textMain: light ? "#14181D" : "#F2F4F6"
    readonly property color textMutedBright: light ? "#303841" : "#CDD3DA"
    readonly property color textMuted: light ? "#55606C" : "#9AA3AD"
    readonly property color textDim: light ? "#6B7682" : "#7A848F"
    readonly property color textNav: light ? "#303841" : "#C3CAD3"
    readonly property color hudText: light ? "#14181D" : "#FFFFFF"
    readonly property color hudTextSub: light ? "#22282F" : "#E6EAEE"
    readonly property color hudTextLbl: light ? "#4A5561" : "#B3BCC6"
    readonly property color groupAmber: light ? "#55606C" : "#9AA3AD"
    readonly property color inkOnAccent: light ? "#FFFFFF" : "#0B0D0F"

    // Translucent glass & control fills (high legibility over bright 3D terrain, water and sky)
    readonly property color glassHud: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.9) : Qt.rgba(18 / 255, 20 / 255, 23 / 255, 0.8)
    readonly property color glassHudStrong: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.96) : Qt.rgba(18 / 255, 20 / 255, 23 / 255, 0.9)
    readonly property color glassCell: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0) : Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0)
    readonly property color glassCellPrimary: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0) : Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0)
    readonly property color glassPanel: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.97) : Qt.rgba(24 / 255, 27 / 255, 31 / 255, 0.96)
    readonly property color glassToolbar: bgBar
    readonly property color toggleBg: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.94) : Qt.rgba(18 / 255, 20 / 255, 23 / 255, 0.88)
    readonly property color toggleBgHover: light ? "#E4E8EC" : Qt.rgba(40 / 255, 45 / 255, 51 / 255, 0.96)
    readonly property color cmdButton: light ? "#ECEFF2" : "#24282D"
    readonly property color cmdButtonHover: light ? "#DFE3E8" : "#2F343B"
    readonly property color cmdSelect: light ? "#FFFFFF" : "#1C2024"
    readonly property color gcsButton: light ? "#ECEFF2" : "#24282D"
    readonly property color gcsButtonHover: light ? "#DFE3E8" : "#2F343B"
    readonly property color inputBg: light ? "#FFFFFF" : "#111316"
    readonly property color hoverWash: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.06) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color squareBg: "transparent"

    // Architectural hairlines
    readonly property color borderAccent: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.14) : Qt.rgba(1, 1, 1, 0.1)
    readonly property color borderAccentMid: accentA(0.60)
    readonly property color borderTab: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.12) : Qt.rgba(1, 1, 1, 0.09)
    readonly property color borderPanel: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.12) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderSubtle: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.1) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderInput: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.22) : Qt.rgba(1, 1, 1, 0.16)
    readonly property color borderHover: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.36) : Qt.rgba(1, 1, 1, 0.3)
    readonly property color borderSection: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.1) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderGlass: light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color border: borderAccentMid
    readonly property color borderDim: borderSubtle
    readonly property color inputBgDark: inputBg

    // Typography: IBM Plex Sans (UI and titles), IBM Plex Mono (telemetry), B612 (flight figures: the
    // typeface Airbus had drawn for cockpit displays)
    readonly property string fontDisplay: "IBM Plex Sans"
    readonly property string fontFlight: "B612"
    readonly property string fontUi: "IBM Plex Sans"
    readonly property string fontData: "IBM Plex Mono"

    // The buses of SETUP -> FUNCTIONAL VIEW: a colour each, none of them that of a state (green, red, grey)
    readonly property var busInksLight: ({ uart: "#0B66D6", can: "#C2570C", i2c: "#7C3AED", spi: "#BE185D", net: "#0E7490", pwm: "#8A6A00", rc: "#A21CAF", analog: "#7A5230", gpio: "#4338CA", mavlink: "#0369A1", script: "#4D7C0F", virtual: "#6B7682", none: "#C81E1E" })
    readonly property var busInksDark: ({ uart: "#4DA3FF", can: "#FF9F43", i2c: "#B18CFF", spi: "#FF7EB6", net: "#2CCBD6", pwm: "#E8D24A", rc: "#F06FDC", analog: "#C9A27A", gpio: "#7F8CFF", mavlink: "#8ADAFF", script: "#C6E04C", virtual: "#9AA3AD", none: "#FF6B6B" })
    function busColor(type) { return (light ? busInksLight : busInksDark)[type] }
    // and a dash for each number, in widths of the line
    readonly property var busDashes: [[], [6, 3], [2, 2], [7, 2, 1.5, 2], [11, 3], [1, 2.5], [7, 2, 1, 2, 1, 2], [3.5, 1.5], [11, 2, 3.5, 2], [3, 5]]
    function busDash(number) { return busDashes[number < 0 ? 0 : number % 10] }

    // Washes of the accents and of the ink (white on dark, black on light), at the given opacity
    function wash(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }
    function accentA(a) { return wash(accentBlue, a) }
    function redA(a) { return wash(accentRed, a) }
    function greenA(a) { return wash(accentGreen, a) }
    function orangeA(a) { return wash(accentOrange, a) }
    function veil(a) { return light ? Qt.rgba(20 / 255, 24 / 255, 29 / 255, a) : Qt.rgba(1, 1, 1, a) }

    // Dark-cockpit status colour: neutral when nominal, amber for a caution (1), red for a warning (2)
    function levelColor(level) { return level >= 2 ? statusRed : level === 1 ? accentOrange : textMain }

    function modeColor(cls) {
        switch (cls) {
        case "manual": return modeManual
        case "assisted": return accentBlue
        case "auto": return accentGreen
        case "emergency": return accentOrange
        }
        return accentBlue
    }
}
