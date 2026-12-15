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
bool gFxaa = false;        // smooth edges in the finished picture (pcSetMsaa(1)), instead of MSAA
int gSamples = 0;          // MSAA of the world's framebuffer (the window itself has none)
float gScale = 1.0f;       // the world drawn at this fraction of the window's pixels, then scaled up (the player's setting)
float gEngineScale = 1.0f; // times the engine's own (auto resolution; the creator's 1.5x supersampling)

// The world's own framebuffer: drawn at gScale with gSamples, resolved, then stretched onto the window.
// Unused (the window is drawn into directly) at full size with no MSAA.
struct Target { GLuint fbo = 0, color = 0, depth = 0, resolveFbo = 0, resolveColor = 0, tex = 0; int w = 0, h = 0, samples = 0; } gT;   // tex: the colour, when FXAA reads it

void destroyTarget() {
    if (gT.fbo) glDeleteFramebuffers(1, &gT.fbo);
    if (gT.resolveFbo) glDeleteFramebuffers(1, &gT.resolveFbo);
    GLuint rbs[3] = {gT.color, gT.depth, gT.resolveColor};
    glDeleteRenderbuffers(3, rbs);
    if (gT.tex) glDeleteTextures(1, &gT.tex);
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

// FXAA (after Timothy Lottes' console version): where the brightness changes sharply, average along the edge.
// Drawn straight to the window, so it does the scaling too; the HUD comes after and stays sharp.
struct Fxaa { GLuint program = 0, vao = 0; GLint texel = -1, tex = -1; bool failed = false; } gF;
const char* kFxaaVertex = R"(#version 300 es
out highp vec2 uv;
void main() {
    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);   // one triangle over the window
    uv = p * 0.5 + 0.5;
    gl_Position = vec4(p, 0.0, 1.0);
}
)";
const char* kFxaaFragment = R"(#version 300 es
precision highp float;
in highp vec2 uv;
uniform sampler2D uTex;
uniform vec2 uTexel;
out vec4 outColor;
float luma(vec3 c) { return dot(c, vec3(0.299, 0.587, 0.114)); }
void main() {
    vec3 m = texture(uTex, uv).rgb;
    float lm = luma(m);
    float nw = luma(texture(uTex, uv + vec2(-0.5, 0.5) * uTexel).rgb), ne = luma(texture(uTex, uv + vec2(0.5, 0.5) * uTexel).rgb);
    float sw = luma(texture(uTex, uv + vec2(-0.5, -0.5) * uTexel).rgb), se = luma(texture(uTex, uv + vec2(0.5, -0.5) * uTexel).rgb);
    float lo = min(lm, min(min(nw, ne), min(sw, se))), hi = max(lm, max(max(nw, ne), max(sw, se)));
    if (hi - lo < max(0.04, hi * 0.125)) { outColor = vec4(m, 1.0); return; }   // no edge here: untouched
    vec2 dir = vec2((sw + se) - (nw + ne), (se + ne) - (sw + nw));   // along the edge
    float reduce = max((nw + ne + sw + se) * 0.03125, 0.0078125);
    dir = clamp(dir / (min(abs(dir.x), abs(dir.y)) + reduce), vec2(-8.0), vec2(8.0)) * uTexel;
    vec3 a = 0.5 * (texture(uTex, uv + dir * (1.0 / 3.0 - 0.5)).rgb + texture(uTex, uv + dir * (2.0 / 3.0 - 0.5)).rgb);
    vec3 b = a * 0.5 + 0.25 * (texture(uTex, uv - dir * 0.5).rgb + texture(uTex, uv + dir * 0.5).rgb);
    float lb = luma(b);
    outColor = vec4(lb < lo || lb > hi ? a : b, 1.0);
}
)";
bool fxaaReady() {
    if (gF.program) return true;
    if (gF.failed) return false;
    gF.failed = true;
    GLuint p = glCreateProgram();
    const GLenum kinds[2] = {GL_VERTEX_SHADER, GL_FRAGMENT_SHADER};
    const char* src[2] = {kFxaaVertex, kFxaaFragment};
    for (int i = 0; i < 2; i++) {
        GLuint s = glCreateShader(kinds[i]);
        glShaderSource(s, 1, &src[i], nullptr); glCompileShader(s);
        GLint ok = 0; glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512] = ""; glGetShaderInfoLog(s, sizeof log, nullptr, log); SDL_Log("PC: FXAA shader: %s", log); }
        glAttachShader(p, s); glDeleteShader(s);
    }
    glLinkProgram(p);
    GLint ok = 0; glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) { SDL_Log("PC: FXAA unavailable"); glDeleteProgram(p); return false; }
    gF.program = p; gF.texel = glGetUniformLocation(p, "uTexel"); gF.tex = glGetUniformLocation(p, "uTex");
    glGenVertexArrays(1, &gF.vao);   // empty: the corners come from gl_VertexID
    gF.failed = false;
    return true;
}
void drawFxaa(int ww, int wh) {
    GLint prog, vao, active, tex, vp[4];
    glGetIntegerv(GL_CURRENT_PROGRAM, &prog); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active); glGetIntegerv(GL_VIEWPORT, vp);
    GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST);
    glActiveTexture(GL_TEXTURE0); glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, ww, wh);
    glUseProgram(gF.program); glBindVertexArray(gF.vao);
    glBindTexture(GL_TEXTURE_2D, gT.tex);
    glUniform1i(gF.tex, 0); glUniform2f(gF.texel, 1.0f / gT.w, 1.0f / gT.h);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, (GLuint) tex); glActiveTexture((GLenum) active);
    glUseProgram((GLuint) prog); glBindVertexArray((GLuint) vao); glViewport(vp[0], vp[1], vp[2], vp[3]);
    if (depth) glEnable(GL_DEPTH_TEST);
    if (blend) glEnable(GL_BLEND);
    if (cull) glEnable(GL_CULL_FACE);
    if (scissor) glEnable(GL_SCISSOR_TEST);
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

// 0 none, 1 FXAA, 2/4/8 MSAA.
void pcSetMsaa(int samples) { gFxaa = samples == 1; gSamples = samples > 1 ? std::min(samples, 8) : 0; }
void pcSetRenderScale(float scale) { gScale = std::clamp(scale, 0.4f, 2.0f); }
float pcRenderScale() { return gScale; }
float pcSceneScale() { return std::clamp(gScale * gEngineScale, 0.4f, 2.0f); }
void pcSetEngineScale(float scale) { gEngineScale = std::clamp(scale, 0.4f, 2.0f); }

// Before the engine draws a frame: the world's framebuffer, made or remade to the size and MSAA wanted.
void pcBeginFrame() {
    int w, h; sceneSize(w, h);
    const bool fxaa = gFxaa && fxaaReady();
    if (fabsf(gScale * gEngineScale - 1.0f) < 0.001f && gSamples == 0 && !fxaa) {
        if (gT.fbo) destroyTarget();
        gSceneFramebuffer = 0;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, w, h);
        return;
    }
    if (!gT.fbo || gT.w != w || gT.h != h || gT.samples != gSamples || (gT.tex != 0) != fxaa) {
        destroyTarget();
        gT.w = w; gT.h = h; gT.samples = gSamples;
        glGenFramebuffers(1, &gT.fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, gT.fbo);
        if (fxaa) {
            GLint was; glGetIntegerv(GL_TEXTURE_BINDING_2D, &was);
            glGenTextures(1, &gT.tex);
            glBindTexture(GL_TEXTURE_2D, gT.tex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE); glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, gT.tex, 0);
            glBindTexture(GL_TEXTURE_2D, (GLuint) was);
        } else {
            gT.color = renderbuffer(gSamples, GL_RGBA8, w, h);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, gT.color);
        }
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
        SDL_Log("PC: world drawn at %dx%d, %s %d", w, h, fxaa ? "FXAA" : "MSAA", fxaa ? 1 : gSamples);
    }
    gSceneFramebuffer = gT.fbo;
    glBindFramebuffer(GL_FRAMEBUFFER, gT.fbo);
    glViewport(0, 0, w, h);   // the HUD and blits after the last frame left the window's
}

// After the engine's frame, before the HUD: the world onto the window.
void pcEndScene() {
    if (!gSceneFramebuffer) return;
    int ww, wh; SDL_GetWindowSizeInPixels(gWindow, &ww, &wh);
    if (gT.tex) { drawFxaa(ww, wh); return; }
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
