// Crew Alerting System (CAS / WCA) strip: red warnings first, amber cautions below. Click silences.
import QtQuick
import Corv.Ui

Item {
    id: col
    readonly property real gap: 6

    implicitHeight: stack.implicitHeight
    Column {
        id: stack
        width: parent.width
        spacing: col.gap
        Repeater {
            model: Annunciators.warnings
            delegate: AnnunciatorCard {
                warning: true
                onSilenced: (id) => Annunciators.silence(id)
            }
        }
        Repeater {
            model: Annunciators.cautions
            delegate: AnnunciatorCard {
                warning: false
                onSilenced: (id) => Annunciators.silence(id)
            }
        }
    }
}
