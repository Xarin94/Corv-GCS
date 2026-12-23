// UAS geographical zone CAS pills, stacked seamlessly under the primary WCA annunciators.
import QtQuick
import Corv.Ui

Column {
    id: col
    spacing: 6

    Repeater {
        model: GeoZones.alerts
        delegate: AnnunciatorCard {
            warning: modelData.level === "warn"
            tag: warning ? "ZONE" : "LIM"
            wrapValue: true
            onSilenced: (id) => GeoZones.silence(id)
        }
    }
}
