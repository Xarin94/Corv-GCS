// SitlProcess.h - how the ArduPilot SITL is started inside WSL, and why it did not start.
//
// The SITL binaries are Linux ones: on Windows they run through wsl.exe. The two things that
// went wrong there are kept apart from the launcher (ui/SitlController), so they can be tested:
// the command line, and the reading of what wsl.exe and the simulator print when they fail.
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

namespace corv::sitl {

/// Printed by the launch script as soon as a Linux shell runs: without it, WSL itself failed.
inline constexpr char kShellMark[] = "CORV-SITL-SHELL";

/// C:\dir\file as WSL sees it: /mnt/c/dir/file
QString wslPath(QString path);

/// The arguments of wsl.exe that copy the binary and its parameter files to a Linux directory
/// and run it there. `binary` and `assets` are Windows paths, `args` those of the simulator.
QStringList wslLaunch(const QString &binary, const QString &assets, const QStringList &args);

/// The arguments of wsl.exe that end a simulator left running
QStringList wslKill();

/// Output of wsl.exe: its own messages are UTF-16, those of the Linux programs UTF-8
QString decodeOutput(const QByteArray &raw);

/// One sentence on why the simulator ended, from everything it printed. `wsl`: it ran through wsl.exe.
QString failureReason(const QString &output, int exitCode, bool wsl);

} // namespace corv::sitl
