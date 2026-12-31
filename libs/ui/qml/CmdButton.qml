// Tactile command button of the bottom flight console (NASA-STD-3001 / Dark-Cockpit):
// - Unengaged mode buttons stay calm graphite with a subtle mode-class pip (no competing alert fills);
// - Engaged active mode illuminates with its mode-class fill, border and bottom engaged bar;
// - Prominent safety interlocks (ARM / DISARM) carry dedicated high-contrast framing.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property string text
    property color accent: "white"
    property bool neutral: Qt.colorEqual(accent, "white")
    property bool activeMode: false
    property bool bold: false
    property bool prominent: false
    property bool pill: false
    property int fontSize: Theme.fsXs
    property real minWidth: 0
    property string tooltip: ""
    signal clicked()

    implicitWidth: Math.max(minWidth, row.implicitWidth + (prominent ? 24 : 20))
    implicitHeight: 28
    radius: pill ? Theme.radiusPill : Theme.radiusSm
    opacity: enabled ? 1 : 0.36

    color: {
        if (!enabled) return Theme.cmdButton
        if (prominent && !neutral)
            return mouse.containsMouse ? Qt.rgba(accent.r, accent.g, accent.b, 0.28) : Qt.rgba(accent.r, accent.g, accent.b, 0.16)
        if (activeMode && !neutral)
            return mouse.containsMouse ? Qt.rgba(accent.r, accent.g, accent.b, 0.26) : Qt.rgba(accent.r, accent.g, accent.b, 0.18)
        if (!neutral && mouse.containsMouse)
            return Qt.rgba(accent.r, accent.g, accent.b, 0.12)
        return mouse.containsMouse ? Theme.cmdButtonHover : Theme.cmdButton
    }
    border.width: 1
    border.color: {
        if (!enabled) return Theme.borderSubtle
        if (prominent && !neutral) return Qt.rgba(accent.r, accent.g, accent.b, 0.68)
        if (activeMode && !neutral) return Qt.rgba(accent.r, accent.g, accent.b, 0.85)
        if (!neutral && mouse.containsMouse) return Qt.rgba(accent.r, accent.g, accent.b, 0.60)
        return mouse.containsMouse ? Theme.borderHover : Theme.borderInput
    }
    Behavior on color { ColorAnimation { duration: 120 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6
        Rectangle {
            visible: !b.neutral && !b.prominent
            anchors.verticalCenter: parent.verticalCenter
            width: 5.5
            height: 5.5
            radius: 2.75
            color: b.accent
            opacity: b.activeMode || mouse.containsMouse ? 1.0 : 0.72
        }
        Text {
            id: lbl
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(b.text)
            color: (b.prominent || b.activeMode) && !b.neutral ? b.accent : Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: b.fontSize
            font.weight: b.bold || b.prominent || b.activeMode ? Font.Bold : Font.DemiBold
            font.letterSpacing: 0.08 * b.fontSize
        }
    }

    // Active mode engagement bar along the bottom edge (Automation Transparency)
    Rectangle {
        visible: b.activeMode && !b.neutral
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 2
        anchors.horizontalCenter: parent.horizontalCenter
        width: Math.max(12, parent.width - 18)
        height: 2
        radius: 1
        color: b.accent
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
