// Adb.h - the Android debug bridge, for a DJI controller on the USB cable: the
// telemetry port of the bridge app and the picture on its screen (docs/dji.md).
#pragma once

#include <QString>

namespace corv::adb {

/// The program: the "adb-path" setting, PATH, adb/ next to the executable, the Android SDK.
/// Empty when there is none.
QString program();

/// What the user can do about a message of adb (no device, not authorised, two devices).
QString explain(const QString &message);

} // namespace corv::adb
