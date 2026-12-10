// Tactile aerospace action button: crisp hairline frame, primary emerald CTA state,
// blocked error state, or dashed drop/upload target.
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property string text: ""
    property real fontSize: Theme.px(10.5)
    property real spacing: 0.7
    property bool primary: false
    property bool blocked: false
    property bool dashed: false
    property string tip: ""
    property color frame: primary ? (blocked ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.45)
                                             : (hover.hovered ? Theme.accentGreen : Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.50)))
                                  : (hover.hovered && enabled ? Theme.borderHover : Theme.borderInput)
    signal clicked()

    implicitHeight: Math.max(Theme.px(26), Theme.touchMin)
    implicitWidth: label.implicitWidth + 18
    radius: Theme.radiusSm
    opacity: enabled ? 1 : 0.42
    color: dashed ? (hover.hovered && enabled ? Theme.bgControlHover : Theme.bgControl)
         : primary ? (blocked ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.12)
                              : (hover.hovered && enabled ? Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.24)
                                                          : Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.14)))
         : hover.hovered && enabled ? Theme.gcsButtonHover : Theme.gcsButton
    border.color: frame
    border.width: dashed ? 0 : Theme.hairline
    Behavior on color { ColorAnimation { duration: 120 } }

    Canvas {
        id: dashCanvas
        anchors.fill: parent
        visible: b.dashed
        readonly property color dashCol: hover.hovered ? Theme.borderHover : Theme.borderInput
        onDashColChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = dashCol.toString()
            ctx.lineWidth = 1
            ctx.setLineDash([4, 3])
            ctx.beginPath()
            ctx.roundedRect(0.5, 0.5, width - 1, height - 1, Theme.radiusSm, Theme.radiusSm)
            ctx.stroke()
        }
    }

    Text {
        id: label
        anchors.centerIn: parent
        text: Theme.tr(b.text)
        color: b.dashed ? (hover.hovered ? Theme.textMain : Theme.textMuted)
             : b.primary ? (b.blocked ? Theme.statusRed : Theme.accentGreen)
             : Theme.textMain
        font.family: Theme.fontUi
        font.pixelSize: Math.round(b.fontSize)
        font.weight: Font.DemiBold
        font.letterSpacing: b.spacing
    }

    HoverHandler { id: hover; cursorShape: b.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor }
    TapHandler { gesturePolicy: TapHandler.ReleaseWithinBounds; enabled: b.enabled; onTapped: b.clicked() }
    ToolTip.visible: tip.length > 0 && hover.hovered
    ToolTip.text: Theme.tr(tip)
    ToolTip.delay: 550
}
