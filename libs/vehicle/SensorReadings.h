// SensorReadings.h - what the vehicle's sensors read, from every MAVLink message that
// carries it, as the cards of the SENSORS bar.
//
// The last message of each kind and instance is kept as it came and read when the
// cards are asked for. A card takes its rows from whichever messages the vehicle sends:
// the units of SCALED_IMU and of HIGHRES_IMU, the pressure of SCALED_PRESSURE and of
// HIGHRES_IMU... A card with nothing to say is left out. Values that nobody knows
// beforehand (NAMED_VALUE_FLOAT, NAMED_VALUE_INT, DEBUG_VECT) go in the last card
// under their own names.
//
// Times are passed in (monoMs() in the app). No Qt Quick; GUI thread.
#pragma once

#include "link/Mavlink.h"

#include <QList>
#include <QMap>
#include <QString>
#include <optional>
#include <utility>

namespace corv {

class SensorReadings
{
public:
    static constexpr double kStaleMs = 5000;

    struct Row {
        QString name, value, unit;
        QString status;   // "", "warning" or "critical"
    };
    struct Card {
        QString title, note;
        QList<Row> rows;
        QString figureName;             // the one drawn over the last minute
        std::optional<double> figure;
    };
    struct Options {
        bool hold = false;   // a replay, which can be paused: nothing gets old
        bool smoothed = false;   // readings the vehicle has smoothed, or the GCS worked out (Ecosystem::smoothedVibration)
    };

    /// The messages read here.
    static const QList<uint32_t> &messages();

    void ingest(const mavlink_message_t &msg, double now);
    void reset() { m_last.clear(); }
    /// Whether a message of that kind came lately.
    bool heard(uint32_t msgid, double now) const;
    QList<Card> cards(double now, Options opt) const;

private:
    struct Stored {
        mavlink_message_t msg;
        double time;
    };
    struct View;   // the messages not too old, decoded

    QMap<std::pair<uint32_t, QString>, Stored> m_last;   // by kind and instance
};

} // namespace corv
