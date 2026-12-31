// Left-edge lateral drawer (GCS OPTIONS): Tesla-style pill switches, collapsible
// instrument sections, clean key-value telemetry rows, RTL/Target setters, and terminal log.
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import Corv.Ui

Rectangle {
    id: side
    property bool embedded: false
    width: 282
    color: Theme.bgDrawer
    signal clearTrail()
    signal closeRequested()
    Rectangle { visible: !side.embedded; anchors.right: parent.right; width: 1; height: parent.height; color: Theme.borderAccent }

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
            font.letterSpacing: 0.8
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
        property bool defaultOpen: true
        default property alias body: inner.data
        width: parent ? parent.width : 258
        SectionHeader { id: hdr; title: sec.title; open: sec.defaultOpen }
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
        MouseArea { anchors.fill: parent; cursorShape: Qt.PointingHandCursor; onClicked: ck.toggled(!ck.checked) }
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
        visible: !side.embedded
        width: parent.width - 1
        height: side.embedded ? 0 : 38
        Text {
            x: 16
            anchors.verticalCenter: parent.verticalCenter
            text: Theme.tr("GCS OPTIONS")
            color: Theme.textMain
            font.family: Theme.fontDisplay
            font.pixelSize: 13
            font.weight: Font.Bold
            font.letterSpacing: 0.8
        }
        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 24; height: 24; radius: Theme.radiusSm
            color: closeMouse.containsMouse ? Theme.hoverWash : "transparent"
            Text { anchors.centerIn: parent; text: "✕"; color: closeMouse.containsMouse ? Theme.textMain : Theme.textMuted; font.pixelSize: 11 }
            MouseArea { id: closeMouse; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: side.closeRequested() }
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
            contentItem: Rectangle { radius: 2.5; color: Theme.veil(0.18) }
            background: Item {}
        }

        Column {
            id: content
            width: side.width - 8
            topPadding: 8

            // Compact vehicle identity strip (always visible without taking a full section)
            Rectangle {
                x: 16
                width: parent.width - 32
                height: 44
                radius: Theme.radiusSm
                color: Theme.bgRecessed
                border.color: Theme.borderSubtle
                border.width: 1
                Row {
                    anchors.fill: parent
                    anchors.leftMargin: 8
                    anchors.rightMargin: 8
                    Repeater {
                        model: [
                            ["VEHICLE", Vehicle.connected ? Vehicle.vehicleTypeName : "--"],
                            ["SYS ID", Vehicle.connected ? String(Vehicle.systemId) : "--"],
                            ["FW", Vehicle.connected && Vehicle.firmwareVersion.length > 0 ? Vehicle.firmwareVersion : "--"]
                        ]
                        delegate: Column {
                            required property var modelData
                            width: parent.width / 3
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: 1
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: Theme.tr(parent.modelData[0])
                                color: Theme.textDim
                                font.family: Theme.fontUi; font.pixelSize: 9; font.weight: Font.Bold; font.letterSpacing: 0.8
                            }
                            Text {
                                width: parent.width
                                elide: Text.ElideRight
                                text: Theme.tr(parent.modelData[1])
                                color: Theme.textMain
                                font.family: Theme.fontData; font.pixelSize: 11; font.weight: Font.Medium
                            }
                        }
                    }
                }
            }
            Item { width: 1; height: 6 }

            // 1. Operational flight & mission actions (most frequent)
            Section {
                title: "ACTIONS"
                Row {
                    width: parent.width
                    spacing: 6
                    SideBtn { width: (parent.width - 6) / 2; text: "SET HOME"; onClicked: Gcs.setHomeHere() }
                    SideBtn { width: (parent.width - 6) / 2; text: "CLEAR TRAIL"; onClicked: { side.clearTrail(); Gcs.notify("Trail cleared") } }
                }
                SideBtn { text: Plan.readText === "READ" ? "READ MISSION" : Plan.readText; enabled: Vehicle.connected; opacity: enabled ? 1 : 0.4; onClicked: Plan.read() }
                Kv { k: qsTr("WPT:"); v: Vehicle.missionSeq + "/" + Vehicle.missionCount }
                SideBtn { text: "REBOOT FC"; accent: Theme.accentOrange; enabled: !Vehicle.armed; opacity: enabled ? 1 : 0.35; onClicked: Gcs.rebootAutopilot() }
            }

            // 2. Display & HUD/map overlays
            Section {
                title: "GCS OPTIONS"
                Check {
                    objectName: "simplifiedCheck"
                    text: "SIMPLIFIED INTERFACE"
                    tip: "Hides the engineering and detail parts of the screens (the list under INTERFACE) to leave the flight instruments, the map and the commands. Everything stays one switch away."
                    checked: UiPrefs.simplified
                    onToggled: (on) => UiPrefs.setSimplified(on)
                }
                Check { text: "SHOW ADS-B TRAFFIC"; checked: SysConfig.adsbEnabled; onToggled: (on) => SysConfig.adsbEnabled = on }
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
                    text: "RESTRICTED ZONES"
                    tip: "UAS geographical zones within 50 km of the vehicle and the mission, on the maps and the 3D terrain, with height warnings (120 m in Europe, 400 ft in the US)"
                    checked: GeoZones.enabled
                    onToggled: (on) => GeoZones.enabled = on
                }
                Check {
                    objectName: "framePreviewCheck"
                    text: "FRAME PREVIEW"
                    tip: "The edge of the camera's picture drawn on the ground, in the 3D view and on the mini-map: from the gimbal when the vehicle sends it, else from the fixed camera of SETUP → CAMERA"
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
                Check {
                    objectName: "contactsCheck"
                    visible: Contacts.available
                    text: "PEOPLE AND VEHICLES"
                    tip: "Looks for people and vehicles in the FPV stream and puts them on the ground in the 3D view and 2D map, with distance, height difference and speed"
                    checked: Contacts.enabled
                    onToggled: (on) => Contacts.enabled = on
                }
                Text {
                    visible: Contacts.enabled
                    width: parent ? parent.width : 226
                    wrapMode: Text.Wrap
                    text: Theme.tr(Contacts.status) + (Contacts.people + Contacts.vehicles > 0 ? " · " + Contacts.people + " " + Theme.tr("people") + ", " + Contacts.vehicles + " " + Theme.tr("vehicles") : "")
                    color: Theme.textDim
                    font.family: Theme.fontUi
                    font.pixelSize: 10
                }
                Check {
                    text: "LTE OVERLAY"
                    tip: "LTE cell rows in the position panel, on the cellular link"
                    checked: !!Lte.cellMap.table
                    onToggled: (on) => Lte.setCellMap("table", on)
                }
                Check { text: "MUTE GCS OUTPUT"; checked: Gcs.gcsMuted; onToggled: (on) => Gcs.gcsMuted = on }
            }

            // Which optional parts of the screens are shown (SIMPLIFIED INTERFACE sets them all)
            Section {
                title: "INTERFACE"
                defaultOpen: false
                Repeater {
                    model: UiPrefs.items
                    delegate: Check {
                        required property var modelData
                        text: modelData.label
                        tip: modelData.tip
                        checked: UiPrefs.shown(modelData.key)
                        onToggled: (on) => UiPrefs.setShown(modelData.key, on)
                    }
                }
            }

            // 3. Secondary operational parameters (collapsed by default for clean scanning)
            Section {
                title: "TARGET"
                visible: UiPrefs.showSideAdvanced
                defaultOpen: false
                Field { id: targetLat; k: "LAT"; fieldWidth: 118; placeholder: "47.2603" }
                Field { id: targetLon; k: "LON"; fieldWidth: 118; placeholder: "11.3439" }
                Connections {
                    target: Target
                    function onChanged() {
                        if (Target.active) {
                            targetLat.text = Target.lat.toFixed(6)
                            targetLon.text = Target.lon.toFixed(6)
                        }
                    }
                }
                SideBtn {
                    text: Target.picking ? "CLICK ON 3D VIEW (CANCEL)" : "SELECT BY CLICK"
                    accent: Target.picking ? Theme.accentBlue : Theme.textMain
                    onClicked: Target.picking = !Target.picking
                }
                Row {
                    width: parent.width
                    spacing: 6
                    SideBtn { width: (parent.width - 6) * 0.6; text: "SET TARGET"; onClicked: Target.set(targetLat.text, targetLon.text) }
                    SideBtn { width: (parent.width - 6) * 0.4; text: "CLEAR"; enabled: Target.active; opacity: enabled ? 1 : 0.4; onClicked: Target.clear() }
                }
            }
            Section {
                title: "RTL OPTIONS"
                visible: UiPrefs.showSideAdvanced
                defaultOpen: false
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
                        Text { visible: rf.index === 3; text: qsTr("SMART RTL"); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.Bold; font.letterSpacing: 0.8; topPadding: 6 }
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
                title: "BATTERY THRESHOLDS"
                defaultOpen: false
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

            // 4. Diagnostics & replay (collapsed by default)
            Section {
                title: "MESSAGE LOG"
                visible: UiPrefs.showSideAdvanced
                defaultOpen: false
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
                defaultOpen: Replay.loaded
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
