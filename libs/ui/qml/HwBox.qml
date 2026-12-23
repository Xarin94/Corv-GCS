// One box of SETUP → FUNCTIONAL VIEW: a bus or a device. The frame and the stripe say its state
// (green: data goes through, red: dead, grey: not known), the tag of a bus its type.
import QtQuick

Rectangle {
    id: box
    property var info: ({})            // of HwView.live
    property color busColor: "transparent"
    property bool isBus: false
    property bool selected: false
    readonly property int st: info ? (info.state || 0) : 0
    readonly property color stateColor: st === 1 ? Theme.accentGreen : st === 2 ? Theme.accentRed : Theme.textDim
    readonly property real ts: Math.max(1, Theme.textScale)   // the lines of text keep their distance at any TEXT SIZE
    signal clicked()

    radius: Theme.radiusSm
    color: hover.hovered || selected ? Theme.bgSurfaceHover : Theme.bgSurface
    border.width: selected ? 2 : 1
    border.color: selected ? Theme.textMain : Theme.wash(stateColor, st === 0 ? 0.55 : 0.85)
    Behavior on border.color { ColorAnimation { duration: 160 } }

    Rectangle {
        x: 1; y: 1
        width: 4; height: parent.height - 2
        radius: 2
        color: box.stateColor
        opacity: box.st === 0 ? 0.6 : 1
    }
    Rectangle {
        id: tag
        visible: box.isBus
        x: 12; y: 9
        width: 9; height: 9; radius: 2
        color: box.busColor
    }
    Text {
        id: title
        x: box.isBus ? 27 : 12
        y: 6
        width: Math.min(implicitWidth, box.width - x - 10)
        elide: Text.ElideRight
        text: box.info ? Theme.tr(box.info.title || "") : ""
        color: Theme.textMain
        font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 0.3
    }
    Text {
        anchors.right: parent.right; anchors.rightMargin: 9
        y: 7
        width: Math.min(implicitWidth, Math.max(0, box.width - title.x - title.width - 17))
        elide: Text.ElideRight
        text: box.info ? (box.info.detail || "") : ""
        color: Theme.textMuted
        font.family: Theme.fontData; font.pixelSize: Theme.px(9)
    }
    Text {
        x: 12; y: 22 * box.ts
        width: box.width - 21
        elide: Text.ElideRight
        text: box.info ? Theme.tr(box.info.name || "") : ""
        color: Theme.textMutedBright
        font.family: Theme.fontUi; font.pixelSize: Theme.px(10)
    }
    Text {
        x: 12; y: 37 * box.ts
        width: box.width - 21
        elide: Text.ElideRight
        // Of a dead box the reason tells more than the zeros it reads
        readonly property bool figures: box.st !== 2 && !!box.info && !!box.info.reading
        text: figures ? box.info.reading : box.info ? Theme.tr(box.info.why || "") : ""
        color: box.st === 0 ? Theme.textDim : box.stateColor
        font.family: figures ? Theme.fontData : Theme.fontUi; font.pixelSize: Theme.px(9)
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; onTapped: box.clicked() }
    HoverTip { text: box.info ? (box.info.why || "") : "" }
}
