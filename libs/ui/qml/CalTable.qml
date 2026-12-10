// Structured calibration data table with muted titanium headers and IBM Plex Mono rows.
import QtQuick

Column {
    id: t
    property var columns: []
    property var rows: []
    property Component rowDelegate: defaultRow
    width: parent ? parent.width : 324

    function colX(i) { let x = 0; for (let k = 0; k < i && k < columns.length; ++k) x += columns[k][1] * width; return x }
    function colW(i) { return i < columns.length ? columns[k_idx(i)][1] * width : 0 }
    function k_idx(i) { return i }

    Rectangle {
        width: t.width
        height: 26
        radius: Theme.radiusXs
        color: Theme.bgRecessed
        visible: t.columns.length > 0
        Repeater {
            model: t.columns
            delegate: Text {
                required property var modelData
                required property int index
                x: t.colX(index) + 8
                width: (index < t.columns.length ? t.columns[index][1] * t.width : 0) - 14
                height: 26
                verticalAlignment: Text.AlignVCenter
                text: Theme.tr(modelData[0])
                elide: Text.ElideRight
                color: Theme.textMuted
                font.family: Theme.fontUi; font.pixelSize: Theme.px(10); font.weight: Font.Bold; font.letterSpacing: 1.1
            }
        }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.hairline; color: Theme.borderSubtle }
    }
    Repeater {
        model: t.rows
        delegate: Loader {
            required property var modelData
            required property int index
            width: t.width
            sourceComponent: t.rowDelegate
            property var row: modelData
        }
    }

    Component {
        id: defaultRow
        Item {
            readonly property var r: parent ? parent.row : ({ cells: [] })
            width: t.width
            height: 26
            Repeater {
                model: r.cells
                delegate: Text {
                    required property var modelData
                    required property int index
                    readonly property bool last: index === r.cells.length - 1
                    x: t.colX(index) + 8
                    width: (r.span && last ? t.width - t.colX(index) : t.colW(index)) - 14
                    height: 26
                    verticalAlignment: Text.AlignVCenter
                    text: Theme.tr(modelData)
                    elide: Text.ElideRight
                    color: r.warn && last ? Theme.accentOrange : Theme.textMain
                    font.family: Theme.fontData; font.pixelSize: Theme.px(11)
                }
            }
            Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: Theme.hairline; color: Theme.borderSubtle }
        }
    }
}
