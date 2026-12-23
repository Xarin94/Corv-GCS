#include "detect/ScreenGraphics.h"

#include <algorithm>
#include <cmath>

namespace corv {

namespace {
/// Away from the edges of the picture, where no control is
bool inTheMiddle(const ScreenGraphics::Box &b)
{
    const double u = (b.x1 + b.x2) / 2, v = (b.y1 + b.y2) / 2;
    return u > 0.12 && u < 0.86 && v > 0.12 && v < 0.86;
}
} // namespace

bool ScreenGraphics::see(std::int64_t t, const Box &b, double aspect, const Ground &ground, const Project &project)
{
    if (inTheMiddle(b) || aspect <= 0) return false;
    // Forgotten: not seen again, or a replay that started over
    std::erase_if(m_marks, [t](const Mark &m) { return t < m.seenMs - 5000 || t - m.seenMs > (m.drawn ? kRememberMs : kWindowMs); });

    // Figures change: their box keeps its middle height and one of its ends
    const auto same = [&](const Mark &m) {
        const double top = std::abs(m.box.y1 - b.y1) / aspect, bottom = std::abs(m.box.y2 - b.y2) / aspect;
        const double left = std::abs(m.box.x1 - b.x1), right = std::abs(m.box.x2 - b.x2);
        return std::max(top, bottom) <= kSame && std::min(left, right) <= kSame && std::max(left, right) <= 4 * kSame;
    };
    const auto it = std::find_if(m_marks.begin(), m_marks.end(), same);
    if (it == m_marks.end()) {
        m_marks.push_back({b, ground, t, t, 1, false});
        return false;
    }
    Mark &m = *it;
    m.seenMs = t;
    ++m.sights;
    if (m.drawn) return true;
    if (t - m.firstMs > kWindowMs) {
        m.ground = ground;
        m.firstMs = t;
        m.sights = 1;
        return false;
    }
    const auto now = project(m.ground);   // behind the camera by now: it went by too
    const double moved = now ? std::hypot(now->first - (b.x1 + b.x2) / 2, (now->second - b.y2) / aspect) : 1;
    m.drawn = m.sights >= kSights && moved > std::max(kMoved, 2 * std::max(b.x2 - b.x1, (b.y2 - b.y1) / aspect));
    return m.drawn;
}

} // namespace corv
