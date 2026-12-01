// Tactile command button of the bottom flight console (SpaceX Crew Dragon style): a calm
// graphite surface when neutral; a mode button wears its colour (label, edge and a light tint:
// AUTO green, RTL orange, LAND red...), a primary/critical action a stronger tint.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property string text
    property color accent: "white"
    property bool neutral: Qt.colorEqual(accent, "white")
    property bool bold: false
    property bool prominent: false
    property int fontSize: Theme.fsXs
    property real minWidth: 0
    property string tooltip: ""
    signal clicked()

    implicitWidth: Math.max(minWidth, row.implicitWidth + (prominent ? 24 : 18))
    implicitHeight: 28
    radius: Theme.radiusSm
    opacity: enabled ? 1 : 0.38

    color: {
        if (!enabled) return Theme.cmdButton
        if (prominent && !neutral)
            return mouse.containsMouse ? Qt.rgba(accent.r, accent.g, accent.b, 0.28) : Qt.rgba(accent.r, accent.g, accent.b, 0.16)
        if (!neutral)
            return mouse.containsMouse ? Qt.rgba(accent.r, accent.g, accent.b, 0.22) : Qt.rgba(accent.r, accent.g, accent.b, 0.09)
        return mouse.containsMouse ? Theme.cmdButtonHover : Theme.cmdButton
    }
    border.width: 1
    border.color: {
        if (!enabled) return Theme.borderSubtle
        if (prominent && !neutral) return Qt.rgba(accent.r, accent.g, accent.b, 0.65)
        if (!neutral) return Qt.rgba(accent.r, accent.g, accent.b, mouse.containsMouse ? 0.85 : 0.55)
        return mouse.containsMouse ? Theme.borderHover : Theme.borderInput
    }
    Behavior on color { ColorAnimation { duration: 120 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 5
        Text {
            id: lbl
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(b.text)
            color: b.neutral ? Theme.textMain : b.accent
            font.family: Theme.fontUi
            font.pixelSize: b.fontSize
            font.weight: b.bold || b.prominent ? Font.Bold : Font.DemiBold
            font.letterSpacing: 0.08 * b.fontSize
        }
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        enabled: b.enabled
        cursorShape: b.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: b.clicked()
    }
    ToolTip.visible: tooltip.length > 0 && mouse.containsMouse
    ToolTip.delay: 500
    ToolTip.text: Theme.tr(tooltip)
}
