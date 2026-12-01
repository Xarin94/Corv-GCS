// HudPaint.h - shared palette, contrast shadow, arcs, typography and NACA foil
// geometry for the EIS schematics (ROTOR LOAD, SAIL · RUDDER, FLAPS).
#pragma once

#include <QColor>
#include <QFont>
#include <QPainterPath>
#include <QRectF>
#include <algorithm>
#include <cmath>

namespace corv::hudpaint {

inline const QColor kIdle{0x4C, 0x9A, 0xFF};   // Aerospace blue: idle / retracted
inline const QColor kGreen{0x22, 0xC5, 0x5E};  // Nominal emerald
inline const QColor kOrange{0xF5, 0x9E, 0x0B}; // Caution amber
inline const QColor kRed{0xEF, 0x44, 0x44};    // Limit crimson
inline const QColor kNoData{0x5E, 0x67, 0x78};
inline const QColor kScale{226, 232, 240, int(0.24 * 255 + 0.5)};
inline const QColor kTick{226, 232, 240, int(0.72 * 255 + 0.5)};
inline const QColor kText{241, 245, 249, int(0.92 * 255 + 0.5)};
inline const QColor kTravel{76, 154, 255, int(0.55 * 255 + 0.5)};
inline const QColor kFoilFill{34, 197, 94, int(0.28 * 255 + 0.5)};

constexpr double kShadowAlpha = 0.75;
constexpr double kShadowOffset = 0.8;
constexpr double kShadowSpread = 1.0;

inline QColor ink(const QColor &c, bool shadow)
{
    if (!shadow) return c;
    return QColor(0, 0, 0, int(std::lround(255 * kShadowAlpha * c.alphaF())));
}

inline QPainterPath arcPath(double cx, double cy, double r, double startDeg, double endDeg)
{
    const QRectF rect(cx - r, cy - r, 2 * r, 2 * r);
    QPainterPath path;
    path.arcMoveTo(rect, -startDeg);
    path.arcTo(rect, -startDeg, -(endDeg - startDeg));
    return path;
}

inline QFont uiFont(double px)
{
    QFont f(QStringLiteral("Space Grotesk"));
    f.setPixelSize(std::max(1, int(std::lround(px))));
    f.setWeight(QFont::Medium);
    return f;
}

inline double nacaHalfThickness(double x, double t)
{
    return 5 * t * (0.2969 * std::sqrt(x) - 0.1260 * x - 0.3516 * x * x + 0.2843 * x * x * x - 0.1036 * x * x * x * x);
}

} // namespace corv::hudpaint
