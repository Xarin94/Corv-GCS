// Launch screen with official CORV Systems Raven & Tricolore emblem,
// geometric wordmark, smooth progress bar, and Black/White theme support.
import QtQuick
import Corv.Ui

Rectangle {
    id: ov
    property var load: ({})
    property bool relative: false
    property bool satellite: true
    readonly property bool done: p.done
    color: Theme.bg
    visible: opacity > 0
    opacity: p.done ? 0 : 1
    Behavior on opacity { NumberAnimation { duration: 500; easing.type: Easing.OutCubic } }

    readonly property int minVisibleMs: 600
    readonly property int satelliteMaxMs: 20000
    readonly property int maxMs: 45000
    readonly property int settleMs: 400
    readonly property int noTerrainMs: 3000

    QtObject {
        id: p
        property bool done: false
        property bool terrain: false
        property real t0: Date.now()
        property real idleSince: 0
        property string text: qsTr("LOADING...")
        property real bar: 0

        function finish() {
            bar = 1
            text = qsTr("SYSTEMS READY")
            closing.start()
        }
        function idle(ms) {
            if (!idleSince) idleSince = Date.now()
            return Date.now() - idleSince >= ms
        }
        function step() {
            const l = ov.load, age = Date.now() - t0
            if (closing.running || age < ov.minVisibleMs) return
            if (age > ov.maxMs || ov.relative) return finish()
            const hgt = l.hgtLoading || 0, building = l.building || 0, chunks = l.chunks || 0
            if (!terrain) {
                if (chunks === 0 && building === 0 && hgt === 0) {
                    text = qsTr("WAITING FOR TERRAIN DATA...")
                    bar = 0.1
                    if (l.hgtMissing && idle(ov.noTerrainMs)) finish()
                    return
                }
                if (building === 0 && hgt === 0) {
                    if (!idle(ov.settleMs)) return
                    terrain = true
                    idleSince = 0
                } else {
                    idleSince = 0
                    if (chunks === 0) {
                        text = qsTr("READING TERRAIN DATA...") + " " + (l.hgtLoaded || 0) + " HGT"
                        bar = 0.05 + 0.05 * (l.hgtLoaded || 0) / Math.max(1, (l.hgtLoaded || 0) + hgt)
                    } else {
                        text = qsTr("BUILDING TERRAIN...") + " " + chunks + " (" + building + ")"
                        bar = 0.1 + 0.4 * chunks / Math.max(1, chunks + building)
                    }
                    return
                }
            }
            if (!ov.satellite || l.imagesDone) return idle(ov.settleMs) ? finish() : undefined
            idleSince = 0
            if (age > ov.satelliteMaxMs) return finish()
            const total = (l.images || 0) + (l.imagesPending || 0)
            text = total > 0 ? qsTr("LOADING SATELLITE...") + " " + (l.images || 0) + "/" + total : qsTr("PREPARING SATELLITE...")
            bar = 0.5 + 0.45 * (total > 0 ? (l.images || 0) / total : 0)
        }
    }
    Timer { interval: 100; repeat: true; running: !p.done; onTriggered: p.step() }
    Timer { id: closing; interval: 250; onTriggered: p.done = true }
    MouseArea { anchors.fill: parent; enabled: !p.done; hoverEnabled: true; onClicked: p.done = true }

    // Subtle radial ambient depth
    Rectangle {
        anchors.centerIn: parent
        width: Math.min(parent.width, parent.height) * 0.75
        height: width
        radius: width / 2
        color: Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.03)
    }

    Column {
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -0.03 * parent.height
        spacing: 12

        // Official CORV Raven & Tricolore emblem
        Image {
            anchors.horizontalCenter: parent.horizontalCenter
            readonly property real side: Math.min(260, 0.30 * ov.height)
            width: side
            height: side
            source: "qrc:/icons/icon-512x512.png"
            sourceSize: Qt.size(512, 512)
            fillMode: Image.PreserveAspectFit
            smooth: true
            mipmap: true
        }

        Item { width: 1; height: 6 }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10
            Text {
                text: "CORV"
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(34)
                font.weight: Font.Bold
                font.letterSpacing: 8
            }
            Text {
                text: "SYSTEMS"
                color: Theme.accentBlue
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(34)
                font.weight: Font.Medium
                font.letterSpacing: 8
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("GROUND CONTROL STATION")
            color: Theme.textDim
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(12)
            font.weight: Font.Medium
            font.letterSpacing: 5
        }

        Item { width: 1; height: 20 }

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 300
            height: 4
            radius: 2
            color: Theme.bgTrack
            border.color: Theme.borderInput
            border.width: 1
            Rectangle {
                height: parent.height
                radius: 2
                width: parent.width * Math.max(0, Math.min(1, p.bar))
                color: Theme.accentBlue
                Behavior on width { NumberAnimation { duration: 280; easing.type: Easing.OutCubic } }
            }
        }

        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 10
            Text {
                text: p.text
                color: Theme.textMuted
                font.family: Theme.fontData
                font.pixelSize: Theme.px(11)
                font.letterSpacing: 0.8
            }
            Text {
                text: Math.round(Math.max(0, Math.min(1, p.bar)) * 100) + "%"
                color: Theme.textDim
                font.family: Theme.fontData
                font.pixelSize: Theme.px(11)
            }
        }
    }
}
