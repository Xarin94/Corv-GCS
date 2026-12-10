// Compact 26 px icon button used in the Flight Plan inspector & popovers.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property var parts: []
    property real iconSize: 14
    property string glyph: ""
    property real glyphSize: Theme.px(16)
    property string tip: ""
    property color iconColor: hover.hovered && enabled ? Theme.textMain : Theme.textMuted
    signal clicked()

    width: 26
    height: 26
    radius: Theme.radiusSm
    opacity: enabled ? 1 : 0.32
    color: hover.hovered && enabled ? Theme.bgControlHover : "transparent"
    border.color: hover.hovered && enabled ? Theme.borderInput : "transparent"
    border.width: 1
    Behavior on color { ColorAnimation { duration: 120 } }

    SvgIcon {
        visible: b.glyph.length === 0
        anchors.centerIn: parent
        width: b.iconSize
        height: b.iconSize
        parts: b.parts
        color: b.iconColor
    }
    Text {
        visible: b.glyph.length > 0
        anchors.centerIn: parent
        text: b.glyph
        color: b.iconColor
        font.family: Theme.fontUi
        font.pixelSize: Math.round(b.glyphSize)
    }
    HoverHandler { id: hover; cursorShape: b.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: b.enabled; onTapped: b.clicked() }
    ToolTip.visible: tip.length > 0 && hover.hovered
    ToolTip.text: Theme.tr(tip)
    ToolTip.delay: 500
}
