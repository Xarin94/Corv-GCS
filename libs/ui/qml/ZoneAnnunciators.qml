// UAS geographical zone CAS pills, under the annunciators at the top left.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Column {
    id: col
    spacing: 6

    Repeater {
        model: GeoZones.alerts
        delegate: Rectangle {
            id: a
            required property var modelData
            readonly property bool warning: modelData.level === "warn"
            readonly property color tone: warning ? Theme.accentRed : Theme.accentOrange
            readonly property var parts: Annunciators.glyph(modelData.icon)

            width: Theme.annunW
            height: Math.max(46, textCol.implicitHeight + 16)
            radius: Theme.radiusSm
            color: am.containsMouse ? Theme.glassPanel : Theme.glassHudStrong
            border.width: 1
            border.color: Qt.rgba(tone.r, tone.g, tone.b, pulse)

            property real pulse: 0.55
            SequentialAnimation on pulse {
                loops: Animation.Infinite
                running: true
                NumberAnimation { from: 0.85; to: 0.25; duration: a.warning ? 420 : 750; easing.type: Easing.InOutSine }
                NumberAnimation { from: 0.25; to: 0.85; duration: a.warning ? 420 : 750; easing.type: Easing.InOutSine }
            }

            Rectangle {
                x: parent.width - width; y: 4
                width: 3
                height: parent.height - 8
                radius: 1.5
                color: a.tone
                opacity: 0.45 + 0.55 * a.pulse
            }

            SvgIcon {
                x: 13
                anchors.verticalCenter: parent.verticalCenter
                width: 24
                height: 24
                color: a.tone
                parts: a.parts
            }

            Column {
                id: textCol
                x: 46
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 56
                spacing: 1
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: Theme.tr(a.modelData.label)
                    color: a.tone
                    font.family: Theme.fontUi
                    font.pixelSize: 15
                    font.weight: Font.Bold
                    font.letterSpacing: 1.0
                }
                Text {
                    width: parent.width
                    visible: text.length > 0
                    wrapMode: Text.Wrap
                    text: Theme.tr(a.modelData.value)
                    color: Theme.textMain
                    font.family: Theme.fontData
                    font.pixelSize: 12
                }
            }

            MouseArea {
                id: am
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: GeoZones.silence(a.modelData.id)
            }
            ToolTip.visible: am.containsMouse
            ToolTip.text: Theme.tr(modelData.title)
            ToolTip.delay: 450
        }
    }
}
