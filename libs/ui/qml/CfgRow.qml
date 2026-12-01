import QtQuick

Item {
    id: row
    property string label
    property real controlsWidth: slot.implicitWidth
    default property alias content: slot.data
    width: parent ? parent.width : 320
    height: Math.max(28, slot.implicitHeight)
    CfgLabel {
        anchors.verticalCenter: parent.verticalCenter
        width: row.width - slot.width - 10
        elide: Text.ElideRight
        text: Theme.tr(row.label)
        visible: text.length > 0
    }
    Row {
        id: slot
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        spacing: 6
    }
}
