// Left-edge lateral drawer (GCS OPTIONS): Tesla-style pill switches, collapsible
// instrument sections, clean key-value telemetry rows, RTL/Target setters, and terminal log.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Corv.Ui

Rectangle {
    id: side
    width: 282
    color: Theme.bgDrawer
    signal clearTrail()
    Rectangle { anchors.right: parent.right; width: 1; height: parent.height; color: Theme.borderAccent }

    component SectionHeader: Item {
        id: sh
        property string title
        property bool open: true
        width: parent.width
        height: 32
        Text {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr(sh.title)
            color: Theme.textMuted
            font.family: Theme.fontUi
            font.pixelSize: 11
            font.weight: Font.Bold
            font.letterSpacing: 1.5
        }
        SvgIcon {
            anchors.right: parent.right
            anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            width: 11; height: 11
            parts: [{ d: "M5 9l7 7 7-7", stroke: 2.2, cap: "round" }]
            rotation: sh.open ? 0 : -90
            Behavior on rotation { NumberAnimation { duration: 150 } }
            color: Theme.textDim
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: sh.open = !sh.open }
    }

    component Section: Column {
        id: sec
        property string title
        default property alias body: inner.data
        width: parent ? parent.width : 258
        SectionHeader { id: hdr; title: sec.title }
        Column {
            id: inner
            visible: hdr.open
            x: 16
            width: parent.width - 32
            topPadding: 2
            bottomPadding: 12
            spacing: 7
        }
        Rectangle { width: parent.width; height: 1; color: Theme.borderSection }
    }

    component SideBtn: Rectangle {
        id: gb
        property string text
        property color accent: Theme.textMain
        signal clicked()
        width: parent ? parent.width : 226
        height: 30
        radius: Theme.radiusSm
        color: gm.containsMouse && enabled ? Theme.gcsButtonHover : Theme.gcsButton
        border.width: 1
        border.color: gm.containsMouse && enabled ? Theme.borderHover : Theme.borderInput
        Behavior on color { ColorAnimation { duration: 120 } }
        Text {
            anchors.centerIn: parent
            text: Theme.tr(gb.text)
            color: gb.accent
            font.family: Theme.fontUi
            font.pixelSize: 11
            font.weight: Font.DemiBold
            font.letterSpacing: 0.8
        }
        MouseArea { id: gm; anchors.fill: parent; hoverEnabled: true; cursorShape: gb.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor; onClicked: gb.clicked() }
    }

    component Kv: Item {
        property string k
        property string v
        width: parent ? parent.width : 226
        height: 20
        Text { text: Theme.tr(parent.k); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 11; font.weight: Font.Medium; font.letterSpacing: 0.7; anchors.verticalCenter: parent.verticalCenter }
        Text { anchors.right: parent.right; text: Theme.tr(parent.v); color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
    }

    // Tesla-style pill toggle switch row
    component Check: Item {
        id: ck
        property string text
        property bool checked: false
        property string tip: ""
        signal toggled(bool on)
        width: parent ? parent.width : 226
        height: 28
        HoverTip { text: ck.tip }
        Text {
            width: parent.width - 42
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight
            text: Theme.tr(ck.text)
            color: ck.checked ? Theme.textMain : Theme.textMutedBright
            font.family: Theme.fontUi
            font.pixelSize: 11
            font.weight: Font.Medium
        }
        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 32; height: 18; radius: 9
            color: ck.checked ? Theme.accentBlue : Theme.bgControl
            border.width: 1
            border.color: ck.checked ? Theme.accentBlue : Theme.borderInput
            Behavior on color { ColorAnimation { duration: 140 } }
            Rectangle {
                y: 2.5
                x: ck.checked ? parent.width - width - 2.5 : 2.5
                width: 13; height: 13; radius: 6.5
                color: "#FFFFFF"
                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            }
        }
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: { ck.checked = !ck.checked; ck.toggled(ck.checked) } }
    }

    component Field: Item {
        id: fld
        property string k
        property alias text: f.text
        property alias placeholder: f.placeholderText
        property string tip: ""
        property real fieldWidth: 82
        signal edited(string text)
        width: parent ? parent.width : 226
        height: 25
        opacity: enabled ? 1 : 0.4
        Text { text: Theme.tr(parent.k); color: Theme.textMuted; font.family: Theme.fontUi; font.pixelSize: 11; anchors.verticalCenter: parent.verticalCenter }
        TextField {
            id: f
            anchors.right: parent.right
            width: fld.fieldWidth; height: 24
            selectByMouse: true
            placeholderTextColor: Theme.textDim
            HoverHandler { id: fh }
            ToolTip.visible: fh.hovered && fld.tip.length > 0
            ToolTip.delay: 500
            ToolTip.text: Theme.tr(fld.tip)
            padding: 0; leftPadding: 6; rightPadding: 8
            verticalAlignment: TextInput.AlignVCenter
            horizontalAlignment: Text.AlignRight
            color: Theme.textMain
            font.family: Theme.fontData
            font.pixelSize: 11
            onEditingFinished: fld.edited(text)
            background: Rectangle {
                radius: Theme.radiusSm
                color: Theme.inputBg
                border.color: f.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                border.width: 1
            }
        }
    }

    Item {
        id: drawerHdr
        width: parent.width - 1
        height: 38
        Text {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr("GCS OPTIONS")
            color: Theme.textMain
            font.family: Theme.fontDisplay
            font.pixelSize: 13
            font.weight: Font.Bold
            font.letterSpacing: 1.6
        }
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width
            height: 1
            color: Theme.borderSection
        }
    }

    Flickable {
        x: 0
        y: drawerHdr.height
        width: parent.width - 1
        height: parent.height - drawerHdr.height
        contentHeight: content.implicitHeight + 16
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {
            width: 5
            contentItem: Rectangle { radius: 2.5; color: Qt.rgba(1, 1, 1, 0.18) }
            background: Item {}
        }

        Column {
            id: content
            width: side.width - 8
            topPadding: 6

            Section {
                title: "VEHICLE"
                Kv { k: "TYPE"; v: Vehicle.connected ? Vehicle.vehicleTypeName : "--" }
                Kv { k: "SYS ID"; v: Vehicle.connected ? Vehicle.systemId : "--" }
                Kv { k: "FW"; v: Vehicle.connected && Vehicle.firmwareVersion.length > 0 ? Vehicle.firmwareVersion : "--" }
            }
            Section {
                title: "ACTIONS"
                SideBtn { text: "SET HOME"; onClicked: Gcs.setHomeHere() }
                SideBtn { text: "REBOOT FC"; enabled: !Vehicle.armed; opacity: enabled ? 1 : 0.35; onClicked: Gcs.rebootAutopilot() }
            }
            Section {
                title: "MISSION"
                SideBtn { text: Plan.readText === "READ" ? "READ MISSION" : Plan.readText; enabled: Vehicle.connected; opacity: enabled ? 1 : 0.4; onClicked: Plan.read() }
                Kv { k: qsTr("WPT:"); v: Vehicle.missionSeq + "/" + Vehicle.missionCount }
            }
            Section {
                title: "GCS OPTIONS"
                Check { text: "MUTE GCS OUTPUT"; checked: Gcs.gcsMuted; onToggled: (on) => Gcs.gcsMuted = on }
                Check {
                    text: "SHOW ADS-B TRAFFIC"
                    checked: SysConfig.adsbEnabled
                    onToggled: (on) => SysConfig.adsbEnabled = on
                }
                Check {
                    id: rotorChk
                    text: "SHOW ROTOR LOAD"
                    checked: SysConfig.jsonField("rotor-load-cfg", "enabled", true)
                    onToggled: (on) => SysConfig.setJsonField("rotor-load-cfg", "enabled", on)
                    Connections {
                        target: SysConfig
                        function onJsonFieldChanged(key) {
                            if (key === "rotor-load-cfg") rotorChk.checked = SysConfig.jsonField("rotor-load-cfg", "enabled", true)
                        }
                    }
                }
                Check {
                    text: "LTE OVERLAY"
                    tip: "LTE cell rows in the position panel, on the cellular link"
                    checked: !!Lte.cellMap.table
                    onToggled: (on) => Lte.setCellMap("table", on)
                }
                Check {
                    text: "RESTRICTED ZONES"
                    tip: "UAS geographical zones within 50 km of the vehicle and the mission, on the maps and the 3D terrain, with height warnings (120 m in Europe, 400 ft in the US)"
                    checked: GeoZones.enabled
                    onToggled: (on) => GeoZones.enabled = on
                }
                Check {
                    objectName: "framePreviewCheck"
                    text: "FRAME PREVIEW"
                    tip: "The edge of the camera's picture drawn on the ground, in the 3D view and on the mini-map: from the gimbal when the vehicle sends it, else from the fixed camera of SYS CONFIG"
                    checked: FramePreview.enabled
                    onToggled: (on) => FramePreview.enabled = on
                }
                Field {
                    visible: FramePreview.enabled && !FramePreview.reported
                    k: "CAMERA ZOOM (×)"
                    text: String(FramePreview.zoom)
                    tip: "The zoom set on the camera: this vehicle does not report it"
                    onEdited: (t) => { const z = parseFloat(t.replace(",", ".")); if (!isNaN(z)) FramePreview.zoom = z }
                }
                Text {
                    visible: FramePreview.enabled && FramePreview.status.length > 0
                    width: parent ? parent.width : 226
                    wrapMode: Text.Wrap
                    text: (FramePreview.camera ? FramePreview.camera + " · " : "") + Theme.tr(FramePreview.status) + " · FOV " + Math.round(FramePreview.hfov) + "° × " + Math.round(FramePreview.vfov) + "°"
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: 10
                }
                SideBtn { text: "CLEAR TRAIL"; onClicked: { side.clearTrail(); Gcs.notify("Trail cleared") } }
            }
            Section {
                title: "BATTERY THRESHOLDS"
                Field { id: sideWarnV; k: "WARNING CELL (V)"; text: SysConfig.batCellVWarn; tip: "Orange warning voltage per cell" }
                Field { id: sideCritV; k: "CRITICAL CELL (V)"; text: SysConfig.batCellVCrit; tip: "Red critical voltage per cell" }
                Field { id: sideMinV; k: "EMPTY CELL (V)"; text: SysConfig.batCellVMin; tip: "0% voltage per cell" }
                Field { id: sideMaxV; k: "FULL CELL (V)"; text: SysConfig.batCellVMax; tip: "100% voltage per cell" }
                Connections {
                    target: SysConfig
                    function onBatteryChanged() {
                        sideWarnV.text = SysConfig.batCellVWarn
                        sideCritV.text = SysConfig.batCellVCrit
                        sideMinV.text = SysConfig.batCellVMin
                        sideMaxV.text = SysConfig.batCellVMax
                    }
                }
                SideBtn {
                    text: "APPLY BATTERY LIMITS"
                    onClicked: {
                        SysConfig.setCellRange(sideMinV.text, sideMaxV.text)
                        SysConfig.setCellThresholds(sideWarnV.text, sideCritV.text)
                        Gcs.notify("Battery voltage limits updated")
                    }
                }
            }
            Section {
                title: "RTL OPTIONS"
                Repeater {
                    id: rtlFields
                    model: Rtl.fields
                    delegate: Column {
                        id: rf
                        required property var modelData
                        required property int index
                        readonly property string key: modelData.key
                        property alias text: rtlField.text
                        width: parent ? parent.width : 226
                        spacing: 6
                        Text { visible: rf.index === 3; text: qsTr("SMART RTL"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 1.2; topPadding: 6 }
                        Field { id: rtlField; k: rf.modelData.label; text: rf.modelData.text; tip: rf.modelData.param; enabled: rf.modelData.available }
                    }
                }
                SideBtn { text: Rtl.reading ? "READING..." : "READ FROM VEHICLE"; enabled: Vehicle.connected && !Rtl.reading; opacity: enabled ? 1 : 0.4; onClicked: Rtl.read() }
                SideBtn {
                    text: "WRITE TO VEHICLE"
                    enabled: Vehicle.connected
                    opacity: enabled ? 1 : 0.4
                    onClicked: {
                        const v = {}
                        for (let i = 0; i < rtlFields.count; ++i) v[rtlFields.itemAt(i).key] = rtlFields.itemAt(i).text
                        Rtl.write(v)
                    }
                }
            }
            Section {
                title: "TARGET"
                Field { id: targetLat; k: "LAT"; fieldWidth: 118; placeholder: "47.2603" }
                Field { id: targetLon; k: "LON"; fieldWidth: 118; placeholder: "11.3439" }
                Row {
                    width: parent.width
                    spacing: 6
                    SideBtn { width: (parent.width - 6) * 0.6; text: "SET TARGET"; onClicked: Target.set(targetLat.text, targetLon.text) }
                    SideBtn { width: (parent.width - 6) * 0.4; text: "CLEAR"; enabled: Target.active; opacity: enabled ? 1 : 0.4; onClicked: Target.clear() }
                }
            }
            Section {
                title: "MESSAGE LOG"
                Rectangle {
                    width: parent.width
                    height: 176
                    color: Theme.bgRecessed
                    border.color: Theme.borderSubtle
                    border.width: 1
                    radius: Theme.radiusSm
                    Flickable {
                        id: logView
                        anchors.fill: parent
                        anchors.margins: 8
                        contentWidth: width
                        contentHeight: log.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        property bool atEnd: true
                        onMovementEnded: atEnd = contentY >= contentHeight - height - 4
                        onContentHeightChanged: if (atEnd) contentY = Math.max(0, contentHeight - height)
                        onHeightChanged: if (atEnd) contentY = Math.max(0, contentHeight - height)
                        ScrollBar.vertical: ScrollBar { width: 5; onPressedChanged: if (!pressed) logView.atEnd = logView.contentY >= logView.contentHeight - logView.height - 4 }
                        TextEdit {
                            id: log
                            objectName: "messageLog"
                            width: logView.width - 8
                            text: Gcs.messageLog
                            readOnly: true
                            selectByMouse: true
                            selectionColor: Theme.accentBlue
                            selectedTextColor: "#FFFFFF"
                            wrapMode: TextEdit.Wrap
                            textFormat: TextEdit.PlainText
                            color: Theme.textMutedBright
                            font.family: Theme.fontData
                            font.pixelSize: 11
                        }
                    }
                }
            }
            Section {
                title: "LOG REPLAY"
                visible: Replay.sectionVisible
                SideBtn {
                    text: Replay.loading ? "LOADING..." : "OPEN LOG FILE..."
                    enabled: Replay.openEnabled
                    opacity: enabled ? 1 : 0.4
                    onClicked: replayDialog.open()
                }
                Rectangle {
                    visible: Replay.loaded
                    width: parent.width
                    height: info.implicitHeight + 16
                    radius: Theme.radiusSm
                    color: Theme.bgElevated
                    border.color: Theme.borderSubtle
                    border.width: 1
                    Column {
                        id: info
                        x: 10; y: 8
                        width: parent.width - 20
                        spacing: 5
                        Repeater {
                            model: [["FILE", Replay.fileName], ["FORMAT", Replay.format], ["DUR", Replay.durationText], ["MSGS", String(Replay.messages)]]
                            delegate: Item {
                                required property var modelData
                                width: info.width
                                height: 15
                                Text { text: Theme.tr(parent.modelData[0]); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.DemiBold; font.letterSpacing: 0.8 }
                                Text {
                                    anchors.right: parent.right
                                    width: Math.min(implicitWidth, 140)
                                    horizontalAlignment: Text.AlignRight
                                    elide: Text.ElideMiddle
                                    text: Theme.tr(parent.modelData[1])
                                    color: Theme.textMain
                                    font.family: Theme.fontData; font.pixelSize: 11
                                }
                            }
                        }
                        SideBtn { text: "UNLOAD"; onClicked: Replay.unload() }
                    }
                }
                Text {
                    visible: !Replay.loaded
                    width: parent.width
                    wrapMode: Text.Wrap
                    textFormat: Text.StyledText
                    text: "Load an ArduPilot <b>.tlog</b> or <b>.bin</b> to replay a past flight."
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: 11
                    lineHeight: 1.35
                }
            }
        }
    }

    FileDialog {
        id: replayDialog
        title: "Open ArduPilot log"
        currentFolder: Replay.logsFolder
        nameFilters: ["ArduPilot logs (*.tlog *.bin)", "All files (*)"]
        onAccepted: Replay.open(selectedFile)
    }
}
