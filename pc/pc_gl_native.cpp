// The PC's native graphics (RIFTS_GL=native, the default): the engine's OpenGL ES 3 calls go straight to
// the desktop driver (AMD/NVIDIA/Intel OpenGL 4.3+, whose GLSL compiler takes the phone's "#version 300 es"
// shaders as they are, ARB_ES3_compatibility), skipping ANGLE's translation to Direct3D.
//
// The engine still talks EGL (Renderer::onSurfaceCreated, render): the EGL calls it makes are answered here
// from SDL's OpenGL window and context. pcGlNativeSetup() is called before the window is made.
#include <SDL3/SDL.h>
#include <EGL/egl.h>
#include <cstring>
#include <algorithm>
#include <cmath>
#include "pc_gl_calls.inc"
#include "Shadows.h"   // gSceneFramebuffer

void* pcGlProc(const char* name) { return (void*) SDL_GL_GetProcAddress(name); }

namespace {
SDL_Window* gWindow = nullptr;
SDL_GLContext gContext = nullptr;
int gSamples = 0;          // MSAA of the world's framebuffer (the window itself has none)
float gScale = 1.0f;       // the world drawn at this fraction of the window's pixels, then scaled up (the player's setting)
float gEngineScale = 1.0f; // times the engine's own (auto resolution; the creator's 1.5x supersampling)

// The world's own framebuffer: drawn at gScale with gSamples, resolved, then stretched onto the window.
// Unused (the window is drawn into directly) at full size with no MSAA.
struct Target { GLuint fbo = 0, color = 0, depth = 0, resolveFbo = 0, resolveColor = 0; int w = 0, h = 0, samples = 0; } gT;

void destroyTarget() {
    if (gT.fbo) glDeleteFramebuffers(1, &gT.fbo);
    if (gT.resolveFbo) glDeleteFramebuffers(1, &gT.resolveFbo);
    GLuint rbs[3] = {gT.color, gT.depth, gT.resolveColor};
    glDeleteRenderbuffers(3, rbs);
    gT = {};
}

void sceneSize(int& w, int& h) {
    SDL_GetWindowSizeInPixels(gWindow, &w, &h);
    float k = std::clamp(gScale * gEngineScale, 0.4f, 2.0f);
    w = std::max(1, (int) (w * k + 0.5f));
    h = std::max(1, (int) (h * k + 0.5f));
}

GLuint renderbuffer(int samples, GLenum format, int w, int h) {
    GLuint rb; glGenRenderbuffers(1, &rb);
    glBindRenderbuffer(GL_RENDERBUFFER, rb);
    if (samples > 1) glRenderbufferStorageMultisample(GL_RENDERBUFFER, samples, format, w, h);
    else glRenderbufferStorage(GL_RENDERBUFFER, format, w, h);
    return rb;
}
}  // namespace

namespace {
int gVsync = 0;             // 0 off (pc_main paces frames), 1 on, -1 adaptive (late frames tear)
int gEngineInterval = 1;
void applyInterval() {
    int want = gVsync == 1 ? gEngineInterval : gVsync;
    if (!SDL_GL_SetSwapInterval(want) && want < 0) SDL_GL_SetSwapInterval(1);   // no adaptive vsync on this driver
}
}
void pcSetVsync(int mode) { gVsync = mode; if (gContext) applyInterval(); }
int pcVsync() { return gVsync; }

void pcSetMsaa(int samples) { gSamples = samples > 1 ? std::min(samples, 8) : 0; }
void pcSetRenderScale(float scale) { gScale = std::clamp(scale, 0.4f, 2.0f); }
float pcRenderScale() { return gScale; }
float pcSceneScale() { return std::clamp(gScale * gEngineScale, 0.4f, 2.0f); }
void pcSetEngineScale(float scale) { gEngineScale = std::clamp(scale, 0.4f, 2.0f); }

// Before the engine draws a frame: the world's framebuffer, made or remade to the size and MSAA wanted.
void pcBeginFrame() {
    int w, h; sceneSize(w, h);
    if (fabsf(gScale * gEngineScale - 1.0f) < 0.001f && gSamples == 0) {
        if (gT.fbo) destroyTarget();
        gSceneFramebuffer = 0;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, w, h);
        return;
    }
    if (!gT.fbo || gT.w != w || gT.h != h || gT.samples != gSamples) {
        destroyTarget();
        gT.w = w; gT.h = h; gT.samples = gSamples;
        glGenFramebuffers(1, &gT.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, gT.fbo);
        gT.color = renderbuffer(gSamples, GL_RGBA8, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, gT.color);
        gT.depth = renderbuffer(gSamples, GL_DEPTH_COMPONENT24, w, h);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, gT.depth);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) SDL_Log("PC: the world's framebuffer is incomplete");
        if (gSamples > 1) {   // MSAA can't be stretched in one blit: resolved first, at its own size
            glGenFramebuffers(1, &gT.resolveFbo);
            glBindFramebuffer(GL_FRAMEBUFFER, gT.resolveFbo);
            gT.resolveColor = renderbuffer(0, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, gT.resolveColor);
        }
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
        SDL_Log("PC: world drawn at %dx%d, MSAA %d", w, h, gSamples);
    }
    gSceneFramebuffer = gT.fbo;
    glBindFramebuffer(GL_FRAMEBUFFER, gT.fbo);
    glViewport(0, 0, w, h);   // the HUD and blits after the last frame left the window's
}

// After the engine's frame, before the HUD: the world onto the window.
void pcEndScene() {
    if (!gSceneFramebuffer) return;
    int ww, wh; SDL_GetWindowSizeInPixels(gWindow, &ww, &wh);
    GLuint src = gT.fbo;
    bool sameSize = gT.w == ww && gT.h == wh;
    if (gT.samples > 1 && !sameSize) {
        glBindFramebuffer(GL_READ_FRAMEBUFFER, gT.fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, gT.resolveFbo);
        glBlitFramebuffer(0, 0, gT.w, gT.h, 0, 0, gT.w, gT.h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        src = gT.resolveFbo;
    }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, src);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, gT.w, gT.h, 0, 0, ww, wh, GL_COLOR_BUFFER_BIT, sameSize ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// Before SDL_CreateWindow (multisampling is chosen with the window's pixel format on Windows).
void pcGlNativeSetup(int msaaSamples) {
    pcSetMsaa(msaaSamples);   // in the world's framebuffer: the window has none, so it can change live
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 4);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    // Compatibility: vertex array 0 works as it does in ES (the engine draws with it in places).
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
    SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);
}
void pcGlNativeSetWindow(SDL_Window* w) { gWindow = w; }
const char* pcGlBackend() { return "native OpenGL"; }

extern "C" {

EGLDisplay EGLAPIENTRY eglGetDisplay(EGLNativeDisplayType) { return (EGLDisplay) 1; }
EGLBoolean EGLAPIENTRY eglInitialize(EGLDisplay, EGLint* major, EGLint* minor) {
    if (major) *major = 1;
    if (minor) *minor = 5;
    return EGL_TRUE;
}
EGLBoolean EGLAPIENTRY eglTerminate(EGLDisplay) { return EGL_TRUE; }

// One config: what pcGlNativeSetup asked SDL for. (A request for samples when there are none still
// matches: the window already has whatever it has.)
EGLBoolean EGLAPIENTRY eglChooseConfig(EGLDisplay, const EGLint*, EGLConfig* configs, EGLint size, EGLint* num) {
    if (num) *num = 1;
    if (configs && size > 0) configs[0] = (EGLConfig) 1;
    return EGL_TRUE;
}
EGLBoolean EGLAPIENTRY eglGetConfigAttrib(EGLDisplay, EGLConfig, EGLint attribute, EGLint* value) {
    switch (attribute) {
        case EGL_RED_SIZE: case EGL_GREEN_SIZE: case EGL_BLUE_SIZE: *value = 8; break;
        case EGL_DEPTH_SIZE: *value = 24; break;
        case EGL_SAMPLES: *value = gSamples; break;
        case EGL_SAMPLE_BUFFERS: *value = gSamples ? 1 : 0; break;
        default: *value = 0; break;
    }
    return EGL_TRUE;
}

EGLSurface EGLAPIENTRY eglCreateWindowSurface(EGLDisplay, EGLConfig, EGLNativeWindowType, const EGLint*) {
    return (EGLSurface) 1;   // the SDL window is the surface
}
EGLBoolean EGLAPIENTRY eglDestroySurface(EGLDisplay, EGLSurface) { return EGL_TRUE; }

EGLContext EGLAPIENTRY eglCreateContext(EGLDisplay, EGLConfig, EGLContext, const EGLint*) {
    if (!gContext) {
        gContext = SDL_GL_CreateContext(gWindow);
        if (!gContext) { SDL_Log("GL context: %s", SDL_GetError()); return EGL_NO_CONTEXT; }
        if (!pcLoadGl()) SDL_Log("GL: some functions are missing (see above)");
    }
    return (EGLContext) gContext;
}
EGLBoolean EGLAPIENTRY eglDestroyContext(EGLDisplay, EGLContext) { return EGL_TRUE; }   // kept for the next surface
EGLBoolean EGLAPIENTRY eglMakeCurrent(EGLDisplay, EGLSurface, EGLSurface, EGLContext ctx) {
    if (ctx == EGL_NO_CONTEXT) return EGL_TRUE;
    return SDL_GL_MakeCurrent(gWindow, (SDL_GLContext) ctx) ? EGL_TRUE : EGL_FALSE;
}
EGLContext EGLAPIENTRY eglGetCurrentContext(void) { return (EGLContext) SDL_GL_GetCurrentContext(); }

EGLBoolean EGLAPIENTRY eglQuerySurface(EGLDisplay, EGLSurface, EGLint attribute, EGLint* value) {
    int w = 0, h = 0;
    sceneSize(w, h);   // the engine draws at the world's size, not the window's
    *value = attribute == EGL_WIDTH ? w : attribute == EGL_HEIGHT ? h : 0;
    return EGL_TRUE;
}
EGLBoolean EGLAPIENTRY eglSwapInterval(EGLDisplay, EGLint interval) {
    gEngineInterval = interval;
    applyInterval();
    return EGL_TRUE;
}
EGLBoolean EGLAPIENTRY eglSwapBuffers(EGLDisplay, EGLSurface) {
    return SDL_GL_SwapWindow(gWindow) ? EGL_TRUE : EGL_FALSE;
}

}  // extern "C"
