#include "vehicle/Ecosystem.h"

#include "link/LinkTypes.h"
#include "link/dji/DjiAircraft.h"
#include "link/dji/DjiNames.h"
#include "vehicle/VehicleState.h"

namespace corv {

namespace {

const Ecosystem kAutopilot;

const Ecosystem kMsp = [] {
    Ecosystem e;
    e.id = Ecosystem::Id::Msp;
    return e;
}();

const Ecosystem kDji = [] {
    Ecosystem e;
    e.id = Ecosystem::Id::Dji;
    e.receiveOnly = true;
    e.refusal = "DJI link is receive-only: fly it from the DJI controller";
    e.heightFromTakeoff = true;
    e.smoothedVibration = true;
    e.rangeOverMaxIsNothing = true;
    e.zoomInTimes = true;
    e.signalInPercent = true;
    e.powerGauge = true;
    e.cameraHfovDeg = dji::wideHfovDeg();
    return e;
}();

} // namespace

const Ecosystem &ecosystemOf(std::uint32_t customMode, const QString &connectionType)
{
    if (dji::isDjiMode(customMode)) return kDji;
    switch (linktype::protocolOf(connectionType)) {
    case linktype::Protocol::Dji: return kDji;
    case linktype::Protocol::Msp: return kMsp;
    default: return kAutopilot;
    }
}

const Ecosystem &ecosystemOf(const VehicleState &s) { return ecosystemOf(s.customMode, s.connectionType); }

} // namespace corv
