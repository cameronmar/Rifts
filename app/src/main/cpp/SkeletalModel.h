#ifndef RIFTS_SKELETALMODEL_H
#define RIFTS_SKELETALMODEL_H

#include <memory>
#include <string>
#include <vector>
#include <map>
#include <set>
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
    // How freely this vertex swings as loose cloth (0 = rides the skeleton
    // only, 1 = fully free hem) - authored into the GLB's COLOR_0 red
    // channel; drives ClothSim.
    float clothWeight = 0.0f;
    // Same idea for loose sleeve fabric (COLOR_0 green channel): sways with
    // ClothSim's per-arm sleeve spring.
    float sleeveWeight = 0.0f;
    // Which equippable gear pieces cover this vertex (bit k = piece k of the
    // character's gear manifests) - COLOR_0 blue (bits 0-7, the first gear
    // set, written by gear_fit.py) and alpha (bits 8-15, a second set), then
    // COLOR_1 blue and alpha (bits 16-23 and 24-31, sets three and four) -
    // see tools/warden/add_cover_set.py. Covered body isn't drawn while that
    // piece is worn.
    uint32_t coverMask = 0;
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
    bool polished = false;   // see SkeletalModel::clipPolished
    std::vector<JointTrack> jointTracks; // indexed same as SkeletalModel::joints_
    // Root motion pulled out of the skeleton root's (Hips) horizontal
    // translation, as the XZ offset from the clip's first frame in skinned
    // model space - empty unless the clip was loaded with
    // extractRootMotion. The root's own track then keeps its first frame's
    // XZ, so the clip plays in place and the game moves the character by
    // this curve instead (see SkeletalModel::rootMotion()).
    std::vector<Vec3Key> rootMotion;
    // Markers the clip's author put on it (glTF animation extras: {"events":
    // [{"name": "hit_open", "t": 0.42}, ...], "guard": "iron"}), in clip
    // seconds, in time order - the greatsword's clips carry hit windows,
    // cancel points, footsteps and the like (tools/warden/gs_styles.py).
    std::vector<std::pair<std::string, float>> events;
    std::string guard;   // the guard the clip ends in, if it says
};

// A clip stored inside the mesh file itself, selected by its glTF animation
// name - Meshy's multi-action exports put every requested action in one GLB.
struct EmbeddedClip {
    std::string clipName;       // name the game refers to it by ("roll")
    std::string animationName;  // glTF animation name ("Roll_Dodge_1")
    bool extractRootMotion = false;
    // Play only this stretch of the clip (seconds; end 0 = to its end): skips
    // a long lead-in or tail. Charged_Axe_Chop kneels for its first 3.35 s.
    float start = 0.0f, end = 0.0f;
};

// One extra animation-only source file to merge into a SkeletalModel, keyed
// by the clip name it should be stored under (e.g. {"walk", "warden-rig Walking.glb"}).
struct ClipSource {
    std::string clipName;
    std::string assetPath;
};

// Where a held item attaches: a transform in one joint's local space
// (column-major 4x4). Weapons are authored with their grip at the origin,
// blade +Y, edge +Z, in metres (tools/warden/weapon_convention.py), and
// drawn at jointWorld(joint) * matrix - so any weapon fits any rig that
// defines the socket (tools/warden/grip_hand.py writes them).
struct Socket {
    int joint = -1;
    float matrix[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    // Per-clip wrist corrections (degrees about the weapon's X, Y, Z,
    // applied X first) for clips whose pose would put the blade through the
    // wielder - found by tools/warden/sword_audit.py. Keyed by clip name.
    std::map<std::string, Vector3> clipAdjustDeg;
};

// A partial pose laid over a clip's: per joint, a local rotation and how much
// of it replaces the clip's own (0 = the clip's). Weapon stances hold the arms
// this way over idle/walk/run (tools/warden/stance.py writes them).
struct PoseOverlay {
    std::vector<Quaternion> rotation;
    std::vector<float> weight;
    // Added on top after the blend, in each joint's own frame (local rotation
    // times add[k]): flinches and the head turning to a target ride on any clip.
    std::vector<Quaternion> add;
};

// Normalized lerp between rotations (the shorter way round).
Quaternion quatNlerp(Quaternion a, const Quaternion &b, float t);
// A rotation of `radians` about unit `axis`.
Quaternion quatAxisAngle(const Vector3 &axis, float radians);
// a then b (Hamilton product a * b).
Quaternion quatMul(const Quaternion &a, const Quaternion &b);

// The finger joints tools/warden/finger_rig.py adds: per hand (0 right,
// 1 left) and digit (thumb, index, middle, ring, pinky), its two joints and
// the axis, in the joints' local space, a positive angle curls it about.
struct HandRig {
    enum { kThumb, kIndex, kMiddle, kRing, kPinky, kDigits };
    int joint[2][kDigits][2];
    Vector3 axis[2][kDigits];
    int firstJoint = -1;   // lowest finger joint index; -1 = no finger rig
};

class SkeletalModel {
public:
    // meshAssetPath supplies the mesh, skin, bind pose, texture, and its own
    // animation clip (stored as meshClipName, typically "idle"). extraClips
    // are animation-only files sharing the identical node/joint layout (true
    // for every Warden/Orc clip export in this project) - only their
    // animations[0] is read, mesh/skin data is ignored.
    //
    // embeddedClips pull further clips out of the mesh file by glTF
    // animation name (pass an empty meshClipName to skip the animations[0]
    // clip when every clip is named this way).
    // Start parsing these model files on `threads` worker threads as the app opens (MainActivity), before
    // the engine asks for them: load() then takes the parsed file instead of parsing it on the GL thread.
    // Only the parse is ahead (no GL); a file load() wants before a worker reaches it is parsed there.
    // endPrefetch(), once the engine is up, drops whatever was never asked for.
    static void prefetch(AAssetManager *assetManager, const std::vector<std::string> &paths, int threads);
    // The models parsed ahead as the app opens (the phone's prefetchModels, the PC's main), in the order
    // the engine loads them; the player bodies are most of it.
    static const std::vector<std::string>& startupModels() {
        static const std::vector<std::string> kModels = {
            "models/game/warden.glb",
            "models/game/warden_f.glb",
            "models/game/orc_footsoldier.glb",
            "models/game/orc_captain.glb",
            "models/game/sythael.glb",
            "models/game/werewolf.glb",
            "models/game/fallen.glb",
            "models/game/bouda.glb",
            "models/game/kobold.glb",
            "models/game/bog_lizard.glb",
            "models/game/frost_troll.glb",
            "models/game/lizardman.glb",
            "models/game/loyalist.glb",
            "models/game/wolf.glb",
            "models/game/templar_legs.glb",
            "models/game/templar_torso.glb",
            "models/game/templar_forearm_r.glb",
            "models/game/templar_forearm_l.glb",
            "models/game/templar_boots.glb"};
        return kModels;
    }
    static void endPrefetch();
    static std::shared_ptr<SkeletalModel> load(
            AAssetManager *assetManager,
            const std::string &meshAssetPath,
            const std::string &meshClipName,
            const std::vector<ClipSource> &extraClips,
            uint8_t fallbackR = 200, uint8_t fallbackG = 200, uint8_t fallbackB = 200,
            const std::vector<EmbeddedClip> &embeddedClips = {});

    // Computes a CPU-skinned snapshot of the mesh posed at timeSeconds within
    // the named clip (looping). Falls back to the bind pose if the clip is
    // unknown. With fadeWeight > 0, the pose is crossfaded with fadeClip at
    // fadeTime (fadeWeight 1 = entirely fadeClip) so clip changes blend
    // instead of snapping.
    // overlay (scaled by overlayWeight) is laid over the result - see PoseOverlay.
    Model buildSkinnedModel(const std::string &clipName, float timeSeconds,
                            const std::string &fadeClip = std::string(), float fadeTime = 0.0f,
                            float fadeWeight = 0.0f, const PoseOverlay *overlay = nullptr,
                            float overlayWeight = 0.0f) const;

    // The two halves of buildSkinnedModel(), for callers that post-process
    // the posed mesh (ClothSim) before drawing it: skinRaw() poses the mesh
    // into raw skinned space (before the 2-units-tall normalization) and
    // optionally reports each joint's origin there; assembleModel() turns
    // those positions/normals into the normalized, drawable Model.
    void skinRaw(const std::string &clipName, float timeSeconds,
                 const std::string &fadeClip, float fadeTime, float fadeWeight,
                 std::vector<Vector3> &positions, std::vector<Vector3> &normals,
                 std::vector<Vector3> *jointOrigins = nullptr,
                 std::vector<float> *jointMatrices = nullptr,
                 const PoseOverlay *overlay = nullptr, float overlayWeight = 0.0f) const;
    Model assembleModel(const std::vector<Vector3> &positions, const std::vector<Vector3> &normals) const;
    // Same, normalized with another model's origin/scale - gear pieces are
    // posed by their wearer's skeleton and must line up with its body.
    Model assembleModel(const std::vector<Vector3> &positions, const std::vector<Vector3> &normals,
                        Vector3 normOrigin, float normScale) const;
    // Skins this mesh with skin matrices from poseSkinMatrices() - its own or,
    // for gear, the wearer's (gear shares the wearer's joints and bind pose).
    void skinWith(const std::vector<float> &skinMatrices16,
                  std::vector<Vector3> &positions, std::vector<Vector3> &normals) const;

    // Just the pose, for GPU skinning: one column-major 4x4 per joint
    // (joint world matrix x inverse bind) mapping bind-pose vertices to the
    // posed mesh in raw skinned space. Same optional outputs as skinRaw().
    void poseSkinMatrices(const std::string &clipName, float timeSeconds,
                          const std::string &fadeClip, float fadeTime, float fadeWeight,
                          std::vector<float> &skinMatrices16,
                          std::vector<Vector3> *jointOrigins = nullptr,
                          std::vector<float> *jointMatrices = nullptr,
                          const PoseOverlay *overlay = nullptr, float overlayWeight = 0.0f) const;
    size_t jointCount() const { return joints_.size(); }
    const std::vector<Joint> &joints() const { return joints_; }
    // Joint j's inverse bind matrix (16 column-major floats), or null.
    const float *inverseBind(int j) const {
        return j >= 0 && (size_t) (j + 1) * 16 <= inverseBindMatrices_.size() ? &inverseBindMatrices_[j * 16] : nullptr;
    }
    const std::shared_ptr<const std::vector<Index>> &sharedIndices() const { return indices_; }
    const std::shared_ptr<TextureAsset> &texture() const { return texture_; }
    // Tangent-space normal map (glTF normalTexture), or null.
    const std::shared_ptr<TextureAsset> &normalTexture() const { return normalTexture_; }
    // For meshes shipped without images (refitted gear, tools/warden/refit_gear.py):
    // draw with another model's textures. Call before the first draw.
    // Occlusion (red, if ormHasOcclusion), roughness (green), metal (blue), or null: the shader then
    // guesses metal from the colour, as before.
    const std::shared_ptr<TextureAsset> &ormTexture() const { return ormTexture_; }
    bool ormHasOcclusion() const { return ormHasOcclusion_; }
    void shareTextures(const SkeletalModel &other) {
        texture_ = other.texture_; normalTexture_ = other.normalTexture_;
        ormTexture_ = other.ormTexture_; ormHasOcclusion_ = other.ormHasOcclusion_;
    }
    // False when the file had no image of its own (texture() is then a plain fallback colour).
    bool hasOwnTexture() const { return ownTexture_; }

    const std::vector<SkinnedVertexSource> &vertices() const { return baseVertices_; }
    int jointIndex(const std::string &name) const;
    // Reads {"name": {"joint": "RightHand", "matrix": [16 floats]}, ...};
    // false (and no sockets) if the asset is missing or malformed.
    bool loadSockets(AAssetManager *assetManager, const std::string &assetPath);
    void setSocket(const std::string &name, const Socket &s) { sockets_[name] = s; }
    const Socket *socket(const std::string &name) const {
        auto it = sockets_.find(name);
        return it != sockets_.end() ? &it->second : nullptr;
    }
    // Reads {"<stance>": {"weight": w, "joints": {"<joint>": [x, y, z, w]}}}
    // (tools/warden/stance.py); false if the asset is missing or malformed.
    bool loadStances(AAssetManager *assetManager, const std::string &assetPath);
    const PoseOverlay *stance(const std::string &name) const {
        auto it = stances_.find(name);
        return it != stances_.end() ? &it->second : nullptr;
    }
    // Reads {"joints": {"<finger joint>": {"axis": [x, y, z]}}} (finger_rig.py);
    // false (and no finger rig) if the asset is missing or a joint is absent.
    bool loadFingers(AAssetManager *assetManager, const std::string &assetPath);
    const HandRig &hands() const { return hands_; }
    // Gear fitted with finger joints of its own (a glove's knuckles are not
    // the bare hand's): rewrites skinMatrices16 from joint `first` on with
    // this model's own joints, hung from the wearer's joint world matrices
    // (poseSkinMatrices' jointMatrices) and turned by overlay's rotations.
    void reposeFrom(int first, const std::vector<float> &wearerJointMatrices, const PoseOverlay *overlay,
                    std::vector<float> &skinMatrices16) const;
    // Raw skinned space -> normalized model space is (p - normOrigin()) * normScale().
    Vector3 normOrigin() const { return {normCenterX_, normMinY_, normCenterZ_}; }

    // Root-motion offset (skinned model space, XZ) at timeSeconds into the
    // clip, clamped to the clip's length - zero for clips without root
    // motion. Scale by normScale() and the draw scale for world units.
    Vector3 rootMotion(const std::string &clipName, float timeSeconds) const;
    bool hasRootMotion(const std::string &clipName) const;

    bool hasClip(const std::string &clipName) const { return clips_.count(clipName) != 0; }
    // Takes a clip it hasn't got from another rig with the same joints (it may have more after them: the player's fingers),
    // turned to its own frame and stature. False if it has one of that name, the other hasn't, or the joints differ.
    bool learn(const std::string &clipName, const SkeletalModel &from);
    bool learned(const std::string &clipName) const { return learned_.count(clipName) != 0; }
    // A clip laid out with its own timing (tools/warden/moves.py, polish.py): played as it is, without cineWarp.
    bool clipPolished(const std::string &clipName) const;
    // A clip's markers (empty if none), and the time of the nth one named
    // `event` (-1 if there's no such marker).
    const std::vector<std::pair<std::string, float>>& clipEvents(const std::string &clipName) const;
    // Joint `joint`'s local rotation in a clip at a time (looping; the bind
    // rotation where the clip doesn't key it) - for laying one clip's arms
    // over another's (the greatsword's draw while walking).
    Quaternion clipRotation(const std::string &clipName, int joint, float timeSeconds) const;
    float clipEvent(const std::string &clipName, const std::string &event, int nth = 0) const;
    std::string clipGuard(const std::string &clipName) const;
    float clipDuration(const std::string &clipName) const;
    // Model-space -> normalized-space scale buildSkinnedModel() applies
    // (fits the character to 2 units tall). Multiply an authored
    // model-space speed by this (and the draw scale) to get world units.
    float normScale() const { return normScale_; }

private:
    std::vector<SkinnedVertexSource> baseVertices_;
    std::shared_ptr<const std::vector<Index>> indices_; // shared by every per-frame Model
    std::shared_ptr<TextureAsset> texture_;
    std::shared_ptr<TextureAsset> normalTexture_;
    std::shared_ptr<TextureAsset> ormTexture_;
    bool ormHasOcclusion_ = false;
    bool ownTexture_ = false;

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
    std::set<std::string> learned_;
    std::map<std::string, Socket> sockets_;
    std::map<std::string, PoseOverlay> stances_;
    HandRig hands_;
};

#endif //RIFTS_SKELETALMODEL_H
