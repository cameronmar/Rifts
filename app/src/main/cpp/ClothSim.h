#ifndef RIFTS_CLOTHSIM_H
#define RIFTS_CLOTHSIM_H

#include <vector>
#include <cstdint>
#include "Model.h"
#include "SkeletalModel.h"

// Where a skinned character is drawn this frame: maps SkeletalModel's raw
// skinned space into the world exactly the way renderModel() does
// (world = origin + scale * yawRotation(raw - normOrigin)), so the cloth can
// be simulated in world space - which is what makes it react to the
// character's real movement and turning.
struct ClothFrame {
    Vector3 worldOrigin{0, 0, 0};
    float yawRad = 0.0f;
    float scale = 1.0f;          // SkeletalModel::normScale() * draw scale
    Vector3 normOrigin{0, 0, 0}; // SkeletalModel::normOrigin()
};

// A deliberately small cloak simulation: a handful of vertical "strands"
// fanned around the character's back, each a short rope of points pinned
// at the top of the cloak. Every frame each strand
//   - follows its pinned root (which rides the skeleton),
//   - falls under gravity and is dragged by the air - so running streams it
//     back and up behind the character, and stopping lets it swing down,
//   - keeps each link at its rest length (follow-the-leader: one pass from
//     the root down, no iterative solver), and
//   - is pushed out of a few capsules around the torso and legs, so at
//     rest it lies along the character's back and legs.
// The cloak mesh is then bent along the strands like bones: each cloth
// vertex is rotated and moved with the piece of strand beside it, blended
// between its two nearest strands, so panels swing up as fabric rather than
// sliding. ~40 points in total - cheap enough to run every frame on a phone.
class ClothSim {
public:
    void init(const SkeletalModel &skel);
    void reset() { simulating_ = false; }
    bool ready() const { return !bindings_.empty(); }

    // positions/normals: this frame's raw skinned mesh (modified in place
    // for cloth vertices). jointOrigins: raw-space joint origins from the
    // same skinning pass, for the body collision capsules.
    void step(float deltaTime, std::vector<Vector3> &positions, std::vector<Vector3> &normals,
              const std::vector<Vector3> &jointOrigins, const ClothFrame &frame);

private:
    static constexpr int kStrands = 7;
    static constexpr int kPoints = 6; // per strand, [0] = pinned root

    struct Strand {
        bool active = false;
        Vector3 target[kPoints];    // this frame's rigid (skinned) points, raw space
        Vector3 pos[kPoints];       // simulated points, world space
        Vector3 vel[kPoints];
        float restLength[kPoints];  // raw length of link (k-1 -> k)
        Vector3 prevRootWorld{0, 0, 0};
    };
    struct Binding {
        uint32_t vertex = 0;
        float influence = 0.0f;     // clothWeight
        uint8_t strand[2] = {0, 0};
        float strandWeight[2] = {1, 0};
        uint8_t segment[2] = {0, 0};
        float along[2] = {0, 0};    // 0..1 within the segment
    };
    struct Source {
        uint32_t vertex;
        float weight;
    };
    struct Capsule {
        int jointA, jointB;
        float radius; // raw units
    };

    Strand strands_[kStrands];
    std::vector<Source> sources_[kStrands][kPoints];
    std::vector<Binding> bindings_;
    std::vector<Capsule> colliders_;
    bool simulating_ = false;
    Vector3 lastOrigin_{0, 0, 0};
    float time_ = 0.0f;
    // Per-frame scratch (no per-frame allocations).
    std::vector<std::pair<Vector3, Vector3>> capsuleScratch_;
};

#endif //RIFTS_CLOTHSIM_H
