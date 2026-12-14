// The PC's stand-ins for the Android calls the engine makes (pc/shim/): image decoding on
// stb_image, the window's size from Win32.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <cstring>
#include <string>
#include <vector>
#include <android/imagedecoder.h>
#include <android/native_window.h>

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#include "stb_image.h"

int AImageDecoder_createFromBuffer(const void* buffer, size_t length, AImageDecoder** out) {
    *out = nullptr;
    if (!buffer || !length) return ANDROID_IMAGE_DECODER_BAD_PARAMETER;
    int w = 0, h = 0, n = 0;
    unsigned char* px = stbi_load_from_memory((const stbi_uc*) buffer, (int) length, &w, &h, &n, 4);
    if (!px) return ANDROID_IMAGE_DECODER_ERROR;
    // Android's decoder premultiplies the alpha unless told not to, and the engine never tells it:
    // do the same, so blending looks as it does on the phone.
    if (n == 4 || n == 2) {
        for (size_t i = 0, e = (size_t) w * h * 4; i < e; i += 4) {
            unsigned a = px[i + 3];
            if (a == 255) continue;
            px[i] = (unsigned char) ((px[i] * a + 127) / 255);
            px[i + 1] = (unsigned char) ((px[i + 1] * a + 127) / 255);
            px[i + 2] = (unsigned char) ((px[i + 2] * a + 127) / 255);
        }
    }
    auto* d = new AImageDecoder();
    d->info.width = w; d->info.height = h; d->pixels = px;
    *out = d;
    return ANDROID_IMAGE_DECODER_SUCCESS;
}

int AImageDecoder_decodeImage(AImageDecoder* d, void* pixels, size_t stride, size_t size) {
    if (!d || !d->pixels) return ANDROID_IMAGE_DECODER_ERROR;
    size_t row = (size_t) d->info.width * 4;
    if (stride < row || size < stride * (d->info.height - 1) + row) return ANDROID_IMAGE_DECODER_BAD_PARAMETER;
    for (int y = 0; y < d->info.height; y++)
        memcpy((unsigned char*) pixels + y * stride, d->pixels + y * row, row);
    return ANDROID_IMAGE_DECODER_SUCCESS;
}

void AImageDecoder_delete(AImageDecoder* d) {
    if (!d) return;
    stbi_image_free(d->pixels);
    delete d;
}

int32_t ANativeWindow_getWidth(ANativeWindow* w) {
    RECT r{}; GetClientRect((HWND) w, &r); return r.right - r.left;
}
int32_t ANativeWindow_getHeight(ANativeWindow* w) {
    RECT r{}; GetClientRect((HWND) w, &r); return r.bottom - r.top;
}

bool pcStartProcess(const std::string& commandLine) {
    STARTUPINFOA si{}; si.cb = sizeof(si); PROCESS_INFORMATION pi{};
    std::vector<char> line(commandLine.begin(), commandLine.end()); line.push_back(0);
    if (!CreateProcessA(nullptr, line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}
unsigned long pcProcessId() { return GetCurrentProcessId(); }
// A relaunched copy waits here for the one that started it to be gone: two games loading at once is twice the memory.
void pcWaitForProcess(unsigned long pid, int ms) {
    HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, (DWORD) pid);
    if (!h) return;   // already gone
    WaitForSingleObject(h, (DWORD) ms);
    CloseHandle(h);
}
bool pcIsDir(const std::string& path) {
    DWORD a = GetFileAttributesA(path.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
std::string pcExePath() {
    char exe[MAX_PATH]; GetModuleFileNameA(nullptr, exe, MAX_PATH); return exe;
}

// The game keeps ahead of the desktop's background work (a sync client, a browser): its frames fit 16.7 ms on
// average, but a thread the scheduler set aside for a few ms missed the refresh (15 Dec: 30-45 of 120 frames
// late at 1080p, every stage of the frame twice as long). Above normal, not high: input and the desktop stay
// responsive. The 1 ms timer makes the pacer's waits wake on time.
#include <mmsystem.h>
void pcRaisePriority() {
    SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_ABOVE_NORMAL);
    timeBeginPeriod(1);
}

