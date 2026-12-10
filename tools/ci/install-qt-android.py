"""Install Qt for Android (arm64-v8a) from the official online repository.

Qt 6.12 keeps its Android packages in one repository per ABI
(online/qtsdkrepository/all_os/android/qt6_6120/qt6_6120_arm64_v8a/), a layout
aqtinstall 3.3 does not know. As install-qt-windows.py: reads Updates.xml,
downloads qtbase / svg / declarative / tools and the requested add-on modules,
checks every archive against its .sha1 and extracts it with 7-Zip.

Usage: install-qt-android.py VERSION ABI OUTDIR HOSTQT [MODULE ...]
  e.g. install-qt-android.py 6.12.0 arm64_v8a ~/Qt ~/Qt/6.12.0/gcc_64 qtserialport qtshadertools qtwebsockets qtimageformats
HOSTQT is the desktop Qt of the same version: the Android kit's qt-cmake and
qmake take their host tools (moc, qsb, androiddeployqt) from it.
Prints the Qt prefix (OUTDIR/VERSION/android_<ABI>) on the last line.
"""
import hashlib
import os
import subprocess
import sys
import tempfile
import urllib.request
import xml.etree.ElementTree as ET

BASE = 'https://download.qt.io/online/qtsdkrepository/all_os/android'


def fetch(url):
    req = urllib.request.Request(url, headers={'User-Agent': 'corv-gcs-ci'})
    with urllib.request.urlopen(req, timeout=300) as r:
        return r.read()


def main():
    version, abi, outdir, hostqt, modules = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4], sys.argv[5:]
    vnum = version.replace('.', '')                      # 6.12.0 -> 6120
    arch = f'android_{abi}'
    repo = f'{BASE}/qt6_{vnum}/qt6_{vnum}_{abi}'
    root = ET.fromstring(fetch(f'{repo}/Updates.xml'))
    packages = {p.findtext('Name'): p for p in root.findall('PackageUpdate')}

    wanted = [f'qt.qt6.{vnum}.{arch}'] + [f'qt.qt6.{vnum}.addons.{m}.{arch}' for m in modules]
    prefix = os.path.join(os.path.expanduser(outdir), version, arch)
    os.makedirs(prefix, exist_ok=True)
    with tempfile.TemporaryDirectory() as tmp:
        for name in wanted:
            p = packages.get(name)
            if p is None:
                sys.exit(f'package {name} not in {repo}/Updates.xml')
            pkg_version = p.findtext('Version')
            archives = [a.strip() for a in (p.findtext('DownloadableArchives') or '').split(',') if a.strip()]
            for a in archives:
                if a.startswith('qtdoc') or a.startswith('qttranslations'):
                    continue                              # not needed to build
                url = f'{repo}/{name}/{pkg_version}{a}'
                data = fetch(url)
                expected = fetch(url + '.sha1').decode().split()[0].strip().lower()
                got = hashlib.sha1(data).hexdigest()
                if got != expected:
                    sys.exit(f'checksum mismatch for {a}: {got} != {expected}')
                path = os.path.join(tmp, a)
                with open(path, 'wb') as f:
                    f.write(data)
                print(f'{name}: {a} ({len(data) // 1024} KiB, sha1 ok)', flush=True)
                subprocess.run(['7z', 'x', '-y', f'-o{prefix}', path], check=True, stdout=subprocess.DEVNULL)

    # The archives carry the build machine's paths: point the kit at this prefix
    # and at the desktop Qt for the host tools, as the Qt installer's patcher does
    hostqt = os.path.abspath(os.path.expanduser(hostqt))
    with open(os.path.join(prefix, 'bin', 'target_qt.conf'), 'w') as f:
        f.write('[Paths]\nPrefix=..\nHostPrefix=' + os.path.relpath(hostqt, os.path.join(prefix, 'bin'))
                + '\nHostData=../' + '\nHostBinaries=bin\nHostLibraries=lib\nHostLibraryExecutables=libexec\n'
                + 'Sysroot=\nSysrootifyPrefix=false\nTargetSpec=android-clang\nHostSpec=linux-g++\n')
    toolchain = os.path.join(prefix, 'lib', 'cmake', 'Qt6', 'qt.toolchain.cmake')
    if os.path.exists(toolchain):
        text = open(toolchain).read()
        import re
        text = re.sub(r'set\(__qt_initially_configured_host_path "[^"]*"\)',
                      f'set(__qt_initially_configured_host_path "{hostqt}")', text)
        open(toolchain, 'w').write(text)
    for script in ('qt-cmake', 'qmake', 'qt-cmake-private'):
        path = os.path.join(prefix, 'bin', script)
        if os.path.exists(path):
            text = open(path).read()
            text = text.replace('/Users/qt/work/install', prefix)
            open(path, 'w').write(text)
            os.chmod(path, 0o755)
    print(prefix)


if __name__ == '__main__':
    main()
