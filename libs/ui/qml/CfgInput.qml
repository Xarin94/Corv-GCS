// Configuration text / numeric input field: IBM Plex Mono tabular text,
// obsidian background, and crisp electric-blue focus border.
import QtQuick
import QtQuick.Controls.Basic

TextField {
    id: f
    property real fontSize: Theme.px(11)
    property bool numeric: false
    property color frame: Theme.borderInput
    property string committedText: ""
    signal committed(string text)

    implicitHeight: Math.max(Theme.px(26), Theme.touchMin)
    implicitWidth: 96
    leftPadding: 8
    rightPadding: 8
    topPadding: 0
    bottomPadding: 0
    verticalAlignment: TextInput.AlignVCenter
    color: enabled ? Theme.textMain : Theme.textDim
    placeholderTextColor: Theme.textDim
    selectionColor: Qt.rgba(76 / 255, 154 / 255, 1, 0.32)
    selectedTextColor: Theme.textMain
    font.family: Theme.fontData
    font.pixelSize: Math.round(fontSize)
    selectByMouse: true
    inputMethodHints: numeric ? Qt.ImhFormattedNumbersOnly : Qt.ImhNone
    background: Rectangle {
        radius: Theme.radiusSm
        color: Theme.inputBg
        border.color: f.activeFocus ? Theme.borderAccentMid : (f.hovered && f.enabled ? Theme.borderHover : f.frame)
        border.width: Theme.hairline
    }
    Component.onCompleted: committedText = text
    onTextChanged: if (!activeFocus) committedText = text
    onActiveFocusChanged: {
        if (activeFocus && numeric) selectAll()
        if (!activeFocus && text !== committedText) { committedText = text; committed(text) }
    }
    onAccepted: { committedText = text; committed(text); focus = false }
}
