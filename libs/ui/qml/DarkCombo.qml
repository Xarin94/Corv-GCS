// Custom dark ComboBox with obsidian surface, subtle hover/focus borders,
// and rounded popup selection rows independent of OS palette.
import QtQuick
import QtQuick.Controls.Basic

ComboBox {
    id: cb
    property color textColor: Theme.textMain
    property real itemHeight: Math.max(Theme.px(26), Theme.touchMin)
    property int itemPixelSize: font.pixelSize > 0 ? font.pixelSize : Theme.px(12)
    property string itemFamily: font.family
    property real popupMinWidth: 120
    property real popupMaxHeight: 360

    font.family: Theme.fontUi
    font.pixelSize: Theme.fsMd

    contentItem: Text {
        leftPadding: 10
        rightPadding: 22
        text: Theme.tr(cb.displayText)
        font: cb.font
        color: cb.enabled ? cb.textColor : Theme.textDim
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    indicator: SvgIcon {
        x: cb.width - width - 8
        anchors.verticalCenter: parent.verticalCenter
        width: 12; height: 12
        parts: [{ d: "M5 9l7 7 7-7", stroke: 2.1, cap: "round" }]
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
        width: ListView.view ? ListView.view.width : cb.width
        height: cb.itemHeight
        highlighted: cb.highlightedIndex === index
        padding: 0
        topPadding: 0; bottomPadding: 0; leftPadding: 0; rightPadding: 0
        contentItem: Text {
            leftPadding: 10
            rightPadding: 8
            text: Theme.tr(cb.textRole && opt.modelData !== null && typeof opt.modelData === "object" ? String(opt.modelData[cb.textRole]) : String(opt.modelData))
            font.family: cb.itemFamily
            font.pixelSize: cb.itemPixelSize
            font.weight: cb.currentIndex === opt.index ? Font.DemiBold : Font.Normal
            color: cb.currentIndex === opt.index ? Theme.accentBlue : Theme.textMain
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        background: Rectangle {
            radius: Theme.radiusXs
            color: opt.highlighted ? Theme.bgControlHover : (opt.hovered ? Theme.bgControl : "transparent")
        }
    }
    popup: Popup {
        y: cb.height + 2
        width: Math.max(cb.width, cb.popupMinWidth)
        implicitHeight: Math.min(contentItem.implicitHeight + 6, cb.popupMaxHeight, Theme.winH - 16)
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
