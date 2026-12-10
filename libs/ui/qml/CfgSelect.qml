// Configuration dropdown select: clean obsidian field, pixel-accurate IBM Plex Sans,
// and floating dark popup supporting [{ value, label, disabled?, title? }] or plain strings.
import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: cb
    property real fontSize: Theme.px(11)
    property var options: []
    property string value: ""
    property real popupMinWidth: 120
    property string tip: ""
    HoverTip { text: cb.tip }
    signal picked(string value)

    implicitHeight: Math.max(Theme.px(26), Theme.touchMin)
    implicitWidth: 185
    font.family: Theme.fontUi
    font.pixelSize: Math.round(fontSize)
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

    contentItem: Text {
        leftPadding: 8
        rightPadding: 20
        text: Theme.tr(cb.displayText)
        font: cb.font
        color: cb.enabled ? Theme.textMain : Theme.textDim
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: SvgIcon {
        x: cb.width - width - 7
        anchors.verticalCenter: parent.verticalCenter
        width: 11; height: 11
        parts: [{ d: "M5 9l7 7 7-7", stroke: 2.2, cap: "round" }]
        color: cb.enabled ? Theme.textMuted : Theme.textDim
    }
    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.inputBg
        border.color: cb.activeFocus || cb.popup.visible ? Theme.borderAccentMid
                    : cb.hovered && cb.enabled ? Theme.borderHover : Theme.borderInput
        border.width: Theme.hairline
    }
    delegate: ItemDelegate {
        id: opt
        required property int index
        required property var modelData
        readonly property var o: cb.options[index]
        readonly property bool off: o !== undefined && typeof o !== "string" && !!o.disabled
        width: ListView.view ? ListView.view.width : cb.width
        height: Math.max(Theme.px(25), Theme.touchMin)
        padding: 0
        topPadding: 0; bottomPadding: 0; leftPadding: 0; rightPadding: 0
        enabled: !off
        contentItem: Text {
            leftPadding: 8
            rightPadding: 8
            text: Theme.tr(opt.modelData)
            font.family: Theme.fontUi
            font.pixelSize: Math.round(cb.fontSize + 0.5)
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
    popup: Popup {
        y: cb.height + 2
        width: Math.max(cb.width, cb.popupMinWidth)
        implicitHeight: Math.min(contentItem.implicitHeight + 6, 360, Theme.winH - 16)
        margins: 4   // inside the window, flipped above the select when it does not fit below
        padding: 3
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: cb.popup.visible ? cb.delegateModel : null
            currentIndex: cb.highlightedIndex
            boundsBehavior: Flickable.StopAtBounds
            ScrollIndicator.vertical: ScrollIndicator { }
        }
        background: Rectangle {
            color: Theme.bgPopup
            border.color: Theme.borderHover
            border.width: Theme.hairline
            radius: Theme.radiusMd
        }
    }
}
