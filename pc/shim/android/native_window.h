#pragma once
// PC: the "native window" is the Win32 window (an HWND, passed to ANGLE's EGL as is).
#include <cstdint>
struct ANativeWindow;
int32_t ANativeWindow_getWidth(ANativeWindow* w);    // pc_platform.cpp (the client area)
int32_t ANativeWindow_getHeight(ANativeWindow* w);
inline int32_t ANativeWindow_setBuffersGeometry(ANativeWindow*, int32_t, int32_t, int32_t) { return 0; }   // the PC draws at the window's size
