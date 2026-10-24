#ifndef RIFTS_CLOTHSIM_H
#define RIFTS_CLOTHSIM_H

#include <vector>
#include <cstdint>
#include "Model.h"

class SkeletalModel;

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

// Lightweight cloth for a skinned character's loose cloth (the Warden's
// cloak). The rig has no cloth bones, so the cloak is driven by a coarse
// grid of particles wrapped around the body - columns around the waist,
// rows down to the hem - built from the vertices flagged with a
// clothWeight. Each frame:
//   1. every particle's target is where the skinned (rigid) cloak puts it;
//   2. particles integrate with inertia and gravity, are pulled back toward
//      their targets (firmly at the waist, loosely at the hem), kept at
//      their rest spacing from the particle above and beside, and pushed
//      out of the legs/hips;
//   3. each cloth vertex is moved by its cell's interpolated
//      particle-minus-target offset, faded by its clothWeight.
// The top row is pinned, so the cloak hangs from the waist and swings,
// trails, and ripples below it instead of moving as one rigid sheet.
class ClothSim {
public:
    void init(const SkeletalModel &skel);
    void reset() { simulating_ = false; }
    bool ready() const { return !bindings_.empty(); }

    // positions: this frame's raw skinned positions (modified in place for
    // cloth vertices). jointOrigins: raw-space joint origins from the same
    // skinning pass, for leg/hip collision.
    void step(float deltaTime, std::vector<Vector3> &positions,
              const std::vector<Vector3> &jointOrigins, const ClothFrame &frame);

private:
    static constexpr int kCols = 12;
    static constexpr int kRows = 6;

    struct Particle {
        Vector3 pos{0, 0, 0};
        Vector3 prev{0, 0, 0};
        Vector3 target{0, 0, 0};
        bool active = false;
        float restDown = 0.0f; // world distance to the particle above
        float restSide = 0.0f; // world distance to the next column
    };
    struct Binding {
        uint32_t vertex = 0;
        int cell[4] = {0, 0, 0, 0};
        float weight[4] = {0, 0, 0, 0};
        float influence = 0.0f;
    };
    struct Source {
        uint32_t vertex;
        float weight;
    };
    struct Capsule {
        int jointA, jointB;
        float radius; // raw (skinned-space) units
    };

    static int index(int col, int row) { return row * kCols + col; }

    std::vector<Particle> particles_;
    std::vector<Binding> bindings_;
    std::vector<std::vector<Source>> sources_; // per particle
    std::vector<Capsule> colliders_;
    // Per-frame scratch, kept to avoid reallocating every step.
    std::vector<std::pair<Vector3, Vector3>> capsuleScratch_;
    std::vector<Vector3> offsetScratch_;
    bool simulating_ = false;
    Vector3 lastOrigin_{0, 0, 0};
};

#endif //RIFTS_CLOTHSIM_H
