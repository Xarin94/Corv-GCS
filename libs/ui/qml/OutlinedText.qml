// Over-scene text with a soft dark contrast halo for crisp legibility over sky, snow, and terrain.
import QtQuick

Text {
    style: Text.Outline
    styleColor: Qt.rgba(0, 0, 0, 0.72)
    renderType: Text.QtRendering
}
