// SETUP → JOYSTICK / RC (#subtab-joystick, JoystickUI.js): the gamepad and the
// RC override, the mapping of 8 or more inputs to RC channels with a live bar,
// the PWM of the 18 channels, four switch buttons and the look buttons of the
// first-person view. The logic is in JoystickController (singleton Joystick).
import QtQuick
import QtQuick.Controls.Basic

Flickable {
    id: page
    readonly property var channelOptions: [{ value: "0", label: "--" }].concat(Array.from({ length: 18 }, (_, i) => ({ value: String(i + 1), label: "CH" + (i + 1) })))
    contentWidth: width
    contentHeight: flow.implicitHeight + 48
    clip: true
    ScrollBar.vertical: ScrollBar { }

    Flow {
        id: flow
        x: 24; y: 24
        width: page.width - 48
        spacing: 21

        SetupPanel {
            title: "JOYSTICK / GAMEPAD"
            CfgCheck {
                text: "ENABLE RC OVERRIDE"
                checked: Joystick.enabled
                onToggled: (c) => {
                    if (c) Joystick.askEnable()
                    else Joystick.setEnabled(false)
                    checked = Qt.binding(() => Joystick.enabled)   // not ticked until it is confirmed
                }
            }
            CfgRow {
                label: "GAMEPAD"
                CfgSelect {
                    width: 210
                    options: [{ value: "-1", label: Joystick.devices.length ? "-- Select gamepad --" : "-- No gamepad detected --" }]
                             .concat(Joystick.devices.map(d => ({ value: String(d.id), label: d.label })))
                    value: String(Joystick.selected)
                    onPicked: (v) => Joystick.select(parseInt(v))
                }
                GcsButton { width: 54; height: 26; text: "SCAN"; onClicked: Joystick.scan() }
            }
            CfgRow {
                label: "SEND RATE"
                CfgSelect {
                    width: 120
                    options: [{ value: "50", label: "50 Hz" }, { value: "25", label: "25 Hz" }, { value: "10", label: "10 Hz" }]
                    value: String(Joystick.sendRate)
                    onPicked: (v) => Joystick.setSendRate(parseInt(v))
                }
            }
            CfgRow {
                label: "STATUS"
                Text {
                    text: Theme.tr(Joystick.status)
                    color: Joystick.statusKind === "active" ? Theme.accentGreen : Joystick.statusKind === "warning" ? Theme.accentOrange : Theme.textMain
                    font.family: Theme.fontData
                    font.pixelSize: 11
                    wrapMode: Text.Wrap
                    width: 260
                }
            }
            CfgNote {
                visible: !Joystick.available
                color: Theme.statusRed
                text: qsTr("This build has no SDL3: gamepads and joysticks are not available.")
            }
        }

        SetupPanel {
            title: "RC INPUT MAPPING (" + Joystick.inputs.length + " AXES)"
            width: Math.min(700, flow.width)
            CfgNote {
                text: qsTr("Choose a physical axis or an analog button/trigger for each input. Button: released = 1000, pressed = 2000 PWM. INV reverses the range. Unavailable inputs release their channel.")
            }
            Repeater {
                model: Joystick.inputs
                delegate: Row {
                    id: row
                    required property var modelData
                    required property int index
                    readonly property var rawValue: Joystick.raw[index]
                    spacing: 6
                    height: 28
                    Text {
                        width: 34
                        anchors.verticalCenter: parent.verticalCenter
                        text: "IN " + (row.index + 1)
                        color: Theme.textDim
                        font.family: Theme.fontUi
                        font.pixelSize: 11
                    }
                    CfgSelect {
                        width: 118
                        options: Joystick.sourceOptions
                        value: row.modelData.source
                        onPicked: (v) => Joystick.setInput(row.index, { source: v })
                    }
                    CfgSelect {
                        width: 82
                        options: page.channelOptions
                        value: String(row.modelData.channel)
                        onPicked: (v) => Joystick.setInput(row.index, { channel: parseInt(v) })
                    }
                    CfgCheck {
                        text: "INV"
                        anchors.verticalCenter: parent.verticalCenter
                        checked: row.modelData.inverted
                        onToggled: (c) => Joystick.setInput(row.index, { inverted: c })
                    }
                    CfgSlider {
                        width: 92
                        anchors.verticalCenter: parent.verticalCenter
                        from: 0; to: 0.9; stepSize: 0.01
                        value: row.modelData.deadzone
                        valueText: "DZ " + Math.round(value * 100) + "%"
                        onMoved: (v) => Joystick.setInput(row.index, { deadzone: v })
                    }
                    // -1..1 as a bar growing from the centre
                    Rectangle {
                        width: 90; height: 8
                        radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.bgTrack
                        border.color: Theme.borderInput
                        clip: true
                        Rectangle { x: parent.width / 2; width: 1; height: parent.height; color: Theme.textDim }
                        Rectangle {
                            readonly property real v: row.rawValue === null || row.rawValue === undefined ? 0 : row.rawValue
                            x: v >= 0 ? parent.width / 2 : parent.width / 2 * (1 + v)
                            width: Math.abs(v) * parent.width / 2
                            height: parent.height
                            color: Theme.accentBlue
                        }
                    }
                    Text {
                        width: 40
                        anchors.verticalCenter: parent.verticalCenter
                        horizontalAlignment: Text.AlignRight
                        text: row.rawValue === null || row.rawValue === undefined ? "--" : row.rawValue.toFixed(2)
                        color: Theme.textMain
                        font.family: Theme.fontData
                        font.pixelSize: 11
                    }
                }
            }
        }

        SetupPanel {
            title: "CHANNEL OUTPUT (PWM)"
            width: 450
            Grid {
                columns: 6
                spacing: 6
                Repeater {
                    model: 18
                    delegate: Rectangle {
                        required property int index
                        readonly property int pwm: Joystick.channels[index] || 0
                        width: 62; height: 40
                        radius: Theme.radiusSm
                        color: pwm ? Qt.rgba(Theme.accentBlue.r, Theme.accentBlue.g, Theme.accentBlue.b, 0.12) : Theme.bgRecessed
                        border.color: pwm ? Theme.accentBlue : Theme.borderSubtle
                        border.width: 1
                        Column {
                            anchors.centerIn: parent
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: "CH" + (index + 1); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 10; font.weight: Font.DemiBold }
                            Text { anchors.horizontalCenter: parent.horizontalCenter; text: pwm ? pwm : "--"; color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 12 }
                        }
                    }
                }
            }
        }

        SetupPanel {
            title: "RC SWITCH BUTTONS"
            width: 450
            CfgNote {
                text: qsTr("A press puts the RC channel at the chosen position, the next press at zero (0–100% = 1000–2000 PWM). Sent with the sticks while RC override is enabled, starting from zero. Two buttons on the same channel give it two positions.")
            }
            Repeater {
                model: Joystick.switches
                delegate: Column {
                    id: srow
                    required property var modelData
                    required property int index
                    readonly property bool on: Joystick.switchStates[index] === true
                    spacing: 4
                    Row {
                        spacing: 6
                        height: 30
                        Text { width: 30; anchors.verticalCenter: parent.verticalCenter; text: "SW " + (srow.index + 1); color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 11 }
                        CfgSelect {
                            width: 130
                            options: Joystick.buttonOptions
                            value: String(srow.modelData.button)
                            onPicked: (v) => Joystick.setSwitch(srow.index, { button: parseInt(v) })
                        }
                        CfgSelect {
                            width: 82
                            options: page.channelOptions
                            value: String(srow.modelData.channel)
                            onPicked: (v) => Joystick.setSwitch(srow.index, { channel: parseInt(v) })
                        }
                        CfgInput {
                            width: 52
                            numeric: true
                            text: String(srow.modelData.percent)
                            onCommitted: (t) => Joystick.setSwitch(srow.index, { percent: parseFloat(t) })
                        }
                        Text { width: 16; anchors.verticalCenter: parent.verticalCenter; text: "%"; color: Theme.textDim; font.family: Theme.fontUi; font.pixelSize: 11 }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            visible: srow.modelData.button >= 0 && srow.modelData.channel > 0 && !srow.modelData.conflict
                            text: Theme.tr(srow.on ? "ON" : "OFF")
                            color: srow.on ? Theme.accentGreen : Theme.textDim
                            font.family: Theme.fontData
                            font.pixelSize: 11
                        }
                    }
                    CfgNote {
                        width: 410
                        visible: srow.modelData.conflict
                        color: Theme.accentOrange
                        text: qsTr("This channel is already driven by RC INPUT MAPPING: the button is ignored.")
                    }
                }
            }
        }

        SetupPanel {
            title: "FPV LOOK BUTTONS"
            CfgNote {
                text: qsTr("Hold to look around, release to return to center, like the arrow keys. Active in the Flight Data first-person view, also with RC override disabled.")
            }
            Repeater {
                model: ["up", "down", "left", "right"]
                delegate: CfgRow {
                    required property string modelData
                    label: modelData.toUpperCase()
                    CfgSelect {
                        width: 140
                        options: Joystick.buttonOptions
                        value: String(Joystick.view[modelData])
                        onPicked: (v) => Joystick.setViewButton(modelData, parseInt(v))
                    }
                }
            }
            CfgRow {
                label: "PRESSED BUTTONS"
                Text { text: Joystick.pressed + qsTr("  (numbers match the selectors)"); color: Theme.textMain; font.family: Theme.fontData; font.pixelSize: 11 }
            }
        }
    }
}
