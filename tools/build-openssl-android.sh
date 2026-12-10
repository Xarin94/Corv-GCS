#!/bin/sh
# OpenSSL for Android arm64-v8a, built from the release sources with the NDK.
#
# Qt for Android ships no TLS: QSslSocket loads libssl_3.so / libcrypto_3.so from the
# package at run time (the "_3" suffix: Android installs no versioned .so names), and
# without them every https download fails (elevation tiles, satellite imagery, the LTE
# cell lookups). The cellular link links libcrypto itself (libs/link).
#
# Usage: tools/build-openssl-android.sh [OUTDIR]   (default build/tools/openssl-android-arm64)
# Needs ANDROID_NDK_ROOT. Prints OUTDIR (include/, lib/) on the last line.
set -eu
VERSION=3.5.4
API=28
here=$(cd "$(dirname "$0")/.." && pwd)
out=${1:-$here/build/tools/openssl-android-arm64}
work=$here/build/tools/openssl-src
: "${ANDROID_NDK_ROOT:?set ANDROID_NDK_ROOT}"

mkdir -p "$work" "$out"
tarball=$work/openssl-$VERSION.tar.gz
if [ ! -f "$tarball" ]; then
    url=https://github.com/openssl/openssl/releases/download/openssl-$VERSION/openssl-$VERSION.tar.gz
    curl -fsSL -A corv-gcs-build -o "$tarball.part" "$url"
    expected=$(curl -fsSL -A corv-gcs-build "$url.sha256" | awk '{print $1}')
    got=$(sha256sum "$tarball.part" | awk '{print $1}')
    [ "$expected" = "$got" ] || { echo "checksum mismatch: $got != $expected" >&2; exit 1; }
    mv "$tarball.part" "$tarball"
fi
rm -rf "$work/openssl-$VERSION"
tar -xzf "$tarball" -C "$work"

cd "$work/openssl-$VERSION"
# Unversioned names with the _3 suffix Qt looks for (as KDAB's android_openssl): the
# Android target's own extension, which names the files, their SONAME and NEEDED entries
sed -i 's/shared_extension => ".so",/shared_extension => "_3.so",/' Configurations/15-android.conf
export ANDROID_NDK_ROOT
PATH=$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin:$PATH
./Configure android-arm64 -D__ANDROID_API__=$API shared no-tests no-docs no-apps no-engine >/dev/null
make -j"$(nproc)" build_libs >/dev/null
# libssl links "-lcrypto", which found libcrypto.a beside libcrypto_3.so: a second copy of
# libcrypto inside libssl. Linked again against the shared one, it NEEDs libcrypto_3.so.
rm -f libssl_3.so libcrypto.a
ln -sf libcrypto_3.so libcrypto.so
make build_libs >/dev/null
mkdir -p "$out/lib" "$out/include"
cp libcrypto_3.so libssl_3.so "$out/lib/"
"$ANDROID_NDK_ROOT/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip" "$out/lib/libcrypto_3.so" "$out/lib/libssl_3.so"
cp -r include/openssl "$out/include/"
echo "$out"
