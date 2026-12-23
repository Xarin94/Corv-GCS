#include "link/dji/DjiAircraft.h"

#include <algorithm>
#include <cmath>

using namespace Qt::StringLiterals;

namespace corv::dji {

const QList<Aircraft> &aircraft()
{
    static const QList<Aircraft> rows = {
        {58, "Mavic Air 2", {}},
        {63, "Mini 2", {}},
        {66, "Air 2S", {}},
        {68, "Mavic 3", {}},
        {73, "Mini 3 Pro", {}},
        {75, "Avata", {}},
        {84, "Mavic 3 Pro", {}},
        {86, "Mavic 3 Classic", {}},
        {87, "Mini 3", {}},
        {90, "Air 3", {}},
        {93, "Mini 4 Pro", {}},
        {94, "Avata 2", {}},
        {102, "Flip", {}},
        {104, "Neo", {}},
        // DJI's data sheet, and the sensor as 02:8A gives it: the long camera is of 70 mm, counted as 72 (3x)
        {105, "Air 3S", GimbalTravel{-90, 60, -50, 50, -27, 27}, 70, 72},
        {108, "Mavic 4 Pro", {}},
        {112, "Mini 5 Pro", {}},
        {124, "Neo 2", {}},
    };
    return rows;
}

const Aircraft *findAircraft(int type)
{
    for (const Aircraft &a : aircraft())
        if (a.type == type) return &a;
    return nullptr;
}

QString aircraftName(int type)
{
    const Aircraft *a = findAircraft(type);
    return a ? u"DJI "_s + QLatin1String(a->name) : u"DJI aircraft (type %1)"_s.arg(type);
}

double wideHfovDeg(double zoom)
{
    // The 4:3 picture of a 43.27 mm diagonal is 34.6 mm wide; 16:9 video keeps the width
    return 2 * std::atan(34.6 / 2 / (kWideMm * std::max(0.1, zoom))) * 180 / M_PI;
}

} // namespace corv::dji
