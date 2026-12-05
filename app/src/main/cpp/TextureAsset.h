#ifndef ANDROIDGLINVESTIGATIONS_TEXTUREASSET_H
#define ANDROIDGLINVESTIGATIONS_TEXTUREASSET_H

#include <memory>
#include <android/asset_manager.h>
#include <GLES3/gl3.h>
#include <string>
#include <vector>

class TextureAsset {
public:
    // Anisotropic filtering (up to 4x) on the bound, mipmapped texture.
    static void applyAnisotropy();

    /*!
     * Loads a texture asset from the assets/ directory
     * @param assetManager Asset manager to use
     * @param assetPath The path to the asset
     * @return a shared pointer to a texture asset, resources will be reclaimed when it's cleaned up
     */
    static std::shared_ptr<TextureAsset>
    loadAsset(AAssetManager *assetManager, const std::string &assetPath);

    /*!
     * Builds a flat-shaded placeholder texture directly in VRAM (no PNG/asset needed).
     * Used for the low-poly "blocky" stand-in models until real art is authored.
     * @return a shared pointer to a texture asset, resources will be reclaimed when it's cleaned up
     */
    static std::shared_ptr<TextureAsset>
    createSolidColor(uint8_t r, uint8_t g, uint8_t b, uint8_t a = 255);

    /*!
     * Uploads a hand/procedurally authored RGBA8 pixel buffer as a crisp, unfiltered
     * (nearest-sampled) texture - used for pixel-art sprite billboards and tile patterns.
     * @param pixels tightly packed RGBA8 data, width * height * 4 bytes, row 0 = top of image
     * @param repeat if true wraps with GL_REPEAT (for tiling ground textures) instead of clamping
     */
    static std::shared_ptr<TextureAsset>
    createFromPixels(const std::vector<uint8_t>& pixels, int width, int height, bool repeat = false);

    /*!
     * Decodes a still-encoded image (JPEG/PNG) held in memory - e.g. bytes pulled
     * directly out of a GLB's embedded image bufferView - and uploads it as a
     * mipmapped, linearly-filtered texture. Returns null on decode failure.
     */
    static std::shared_ptr<TextureAsset>
    createFromEncodedBytes(const unsigned char* data, size_t length);

    // Where createFromEncodedBytes looks for a ready-made ASTC copy of an image
    // (assets/texc/<fnv64>_<length>.rtx, made by tools/textures/make_texcache.py).
    // Set once the GL context exists; null = always decode the JPEG/PNG.
    static void setAssetManager(AAssetManager* mgr);
    static int compressedLoaded();   // how many textures came from the ASTC cache (for the log)

    ~TextureAsset();

    /*!
     * @return the texture id for use with OpenGL
     */
    constexpr GLuint getTextureID() const { return textureID_; }

private:
    inline TextureAsset(GLuint textureId) : textureID_(textureId) {}

    GLuint textureID_;
};

#endif //ANDROIDGLINVESTIGATIONS_TEXTUREASSET_H