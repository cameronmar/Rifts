#pragma once
// PC stand-in for Android's asset manager: the same calls, reading app/src/main/assets from disk
// (pc_assetRoot(), set by pc_main). A whole file is read on open; the engine reads whole files anyway.
#include <cstdio>
#include <cstddef>
#include <cstring>
#include <algorithm>
#include <string>
#include <vector>
#include <sys/types.h>

struct AAssetManager { int unused; };
struct AAsset { std::vector<char> data; size_t pos = 0; };
enum { AASSET_MODE_UNKNOWN = 0, AASSET_MODE_RANDOM = 1, AASSET_MODE_STREAMING = 2, AASSET_MODE_BUFFER = 3 };

inline std::string& pc_assetRoot() { static std::string root; return root; }
inline AAssetManager* pc_assetManager() { static AAssetManager m{0}; return &m; }

inline AAsset* AAssetManager_open(AAssetManager*, const char* name, int) {
    std::string path = pc_assetRoot() + "/" + name;
    FILE* f = fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    auto* a = new AAsset();
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n > 0) { a->data.resize((size_t) n); size_t got = fread(a->data.data(), 1, (size_t) n, f); a->data.resize(got); }
    fclose(f);
    return a;
}
inline off_t AAsset_getLength(AAsset* a) { return a ? (off_t) a->data.size() : 0; }
inline long long AAsset_getLength64(AAsset* a) { return a ? (long long) a->data.size() : 0; }
inline off_t AAsset_getRemainingLength(AAsset* a) { return a ? (off_t) (a->data.size() - a->pos) : 0; }
inline const void* AAsset_getBuffer(AAsset* a) { return a ? a->data.data() : nullptr; }
inline int AAsset_read(AAsset* a, void* buf, size_t count) {
    if (!a) return -1;
    size_t n = std::min(count, a->data.size() - a->pos);
    memcpy(buf, a->data.data() + a->pos, n); a->pos += n;
    return (int) n;
}
inline off_t AAsset_seek(AAsset* a, off_t offset, int whence) {
    if (!a) return -1;
    long long p = whence == SEEK_SET ? offset : whence == SEEK_CUR ? (long long) a->pos + offset : (long long) a->data.size() + offset;
    if (p < 0 || p > (long long) a->data.size()) return -1;
    a->pos = (size_t) p; return (off_t) p;
}
inline void AAsset_close(AAsset* a) { delete a; }
