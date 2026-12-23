// SETUP → FUNCTIONAL VIEW: the autopilot, its buses and what is on each, as a tree drawn from the
// parameters. The line of a bus has the colour of its type and the dash of its number; the frame of
// a box says whether data goes through (HwMap). At the left the sensors on the board, at the right what
// is outside. Click a box to see and change its settings.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Shapes
import Corv.Ui

Item {
    id: page
    objectName: "functionalView"
    signal openParam(string name)

    readonly property bool drawn: HwView.reason.length === 0
    readonly property bool panelOpen: HwView.selected.length > 0 && HwView.detail.id !== undefined
    readonly property real panelW: Math.min(360, page.width * 0.42)

    onVisibleChanged: HwView.active = visible
    Component.onCompleted: HwView.active = visible
    Component.onDestruction: HwView.active = false

    // ── Geometry: the boxes in rows, the lines behind them ──
    // (the boxes grow with TEXT SIZE)
    readonly property real ts: Math.max(1, Theme.textScale)
    readonly property real fcW: Math.round((view.width < 900 * ts ? 150 : 190) * ts)
    readonly property real inW: Math.round(178 * ts)
    readonly property real busW: Math.round(194 * ts)
    readonly property real devW: Math.round(188 * ts)
    readonly property real boxH: Math.round(54 * ts)
    readonly property real gapX: 22
    readonly property real gapY: 12
    readonly property real laneGap: 7
    readonly property var plan: layoutTree(HwView.buses, HwView.inner, view.width, view.height)

    // A line between two points `x0,y0` and `x1,y1`, turning at `lane`
    function wirePath(x0, y0, lane, x1, y1) {
        const c = Math.min(6, Math.abs(y1 - y0) / 2), dir = y1 > y0 ? 1 : -1, side = x1 > x0 ? 1 : -1
        if (c < 0.5) return `M ${x0} ${y0} L ${x1} ${y1}`
        return `M ${x0} ${y0} L ${lane - side * c} ${y0} Q ${lane} ${y0} ${lane} ${y0 + dir * c} L ${lane} ${y1 - dir * c} Q ${lane} ${y1} ${lane + side * c} ${y1} L ${x1} ${y1}`
    }
    // No two lines cross: the farther the box, the sooner its line turns. Offsets of the lanes from the autopilot.
    function lanesOf(outs, ends) {
        const n = outs.length, up = ends.filter((e, i) => e < outs[i]).length
        return outs.map((o, i) => 14 + (i < up ? i * Math.min(1, 13 / Math.max(1, up)) : (n - 1 - i) * Math.min(1, 13 / Math.max(1, n - up))) * laneGap)
    }
    function spread(mid, n, height) {
        const step = Math.min(14, (height - 24) / Math.max(1, n - 1))
        return Array.from({ length: n }, (_, i) => mid + (i - (n - 1) / 2) * step)
    }

    // The sensors on the board at the left of the autopilot, the buses and what is outside at its right
    function layoutTree(buses, inner, w, h) {
        const n = buses.length, k = inner.length
        if (n + k === 0 || w < 100) return { rows: [], inner: [], height: 0, width: w, fcX: 0, fcY: 0, fcH: 0 }
        const fcX = k > 0 ? 20 + inW + Math.min(Math.ceil(k / 2), 14) * laneGap + 26 : 20
        // The bus boxes may push the autopilot off the middle: room for a lane each at worst
        const busX = fcX + fcW + Math.min(n, 14) * laneGap + 30
        const devX = busX + busW + 40
        const cols = Math.max(1, Math.floor((w - devX - 14 + gapX) / (devW + gapX)))
        let y = 16
        const rows = []
        for (const b of buses) {
            const lines = Math.max(1, Math.ceil(b.devices.length / cols))
            const boxes = b.devices.map((id, i) => ({ id: id, x: devX + (i % cols) * (devW + gapX), y: y + Math.floor(i / cols) * (boxH + gapY) }))
            rows.push({ id: b.id, type: b.type, number: b.number, y: y, boxes: boxes })
            y += lines * (boxH + gapY) + (lines > 1 ? 6 : 0)
        }
        const innerH = k * (boxH + gapY) - gapY
        const fcH = Math.max(168 * ts, Math.max(n, k) * 9 + 24)
        // Half way down, but on screen as the page opens
        const mid = Math.max(16 + Math.max(fcH, innerH) / 2, Math.min((y + 4) / 2, h / 2))
        const total = Math.max(y + 4, mid + Math.max(fcH, innerH) / 2 + 16)

        const outs = spread(mid, n, fcH), lanes = lanesOf(outs, rows.map(r => r.y + boxH / 2))
        rows.forEach((r, i) => {
            const by = r.y + boxH / 2
            let d = wirePath(fcX + fcW, outs[i], fcX + fcW + lanes[i], busX, by)
            // Past the bus the line runs through its devices, a row at a time
            const lines = Math.ceil(r.boxes.length / cols)
            for (let q = 0; q < lines; ++q) {
                const last = r.boxes[Math.min(r.boxes.length, (q + 1) * cols) - 1], ry = r.y + q * (boxH + gapY) + boxH / 2
                d += q === 0 ? ` M ${busX + busW} ${by} L ${last.x} ${ry}` : ` M ${busX + busW + 18} ${ry - boxH - gapY} L ${busX + busW + 18} ${ry} L ${last.x} ${ry}`
            }
            r.path = d
        })
        const top = mid - innerH / 2, ends = inner.map((s, i) => top + i * (boxH + gapY) + boxH / 2)
        const outsIn = spread(mid, k, fcH), lanesIn = lanesOf(outsIn, ends)
        const left = inner.map((s, i) => ({ id: s.key, type: s.type, number: s.number, y: ends[i] - boxH / 2, boxes: [], path: wirePath(fcX, outsIn[i], fcX - lanesIn[i], 20 + inW, ends[i]) }))
        return { rows: rows, inner: left, height: total, width: Math.max(w, devX + devW + 14), busX: busX, fcX: fcX, fcY: mid - fcH / 2, fcH: fcH }
    }

    // ── Head ──
    Rectangle {
        id: head
        width: parent.width; height: 46
        color: Theme.bgDrawer
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
        Text {
            id: headTitle
            x: 20; anchors.verticalCenter: parent.verticalCenter
            text: qsTr("FUNCTIONAL VIEW")
            color: Theme.textMain
            font.family: Theme.fontDisplay; font.pixelSize: Theme.px(13); font.weight: Font.Bold; font.letterSpacing: 0.8
        }
        Row {
            visible: page.drawn
            x: Math.max(190, headTitle.x + headTitle.width + 24); anchors.verticalCenter: parent.verticalCenter
            spacing: 18
            Repeater {
                model: [["ok", qsTr("ACTIVE"), Theme.accentGreen], ["dead", qsTr("DEAD"), Theme.accentRed], ["unknown", qsTr("NOT KNOWN"), Theme.textDim]]
                delegate: Row {
                    id: tally
                    required property var modelData
                    spacing: 6
                    Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 10; height: 10; radius: 2; color: "transparent"; border.width: 2; border.color: tally.modelData[2] }
                    Text {
                        text: String(HwView.counts[tally.modelData[0]] || 0)
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: Theme.px(12); font.weight: Font.DemiBold
                    }
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: tally.modelData[1]
                        color: Theme.textMuted
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.letterSpacing: 0.5
                    }
                }
            }
        }
        GcsButton {
            id: readBtn
            objectName: "hwRead"
            visible: page.drawn
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: "READ AGAIN"
            tip: "Reads all the parameters of the vehicle again"
            onClicked: Params.readAll()
        }
        GcsButton {
            id: silentBtn
            objectName: "hwSilent"
            visible: page.drawn
            anchors.right: readBtn.left; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            text: HwView.hideSilent ? "SHOW SILENT (" + (HwView.counts.silent || 0) + ")" : "HIDE SILENT"
            tip: "The boxes nothing comes from, and the ports not in use"
            onClicked: HwView.hideSilent = !HwView.hideSilent
        }
        Text {
            visible: page.drawn && page.width > 860 * page.ts
            anchors.right: silentBtn.left; anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("%1 parameters").arg(HwView.counts.params || 0)
            color: Theme.textDim
            font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
        }
    }

    // ── Nothing to draw yet ──
    Column {
        visible: !page.drawn
        anchors.centerIn: parent
        width: Math.min(420, parent.width - 48)
        spacing: 16
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: Theme.tr(HwView.reason)
            color: Theme.textMuted
            font.family: Theme.fontUi; font.pixelSize: Theme.px(13)
            lineHeight: 1.3
        }
        GcsButton {
            objectName: "hwReadFirst"
            visible: HwView.canRead
            anchors.horizontalCenter: parent.horizontalCenter
            width: 200; height: 32
            primary: true
            text: "READ PARAMETERS"
            onClicked: Params.readAll()
        }
        Rectangle {
            visible: Params.reading
            width: parent.width; height: 4; radius: 2
            color: Theme.bgTrack
            Rectangle { width: parent.width * Math.max(0, Math.min(1, Params.readFraction)); height: 4; radius: 2; color: Theme.accentBlue }
        }
        Text {
            visible: Params.reading
            anchors.horizontalCenter: parent.horizontalCenter
            text: Params.readText
            color: Theme.textDim
            font.family: Theme.fontData; font.pixelSize: Theme.px(11)
        }
    }

    // ── The tree ──
    Flickable {
        id: view
        objectName: "hwTree"
        visible: page.drawn
        anchors.top: head.bottom
        anchors.bottom: legend.top
        width: parent.width - (page.panelOpen ? page.panelW : 0)
        contentWidth: page.plan.width
        contentHeight: page.plan.height
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            visible: size < 1
            width: 6
            contentItem: Rectangle { radius: 3; color: Theme.veil(0.2) }
            background: Item {}
        }
        ScrollBar.horizontal: ScrollBar {
            visible: size < 1
            height: 6
            contentItem: Rectangle { radius: 3; color: Theme.veil(0.2) }
            background: Item {}
        }

        TapHandler { onTapped: HwView.selected = "" }

        Repeater {
            model: page.plan.inner.concat(page.plan.rows)
            delegate: Shape {
                id: wire
                required property var modelData
                width: page.plan.width; height: page.plan.height
                preferredRendererType: Shape.CurveRenderer
                ShapePath {
                    strokeColor: Theme.busColor(wire.modelData.type)
                    strokeWidth: 2
                    fillColor: "transparent"
                    capStyle: ShapePath.FlatCap
                    strokeStyle: Theme.busDash(wire.modelData.number).length > 0 ? ShapePath.DashLine : ShapePath.SolidLine
                    dashPattern: Theme.busDash(wire.modelData.number).length > 0 ? Theme.busDash(wire.modelData.number) : [4, 2]
                    PathSvg { path: wire.modelData.path }
                }
            }
        }
        Repeater {
            model: page.plan.rows
            delegate: Item {
                id: row
                required property var modelData
                HwBox {
                    x: page.plan.busX; y: row.modelData.y
                    width: page.busW; height: page.boxH
                    isBus: true
                    busColor: Theme.busColor(row.modelData.type)
                    info: HwView.live[row.modelData.id]
                    selected: HwView.selected === row.modelData.id
                    onClicked: HwView.selected = row.modelData.id
                }
                Repeater {
                    model: row.modelData.boxes
                    delegate: HwBox {
                        required property var modelData
                        x: modelData.x; y: modelData.y
                        width: page.devW; height: page.boxH
                        info: HwView.live[modelData.id]
                        selected: HwView.selected === modelData.id
                        onClicked: HwView.selected = modelData.id
                    }
                }
            }
        }

        Repeater {
            model: page.plan.inner
            delegate: HwBox {
                required property var modelData
                x: 20; y: modelData.y
                width: page.inW; height: page.boxH
                isBus: true
                busColor: Theme.busColor(modelData.type)
                info: HwView.live[modelData.id]
                selected: HwView.selected === modelData.id
                onClicked: HwView.selected = modelData.id
            }
        }

        // The flight controller
        Rectangle {
            id: fc
            objectName: "hwFc"
            readonly property var info: HwView.live["fc"] || ({})
            readonly property color stateColor: info.state === 1 ? Theme.accentGreen : info.state === 2 ? Theme.accentRed : Theme.textDim
            x: page.plan.fcX; y: page.plan.fcY
            width: page.fcW; height: page.plan.fcH
            radius: Theme.radiusMd
            color: fcHover.hovered || HwView.selected === "fc" ? Theme.bgSurfaceHover : Theme.bgSurface
            border.width: 2
            border.color: HwView.selected === "fc" ? Theme.textMain : stateColor
            Column {
                anchors.verticalCenter: parent.verticalCenter
                x: 14
                width: parent.width - 28
                spacing: 4
                Text {
                    text: qsTr("FLIGHT CONTROLLER")
                    color: Theme.textMuted
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                Text {
                    width: parent.width
                    visible: text.length > 0
                    wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                    maximumLineCount: 2
                    elide: Text.ElideRight
                    text: fc.info.detail || ""
                    color: Theme.textMain
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.px(14); font.weight: Font.Bold
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: fc.info.name || ""
                    color: Theme.textMutedBright
                    font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: fc.info.reading || ""
                    color: Theme.textMutedBright
                    font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                }
                Item { width: 1; height: 4 }
                Text {
                    width: parent.width
                    wrapMode: Text.Wrap
                    text: qsTr("%1 sensors on the board").arg(HwView.counts.sensors || 0)
                    color: Theme.textMuted
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
                }
                Text {
                    text: Theme.mobile ? qsTr("Tap for its state") : qsTr("Click for its state")
                    color: Theme.accentBlue
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
                }
            }
            HoverHandler { id: fcHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: HwView.selected = "fc" }
        }
    }

    // ── Legend: only the types in the tree, and what the dashes stand for ──
    Rectangle {
        id: legend
        visible: page.drawn
        anchors.bottom: parent.bottom
        width: view.width
        height: legendFlow.implicitHeight + 16
        color: Theme.bgDrawer
        Rectangle { width: parent.width; height: 1; color: Theme.borderSubtle }
        readonly property var names: ({ uart: qsTr("SERIAL"), can: "CAN", i2c: "I2C", spi: "SPI", net: qsTr("NETWORK"), pwm: qsTr("SERVO OUTPUTS"), rc: qsTr("RC INPUT"),
                                        analog: qsTr("ANALOG INPUTS"), gpio: qsTr("DIGITAL PINS"), mavlink: "MAVLINK", script: qsTr("LUA SCRIPTS"), virtual: qsTr("DERIVED DATA"), none: qsTr("NO PORT") })
        readonly property var types: HwView.inner.concat(HwView.buses).map(b => b.type).filter((t, i, all) => all.indexOf(t) === i)
        component Sample: Shape {
            id: sample
            property color ink: Theme.textMuted
            property var dash: []
            width: 34; height: 12
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeColor: sample.ink
                strokeWidth: 2
                fillColor: "transparent"
                capStyle: ShapePath.FlatCap
                strokeStyle: sample.dash.length > 0 ? ShapePath.DashLine : ShapePath.SolidLine
                dashPattern: sample.dash.length > 0 ? sample.dash : [4, 2]
                startX: 0; startY: 6
                PathLine { x: 34; y: 6 }
            }
        }
        Column {
            id: legendFlow
            x: 20; y: 8
            width: parent.width - 40
            spacing: 6
            Flow {
                width: parent.width
                spacing: 14
                Text { text: qsTr("COLOUR: TYPE"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.6; width: 88 * page.ts }
                Repeater {
                    model: legend.types
                    delegate: Row {
                        id: typeKey
                        required property string modelData
                        spacing: 6
                        Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 16; height: 3; radius: 1; color: Theme.busColor(typeKey.modelData) }
                        Text { text: legend.names ? legend.names[typeKey.modelData] : ""; color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.letterSpacing: 0.4 }
                    }
                }
            }
            Flow {
                width: parent.width
                spacing: 14
                Text { text: qsTr("DASH: NUMBER"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.6; width: 88 * page.ts }
                Repeater {
                    model: 10
                    delegate: Row {
                        id: dashKey
                        required property int index
                        spacing: 5
                        Text { text: String(dashKey.index); color: Theme.textMutedBright; font.family: Theme.fontData; font.pixelSize: Theme.px(10) }
                        Sample { anchors.verticalCenter: parent.verticalCenter; dash: Theme.busDash(dashKey.index) }
                    }
                }
            }
        }
    }

    HwDetailPanel {
        visible: page.panelOpen
        anchors.right: parent.right
        anchors.top: head.bottom
        anchors.bottom: parent.bottom
        width: page.panelW
        info: HwView.detail
        onClosed: HwView.selected = ""
        onOpenParam: (name) => page.openParam(name)
    }
}
