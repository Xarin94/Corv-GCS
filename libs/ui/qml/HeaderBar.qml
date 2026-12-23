// Top bar: brand and tabs on the left, what the vehicle reports of itself on the right (LINK, GNSS,
// BATT, EKF, the vehicle shown), then the theme. The buttons of the 3D view are on the view itself.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: header
    property var window: null
    property int currentTab: 0
    readonly property var tabs: compactBar ? ["FLIGHT", "PLAN", "SETUP", "CONFIG"] : ["FLIGHT DATA", "FLIGHT PLAN", "SETUP", "SYS CONFIG"]
    property bool battOpen: false
    /// Left edge of the BATT chip, for its menu under the bar (Main)
    readonly property real battX: rightRow.x + (health.x + health.battX) * rightRow.fit
    signal toggleTheme()
    signal openUpdate()
    signal linkRequested()
    signal gnssRequested()
    signal battRequested()
    signal ekfRequested()

    height: Theme.chromeTop
    color: Theme.glassToolbar
    // Narrow windows: tabs closer and the update pill shorter, so nothing overlaps
    readonly property bool narrow: width < 1380
    // A phone or small tablet: the mark without the name, short tab names, no window buttons to clear
    readonly property bool compactBar: width < 1100 || (Theme.mobile && narrow)

    Rectangle {
        anchors.bottom: parent.bottom
        width: parent.width
        height: Theme.hairline
        color: Theme.borderTab
    }

    // Background drag area for the frameless window
    MouseArea {
        anchors.fill: parent
        anchors.rightMargin: Theme.mobile ? 0 : 114
        enabled: !Theme.mobile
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
            visible: !header.compactBar
            anchors.verticalCenter: parent.verticalCenter
            spacing: 5
            Text {
                text: "CORV"
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(15)
                font.weight: Font.Bold
                font.letterSpacing: 1.0
            }
            Text {
                visible: !header.narrow
                text: "GCS"
                color: Theme.textDim
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(13)
                font.weight: Font.Medium
                font.letterSpacing: 1.0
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
        x: brand.x + brand.width + (header.compactBar ? 10 : 16)
        anchors.verticalCenter: parent.verticalCenter
        width: 1
        height: 18
        color: Theme.borderSubtle
    }

    // ── Tabs: plain words, the open one underlined ──
    Row {
        id: tabRow
        x: brandDiv.x + 10
        height: parent.height
        Repeater {
            model: header.tabs
            delegate: Item {
                id: tabBtn
                required property string modelData
                required property int index
                readonly property bool active: header.currentTab === index
                readonly property bool off: index === 1 && !Plan.missionsSupported
                opacity: off ? 0.35 : 1
                width: label.implicitWidth + (Theme.mobile ? 26 : header.width < 1160 ? 14 : header.narrow ? 18 : 28)
                height: tabRow.height
                Rectangle {
                    anchors.fill: parent
                    color: tabMouse.containsMouse && !tabBtn.off && !tabBtn.active ? Theme.hoverWash : "transparent"
                    Behavior on color { ColorAnimation { duration: 130 } }
                }
                Text {
                    id: label
                    anchors.centerIn: parent
                    text: Theme.tr(tabBtn.modelData)
                    color: tabBtn.active ? Theme.textMain : tabMouse.containsMouse ? Theme.textMutedBright : Theme.textMuted
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(header.narrow && !Theme.mobile ? 11 : 12)
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.4
                }
                Rectangle {
                    visible: tabBtn.active
                    anchors.bottom: parent.bottom
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: label.implicitWidth
                    height: 3
                    topLeftRadius: 1.5
                    topRightRadius: 1.5
                    color: Theme.accentBlue
                }
                MouseArea {
                    id: tabMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: tabBtn.off ? Qt.ForbiddenCursor : Qt.PointingHandCursor
                    onClicked: header.openTab(tabBtn.index)
                }
                ToolTip.visible: off && tabMouse.containsMouse
                ToolTip.text: Theme.tr(Plan.noMissionReason)
                ToolTip.delay: 400
            }
        }
    }

    // ── Right cluster: update · system health · vehicle · theme ──
    Row {
        id: rightRow
        anchors.right: parent.right
        // Whatever the screen and TEXT SIZE, it stays clear of the tabs: drawn smaller to the width there is
        readonly property real fit: Math.min(1, (header.width - anchors.rightMargin - tabRow.x - tabRow.width - 8) / Math.max(1, implicitWidth))
        scale: fit
        transformOrigin: Item.Right
        anchors.rightMargin: Theme.mobile ? 10 : 116      // Clears the 3 frameless window buttons cleanly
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
            color: updMouse.containsMouse ? Theme.accentA(0.22) : Theme.accentA(0.12)
            border.color: Theme.accentA(0.55)
            border.width: 1
            Text {
                id: updText
                anchors.centerIn: parent
                text: (Updates.state === "downloading" ? (header.narrow ? "" : qsTr("DOWNLOADING ")) + (Updates.progress * 100).toFixed(0) + " %"
                       : header.width < 1260 ? "↑" : header.narrow ? qsTr("UPDATE") : qsTr("UPDATE ") + Updates.latest)
                color: Theme.accentIce
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(11)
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

        // System health: LINK · GNSS · BATT · EKF
        HealthChips {
            id: health
            objectName: "healthChips"
            anchors.verticalCenter: parent.verticalCenter
            compact: header.width < 1640 * Theme.textScale
            tight: header.width < (Theme.mobile ? 1200 : 1400) * Theme.textScale
            battOpen: header.battOpen
            onLinkRequested: header.linkRequested()
            onGnssRequested: header.gnssRequested()
            onBattRequested: header.battRequested()
            onEkfRequested: header.ekfRequested()
        }

        // Active Vehicle SYS ID dropdown selector
        Rectangle {
            id: vehSelector
            objectName: "vehicleSelector"
            anchors.verticalCenter: parent.verticalCenter
            readonly property bool hasVehicles: Vehicle.vehicleCount > 0
            width: vehBtnRow.implicitWidth + 18
            height: 26
            radius: Theme.radiusSm
            color: vehPopup.visible ? Theme.bgActiveTab : (vehMouse.containsMouse && hasVehicles ? Theme.bgControlHover : Theme.bgRecessed)
            border.color: vehPopup.visible ? Theme.borderAccentMid
                        : (vehMouse.containsMouse && hasVehicles ? Theme.borderHover : Theme.borderSubtle)
            border.width: 1
            Behavior on color { ColorAnimation { duration: 120 } }

            Row {
                id: vehBtnRow
                anchors.centerIn: parent
                spacing: 6

                // Color square matching this vehicle's assigned list color
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 9
                    height: 9
                    radius: 1.5
                    color: vehSelector.hasVehicles ? Vehicle.assignedColor : Theme.textDim
                    opacity: vehSelector.hasVehicles ? 1.0 : 0.45
                    border.width: 1
                    border.color: Theme.veil(0.32)
                }

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: vehSelector.hasVehicles ? ("ID " + Vehicle.systemId)
                                                  : (Vehicle.connected ? ("ID " + Vehicle.systemId) : "NO MAV")
                    color: vehSelector.hasVehicles ? Theme.textMain : Theme.textDim
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(11)
                    font.weight: Font.DemiBold
                    font.letterSpacing: 0.5
                }

                Rectangle {
                    visible: Vehicle.vehicleCount > 1
                    anchors.verticalCenter: parent.verticalCenter
                    width: countLbl.implicitWidth + 8
                    height: 15
                    radius: 7.5
                    color: Theme.accentA(0.20)
                    border.color: Theme.accentA(0.45)
                    border.width: 1
                    Text {
                        id: countLbl
                        anchors.centerIn: parent
                        text: String(Vehicle.vehicleCount)
                        color: Theme.accentIce
                        font.family: Theme.fontData
                        font.pixelSize: Theme.px(9)
                        font.weight: Font.Bold
                    }
                }

                SvgIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    width: 10
                    height: 10
                    parts: [{ d: "M5 9l7 7 7-7", stroke: 2.1, cap: "round" }]
                    rotation: vehPopup.visible ? 180 : 0
                    Behavior on rotation { NumberAnimation { duration: 130 } }
                    color: vehSelector.hasVehicles ? Theme.textMuted : Theme.textDim
                    opacity: vehSelector.hasVehicles ? 1.0 : 0.45
                }
            }

            MouseArea {
                id: vehMouse
                anchors.fill: parent
                hoverEnabled: true
                enabled: vehSelector.hasVehicles
                cursorShape: vehSelector.hasVehicles ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: vehPopup.visible ? vehPopup.close() : vehPopup.open()
            }

            HoverTip {
                text: vehSelector.hasVehicles
                      ? qsTr("Select primary vehicle SYS ID (selected vehicle uses red trail & 3D model)")
                      : qsTr("No vehicle connected — primary SYS ID selected automatically on connection")
            }

            Popup {
                id: vehPopup
                x: Math.min(0, vehSelector.width - width)
                y: vehSelector.height + 4
                width: 228
                padding: 4
                closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

                background: Rectangle {
                    color: Theme.bgPopup
                    border.color: Theme.borderHover
                    border.width: 1
                    radius: Theme.radiusMd
                }

                contentItem: Column {
                    spacing: 2
                    Repeater {
                        model: Vehicle.vehicles
                        delegate: Rectangle {
                            id: vRow
                            required property var modelData
                            required property int index
                            width: 220
                            height: 30
                            radius: Theme.radiusXs
                            color: modelData.selected
                                   ? Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.14)
                                   : (vRowMouse.containsMouse ? Theme.bgControlHover : "transparent")
                            border.width: modelData.selected ? 1 : 0
                            border.color: Qt.rgba(255 / 255, 59 / 255, 48 / 255, 0.45)

                            Row {
                                x: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                // Assigned vehicle square color (matches map square & trail color)
                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10
                                    height: 10
                                    radius: 1.5
                                    color: vRow.modelData.color
                                    border.width: 1
                                    border.color: Theme.veil(0.38)
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: "ID " + vRow.modelData.sysId
                                    color: Theme.textMain
                                    font.family: Theme.fontData
                                    font.pixelSize: Theme.px(11)
                                    font.weight: Font.Bold
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.typeName
                                    color: Theme.textMuted
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(10)
                                    elide: Text.ElideRight
                                    width: 78
                                }
                            }

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 5

                                Rectangle {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: vRow.modelData.selected ? "#FF3B30"
                                         : (vRow.modelData.alive ? Theme.accentGreen : Theme.statusRed)
                                }

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: vRow.modelData.selected ? "PRIMARY" : (vRow.modelData.armed ? "ARM" : (vRow.modelData.alive ? "LIVE" : "LOST"))
                                    color: vRow.modelData.selected ? "#FF6B63"
                                         : (vRow.modelData.armed ? Theme.accentOrange : Theme.textDim)
                                    font.family: Theme.fontUi
                                    font.pixelSize: Theme.px(9)
                                    font.weight: Font.Bold
                                    font.letterSpacing: 0.6
                                }
                            }

                            MouseArea {
                                id: vRowMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: {
                                    Gcs.selectVehicle(vRow.modelData.sysId)
                                    vehPopup.close()
                                }
                            }
                        }
                    }
                }
            }
        }

        SquareButton {
            anchors.verticalCenter: parent.verticalCenter
            icon: Icons.theme
            tooltip: Theme.light ? "Switch to Black (Dark) mode" : "Switch to White (Light) mode"
            onClicked: header.toggleTheme()
        }
    }
}
