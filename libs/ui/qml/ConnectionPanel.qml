// SETUP → CONNECTION card: transport selector, endpoint parameters, and primary link actions.
import QtQuick
import QtQuick.Controls.Basic

SetupPanel {
    id: panel
    title: "CONNECTION"

    /// The kinds of link there are (LinkTypes.cpp)
    readonly property var types: Gcs.linkTypes()

    function suggest() {
        if (Vehicle.connected) return
        const i = types.findIndex(t => t.id === Plan.platformConnType)
        if (i >= 0) { typeBox.currentIndex = i; Gcs.setSetting("conn-type", types[i].id) }
        const b = baudBox.model.indexOf(String(Plan.platformBaud))
        if (b >= 0) baudBox.currentIndex = b
    }
    Connections { target: Plan; function onPlatformChanged() { panel.suggest() } }

    readonly property var kind: types[typeBox.currentIndex]
    readonly property string type: kind.id
    readonly property bool dji: kind.protocol === "dji"
    readonly property bool serial: kind.serial
    property var ports: []

    component ConnCombo: DarkCombo {
        width: 324
        height: 30
        itemHeight: 26
        font.pixelSize: 12
    }
    component ConnInput: TextField {
        id: ci
        width: 324
        height: 30
        leftPadding: 10
        rightPadding: 10
        color: Theme.textMain
        placeholderTextColor: Theme.textDim
        selectionColor: Qt.rgba(76 / 255, 154 / 255, 1, 0.32)
        selectedTextColor: Theme.textMain
        selectByMouse: true
        font.family: Theme.fontData
        font.pixelSize: 12
        background: Rectangle {
            radius: Theme.radiusSm
            color: Theme.inputBg
            border.color: ci.activeFocus ? Theme.borderAccentMid : (ci.hovered ? Theme.borderHover : Theme.borderInput)
            border.width: Theme.hairline
        }
    }
    component ConnBtn: Rectangle {
        id: gb
        property string text
        property bool connect: false
        signal clicked()
        width: 324
        height: 32
        radius: Theme.radiusSm
        color: connect ? Qt.rgba(34 / 255, 197 / 255, 94 / 255, gm.containsMouse ? 0.24 : 0.15)
                       : (gm.containsMouse ? Theme.gcsButtonHover : Theme.gcsButton)
        border.width: Theme.hairline
        border.color: connect ? (gm.containsMouse ? Theme.accentGreen : Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.55))
                              : (gm.containsMouse ? Theme.borderHover : Theme.borderInput)
        Behavior on color { ColorAnimation { duration: 120 } }
        Text {
            anchors.centerIn: parent
            text: Theme.tr(gb.text)
            color: gb.connect ? "#4ADE80" : Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: 12
            font.weight: Font.DemiBold
            font.letterSpacing: 1
        }
        MouseArea { id: gm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: gb.clicked() }
    }

    Column {
        spacing: 5
        CfgLabel { text: qsTr("CONNECTION TYPE") }
        ConnCombo {
            id: typeBox
            model: panel.types.map(t => Theme.tr(t.label))
            currentIndex: Math.max(0, panel.types.findIndex(t => t.id === Gcs.setting("conn-type", "mavlink-serial")))
            onActivated: {
                Gcs.setSetting("conn-type", panel.type)
                if (panel.serial) panel.ports = Gcs.serialPorts()
            }
        }
        Text {
            width: 324
            wrapMode: Text.Wrap
            text: Vehicle.connected
                  ? qsTr("Link active — you can connect additional links simultaneously (each vehicle must have a unique SYS ID).")
                  : Plan.platformLabel + ": " + Theme.tr(Plan.platformConnLabel)
                    + (Plan.platformBaud > 0 ? qsTr(" at ") + Plan.platformBaud + qsTr(" baud (pre-selected — change it if your setup differs).")
                                             : qsTr(" (pre-selected — change it if your setup differs)."))
            color: Theme.textMuted
            font.family: Theme.fontUi
            font.pixelSize: 11
            lineHeight: 1.35
            topPadding: 2
        }
    }

    Column {
        objectName: "mspProfile"
        visible: panel.kind.protocol === "msp"
        spacing: 5
        CfgLabel { text: qsTr("POLL RATE") }
        ConnCombo {
            readonly property var profiles: ["normal", "slow"]
            model: [Theme.tr("Normal (USB / 115200)"), Theme.tr("Slow link (long-range radio)")]
            currentIndex: Math.max(0, profiles.indexOf(Gcs.setting("msp-profile", "normal")))
            onActivated: Gcs.setSetting("msp-profile", profiles[currentIndex])
            HoverTip { text: "MSP is request/response — the poll rate is the telemetry rate" }
        }
    }

    Column {
        visible: panel.serial
        spacing: 6
        CfgLabel { text: qsTr("SERIAL PORT") }
        ConnCombo {
            id: portBox
            model: panel.ports.length ? panel.ports.map(p => p.label) : ["-- Scan ports --"]
        }
        ConnBtn { text: "SCAN"; onClicked: panel.ports = Gcs.serialPorts() }
    }
    Column {
        // The PC side of the bridge makes a port the scan does not list (a pseudo-terminal)
        visible: panel.type === "dji-serial"
        spacing: 5
        CfgLabel { text: qsTr("OR PORT PATH") }
        ConnInput { id: djiPath; objectName: "djiPath"; text: Gcs.setting("dji-path", ""); placeholderText: "/tmp/ttyDUML0" }
    }
    Column {
        visible: panel.serial && panel.kind.port > 0   // else the rate means nothing on that port
        spacing: 5
        CfgLabel { text: qsTr("BAUD RATE") }
        ConnCombo {
            id: baudBox
            model: ["9600", "19200", "38400", "57600", "115200", "230400", "460800", "921600"]
            currentIndex: panel.type === "msp-serial" ? 4 : 3
        }
    }

    Column {
        visible: panel.type === "mavlink-udp"
        spacing: 5
        CfgLabel { text: qsTr("UDP HOST") }
        ConnInput { id: udpHost; text: Gcs.setting("udp-host", "127.0.0.1") }
        CfgLabel { text: qsTr("UDP PORT"); topPadding: 6 }
        ConnInput { id: udpPort; text: Gcs.setting("udp-port", "14550") }
    }
    Column {
        visible: panel.type === "mavlink-tcp" || panel.type === "msp-tcp"
        spacing: 5
        CfgLabel { text: qsTr("TCP HOST") }
        ConnInput { id: tcpHost; text: Gcs.setting("tcp-host", "127.0.0.1"); placeholderText: qsTr("Simulator IP (e.g. 192.168.x.x)") }
        CfgLabel { text: qsTr("TCP PORT"); topPadding: 6 }
        ConnInput { id: tcpPort; text: Gcs.setting("tcp-port", "5760") }
    }

    Column {
        visible: panel.type === "dji-tcp"
        spacing: 5
        CfgLabel { text: qsTr("TCP HOST") }
        ConnInput { id: djiHost; text: Gcs.setting("dji-host", "127.0.0.1") }
        CfgLabel { text: qsTr("TCP PORT"); topPadding: 6 }
        ConnInput { id: djiTcpPort; text: Gcs.setting("dji-tcp-port", "14650") }
    }
    Column {
        visible: panel.type === "dji-udp"
        spacing: 5
        CfgLabel { text: qsTr("UDP PORT") }
        ConnInput { id: djiUdpPort; text: Gcs.setting("dji-udp-port", "14651") }
    }
    Text {
        visible: panel.kind.note.length > 0
        width: 324
        wrapMode: Text.Wrap
        text: Theme.tr(panel.kind.note)
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: 11
        lineHeight: 1.35
    }

    Column {
        topPadding: 4
        spacing: 8
        ConnBtn {
            text: Gcs.connectionState === "CONNECTING"
                  ? "CONNECTING..."
                  : (Gcs.activeLinks.length > 0 ? "ADD / CONNECT LINK" : "CONNECT")
            connect: true
            onClicked: {
                const t = panel.type
                if (t === "mavlink-udp") {
                    Gcs.setSetting("udp-host", udpHost.text); Gcs.setSetting("udp-port", udpPort.text)
                    Gcs.connectType(t, udpHost.text, parseInt(udpPort.text))
                } else if (t === "mavlink-tcp" || t === "msp-tcp") {
                    Gcs.setSetting("tcp-host", tcpHost.text); Gcs.setSetting("tcp-port", tcpPort.text)
                    Gcs.connectType(t, tcpHost.text, parseInt(tcpPort.text))
                } else if (t === "dji-tcp") {
                    Gcs.setSetting("dji-host", djiHost.text); Gcs.setSetting("dji-tcp-port", djiTcpPort.text)
                    Gcs.connectType(t, djiHost.text, parseInt(djiTcpPort.text))
                } else if (t === "dji-udp") {
                    Gcs.setSetting("dji-udp-port", djiUdpPort.text)
                    Gcs.connectType(t, "", parseInt(djiUdpPort.text))
                } else if (t === "dji-serial") {
                    const path = djiPath.text.trim()
                    Gcs.setSetting("dji-path", path)
                    const port = panel.ports[portBox.currentIndex]
                    Gcs.connectType(t, path.length ? path : port ? port.path : "", 115200)
                } else {
                    const p = panel.ports[portBox.currentIndex]
                    Gcs.connectType(t, p ? p.path : "", parseInt(baudBox.currentText))
                }
            }
        }
        ConnBtn {
            text: Gcs.activeLinks.length > 1 ? "DISCONNECT ALL" : "DISCONNECT"
            onClicked: Gcs.disconnectLink()
        }
        Column {
            visible: Gcs.activeLinks.length > 0
            width: 324
            topPadding: 6
            spacing: 5
            CfgLabel { text: qsTr("ACTIVE LINKS") }
            Repeater {
                model: Gcs.activeLinks
                delegate: Rectangle {
                    id: lkRow
                    required property var modelData
                    width: 324
                    height: 30
                    radius: Theme.radiusSm
                    color: Theme.bgRecessed
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Text {
                        x: 10
                        width: 196
                        anchors.verticalCenter: parent.verticalCenter
                        text: lkRow.modelData.label
                        color: Theme.textMain
                        font.family: Theme.fontData
                        font.pixelSize: 11
                        elide: Text.ElideMiddle
                    }
                    Text {
                        anchors.right: closeLkBtn.left
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        text: Number(lkRow.modelData.kbps || 0).toFixed(1) + " kb/s"
                        color: Theme.textDim
                        font.family: Theme.fontData
                        font.pixelSize: 10
                    }
                    Rectangle {
                        id: closeLkBtn
                        anchors.right: parent.right
                        anchors.rightMargin: 5
                        anchors.verticalCenter: parent.verticalCenter
                        width: 48
                        height: 20
                        radius: Theme.radiusXs
                        color: closeLkMouse.containsMouse ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.22) : Theme.bgControl
                        border.color: closeLkMouse.containsMouse ? Theme.statusRed : Theme.borderInput
                        border.width: 1
                        Text {
                            anchors.centerIn: parent
                            text: "CLOSE"
                            color: closeLkMouse.containsMouse ? Theme.statusRed : Theme.textMuted
                            font.family: Theme.fontUi
                            font.pixelSize: 9
                            font.weight: Font.Bold
                        }
                        MouseArea {
                            id: closeLkMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: Gcs.disconnectLinkId(lkRow.modelData.id)
                        }
                    }
                }
            }
        }
        Text {
            visible: Gcs.lastError.length > 0
            width: 324
            topPadding: 4
            wrapMode: Text.Wrap
            text: qsTr("Connection failed: ") + Gcs.lastError
            color: Theme.statusRed
            font.family: Theme.fontUi
            font.pixelSize: 11
        }
    }
}
