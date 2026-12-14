#pragma once
// PC: the "native window" is the Win32 window (an HWND, passed to ANGLE's EGL as is).
#include <cstdint>
struct ANativeWindow;
int32_t ANativeWindow_getWidth(ANativeWindow* w);    // pc_platform.cpp (the client area)
int32_t ANativeWindow_getHeight(ANativeWindow* w);
// The engine's render scale (auto resolution, the creator's supersampling): the PC draws its world
// framebuffer at that fraction of the window (pc_gl_native.cpp); 0x0 is the window's own size.
void pcSetEngineScale(float scale);
inline int32_t ANativeWindow_setBuffersGeometry(ANativeWindow* win, int32_t w, int32_t, int32_t) {
    int32_t full = ANativeWindow_getWidth(win);
    pcSetEngineScale(w > 0 && full > 0 ? (float) w / (float) full : 1.0f);
    return 0;
}
