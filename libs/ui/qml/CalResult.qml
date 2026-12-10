import QtQuick

Text {
    property var result: ({})
    width: parent ? parent.width : 324
    text: Theme.tr(result && result.text ? result.text : "")
    visible: text.length > 0
    wrapMode: Text.Wrap
    color: !result ? Theme.textDim : result.kind === "running" ? Theme.accentOrange
         : result.kind === "ok" ? Theme.accentGreen : result.kind === "error" ? Theme.statusRed : Theme.textMuted
    font.family: Theme.fontUi
    font.pixelSize: Theme.px(11)
    lineHeight: 1.25
}
