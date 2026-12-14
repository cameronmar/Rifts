#!/bin/sh
# Builds the PC version (pc/) into build-pc/: rifts_pc.exe and the DLLs beside it.
#   tools/pc/build.sh          release build (optimised, as the phone's)
# Needs Visual Studio 2022 (its clang-cl, CMake, Ninja) and tools/pc/fetch_deps.sh run once.
# NINJA_ARGS="-j 8" for a faster build when memory allows. If the game is open, rename its exe aside first.
# Run the game: build-pc/rifts_pc.exe  (it finds app/src/main/assets above itself)
set -e
# Two compile jobs unless told otherwise: with ~0.5 GB free, Ninja's default crashed clang-cl out of memory.
export NINJA_ARGS="${NINJA_ARGS:--j 2}"
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
DEPS="$ROOT/third_party/pc"
[ -d "$DEPS/SDL3" ] || sh "$ROOT/tools/pc/fetch_deps.sh"
VS=$(ls -d "/c/Program Files/Microsoft Visual Studio/"*/*/VC/Auxiliary/Build 2>/dev/null | tail -1)
[ -n "$VS" ] || { echo "no Visual Studio found"; exit 1; }
VSROOT=$(cd "$VS/../../.." && pwd)
CMAKE="$VSROOT/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
NINJA_DIR="$VSROOT/Common7/IDE/CommonExtensions/Microsoft/CMake/Ninja"
CLANG="$VSROOT/VC/Tools/Llvm/x64/bin/clang-cl.exe"
OUT="$ROOT/build-pc${RIFTS_GL:+-$RIFTS_GL}"   # RIFTS_GL=angle builds the ANGLE fallback into build-pc-angle
mkdir -p "$OUT"
BAT="$OUT/build.bat"
w() { cygpath -w "$1"; }
cat > "$BAT" <<B
@echo off
call "$(w "$VS")\\vcvars64.bat" >nul 2>&1
set PATH=$(w "$NINJA_DIR");%PATH%
cd /d "$(w "$DEPS/angle")"
rem ANGLE ships DLLs only: make import libraries from their exports.
for %%D in (libEGL libGLESv2) do (
  if not exist %%D.lib (
    echo EXPORTS> %%D.def
    for /f "skip=19 tokens=4" %%F in ('dumpbin /nologo /exports %%D.dll') do @echo %%F>> %%D.def
    lib /nologo /def:%%D.def /out:%%D.lib /machine:x64 >nul
  )
)
cd /d "$(w "$OUT")"
if not exist build.ninja "$(w "$CMAKE")" -G Ninja -DCMAKE_BUILD_TYPE=Release -DRIFTS_GL=${RIFTS_GL:-native} -DCMAKE_CXX_COMPILER="$(w "$CLANG")" "$(w "$ROOT/pc")" || exit /b 1
ninja -k 0 %NINJA_ARGS% || exit /b 1
B
cmd //c "$(w "$BAT")"
echo "Built: $OUT/rifts_pc.exe"
