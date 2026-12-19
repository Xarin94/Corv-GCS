// ContactTracker.h - people and vehicles on the ground, kept from one analysis of the
// picture to the next (after targets.py of pi-uavrecon).
//
// A fix joins the contact of its kind that is nearest to where it was expected, within a
// gate; else it is a new contact, shown once it has been seen kConfirmHits times: what the
// network sees once is often not there. Each contact has a constant-velocity Kalman filter
// on the local north-east plane: it gives the speed over the ground, and where to look for the
// contact in the next picture. A faint sight (under kSureConf) there keeps a contact it fits,
// and never makes one. The attitude error moves every fix of a pass the same way: it is in
// errorM, not in noiseM, the noise of the filter. Pure: no Qt GUI, no threads.
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace corv {

struct ContactFix {
    double lat = 0, lon = 0, alt = 0;   // the ground under the object, m AMSL
    double errorM = 0;                  // radius
    bool person = false;                // else a vehicle
    double conf = 0;
    double noiseM = 0;                  // what changes from a picture to the next; 0: from errorM
};

struct Contact {
    int id = 0;                         // counted apart for people and vehicles
    bool person = false;
    double lat = 0, lon = 0, alt = 0;
    double vn = 0, ve = 0;              // m/s, 0 while it is not told from standing still
    double errorM = 0;
    double conf = 0;                    // the best so far
    std::int64_t firstMs = 0, seenMs = 0;
    int hits = 0;
};

class ContactTracker
{
public:
    static constexpr int kConfirmHits = 3;
    static constexpr double kSureConf = 0.35;
    static constexpr double kFaintConf = 0.15;           // what is worth giving to update()
    static constexpr std::int64_t kTentativeMs = 1500;   // without another sight
    static constexpr std::int64_t kKeepMs = 120000;      // on the map after the last sight
    static constexpr std::int64_t kLiveMs = 2000;        // in sight now
    static constexpr std::size_t kMax = 200;

    /// All the fixes of the picture taken at t (wall clock, ms).
    void update(std::int64_t t, const std::vector<ContactFix> &fixes);
    /// The confirmed ones, where they were last known to be.
    std::vector<Contact> contacts() const;
    void clear() { m_tracks.clear(); }

private:
    struct Track {
        Contact c;                      // id 0 until confirmed
        double lat0 = 0, lon0 = 0;      // of the plane
        double n = 0, e = 0, vn = 0, ve = 0;
        double ppp = 0, ppv = 0, pvv = 0;   // covariance, the same on both axes
        std::int64_t t = 0;
    };
    static void predict(Track &k, std::int64_t t);
    static void refresh(Track &k);

    std::vector<Track> m_tracks;
    int m_people = 0, m_vehicles = 0;
};

} // namespace corv
