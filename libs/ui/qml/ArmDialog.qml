// ARM / DISARM mission-critical confirmation modal: clear semantic hierarchy
// separating normal MAV_CMD_COMPONENT_ARM_DISARM from param2=21196 force override.
import QtQuick

Rectangle {
    id: dlg
    property bool open: false
    property bool disarm: false
    property bool flying: false
    property bool prearmOk: true

    function show(isDisarm, isFlying, prearm) {
        disarm = isDisarm
        flying = isFlying
        prearmOk = prearm
        open = true
        okBtn.forceActiveFocus()
    }
    function close(choice) {
        if (!open) return
        open = false
        if (choice === "confirm") disarm ? Gcs.disarm(false) : Gcs.arm(false)
        else if (choice === "force") disarm ? Gcs.disarm(true) : Gcs.arm(true)
    }

    visible: open
    color: Qt.rgba(0, 0, 0, 0.72)
    MouseArea { anchors.fill: parent; onPressed: dlg.close(null) }

    Rectangle {
        anchors.centerIn: parent
        width: 448
        height: col.implicitHeight + 40
        radius: Theme.radiusLg
        color: Theme.bgModal
        border.color: Theme.borderHover
        border.width: 1
        MouseArea { anchors.fill: parent }

        Column {
            id: col
            x: 24; y: 20
            width: parent.width - 48
            spacing: 10

            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: Theme.tr(dlg.disarm ? "DISARM the vehicle?" : "ARM the vehicle?")
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(15)
                font.weight: Font.Bold
                font.letterSpacing: 0.6
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                lineHeight: 1.35
                text: dlg.disarm
                      ? qsTr("Sends MAV_CMD_COMPONENT_ARM_DISARM (400) with param1=0. The autopilot refuses a normal disarm while the vehicle is flying or not landed.")
                        + (dlg.flying ? qsTr(" The vehicle currently looks airborne — a normal disarm will most likely be rejected.") : "")
                      : qsTr("Ensure the area is clear. Sends MAV_CMD_COMPONENT_ARM_DISARM (400) with param1=1. The autopilot runs all pre-arm checks (GPS, EKF, compass, battery, safety switch) and refuses if any fails.")
                        + (dlg.prearmOk ? "" : qsTr(" Pre-arm checks are currently NOT passing."))
                color: Theme.textMutedBright
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(12)
            }

            Rectangle {
                width: parent.width
                height: warnTxt.implicitHeight + 16
                radius: Theme.radiusSm
                color: Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.08)
                border.color: Qt.rgba(245 / 255, 158 / 255, 11 / 255, 0.30)
                border.width: 1
                Text {
                    id: warnTxt
                    x: 10; y: 8
                    width: parent.width - 20
                    wrapMode: Text.Wrap
                    lineHeight: 1.3
                    text: Theme.tr(dlg.disarm
                          ? "FORCE DISARM sends param2=21196: it bypasses the disarm checks and cuts the motors immediately, in flight too. The vehicle will fall."
                          : "FORCE ARM sends param2=21196: it skips every pre-arm check. The props can spin with a bad EKF, no GPS fix or a failing sensor. Use only if you know exactly which check is failing and why.")
                    color: Theme.accentOrange
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(11)
                }
            }

            Item { width: 1; height: 4 }
            Row {
                anchors.right: parent.right
                spacing: 8
                component DlgButton: Rectangle {
                    id: db
                    property alias text: t.text
                    property color fill: Theme.gcsButton
                    property color fillHover: Theme.gcsButtonHover
                    property color frameColor: Theme.borderInput
                    property color ink: Theme.textMain
                    signal clicked()
                    width: t.implicitWidth + 28
                    height: 30
                    radius: Theme.radiusSm
                    color: dm.containsMouse ? fillHover : fill
                    border.width: 1
                    border.color: activeFocus ? "#FFFFFF" : frameColor
                    Text {
                        id: t
                        anchors.centerIn: parent
                        color: db.ink
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.px(11)
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.7
                    }
                    MouseArea { id: dm; anchors.fill: parent; hoverEnabled: true; cursorShape: Qt.PointingHandCursor; onClicked: db.clicked() }
                }

                DlgButton {
                    text: qsTr("CANCEL")
                    ink: Theme.textMutedBright
                    onClicked: dlg.close(null)
                }
                DlgButton {
                    id: okBtn
                    text: Theme.tr(dlg.disarm ? "DISARM" : "ARM")
                    fill: Theme.accentBlue
                    fillHover: "#5CA5FF"
                    frameColor: Theme.accentBlue
                    ink: Theme.inkOnAccent
                    onClicked: dlg.close("confirm")
                }
                DlgButton {
                    text: Theme.tr(dlg.disarm ? "FORCE DISARM" : "FORCE ARM")
                    fill: Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.16)
                    fillHover: Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.28)
                    frameColor: Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.55)
                    ink: Theme.statusRed
                    onClicked: dlg.close("force")
                }
            }
        }
    }
    Keys.onEscapePressed: close(null)
    Keys.onReturnPressed: close("confirm")
    Keys.onEnterPressed: close("confirm")
    focus: open
}
