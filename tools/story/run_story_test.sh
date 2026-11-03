#!/bin/sh
# Builds story_test.cpp with the NDK and runs it on the connected phone.
# Usage: tools/story/run_story_test.sh   (set ADB_SERIAL if adb lists the phone twice)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NDK=$(ls -d "$LOCALAPPDATA/Android/Sdk/ndk/"* | tail -1)
CXX="$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
ADB="${ADB:-/c/Users/camer/AppData/Local/Android/Sdk/platform-tools/adb.exe}"
OUT="${TMPDIR:-/tmp}/story_test"
"$CXX" --target=aarch64-linux-android26 -std=c++17 -O1 -static-libstdc++ \
    -I"$HERE/../../app/src/main/cpp" "$HERE/story_test.cpp" -llog -o "$OUT"
S=${ADB_SERIAL:+-s "$ADB_SERIAL"}
MSYS_NO_PATHCONV=1 "$ADB" $S push "$OUT" /data/local/tmp/story_test >/dev/null
MSYS_NO_PATHCONV=1 "$ADB" $S shell "chmod 755 /data/local/tmp/story_test && /data/local/tmp/story_test"
