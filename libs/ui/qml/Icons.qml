// Crisp uniform-stroke vector iconography (24x24 viewBox, 12x12 for window controls).
pragma Singleton
import QtQuick

QtObject {
    function circle(cx, cy, r) {
        return "M" + (cx - r) + " " + cy + "a" + r + " " + r + " 0 1 0 " + (2 * r) + " 0a" + r + " " + r + " 0 1 0 " + (-2 * r) + " 0z"
    }
    function rrect(x, y, w, h, r) {
        return "M" + (x + r) + " " + y + "h" + (w - 2 * r) + "a" + r + " " + r + " 0 0 1 " + r + " " + r + "v" + (h - 2 * r)
            + "a" + r + " " + r + " 0 0 1 " + (-r) + " " + r + "h" + (-(w - 2 * r)) + "a" + r + " " + r + " 0 0 1 " + (-r) + " " + (-r)
            + "v" + (-(h - 2 * r)) + "a" + r + " " + r + " 0 0 1 " + r + " " + (-r) + "z"
    }

    // Vision & scene controls
    readonly property var fpv: [
        { d: rrect(2.5, 5.5, 19, 13, 2.5), stroke: 1.7, cap: "round" },
        { d: circle(12, 12, 3.2), stroke: 1.7 },
        { d: circle(12, 12, 1), fill: true }
    ]
    readonly property var satellite: [
        { d: "M3.5 6.5L9 4.2l6 2.3 5.5-2.3v13.3L15 19.8l-6-2.3-5.5 2.3V6.5z", stroke: 1.7, cap: "round", join: "round" },
        { d: "M9 4.5v13M15 6.5v13", stroke: 1.4, opacity: 0.65 }
    ]
    readonly property var tilt: [
        { d: "M2.5 12.5h6.2M15.3 12.5h6.2", stroke: 1.7, cap: "round" },
        { d: "M9.2 12.5l2.8-4.2 2.8 4.2", stroke: 1.7, cap: "round", join: "round" },
        { d: circle(12, 12.5, 1.1), fill: true }
    ]
    readonly property var trajectory: [
        { d: "M12 3.5v4.5M9 6l3-2.5L15 6", stroke: 1.7, cap: "round", join: "round" },
        { d: "M6.5 20.5c1.3-5.5 3.8-8.5 5.5-12M17.5 20.5c-1.3-5.5-3.8-8.5-5.5-12", stroke: 1.7, cap: "round" }
    ]
    readonly property var theme: [
        { d: circle(12, 12, 7.8), stroke: 1.7 },
        { d: "M12 4.2a7.8 7.8 0 0 1 0 15.6V4.2z", fill: true, opacity: 0.85 }
    ]

    // Telemetry dock icons
    readonly property var signal: [
        { d: rrect(1, 17, 3, 4, 0.8), fill: true },
        { d: rrect(6, 13.5, 3, 7.5, 0.8), fill: true },
        { d: rrect(11, 10, 3, 11, 0.8), fill: true },
        { d: rrect(16, 6.5, 3, 14.5, 0.8), fill: true },
        { d: rrect(21, 3, 3, 18, 0.8), fill: true }
    ]
    readonly property var battery: [
        { d: rrect(2.5, 6.5, 16.5, 11, 2), stroke: 1.7 },
        { d: "M21.5 10v4", stroke: 1.8, cap: "round" }
    ]
    readonly property var gps: [
        { d: circle(12, 12, 2.4), fill: true },
        { d: "M12 2.5v3M12 18.5v3M2.5 12h3M18.5 12h3", stroke: 1.7, cap: "round" },
        { d: circle(12, 12, 7.2), stroke: 1.5, opacity: 0.7 }
    ]
    readonly property var clock: [
        { d: circle(12, 12, 8.2), stroke: 1.7 },
        { d: "M12 7.2v4.8l3.2 2.2", stroke: 1.7, cap: "round", join: "round" }
    ]

    // Window chrome controls (12x12 viewBox)
    readonly property var minimize: [{ d: "M1.5 6h9", stroke: 1.4, cap: "round" }]
    readonly property var maximize: [{ d: rrect(1.8, 1.8, 8.4, 8.4, 1.2), stroke: 1.3 }]
    readonly property var close: [{ d: "M2 2l8 8M10 2l-8 8", stroke: 1.4, cap: "round" }]
}
