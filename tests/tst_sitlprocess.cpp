// SitlProcess: the wsl.exe command line keeps the script's $1, $2 and $@ (2.2.1 to 2.2.4 lost
// them to the login shell, and no SITL started on Windows), and a failure says what to do.
#include "services/SitlProcess.h"

#include <QProcess>
#include <QTest>

using namespace corv;
using namespace Qt::StringLiterals;

class TstSitlProcess : public QObject
{
    Q_OBJECT

private slots:
    void paths()
    {
        QCOMPARE(sitl::wslPath(u"C:\\Users\\a b\\CORV Systems\\x"_s), u"/mnt/c/Users/a b/CORV Systems/x"_s);
        QCOMPARE(sitl::wslPath(u"d:/x"_s), u"/mnt/d/x"_s);
    }

    void launchBypassesTheLoginShell()
    {
        const QStringList a = sitl::wslLaunch(u"C:\\s\\arducopter_stable"_s, u"C:\\s"_s, {u"--model"_s, u"quad"_s});
        QCOMPARE(a.first(), u"--exec"_s);
        QCOMPARE(a.mid(5), (QStringList{u"/mnt/c/s/arducopter_stable"_s, u"/mnt/c/s"_s, u"--model"_s, u"quad"_s}));
        QCOMPARE(sitl::wslKill().first(), u"--exec"_s);
        // ArduPilot ends when it cannot signal its parent (WSL's relay, of root): bash has to stay
        QVERIFY(!a[3].contains("exec "_L1));
        QVERIFY(a[3].endsWith("|| exit $?"_L1));
    }

    // The same quoting and the same wsl.exe, with a script that prints what it was given.
    // (The launch script itself would end a simulator that is running.)
    void argumentsReachTheScript()
    {
#ifndef Q_OS_WIN
        QSKIP("WSL is only on Windows");
#else
        QStringList a = sitl::wslLaunch(u"C:\\a b\\bin"_s, u"C:\\a b"_s, {u"--home"_s, u"47.26,11.34,500,0"_s});
        a[3] = u"printf '%s|' \"$1\" \"$2\"; shift 2; printf '%s|' \"$@\""_s;
        QProcess p;
        p.start(u"wsl"_s, a);
        if (!p.waitForStarted() || !p.waitForFinished(60000) || p.exitCode() != 0) QSKIP("no WSL distribution here");
        QCOMPARE(QString::fromUtf8(p.readAllStandardOutput()), u"/mnt/c/a b/bin|/mnt/c/a b|--home|47.26,11.34,500,0|"_s);
#endif
    }

    void outputOfWslIsUtf16()
    {
        const QString s = u"Codice errore: Wsl/Service/WSL_E_DISTRO_NOT_FOUND"_s;
        QCOMPARE(sitl::decodeOutput(QByteArray(reinterpret_cast<const char *>(s.utf16()), s.size() * 2)), s);
        QCOMPARE(sitl::decodeOutput("bind port 5760"), u"bind port 5760"_s);
    }

    void reasons_data()
    {
        QTest::addColumn<QString>("output");
        QTest::addColumn<bool>("wsl");
        QTest::addColumn<QString>("expected");   // a part of it
        const QString mark = QLatin1String(sitl::kShellMark) + u"\n"_s;
        QTest::newRow("not installed") << u"Il sottosistema Windows per Linux non e installato.\n"_s << true << u"wsl --install'"_s;
        QTest::newRow("silent") << QString() << true << u"wsl --install'"_s;
        QTest::newRow("no distribution") << u"Codice errore: Wsl/WSL_E_DEFAULT_DISTRO_NOT_FOUND\r\n"_s << true << u"no Linux distribution"_s;
        QTest::newRow("no virtualization") << u"Wsl/Service/CreateInstance/CreateVm/HCS/HCS_E_HYPERV_NOT_INSTALLED"_s << true << u"virtualization"_s;
        QTest::newRow("no bash") << u"<3>WSL (286 - Relay) ERROR: CreateProcessCommon:798: execvpe(bash) failed: No such file or directory"_s << true << u"no bash"_s;
        QTest::newRow("in linux") << mark + u"cp: cannot stat 'x': No such file or directory\n\n"_s << true << u"cp: cannot stat 'x'"_s;
        QTest::newRow("no output") << mark << true << u"code 7"_s;
        QTest::newRow("not wsl") << u"./arducopter: not found"_s << false << u"not found"_s;
    }
    void reasons()
    {
        QFETCH(QString, output);
        QFETCH(bool, wsl);
        QFETCH(QString, expected);
        const QString r = sitl::failureReason(output, 7, wsl);
        QVERIFY2(r.contains(expected), qPrintable(r));
        QVERIFY(!r.contains(QLatin1String(sitl::kShellMark)));
    }
};

QTEST_GUILESS_MAIN(TstSitlProcess)
#include "tst_sitlprocess.moc"
