#include "ui/AltReference.h"

#include "core/Clock.h"
#include "core/DebugLog.h"
#include "core/Settings.h"
#include "link/Mavlink.h"
#include "terrain/Hgt.h"
#include "vehicle/CommandSender.h"
#include "vehicle/ParamStore.h"
#include "vehicle/VehicleHub.h"

#include <cmath>

using namespace Qt::StringLiterals;

namespace corv {

namespace {
std::optional<double> shiftOf(const VehicleState &s, altref::Mode mode, bool onEllipsoid)
{
    const auto ground = mode == altref::Terrain && !s.relativeMode ? HgtStore::instance().elevation(s.lat, s.lon) : std::nullopt;
    return altref::shift(s, mode, onEllipsoid, ground);
}
} // namespace

AltReference *AltReference::s_instance = nullptr;

AltReference::AltReference(VehicleHub *hub, CommandSender *cmd, QObject *parent) : QObject(parent), m_hub(hub), m_cmd(cmd)
{
    s_instance = this;
    const int saved = Settings::instance().value(u"alt-reference"_s, u"0"_s).toString().toInt();
    if (saved > 0 && saved < altref::Count) m_chosen = altref::Mode(saved);
    m_timer.setInterval(200);
    connect(&m_timer, &QTimer::timeout, this, &AltReference::update);
    m_timer.start();
    update();
}

QString AltReference::name() const
{
    switch (m_mode) {
    case altref::Ellipsoid: return u"HAE · ELLIPSOID"_s;
    case altref::Home: return u"REL · HOME"_s;
    case altref::Terrain: return u"AGL · TERRAIN"_s;
    default: return u"MSL · GEOID"_s;
    }
}

void AltReference::setChosen(int mode)
{
    if (mode < 0 || mode >= altref::Count || mode == m_chosen) return;
    m_chosen = altref::Mode(mode);
    Settings::instance().setValue(u"alt-reference"_s, QString::number(mode));
    update();
    emit changed();
}

void AltReference::next()
{
    const auto s = m_hub->snapshot();
    // From the one on the screen: the button says it, a click has to change it
    for (int k = 1; k <= altref::Count; ++k) {
        const auto m = altref::Mode((m_mode + k) % altref::Count);
        if (!shiftOf(*s, m, m_onEllipsoid)) continue;
        setChosen(m);
        return;
    }
}

void AltReference::readOption(const VehicleState &s)
{
    if (s.systemId != m_sysId) {
        m_sysId = s.systemId;
        m_asks = 0;
        m_askedAt = 0;
    }
    bool on = false;
    if (s.connected && !s.isDemo() && s.autopilotType == MAV_AUTOPILOT_ARDUPILOTMEGA && ParamStore::s_instance) {
        constexpr int kEllipsoidHeight = 1 << 4;
        if (const ParamValue *p = ParamStore::s_instance->find(u"GPS_DRV_OPTIONS"_s)) {
            on = int(p->value) & kEllipsoidHeight;
        } else if (s.gpsFix >= 3 && m_asks < 3 && wallMs() - m_askedAt > 5000) {
            m_askedAt = wallMs();
            ++m_asks;
            m_cmd->requestParameter(u"GPS_DRV_OPTIONS"_s);
        }
    }
    if (on == m_onEllipsoid) return;
    m_onEllipsoid = on;
    if (on) {
        LOG_W("altitude") << "the vehicle flies on ellipsoid heights (GPS_DRV_OPTIONS bit 4)";
        emit hudMessage(u"ELLIPSOID HEIGHTS on the vehicle (GPS_DRV_OPTIONS): terrain, zones and AMSL missions expect MSL"_s, u"warning"_s);
    }
    emit changed();
}

void AltReference::update()
{
    const auto s = m_hub->snapshot();
    readOption(*s);
    const std::optional<double> d = shiftOf(*s, m_chosen, m_onEllipsoid);
    const altref::Mode mode = d ? m_chosen : altref::Msl;
    const double value = altref::msl(*s, m_onEllipsoid) + d.value_or(0);

    bool own = false;
    const double n = altref::separation(*s, &own);
    QString tip = u"What the altitude is measured from; click for the next: sea level (MSL), WGS84 ellipsoid (HAE), home (REL), terrain (AGL)."_s;
    if (s->relativeMode) tip = u"No absolute position: heights are from the start"_s;
    else if (std::isfinite(n) && (s->hasPosition || s->isDemo()))
        tip += u"\nHAE = MSL %1 %2 m here (%3)"_s.arg(n < 0 ? u"−"_s : u"+"_s).arg(std::abs(n), 0, 'f', 1).arg(own ? u"GPS receiver"_s : u"EGM96"_s);

    if (mode != m_mode || tip != m_tip) {
        m_mode = mode;
        m_tip = tip;
        emit changed();
    }
    if (value != m_value) {
        m_value = value;
        emit valueChanged();
    }
}

} // namespace corv
