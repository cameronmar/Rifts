// RIFTS_GL=angle: the engine's OpenGL ES goes through ANGLE (Direct3D 11), whose own EGL takes the window.
// Kept as the fallback for a PC whose OpenGL driver can't run the native build.
struct SDL_Window;
void pcGlNativeSetup(int) {}
void pcGlNativeSetWindow(SDL_Window*) {}
const char* pcGlBackend() { return "ANGLE (Direct3D 11)"; }
// ANGLE draws straight into its window surface: MSAA is fixed when it starts (Renderer::msaaSamples_), no scaling.
void pcSetMsaa(int) {}
void pcSetRenderScale(float) {}
float pcRenderScale() { return 1.0f; }
void pcBeginFrame() {}
void pcEndScene() {}
void pcSetVsync(int) {}
int pcVsync() { return 1; }
void pcSetEngineScale(float) {}
float pcSceneScale() { return 1.0f; }
