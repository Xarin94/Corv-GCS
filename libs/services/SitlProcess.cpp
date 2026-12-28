#include "services/SitlProcess.h"

#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace corv::sitl {

QString wslPath(QString p)
{
    p.replace('\\'_L1, '/'_L1);
    static const QRegularExpression drive(u"^([A-Za-z]):"_s);
    const auto m = drive.match(p);
    if (m.hasMatch()) p = u"/mnt/"_s + m.captured(1).toLower() + p.mid(2);
    return p;
}

QStringList wslLaunch(const QString &binary, const QString &assets, const QStringList &args)
{
    // --exec: bash is run directly. Without it wsl.exe hands the whole line to the user's login
    // shell, which expands $1, $2 and $@ (to nothing) before this script ever sees them.
    // No exec for the simulator: its parent would be WSL's relay, which belongs to root. ArduPilot
    // checks its parent with kill(pid, 0), takes the refusal for "it died" and ends (code 1) at the
    // first connection. "|| exit" keeps bash there: it would exec a last plain command by itself.
    // Paths and flags go as positional arguments, never interpolated into the script.
    static const QString script = QStringLiteral(
        "echo %1; "
        "pkill -9 -x sitl_bin 2>/dev/null; "
        "for i in 1 2 3 4 5 6 7 8 9 10; do pgrep -x sitl_bin >/dev/null 2>&1 || break; sleep 0.1; done; "
        "set -e; mkdir -p /tmp/sitl_run; cp -f -- \"$1\" /tmp/sitl_run/sitl_bin; "
        "(cp -f -- \"$2\"/*.parm \"$2\"/*.json /tmp/sitl_run/ 2>/dev/null || true); "
        "chmod +x /tmp/sitl_run/sitl_bin; cd /tmp/sitl_run; shift 2; ./sitl_bin \"$@\" 2>&1 || exit $?")
                                      .arg(QLatin1String(kShellMark));
    return QStringList{u"--exec"_s, u"bash"_s, u"-c"_s, script, u"corv-sitl"_s, wslPath(binary), wslPath(assets)} + args;
}

QStringList wslKill()
{
    // By process name: -f would match the shell that runs this very command
    return {u"--exec"_s, u"pkill"_s, u"-9"_s, u"-x"_s, u"sitl_bin"_s};
}

QString decodeOutput(const QByteArray &raw)
{
    if (!raw.contains('\0')) return QString::fromUtf8(raw);
    return QString::fromUtf16(reinterpret_cast<const char16_t *>(raw.constData()), raw.size() / 2);
}

QString failureReason(const QString &output, int exitCode, bool wsl)
{
    QStringList lines;
    for (const QString &l : output.split('\n'_L1)) {
        const QString t = l.trimmed();
        if (!t.isEmpty() && t != QLatin1String(kShellMark)) lines << t;
    }
    if (wsl && !output.contains(QLatin1String(kShellMark))) {
        // No Linux shell ran. The text is in the language of Windows, the error code is not.
        if (output.contains("HYPERV_NOT_INSTALLED"_L1) || output.contains("VIRTUAL_MACHINE_PLATFORM"_L1) || output.contains("0x80370102"_L1))
            return u"WSL cannot start its virtual machine: turn virtualization on in the BIOS and run 'wsl --install --no-distribution' as administrator, then restart Windows"_s;
        if (output.contains("DISTRO_NOT_FOUND"_L1))
            return u"WSL has no Linux distribution: run 'wsl --install -d Ubuntu' in a terminal, open Ubuntu once, then launch again"_s;
        if (output.contains("execvpe"_L1))
            return u"The default WSL distribution has no bash (Docker's?): run 'wsl --install -d Ubuntu', then 'wsl --set-default Ubuntu'"_s;
        // The text of wsl.exe is several lines long: whole in the debug log
        return u"WSL is not ready on this computer: run 'wsl --install' in an administrator terminal, then restart Windows"_s;
    }
    if (!lines.isEmpty()) return lines.last();
    return u"SITL ended with code %1"_s.arg(exitCode);
}

} // namespace corv::sitl
