// Ecosystem.h - what a vehicle of each family does and tells, as one table.
//
// A DJI aircraft takes no command, smooths its accelerometers and gives an altitude that
// can be tens of metres off; an INAV board has its own modes; an autopilot that speaks
// MAVLink has none of this. The program asks ecosystemOf(state) for what it needs
// to know and never for who made the vehicle: a new family is a row here, beside its
// protocol (link/ProtocolSession.h), its link types (link/LinkTypes.cpp) and its entry in
// SYS CONFIG -> FLIGHT STACK (mission/Platforms.cpp).
//
// This is about the vehicle on the link or in the recording on screen, told from its own
// messages; the flight stack of Platforms is what the operator has picked.
#pragma once

#include <QString>
#include <cstdint>

namespace corv {

struct VehicleState;

struct Ecosystem {
    enum class Id { Autopilot, Msp, Dji };
    Id id = Id::Autopilot;

    /// It can only be listened to; `refusal` is what to answer to a command for it.
    bool receiveOnly = false;
    const char *refusal = "";

    /// Its altitude above the sea is not to be trusted, its height above the take-off point is:
    /// that point stands on the elevation data (StateMapper::heightOnElevation).
    bool heightFromTakeoff = false;
    /// It smooths its accelerometers before sending them: the usual vibration limits mean nothing.
    bool smoothedVibration = false;
    /// A distance over the sensor's maximum means that nothing is there.
    bool rangeOverMaxIsNothing = false;
    /// CAMERA_SETTINGS has the zoom in times, not in percent.
    bool zoomInTimes = false;
    /// Its radio tells the quality of the signal in percent: RADIO_STATUS is not in steps of dB.
    bool signalInPercent = false;
    /// The electric power stands in for the motors while nothing tells their speed.
    bool powerGauge = false;
    /// Horizontal angle of view of its camera while it does not say it, deg; 0: not known.
    double cameraHfovDeg = 0;
};

/// `customMode` tells it in a recording, where there is no link; `connectionType` before the first heartbeat.
const Ecosystem &ecosystemOf(std::uint32_t customMode, const QString &connectionType);
const Ecosystem &ecosystemOf(const VehicleState &s);

} // namespace corv
