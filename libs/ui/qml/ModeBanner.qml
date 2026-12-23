// Minimalist SpaceX-style flight mode transition pill toast.
import QtQuick
import Corv.Ui

Item {
    id: root
    width: frame.width
    height: frame.height
    visible: false
    property bool muted: false   // the change is told elsewhere
    onMutedChanged: if (muted) { anim.stop(); visible = false }

    property int lastSystemId: -1
    property string lastDisplayedMode: ""
    readonly property int sysId: Vehicle.systemId
    readonly property string mode: Vehicle.flightMode
    onSysIdChanged: {
        if (sysId !== lastSystemId) {
            lastSystemId = sysId
            lastDisplayedMode = (mode && mode !== "UNKNOWN") ? mode : ""
        }
    }
    onModeChanged: {
        if (sysId !== lastSystemId) {
            lastSystemId = sysId
            lastDisplayedMode = (mode && mode !== "UNKNOWN") ? mode : ""
            return
        }
        if (mode && mode !== "UNKNOWN" && mode !== lastDisplayedMode) {
            if (lastDisplayedMode !== "" && !muted)
                show(mode, Vehicle.modeClass)
            lastDisplayedMode = mode
        }
    }

    function show(name, category) {
        label.text = name
        frame.accent = Theme.modeColor(category)
        anim.restart()
    }

    Rectangle {
        id: frame
        property color accent: Theme.accentBlue
        width: row.implicitWidth + 36
        height: 34
        radius: Theme.radiusPill
        color: Theme.glassHudStrong
        border.width: 1
        border.color: Qt.rgba(accent.r, accent.g, accent.b, 0.55)

        Row {
            id: row
            anchors.centerIn: parent
            spacing: 8
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 6; height: 6; radius: 3
                color: frame.accent
            }
            Text {
                id: label
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(13)
                font.weight: Font.Bold
                font.letterSpacing: 1.0
                font.capitalization: Font.AllUppercase
            }
        }
    }

    SequentialAnimation {
        id: anim
        PropertyAction { target: root; property: "visible"; value: true }
        ParallelAnimation {
            NumberAnimation { target: root; property: "opacity"; from: 0; to: 1; duration: 300; easing.type: Easing.OutCubic }
            NumberAnimation { target: frame; property: "y"; from: -14; to: 0; duration: 300; easing.type: Easing.OutCubic }
        }
        PauseAnimation { duration: 1800 }
        ParallelAnimation {
            NumberAnimation { target: root; property: "opacity"; to: 0; duration: 320; easing.type: Easing.InOutQuad }
            NumberAnimation { target: frame; property: "y"; to: -8; duration: 320; easing.type: Easing.InOutQuad }
        }
        PropertyAction { target: root; property: "visible"; value: false }
    }
}
