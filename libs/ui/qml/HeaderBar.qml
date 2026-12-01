// Unified 48 px Aerospace Top Bar: brand mark on the left, segmented pill navigation
// in the centre-left, and vision controls + FPS + update pill on the right.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: header
    property var window: null
    property int currentTab: 0
    readonly property var tabs: ["FLIGHT DATA", "FLIGHT PLAN", "SETUP", "SYS CONFIG"]
    property real fps: 0
    property bool satellite: true
    property bool firstPerson: true
    property bool horizonLock: false
    property bool trajectory: false
    signal toggleSatellite()
    signal toggleCamera()
    signal toggleHorizonLock()
    signal toggleTrajectory()
    signal toggleTheme()
    signal openUpdate()

    height: Theme.chromeTop
    color: Theme.glassToolbar
    // Narrow windows: the FPS tag goes and the update pill shortens, so nothing overlaps the tabs
    readonly property bool narrow: width < 1320

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: Theme.hairline
        color: Theme.borderTab
    }

    // Background drag area for the frameless window
    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: 114
        onPressed: if (header.window) header.window.startSystemMove()
        onDoubleClicked: if (header.window) {
            header.window.visibility === Window.Maximized ? header.window.showNormal() : header.window.showMaximized()
        }
    }

    function openTab(i) { if (i !== 1 || Plan.missionsSupported) currentTab = i }
    Connections {
        target: Plan
        function onPlatformChanged() { if (!Plan.missionsSupported && header.currentTab === 1) header.currentTab = 0 }
    }
    Component.onCompleted: if (!Plan.missionsSupported && currentTab === 1) currentTab = 0
    Shortcut { sequence: "Ctrl+1"; onActivated: header.openTab(0) }
    Shortcut { sequence: "Ctrl+2"; onActivated: header.openTab(1) }
    Shortcut { sequence: "Ctrl+3"; onActivated: header.openTab(2) }
    Shortcut { sequence: "Ctrl+4"; onActivated: header.openTab(3) }

    // ── Brand mark ──
    Row {
        id: brand
        x: 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 8

        // Minimal geometric telemetry diamond/chevron mark
        Canvas {
            id: brandCanvas
            width: 16
            height: 16
            anchors.verticalCenter: parent.verticalCenter
            readonly property color strokeCol: Theme.textMain
            onStrokeColChanged: requestPaint()
            onPaint: {
                const ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                ctx.strokeStyle = strokeCol.toString()
                ctx.lineWidth = 1.6
                ctx.beginPath()
                ctx.moveTo(8, 1.5)
                ctx.lineTo(14.5, 13.5)
                ctx.lineTo(8, 10.2)
                ctx.lineTo(1.5, 13.5)
                ctx.closePath()
                ctx.stroke()
            }
        }

        Row {
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5
            Text {
                text: "CORV"
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: 15
                font.weight: Font.Bold
                font.letterSpacing: 3
            }
            Text {
                text: "GCS"
                color: Theme.textDim
                font.family: Theme.fontDisplay
                font.pixelSize: 13
                font.weight: Font.Medium
                font.letterSpacing: 2
                anchors.baseline: parent.children[0].baseline
            }
        }
    }
    Item {
        x: brand.x
        y: brand.y - 4
        width: brand.width
        height: brand.height + 8
        HoverHandler { cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: Qt.openUrlExternally("https://www.corvsystems.com") }
        HoverTip { text: "www.corvsystems.com" }
    }

    // Subtle vertical divider
    Rectangle {
        id: brandDiv
        x: brand.x + brand.width + 16
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 18
        color: Theme.borderSubtle
    }

    // ── Segmented Navigation Track (Tesla / SpaceX style) ──
    Rectangle {
        id: navTrack
        x: brandDiv.x + 16
        anchors.verticalCenter: parent.verticalCenter
        width: tabRow.implicitWidth + 8
        height: 38
        radius: Theme.radiusMd
        color: Theme.bgRecessed
        border.color: Theme.borderSubtle
        border.width: 1

        Row {
            id: tabRow
            x: 4
            y: 4
            spacing: 3
            Repeater {
                model: header.tabs
                delegate: Rectangle {
                    required property string modelData
                    required property int index
                    readonly property bool active: header.currentTab === index
                    readonly property bool off: index === 1 && !Plan.missionsSupported
                    opacity: off ? 0.35 : 1
                    width: label.implicitWidth + 28
                    height: 30
                    radius: Theme.radiusSm
                    color: active ? Theme.bgActiveTab : (tabMouse.containsMouse && !off ? Theme.hoverWash : "transparent")
                    border.width: active ? 1 : 0
                    border.color: Theme.borderInput
                    Behavior on color { ColorAnimation { duration: 130 } }

                    ToolTip.visible: off && tabMouse.containsMouse
                    ToolTip.text: Theme.tr(Plan.noMissionReason)
                    ToolTip.delay: 400

                    Row {
                        anchors.centerIn: parent
                        spacing: 6
                        Rectangle {
                            visible: parent.parent.active
                            anchors.verticalCenter: parent.verticalCenter
                            width: 5
                            height: 5
                            radius: 2.5
                            color: Theme.accentBlue
                        }
                        Text {
                            id: label
                            text: Theme.tr(parent.parent.modelData)
                            color: parent.parent.active ? Theme.textMain : (tabMouse.containsMouse ? Theme.textMutedBright : Theme.textMuted)
                            font.family: Theme.fontUi
                            font.pixelSize: 12
                            font.weight: parent.parent.active ? Font.DemiBold : Font.Medium
                            font.letterSpacing: 1.1
                        }
                    }

                    MouseArea {
                        id: tabMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: parent.off ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                        onClicked: header.openTab(parent.index)
                    }
                }
            }
        }
    }

    // ── Right cluster: Update pill · FPS readout · Vision controls capsule ──
    Row {
        anchors.right: parent.right
        anchors.rightMargin: 116      // Clears the 3 frameless window buttons cleanly
        anchors.verticalCenter: parent.verticalCenter
        spacing: 10

        // Update notice pill
        Rectangle {
            id: updateBtn
            visible: Updates.notice
            anchors.verticalCenter: parent.verticalCenter
            width: updText.implicitWidth + 20
            height: 26
            radius: Theme.radiusPill
            color: updMouse.containsMouse ? Qt.rgba(76 / 255, 154 / 255, 1, 0.22) : Qt.rgba(76 / 255, 154 / 255, 1, 0.12)
            border.color: Qt.rgba(76 / 255, 154 / 255, 1, 0.55)
            border.width: 1
            Text {
                id: updText
                anchors.centerIn: parent
                text: (Updates.state === "downloading" ? (header.narrow ? "" : qsTr("DOWNLOADING ")) + (Updates.progress * 100).toFixed(0) + " %"
                       : header.narrow ? qsTr("UPDATE") : qsTr("UPDATE ") + Updates.latest)
                color: Theme.accentIce
                font.family: Theme.fontUi
                font.pixelSize: 11
                font.weight: Font.DemiBold
                font.letterSpacing: 0.8
            }
            MouseArea {
                id: updMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: header.openUpdate()
            }
        }

        // Subtle FPS telemetry tag (shown on FLIGHT DATA where the 3D viewport renders)
        Rectangle {
            visible: header.currentTab === 0 && !header.narrow
            anchors.verticalCenter: parent.verticalCenter
            width: fpsText.implicitWidth + 14
            height: 24
            radius: Theme.radiusSm
            color: Theme.bgRecessed
            border.color: Theme.borderSubtle
            border.width: 1
            Text {
                id: fpsText
                anchors.centerIn: parent
                text: (header.fps > 0 ? header.fps.toFixed(0) : "--") + " FPS"
                color: Theme.textDim
                font.family: Theme.fontData
                font.pixelSize: 10
                font.letterSpacing: 0.5
            }
        }

        // Vision & Theme Controls Capsule: 3D/FPV viewport toggles appear only on FLIGHT DATA
        // (Control-Display Integration: no hidden-target toggles on FLIGHT PLAN / SETUP / SYS CONFIG)
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: visionRow.implicitWidth + 8
            height: 42
            radius: Theme.radiusMd
            color: Theme.bgRecessed
            border.color: Theme.borderSubtle
            border.width: 1

            Row {
                id: visionRow
                x: 4
                y: 4
                spacing: 4
                SquareButton {
                    visible: header.currentTab === 0
                    objectName: "btnFpv"
                    icon: Icons.fpv
                    active: Fpv.active || Fpv.connecting
                    accent: Fpv.mode === 2 ? Theme.accentOrange : Theme.accentBlue
                    opacity: Fpv.connecting ? 0.6 : 1
                    tooltip: Fpv.tip
                    onClicked: Fpv.click()
                }
                SquareButton { visible: header.currentTab === 0; icon: Icons.satellite; active: header.satellite; tooltip: "Satellite imagery (M) — off: schematic isoline view"; onClicked: header.toggleSatellite() }
                SquareButton { visible: header.currentTab === 0; label: header.firstPerson ? "1P" : "3P"; active: !header.firstPerson; tooltip: "Toggle 1st/3rd person camera (C)"; onClicked: header.toggleCamera() }
                SquareButton { visible: header.currentTab === 0; icon: Icons.tilt; active: header.horizonLock; tooltip: "Horizon-lock view — pitch always level (T)"; onClicked: header.toggleHorizonLock() }
                SquareButton { visible: header.currentTab === 0; icon: Icons.trajectory; active: header.trajectory; tooltip: "Predicted trajectory corridor (P)"; onClicked: header.toggleTrajectory() }
                SquareButton { icon: Icons.theme; active: Theme.light; tooltip: Theme.light ? "Switch to Black (Dark) mode" : "Switch to White (Light) mode"; onClicked: header.toggleTheme() }
            }
        }
    }
}
