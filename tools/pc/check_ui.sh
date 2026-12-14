#!/bin/sh
# Compile-checks UI source files on their own (syntax and types, no object written): a quick check while
# writing a screen, without the whole PC build (tools/pc/build.sh), which only one job should run at a time.
#   tools/pc/check_ui.sh app/src/main/cpp/ui/screens/Inventory.cpp [more files]
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
VS=$(ls -d "/c/Program Files/Microsoft Visual Studio/"*/*/VC/Auxiliary/Build 2>/dev/null | tail -1)
VSROOT=$(cd "$VS/../../.." && pwd)
CLANG="$VSROOT/VC/Tools/Llvm/x64/bin/clang-cl.exe"
w() { cygpath -w "$1"; }
BAT=$(mktemp -u).bat
{
  echo "@echo off"
  echo "call \"$(w "$VS")\\vcvars64.bat\" >nul 2>&1"
  for f in "$@"; do
    case "$f" in /*) ;; *) f="$PWD/$f" ;; esac
    echo "\"$(w "$CLANG")\" /nologo -TP /Zs -DEGLAPI= -DEGL_NO_PLATFORM_SPECIFIC_TYPES -DGL_APICALL= -DGL_GLES_PROTOTYPES=1 -DNOMINMAX -DRIFTS_GL_NATIVE -DRIFTS_PC -DWIN32_LEAN_AND_MEAN -D_CRT_SECURE_NO_WARNINGS -D_USE_MATH_DEFINES -I\"$(w "$ROOT/pc/shim")\" -I\"$(w "$ROOT/third_party/pc/include")\" -I\"$(w "$ROOT/third_party/pc/SDL3/include")\" -I\"$(w "$ROOT/app/src/main/cpp")\" /EHsc -std:c++17 /utf-8 -Wno-everything \"/FI$(w "$ROOT/pc/shim/pc_compat.h")\" \"$(w "$f")\" || exit /b 1"
  done
} > "$BAT"
cmd //c "$(w "$BAT")" && echo "OK: $*"
rm -f "$BAT"
