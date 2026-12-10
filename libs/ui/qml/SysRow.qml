// Structured configuration row inside SYS CONFIG cards: 136 px label column,
// flexible control slot, overline sub-headers, notes, and dark tooltip.
import QtQuick
import QtQuick.Controls.Basic

Item {
    id: r
    property string label: ""
    property bool stack: false
    property bool full: false
    property string note: ""
    property bool noteTop: false
    property string sub: ""
    property string tip: ""
    default property alias content: slot.data

    readonly property real slotWidth: stack || full ? width : width - 146
    width: parent ? parent.width : 330
    implicitHeight: note.length ? noteText.implicitHeight + (noteTop ? 10 : 8)
                  : sub.length ? 6 + Theme.hairline + 8 + subText.implicitHeight + 8
                  : stack ? lbl.implicitHeight + 5 + slot.childrenRect.height + 8
                  : Math.max(28, slot.childrenRect.height, full ? 0 : lbl.implicitHeight) + 8

    HoverHandler { id: rowHover; enabled: r.tip.length > 0 }
    // A finger has no hover: a tap on the label shows the tip, for a while or until the next tap
    property bool tipShown: false
    Timer { id: tipTimer; interval: 6000; onTriggered: r.tipShown = false }
    ToolTip {
        visible: r.tip.length > 0 && (rowHover.hovered || r.tipShown)
        delay: 650
        y: r.height
        width: Math.min(implicitWidth, r.width)
        padding: 8
        background: Rectangle {
            color: Theme.bgPopup
            border.color: Theme.borderHover
            border.width: 1
            radius: Theme.radiusSm
        }
        contentItem: Text {
            text: Theme.tr(r.tip)
            wrapMode: Text.Wrap
            color: Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
            lineHeight: 1.3
        }
    }

    Text {
        id: noteText
        visible: r.note.length > 0
        width: r.width
        text: Theme.tr(r.note)
        wrapMode: Text.Wrap
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        lineHeight: 15.5
        lineHeightMode: Text.FixedHeight
    }

    Item {
        visible: r.sub.length > 0
        width: r.width
        Rectangle { y: 5; width: parent.width; height: Theme.hairline; color: Theme.borderSubtle }
        Text {
            id: subText
            y: 5 + Theme.hairline + 8
            text: Theme.tr(r.sub)
            color: Theme.textDim
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(10)
            font.weight: Font.Bold
            font.letterSpacing: 1.5
        }
    }

    Text {
        id: lbl
        visible: !r.full && r.note.length === 0 && r.sub.length === 0
        width: r.stack ? r.width : 136
        y: r.stack ? 0 : (r.height - 8 - height) / 2
        text: Theme.tr(r.label)
        wrapMode: Text.Wrap
        color: Theme.textMuted
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        font.weight: Font.Medium
        font.letterSpacing: 0.35
        lineHeight: 1.25
        TapHandler {
            enabled: r.tip.length > 0
            acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
            onTapped: { r.tipShown = !r.tipShown; if (r.tipShown) tipTimer.restart() }
        }
    }
    Item {
        id: slot
        visible: r.note.length === 0 && r.sub.length === 0
        x: r.stack || r.full ? 0 : 146
        y: r.stack ? lbl.implicitHeight + 5 : (r.height - 8 - height) / 2
        width: r.slotWidth
        height: childrenRect.height
    }
}
