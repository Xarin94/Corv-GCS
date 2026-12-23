// The panel of the box chosen in SETUP → FUNCTIONAL VIEW: its state and why, its settings with the
// parameter each comes from, to be changed there; of the flight controller, the sensors and the
// subsystems too. The changes are those of SETUP → PARAMETERS: they wait there too until written.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: panel
    property var info: ({})
    readonly property bool isFc: info.id === "fc"
    signal closed()
    property int rev: 0
    readonly property var names: HwView.settings.reduce((all, s) => all.concat(s.rows.map(r => r.name)), [])
    readonly property var edited: Params.metaRev >= 0 && rev >= 0 ? names.filter(n => Params.meta(n).edited) : []
    // Written now and in force only at the next start of the autopilot
    property bool rebootDue: false
    Connections {
        target: Params
        function onListChanged() { ++panel.rev }
    }
    Connections {
        target: HwView
        function onSettingsChanged() { flick.contentY = Math.min(flick.contentY, Math.max(0, flick.contentHeight - flick.height)) }
        function onSelectedChanged() { flick.contentY = 0; col.unfolded = ({}) }
    }
    // What the autopilot writes itself: shown, not to be typed
    function fixed(name, info) { return !!info.readOnly || /^(COMPASS|BARO|INS|ARSPD).*(DEVID|DEV_ID|_ID)\d*$/.test(name) }
    signal openParam(string name)

    function stateColor(st) { return st === 1 ? Theme.accentGreen : st === 2 ? Theme.accentRed : Theme.textDim }
    function stateName(st) { return st === 1 ? qsTr("ACTIVE") : st === 2 ? qsTr("DEAD") : qsTr("NOT KNOWN") }

    color: Theme.bgDrawer
    Rectangle { width: 1; height: parent.height; color: Theme.borderAccent }

    component Heading: Text {
        color: Theme.textMuted
        font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 0.8
        topPadding: 14; bottomPadding: 6
    }
    component Dot: Rectangle {
        property int st: 0
        width: 7; height: 7; radius: 3.5
        color: panel.stateColor(st)
        opacity: st === 0 ? 0.7 : 1
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.leftMargin: 1
        anchors.bottomMargin: foot.visible ? foot.height : 0
        contentHeight: col.implicitHeight + 32
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            width: 5
            contentItem: Rectangle { radius: 2.5; color: Theme.veil(0.18) }
            background: Item {}
        }
        Column {
            id: col
            property var unfolded: ({})
            x: 16; y: 14
            width: flick.width - 32

            Item {
                width: parent.width; height: 40
                Text {
                    text: Theme.tr(panel.info.kind || "")
                    color: Theme.textDim
                    font.family: Theme.fontUi; font.pixelSize: Theme.px(9); font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                Text {
                    y: 14
                    width: parent.width - 30
                    elide: Text.ElideRight
                    text: panel.isFc ? (panel.info.detail || panel.info.name || "") : Theme.tr(panel.info.title || "")
                    color: Theme.textMain
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.px(15); font.weight: Font.Bold
                }
                FpIconButton {
                    objectName: "hwPanelClose"
                    anchors.right: parent.right
                    width: 24; height: 24
                    parts: [{ d: "M6 6l12 12M18 6L6 18", stroke: 2, cap: "round" }]
                    onClicked: panel.closed()
                }
            }
            Text {
                visible: !panel.isFc && text.length > 0
                width: parent.width
                wrapMode: Text.Wrap
                text: Theme.tr(panel.info.name || "")
                color: Theme.textMutedBright
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
                bottomPadding: 8
            }
            Rectangle {
                width: parent.width
                height: stateCol.implicitHeight + 16
                radius: Theme.radiusSm
                color: Theme.wash(panel.stateColor(panel.info.state || 0), 0.10)
                border.color: Theme.wash(panel.stateColor(panel.info.state || 0), 0.45)
                border.width: 1
                Column {
                    id: stateCol
                    x: 10; y: 8
                    width: parent.width - 20
                    spacing: 3
                    Row {
                        spacing: 7
                        Dot { anchors.verticalCenter: parent.verticalCenter; st: panel.info.state || 0 }
                        Text {
                            text: panel.stateName(panel.info.state || 0)
                            color: panel.stateColor(panel.info.state || 0)
                            font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 0.5
                        }
                    }
                    Text {
                        visible: text.length > 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: Theme.tr(panel.info.why || "")
                        color: Theme.textMutedBright
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                    }
                    Text {
                        visible: text.length > 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: panel.info.reading || ""
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: Theme.px(12)
                    }
                }
            }

            // ── Flight controller: what is on the board ──
            Heading { visible: panel.isFc && (panel.info.sensors || []).length > 0; text: qsTr("IMU, COMPASS AND BAROMETER") }
            Repeater {
                model: panel.isFc ? (panel.info.sensors || []) : []
                delegate: Item {
                    id: sensor
                    required property var modelData
                    width: col.width; height: 40
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Dot { y: 9; st: sensor.modelData.state }
                    Text {
                        x: 16; y: 4
                        text: Theme.tr(sensor.modelData.title)
                        color: Theme.textMain
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.DemiBold
                    }
                    Text {
                        anchors.right: parent.right; y: 4
                        text: sensor.modelData.name
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                    }
                    Text {
                        x: 16; y: 21
                        width: parent.width * 0.55
                        elide: Text.ElideRight
                        text: sensor.modelData.reading || Theme.tr(sensor.modelData.why)
                        color: sensor.modelData.state === 0 ? Theme.textDim : panel.stateColor(sensor.modelData.state)
                        font.family: sensor.modelData.reading ? Theme.fontData : Theme.fontUi; font.pixelSize: Theme.px(10)
                    }
                    Text {
                        anchors.right: parent.right; y: 21
                        text: sensor.modelData.detail
                        color: Theme.textMuted
                        font.family: Theme.fontData; font.pixelSize: Theme.px(10)
                    }
                    HoverTip { text: sensor.modelData.why }
                }
            }
            Heading { visible: panel.isFc && (panel.info.systems || []).length > 0; text: qsTr("SUBSYSTEMS") }
            Flow {
                visible: panel.isFc
                width: parent.width
                spacing: 6
                Repeater {
                    model: panel.isFc ? (panel.info.systems || []) : []
                    delegate: Rectangle {
                        id: chip
                        required property var modelData
                        width: chipText.implicitWidth + 28; height: 22
                        radius: Theme.radiusXs
                        color: Theme.wash(panel.stateColor(modelData.state), modelData.state === 0 ? 0.06 : 0.12)
                        border.color: Theme.wash(panel.stateColor(modelData.state), 0.4)
                        border.width: 1
                        Dot { x: 8; anchors.verticalCenter: parent.verticalCenter; st: chip.modelData.state }
                        Text {
                            id: chipText
                            x: 20; anchors.verticalCenter: parent.verticalCenter
                            text: Theme.tr(chip.modelData.title)
                            color: chip.modelData.state === 0 ? Theme.textMuted : Theme.textMain
                            font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Medium
                        }
                        HoverTip { text: chip.modelData.why }
                    }
                }
            }

            // ── What it says of itself ──
            Heading { visible: told.count > 0; text: panel.isFc ? qsTr("BOARD AND FIRMWARE") : qsTr("INFORMATION") }
            Repeater {
                id: told
                model: (panel.info.facts || []).filter(f => f.param.length === 0)
                delegate: Item {
                    id: fact
                    required property var modelData
                    width: col.width
                    height: factValue.implicitHeight + 11
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Text {
                        y: 5
                        width: parent.width * 0.44
                        elide: Text.ElideRight
                        text: Theme.tr(fact.modelData.name)
                        color: Theme.textMuted
                        font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                    }
                    Text {
                        id: factValue
                        y: 5
                        anchors.right: parent.right
                        width: parent.width * 0.54
                        horizontalAlignment: Text.AlignRight
                        wrapMode: Text.WrapAtWordBoundaryOrAnywhere
                        text: fact.modelData.value
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                    }
                }
            }

            // ── Its parameters, those of its port, and the rest of both ──
            Text {
                visible: HwView.armed && panel.names.length > 0
                width: parent.width
                topPadding: 12
                wrapMode: Text.Wrap
                text: qsTr("Disarm to change the settings")
                color: Theme.accentOrange
                font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
            }
            Repeater {
                model: HwView.settings
                delegate: Column {
                    id: section
                    required property var modelData
                    required property int index
                    readonly property bool more: modelData.title === "OTHER PARAMETERS"
                    readonly property bool open: !more || !!col.unfolded[index]
                    width: col.width
                    Item {
                        width: parent.width
                        height: sectionTitle.implicitHeight
                        Heading {
                            id: sectionTitle
                            text: Theme.tr(section.modelData.title) + (section.modelData.port.length > 0 ? " · " + section.modelData.port : "") + (section.more ? " (" + section.modelData.rows.length + ")" : "")
                            color: moreHover.hovered && section.more ? Theme.textMain : Theme.textMuted
                        }
                        Text {
                            visible: section.more
                            anchors.right: parent.right; anchors.baseline: sectionTitle.baseline
                            text: section.open ? "–" : "+"
                            color: Theme.textMuted
                            font.family: Theme.fontData; font.pixelSize: Theme.px(14)
                        }
                        HoverHandler { id: moreHover; enabled: section.more; cursorShape: Qt.PointingHandCursor }
                        TapHandler {
                            enabled: section.more
                            onTapped: { const u = Object.assign({}, col.unfolded); u[section.index] = !u[section.index]; col.unfolded = u }
                        }
                    }
                    Repeater {
                        model: section.open ? section.modelData.rows : []
                        delegate: Item {
                            id: row
                            required property var modelData
                            readonly property string name: modelData.name
                            readonly property var info: Params.metaRev >= 0 && panel.rev >= 0 ? Params.meta(name) : ({})
                            readonly property bool fixed: panel.fixed(name, info)
                            readonly property bool list: !fixed && info.kind === "values" && (info.values || []).length > 0
                            readonly property bool bits: !fixed && info.kind === "bitmask"
                            objectName: "hwParam_" + name
                            width: section.width
                            height: 38
                            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                            Column {
                                anchors.verticalCenter: parent.verticalCenter
                                width: parent.width - 168
                                spacing: 1
                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: row.modelData.label.length > 0 ? Theme.tr(row.modelData.label) : (row.info.title || row.name)
                                    color: Theme.textMutedBright
                                    font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
                                }
                                Text {
                                    width: parent.width
                                    elide: Text.ElideRight
                                    text: row.name
                                    color: nameHover.hovered ? Theme.accentBlue : Theme.textDim
                                    font.family: Theme.fontData; font.pixelSize: Theme.px(9)
                                    font.underline: nameHover.hovered
                                    HoverHandler { id: nameHover; cursorShape: Qt.PointingHandCursor }
                                    TapHandler { onTapped: panel.openParam(row.name) }
                                    HoverTip { text: [row.info.description || "", row.info.range ? row.info.range + " " + (row.info.units || "") : "", row.info.reboot ? qsTr("Takes effect after a reboot") : ""].filter(t => t.length > 0).join("\n") }
                                }
                            }
                            Text {
                                visible: row.fixed
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                text: row.info.value || ""
                                color: Theme.textMuted
                                font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                            }
                            CfgSelect {
                                visible: row.list
                                enabled: !HwView.armed
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                width: 160; height: 24
                                popupMinWidth: 260
                                // The value of now too when the documentation does not list it
                                options: {
                                    if (!row.list) return []
                                    const all = row.info.values.map(v => ({ value: v.value, label: v.value + ": " + v.label }))
                                    return all.some(o => o.value === row.info.current) ? all : [{ value: row.info.current, label: row.info.current + ": (not listed)" }].concat(all)
                                }
                                value: row.info.current || ""
                                onPicked: (v) => Params.setEdit(row.name, v)
                                Rectangle { anchors.fill: parent; radius: Theme.radiusSm; color: "transparent"; visible: !!row.info.edited; border.color: Theme.accentOrange; border.width: 1 }
                            }
                            CfgInput {
                                visible: !row.fixed && !row.list
                                enabled: !HwView.armed
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                anchors.rightMargin: row.bits ? 30 : 0
                                width: row.bits ? 130 : 160; height: 24
                                text: row.info.current || ""
                                frame: row.info.outOfRange ? Theme.statusRed : row.info.edited ? Theme.accentOrange : Theme.borderInput
                                onCommitted: (t) => { Params.setEdit(row.name, t); text = Qt.binding(() => row.info.current || "") }
                            }
                            GcsButton {
                                visible: row.bits
                                enabled: !HwView.armed
                                anchors.right: parent.right; anchors.verticalCenter: parent.verticalCenter
                                width: 26; height: 24
                                text: "▦"
                                fontSize: Theme.px(11.5)
                                tip: "Edit the bits"
                                onClicked: bitmask.openFor(row.name)
                            }
                        }
                    }
                }
            }
        }
    }
    BitmaskEditor { id: bitmask }

    // ── Write ──
    Rectangle {
        id: foot
        visible: panel.edited.length > 0 || panel.rebootDue
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: parent.width - 1; height: 46
        color: Theme.bgDrawer
        Rectangle { width: parent.width; height: 1; color: Theme.borderAccent }
        Row {
            visible: panel.edited.length > 0
            x: 16; anchors.verticalCenter: parent.verticalCenter
            spacing: 8
            GcsButton {
                objectName: "hwWrite"
                width: 150; height: 28
                primary: true
                enabled: !HwView.armed && Params.linkReady
                text: "WRITE (" + panel.edited.length + ")"
                onClicked: {
                    if (panel.edited.some(n => Params.meta(n).reboot)) panel.rebootDue = true
                    Params.writeNamed(panel.edited)
                }
            }
            GcsButton { objectName: "hwDiscard"; width: 100; height: 28; text: "DISCARD"; onClicked: Params.discard(panel.edited) }
        }
        Text {
            visible: panel.edited.length === 0
            x: 16; anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 142
            wrapMode: Text.Wrap
            text: qsTr("Takes effect after a reboot")
            color: Theme.accentOrange
            font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
        }
        GcsButton {
            visible: panel.edited.length === 0
            anchors.right: parent.right; anchors.rightMargin: 16; anchors.verticalCenter: parent.verticalCenter
            width: 100; height: 28
            text: "REBOOT"
            onClicked: { Gcs.rebootAutopilot(); panel.rebootDue = false }
        }
    }
}
