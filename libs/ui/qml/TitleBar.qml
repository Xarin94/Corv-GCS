// Frameless window drag handle & subtle right-edge window controls integrated cleanly
// over the unified 48 px top bar: drag anywhere on empty header space, minimal controls on right.
import QtQuick

Item {
    id: zone
    required property var window
    height: Theme.chromeTop

    HoverHandler { id: hover }

    Row {
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        spacing: 3
        opacity: hover.hovered ? 1 : 0.55
        Behavior on opacity { NumberAnimation { duration: 160 } }

        Repeater {
            model: [{ k: "min", i: Icons.minimize }, { k: "max", i: Icons.maximize }, { k: "close", i: Icons.close }]
            delegate: Rectangle {
                required property var modelData
                width: 32
                height: 32
                radius: Theme.radiusSm
                color: ma.containsMouse ? (modelData.k === "close" ? "#DC2626" : Theme.hoverWash) : "transparent"
                Behavior on color { ColorAnimation { duration: 120 } }

                SvgIcon {
                    anchors.centerIn: parent
                    width: 11
                    height: 11
                    viewBox: 12
                    parts: parent.modelData.i
                    color: ma.containsMouse && parent.modelData.k === "close" ? "#FFFFFF" : (ma.containsMouse ? Theme.textMain : Theme.textMuted)
                }
                MouseArea {
                    id: ma
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (parent.modelData.k === "min") zone.window.showMinimized()
                        else if (parent.modelData.k === "max") zone.window.visibility === Window.Maximized ? zone.window.showNormal() : zone.window.showMaximized()
                        else zone.window.close()
                    }
                }
            }
        }
    }
}
