// Battery state behind the bottom bar's BATT chip: cells, per-cell voltage, percentage
// (from the vehicle, else from the voltage) and the WARN / CRIT levels of the battery
// thresholds (SYS CONFIG / GCS OPTIONS), in one place.
pragma Singleton
import QtQuick
import Corv.Ui

QtObject {
    id: b

    readonly property int cells: Vehicle.batteryCells > 0 ? Vehicle.batteryCells
                               : (SysConfig.batCells !== "auto" ? parseInt(SysConfig.batCells) : 0)
    readonly property real vSpan: Math.max(0.1, SysConfig.batMaxV - SysConfig.batMinV)
    readonly property real critFrac: Math.max(0.18, Math.min(0.80, (SysConfig.batCritV - SysConfig.batMinV) / vSpan))
    readonly property real warnFrac: Math.max(critFrac + 0.16, Math.min(0.92, (SysConfig.batWarnV - SysConfig.batMinV) / vSpan))
    readonly property real vCell: (Vehicle.batteryVoltage > 0 && cells > 0) ? (Vehicle.batteryVoltage / cells) : 0
    readonly property int pct: Vehicle.batteryRemaining >= 0 ? Vehicle.batteryRemaining
        : (vCell > 0 ? Math.round(Math.max(0, Math.min(100, (vCell - SysConfig.batMinV) / vSpan * 100))) : -1)
    readonly property bool known: pct >= 0 || vCell > 0
    readonly property bool isCrit: (vCell > 0 && vCell <= SysConfig.batCritV) || (pct >= 0 && pct / 100 <= critFrac)
    readonly property bool isWarn: !isCrit && ((vCell > 0 && vCell <= SysConfig.batWarnV) || (pct >= 0 && pct / 100 <= warnFrac))
    /// 0 nominal, 1 low (caution), 2 critical (warning)
    readonly property int level: isCrit ? 2 : isWarn ? 1 : 0
    readonly property color stateCol: isCrit ? Theme.accentRed : isWarn ? Theme.accentOrange : (pct >= 0 ? Theme.accentGreen : Theme.hudTextSub)

    function thresholdText(perCell) {
        return cells > 0 ? (perCell * cells).toFixed(1) + "V" : perCell.toFixed(2) + "V/c"
    }
}
