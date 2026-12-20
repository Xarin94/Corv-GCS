#include "detect/ContactTracker.h"

#include "core/Geo.h"

#include <algorithm>
#include <cmath>

namespace corv {

namespace {
constexpr double kGatePerson = 12, kGateVehicle = 25, kGateMax = 60;   // m
constexpr double kAccelPerson = 0.3, kAccelVehicle = 1.5;              // m/s^2
constexpr double kSpeedPerson = 2.0, kSpeedVehicle = 8.0;              // of a new one, m/s
constexpr double kMaxStepS = 3;                                        // a lost one is not followed blindly
constexpr double kConfAlpha = 0.35;                                    // EMA weight for new frame confidence
constexpr double kMissConfDecay = 0.85;                                // confidence decay per in-view miss

double gateOf(bool person) { return person ? kGatePerson : kGateVehicle; }
/// Without a figure, a part of the whole error, which is mostly a bias
double noiseOf(const ContactFix &f) { return std::clamp(f.noiseM > 0 ? f.noiseM : 0.2 * f.errorM, 0.3, 15.0); }
double mPerLon(double lat) { return kMetersPerDegLat * std::cos(lat * kDeg); }
} // namespace

void ContactTracker::predict(Track &k, std::int64_t t)
{
    const double dt = std::clamp(double(t - k.t) / 1000, 0.0, kMaxStepS);
    const double q = std::pow(k.c.person ? kAccelPerson : kAccelVehicle, 2);
    k.n += k.vn * dt;
    k.e += k.ve * dt;
    k.ppp += 2 * dt * k.ppv + dt * dt * k.pvv + q * dt * dt * dt / 3;
    k.ppv += dt * k.pvv + q * dt * dt / 2;
    k.pvv += q * dt;
    k.t = std::max(k.t, t);
}

void ContactTracker::refresh(Track &k)
{
    k.c.lat = k.lat0 + k.n / kMetersPerDegLat;
    k.c.lon = k.lon0 + k.e / mPerLon(k.lat0);
    const bool moving = std::hypot(k.vn, k.ve) > std::max(k.c.person ? 0.7 : 1.5, (k.c.person ? 2.0 : 3.0) * std::sqrt(k.pvv));
    k.c.vn = moving ? k.vn : 0;
    k.c.ve = moving ? k.ve : 0;
}

void ContactTracker::update(std::int64_t t, const std::vector<ContactFix> &fixes, const std::function<bool(const Contact &)> &inView)
{
    // The clock went back: a replay started again
    if (std::any_of(m_tracks.begin(), m_tracks.end(), [t](const Track &k) { return t < k.t - 5000; })) m_tracks.clear();

    struct Pair {
        double d;
        std::size_t track, fix;
    };
    std::vector<Pair> pairs;
    std::vector<Track> ahead = m_tracks;
    for (std::size_t i = 0; i < ahead.size(); ++i) {
        Track &k = ahead[i];
        predict(k, t);
        for (std::size_t j = 0; j < fixes.size(); ++j) {
            const ContactFix &f = fixes[j];
            if (f.person != k.c.person) continue;
            const double d = std::hypot((f.lat - k.lat0) * kMetersPerDegLat - k.n, (f.lon - k.lon0) * mPerLon(k.lat0) - k.e);
            const double r = noiseOf(f), spread = 3 * std::sqrt(k.ppp + r * r);
            // A faint sight has to be where the filter expects the contact
            const double gate = !f.sure ? std::min(spread, gateOf(f.person)) : std::min(kGateMax, std::max(gateOf(f.person), spread));
            if (d <= gate) pairs.push_back({d + (f.sure ? 0 : kGateMax), i, j});   // the sure ones choose first
        }
    }
    std::sort(pairs.begin(), pairs.end(), [](const Pair &a, const Pair &b) { return a.d < b.d; });
    std::vector<char> tracked(m_tracks.size(), 0), used(fixes.size(), 0);
    for (const Pair &p : pairs) {
        if (tracked[p.track] || used[p.fix]) continue;
        tracked[p.track] = used[p.fix] = 1;
        const ContactFix &f = fixes[p.fix];
        Track k = ahead[p.track];
        const double r = noiseOf(f), s = k.ppp + r * r, kp = k.ppp / s, kv = k.ppv / s;
        const double dn = (f.lat - k.lat0) * kMetersPerDegLat - k.n, de = (f.lon - k.lon0) * mPerLon(k.lat0) - k.e;
        k.n += kp * dn;
        k.e += kp * de;
        k.vn += kv * dn;
        k.ve += kv * de;
        k.pvv -= kv * k.ppv;
        k.ppv *= 1 - kp;
        k.ppp *= 1 - kp;
        k.c.alt = f.alt;
        k.c.errorM = f.errorM;
        k.c.conf = (1.0 - kConfAlpha) * k.c.conf + kConfAlpha * f.conf;
        k.confSum += f.conf;
        k.c.seenMs = t;
        ++k.c.hits;
        ++k.looks;
        k.missed = 0;
        k.sure += f.sure;
        if (!k.c.id && k.c.hits >= kConfirmHits && k.sure >= kSureHits
            && k.confSum >= kConfirmEvidence && k.c.conf >= kMinShowConf
            && k.c.hits >= kConfirmShare * k.looks)
            k.c.id = k.c.person ? ++m_people : ++m_vehicles;
        refresh(k);
        m_tracks[p.track] = k;
    }
    for (std::size_t j = 0; j < fixes.size(); ++j) {
        if (used[j] || !fixes[j].sure) continue;
        const ContactFix &f = fixes[j];
        Track k;
        k.c.person = f.person;
        k.c.alt = f.alt;
        k.c.errorM = f.errorM;
        k.c.conf = f.conf;
        k.confSum = f.conf;
        k.c.firstMs = k.c.seenMs = k.t = t;
        k.c.hits = k.sure = k.looks = 1;
        k.lat0 = f.lat;
        k.lon0 = f.lon;
        k.ppp = std::pow(noiseOf(f), 2);
        k.pvv = std::pow(f.person ? kSpeedPerson : kSpeedVehicle, 2);
        refresh(k);
        m_tracks.push_back(k);
    }

    if (inView) {
        for (std::size_t i = 0; i < tracked.size(); ++i) {
            if (tracked[i] || !inView(m_tracks[i].c)) continue;
            ++m_tracks[i].looks;
            ++m_tracks[i].missed;
            m_tracks[i].c.conf *= kMissConfDecay;
        }
    }

    // Gone: looked for in vain, a glimpse that did not come back, one lost long ago, and one lost where another of
    // its kind is now in sight (the same object, found again a little off)
    const auto gone = [&](const Track &k) {
        const std::int64_t age = t - k.c.seenMs;
        if (k.missed >= kMissed || (k.looks >= 8 && k.c.hits < kShare * k.looks)) return true;
        if (k.c.id && k.c.conf < kMinKeepConf) return true;
        if (age > (k.c.id ? kKeepMs : kTentativeMs)) return true;
        if (age <= kLiveMs) return false;
        return std::any_of(m_tracks.begin(), m_tracks.end(), [&](const Track &o) {
            return o.c.id && o.c.person == k.c.person && o.c.seenMs == t
                && std::hypot((o.c.lat - k.c.lat) * kMetersPerDegLat, (o.c.lon - k.c.lon) * mPerLon(k.c.lat)) < gateOf(k.c.person) / 2;
        });
    };
    std::vector<Track> left;
    for (const Track &k : m_tracks)
        if (!gone(k)) left.push_back(k);
    if (left.size() > kMax) {
        std::stable_sort(left.begin(), left.end(), [](const Track &a, const Track &b) { return a.c.seenMs > b.c.seenMs; });
        left.resize(kMax);
    }
    m_tracks = std::move(left);
}

std::vector<Contact> ContactTracker::contacts() const
{
    std::vector<Contact> out;
    for (const Track &k : m_tracks)
        if (k.c.id) out.push_back(k.c);
    return out;
}

} // namespace corv
