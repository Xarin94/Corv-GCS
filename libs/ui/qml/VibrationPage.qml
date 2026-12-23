// SETUP → VIBRATIONS: live X / Y / Z IMU vibration chart with 30 & 60 m/s² thresholds and clipping counters.
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: page
    contentHeight: col.implicitHeight + 48
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {
        width: 5
        policy: ScrollBar.AsNeeded
        contentItem: Rectangle { radius: 2.5; color: Theme.veil(0.16) }
        background: Item {}
    }

    Column {
        id: col
        x: Math.max(24, (page.width - Math.min(860, page.width - 48)) / 2)
        y: 28
        spacing: 20

        SetupPanel {
            title: "VIBRATION LEVELS"
            width: Math.min(860, page.width - 48)

            Rectangle {
                width: parent.width
                height: 212
                radius: Theme.radiusMd
                color: "#0C0F16"   // High-contrast oscilloscope plot bezel
                border.color: Theme.borderInput
                border.width: 1

                Canvas {
                    id: chart
                    anchors.fill: parent
                    anchors.margins: 8
                    property var hist: SetupCfg.vibHistory
                    onHistChanged: requestPaint()
                    onPaint: {
                        const ctx = getContext("2d")
                        const w = width, h = height
                        ctx.clearRect(0, 0, w, h)
                        // The vehicle smooths its accelerometer (DJI): a scale of its own, and no thresholds
                        const smoothed = !!SetupCfg.vib.smoothed
                        let top = 0
                        for (const s of hist) top = Math.max(top, s[0], s[1], s[2])
                        const maxVal = smoothed ? [0.1, 0.2, 0.5, 1, 2, 5, 10, 20].find(v => v >= top * 1.1) || 80 : 80
                        const yAt = (v) => h - (v / maxVal) * h

                        ctx.strokeStyle = "rgba(255,255,255,0.05)"
                        ctx.lineWidth = 1
                        for (let g = maxVal / 4; g < maxVal * 0.99; g += maxVal / 4) {
                            ctx.beginPath(); ctx.moveTo(0, yAt(g)); ctx.lineTo(w, yAt(g)); ctx.stroke()
                        }

                        ctx.fillStyle = "rgba(255,255,255,0.45)"
                        ctx.font = "10px sans-serif"
                        if (smoothed) ctx.fillText(maxVal + " m/s²", 4, 11)
                        if (!smoothed) {
                        ctx.setLineDash([4, 4])
                        ctx.strokeStyle = "rgba(245,158,11,0.35)"
                        ctx.beginPath(); ctx.moveTo(0, yAt(30)); ctx.lineTo(w, yAt(30)); ctx.stroke()
                        ctx.strokeStyle = "rgba(239,68,68,0.35)"
                        ctx.beginPath(); ctx.moveTo(0, yAt(60)); ctx.lineTo(w, yAt(60)); ctx.stroke()
                        ctx.setLineDash([])
                        }

                        if (hist.length < 2) return
                        const colors = ["#F87171", "#34D399", "#4C9AFF"]
                        const step = w / (hist.length - 1)
                        for (let k = 0; k < 3; ++k) {
                            ctx.strokeStyle = colors[k]
                            ctx.lineWidth = 1.6
                            ctx.beginPath()
                            for (let i = 0; i < hist.length; ++i) {
                                const x = i * step, y = yAt(hist[i][k])
                                if (i === 0) ctx.moveTo(x, y); else ctx.lineTo(x, y)
                            }
                            ctx.stroke()
                        }
                    }
                }
            }

            Row {
                spacing: 24
                Repeater {
                    model: [["X", "#F87171", "x"], ["Y", "#34D399", "y"], ["Z", "#4C9AFF", "z"]]
                    delegate: Row {
                        required property var modelData
                        spacing: 7
                        Rectangle { width: 9; height: 9; radius: 2; color: parent.modelData[1]; anchors.verticalCenter: parent.verticalCenter }
                        Text {
                            text: parent.modelData[0] + ": " + Number(SetupCfg.vib[parent.modelData[2]] || 0).toFixed(SetupCfg.vib.smoothed ? 3 : 1)
                            color: Theme.textMain
                            font.family: Theme.fontData
                            font.pixelSize: Theme.px(12)
                        }
                    }
                }
                Text {
                    visible: !SetupCfg.vib.smoothed
                    text: qsTr("Clipping: ") + (SetupCfg.vib.clip0 || 0) + " / " + (SetupCfg.vib.clip1 || 0) + " / " + (SetupCfg.vib.clip2 || 0)
                    color: Theme.textMutedBright
                    font.family: Theme.fontData
                    font.pixelSize: Theme.px(12)
                }
            }
            CfgNote {
                text: SetupCfg.vib.smoothed ? "The aircraft smooths its accelerometer before sending it, 15 times a second: compare these values with those of your other flights, not with ArduPilot's 30 and 60 m/s²."
                                       : "Threshold: <30 m/s² = good, 30-60 = marginal, >60 = high"
            }
        }
    }
}
