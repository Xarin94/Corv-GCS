// Geoid.h - from heights above mean sea level to heights above the ellipsoid and back.
//
// A GNSS receiver measures the height above the WGS84 ellipsoid (HAE, h). Mean sea level is a
// surface of its own, the geoid, up to 107 m under and 85 m over the ellipsoid: its height there is
// the undulation or geoid separation N, and H = h - N is the height above mean sea level. Who
// uses which:
//
//   MAVLink, ArduPilot, PX4   MSL; the ellipsoid height beside it in GPS_RAW_INT.alt_ellipsoid.
//                             With bit 4 of GPS_DRV_OPTIONS ArduPilot flies on ellipsoid heights
//   u-blox (hMSL), NMEA GGA   MSL over the receiver's own EGM96, a coarse grid (10 degrees on u-blox)
//   RTK, RTCM base stations   ellipsoid
//   ADS-B                     pressure altitude, or a GNSS one above the ellipsoid
//   Copernicus GLO-30         MSL over EGM2008; SRTM: EGM96. The two geoids are mostly within 1 m
//
// The model here is EGM96 on a 15 minute grid (resources/geoid), bilinear: a few centimetres from
// the reference values of its makers.
#pragma once

namespace corv::geoid {

/// Height of the EGM96 geoid above the WGS84 ellipsoid, m. Any thread; NaN for no position.
double undulation(double lat, double lon);

} // namespace corv::geoid
