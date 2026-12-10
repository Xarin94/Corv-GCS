// Aerospace / Vision-System Design Tokens (SpaceX Crew Dragon · Tesla UI inspired):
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
    readonly property bool mobile: Qt.platform.os === "android" || Qt.platform.os === "ios"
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
    readonly property real ekfBarW: clamp(308, 20.5 * vw, 410)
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
    readonly property color bg: light ? "#F1F4F9" : "#090B0F"
    readonly property color bgBar: light ? "#FFFFFF" : "#080B10"
    readonly property color bgDrawer: light ? "#F7F9FC" : "#0A0D13"
    readonly property color bgElevated: light ? "#FFFFFF" : "#0E1117"
    readonly property color bgSurface: light ? "#F3F6FB" : "#131720"
    readonly property color bgSurfaceHover: light ? "#E8EEF6" : "#1A202C"
    readonly property color bgRecessed: light ? "#E9EEF5" : "#0C1017"
    readonly property color bgTrack: light ? "#DCE3EE" : "#141A26"
    readonly property color bgActiveTab: light ? "#FFFFFF" : "#1B212E"
    readonly property color bgControl: light ? "#ECEFF6" : "#171C26"
    readonly property color bgControlHover: light ? "#DEE5F0" : "#212836"
    readonly property color bgModal: light ? "#FFFFFF" : "#11151D"
    readonly property color bgPopup: light ? "#FFFFFF" : "#11151E"

    // Semantic & state accents (high contrast in both Black and White modes)
    readonly property color accentBlue: light ? "#1D6FE8" : "#4C9AFF"
    readonly property color accentCyan: accentBlue
    readonly property color accentIce: light ? "#0F3D8A" : "#E8F2FF"
    readonly property color accentGreen: light ? "#159947" : "#22C55E"
    readonly property color hudGreen: light ? "#0F9D58" : "#34D399"
    readonly property color accentOrange: light ? "#D97706" : "#F59E0B"
    readonly property color accentActive: accentOrange
    readonly property color modeManual: light ? "#CA8A04" : "#EAB308"
    readonly property color accentRed: light ? "#DC2626" : "#EF4444"
    readonly property color statusRed: light ? "#DC2626" : "#F87171"

    // Text hierarchy
    readonly property color textMain: light ? "#0F172A" : "#F3F5F8"
    readonly property color textMutedBright: light ? "#253248" : "#C9D1DC"
    readonly property color textMuted: light ? "#526077" : "#8B95A5"
    readonly property color textDim: light ? "#75839A" : "#5E6778"
    readonly property color textNav: light ? "#1E293B" : "#C2CBD8"
    readonly property color hudText: light ? "#0F172A" : "#F8FAFC"
    readonly property color hudTextSub: light ? "#1E293B" : "#DFE6F0"
    readonly property color hudTextLbl: light ? "#475569" : "#B4C2D4"
    readonly property color groupAmber: light ? "#5B687C" : "#7B8698"
    readonly property color inkOnAccent: light ? "#FFFFFF" : "#080B10"

    // Translucent glass & control fills
    readonly property color glassHud: light ? Qt.rgba(248 / 255, 250 / 255, 253 / 255, 0.80) : Qt.rgba(8 / 255, 11 / 255, 16 / 255, 0.64)
    readonly property color glassHudStrong: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.90) : Qt.rgba(9 / 255, 12 / 255, 18 / 255, 0.72)
    readonly property color glassCell: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.68) : Qt.rgba(14 / 255, 19 / 255, 28 / 255, 0.48)
    readonly property color glassCellPrimary: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.85) : Qt.rgba(18 / 255, 25 / 255, 38 / 255, 0.58)
    readonly property color glassPanel: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.94) : Qt.rgba(15 / 255, 18 / 255, 25 / 255, 0.90)
    readonly property color glassToolbar: bgBar
    readonly property color toggleBg: light ? Qt.rgba(255 / 255, 255 / 255, 255 / 255, 0.92) : Qt.rgba(13 / 255, 16 / 255, 22 / 255, 0.92)
    readonly property color toggleBgHover: light ? "#E4EAF3" : Qt.rgba(25 / 255, 31 / 255, 42 / 255, 0.96)
    readonly property color cmdButton: light ? "#ECEFF6" : "#171C26"
    readonly property color cmdButtonHover: light ? "#DCE3EE" : "#222938"
    readonly property color cmdSelect: light ? "#ECEFF6" : "#151A24"
    readonly property color gcsButton: light ? "#ECEFF6" : "#181D27"
    readonly property color gcsButtonHover: light ? "#DCE3EE" : "#232A38"
    readonly property color inputBg: light ? "#FFFFFF" : "#0E1219"
    readonly property color hoverWash: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.07) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color squareBg: "transparent"

    // Architectural hairlines
    readonly property color borderAccent: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.13) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderAccentMid: light ? Qt.rgba(29 / 255, 111 / 255, 232 / 255, 0.55) : Qt.rgba(76 / 255, 154 / 255, 1, 0.50)
    readonly property color borderTab: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.12) : Qt.rgba(1, 1, 1, 0.07)
    readonly property color borderPanel: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.11) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color borderSubtle: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.08) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color borderInput: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.17) : Qt.rgba(1, 1, 1, 0.12)
    readonly property color borderHover: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.28) : Qt.rgba(1, 1, 1, 0.22)
    readonly property color borderSection: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.08) : Qt.rgba(1, 1, 1, 0.06)
    readonly property color borderGlass: light ? Qt.rgba(15 / 255, 23 / 255, 42 / 255, 0.16) : Qt.rgba(1, 1, 1, 0.14)
    readonly property color border: borderAccentMid
    readonly property color borderDim: borderSubtle
    readonly property color inputBgDark: inputBg

    // Typography: Space Grotesk (display/numbers), IBM Plex Sans (UI), IBM Plex Mono (telemetry)
    readonly property string fontDisplay: "Space Grotesk"
    readonly property string fontUi: "IBM Plex Sans"
    readonly property string fontData: "IBM Plex Mono"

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
