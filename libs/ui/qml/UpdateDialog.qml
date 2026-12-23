// Software update modal: release notes viewer, SHA-256 package progress bar, and install controls.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Rectangle {
    id: dlg
    property bool open: false
    readonly property bool busy: Updates.state === "downloading" || Updates.state === "installing"

    visible: open
    anchors.fill: parent
    color: Qt.rgba(0, 0, 0, 0.68)
    MouseArea { anchors.fill: parent; onClicked: dlg.open = false }
    Keys.onEscapePressed: dlg.open = false
    onOpenChanged: if (open) forceActiveFocus()

    component DlgButton: Rectangle {
        id: b
        property string text
        property bool primary: false
        property bool enabledState: true
        signal clicked()
        width: bt.implicitWidth + 28
        height: 30
        radius: Theme.radiusSm
        opacity: enabledState ? 1 : 0.4
        color: primary ? (bh.hovered ? Qt.lighter(Theme.accentBlue, 1.12) : Theme.accentBlue)
                       : (bh.hovered ? Theme.gcsButtonHover : Theme.gcsButton)
        border.color: primary ? Theme.accentBlue : (bh.hovered ? Theme.borderHover : Theme.borderInput)
        border.width: 1
        Text {
            id: bt
            anchors.centerIn: parent
            text: Theme.tr(b.text)
            color: b.primary ? Theme.inkOnAccent : Theme.textMutedBright
            font.family: Theme.fontUi
            font.pixelSize: Theme.px(11)
            font.weight: b.primary ? Font.Bold : Font.DemiBold
            font.letterSpacing: 0.8
        }
        TapHandler { enabled: b.enabledState; onTapped: b.clicked() }
        HoverHandler { id: bh; cursorShape: b.enabledState ? Qt.PointingHandCursor : Qt.ArrowCursor }
    }

    Rectangle {
        id: box
        anchors.centerIn: parent
        width: Math.min(560, parent.width - 48)
        height: col.implicitHeight + 44
        radius: Theme.radiusLg
        color: Theme.bgModal
        border.color: Theme.borderHover
        border.width: 1
        MouseArea { anchors.fill: parent }

        Column {
            id: col
            x: 24
            y: 22
            width: box.width - 48
            spacing: 12

            Text {
                text: Theme.tr(Updates.state === "ready" ? "UPDATE DOWNLOADED" : "UPDATE AVAILABLE")
                color: Theme.textMain
                font.family: Theme.fontDisplay
                font.pixelSize: Theme.px(16)
                font.weight: Font.Bold
                font.letterSpacing: 0.8
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: "CORV GCS " + Updates.latest + qsTr("   ·   installed ") + Updates.version
                      + (Updates.packageSize > 0 ? "   ·   " + (Updates.packageSize / 1048576).toFixed(0) + " MB" : "")
                color: Theme.accentBlue
                font.family: Theme.fontData
                font.pixelSize: Theme.px(12)
            }

            Rectangle {
                width: parent.width
                height: Math.min(260, notes.implicitHeight + 24)
                visible: Updates.notes.length > 0
                radius: Theme.radiusMd
                color: Theme.bgRecessed
                border.color: Theme.borderSubtle
                border.width: 1
                Flickable {
                    id: flick
                    anchors.fill: parent
                    anchors.margins: 12
                    clip: true
                    contentHeight: notes.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        width: 4
                        policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                        contentItem: Rectangle { radius: 2; color: Theme.veil(0.18) }
                        background: Item {}
                    }
                    Text {
                        id: notes
                        width: flick.width - 12
                        wrapMode: Text.Wrap
                        textFormat: Text.MarkdownText
                        text: Updates.notes
                        color: Theme.textMutedBright
                        linkColor: Theme.accentBlue
                        font.family: Theme.fontUi
                        font.pixelSize: Theme.px(12)
                        onLinkActivated: (link) => Qt.openUrlExternally(link)
                    }
                }
            }
            Text {
                width: parent.width
                wrapMode: Text.Wrap
                text: Theme.tr(Updates.installText)
                color: Theme.textMuted
                font.family: Theme.fontUi
                font.pixelSize: Theme.px(12)
            }

            Rectangle {
                visible: Updates.state === "downloading"
                width: parent.width
                height: 6
                radius: 3
                color: Theme.bgTrack
                Rectangle {
                    width: parent.width * Updates.progress
                    height: parent.height
                    radius: 3
                    color: Theme.accentBlue
                }
            }
            Text {
                visible: Updates.message.length > 0 && Updates.state !== "available"
                width: parent.width
                wrapMode: Text.Wrap
                text: Updates.message + (Updates.state === "downloading" ? "  " + (Updates.progress * 100).toFixed(0) + " %" : "")
                color: Updates.state === "error" ? Theme.statusRed : Theme.textMain
                font.family: Theme.fontData
                font.pixelSize: Theme.px(12)
            }
            Item { width: 1; height: 2 }
            Item {
                width: parent.width
                height: buttons.height
                DlgButton {
                    anchors.left: parent.left
                    text: "RELEASE PAGE"
                    onClicked: Updates.openPage()
                }
                Row {
                    id: buttons
                    anchors.right: parent.right
                    spacing: 8
                    DlgButton {
                        visible: !dlg.busy && Updates.state !== "ready"
                        text: "SKIP THIS VERSION"
                        onClicked: { Updates.skip(); dlg.open = false }
                    }
                    DlgButton {
                        text: dlg.busy ? "HIDE" : "LATER"
                        onClicked: dlg.open = false
                    }
                    DlgButton {
                        visible: Updates.state === "downloading"
                        text: "CANCEL"
                        onClicked: Updates.cancel()
                    }
                    DlgButton {
                        visible: !dlg.busy && Updates.state !== "ready"
                        primary: true
                        text: "INSTALL"
                        onClicked: Updates.install()
                    }
                }
            }
        }
    }
}
