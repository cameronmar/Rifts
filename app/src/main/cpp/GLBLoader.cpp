#include "GLBLoader.h"

#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE
#define TINYGLTF_IMPLEMENTATION
#include "ThirdParty/tiny_gltf.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include "AndroidOut.h"
#include "TextureAsset.h"

namespace {
    // Reads a FLOAT accessor (VEC2/VEC3) into a flat vector, honoring byteStride
    // so interleaved vertex buffers are handled correctly.
    std::vector<float> readFloatAttribute(const tinygltf::Model &model, int accessorIndex, int numComponents) {
        std::vector<float> out;
        if (accessorIndex < 0) return out;
        const tinygltf::Accessor &accessor = model.accessors[accessorIndex];
        if (accessor.componentType != TINYGLTF_COMPONENT_TYPE_FLOAT) return out;
        const tinygltf::BufferView &bv = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        int stride = accessor.ByteStride(bv);
        if (stride <= 0) return out;
        size_t base = bv.byteOffset + accessor.byteOffset;

        out.resize(accessor.count * numComponents);
        for (size_t i = 0; i < accessor.count; i++) {
            const auto *src = reinterpret_cast<const float *>(buf.data.data() + base + i * stride);
            for (int c = 0; c < numComponents; c++) out[i * numComponents + c] = src[c];
        }
        return out;
    }

    std::vector<uint32_t> readIndices(const tinygltf::Model &model, int accessorIndex) {
        std::vector<uint32_t> out;
        if (accessorIndex < 0) return out;
        const tinygltf::Accessor &accessor = model.accessors[accessorIndex];
        const tinygltf::BufferView &bv = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        int stride = accessor.ByteStride(bv);
        if (stride <= 0) return out;
        size_t base = bv.byteOffset + accessor.byteOffset;

        out.resize(accessor.count);
        for (size_t i = 0; i < accessor.count; i++) {
            const unsigned char *src = buf.data.data() + base + i * stride;
            switch (accessor.componentType) {
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE:
                    out[i] = *src;
                    break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT:
                    out[i] = *reinterpret_cast<const uint16_t *>(src);
                    break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT:
                    out[i] = *reinterpret_cast<const uint32_t *>(src);
                    break;
                default:
                    out[i] = 0;
                    break;
            }
        }
        return out;
    }

    // Pulls the raw (still-encoded) bytes for an embedded image straight out of
    // its bufferView - tinygltf is configured with STB disabled so it never
    // attempts to decode pixels itself; we hand those bytes to TextureAsset,
    // which decodes via the platform's AImageDecoder (same path as PNG assets).
    std::shared_ptr<TextureAsset> loadBaseColorTexture(const tinygltf::Model &model, int materialIndex) {
        if (materialIndex < 0 || materialIndex >= (int) model.materials.size()) return nullptr;
        const tinygltf::Material &mat = model.materials[materialIndex];
        int texIndex = mat.pbrMetallicRoughness.baseColorTexture.index;
        if (texIndex < 0 || texIndex >= (int) model.textures.size()) return nullptr;
        int imgIndex = model.textures[texIndex].source;
        if (imgIndex < 0 || imgIndex >= (int) model.images.size()) return nullptr;
        const tinygltf::Image &img = model.images[imgIndex];
        if (img.bufferView < 0) return nullptr;

        const tinygltf::BufferView &bv = model.bufferViews[img.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        return TextureAsset::createFromEncodedBytes(buf.data.data() + bv.byteOffset, bv.byteLength);
    }
}

std::shared_ptr<Model> GLBLoader::load(AAssetManager *assetManager, const std::string &assetPath,
                                        uint8_t fallbackR, uint8_t fallbackG, uint8_t fallbackB,
                                        bool normalize) {
    AAsset *asset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) {
        aout << "GLBLoader: failed to open asset " << assetPath << std::endl;
        return nullptr;
    }
    size_t size = AAsset_getLength(asset);
    std::vector<unsigned char> bytes(size);
    AAsset_read(asset, bytes.data(), size);
    AAsset_close(asset);

    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    // With TINYGLTF_NO_STB_IMAGE defined, tinygltf's default LoadImageData
    // callback is null, which makes it hard-fail parsing on any embedded
    // image instead of just skipping pixel decode. We decode the base-color
    // texture ourselves from the raw bufferView bytes below, so this is a
    // deliberate no-op - it just needs to return true.
    loader.SetImageLoader([](tinygltf::Image *, const int, std::string *, std::string *,
                              int, int, const unsigned char *, int, void *) { return true; }, nullptr);
    std::string err, warn;
    bool ok = loader.LoadBinaryFromMemory(&model, &err, &warn, bytes.data(), (unsigned int) bytes.size());
    if (!warn.empty()) aout << "GLBLoader warning (" << assetPath << "): " << warn << std::endl;
    if (!ok) {
        aout << "GLBLoader: failed to parse " << assetPath << ": " << err << std::endl;
        return nullptr;
    }
    if (model.meshes.empty() || model.meshes[0].primitives.empty()) {
        aout << "GLBLoader: " << assetPath << " has no mesh primitives" << std::endl;
        return nullptr;
    }

    const tinygltf::Primitive &prim = model.meshes[0].primitives[0];
    auto posIt = prim.attributes.find("POSITION");
    if (posIt == prim.attributes.end()) {
        aout << "GLBLoader: " << assetPath << " primitive has no POSITION attribute" << std::endl;
        return nullptr;
    }

    std::vector<float> positions = readFloatAttribute(model, posIt->second, 3);
    std::vector<float> uvs;
    auto uvIt = prim.attributes.find("TEXCOORD_0");
    if (uvIt != prim.attributes.end()) uvs = readFloatAttribute(model, uvIt->second, 2);
    std::vector<float> normals;
    auto normalIt = prim.attributes.find("NORMAL");
    if (normalIt != prim.attributes.end()) normals = readFloatAttribute(model, normalIt->second, 3);
    std::vector<uint32_t> indices = readIndices(model, prim.indices);

    size_t vertexCount = positions.size() / 3;
    if (vertexCount == 0 || indices.empty()) {
        aout << "GLBLoader: " << assetPath << " produced no usable geometry" << std::endl;
        return nullptr;
    }

    // Normalize into a consistent unit footprint: 2 units tall, centered on
    // X/Z, feet resting on y=0 - so every loaded model drops into the world
    // the same way regardless of the source scan's arbitrary scale/pivot.
    float minX = std::numeric_limits<float>::max(), maxX = -std::numeric_limits<float>::max();
    float minY = std::numeric_limits<float>::max(), maxY = -std::numeric_limits<float>::max();
    float minZ = std::numeric_limits<float>::max(), maxZ = -std::numeric_limits<float>::max();
    for (size_t i = 0; i < vertexCount; i++) {
        float x = positions[i * 3 + 0], y = positions[i * 3 + 1], z = positions[i * 3 + 2];
        minX = std::min(minX, x); maxX = std::max(maxX, x);
        minY = std::min(minY, y); maxY = std::max(maxY, y);
        minZ = std::min(minZ, z); maxZ = std::max(maxZ, z);
    }
    float height = std::max(0.0001f, maxY - minY);
    float scale = 2.0f / height;
    float centerX = (minX + maxX) * 0.5f;
    float centerY = (minY + maxY) * 0.5f;
    float centerZ = (minZ + maxZ) * 0.5f;
    if (!normalize) { scale = 1.0f; centerX = centerZ = 0.0f; minY = 0.0f; }

    std::vector<Vertex> vertices;
    vertices.reserve(vertexCount);
    for (size_t i = 0; i < vertexCount; i++) {
        float px = positions[i * 3 + 0], py = positions[i * 3 + 1], pz = positions[i * 3 + 2];
        Vector3 pos = {(px - centerX) * scale, (py - minY) * scale, (pz - centerZ) * scale};
        Vector2 uv = uvs.empty() ? Vector2{0, 0} : Vector2{uvs[i * 2 + 0], uvs[i * 2 + 1]};

        Vector3 normal;
        if (!normals.empty()) {
            normal = {normals[i * 3 + 0], normals[i * 3 + 1], normals[i * 3 + 2]};
        } else {
            // No NORMAL attribute (e.g. the geometry-only orc scan) - approximate
            // with an outward-from-center pseudo-normal so it still picks up
            // directional shading instead of going flat.
            Vector3 out = {px - centerX, py - centerY, pz - centerZ};
            float len = std::sqrt(out.x * out.x + out.y * out.y + out.z * out.z);
            normal = (len > 0.0001f) ? Vector3{out.x / len, out.y / len, out.z / len} : Vector3{0, 1, 0};
        }
        vertices.emplace_back(pos, uv, normal);
    }

    std::vector<Index> meshIndices;
    meshIndices.reserve(indices.size());
    for (uint32_t idx : indices) meshIndices.push_back((Index) idx);

    std::shared_ptr<TextureAsset> texture = loadBaseColorTexture(model, prim.material);
    if (!texture) texture = TextureAsset::createSolidColor(fallbackR, fallbackG, fallbackB);

    return std::make_shared<Model>(vertices, meshIndices, texture);
}
