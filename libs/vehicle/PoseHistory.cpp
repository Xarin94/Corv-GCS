#include "vehicle/PoseHistory.h"

#include "core/Geo.h"
#include "vehicle/VehicleState.h"

#include <algorithm>

namespace corv {

namespace {

template <typename D>
void trim(D &d)
{
    while (d.size() > 2 && d.back().t - d.front().t > PoseHistory::kKeepMs) d.pop_front();
}

/// The two samples around t and the weight of the second; one alone at the ends.
template <typename D>
bool bracket(const D &d, std::int64_t t, std::size_t &i0, std::size_t &i1, double &w)
{
    if (d.empty() || t > d.back().t + PoseHistory::kMaxAheadMs) return false;
    if (t <= d.front().t) {
        i0 = i1 = 0;
        w = 0;
        return true;
    }
    if (t >= d.back().t) {
        i0 = i1 = d.size() - 1;
        w = 0;
        return true;
    }
    const auto it = std::lower_bound(d.begin(), d.end(), t, [](const auto &s, std::int64_t v) { return s.t < v; });
    i1 = std::size_t(it - d.begin());
    i0 = i1 - 1;
    const double span = double(d[i1].t - d[i0].t);
    w = span > 0 ? double(t - d[i0].t) / span : 1.0;
    return true;
}

double lerpAngle(double a, double b, double w) { return wrapPi(a + wrapPi(b - a) * w); }

} // namespace

void PoseHistory::addAttitude(std::int64_t t, double roll, double pitch, double yaw)
{
    QMutexLocker l(&m_lock);
    if (!m_att.empty() && t < m_att.back().t) m_att.clear();   // the clock went back (a replay restarted)
    if (!m_att.empty() && t == m_att.back().t) m_att.back() = {t, roll, pitch, yaw};
    else m_att.push_back({t, roll, pitch, yaw});
    trim(m_att);
}

void PoseHistory::addPosition(std::int64_t t, double lat, double lon, double alt)
{
    QMutexLocker l(&m_lock);
    if (!m_pos.empty() && t < m_pos.back().t) m_pos.clear();
    if (!m_pos.empty() && t == m_pos.back().t) m_pos.back() = {t, lat, lon, alt};
    else m_pos.push_back({t, lat, lon, alt});
    trim(m_pos);
}

void PoseHistory::addGimbal(std::int64_t t, double roll, double pitch, double yaw)
{
    QMutexLocker l(&m_lock);
    if (!m_gimbal.empty() && t < m_gimbal.back().t) m_gimbal.clear();
    if (!m_gimbal.empty() && t == m_gimbal.back().t) m_gimbal.back() = {t, roll, pitch, yaw};
    else m_gimbal.push_back({t, roll, pitch, yaw});
    trim(m_gimbal);
}

void PoseHistory::add(const VehicleState &s, std::int64_t now)
{
    const std::int64_t ta = s.attTime > 0 ? s.attTime : now, tp = s.posTime > 0 ? s.posTime : now;
    bool att = false, pos = false, gimbal = false;
    {
        QMutexLocker l(&m_lock);
        att = m_att.empty() || ta != m_att.back().t;
        pos = m_pos.empty() || tp != m_pos.back().t;
        gimbal = s.gimbal.time && (m_gimbal.empty() || s.gimbal.time != m_gimbal.back().t);
    }
    if (att) addAttitude(ta, s.roll, s.pitch, s.yaw);
    if (pos) addPosition(tp, s.lat, s.lon, s.rawAlt + s.offsetAlt);
    if (gimbal) addGimbal(s.gimbal.time, s.gimbal.roll, s.gimbal.pitch, s.gimbal.yaw);
}

void PoseHistory::clear()
{
    QMutexLocker l(&m_lock);
    m_att.clear();
    m_pos.clear();
    m_gimbal.clear();
}

std::optional<PoseHistory::Pose> PoseHistory::at(std::int64_t t) const
{
    QMutexLocker l(&m_lock);
    std::size_t a0, a1, p0, p1;
    double wa, wp;
    if (!bracket(m_att, t, a0, a1, wa) || !bracket(m_pos, t, p0, p1, wp)) return std::nullopt;
    const Att &A = m_att[a0], &B = m_att[a1];
    const Pos &P = m_pos[p0], &Q = m_pos[p1];
    Pose r;
    r.roll = lerpAngle(A.roll, B.roll, wa);
    r.pitch = A.pitch + (B.pitch - A.pitch) * wa;
    r.yaw = lerpAngle(A.yaw, B.yaw, wa);
    r.lat = P.lat + (Q.lat - P.lat) * wp;
    r.lon = P.lon + (Q.lon - P.lon) * wp;
    r.alt = P.alt + (Q.alt - P.alt) * wp;
    r.attMs = B.t;
    r.posMs = Q.t;
    std::size_t g0, g1;
    double wg;
    if (bracket(m_gimbal, t, g0, g1, wg)) {
        const Att &E = m_gimbal[g0], &F = m_gimbal[g1];
        r.hasGimbal = true;
        r.gimbalRoll = lerpAngle(E.roll, F.roll, wg);
        r.gimbalPitch = E.pitch + (F.pitch - E.pitch) * wg;
        r.gimbalYaw = lerpAngle(E.yaw, F.yaw, wg);
    }
    return r;
}

std::optional<PoseHistory::Pose> PoseHistory::latest() const
{
    std::int64_t t = 0;
    {
        QMutexLocker l(&m_lock);
        if (m_att.empty() || m_pos.empty()) return std::nullopt;
        t = std::max(m_att.back().t, m_pos.back().t);
    }
    return at(t);
}

void PoseHistory::rates(std::int64_t now, double &attHz, double &posHz) const
{
    QMutexLocker l(&m_lock);
    auto count = [now](const auto &d) {
        int n = 0;
        for (auto it = d.rbegin(); it != d.rend() && it->t > now - 2000; ++it)
            if (it->t <= now) ++n;
        return n / 2.0;
    };
    attHz = count(m_att);
    posHz = count(m_pos);
}

} // namespace corv
