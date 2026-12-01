// Telemetry cell of the FLIGHT card (right column): the label on top (full width, never
// squeezed by the unit), the value below in tabular figures with its unit right after it;
// primary cells (the two main fields, one over the other) are larger with a blue edge, compact
// ones (the 2x2 grid of the other four) smaller. The figures grow with the cell's width.
import QtQuick

Rectangle {
    id: cell
    property string label
    property string value
    property string unit
    property bool primary: false
    property bool compact: false
    property bool alignRight: false
    property color valueColor: primary ? Theme.hudText : Theme.hudTextSub
    property bool topBorder: false

    // Windows shorter than 1080 px get slightly tighter cells, so the telemetry column fits
    readonly property real dens: Math.max(0.75, Math.min(1, Theme.winH / 1080))
    readonly property real padH: primary ? 12 : 10
    readonly property real padV: Math.round((primary ? 9 : (compact ? 7 : 8)) * dens)
    readonly property int valuePx: Math.round(dens * (primary ? Math.max(26, Math.min(40, width * 0.16))
                                                             : Math.max(17, Math.min(compact ? 24 : 26, width * 0.145))))
    implicitHeight: padV * 2 + lbl.implicitHeight + valRow.height + (primary ? 2 : 0)

    radius: Theme.radiusSm
    color: primary ? Theme.glassCellPrimary : Theme.glassCell
    border.width: 1
    border.color: primary ? Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.32) : Theme.borderSubtle

    Rectangle {
        visible: cell.primary
        x: cell.alignRight ? parent.width - width : 0
        y: 6
        width: 2.5
        height: parent.height - 12
        radius: 1.25
        color: Theme.accentBlue
    }

    Text {
        id: lbl
        x: cell.padH
        y: cell.padV
        width: parent.width - cell.padH * 2
        elide: Text.ElideRight
        horizontalAlignment: cell.alignRight ? Text.AlignRight : Text.AlignLeft
        text: Theme.tr(cell.label).toUpperCase()
        color: Theme.hudTextLbl
        font.family: Theme.fontUi
        font.pixelSize: cell.primary ? 11 : 10
        font.weight: Font.Bold
        font.letterSpacing: 0.7
    }

    Item {
        id: valRow
        x: cell.padH
        anchors.top: lbl.bottom
        anchors.topMargin: cell.primary ? 2 : 0
        width: parent.width - cell.padH * 2
        height: Math.round(val.implicitHeight * 0.92)

        Row {
            anchors.left: cell.alignRight ? undefined : parent.left
            anchors.right: cell.alignRight ? parent.right : undefined
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Text {
                id: val
                width: Math.min(implicitWidth, valRow.width - (unitTxt.visible ? unitTxt.implicitWidth + 4 : 0))
                elide: Text.ElideRight
                text: cell.value
                color: cell.valueColor
                font.family: Theme.fontDisplay
                font.weight: cell.primary ? Font.Bold : Font.DemiBold
                font.pixelSize: cell.valuePx
                font.features: { "tnum": 1 }
            }
            Text {
                id: unitTxt
                visible: cell.unit.length > 0
                anchors.baseline: val.baseline
                text: cell.unit
                color: Theme.textMuted
                font.family: Theme.fontData
                font.pixelSize: cell.primary ? 12 : 11
                font.weight: Font.Medium
            }
        }
    }
}
