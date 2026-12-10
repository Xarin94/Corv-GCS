// MISSION LIBRARY full-window overlay: saved missions and recorded flight logs in clean Bento tables.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: lib
    visible: false
    color: Theme.bg
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: (w) => w.accepted = true }

    Connections {
        target: Plan
        function onLibraryOpenChanged(open) { lib.visible = open }
    }
    Shortcut { sequence: "Escape"; enabled: lib.visible; onActivated: lib.visible = false }

    component SmallBtn: Rectangle {
        id: sb
        property string text
        property bool danger: false
        property string tip
        signal clicked()
        width: sbText.implicitWidth + 18
        height: 24
        radius: Theme.radiusSm
        color: sh.hovered ? (danger ? Qt.rgba(239 / 255, 68 / 255, 68 / 255, 0.16) : Theme.bgControlHover) : Theme.bgControl
        border.color: sh.hovered ? (danger ? Theme.statusRed : Theme.borderHover) : Theme.borderInput
        border.width: 1
        Text {
            id: sbText
            anchors.centerIn: parent
            text: Theme.tr(sb.text)
            color: sb.danger && sh.hovered ? Theme.statusRed : Theme.textMain
            font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.DemiBold; font.letterSpacing: 0.6
        }
        HoverHandler { id: sh; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: sb.clicked() }
        ToolTip.visible: sh.hovered && tip.length > 0
        ToolTip.text: Theme.tr(tip)
        ToolTip.delay: 500
    }

    Item {
        id: header
        width: parent.width
        height: 56
        Text {
            x: 28
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("MISSION LIBRARY")
            color: Theme.textMain
            font.family: Theme.fontDisplay; font.pixelSize: Theme.px(15); font.weight: Font.Bold; font.letterSpacing: 2.5
        }
        Rectangle {
            x: parent.width - 28 - width
            anchors.verticalCenter: parent.verticalCenter
            width: 32; height: 32; radius: Theme.radiusSm
            color: closeHover.hovered ? Theme.bgControlHover : Theme.bgControl
            border.color: closeHover.hovered ? Theme.borderHover : Theme.borderInput
            border.width: 1
            Text { anchors.centerIn: parent; text: "×"; color: Theme.textMain; font.family: Theme.fontUi; font.pixelSize: Theme.px(18) }
            HoverHandler { id: closeHover; cursorShape: Qt.PointingHandCursor }
            TapHandler { onTapped: lib.visible = false }
            ToolTip.visible: closeHover.hovered
            ToolTip.text: qsTr("Close")
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderTab }
    }

    Item {
        id: body
        y: header.height + 20
        width: Math.min(1200, parent.width) - 56
        x: (parent.width - Math.min(1200, parent.width)) / 2 + 28
        height: parent.height - header.height - 40

        Row {
            id: toolbar
            spacing: 8
            GcsButton { height: 30; primary: true; text: "SAVE AS NEW"; tip: "Save the current plan as a new mission"; onClicked: Plan.saveAsNew() }
            GcsButton { height: 30; text: "OPEN FOLDER"; tip: "Open the data folder"; onClicked: Plan.revealDataFolder() }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                leftPadding: 8
                width: body.width - x
                elide: Text.ElideMiddle
                text: Plan.libraryRoot
                color: Plan.libraryPortable ? Theme.textDim : Theme.accentOrange
                font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                HoverHandler { id: rootHover }
                ToolTip.visible: rootHover.hovered
                ToolTip.text: Theme.tr(Plan.libraryPortable ? "Stored inside the installation folder (portable)"
                                                   : "Installation folder is not writable — stored in the user data folder instead")
            }
        }

        Text {
            id: missionsTitle
            y: toolbar.height + 16
            text: qsTr("SAVED MISSIONS")
            color: Theme.textMuted
            font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 1.5
        }
        Rectangle {
            id: missionsBox
            y: missionsTitle.y + missionsTitle.height + 8
            width: body.width
            height: (body.height - y - 46) * 0.65
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderPanel
            border.width: 1
            clip: true
            Text {
                visible: Plan.libraryMissions.length === 0
                anchors.centerIn: parent
                horizontalAlignment: Text.AlignHCenter
                text: qsTr("No saved missions yet.\nBuild a plan and press SAVE.")
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
                lineHeight: 1.5
            }
            ListView {
                anchors.fill: parent
                anchors.margins: 1
                model: Plan.libraryMissions
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { width: 5 }
                delegate: Rectangle {
                    id: row
                    required property var modelData
                    readonly property bool current: modelData.id === Plan.currentMissionId
                    width: ListView.view.width
                    height: Math.max(mainCol.implicitHeight, 26) + 18
                    color: current ? Qt.rgba(76 / 255, 154 / 255, 1, 0.10) : rowHover.hovered ? Theme.bgSurfaceHover : "transparent"
                    HoverHandler { id: rowHover }
                    Rectangle { visible: row.current; width: 2.5; height: parent.height; color: Theme.accentBlue }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Column {
                        id: mainCol
                        x: 14
                        anchors.verticalCenter: parent.verticalCenter
                        width: actions.x - 28
                        spacing: 2
                        Text { width: parent.width; elide: Text.ElideRight; text: row.modelData.name; color: Theme.textMain; font.family: Theme.fontUi; font.pixelSize: Theme.px(13); font.weight: Font.DemiBold }
                        Text { text: row.modelData.meta; color: Theme.textMuted; font.family: Theme.fontData; font.pixelSize: Theme.px(11) }
                        Text { visible: row.modelData.notes.length > 0; text: row.modelData.notes; color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: Theme.px(11) }
                    }
                    Row {
                        id: actions
                        x: parent.width - width - 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 6
                        SmallBtn { text: "LOAD"; tip: "Replace the current plan with this one"; onClicked: Plan.libraryAction("load", row.modelData.id) }
                        SmallBtn { text: "OVERWRITE"; tip: "Overwrite this mission with the current plan"; onClicked: Plan.libraryAction("overwrite", row.modelData.id) }
                        SmallBtn { text: "REN"; tip: "Rename"; onClicked: Plan.libraryAction("rename", row.modelData.id) }
                        SmallBtn { text: "DEL"; danger: true; tip: "Delete"; onClicked: Plan.libraryAction("delete", row.modelData.id) }
                    }
                }
            }
        }

        Text {
            id: logsTitle
            y: missionsBox.y + missionsBox.height + 16
            text: qsTr("FLIGHT LOGS")
            color: Theme.textMuted
            font.family: Theme.fontUi; font.pixelSize: Theme.px(11); font.weight: Font.Bold; font.letterSpacing: 1.5
        }
        Rectangle {
            y: logsTitle.y + logsTitle.height + 8
            width: body.width
            height: body.height - y
            radius: Theme.radiusMd
            color: Theme.bgSurface
            border.color: Theme.borderPanel
            border.width: 1
            clip: true
            Text {
                visible: Plan.libraryLogs.length === 0
                anchors.centerIn: parent
                text: qsTr("No flight logs recorded yet.")
                color: Theme.textDim
                font.family: Theme.fontUi; font.pixelSize: Theme.px(12)
            }
            ListView {
                anchors.fill: parent
                anchors.margins: 1
                model: Plan.libraryLogs
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar { width: 5 }
                delegate: Rectangle {
                    required property var modelData
                    width: ListView.view.width
                    height: 34
                    color: lgHover.hovered ? Theme.bgSurfaceHover : "transparent"
                    HoverHandler { id: lgHover }
                    Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1; color: Theme.borderSubtle }
                    Text { x: 14; anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(parent.modelData.name); color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: Theme.px(12) }
                    Text { anchors.right: parent.right; anchors.rightMargin: 14; anchors.verticalCenter: parent.verticalCenter; text: Theme.tr(parent.modelData.meta); color: Theme.textMuted; font.family: Theme.fontData; font.pixelSize: Theme.px(11) }
                }
            }
        }
    }
}
