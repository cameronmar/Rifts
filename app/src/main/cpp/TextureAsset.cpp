#include <cstring>
#include <cstdio>
#include <algorithm>
#include <android/imagedecoder.h>
#include "TextureAsset.h"
#include "AndroidOut.h"
#include "Utility.h"

std::shared_ptr<TextureAsset>
TextureAsset::loadAsset(AAssetManager *assetManager, const std::string &assetPath) {
    auto pAsset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!pAsset) {
        aout << "ERROR: Failed to open asset: " << assetPath << std::endl;
        return createSolidColor(255, 0, 255); // Magenta fallback
    }

    AImageDecoder *pAndroidDecoder = nullptr;
    auto result = AImageDecoder_createFromAAsset(pAsset, &pAndroidDecoder);
    if (result != ANDROID_IMAGE_DECODER_SUCCESS) {
        AAsset_close(pAsset);
        return createSolidColor(255, 0, 255);
    }

    // make sure we get 8 bits per channel out. RGBA order.
    AImageDecoder_setAndroidBitmapFormat(pAndroidDecoder, ANDROID_BITMAP_FORMAT_RGBA_8888);

    // Get the image header, to help set everything up
    const AImageDecoderHeaderInfo *pAndroidHeader = nullptr;
    pAndroidHeader = AImageDecoder_getHeaderInfo(pAndroidDecoder);

    // important metrics for sending to GL
    auto width = AImageDecoderHeaderInfo_getWidth(pAndroidHeader);
    auto height = AImageDecoderHeaderInfo_getHeight(pAndroidHeader);
    auto stride = AImageDecoder_getMinimumStride(pAndroidDecoder);

    // Get the bitmap data of the image
    auto upAndroidImageData = std::make_unique<std::vector<uint8_t>>(height * stride);
    auto decodeResult = AImageDecoder_decodeImage(
            pAndroidDecoder,
            upAndroidImageData->data(),
            stride,
            upAndroidImageData->size());
    assert(decodeResult == ANDROID_IMAGE_DECODER_SUCCESS);

    // Get an opengl texture
    GLuint textureId;
    glGenTextures(1, &textureId);
    glBindTexture(GL_TEXTURE_2D, textureId);

    // Clamp to the edge, you'll get odd results alpha blending if you don't
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    applyAnisotropy();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    // Load the texture into VRAM
    glTexImage2D(
            GL_TEXTURE_2D, // target
            0, // mip level
            GL_RGBA, // internal format, often advisable to use BGR
            width, // width of the texture
            height, // height of the texture
            0, // border (always 0)
            GL_RGBA, // format
            GL_UNSIGNED_BYTE, // type
            upAndroidImageData->data() // Data to upload
    );

    // generate mip levels. Not really needed for 2D, but good to do
    glGenerateMipmap(GL_TEXTURE_2D);

    // cleanup helpers
    AImageDecoder_delete(pAndroidDecoder);
    AAsset_close(pAsset);

    // Create a shared pointer so it can be cleaned up easily/automatically
    return std::shared_ptr<TextureAsset>(new TextureAsset(textureId));
}

std::shared_ptr<TextureAsset>
TextureAsset::createSolidColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
    // Small flat block of pixels is enough for a solid-color "voxel" material.
    constexpr int kSize = 4;
    std::vector<uint8_t> pixels(kSize * kSize * 4);
    for (int i = 0; i < kSize * kSize; ++i) {
        pixels[i * 4 + 0] = r;
        pixels[i * 4 + 1] = g;
        pixels[i * 4 + 2] = b;
        pixels[i * 4 + 3] = a;
    }

    GLuint textureId;
    glGenTextures(1, &textureId);
    glBindTexture(GL_TEXTURE_2D, textureId);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Nearest filtering keeps flat colors crisp instead of blurring at edges/mip levels.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, kSize, kSize, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    return std::shared_ptr<TextureAsset>(new TextureAsset(textureId));
}

void TextureAsset::applyAnisotropy() {
    // Sharp ground and cloth at the camera's grazing angle instead of a
    // mip-blurred smear. EXT_texture_filter_anisotropic is near-universal on
    // phones; without it this is a no-op.
    static float maxAniso = -1.0f;
    if (maxAniso < 0.0f) {
        const char* ext = (const char*) glGetString(GL_EXTENSIONS);
        maxAniso = 0.0f;
        if (ext && strstr(ext, "GL_EXT_texture_filter_anisotropic")) glGetFloatv(0x84FF, &maxAniso);
    }
    if (maxAniso >= 2.0f) glTexParameterf(GL_TEXTURE_2D, 0x84FE, std::min(maxAniso, 8.0f));   // MAX_ANISOTROPY_EXT (8: the ground stays sharp further off)
}

namespace {
    AAssetManager* gTexAssets = nullptr;
    int gCompressedLoaded = 0;

    bool astcSupported() {
        static int ok = -1;
        if (ok < 0) {
            const char* ext = (const char*) glGetString(GL_EXTENSIONS);
            GLint major = 0, minor = 0;
            glGetIntegerv(GL_MAJOR_VERSION, &major);
            glGetIntegerv(GL_MINOR_VERSION, &minor);
            // ES 3.2 has ASTC in core; desktop OpenGL 4.x (the PC's native driver) doesn't, whatever its number.
            const char* ver = (const char*) glGetString(GL_VERSION);
            bool es = ver && strncmp(ver, "OpenGL ES", 9) == 0;
            ok = (ext && strstr(ext, "GL_KHR_texture_compression_astc_ldr")) || (es && (major > 3 || (major == 3 && minor >= 2)));
            aout << "TextureAsset: ASTC " << (ok ? "supported" : "NOT supported - decoding JPEG/PNG") << std::endl;
        }
        return ok == 1;
    }

    // .rtx: "RTX1", u8 blockX, u8 blockY, u16 mips, then per mip u32 w, u32 h, u32 bytes, data.
    GLuint loadCompressedCopy(const unsigned char* data, size_t length) {
        if (!gTexAssets || !astcSupported()) return 0;
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < length; i++) h = (h ^ data[i]) * 1099511628211ull;
        char name[64];
        snprintf(name, sizeof(name), "texc/%016llx_%zu.rtx", (unsigned long long) h, length);
        AAsset* a = AAssetManager_open(gTexAssets, name, AASSET_MODE_BUFFER);
        if (!a) return 0;
        const auto* p = (const unsigned char*) AAsset_getBuffer(a);
        size_t n = AAsset_getLength(a);
        auto u32 = [&](size_t o) { uint32_t v; memcpy(&v, p + o, 4); return v; };
        GLuint id = 0;
        if (p && n >= 8 && memcmp(p, "RTX1", 4) == 0) {
            int bx = p[4], by = p[5], mips = p[6] | (p[7] << 8);
            GLenum fmt = bx == 4 && by == 4 ? 0x93B0 : bx == 5 && by == 5 ? 0x93B2
                       : bx == 6 && by == 6 ? 0x93B4 : bx == 8 && by == 8 ? 0x93B7 : 0;
            if (fmt && mips > 0) {
                glGenTextures(1, &id);
                glBindTexture(GL_TEXTURE_2D, id);
                size_t o = 8;
                int level = 0;
                for (; level < mips && o + 12 <= n; level++) {
                    uint32_t w = u32(o), hh = u32(o + 4), sz = u32(o + 8);
                    o += 12;
                    if (o + sz > n) break;
                    glCompressedTexImage2D(GL_TEXTURE_2D, level, fmt, w, hh, 0, sz, p + o);
                    o += sz;
                }
                if (level != mips || glGetError() != GL_NO_ERROR) {
                    aout << "TextureAsset: bad compressed copy " << name << " - decoding instead" << std::endl;
                    glDeleteTextures(1, &id);
                    id = 0;
                } else {
                    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, mips - 1);
                    gCompressedLoaded++;
                }
            }
        }
        AAsset_close(a);
        return id;
    }
}

void TextureAsset::setAssetManager(AAssetManager* mgr) { gTexAssets = mgr; }
int TextureAsset::compressedLoaded() { return gCompressedLoaded; }

std::shared_ptr<TextureAsset>
TextureAsset::createFromEncodedBytes(const unsigned char* data, size_t length) {
    if (GLuint id = loadCompressedCopy(data, length)) {
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        applyAnisotropy();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        return std::shared_ptr<TextureAsset>(new TextureAsset(id));
    }
    AImageDecoder *pDecoder = nullptr;
    auto result = AImageDecoder_createFromBuffer(data, length, &pDecoder);
    if (result != ANDROID_IMAGE_DECODER_SUCCESS) {
        aout << "ERROR: Failed to decode in-memory image (code " << result << ")" << std::endl;
        return createSolidColor(255, 0, 255); // Magenta fallback
    }

    AImageDecoder_setAndroidBitmapFormat(pDecoder, ANDROID_BITMAP_FORMAT_RGBA_8888);

    const AImageDecoderHeaderInfo *pHeader = AImageDecoder_getHeaderInfo(pDecoder);
    auto width = AImageDecoderHeaderInfo_getWidth(pHeader);
    auto height = AImageDecoderHeaderInfo_getHeight(pHeader);
    auto stride = AImageDecoder_getMinimumStride(pDecoder);

    std::vector<uint8_t> imageData(height * stride);
    auto decodeResult = AImageDecoder_decodeImage(pDecoder, imageData.data(), stride, imageData.size());
    AImageDecoder_delete(pDecoder);
    if (decodeResult != ANDROID_IMAGE_DECODER_SUCCESS) {
        aout << "ERROR: Failed to decode pixels for in-memory image (code " << decodeResult << ")" << std::endl;
        return createSolidColor(255, 0, 255);
    }

    GLuint textureId;
    glGenTextures(1, &textureId);
    glBindTexture(GL_TEXTURE_2D, textureId);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    applyAnisotropy();
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, imageData.data());
    glGenerateMipmap(GL_TEXTURE_2D);

    return std::shared_ptr<TextureAsset>(new TextureAsset(textureId));
}

std::shared_ptr<TextureAsset>
TextureAsset::createFromPixels(const std::vector<uint8_t>& pixels, int width, int height, bool repeat) {
    GLuint textureId;
    glGenTextures(1, &textureId);
    glBindTexture(GL_TEXTURE_2D, textureId);

    GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
    // Nearest filtering keeps pixel-art sprites crisp instead of blurring at edges/mip levels.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);

    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    return std::shared_ptr<TextureAsset>(new TextureAsset(textureId));
}

TextureAsset::~TextureAsset() {
    // return texture resources
    glDeleteTextures(1, &textureID_);
    textureID_ = 0;
}