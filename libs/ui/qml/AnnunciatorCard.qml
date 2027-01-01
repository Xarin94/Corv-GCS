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
    signal actionRequested(string action)   // "rtl", or the page to open: "batt", "ekf", "gnss", "link"

    readonly property color tone: warning ? Theme.accentRed : modelData.tone === "yellow" ? Theme.accentYellow : Theme.accentOrange
    readonly property string icon: modelData.icon
    readonly property var parts: Annunciators.glyph(icon)
    readonly property string figures: modelData.figures || ""
    readonly property string page: modelData.page || ""
    readonly property bool canRtl: (page === "batt" || page === "ekf") && Vehicle.armed
                                   && Vehicle.connected && !Replay.loaded && !Vehicle.receiveOnly

    component ActionButton: Rectangle {
        id: btn
        property string label
        property bool primary: false
        signal clicked()
        width: btnText.implicitWidth + 12
        height: 22
        radius: Theme.radiusPill
        color: primary ? (btnMouse.containsMouse ? "#FFC44D" : "#FFB020") : Theme.veil(btnMouse.containsMouse ? 0.22 : 0.12)
        Text {
            id: btnText
            anchors.centerIn: parent
            text: btn.label
            color: btn.primary ? "#0B0D0F" : Theme.textMain
            font.family: Theme.fontUi
            font.pixelSize: 11
            font.weight: btn.primary ? Font.Bold : Font.DemiBold
        }
        MouseArea {
            id: btnMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: btn.clicked()
        }
    }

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
                font.pixelSize: 14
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
                font.pixelSize: 9
                font.weight: Font.Bold
            }
        }
        Item {
            width: parent.width
            height: valueText.implicitHeight
            visible: valueText.text.length > 0
            Text {
                id: valueText
                objectName: "annunValue"
                width: parent.width - (figuresText.visible ? figuresText.implicitWidth + 6 : 0)
                elide: a.wrapValue ? Text.ElideNone : Text.ElideRight
                wrapMode: a.wrapValue ? Text.Wrap : Text.NoWrap
                text: a.figures ? a.modelData.value.split("\n").map(s => Theme.tr(s)).join("\n") : Theme.tr(a.modelData.value)
                color: Theme.textMain
                font.family: Theme.fontData
                font.pixelSize: 11
            }
            Text {
                id: figuresText
                objectName: "annunFigures"
                anchors.right: parent.right
                visible: text.length > 0
                horizontalAlignment: Text.AlignRight
                text: a.figures
                color: a.tone
                font.family: Theme.fontData
                font.pixelSize: 11
                font.weight: Font.Bold
                font.features: { "tnum": 1 }
            }
        }
        Item { width: 1; height: a.page ? 24 : 0; visible: a.page.length > 0 }   // the buttons, over the click that silences
    }

    MouseArea {
        id: am
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: a.silenced(a.modelData.id)
    }

    Row {
        visible: a.page.length > 0
        x: textCol.x
        y: textCol.y + textCol.height - height
        spacing: 4
        ActionButton {
            objectName: "annunRtl"
            visible: a.canRtl
            primary: true
            label: qsTr("RTL Now")
            onClicked: a.actionRequested("rtl")
        }
        ActionButton {
            objectName: "annunPage"
            label: a.page === "batt" ? qsTr("Cells") : a.page === "ekf" ? qsTr("Open EKF") : a.page === "gnss" ? qsTr("GNSS") : qsTr("Link")
            onClicked: a.actionRequested(a.page)
        }
    }
    ToolTip.visible: am.containsMouse
    ToolTip.text: Theme.tr(modelData.title)
    ToolTip.delay: 450
}
