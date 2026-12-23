// Slide-to-confirm panel above the bottom bar for TAKEOFF, LAND and RESTART (the mission again
// from a chosen item, in AUTO): what the command will do, the take-off height or the item, and a
// knob to drag to the end of its track. Let go early and the knob springs back; ✕, Esc, 20 s
// without a touch or a lost link cancel, and RESTART also when the vehicle leaves AUTO. RTL
// stays immediate.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: cs
    property string action: ""                 // "takeoff" | "land" | "restart"; "" hidden
    property string text: ""
    property string heightText: "10"           // the last take-off height, for the session
    property string error: ""
    readonly property bool takeoff: action === "takeoff"
    readonly property bool restart: action === "restart"
    readonly property color tone: takeoff ? Theme.accentBlue : restart ? Theme.accentGreen : Theme.statusRed
    // RESTART: the item to start from, the last item (MISSION_CURRENT total, 0 when the autopilot
    // does not say), the one being flown and a line per item when this GCS knows the mission
    property int seq: 1
    property int total: 0
    property int current: 0
    property var labels: []
    readonly property string seqLabel: seq >= 0 && seq < labels.length ? labels[seq] : ""
    readonly property bool canCommand: Vehicle.connected && !Replay.loaded && !Vehicle.receiveOnly

    visible: action.length > 0
    width: 440
    height: col.implicitHeight + 28
    radius: Theme.radiusLg
    color: Theme.bgModal
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, 0.6)

    function show(a) {
        if (!canCommand) return
        const info = Gcs.prepareAction(a)
        if (!info.allowed) return
        text = info.text
        error = ""
        action = a
        knob.x = track.knobMin
        heightField.text = heightText
        if (restart) {
            total = info.total
            current = info.current
            labels = info.labels
            pick(1)
        }
        idle.restart()
    }
    function cancel() { action = ""; error = "" }
    function pick(n) {
        seq = Math.max(1, total > 0 ? Math.min(n, total) : n)
        seqField.text = String(seq)
        error = ""
        idle.restart()
    }
    function confirm() {
        if (restart) {
            const n = parseInt(seqField.text.trim(), 10)
            if (!(n >= 1 && (total <= 0 || n <= total))) {
                error = total > 0 ? qsTr("Item not valid: 1 to %1").arg(total) : qsTr("Item not valid: %1").arg(seqField.text)
                springBack.start()
                return
            }
            Gcs.restartMission(n)
        } else if (takeoff) {
            const h = parseFloat(heightField.text.trim().replace(",", "."))
            if (!(h > 0 && h <= 1000)) {
                error = qsTr("Take-off height not valid: %1").arg(heightField.text)
                springBack.start()
                return
            }
            heightText = heightField.text.trim()
            Gcs.takeoff(h)
        } else {
            Gcs.land()
        }
        cancel()
    }

    onCanCommandChanged: if (!canCommand) cancel()
    readonly property bool inAuto: Vehicle.flightMode === "AUTO"
    onInAutoChanged: if (restart && !inAuto) cancel()
    Timer { id: idle; interval: 20000; onTriggered: cs.cancel() }
    Shortcut { sequence: "Esc"; enabled: cs.visible; onActivated: cs.cancel() }
    // Swallow clicks on the panel so they do not reach the 3D view under it
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onPressed: idle.restart() }

    Column {
        id: col
        x: 16
        y: 14
        width: parent.width - 32
        spacing: 10

        Item {
            width: parent.width
            height: 20
            Row {
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8
                Rectangle { anchors.verticalCenter: parent.verticalCenter; width: 8; height: 8; radius: 4; color: cs.tone }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: Theme.tr(cs.takeoff ? "TAKEOFF" : cs.restart ? "RESTART MISSION" : "LAND")
                    color: Theme.textMain
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.px(14); font.weight: Font.Bold; font.letterSpacing: 0.8
                }
            }
            Text {
                objectName: "confirmCancel"
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                text: "✕"
                color: xHover.hovered ? Theme.statusRed : Theme.textMuted
                font.pixelSize: Theme.px(14)
                HoverHandler { id: xHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: cs.cancel() }
                HoverTip { text: "Cancel (Esc)" }
            }
        }

        Text {
            width: parent.width
            wrapMode: Text.Wrap
            text: Theme.tr(cs.text)
            color: Theme.textMutedBright
            font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
        }

        Row {
            visible: cs.takeoff
            spacing: 8
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("HEIGHT")
                color: Theme.textMuted
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.0
            }
            TextField {
                id: heightField
                objectName: "confirmHeight"
                anchors.verticalCenter: parent.verticalCenter
                width: 64
                height: 30
                selectByMouse: true
                padding: 0
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.textMain
                font.family: Theme.fontData; font.pixelSize: Theme.px(13)
                validator: DoubleValidator { bottom: 0.1; top: 1000; decimals: 1 }
                onTextEdited: { cs.error = ""; idle.restart() }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.inputBg
                    border.width: 1
                    border.color: heightField.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("m above ground")
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
            }
        }

        // RESTART: the item to start from, typed or stepped, with the first one and the one being flown a click away
        Row {
            visible: cs.restart
            spacing: 6
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("FROM ITEM")
                color: Theme.textMuted
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.0
            }
            CmdButton {
                objectName: "restartPrev"
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: 30
                minWidth: 30
                text: "−"
                enabled: cs.seq > 1
                onClicked: cs.pick(cs.seq - 1)
            }
            TextField {
                id: seqField
                objectName: "restartSeq"
                anchors.verticalCenter: parent.verticalCenter
                width: 56
                height: 30
                selectByMouse: true
                padding: 0
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                color: Theme.textMain
                font.family: Theme.fontData; font.pixelSize: Theme.px(13)
                validator: IntValidator { bottom: 1; top: cs.total > 0 ? cs.total : 65535 }
                onTextEdited: {
                    const n = parseInt(text, 10)
                    if (n >= 1) cs.seq = n
                    cs.error = ""
                    idle.restart()
                }
                background: Rectangle {
                    radius: Theme.radiusSm
                    color: Theme.inputBg
                    border.width: 1
                    border.color: seqField.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                }
            }
            CmdButton {
                objectName: "restartNext"
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: 30
                minWidth: 30
                text: "+"
                enabled: cs.total <= 0 || cs.seq < cs.total
                onClicked: cs.pick(cs.seq + 1)
            }
            Text {
                visible: cs.total > 0
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("of %1").arg(cs.total)
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
            }
            Item { width: 4; height: 1 }
            CmdButton {
                objectName: "restartFirst"
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: 30
                text: "FIRST"
                tooltip: "The first item of the mission"
                onClicked: cs.pick(1)
            }
            CmdButton {
                objectName: "restartCurrent"
                anchors.verticalCenter: parent.verticalCenter
                implicitHeight: 30
                text: "CURRENT"
                tooltip: "The item being flown now"
                enabled: cs.current >= 1
                onClicked: cs.pick(cs.current)
            }
        }
        Text {
            visible: cs.restart
            width: parent.width
            elide: Text.ElideRight
            text: (cs.seqLabel.length > 0 ? cs.seqLabel : qsTr("Item %1 of the mission on the vehicle").arg(cs.seq))
                  + (cs.seq === cs.current ? "  ·  " + qsTr("being flown now") : "")
            color: Theme.textMain
            font.family: Theme.fontData; font.pixelSize: Theme.px(12)
        }

        Text {
            visible: cs.error.length > 0
            text: cs.error
            color: Theme.statusRed
            font.family: Theme.fontUi; font.pixelSize: Theme.px(11)
        }

        // The track: drag the knob all the way right to send the command
        Rectangle {
            id: track
            objectName: "confirmTrack"
            readonly property real knobMin: 4
            readonly property real knobMax: width - knob.width - 4
            readonly property real progress: knobMax > knobMin ? (knob.x - knobMin) / (knobMax - knobMin) : 0
            width: parent.width
            height: 46
            radius: height / 2
            color: Qt.rgba(cs.tone.r, cs.tone.g, cs.tone.b, 0.10)
            border.width: 1
            border.color: Qt.rgba(cs.tone.r, cs.tone.g, cs.tone.b, 0.45)

            Rectangle {
                height: parent.height
                width: knob.x + knob.width + 4
                radius: height / 2
                color: Qt.rgba(cs.tone.r, cs.tone.g, cs.tone.b, 0.22)
            }
            Text {
                anchors.centerIn: parent
                anchors.horizontalCenterOffset: knob.width / 2
                opacity: 1 - track.progress * 1.4
                text: Theme.tr(cs.takeoff ? "SLIDE TO TAKE OFF" : cs.restart ? "SLIDE TO RESTART" : "SLIDE TO LAND") + "   ›››"
                color: Theme.textMutedBright
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12); font.weight: Font.Bold; font.letterSpacing: 0.8
            }

            Rectangle {
                id: knob
                objectName: "confirmKnob"
                x: track.knobMin
                y: 4
                width: 64
                height: track.height - 8
                radius: height / 2
                color: cs.tone
                Text {
                    anchors.centerIn: parent
                    text: "›"
                    color: Theme.inkOnAccent
                    font.family: Theme.fontDisplay; font.pixelSize: Theme.px(24); font.weight: Font.Bold
                }
                HoverHandler { cursorShape: knobDrag.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor }
                // Mouse, touch and pen alike; let go short of the end and it springs back
                DragHandler {
                    id: knobDrag
                    objectName: "confirmDrag"
                    yAxis.enabled: false
                    xAxis.minimum: track.knobMin
                    xAxis.maximum: track.knobMax
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                    onActiveChanged: {
                        if (active) {
                            springBack.stop()
                            idle.restart()
                        } else if (knob.x >= track.knobMax - 6) {
                            cs.confirm()
                        } else {
                            springBack.start()
                        }
                    }
                }
            }
            NumberAnimation { id: springBack; target: knob; property: "x"; to: track.knobMin; duration: 220; easing.type: Easing.OutCubic }
        }
    }
}
