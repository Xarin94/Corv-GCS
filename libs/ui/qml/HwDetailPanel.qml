// The panel of the box chosen in SETUP → FUNCTIONAL VIEW: its state and why, its settings with the
// parameter each comes from; of the flight controller, the sensors on it and the subsystems too.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: panel
    property var info: ({})
    readonly property bool isFc: info.id === "fc"
    signal closed()
    signal openParam(string name)

    function stateColor(st) { return st === 1 ? Theme.accentGreen : st === 2 ? Theme.accentRed : Theme.textDim }
    function stateName(st) { return st === 1 ? qsTr("ACTIVE") : st === 2 ? qsTr("DEAD") : qsTr("NOT KNOWN") }

    color: Theme.bgDrawer
    Rectangle { width: 1; height: parent.height; color: Theme.borderAccent }

    component Heading: Text {
        color: Theme.textMuted
        font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.8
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
            x: 16; y: 14
            width: flick.width - 32

            Item {
                width: parent.width; height: 40
                Text {
                    text: Theme.tr(panel.info.kind || "")
                    color: Theme.textDim
                    font.family: Theme.fontUi; font.pixelSize: 9; font.weight: Font.Bold; font.letterSpacing: 0.8
                }
                Text {
                    y: 14
                    width: parent.width - 30
                    elide: Text.ElideRight
                    text: panel.isFc ? (panel.info.detail || panel.info.name || "") : Theme.tr(panel.info.title || "")
                    color: Theme.textMain
                    font.family: Theme.fontDisplay; font.pixelSize: 15; font.weight: Font.Bold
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
                font.family: Theme.fontUi; font.pixelSize: 12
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
                            font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Bold; font.letterSpacing: 0.5
                        }
                    }
                    Text {
                        visible: text.length > 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: Theme.tr(panel.info.why || "")
                        color: Theme.textMutedBright
                        font.family: Theme.fontUi; font.pixelSize: 11
                    }
                    Text {
                        visible: text.length > 0
                        width: parent.width
                        wrapMode: Text.Wrap
                        text: panel.info.reading || ""
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: 12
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
                        font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.DemiBold
                    }
                    Text {
                        anchors.right: parent.right; y: 4
                        text: sensor.modelData.name
                        color: Theme.textMain
                        font.family: Theme.fontData; font.pixelSize: 11
                    }
                    Text {
                        x: 16; y: 21
                        width: parent.width * 0.55
                        elide: Text.ElideRight
                        text: sensor.modelData.reading || Theme.tr(sensor.modelData.why)
                        color: sensor.modelData.state === 0 ? Theme.textDim : panel.stateColor(sensor.modelData.state)
                        font.family: sensor.modelData.reading ? Theme.fontData : Theme.fontUi; font.pixelSize: 10
                    }
                    Text {
                        anchors.right: parent.right; y: 21
                        text: sensor.modelData.detail
                        color: Theme.textMuted
                        font.family: Theme.fontData; font.pixelSize: 10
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
                            font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Medium
                        }
                        HoverTip { text: chip.modelData.why }
                    }
                }
            }

            // ── Settings ──
            Heading { visible: (panel.info.facts || []).length > 0; text: panel.isFc ? qsTr("BOARD AND FIRMWARE") : qsTr("SETTINGS") }
            Repeater {
                model: panel.info.facts || []
                delegate: Item {
                    id: fact
                    required property var modelData
                    readonly property bool linked: modelData.param.length > 0
                    width: col.width
                    height: Math.max(factValue.implicitHeight, factName.height) + 11
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Column {
                        id: factName
                        y: 5
                        width: parent.width * 0.44
                        Text {
                            width: parent.width
                            elide: Text.ElideRight
                            text: Theme.tr(fact.modelData.name)
                            color: Theme.textMuted
                            font.family: Theme.fontUi; font.pixelSize: 11
                        }
                        Text {
                            visible: fact.linked
                            width: parent.width
                            elide: Text.ElideRight
                            text: fact.modelData.param
                            color: paramHover.hovered ? Theme.accentBlue : Theme.textDim
                            font.family: Theme.fontData; font.pixelSize: 9
                            font.underline: paramHover.hovered
                            HoverHandler { id: paramHover; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: panel.openParam(fact.modelData.param) }
                        }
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
                        font.family: Theme.fontData; font.pixelSize: 11
                    }
                }
            }
        }
    }
}
