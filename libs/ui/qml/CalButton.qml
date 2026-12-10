// Calibration procedure button: crisp rounded border, emerald primary CTA,
// or breathing amber ring while waiting for operator confirmation (CONTINUE).
import QtQuick
import QtQuick.Controls.Basic

Rectangle {
    id: b
    property string text: ""
    property bool primary: false
    property bool armed: false
    property string tip: ""
    signal clicked()

    readonly property color tone: armed ? Theme.accentOrange : primary ? "#4ADE80" : Theme.textMain
    implicitWidth: label.implicitWidth + 22
    implicitHeight: Math.max(Theme.px(30), Theme.touchMin)
    radius: Theme.radiusSm
    opacity: enabled ? 1 : 0.4
    color: armed && enabled ? Qt.rgba(245 / 255, 158 / 255, 11 / 255, hover.hovered ? 0.22 : 0.12)
         : primary && enabled ? Qt.rgba(34 / 255, 197 / 255, 94 / 255, hover.hovered ? 0.24 : 0.14)
         : hover.hovered && enabled ? Theme.gcsButtonHover : Theme.gcsButton
    border.width: Theme.hairline
    border.color: !enabled ? Theme.borderInput
                : armed ? Theme.accentOrange
                : primary ? (hover.hovered ? Theme.accentGreen : Qt.rgba(34 / 255, 197 / 255, 94 / 255, 0.55))
                : hover.hovered ? Theme.borderHover : Theme.borderInput
    Behavior on color { ColorAnimation { duration: 120 } }

    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: Theme.radiusSm + 3
        color: "transparent"
        border.width: 2
        border.color: Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.28)
        visible: b.armed && b.enabled
        SequentialAnimation on opacity {
            running: b.armed && b.enabled
            loops: Animation.Infinite
            NumberAnimation { from: 0.15; to: 1; duration: 750; easing.type: Easing.InOutSine }
            NumberAnimation { from: 1; to: 0.15; duration: 750; easing.type: Easing.InOutSine }
        }
    }
    Text {
        id: label
        anchors.centerIn: parent
        text: Theme.tr(b.text)
        color: b.enabled ? b.tone : Theme.textMain
        font.family: Theme.fontUi
        font.pixelSize: Theme.px(11)
        font.weight: Font.DemiBold
        font.letterSpacing: 0.8
    }
    HoverHandler { id: hover; cursorShape: b.enabled ? Qt.PointingHandCursor : Qt.ForbiddenCursor }
    TapHandler { enabled: b.enabled; onTapped: b.clicked() }
    ToolTip.visible: tip.length > 0 && hover.hovered
    ToolTip.text: Theme.tr(tip)
    ToolTip.delay: 550
}
