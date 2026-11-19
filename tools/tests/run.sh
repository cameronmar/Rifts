#!/bin/sh
# Builds tools/tests/live_rules_test.cpp with the NDK and runs it on the
# connected phone (the same way tools/settlements/plan.sh runs layout_dump).
# Set ADB_SERIAL if adb lists more than one device.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NDK=$(ls -d "$LOCALAPPDATA/Android/Sdk/ndk/"* | tail -1)
CXX="$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
ADB="${ADB:-/c/Users/camer/AppData/Local/Android/Sdk/platform-tools/adb.exe}"
[ -n "$ADB_SERIAL" ] && ADB="$ADB -s $ADB_SERIAL"
OUT="${TMPDIR:-$HERE}/live_rules_test"
"$CXX" --target=aarch64-linux-android26 -std=c++17 -O1 -static-libstdc++ \
    -I"$HERE/../../app/src/main/cpp" "$HERE/live_rules_test.cpp" -o "$OUT"
MSYS_NO_PATHCONV=1 $ADB push "$OUT" /data/local/tmp/live_rules_test >/dev/null
MSYS_NO_PATHCONV=1 $ADB shell "chmod 755 /data/local/tmp/live_rules_test && /data/local/tmp/live_rules_test" | tr -d '\r'
