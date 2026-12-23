// Configuration dropdown select: wraps DarkCombo with [{ value, label, disabled?, title? }]
// or plain string options and a `picked(value)` signal.
import QtQuick
import QtQuick.Controls.Basic

DarkCombo {
    id: cb
    property real fontSize: Theme.px(11)
    property var options: []
    property string value: ""
    property string tip: ""
    HoverTip { text: cb.tip }
    signal picked(string value)

    implicitHeight: Math.max(Theme.px(26), Theme.touchMin)
    implicitWidth: 185
    itemHeight: Math.max(Theme.px(25), Theme.touchMin)
    font.pixelSize: Math.round(fontSize)
    itemPixelSize: Math.round(fontSize + 0.5)
    model: options.map(o => typeof o === "string" ? o : o.label)
    currentIndex: Math.max(0, options.findIndex(o => (typeof o === "string" ? o : String(o.value)) === String(value)))
    onActivated: (i) => {
        const o = options[i]
        if (o === undefined || (typeof o !== "string" && o.disabled)) {
            currentIndex = Math.max(0, options.findIndex(x => (typeof x === "string" ? x : String(x.value)) === String(value)))
            return
        }
        picked(typeof o === "string" ? o : String(o.value))
    }

    delegate: ItemDelegate {
        id: opt
        required property int index
        required property var modelData
        readonly property var o: cb.options[index]
        readonly property bool off: o !== undefined && typeof o !== "string" && !!o.disabled
        width: ListView.view ? ListView.view.width : cb.width
        height: cb.itemHeight
        padding: 0
        topPadding: 0; bottomPadding: 0; leftPadding: 0; rightPadding: 0
        enabled: !off
        contentItem: Text {
            leftPadding: 8
            rightPadding: 8
            text: Theme.tr(opt.modelData)
            font.family: Theme.fontUi
            font.pixelSize: cb.itemPixelSize
            font.weight: cb.currentIndex === opt.index ? Font.DemiBold : Font.Normal
            color: opt.off ? Theme.textDim : (cb.currentIndex === opt.index ? Theme.accentBlue : Theme.textMain)
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: Theme.radiusXs
            color: opt.highlighted ? Theme.bgControlHover : (opt.hovered ? Theme.bgControl : "transparent")
        }
        highlighted: cb.highlightedIndex === index
        ToolTip.visible: off && hovered && o.title !== undefined && o.title.length > 0
        ToolTip.text: Theme.tr(off && o.title !== undefined ? o.title : "")
        ToolTip.delay: 400
    }
}
