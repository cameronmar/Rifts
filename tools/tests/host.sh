#!/bin/sh
# Builds tools/tests/live_rules_test.cpp with Visual Studio's compiler and runs
# it on this PC: the same checks as run.sh, without the phone.
# tools/tests/host/ stands in for the NDK headers the rules include.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
VS=$(ls -d "/c/Program Files/Microsoft Visual Studio/"*/*/VC/Auxiliary/Build 2>/dev/null | tail -1)
[ -n "$VS" ] || { echo "no Visual Studio found"; exit 1; }
OUT="${TMPDIR:-$HERE}"
BAT="$OUT/host_test.bat"
cat > "$BAT" <<B
@echo off
call "$(cygpath -w "$VS")\\vcvars64.bat" >nul 2>&1
cd /d "$(cygpath -w "$OUT")"
cl /nologo /std:c++17 /EHsc /O1 /utf-8 /wd4244 /wd4267 /wd4305 /I "$(cygpath -w "$HERE/host")" /I "$(cygpath -w "$HERE/../../app/src/main/cpp")" "$(cygpath -w "$HERE/live_rules_test.cpp")" /Fe:live_rules_test.exe >host_build.log 2>&1
if errorlevel 1 (type host_build.log & exit /b 1)
B
rm -f "$OUT/live_rules_test.exe"
cmd //c "$(cygpath -w "$BAT")"
# The virus scanner can hold a new .exe back for a few seconds.
i=0; while [ ! -f "$OUT/live_rules_test.exe" ] && [ $i -lt 30 ]; do sleep 1; i=$((i + 1)); done
"$OUT/live_rules_test.exe"
