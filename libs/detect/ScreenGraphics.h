// ScreenGraphics.h - what is drawn on the picture, told from what is on the ground.
//
// The picture can be the screen of a controller (DJI Fly), with its figures and buttons on it, and
// a network trained on pictures from drones takes white figures for cars. A box that stays on the
// same pixels while the ground under it goes by is drawn there. Only near the edges, where the
// controls are: a car the camera follows stays in place too, in the middle. Pure: no Qt, no threads.
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace corv {

class ScreenGraphics
{
public:
    static constexpr double kSame = 0.0025;                 // of the picture's width: the same place
    static constexpr double kMoved = 0.04;                  // of the width: the ground went by
    static constexpr int kSights = 3;
    static constexpr std::int64_t kWindowMs = 10000;        // in so long: a position that drifts is not a movement
    static constexpr std::int64_t kRememberMs = 600000;     // still drawn there when the vehicle stands still

    struct Box { double x1, y1, x2, y2; };                  // 0..1 of the picture
    struct Ground { double lat, lon, alt; };                // under the foot of the box
    /// Where a place is in the picture of now, 0..1 from the top left
    using Project = std::function<std::optional<std::pair<double, double>>(const Ground &)>;

    /// A box of the picture taken at t (ms), aspect its width / height. True: it is drawn there.
    bool see(std::int64_t t, const Box &box, double aspect, const Ground &ground, const Project &project);
    void clear() { m_marks.clear(); }

private:
    struct Mark {
        Box box;
        Ground ground;                      // of the first sight of the window
        std::int64_t firstMs = 0, seenMs = 0;
        int sights = 0;
        bool drawn = false;
    };
    std::vector<Mark> m_marks;
};

} // namespace corv
