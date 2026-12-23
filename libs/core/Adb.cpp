#include "core/Adb.h"

#include "core/Settings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace corv::adb {

QString program()
{
    if (qEnvironmentVariableIsSet("CORV_NO_ADB")) return {};   // tests
    const QString set = Settings::instance().value(u"adb-path"_s).toString().trimmed();
    if (!set.isEmpty() && QFileInfo(set).isFile()) return set;
    if (const QString p = QStandardPaths::findExecutable(u"adb"_s); !p.isEmpty()) return p;
    return QStandardPaths::findExecutable(u"adb"_s, {
        QCoreApplication::applicationDirPath() + u"/adb"_s,
        qEnvironmentVariable("ANDROID_HOME") + u"/platform-tools"_s,
        QDir::fromNativeSeparators(qEnvironmentVariable("LOCALAPPDATA")) + u"/Android/Sdk/platform-tools"_s,
        QDir::homePath() + u"/Android/Sdk/platform-tools"_s,
        QDir::homePath() + u"/Library/Android/sdk/platform-tools"_s});
}

QString explain(const QString &message)
{
    if (message.contains("no devices"_L1) || message.contains("not found"_L1) || message.contains("offline"_L1))
        return u"no DJI controller on the USB cable (USB debugging on?)"_s;
    if (message.contains("unauthorized"_L1)) return u"allow USB debugging on the controller's screen"_s;
    if (message.contains("more than one"_L1)) return u"more than one Android device connected: leave only the controller"_s;
    const QString line = message.trimmed().section('\n'_L1, -1).trimmed();
    return line.isEmpty() ? u"adb failed"_s : line;
}

} // namespace corv::adb
