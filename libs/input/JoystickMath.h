// JoystickMath.h - the mapping of JoystickManager.js: an input (an axis, or an
// analog button) to an RC channel, with inversion, deadzone, expo and the PWM
// range 1000-2000 around 1500; the switch buttons; the persisted configuration
// ('datad-joystick-config', the Electron key). No device, no Qt GUI: tested on
// its own.
#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

namespace corv::joystick {

constexpr int kMinInputs = 8;      // input rows always shown
constexpr int kChannels = 18;      // RC_CHANNELS_OVERRIDE
constexpr int kRelease = 0;        // 0: the channel goes back to the RC receiver
constexpr int kSwitches = 4;       // buttons that work as a two-position switch

struct AxisConfig {
    enum class Source { Axis, Button, None };
    Source source = Source::Axis;
    int sourceIndex = 0;
    int channel = 0;          // 1..18, 0 unmapped
    bool inverted = false;
    double deadzone = 0.05;   // 0..0.9
    double expo = 0;          // 0..1
};

/// A button as a switch on an RC channel: a press puts the channel at `percent`,
/// the next one at zero (1000).
struct SwitchConfig {
    int button = -1;          // -1 unmapped
    int channel = 0;          // 1..18, 0 unmapped
    double percent = 100;     // 0..100 % = 1000..2000 PWM
};
using SwitchMap = std::array<SwitchConfig, kSwitches>;
using SwitchStates = std::array<bool, kSwitches>;

/// Defaults of input `index`: roll, pitch, yaw, throttle on CH1, CH2, CH4, CH3, then unmapped.
AxisConfig defaultAxis(int index);
/// A persisted entry, cleaned as normalizeAxis(): bad values fall back to the defaults.
AxisConfig axisFromJson(const QJsonValue &v, int index);
QJsonObject toJson(const AxisConfig &a);
SwitchConfig switchFromJson(const QJsonValue &v);
QJsonObject toJson(const SwitchConfig &s);
QString sourceKey(const AxisConfig &a);   // "axis:0", "button:3", "none:0"

double applyDeadzone(double value, double deadzone);
double applyExpo(double value, double expo);
int axisToPwm(double value);
/// The input's value -1..1 from the device state; nothing when the source is unavailable.
/// A button reads -1 released, +1 pressed (analog in between).
std::optional<double> readSource(const AxisConfig &a, const std::vector<double> &axes, const std::vector<double> &buttons);
/// The PWM the channel gets, or nothing when the input is unmapped or unavailable.
std::optional<int> channelPwm(const AxisConfig &a, std::optional<double> raw);
/// The position of a switch that is on: 0..100 % = 1000..2000 PWM.
int switchPwm(const SwitchConfig &s);
/// A press of switch `index`: on, or back to zero. Switches on the same channel (two
/// positions of the flaps) are exclusive: the last one pressed holds it.
void pressSwitch(const SwitchMap &map, SwitchStates &on, int index);
/// An input row drives this channel: a switch on it is ignored, so that it never holds a stick.
bool channelMapped(const std::vector<AxisConfig> &axes, int channel);
/// The switches written into the channels of the override: their position when on, 1000 when
/// off. One whose button the device does not have leaves its channel released.
void applySwitches(const SwitchMap &map, const SwitchStates &on, const std::vector<AxisConfig> &axes, int buttons,
                   std::array<uint16_t, kChannels> &channels);

} // namespace corv::joystick
