#!/bin/sh
# Build the Android APK (arm64-v8a), sign it and optionally install it on the device adb sees.
#
#   tools/build-android.sh [--install] [--signing FILE | --keystore FILE --alias NAME]
#
# --signing reads keystore=, alias= and password= lines (a release key kept outside the
# repository); --keystore takes the store password from KEYSTORE_PASS. Without either the APK
# is signed with the Android debug key (~/.android/debug.keystore): fine for a device on the
# desk, not for distribution. An APK signed with another key does not install over it
# (uninstall first: that removes the application's data). --install copies the whole package
# (no incremental install, which streams it from the computer). Needs QT_ANDROID_DIR (Qt 6.12
# android_arm64_v8a, tools/ci/install-qt-android.py), QT_HOST_DIR (the desktop Qt of the same
# version), ANDROID_SDK_ROOT, ANDROID_NDK_ROOT and a JDK 17 or later (JAVA_HOME). OpenSSL comes
# from tools/build-openssl-android.sh, run here once when missing.
set -eu
here=$(cd "$(dirname "$0")/.." && pwd)
install=""
keystore="$HOME/.android/debug.keystore"
alias=androiddebugkey
pass=${KEYSTORE_PASS:-android}
while [ $# -gt 0 ]; do
    case $1 in
        --install) install=1 ;;
        --keystore) keystore=$2; shift ;;
        --alias) alias=$2; shift ;;
        --signing)
            keystore=$(sed -n 's/^keystore=//p' "$2"); alias=$(sed -n 's/^alias=//p' "$2"); pass=$(sed -n 's/^password=//p' "$2")
            shift ;;
        *) echo "unknown option $1" >&2; exit 2 ;;
    esac
    shift
done
: "${QT_ANDROID_DIR:?}" "${QT_HOST_DIR:?}" "${ANDROID_SDK_ROOT:?}" "${ANDROID_NDK_ROOT:?}"

cd "$here"
[ -f build/tools/openssl-android-arm64/lib/libssl_3.so ] || tools/build-openssl-android.sh
[ -f build/android-arm64/build.ninja ] || cmake --preset android-arm64
# Half the cores by default (JOBS): a full build next to Gradle's JVM and an IDE ran a
# 14 GB machine out of memory. Gradle's daemon is stopped afterwards for the same reason.
cmake --build build/android-arm64 -j "${JOBS:-$(( $(nproc) / 2 ))}"
(cd build/android-arm64/app/android-build && ./gradlew --stop >/dev/null 2>&1) || true

unsigned=build/android-arm64/app/android-build/build/outputs/apk/release/android-build-release-unsigned.apk
out=build/android-arm64/corv-gcs-arm64.apk
tools=$(ls -d "$ANDROID_SDK_ROOT"/build-tools/* | sort -V | tail -1)
"$tools/apksigner" sign --ks "$keystore" --ks-key-alias "$alias" --ks-pass "pass:$pass" --key-pass "pass:$pass" --out "$out" "$unsigned"
echo "$out"
[ -z "$install" ] || adb install -r --no-incremental "$out"
