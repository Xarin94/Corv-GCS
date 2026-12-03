// Glo30.h - Copernicus DEM GLO-30 elevation tiles, converted to SRTM1 .hgt files.
//
//   https://copernicus-dem-30m.s3.amazonaws.com/Copernicus_DSM_COG_10_N45_00_E009_00_DEM/
//       Copernicus_DSM_COG_10_N45_00_E009_00_DEM.tif
//
// A tile is a cloud-optimised GeoTIFF of 1x1 degree named after its south-west corner, as SRTM:
// float32 heights in metres over the EGM2008 geoid, deflate with the floating-point predictor,
// 1024 x 1024 blocks. It is a surface model (tree tops, roofs) made from TanDEM-X, without the
// voids of SRTM. Its samples sit on the SRTM grid (pixel is point, the first one on the north-west
// corner), but a tile holds 3600 rows: the south row and the east column are the first ones of
// the neighbours. North of 50° the columns are wider (1.5" up to 10"); they are resampled to 1".
//
// toHgt() gives an SRTM1 .hgt (3601 x 3601 big-endian int16, metres) whose last row and column
// repeat the ones before; HgtStore puts the neighbours' first row and column there when it reads
// the tile. Lakes are flat and the sea is 0, as in SRTM, so the water tests work unchanged.
//
// Produced using Copernicus WorldDEM-30 (c) DLR e.V. 2010-2014 and (c) Airbus Defence and Space
// GmbH 2014-2018 provided under COPERNICUS by the European Union and ESA; all rights reserved.
#pragma once

#include <QByteArray>
#include <QString>
#include <QUrl>

namespace corv::glo30 {

/// Where the tile with this south-west corner is downloaded from.
QUrl url(int latBase, int lonBase);

/// Convert a downloaded tile to an SRTM1 .hgt; empty (and the reason in `error`) when the file
/// is not a GLO-30 tile of that corner.
QByteArray toHgt(const QByteArray &tif, int latBase, int lonBase, QString *error = nullptr);

} // namespace corv::glo30
