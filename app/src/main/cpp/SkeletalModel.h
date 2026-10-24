#ifndef RIFTS_SKELETALMODEL_H
#define RIFTS_SKELETALMODEL_H

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <android/asset_manager.h>
#include "Model.h"

// A rigged, animated character (Warden/Orc-style Mixamo export): one skinned
// mesh + skeleton, driven by any number of named animation clips (idle/walk/
// run/attack/hit-react). Skinning is done on the CPU each frame into a plain
// Model snapshot, so it can be drawn through the existing unlit/lit Shader
// and renderModel() path unchanged - no second shader program or new GL
// vertex attributes required.
struct Quaternion {
    float x = 0, y = 0, z = 0, w = 1;
};

struct SkinnedVertexSource {
    Vector3 position{};
    Vector2 uv{};
    Vector3 normal{0, 1, 0};
    uint8_t jointIndices[4] = {0, 0, 0, 0};
    float jointWeights[4] = {0, 0, 0, 0};
};

struct Joint {
    std::string name;
    int parent = -1; // index into SkeletalModel::joints_, -1 = skeleton root
    Vector3 bindTranslation{0, 0, 0};
    Quaternion bindRotation{};
    Vector3 bindScale{1, 1, 1};
};

struct Vec3Key {
    float time;
    Vector3 value;
};

struct QuatKey {
    float time;
    Quaternion value;
};

struct JointTrack {
    std::vector<Vec3Key> translations;
    std::vector<QuatKey> rotations;
    std::vector<Vec3Key> scales;
};

struct AnimationClip {
    std::string name;
    float duration = 0.0f;
    std::vector<JointTrack> jointTracks; // indexed same as SkeletalModel::joints_
};

// One extra animation-only source file to merge into a SkeletalModel, keyed
// by the clip name it should be stored under (e.g. {"walk", "warden-rig Walking.glb"}).
struct ClipSource {
    std::string clipName;
    std::string assetPath;
};

class SkeletalModel {
public:
    // meshAssetPath supplies the mesh, skin, bind pose, texture, and its own
    // animation clip (stored as meshClipName, typically "idle"). extraClips
    // are animation-only files sharing the identical node/joint layout (true
    // for every Warden/Orc clip export in this project) - only their
    // animations[0] is read, mesh/skin data is ignored.
    static std::shared_ptr<SkeletalModel> load(
            AAssetManager *assetManager,
            const std::string &meshAssetPath,
            const std::string &meshClipName,
            const std::vector<ClipSource> &extraClips,
            uint8_t fallbackR = 200, uint8_t fallbackG = 200, uint8_t fallbackB = 200);

    // Computes a CPU-skinned snapshot of the mesh posed at timeSeconds within
    // the named clip (looping). Falls back to the bind pose if the clip is
    // unknown.
    Model buildSkinnedModel(const std::string &clipName, float timeSeconds) const;

    bool hasClip(const std::string &clipName) const { return clips_.count(clipName) != 0; }
    float clipDuration(const std::string &clipName) const;
    // Model-space -> normalized-space scale buildSkinnedModel() applies
    // (fits the character to 2 units tall). Multiply an authored
    // model-space speed by this (and the draw scale) to get world units.
    float normScale() const { return normScale_; }

private:
    std::vector<SkinnedVertexSource> baseVertices_;
    std::vector<Index> indices_;
    std::shared_ptr<TextureAsset> texture_;

    std::vector<Joint> joints_;                 // joints_[0] is the skeleton root (Hips)
    std::vector<float> inverseBindMatrices_;     // 16 column-major floats per joint

    // Bind-pose transform of the "Armature" node - the actual parent of the
    // skeleton root (e.g. Hips) and a sibling of the mesh node in these
    // Mixamo-style rigs, typically carrying a constant, non-identity scale
    // (0.01 in the Warden/Orc exports). The exported inverse bind matrices
    // are relative to the full scene hierarchy including this node, so it
    // must be included as the root joint's implicit parent when computing
    // joint world matrices - omitting it leaves the skinned mesh scaled by
    // whatever this factor's inverse is (100x too large at 0.01).
    Vector3 armatureTranslation_{0, 0, 0};
    Quaternion armatureRotation_{};
    Vector3 armatureScale_{1, 1, 1};

    // Same normalization GLBLoader applies to static meshes (2 units tall,
    // feet/lowest point at y=0) - computed once from the raw bind pose so
    // animated and static models drop into the world the same way.
    float normScale_ = 1.0f;
    float normCenterX_ = 0.0f, normMinY_ = 0.0f, normCenterZ_ = 0.0f;

    std::map<std::string, AnimationClip> clips_;
};

#endif //RIFTS_SKELETALMODEL_H
