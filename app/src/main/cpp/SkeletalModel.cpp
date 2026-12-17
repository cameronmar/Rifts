#include "SkeletalModel.h"

#define TINYGLTF_NO_STB_IMAGE
#define TINYGLTF_NO_STB_IMAGE_WRITE
#define TINYGLTF_NO_EXTERNAL_IMAGE
// GLBLoader.cpp already defines TINYGLTF_IMPLEMENTATION in the same binary,
// so this translation unit only needs the declarations.
#include "ThirdParty/tiny_gltf.h"
#include "ThirdParty/json.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include "AndroidOut.h"
#include "TextureAsset.h"
#include <EGL/egl.h>
#include <map>
#include <tuple>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>

namespace {

    // --- Minimal column-major 4x4 matrix math, local to this file. This does
    // not need to match the engine's own MVP convention (Utility.h) since the
    // result of every SkeletalModel matrix op is immediately collapsed back
    // into plain Vector3 positions/normals on the CPU - nothing here is ever
    // uploaded to the GPU as a matrix uniform.
    struct Mat4 {
        float m[16];

        static Mat4 identity() {
            Mat4 r{};
            for (float &f : r.m) f = 0.0f;
            r.m[0] = r.m[5] = r.m[10] = r.m[15] = 1.0f;
            return r;
        }

        static Mat4 fromColumnMajor16(const float *src) {
            Mat4 r{};
            for (int i = 0; i < 16; i++) r.m[i] = src[i];
            return r;
        }

        static Mat4 fromTRS(const Vector3 &t, const Quaternion &q, const Vector3 &s) {
            float x = q.x, y = q.y, z = q.z, w = q.w;
            float xx = x * x, yy = y * y, zz = z * z;
            float xy = x * y, xz = x * z, yz = y * z;
            float wx = w * x, wy = w * y, wz = w * z;

            // Rotation columns (row-listed per column).
            float r00 = 1 - 2 * (yy + zz), r10 = 2 * (xy + wz), r20 = 2 * (xz - wy);
            float r01 = 2 * (xy - wz), r11 = 1 - 2 * (xx + zz), r21 = 2 * (yz + wx);
            float r02 = 2 * (xz + wy), r12 = 2 * (yz - wx), r22 = 1 - 2 * (xx + yy);

            Mat4 out{};
            out.m[0] = r00 * s.x; out.m[1] = r10 * s.x; out.m[2] = r20 * s.x; out.m[3] = 0;
            out.m[4] = r01 * s.y; out.m[5] = r11 * s.y; out.m[6] = r21 * s.y; out.m[7] = 0;
            out.m[8] = r02 * s.z; out.m[9] = r12 * s.z; out.m[10] = r22 * s.z; out.m[11] = 0;
            out.m[12] = t.x; out.m[13] = t.y; out.m[14] = t.z; out.m[15] = 1;
            return out;
        }

        // a * b (apply b first, then a - standard column-major convention)
        static Mat4 multiply(const Mat4 &a, const Mat4 &b) {
            Mat4 r{};
            for (int col = 0; col < 4; col++) {
                for (int row = 0; row < 4; row++) {
                    float sum = 0.0f;
                    for (int k = 0; k < 4; k++) sum += a.m[k * 4 + row] * b.m[col * 4 + k];
                    r.m[col * 4 + row] = sum;
                }
            }
            return r;
        }

        Vector3 transformPoint(const Vector3 &p) const {
            return {
                    m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                    m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                    m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]
            };
        }

        Vector3 transformDirection(const Vector3 &d) const {
            return {
                    m[0] * d.x + m[4] * d.y + m[8] * d.z,
                    m[1] * d.x + m[5] * d.y + m[9] * d.z,
                    m[2] * d.x + m[6] * d.y + m[10] * d.z
            };
        }
    };

    Vector3 lerp(const Vector3 &a, const Vector3 &b, float t) {
        return {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t};
    }

    // Normalized-lerp: cheap, standard stand-in for slerp for per-frame
    // character animation (visually indistinguishable at these keyframe
    // densities/interpolation speeds).
    Quaternion nlerp(Quaternion a, const Quaternion &b, float t) {
        if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0.0f) {
            a.x = -a.x; a.y = -a.y; a.z = -a.z; a.w = -a.w;
        }
        Quaternion r{
                a.x + (b.x - a.x) * t,
                a.y + (b.y - a.y) * t,
                a.z + (b.z - a.z) * t,
                a.w + (b.w - a.w) * t
        };
        float len = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        if (len > 0.0001f) { r.x /= len; r.y /= len; r.z /= len; r.w /= len; }
        return r;
    }

    Vector3 sampleVec3Track(const std::vector<Vec3Key> &keys, const Vector3 &bindValue, float time) {
        if (keys.empty()) return bindValue;
        if (time <= keys.front().time) return keys.front().value;
        if (time >= keys.back().time) return keys.back().value;
        // The first key after time (keys are in time order), and the one before it.
        auto it = std::upper_bound(keys.begin(), keys.end(), time, [](float v, const Vec3Key &k) { return v < k.time; });
        size_t i = (size_t) (it - keys.begin()) - 1;
        float span = keys[i + 1].time - keys[i].time;
        float t = span > 0.0001f ? (time - keys[i].time) / span : 0.0f;
        return lerp(keys[i].value, keys[i + 1].value, t);
    }

    Quaternion sampleQuatTrack(const std::vector<QuatKey> &keys, const Quaternion &bindValue, float time) {
        if (keys.empty()) return bindValue;
        if (time <= keys.front().time) return keys.front().value;
        if (time >= keys.back().time) return keys.back().value;
        // The first key after time (keys are in time order), and the one before it.
        auto it = std::upper_bound(keys.begin(), keys.end(), time, [](float v, const QuatKey &k) { return v < k.time; });
        size_t i = (size_t) (it - keys.begin()) - 1;
        float span = keys[i + 1].time - keys[i].time;
        float t = span > 0.0001f ? (time - keys[i].time) / span : 0.0f;
        return nlerp(keys[i].value, keys[i + 1].value, t);
    }

    std::vector<float> readFloatAttribute(const tinygltf::Model &model, int accessorIndex, int numComponents) {
        std::vector<float> out;
        if (accessorIndex < 0) return out;
        const tinygltf::Accessor &accessor = model.accessors[accessorIndex];
        // Floats, or normalized unsigned bytes/shorts (gltfpack writes WEIGHTS_0 as bytes - before
        // 2026-11-25 these came back empty and the piece failed to load).
        int ct = accessor.componentType;
        bool unorm = accessor.normalized && (ct == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE || ct == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT);
        if (ct != TINYGLTF_COMPONENT_TYPE_FLOAT && !unorm) return out;
        const tinygltf::BufferView &bv = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        int stride = accessor.ByteStride(bv);
        if (stride <= 0) return out;
        size_t base = bv.byteOffset + accessor.byteOffset;

        out.resize(accessor.count * numComponents);
        for (size_t i = 0; i < accessor.count; i++) {
            const unsigned char *at = buf.data.data() + base + i * stride;
            for (int c = 0; c < numComponents; c++)
                out[i * numComponents + c] = ct == TINYGLTF_COMPONENT_TYPE_FLOAT ? reinterpret_cast<const float *>(at)[c]
                                           : ct == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT ? reinterpret_cast<const uint16_t *>(at)[c] / 65535.0f
                                           : at[c] / 255.0f;
        }
        return out;
    }

    // Reads JOINTS_0 (VEC4 of UNSIGNED_BYTE or UNSIGNED_SHORT, per glTF spec)
    // into flat uint8 indices - fine since these rigs use exactly 24 joints.
    // One channel of a color attribute (COLOR_0) as 0..1, whatever its
    // storage: float, or normalized unsigned byte/short.
    std::vector<float> readColorChannel(const tinygltf::Model &model, int accessorIndex, int channel) {
        std::vector<float> out;
        if (accessorIndex < 0) return out;
        const tinygltf::Accessor &accessor = model.accessors[accessorIndex];
        const tinygltf::BufferView &bv = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        int stride = accessor.ByteStride(bv);
        if (stride <= 0) return out;
        size_t base = bv.byteOffset + accessor.byteOffset;
        int components = accessor.type == TINYGLTF_TYPE_VEC4 ? 4 : 3;
        if (channel >= components) return out;
        out.resize(accessor.count);
        for (size_t i = 0; i < accessor.count; i++) {
            const unsigned char *src = buf.data.data() + base + i * stride;
            switch (accessor.componentType) {
                case TINYGLTF_COMPONENT_TYPE_FLOAT: out[i] = reinterpret_cast<const float *>(src)[channel]; break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: out[i] = reinterpret_cast<const uint16_t *>(src)[channel] / 65535.0f; break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: out[i] = src[channel] / 255.0f; break;
                default: out[i] = 0.0f; break;
            }
        }
        return out;
    }

    std::vector<uint8_t> readJointIndices(const tinygltf::Model &model, int accessorIndex) {
        std::vector<uint8_t> out;
        if (accessorIndex < 0) return out;
        const tinygltf::Accessor &accessor = model.accessors[accessorIndex];
        const tinygltf::BufferView &bv = model.bufferViews[accessor.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        int stride = accessor.ByteStride(bv);
        if (stride <= 0) return out;
        size_t base = bv.byteOffset + accessor.byteOffset;

        out.resize(accessor.count * 4);
        for (size_t i = 0; i < accessor.count; i++) {
            const unsigned char *src = buf.data.data() + base + i * stride;
            for (int c = 0; c < 4; c++) {
                if (accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE) {
                    out[i * 4 + c] = src[c];
                } else if (accessor.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT) {
                    out[i * 4 + c] = (uint8_t) reinterpret_cast<const uint16_t *>(src)[c];
                } else {
                    out[i * 4 + c] = 0;
                }
            }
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
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE: out[i] = *src; break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT: out[i] = *reinterpret_cast<const uint16_t *>(src); break;
                case TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT: out[i] = *reinterpret_cast<const uint32_t *>(src); break;
                default: out[i] = 0; break;
            }
        }
        return out;
    }

    // Gear pieces cut from one model all embed the same images: identical
    // bytes share one GL texture (per context - a new context's textures
    // are new objects).
    // Coarsest mip a character texture samples (2 = a quarter size).
    constexpr float kMaxCharacterMip = 2.0f;

    std::shared_ptr<TextureAsset> sharedTexture(const unsigned char *bytes, size_t length) {
        static std::map<std::tuple<EGLContext, size_t, uint64_t>, std::weak_ptr<TextureAsset>> cache;
        uint64_t h = 1469598103934665603ull;
        for (size_t i = 0; i < length; i++) h = (h ^ bytes[i]) * 1099511628211ull;
        auto key = std::make_tuple(eglGetCurrentContext(), length, h);
        if (auto hit = cache[key].lock()) return hit;
        auto tex = TextureAsset::createFromEncodedBytes(bytes, length);
        if (tex) {
            // Characters' UV islands sit edge to edge in their atlases: from
            // the 256-texel mip down, neighbouring islands blur together
            // (dark cracks along a face's seams), so stop at the 512 one.
            glBindTexture(GL_TEXTURE_2D, tex->getTextureID());
            glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_LOD, kMaxCharacterMip);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        cache[key] = tex;
        return tex;
    }

    // Which of a material's images: its colour, its normal map, or its occlusion/roughness/metal map
    // (glTF metallicRoughnessTexture: roughness in green, metal in blue; occlusion in red when the
    // material's occlusionTexture is the same image - tools/warden/add_orm.py packs them so).
    enum class MapKind { Color, Normal, Orm };

    std::shared_ptr<TextureAsset> loadMaterialTexture(const tinygltf::Model &model, int materialIndex, MapKind kind) {
        if (materialIndex < 0 || materialIndex >= (int) model.materials.size()) return nullptr;
        const tinygltf::Material &mat = model.materials[materialIndex];
        int texIndex = kind == MapKind::Normal ? mat.normalTexture.index
                     : kind == MapKind::Orm ? mat.pbrMetallicRoughness.metallicRoughnessTexture.index
                     : mat.pbrMetallicRoughness.baseColorTexture.index;
        if (texIndex < 0 || texIndex >= (int) model.textures.size()) return nullptr;
        int imgIndex = model.textures[texIndex].source;
        if (imgIndex < 0 || imgIndex >= (int) model.images.size()) return nullptr;
        const tinygltf::Image &img = model.images[imgIndex];
        if (img.bufferView < 0) return nullptr;

        const tinygltf::BufferView &bv = model.bufferViews[img.bufferView];
        const tinygltf::Buffer &buf = model.buffers[bv.buffer];
        return sharedTexture(buf.data.data() + bv.byteOffset, bv.byteLength);
    }

    bool parseGlb(AAssetManager *assetManager, const std::string &assetPath, tinygltf::Model &outModel) {
        AAsset *asset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
        if (!asset) {
            aout << "SkeletalModel: failed to open asset " << assetPath << std::endl;
            return false;
        }
        size_t size = AAsset_getLength(asset);
        std::vector<unsigned char> bytes(size);
        AAsset_read(asset, bytes.data(), size);
        AAsset_close(asset);

        tinygltf::TinyGLTF loader;
        // See the matching comment in GLBLoader.cpp: with TINYGLTF_NO_STB_IMAGE
        // defined, the default LoadImageData callback is null, which makes
        // tinygltf hard-fail parsing on any embedded image. This project always
        // decodes textures itself from the raw bufferView bytes, so this is a
        // deliberate no-op.
        loader.SetImageLoader([](tinygltf::Image *, const int, std::string *, std::string *,
                                  int, int, const unsigned char *, int, void *) { return true; }, nullptr);
        std::string err, warn;
        bool ok = loader.LoadBinaryFromMemory(&outModel, &err, &warn, bytes.data(), (unsigned int) bytes.size());
        if (!warn.empty()) aout << "SkeletalModel warning (" << assetPath << "): " << warn << std::endl;
        if (!ok) aout << "SkeletalModel: failed to parse " << assetPath << ": " << err << std::endl;
        return ok;
    }

    // Models parsed ahead on worker threads (SkeletalModel::prefetch): queued, being parsed, or parsed and
    // waiting to be taken. At most kAhead wait at once, so the parsed copies never pile up in memory.
    struct Prefetch {
        std::mutex m;
        std::condition_variable cv;
        std::deque<std::string> queue;
        std::set<std::string> parsing;
        std::map<std::string, std::unique_ptr<tinygltf::Model>> ready;
        bool closed = false;
        AAssetManager *assets = nullptr;
    };
    constexpr size_t kAhead = 12;
    Prefetch &prefetched() { static Prefetch p; return p; }

    bool loadGlb(AAssetManager *assetManager, const std::string &assetPath, tinygltf::Model &outModel) {
        Prefetch &p = prefetched();
        {
            std::unique_lock<std::mutex> lock(p.m);
            auto q = std::find(p.queue.begin(), p.queue.end(), assetPath);
            if (q != p.queue.end()) p.queue.erase(q);   // not reached yet: parse it here, now
            else {
                p.cv.wait(lock, [&] { return !p.parsing.count(assetPath); });
                auto it = p.ready.find(assetPath);
                if (it != p.ready.end()) {
                    outModel = std::move(*it->second);
                    p.ready.erase(it);
                    p.cv.notify_all();   // room for a worker to parse the next
                    return true;
                }
            }
        }
        return parseGlb(assetManager, assetPath, outModel);
    }


    // Extracts animations[animationIndex] of `model` into an AnimationClip,
    // keyed by node index via nodeToJoint (shared across every clip file for
    // a given character, since Warden/Orc rig exports use identical node
    // ordering).
    bool extractClip(const tinygltf::Model &model, const std::map<int, int> &nodeToJoint,
                      size_t jointCount, const std::string &clipName, AnimationClip &outClip,
                      int animationIndex = 0) {
        if (animationIndex < 0 || animationIndex >= (int) model.animations.size()) return false;
        const tinygltf::Animation &anim = model.animations[animationIndex];

        outClip.name = clipName;
        outClip.jointTracks.assign(jointCount, JointTrack{});
        float maxTime = 0.0f;

        for (const auto &channel : anim.channels) {
            auto it = nodeToJoint.find(channel.target_node);
            if (it == nodeToJoint.end()) continue; // targets a non-joint node (mesh/armature) - ignore
            int jointIdx = it->second;
            if (channel.sampler < 0 || channel.sampler >= (int) anim.samplers.size()) continue;
            const tinygltf::AnimationSampler &sampler = anim.samplers[channel.sampler];

            std::vector<float> times = readFloatAttribute(model, sampler.input, 1);
            if (times.empty()) continue;
            maxTime = std::max(maxTime, times.back());

            JointTrack &track = outClip.jointTracks[jointIdx];
            if (channel.target_path == "translation") {
                std::vector<float> vals = readFloatAttribute(model, sampler.output, 3);
                for (size_t i = 0; i < times.size() && i * 3 + 2 < vals.size(); i++) {
                    track.translations.push_back({times[i], {vals[i * 3], vals[i * 3 + 1], vals[i * 3 + 2]}});
                }
            } else if (channel.target_path == "scale") {
                std::vector<float> vals = readFloatAttribute(model, sampler.output, 3);
                for (size_t i = 0; i < times.size() && i * 3 + 2 < vals.size(); i++) {
                    track.scales.push_back({times[i], {vals[i * 3], vals[i * 3 + 1], vals[i * 3 + 2]}});
                }
            } else if (channel.target_path == "rotation") {
                std::vector<float> vals = readFloatAttribute(model, sampler.output, 4);
                for (size_t i = 0; i < times.size() && i * 4 + 3 < vals.size(); i++) {
                    track.rotations.push_back({times[i], {vals[i * 4], vals[i * 4 + 1], vals[i * 4 + 2], vals[i * 4 + 3]}});
                }
            }
        }

        outClip.duration = maxTime;
        return true;
    }

} // namespace

std::shared_ptr<SkeletalModel> SkeletalModel::load(
        AAssetManager *assetManager,
        const std::string &meshAssetPath,
        const std::string &meshClipName,
        const std::vector<ClipSource> &extraClips,
        uint8_t fallbackR, uint8_t fallbackG, uint8_t fallbackB,
        const std::vector<EmbeddedClip> &embeddedClips) {

    tinygltf::Model model;
    if (!loadGlb(assetManager, meshAssetPath, model)) return nullptr;

    if (model.meshes.empty() || model.meshes[0].primitives.empty() || model.skins.empty()) {
        aout << "SkeletalModel: " << meshAssetPath << " has no mesh/skin data" << std::endl;
        return nullptr;
    }

    const tinygltf::Primitive &prim = model.meshes[0].primitives[0];
    auto posIt = prim.attributes.find("POSITION");
    auto jointIt = prim.attributes.find("JOINTS_0");
    auto weightIt = prim.attributes.find("WEIGHTS_0");
    if (posIt == prim.attributes.end() || jointIt == prim.attributes.end() || weightIt == prim.attributes.end()) {
        aout << "SkeletalModel: " << meshAssetPath << " missing POSITION/JOINTS_0/WEIGHTS_0" << std::endl;
        return nullptr;
    }

    std::vector<float> positions = readFloatAttribute(model, posIt->second, 3);
    std::vector<float> uvs;
    auto uvIt = prim.attributes.find("TEXCOORD_0");
    if (uvIt != prim.attributes.end()) uvs = readFloatAttribute(model, uvIt->second, 2);
    std::vector<float> normals;
    auto normalIt = prim.attributes.find("NORMAL");
    if (normalIt != prim.attributes.end()) normals = readFloatAttribute(model, normalIt->second, 3);
    std::vector<uint8_t> jointIndices = readJointIndices(model, jointIt->second);
    std::vector<float> clothWeights, sleeveWeights, coverMasks, coverMasks2, coverMasks3, coverMasks4;
    auto colorIt = prim.attributes.find("COLOR_0");
    if (colorIt != prim.attributes.end()) {
        clothWeights = readColorChannel(model, colorIt->second, 0);
        sleeveWeights = readColorChannel(model, colorIt->second, 1);
        coverMasks = readColorChannel(model, colorIt->second, 2);
        coverMasks2 = readColorChannel(model, colorIt->second, 3);
    }
    auto color1It = prim.attributes.find("COLOR_1");
    if (color1It != prim.attributes.end()) {
        coverMasks3 = readColorChannel(model, color1It->second, 2);
        coverMasks4 = readColorChannel(model, color1It->second, 3);
    }
    std::vector<float> weights = readFloatAttribute(model, weightIt->second, 4);
    std::vector<uint32_t> indices = readIndices(model, prim.indices);

    size_t vertexCount = positions.size() / 3;
    if (vertexCount == 0 || indices.empty() || jointIndices.size() < vertexCount * 4 || weights.size() < vertexCount * 4) {
        aout << "SkeletalModel: " << meshAssetPath << " produced no usable skinned geometry" << std::endl;
        return nullptr;
    }

    auto result = std::make_shared<SkeletalModel>();

    // Bind-pose bounding box, for the same 2-units-tall/feet-at-y=0
    // normalization GLBLoader applies to static meshes - computed here from
    // the raw (unscaled) bind pose and re-applied as a final step after CPU
    // skinning each frame, so animated and static models sit consistently.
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
    result->normScale_ = 2.0f / height;
    result->normCenterX_ = (minX + maxX) * 0.5f;
    result->normMinY_ = minY;
    result->normCenterZ_ = (minZ + maxZ) * 0.5f;

    result->baseVertices_.reserve(vertexCount);
    for (size_t i = 0; i < vertexCount; i++) {
        SkinnedVertexSource v;
        v.position = {positions[i * 3], positions[i * 3 + 1], positions[i * 3 + 2]};
        v.uv = uvs.empty() ? Vector2{0, 0} : Vector2{uvs[i * 2], uvs[i * 2 + 1]};
        v.normal = normals.empty() ? Vector3{0, 1, 0} : Vector3{normals[i * 3], normals[i * 3 + 1], normals[i * 3 + 2]};
        for (int c = 0; c < 4; c++) {
            v.jointIndices[c] = jointIndices[i * 4 + c];
            v.jointWeights[c] = weights[i * 4 + c];
        }
        if (i < clothWeights.size()) v.clothWeight = clothWeights[i];
        if (i < sleeveWeights.size()) v.sleeveWeight = sleeveWeights[i];
        auto byte = [](float f) { return (uint32_t) std::lround(std::max(0.0f, std::min(1.0f, f)) * 255.0f); };
        if (i < coverMasks.size()) v.coverMask = byte(coverMasks[i]);
        if (i < coverMasks2.size()) v.coverMask |= byte(coverMasks2[i]) << 8;
        if (i < coverMasks3.size()) v.coverMask |= byte(coverMasks3[i]) << 16;
        if (i < coverMasks4.size()) v.coverMask |= byte(coverMasks4[i]) << 24;
        result->baseVertices_.push_back(v);
    }

    result->indices_ = std::make_shared<const std::vector<Index>>(indices.begin(), indices.end());

    result->texture_ = loadMaterialTexture(model, prim.material, MapKind::Color);
    result->normalTexture_ = loadMaterialTexture(model, prim.material, MapKind::Normal);
    result->ormTexture_ = loadMaterialTexture(model, prim.material, MapKind::Orm);
    if (result->ormTexture_ && prim.material >= 0 && prim.material < (int) model.materials.size()) {
        const tinygltf::Material &mat = model.materials[prim.material];
        result->ormHasOcclusion_ = mat.occlusionTexture.index >= 0
                && mat.occlusionTexture.index == mat.pbrMetallicRoughness.metallicRoughnessTexture.index;
    }
    result->ownTexture_ = result->texture_ != nullptr;
    if (!result->texture_) result->texture_ = TextureAsset::createSolidColor(fallbackR, fallbackG, fallbackB);

    // --- Skeleton: build joints_[] from skin.joints (node index list),
    // resolving each joint's parent via a whole-model node->children scan.
    const tinygltf::Skin &skin = model.skins[0];
    size_t jointCount = skin.joints.size();

    std::map<int, int> nodeToParent;
    for (int nodeIdx = 0; nodeIdx < (int) model.nodes.size(); nodeIdx++) {
        for (int child : model.nodes[nodeIdx].children) nodeToParent[child] = nodeIdx;
    }

    std::map<int, int> nodeToJoint; // glTF node index -> joints_ index
    for (int k = 0; k < (int) jointCount; k++) nodeToJoint[skin.joints[k]] = k;

    result->joints_.resize(jointCount);
    int armatureNodeIdx = -1;
    for (int k = 0; k < (int) jointCount; k++) {
        int nodeIdx = skin.joints[k];
        const tinygltf::Node &node = model.nodes[nodeIdx];
        Joint &j = result->joints_[k];
        j.name = node.name;

        auto parentIt = nodeToParent.find(nodeIdx);
        if (parentIt != nodeToParent.end() && nodeToJoint.count(parentIt->second)) {
            j.parent = nodeToJoint[parentIt->second];
        } else {
            j.parent = -1; // parent is outside the skin (e.g. the Armature root) - this is the skeleton root
            if (parentIt != nodeToParent.end()) armatureNodeIdx = parentIt->second;
        }

        j.bindTranslation = node.translation.size() == 3
                ? Vector3{(float) node.translation[0], (float) node.translation[1], (float) node.translation[2]}
                : Vector3{0, 0, 0};
        j.bindRotation = node.rotation.size() == 4
                ? Quaternion{(float) node.rotation[0], (float) node.rotation[1], (float) node.rotation[2], (float) node.rotation[3]}
                : Quaternion{};
        j.bindScale = node.scale.size() == 3
                ? Vector3{(float) node.scale[0], (float) node.scale[1], (float) node.scale[2]}
                : Vector3{1, 1, 1};
    }

    // The skeleton root's parent (e.g. "Armature") isn't itself a skin
    // joint, so it's never animated and never part of joints_/localMatrices
    // - but its bind transform (typically a non-identity scale) is baked
    // into the exported inverse bind matrices, so it must still be applied
    // as the implicit parent of the root joint when skinning.
    if (armatureNodeIdx >= 0) {
        const tinygltf::Node &armNode = model.nodes[armatureNodeIdx];
        result->armatureTranslation_ = armNode.translation.size() == 3
                ? Vector3{(float) armNode.translation[0], (float) armNode.translation[1], (float) armNode.translation[2]}
                : Vector3{0, 0, 0};
        result->armatureRotation_ = armNode.rotation.size() == 4
                ? Quaternion{(float) armNode.rotation[0], (float) armNode.rotation[1], (float) armNode.rotation[2], (float) armNode.rotation[3]}
                : Quaternion{};
        result->armatureScale_ = armNode.scale.size() == 3
                ? Vector3{(float) armNode.scale[0], (float) armNode.scale[1], (float) armNode.scale[2]}
                : Vector3{1, 1, 1};
    }

    // Inverse bind matrices: MAT4 accessor, already column-major per the
    // glTF spec, so this is a direct 16-float-per-joint copy.
    result->inverseBindMatrices_.assign(jointCount * 16, 0.0f);
    if (skin.inverseBindMatrices >= 0) {
        std::vector<float> flat = readFloatAttribute(model, skin.inverseBindMatrices, 16);
        if (flat.size() >= jointCount * 16) result->inverseBindMatrices_ = std::move(flat);
    }
    // Fallback to identity (no inverse-bind correction) if absent - shouldn't
    // happen for these exports, but keeps this from crashing on odd files.
    for (int k = 0; k < (int) jointCount; k++) {
        bool allZero = true;
        for (int i = 0; i < 16; i++) if (result->inverseBindMatrices_[k * 16 + i] != 0.0f) { allZero = false; break; }
        if (allZero) {
            result->inverseBindMatrices_[k * 16 + 0] = 1;
            result->inverseBindMatrices_[k * 16 + 5] = 1;
            result->inverseBindMatrices_[k * 16 + 10] = 1;
            result->inverseBindMatrices_[k * 16 + 15] = 1;
        }
    }

    // --- Animation clips: the mesh file's own clip, plus every extra
    // animation-only file merged in by shared node index.
    AnimationClip meshClip;
    if (!meshClipName.empty() && extractClip(model, nodeToJoint, jointCount, meshClipName, meshClip)) {
        result->clips_[meshClipName] = std::move(meshClip);
    }

    Mat4 armatureMatrix = Mat4::fromTRS(result->armatureTranslation_, result->armatureRotation_, result->armatureScale_);
    for (const auto &embedded : embeddedClips) {
        int animIndex = -1;
        for (int a = 0; a < (int) model.animations.size(); a++) {
            if (model.animations[a].name == embedded.animationName) { animIndex = a; break; }
        }
        AnimationClip clip;
        if (animIndex < 0 || !extractClip(model, nodeToJoint, jointCount, embedded.clipName, clip, animIndex)) {
            aout << "SkeletalModel: " << meshAssetPath << " has no animation named " << embedded.animationName << std::endl;
            continue;
        }
        // A stretch of the clip only: keys inside [start, end] shifted to
        // begin at 0, with the pose at each cut keyed so nothing pops.
        if (embedded.start > 0.0f || embedded.end > 0.0f) {
            float s = embedded.start, e = embedded.end > s ? std::min(embedded.end, clip.duration) : clip.duration;
            auto trimV = [&](std::vector<Vec3Key>& keys) {
                if (keys.empty()) return;
                Vector3 a = sampleVec3Track(keys, keys.front().value, s), b = sampleVec3Track(keys, keys.front().value, e);
                std::vector<Vec3Key> out{{0.0f, a}};
                for (const auto& k : keys) if (k.time > s && k.time < e) out.push_back({k.time - s, k.value});
                out.push_back({e - s, b});
                keys.swap(out);
            };
            auto trimQ = [&](std::vector<QuatKey>& keys) {
                if (keys.empty()) return;
                Quaternion a = sampleQuatTrack(keys, keys.front().value, s), b = sampleQuatTrack(keys, keys.front().value, e);
                std::vector<QuatKey> out{{0.0f, a}};
                for (const auto& k : keys) if (k.time > s && k.time < e) out.push_back({k.time - s, k.value});
                out.push_back({e - s, b});
                keys.swap(out);
            };
            for (auto& t : clip.jointTracks) { trimV(t.translations); trimQ(t.rotations); trimV(t.scales); }
            clip.duration = e - s;
        }
        // Markers (gs_styles.py writes them in the animation's extras),
        // moved with any trim.
        {
            const tinygltf::Value& ex = model.animations[animIndex].extras;
            float s = embedded.start;
            if (ex.IsObject() && ex.Has("events") && ex.Get("events").IsArray()) {
                const tinygltf::Value& list = ex.Get("events");
                for (size_t k = 0; k < list.ArrayLen(); k++) {
                    const tinygltf::Value& e = list.Get((int) k);
                    if (!e.IsObject() || !e.Has("name") || !e.Has("t")) continue;
                    const tinygltf::Value& tv = e.Get("t");
                    float t = (float) (tv.IsNumber() ? tv.GetNumberAsDouble() : 0.0) - s;
                    if (t < 0.0f || t > clip.duration + 1e-3f) continue;
                    clip.events.emplace_back(e.Get("name").Get<std::string>(), t);
                }
                std::stable_sort(clip.events.begin(), clip.events.end(),
                                 [](const auto& a, const auto& b) { return a.second < b.second; });
            }
            clip.polished = ex.IsObject() && ex.Has("polished");
            if (ex.IsObject() && ex.Has("guard") && ex.Get("guard").IsString()) clip.guard = ex.Get("guard").Get<std::string>();
        }
        // Root motion: the skeleton root (joints_[0]) carries the clip's
        // travel in its horizontal translation. Record that travel from the
        // first frame (through the armature transform, so it's in skinned
        // model space) and pin the root's XZ to its bind position, so the
        // clip plays in place over the character's actual origin - pinning
        // to the first frame instead would bake in wherever the clip
        // happens to start (Double_Combo_Attack opens 1.15m behind its rest
        // spot) as a constant visual offset.
        if (embedded.extractRootMotion && !clip.jointTracks.empty() && !clip.jointTracks[0].translations.empty()) {
            auto &keys = clip.jointTracks[0].translations;
            Vector3 start = keys.front().value;
            Vector3 bind = result->joints_[0].bindTranslation;
            for (auto &key : keys) {
                Vector3 delta = {key.value.x - start.x, 0.0f, key.value.z - start.z};
                Vector3 motion = armatureMatrix.transformDirection(delta);
                clip.rootMotion.push_back({key.time, {motion.x, 0.0f, motion.z}});
                key.value.x = bind.x;
                key.value.z = bind.z;
            }
        }
        result->clips_[embedded.clipName] = std::move(clip);
    }

    for (const auto &src : extraClips) {
        tinygltf::Model clipModel;
        if (!loadGlb(assetManager, src.assetPath, clipModel)) continue;
        AnimationClip clip;
        if (extractClip(clipModel, nodeToJoint, jointCount, src.clipName, clip)) {
            result->clips_[src.clipName] = std::move(clip);
        }
    }

    aout << "SkeletalModel: loaded " << meshAssetPath << " (" << vertexCount << " verts, "
         << jointCount << " joints, " << result->clips_.size() << " clips)" << std::endl;

    return result;
}

bool SkeletalModel::learn(const std::string &clipName, const SkeletalModel &from) {
    auto src = from.clips_.find(clipName);
    if (src == from.clips_.end() || clips_.count(clipName) || joints_.size() < from.joints_.size()) return false;
    for (size_t j = 0; j < from.joints_.size(); j++)
        if (joints_[j].name != from.joints_[j].name || joints_[j].parent != from.joints_[j].parent) return false;
    AnimationClip c = src->second;
    c.jointTracks.resize(joints_.size());
    // Each joint turns from its own rest as the other's turned from its. (Within 1 to 4 degrees of the maker's own retarget,
    // measured on the clips both have.) A joint at rest some other way altogether - the lizard's long neck - keeps how it
    // holds itself in its own blow.
    auto own = clips_.find("charged");
    for (size_t j = 0; j < from.joints_.size(); j++) {
        JointTrack &t = c.jointTracks[j];
        const Quaternion &a = from.joints_[j].bindRotation, &b = joints_[j].bindRotation;
        float same = std::fabs(a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w);
        if (j > 0 && same < 0.94f) {   // over 40 degrees apart
            t.rotations.clear();
            if (own != clips_.end()) t.rotations.push_back({0.0f, clipRotation("charged", (int) j, 0.0f)});
        } else {
            Quaternion turn = quatMul(b, Quaternion{-a.x, -a.y, -a.z, a.w});
            for (auto &k : t.rotations) k.value = quatMul(turn, k.value);
        }
        if (j > 0) { t.translations.clear(); t.scales.clear(); }   // its own bones' lengths
    }
    // The hips' travel, at its own height.
    const Vector3 &ha = from.joints_[0].bindTranslation, &hb = joints_[0].bindTranslation;
    float tall = std::fabs(ha.y) > 1e-4f ? hb.y / ha.y : 1.0f;
    if (!c.jointTracks.empty())
        for (auto &k : c.jointTracks[0].translations)
            k.value = {hb.x + (k.value.x - ha.x) * tall, k.value.y * tall, hb.z + (k.value.z - ha.z) * tall};
    for (auto &k : c.rootMotion) k.value = {k.value.x * tall, k.value.y * tall, k.value.z * tall};
    clips_[clipName] = std::move(c);
    learned_.insert(clipName);
    return true;
}

bool SkeletalModel::clipPolished(const std::string &clipName) const {
    auto it = clips_.find(clipName);
    return it != clips_.end() && it->second.polished;
}

float SkeletalModel::clipDuration(const std::string &clipName) const {
    auto it = clips_.find(clipName);
    return it != clips_.end() ? it->second.duration : 0.0f;
}

const std::vector<std::pair<std::string, float>>& SkeletalModel::clipEvents(const std::string &clipName) const {
    static const std::vector<std::pair<std::string, float>> kNone;
    auto it = clips_.find(clipName);
    return it != clips_.end() ? it->second.events : kNone;
}

float SkeletalModel::clipEvent(const std::string &clipName, const std::string &event, int nth) const {
    for (const auto& e : clipEvents(clipName))
        if (e.first == event && nth-- == 0) return e.second;
    return -1.0f;
}

Quaternion SkeletalModel::clipRotation(const std::string &clipName, int joint, float timeSeconds) const {
    if (joint < 0 || joint >= (int) joints_.size()) return Quaternion{};
    Quaternion r = joints_[joint].bindRotation;
    auto it = clips_.find(clipName);
    if (it == clips_.end() || joint >= (int) it->second.jointTracks.size()) return r;
    const AnimationClip &c = it->second;
    float t = c.duration > 0.0001f ? std::fmod(std::max(0.0f, timeSeconds), c.duration) : 0.0f;
    return sampleQuatTrack(c.jointTracks[joint].rotations, r, t);
}

std::string SkeletalModel::clipGuard(const std::string &clipName) const {
    auto it = clips_.find(clipName);
    return it != clips_.end() ? it->second.guard : std::string();
}

Vector3 SkeletalModel::rootMotion(const std::string &clipName, float timeSeconds) const {
    auto it = clips_.find(clipName);
    if (it == clips_.end() || it->second.rootMotion.empty()) return {0, 0, 0};
    float time = std::max(0.0f, std::min(timeSeconds, it->second.duration));
    return sampleVec3Track(it->second.rootMotion, {0, 0, 0}, time);
}

bool SkeletalModel::hasRootMotion(const std::string &clipName) const {
    auto it = clips_.find(clipName);
    return it != clips_.end() && !it->second.rootMotion.empty();
}

int SkeletalModel::jointIndex(const std::string &name) const {
    for (size_t k = 0; k < joints_.size(); k++) if (joints_[k].name == name) return (int) k;
    return -1;
}

bool SkeletalModel::loadSockets(AAssetManager *assetManager, const std::string &assetPath) {
    AAsset *asset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return false;
    std::string text((const char *) AAsset_getBuffer(asset), AAsset_getLength(asset));
    AAsset_close(asset);
    auto doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        aout << "Sockets: can't parse " << assetPath << std::endl;
        return false;
    }
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        const auto &s = it.value();
        if (!s.contains("joint") || !s.contains("matrix") || s["matrix"].size() != 16) continue;
        Socket sock;
        sock.joint = jointIndex(s["joint"].get<std::string>());
        if (sock.joint < 0) continue;
        for (int k = 0; k < 16; k++) sock.matrix[k] = s["matrix"][k].get<float>();
        if (s.contains("clipAdjust") && s["clipAdjust"].is_object()) {
            for (auto adj = s["clipAdjust"].begin(); adj != s["clipAdjust"].end(); ++adj) {
                if (adj.value().size() != 3) continue;
                sock.clipAdjustDeg[adj.key()] = {adj.value()[0].get<float>(), adj.value()[1].get<float>(), adj.value()[2].get<float>()};
            }
        }
        sockets_[it.key()] = sock;
    }
    aout << "Sockets: " << sockets_.size() << " from " << assetPath << std::endl;
    return !sockets_.empty();
}

Quaternion quatNlerp(Quaternion a, const Quaternion &b, float t) { return nlerp(a, b, t); }

Quaternion quatMul(const Quaternion &a, const Quaternion &b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
            a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
            a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
            a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}

Quaternion quatAxisAngle(const Vector3 &axis, float radians) {
    float s = std::sin(radians * 0.5f);
    return {axis.x * s, axis.y * s, axis.z * s, std::cos(radians * 0.5f)};
}

bool SkeletalModel::loadFingers(AAssetManager *assetManager, const std::string &assetPath) {
    AAsset *asset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return false;
    std::string text((const char *) AAsset_getBuffer(asset), AAsset_getLength(asset));
    AAsset_close(asset);
    auto doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.contains("joints")) return false;
    static const char *kSides[2] = {"Right", "Left"};
    static const char *kDigitNames[HandRig::kDigits] = {"Thumb", "Index", "Middle", "Ring", "Pinky"};
    HandRig rig;
    rig.firstJoint = (int) joints_.size();
    for (int h = 0; h < 2; h++) {
        for (int d = 0; d < HandRig::kDigits; d++) {
            for (int k = 0; k < 2; k++) {
                std::string name = std::string(kSides[h]) + kDigitNames[d] + (k ? "2" : "1");
                int j = jointIndex(name);
                if (j < 0 || !doc["joints"].contains(name)) return false;
                rig.joint[h][d][k] = j;
                rig.firstJoint = std::min(rig.firstJoint, j);
                const auto &a = doc["joints"][name]["axis"];
                if (k == 0) rig.axis[h][d] = {a[0].get<float>(), a[1].get<float>(), a[2].get<float>()};
            }
        }
    }
    hands_ = rig;
    aout << "Fingers: " << assetPath << " (joints from " << rig.firstJoint << ")" << std::endl;
    return true;
}

void SkeletalModel::reposeFrom(int first, const std::vector<float> &wearerJointMatrices, const PoseOverlay *overlay,
                               std::vector<float> &skinMatrices16) const {
    size_t n = joints_.size();
    if (first < 0 || (size_t) first >= n || wearerJointMatrices.size() < n * 16 || skinMatrices16.size() < n * 16)
        return;
    std::vector<Mat4> world(n);
    for (size_t k = first; k < n; k++) {
        const Joint &j = joints_[k];
        if (j.parent < 0) continue;
        Quaternion r = j.bindRotation;
        if (overlay && k < overlay->weight.size() && overlay->weight[k] > 0.0f)
            r = nlerp(r, overlay->rotation[k], overlay->weight[k]);
        Mat4 parent = j.parent < first ? Mat4::fromColumnMajor16(&wearerJointMatrices[j.parent * 16]) : world[j.parent];
        world[k] = Mat4::multiply(parent, Mat4::fromTRS(j.bindTranslation, r, j.bindScale));
        Mat4 skin = Mat4::multiply(world[k], Mat4::fromColumnMajor16(&inverseBindMatrices_[k * 16]));
        std::copy(skin.m, skin.m + 16, skinMatrices16.data() + k * 16);
    }
}

bool SkeletalModel::loadStances(AAssetManager *assetManager, const std::string &assetPath) {
    AAsset *asset = AAssetManager_open(assetManager, assetPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return false;
    std::string text((const char *) AAsset_getBuffer(asset), AAsset_getLength(asset));
    AAsset_close(asset);
    auto doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.is_object()) {
        aout << "Stances: can't parse " << assetPath << std::endl;
        return false;
    }
    for (auto it = doc.begin(); it != doc.end(); ++it) {
        const auto &st = it.value();
        if (!st.contains("joints") || !st["joints"].is_object()) continue;
        float w = st.value("weight", 1.0f);
        PoseOverlay ov;
        ov.rotation.resize(joints_.size());
        ov.weight.assign(joints_.size(), 0.0f);
        for (auto j = st["joints"].begin(); j != st["joints"].end(); ++j) {
            int k = jointIndex(j.key());
            if (k < 0 || j.value().size() != 4) continue;
            ov.rotation[k] = {j.value()[0].get<float>(), j.value()[1].get<float>(), j.value()[2].get<float>(),
                              j.value()[3].get<float>()};
            ov.weight[k] = w;
        }
        stances_[it.key()] = std::move(ov);
    }
    aout << "Stances: " << stances_.size() << " from " << assetPath << std::endl;
    return !stances_.empty();
}

Model SkeletalModel::buildSkinnedModel(const std::string &clipName, float timeSeconds,
                                       const std::string &fadeClip, float fadeTime, float fadeWeight,
                                       const PoseOverlay *overlay, float overlayWeight) const {
    std::vector<Vector3> positions, normals;
    skinRaw(clipName, timeSeconds, fadeClip, fadeTime, fadeWeight, positions, normals, nullptr, nullptr, overlay,
            overlayWeight);
    return assembleModel(positions, normals);
}

void SkeletalModel::poseSkinMatrices(const std::string &clipName, float timeSeconds,
                                     const std::string &fadeClip, float fadeTime, float fadeWeight,
                                     std::vector<float> &skinMatrices16,
                                     std::vector<Vector3> *jointOrigins,
                                     std::vector<float> *jointMatrices,
                                     const PoseOverlay *overlay, float overlayWeight) const {
    size_t jointCount = joints_.size();
    std::vector<Mat4> localMatrices(jointCount);

    auto clipOf = [this](const std::string &name) -> const AnimationClip * {
        auto it = clips_.find(name);
        return it != clips_.end() ? &it->second : nullptr;
    };
    const AnimationClip *clip = clipOf(clipName);
    const AnimationClip *fromClip = (fadeWeight > 0.0f && !fadeClip.empty()) ? clipOf(fadeClip) : nullptr;

    // Joint k's local TRS in `c` at `time` (looping), or its bind pose.
    auto samplePose = [this](const AnimationClip *c, size_t k, float time, Vector3 &t, Quaternion &r, Vector3 &s) {
        const Joint &j = joints_[k];
        t = j.bindTranslation; r = j.bindRotation; s = j.bindScale;
        if (!c || k >= c->jointTracks.size()) return;
        if (c->duration > 0.0001f) time = std::fmod(std::max(0.0f, time), c->duration);
        const JointTrack &track = c->jointTracks[k];
        t = sampleVec3Track(track.translations, t, time);
        r = sampleQuatTrack(track.rotations, r, time);
        s = sampleVec3Track(track.scales, s, time);
    };

    for (size_t k = 0; k < jointCount; k++) {
        Vector3 t, s;
        Quaternion r;
        samplePose(clip, k, timeSeconds, t, r, s);
        if (fromClip) {
            Vector3 ft, fs;
            Quaternion fr;
            samplePose(fromClip, k, fadeTime, ft, fr, fs);
            t = lerp(t, ft, fadeWeight);
            s = lerp(s, fs, fadeWeight);
            r = nlerp(r, fr, fadeWeight);
        }
        if (overlay && k < overlay->weight.size() && overlay->weight[k] * overlayWeight > 0.0f)
            r = nlerp(r, overlay->rotation[k], overlay->weight[k] * overlayWeight);
        if (overlay && k < overlay->add.size() && overlay->add[k].w < 0.99999f) r = quatMul(r, overlay->add[k]);
        localMatrices[k] = Mat4::fromTRS(t, r, s);
    }

    // The root joint's real parent in the source scene is the "Armature"
    // node (never itself a skin joint, so it has no entry in joints_/
    // localMatrices) - its bind transform is baked into the exported inverse
    // bind matrices, so it must be premultiplied here or the whole skeleton
    // ends up scaled by its inverse (see armatureScale_'s doc comment).
    Mat4 armatureMatrix = Mat4::fromTRS(armatureTranslation_, armatureRotation_, armatureScale_);

    std::vector<Mat4> worldMatrices(jointCount);
    for (size_t k = 0; k < jointCount; k++) {
        int parent = joints_[k].parent;
        worldMatrices[k] = (parent < 0) ? Mat4::multiply(armatureMatrix, localMatrices[k])
                                         : Mat4::multiply(worldMatrices[parent], localMatrices[k]);
    }

    if (jointMatrices) {
        // Column-major 4x4 per joint, raw skinned space (armature included):
        // maps a point in the joint's local space - where attachments like
        // sword.glb are authored - to the posed mesh.
        jointMatrices->resize(jointCount * 16);
        for (size_t k = 0; k < jointCount; k++) {
            std::copy(worldMatrices[k].m, worldMatrices[k].m + 16, jointMatrices->data() + k * 16);
        }
    }
    if (jointOrigins) {
        jointOrigins->resize(jointCount);
        for (size_t k = 0; k < jointCount; k++) {
            (*jointOrigins)[k] = {worldMatrices[k].m[12], worldMatrices[k].m[13], worldMatrices[k].m[14]};
        }
    }

    skinMatrices16.resize(jointCount * 16);
    for (size_t k = 0; k < jointCount; k++) {
        Mat4 invBind = Mat4::fromColumnMajor16(&inverseBindMatrices_[k * 16]);
        Mat4 skin = Mat4::multiply(worldMatrices[k], invBind);
        std::copy(skin.m, skin.m + 16, skinMatrices16.data() + k * 16);
    }
}

void SkeletalModel::skinRaw(const std::string &clipName, float timeSeconds,
                            const std::string &fadeClip, float fadeTime, float fadeWeight,
                            std::vector<Vector3> &positions, std::vector<Vector3> &normals,
                            std::vector<Vector3> *jointOrigins,
                            std::vector<float> *jointMatrices,
                            const PoseOverlay *overlay, float overlayWeight) const {
    std::vector<float> skin16;
    poseSkinMatrices(clipName, timeSeconds, fadeClip, fadeTime, fadeWeight, skin16, jointOrigins, jointMatrices,
                     overlay, overlayWeight);
    skinWith(skin16, positions, normals);
}

void SkeletalModel::skinWith(const std::vector<float> &skin16,
                             std::vector<Vector3> &positions, std::vector<Vector3> &normals) const {
    size_t jointCount = skin16.size() / 16;
    std::vector<Mat4> skinMatrices(jointCount);
    for (size_t k = 0; k < jointCount; k++) skinMatrices[k] = Mat4::fromColumnMajor16(&skin16[k * 16]);

    positions.resize(baseVertices_.size());
    normals.resize(baseVertices_.size());
    for (size_t i = 0; i < baseVertices_.size(); i++) {
        const auto &src = baseVertices_[i];
        Vector3 skinnedPos{0, 0, 0};
        Vector3 skinnedNormal{0, 0, 0};
        for (int c = 0; c < 4; c++) {
            float w = src.jointWeights[c];
            if (w <= 0.0f) continue;
            int j = src.jointIndices[c];
            if (j < 0 || j >= (int) jointCount) continue;
            Vector3 p = skinMatrices[j].transformPoint(src.position);
            Vector3 n = skinMatrices[j].transformDirection(src.normal);
            skinnedPos.x += p.x * w; skinnedPos.y += p.y * w; skinnedPos.z += p.z * w;
            skinnedNormal.x += n.x * w; skinnedNormal.y += n.y * w; skinnedNormal.z += n.z * w;
        }
        positions[i] = skinnedPos;
        normals[i] = skinnedNormal;
    }
}

Model SkeletalModel::assembleModel(const std::vector<Vector3> &positions, const std::vector<Vector3> &normals) const {
    return assembleModel(positions, normals, normOrigin(), normScale_);
}

Model SkeletalModel::assembleModel(const std::vector<Vector3> &positions, const std::vector<Vector3> &normals,
                                   Vector3 origin, float scale) const {
    std::vector<Vertex> outVertices;
    outVertices.reserve(baseVertices_.size());
    for (size_t i = 0; i < baseVertices_.size() && i < positions.size(); i++) {
        const Vector3 &skinnedPos = positions[i];
        const Vector3 &skinnedNormal = normals[i];
        float nlen = std::sqrt(skinnedNormal.x * skinnedNormal.x + skinnedNormal.y * skinnedNormal.y + skinnedNormal.z * skinnedNormal.z);
        Vector3 finalNormal = (nlen > 0.0001f)
                ? Vector3{skinnedNormal.x / nlen, skinnedNormal.y / nlen, skinnedNormal.z / nlen}
                : Vector3{0, 1, 0};

        Vector3 finalPos{
                (skinnedPos.x - origin.x) * scale,
                (skinnedPos.y - origin.y) * scale,
                (skinnedPos.z - origin.z) * scale
        };

        outVertices.emplace_back(finalPos, baseVertices_[i].uv, finalNormal);
    }

    return Model(std::move(outVertices), indices_, texture_);
}

void SkeletalModel::prefetch(AAssetManager *assetManager, const std::vector<std::string> &paths, int threads) {
    Prefetch &p = prefetched();
    {
        std::lock_guard<std::mutex> lock(p.m);
        if (p.assets || p.closed) return;   // once, as the app opens
        p.assets = assetManager;
        p.queue.assign(paths.begin(), paths.end());
    }
    for (int t = 0; t < threads; t++) std::thread([&p] {
        for (;;) {
            std::string path;
            {
                std::unique_lock<std::mutex> lock(p.m);
                p.cv.wait(lock, [&] { return p.closed || p.queue.empty() || p.ready.size() + p.parsing.size() < kAhead; });
                if (p.closed || p.queue.empty()) return;
                path = p.queue.front();
                p.queue.pop_front();
                p.parsing.insert(path);
            }
            auto model = std::make_unique<tinygltf::Model>();
            bool ok = parseGlb(p.assets, path, *model);
            {
                std::lock_guard<std::mutex> lock(p.m);
                p.parsing.erase(path);
                if (ok && !p.closed) p.ready[path] = std::move(model);
            }
            p.cv.notify_all();
        }
    }).detach();
}

void SkeletalModel::endPrefetch() {
    Prefetch &p = prefetched();
    std::lock_guard<std::mutex> lock(p.m);
    p.closed = true;
    for (const auto &q : p.queue) aout << "SkeletalModel: prefetch never reached " << q << std::endl;
    for (const auto &r : p.ready) aout << "SkeletalModel: prefetched but never loaded " << r.first << std::endl;
    p.queue.clear();
    p.ready.clear();
    p.cv.notify_all();
}
