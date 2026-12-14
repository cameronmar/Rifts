#!/bin/sh
# Fetches what the PC build needs into third_party/pc (not in git):
#  - SDL3 (window, keyboard, mouse, controller), the Visual C++ dev package from GitHub
#  - ANGLE (OpenGL ES 3 on Direct3D 11, Google's): copied from the Android emulator, which ships it
#  - the GLES 3 / EGL / KHR headers: copied from the NDK, the same ones the phone build uses
#  - stb_image.h (PNG/JPEG, in place of Android's image decoder), stb_easy_font.h (the debug HUD's text)
#  - stb_vorbis.c (the music's OGG, in place of MediaPlayer)
# Run once; again only to update. tools/pc/build.sh builds the game.
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
OUT="$ROOT/third_party/pc"
SDL_VER=3.4.22
SDK=/c/Users/camer/AppData/Local/Android/Sdk
NDK=$(ls -d "$SDK"/ndk/* | tail -1)
mkdir -p "$OUT/include" "$OUT/angle"

if [ ! -d "$OUT/SDL3" ]; then
    curl -sL -o "$OUT/sdl.zip" "https://github.com/libsdl-org/SDL/releases/download/release-$SDL_VER/SDL3-devel-$SDL_VER-VC.zip"
    (cd "$OUT" && unzip -q sdl.zip && rm sdl.zip && mv "SDL3-$SDL_VER" SDL3)
fi

cp "$SDK/emulator/lib64/gles_angle/libEGL.dll" "$SDK/emulator/lib64/gles_angle/libGLESv2.dll" \
   "$SDK/emulator/lib64/gles_angle/d3dcompiler_47.dll" "$OUT/angle/"
cp -r "$NDK/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include/EGL" \
      "$NDK/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include/GLES2" \
      "$NDK/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include/GLES3" \
      "$NDK/toolchains/llvm/prebuilt/windows-x86_64/sysroot/usr/include/KHR" "$OUT/include/"

for f in stb_image.h stb_easy_font.h stb_vorbis.c; do
    [ -f "$OUT/include/$f" ] || curl -sL -o "$OUT/include/$f" "https://raw.githubusercontent.com/nothings/stb/master/$f"
done
echo "PC dependencies in $OUT"
