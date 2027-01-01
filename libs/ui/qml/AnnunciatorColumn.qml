// Crew Alerting System (CAS / WCA) strip: red warnings first, amber cautions below, PROXIMITY in yellow last. Click silences.
import QtQuick
import Corv.Ui

Item {
    id: col
    readonly property real gap: 6
    signal actionRequested(string action)

    implicitHeight: stack.implicitHeight
    Column {
        id: stack
        width: parent.width
        spacing: col.gap
        Repeater {
            model: Annunciators.warningModel
            delegate: AnnunciatorCard {
                warning: true
                onActionRequested: (action) => col.actionRequested(action)
                onSilenced: (id) => Annunciators.silence(id)
            }
        }
        Repeater {
            model: Annunciators.cautionModel
            delegate: AnnunciatorCard {
                warning: false
                onActionRequested: (action) => col.actionRequested(action)
                onSilenced: (id) => Annunciators.silence(id)
            }
        }
    }
}
