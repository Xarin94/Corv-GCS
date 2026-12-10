// Global toast stack and modal confirm / prompt dialogs: SpaceX Mission Control
// obsidian-graphite cards with clean typography and crisp keyboard ergonomics.
import QtQuick
import QtQuick.Controls.Basic
import Corv.Ui

Item {
    id: host
    objectName: "dialogs"
    anchors.fill: parent

    property int token: -1
    property string mode: ""        // confirm | prompt
    property string message: ""

    function toast(text) { toasts.append({ text: text }) }

    Connections {
        target: Plan
        function onToast(text) { host.toast(text) }
        function onConfirmRequested(t, msg) { host.hubQuestion = false; host.token = t; host.message = msg; host.mode = "confirm"; okBtn.forceActiveFocus() }
        function onPromptRequested(t, msg, value) { host.hubQuestion = false; host.token = t; host.message = msg; host.mode = "prompt"; input.text = value; input.forceActiveFocus(); input.selectAll() }
    }
    Connections {
        target: SysConfig
        function onToast(text) { host.toast(text) }
    }

    property bool hubQuestion: false
    Connections {
        target: DialogHub
        function onToastRequested(text) { host.toast(text) }
        function onConfirmRequested(t, msg) { host.hubQuestion = true; host.token = t; host.message = msg; host.mode = "confirm"; okBtn.forceActiveFocus() }
        function onPromptRequested(t, msg, value) { host.hubQuestion = true; host.token = t; host.message = msg; host.mode = "prompt"; input.text = value; input.forceActiveFocus(); input.selectAll() }
    }

    function close(ok) {
        const t = token
        const text = input.text
        const hub = hubQuestion
        mode = ""
        token = -1
        hubQuestion = false
        if (hub) DialogHub.answer(t, ok, text)
        else Plan.answer(t, ok, text)
    }

    // ── Floating notification toasts ──
    ListModel { id: toasts }
    Column {
        anchors.horizontalCenter: parent.horizontalCenter
        y: Theme.chromeTop + 12
        spacing: 8
        z: 2
        Repeater {
            model: toasts
            delegate: Rectangle {
                id: t
                required property string text
                required property int index
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(520, tt.implicitWidth + 36)
                height: tt.implicitHeight + 18
                radius: Theme.radiusMd
                color: Theme.bgPopup
                border.color: Theme.borderHover
                border.width: 1
                opacity: 0
                Component.onCompleted: opacity = 1
                Behavior on opacity { NumberAnimation { duration: 180 } }
                Text {
                    id: tt
                    anchors.centerIn: parent
                    width: Math.min(480, implicitWidth)
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: Theme.tr(t.text)
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(13)
                }
                Timer { interval: 4000; running: true; onTriggered: t.dismiss() }
                function dismiss() { opacity = 0; removeTimer.start() }
                Timer { id: removeTimer; interval: 200; onTriggered: { for (let i = 0; i < toasts.count; ++i) if (toasts.get(i).text === t.text) { toasts.remove(i); break } } }
                TapHandler { onTapped: t.dismiss() }
            }
        }
    }

    // ── Modal dialog ──
    Rectangle {
        visible: host.mode.length > 0
        anchors.fill: parent
        color: Qt.rgba(0, 0, 0, 0.68)
        z: 1
        MouseArea { anchors.fill: parent; onClicked: host.close(false) }
        Keys.onEscapePressed: host.close(false)

        Rectangle {
            id: box
            anchors.centerIn: parent
            width: host.mode === "prompt" ? Math.max(340, Math.min(450, msg.implicitWidth + 48))
                                          : Math.max(300, Math.min(430, msg.implicitWidth + 56))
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
                Text {
                    id: msg
                    width: parent.width
                    wrapMode: Text.Wrap
                    horizontalAlignment: host.mode === "prompt" ? Text.AlignLeft : Text.AlignHCenter
                    text: Theme.tr(host.message)
                    color: Theme.textMain
                    font.family: Theme.fontUi
                    font.pixelSize: Theme.px(13)
                    lineHeight: 1.4
                }
                Item { width: 1; height: host.mode === "prompt" ? 12 : 20 }
                TextField {
                    id: input
                    objectName: "dialogInput"
                    visible: host.mode === "prompt"
                    width: parent.width
                    height: visible ? 32 : 0
                    leftPadding: 10
                    rightPadding: 10
                    color: Theme.textMain
                    selectionColor: Qt.rgba(76 / 255, 154 / 255, 1, 0.32)
                    selectedTextColor: Theme.textMain
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(13)
                    selectByMouse: true
                    background: Rectangle {
                        radius: Theme.radiusSm
                        color: Theme.inputBg
                        border.color: input.activeFocus ? Theme.borderAccentMid : Theme.borderInput
                        border.width: 1
                    }
                    onAccepted: host.close(true)
                    Keys.onShortcutOverride: (e) => e.accepted = (e.key === Qt.Key_Escape)
                    Keys.onEscapePressed: host.close(false)
                }
                Item { width: 1; height: host.mode === "prompt" ? 18 : 0 }
                Row {
                    spacing: 10
                    anchors.horizontalCenter: host.mode === "prompt" ? undefined : parent.horizontalCenter
                    anchors.right: host.mode === "prompt" ? parent.right : undefined
                    Rectangle {
                        width: cancelText.implicitWidth + 36
                        height: 30
                        radius: Theme.radiusSm
                        color: cancelHover.hovered ? Theme.gcsButtonHover : Theme.gcsButton
                        border.color: cancelHover.hovered ? Theme.borderHover : Theme.borderInput
                        border.width: 1
                        Text {
                            id: cancelText
                            anchors.centerIn: parent
                            text: qsTr("Cancel")
                            color: Theme.textMutedBright
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.px(12)
                            font.weight: Font.Medium
                        }
                        TapHandler { onTapped: host.close(false) }
                        HoverHandler { id: cancelHover; cursorShape: Qt.PointingHandCursor }
                    }
                    Rectangle {
                        id: okBtn
                        width: okText.implicitWidth + 40
                        height: 30
                        radius: Theme.radiusSm
                        color: okHover.hovered ? "#5CA5FF" : Theme.accentBlue
                        focus: host.mode === "confirm"
                        Keys.onShortcutOverride: (e) => e.accepted = (e.key === Qt.Key_Escape || e.key === Qt.Key_Return || e.key === Qt.Key_Enter)
                        Keys.onReturnPressed: host.close(true)
                        Keys.onEnterPressed: host.close(true)
                        Keys.onEscapePressed: host.close(false)
                        Text {
                            id: okText
                            anchors.centerIn: parent
                            text: qsTr("OK")
                            color: Theme.inkOnAccent
                            font.family: Theme.fontUi
                            font.pixelSize: Theme.px(12)
                            font.weight: Font.Bold
                            font.letterSpacing: 0.5
                        }
                        TapHandler { onTapped: host.close(true) }
                        HoverHandler { id: okHover; cursorShape: Qt.PointingHandCursor }
                    }
                }
            }
        }
    }
}
