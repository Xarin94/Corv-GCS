// Frameless window controls integrated cleanly as a matching frosted glass pill at top-right,
// ensuring crisp visibility over bright 3D sky, satellite imagery, and both Dark / Daylight themes.
import QtQuick

Item {
    id: zone
    required property var window
    height: Theme.chromeTop

    Rectangle {
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.verticalCenter: parent.verticalCenter
        width: btnRow.implicitWidth + 8
        height: 36
        radius: Theme.radiusPill
        color: Theme.glassIsland
        border.color: Theme.borderIsland
        border.width: 1

        Row {
            id: btnRow
            anchors.centerIn: parent
            spacing: 2

            Repeater {
                model: [{ k: "min", i: Icons.minimize }, { k: "max", i: Icons.maximize }, { k: "close", i: Icons.close }]
                delegate: Rectangle {
                    required property var modelData
                    width: 30
                    height: 28
                    radius: 14
                    color: ma.containsMouse ? (modelData.k === "close" ? "#DC2626" : Theme.hoverWash) : "transparent"
                    Behavior on color { ColorAnimation { duration: 120 } }

                    SvgIcon {
                        anchors.centerIn: parent
                        width: 10
                        height: 10
                        viewBox: 12
                        parts: parent.modelData.i
                        color: ma.containsMouse && parent.modelData.k === "close" ? "#FFFFFF" : (ma.containsMouse ? Theme.textMain : Theme.textMutedBright)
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
}
