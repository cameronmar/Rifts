#!/bin/sh
# Draws story zone $1's settlements from above into $2 (PNG); $3 zooms on a place.
# Builds layout_dump.cpp with the NDK and runs it on the connected phone.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
NDK=$(ls -d "$LOCALAPPDATA/Android/Sdk/ndk/"* | tail -1)
CXX="$NDK/toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe"
ADB="${ADB:-/c/Users/camer/AppData/Local/Android/Sdk/platform-tools/adb.exe}"
OUT="${TMPDIR:-$HERE}/layout_dump"
"$CXX" --target=aarch64-linux-android26 -std=c++17 -O1 -static-libstdc++ \
    -I"$HERE/../../app/src/main/cpp" "$HERE/layout_dump.cpp" -o "$OUT"
MSYS_NO_PATHCONV=1 "$ADB" push "$OUT" /data/local/tmp/layout_dump >/dev/null
MSYS_NO_PATHCONV=1 "$ADB" shell "chmod 755 /data/local/tmp/layout_dump && /data/local/tmp/layout_dump ${1:-1}" | tr -d '\r' > "$OUT.txt"
python "$HERE/plan.py" "$OUT.txt" "$2" "$3"
