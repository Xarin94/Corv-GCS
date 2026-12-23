// Shared Crew Alerting System (CAS / WCA) card used by AnnunciatorColumn and ZoneAnnunciators.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: a
    required property var modelData
    property bool warning: true
    property string tag: warning ? "WARN" : "CAUT"
    property bool wrapValue: false
    signal silenced(string id)

    readonly property color tone: warning ? Theme.accentRed : Theme.accentOrange
    readonly property var parts: Annunciators.glyph(modelData.icon)

    width: Theme.annunW
    height: Math.max(42, textCol.implicitHeight + 14)
    radius: Theme.radiusSm
    color: am.containsMouse ? Theme.glassPanel : Theme.glassHudStrong
    border.width: 1
    border.color: Qt.rgba(tone.r, tone.g, tone.b, pulse)

    property real pulse: 0.68
    SequentialAnimation on pulse {
        loops: a.warning ? Animation.Infinite : 3
        running: true
        NumberAnimation { from: 0.90; to: 0.25; duration: a.warning ? 420 : 620; easing.type: Easing.InOutSine }
        NumberAnimation { from: 0.25; to: a.warning ? 0.90 : 0.68; duration: a.warning ? 420 : 620; easing.type: Easing.InOutSine }
    }

    Rectangle {
        x: 0; y: 5
        width: 4
        height: parent.height - 10
        radius: 2
        color: a.tone
        opacity: a.warning ? (0.45 + 0.55 * a.pulse) : 0.92
    }

    SvgIcon {
        x: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 22
        height: 22
        color: a.tone
        parts: a.parts
    }

    Column {
        id: textCol
        x: 42
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width - 50
        spacing: 1
        Row {
            width: parent.width
            spacing: 4
            Text {
                width: parent.width - sevTag.implicitWidth - 6
                elide: Text.ElideRight
                text: Theme.tr(a.modelData.label)
                color: a.tone
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(14)
                font.weight: Font.Bold
                font.letterSpacing: 0.9
            }
            Text {
                id: sevTag
                anchors.verticalCenter: parent.verticalCenter
                text: a.tag
                color: a.tone
                opacity: 0.72
                font.family: Theme.fontData
                font.pixelSize: Theme.px(9)
                font.weight: Font.Bold
            }
        }
        Text {
            width: parent.width
            visible: text.length > 0
            elide: a.wrapValue ? Text.ElideNone : Text.ElideRight
            wrapMode: a.wrapValue ? Text.Wrap : Text.NoWrap
            text: Theme.tr(a.modelData.value)
            color: Theme.textMain
            font.family: Theme.fontData
            font.pixelSize: Theme.px(11)
        }
    }

    MouseArea {
        id: am
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: a.silenced(a.modelData.id)
    }
    ToolTip.visible: am.containsMouse
    ToolTip.text: Theme.tr(modelData.title)
    ToolTip.delay: 450
}
