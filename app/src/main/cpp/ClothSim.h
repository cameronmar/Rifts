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
//   - falls under gravity and trails slightly behind movement,
//   - is damped toward the character's own motion so it settles instead
//     of swinging, and
//   - keeps each link at its rest length (follow-the-leader: one pass from
//     the root down, no iterative solver), leaning at most a fixed angle
//     away from the modelled drape and never sinking closer to the body's
//     centre line than the drape sits.
// The cloak mesh is then bent along the strands like bones: each cloth
// vertex is rotated and moved with the piece of strand beside it, blended
// between its two nearest strands, so panels swing up as fabric rather than
// sliding. ~40 points in total - cheap enough to run every frame on a phone.
class ClothSim {
public:
    void init(const SkeletalModel &skel);
    void reset() { simulating_ = false; }
    bool ready() const { return !bindings_.empty() || !sleeves_[0].vertices.empty() || !sleeves_[1].vertices.empty(); }

    // positions/normals: this frame's raw skinned mesh (modified in place
    // for cloth vertices). jointOrigins: raw-space joint origins from the
    // same skinning pass (hips/neck give the body line the cloak stays outside).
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

    Strand strands_[kStrands];
    std::vector<Source> sources_[kStrands][kPoints];
    std::vector<Binding> bindings_;
    bool simulating_ = false;
    Vector3 lastOrigin_{0, 0, 0};
    int hipsJoint_ = -1, neckJoint_ = -1;
    float time_ = 0.0f;   // drives the hem gust ripple

    // Sleeves: one damped spring per arm, chasing the forearm's midpoint in
    // world space; each sleeve vertex is offset by how far the spring lags,
    // scaled by its sleeveWeight. Cheap, and enough for a short sleeve.
    struct Sleeve {
        int foreArmJoint = -1, handJoint = -1;
        std::vector<std::pair<uint32_t, float>> vertices; // index, sleeveWeight
        Vector3 pos{0, 0, 0}, vel{0, 0, 0};
    };
    Sleeve sleeves_[2];
    void stepSleeves(float deltaTime, std::vector<Vector3> &positions,
                     const std::vector<Vector3> &jointOrigins, const ClothFrame &frame, bool reset);
};

#endif //RIFTS_CLOTHSIM_H
