#include "ClothSim.h"

#include <algorithm>
#include <cmath>
#include "SkeletalModel.h"

namespace {
    // Only vertices at least this free count as cloth (see clothWeight).
    constexpr float kMinClothWeight = 0.02f;
    // Fixed simulation step; frames are split into substeps of at most this.
    constexpr float kMaxSubstep = 1.0f / 60.0f;
    // Velocity kept per substep - lower settles faster.
    constexpr float kVelocityRetain = 0.94f;
    // World units/s^2 - mild, the targets already hang the cloak.
    constexpr float kGravity = 4.0f;
    constexpr int kSolverIterations = 5;
    // Pull back toward the rigid (skinned) shape per iteration: firm under
    // the pinned waist row, loose at the hem so the hem swings most.
    constexpr float kShapePullTop = 0.22f;
    constexpr float kShapePullHem = 0.035f;
    constexpr float kSideStiffness = 0.5f;
    // A frame-to-frame jump this far (teleport/respawn) restarts the cloth
    // from rest instead of whipping it across the map.
    constexpr float kTeleportDistance = 3.0f;

    Vector3 add(const Vector3 &a, const Vector3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    Vector3 sub(const Vector3 &a, const Vector3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    Vector3 mul(const Vector3 &a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    float length(const Vector3 &a) { return std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z); }

    // Raw skinned space -> world, the same transform renderModel() applies.
    Vector3 toWorld(const Vector3 &raw, const ClothFrame &f) {
        Vector3 local = mul(sub(raw, f.normOrigin), f.scale);
        float c = std::cos(f.yawRad), s = std::sin(f.yawRad);
        return {f.worldOrigin.x + c * local.x + s * local.z,
                f.worldOrigin.y + local.y,
                f.worldOrigin.z - s * local.x + c * local.z};
    }

    // A world-space offset back into raw skinned space (rotation + scale only).
    Vector3 offsetToRaw(const Vector3 &world, const ClothFrame &f) {
        float c = std::cos(f.yawRad), s = std::sin(f.yawRad);
        float inv = f.scale > 1e-6f ? 1.0f / f.scale : 0.0f;
        return {(c * world.x - s * world.z) * inv, world.y * inv, (s * world.x + c * world.z) * inv};
    }

    Vector3 closestOnSegment(const Vector3 &p, const Vector3 &a, const Vector3 &b) {
        Vector3 ab = sub(b, a);
        float len2 = ab.x * ab.x + ab.y * ab.y + ab.z * ab.z;
        float t = len2 > 1e-8f ? ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y + (p.z - a.z) * ab.z) / len2 : 0.0f;
        t = std::max(0.0f, std::min(1.0f, t));
        return add(a, mul(ab, t));
    }
}

void ClothSim::init(const SkeletalModel &skel) {
    particles_.assign(kCols * kRows, Particle{});
    bindings_.clear();
    sources_.assign(kCols * kRows, {});
    colliders_.clear();
    simulating_ = false;

    const auto &verts = skel.vertices();
    float cx = 0, cz = 0, topY = -1e9f, bottomY = 1e9f;
    int count = 0;
    for (const auto &v : verts) {
        if (v.clothWeight < kMinClothWeight) continue;
        cx += v.position.x; cz += v.position.z; count++;
        topY = std::max(topY, v.position.y);
        bottomY = std::min(bottomY, v.position.y);
    }
    if (count == 0 || topY - bottomY < 1e-4f) return;
    cx /= count; cz /= count;

    // Wrap the grid around the body: column = angle around the cloth's
    // vertical axis, row = height from the top of the cloth to the hem.
    for (uint32_t i = 0; i < verts.size(); i++) {
        const auto &v = verts[i];
        if (v.clothWeight < kMinClothWeight) continue;
        float angle = std::atan2(v.position.x - cx, v.position.z - cz);
        float u = (angle + 3.14159265f) / (2.0f * 3.14159265f) * kCols;
        float r = (topY - v.position.y) / (topY - bottomY) * (kRows - 1);
        r = std::max(0.0f, std::min(r, (float) (kRows - 1) - 1e-4f));
        int c0 = ((int) std::floor(u)) % kCols, c1 = (c0 + 1) % kCols;
        float fu = u - std::floor(u);
        int r0 = (int) std::floor(r), r1 = std::min(r0 + 1, kRows - 1);
        float fr = r - r0;

        Binding b;
        b.vertex = i;
        b.influence = v.clothWeight;
        b.cell[0] = index(c0, r0); b.weight[0] = (1 - fu) * (1 - fr);
        b.cell[1] = index(c1, r0); b.weight[1] = fu * (1 - fr);
        b.cell[2] = index(c0, r1); b.weight[2] = (1 - fu) * fr;
        b.cell[3] = index(c1, r1); b.weight[3] = fu * fr;
        for (int k = 0; k < 4; k++) {
            if (b.weight[k] > 0.0f) sources_[b.cell[k]].push_back({i, b.weight[k]});
        }
        bindings_.push_back(b);
    }
    for (int p = 0; p < kCols * kRows; p++) {
        float total = 0.0f;
        for (const auto &s : sources_[p]) total += s.weight;
        // Any cloth at all makes a particle live: dropping sparse cells
        // made neighbouring vertices interpolate from different corner
        // sets, which tore the cloak's edges apart as it moved.
        particles_[p].active = total > 1e-4f;
    }

    // Legs and hips push the cloth out, so the cloak drapes around the
    // body instead of passing through the thighs on every stride.
    auto addCapsule = [&](const char *a, const char *b, float radius) {
        int ja = skel.jointIndex(a), jb = skel.jointIndex(b);
        if (ja >= 0 && jb >= 0) colliders_.push_back({ja, jb, radius});
    };
    addCapsule("LeftUpLeg", "LeftLeg", 0.11f);
    addCapsule("RightUpLeg", "RightLeg", 0.11f);
    addCapsule("LeftLeg", "LeftFoot", 0.08f);
    addCapsule("RightLeg", "RightFoot", 0.08f);
    addCapsule("Hips", "Spine01", 0.16f);
}

void ClothSim::step(float deltaTime, std::vector<Vector3> &positions,
                    const std::vector<Vector3> &jointOrigins, const ClothFrame &frame) {
    if (bindings_.empty()) return;

    // 1. Targets: where the rigid, skinned cloak puts each particle.
    for (int p = 0; p < kCols * kRows; p++) {
        if (!particles_[p].active) continue;
        Vector3 sum{0, 0, 0};
        float total = 0.0f;
        for (const auto &s : sources_[p]) {
            sum = add(sum, mul(positions[s.vertex], s.weight));
            total += s.weight;
        }
        particles_[p].target = toWorld(mul(sum, 1.0f / total), frame);
    }

    if (simulating_ && length(sub(frame.worldOrigin, lastOrigin_)) > kTeleportDistance) simulating_ = false;
    lastOrigin_ = frame.worldOrigin;
    if (!simulating_) {
        for (int row = 0; row < kRows; row++) {
            for (int col = 0; col < kCols; col++) {
                Particle &pt = particles_[index(col, row)];
                pt.pos = pt.prev = pt.target;
                if (row > 0 && particles_[index(col, row - 1)].active) {
                    pt.restDown = length(sub(pt.target, particles_[index(col, row - 1)].target));
                }
                const Particle &next = particles_[index((col + 1) % kCols, row)];
                pt.restSide = next.active ? length(sub(next.target, pt.target)) : 0.0f;
            }
        }
        simulating_ = true;
        return;
    }

    auto &capsules = capsuleScratch_;
    capsules.clear();
    for (const auto &c : colliders_) {
        capsules.push_back({toWorld(jointOrigins[c.jointA], frame), toWorld(jointOrigins[c.jointB], frame)});
    }

    // 2. Simulate, in substeps so a slow frame can't blow the cloth up.
    deltaTime = std::min(deltaTime, 0.1f);
    int substeps = std::max(1, (int) std::ceil(deltaTime / kMaxSubstep));
    float h = deltaTime / substeps;
    for (int step = 0; step < substeps; step++) {
        for (int row = 0; row < kRows; row++) {
            for (int col = 0; col < kCols; col++) {
                Particle &pt = particles_[index(col, row)];
                if (!pt.active) continue;
                if (row == 0) { pt.pos = pt.prev = pt.target; continue; } // pinned at the waist
                Vector3 velocity = mul(sub(pt.pos, pt.prev), kVelocityRetain);
                pt.prev = pt.pos;
                pt.pos = add(pt.pos, velocity);
                pt.pos.y -= kGravity * h * h;
            }
        }

        for (int iter = 0; iter < kSolverIterations; iter++) {
            for (int row = 1; row < kRows; row++) {
                float t = (float) (row - 1) / (float) (kRows - 2);
                float pull = kShapePullTop + (kShapePullHem - kShapePullTop) * t;
                for (int col = 0; col < kCols; col++) {
                    Particle &pt = particles_[index(col, row)];
                    if (!pt.active) continue;
                    pt.pos = add(pt.pos, mul(sub(pt.target, pt.pos), pull));

                    // Don't stretch away from the particle above (cloth
                    // hangs; it doesn't elongate). Compression is allowed.
                    Particle &up = particles_[index(col, row - 1)];
                    if (up.active && pt.restDown > 0.0f) {
                        Vector3 d = sub(pt.pos, up.pos);
                        float len = length(d);
                        if (len > pt.restDown * 1.03f) {
                            Vector3 corr = mul(d, (len - pt.restDown) / len);
                            if (row - 1 == 0) {
                                pt.pos = sub(pt.pos, corr);
                            } else {
                                pt.pos = sub(pt.pos, mul(corr, 0.5f));
                                up.pos = add(up.pos, mul(corr, 0.5f));
                            }
                        }
                    }
                    // Keep the spacing to the next column around the body.
                    Particle &next = particles_[index((col + 1) % kCols, row)];
                    if (next.active && pt.restSide > 0.0f) {
                        Vector3 d = sub(next.pos, pt.pos);
                        float len = length(d);
                        if (len > 1e-6f) {
                            Vector3 corr = mul(d, (len - pt.restSide) / len * 0.5f * kSideStiffness);
                            pt.pos = add(pt.pos, corr);
                            next.pos = sub(next.pos, corr);
                        }
                    }
                    for (size_t c = 0; c < capsules.size(); c++) {
                        float radius = colliders_[c].radius * frame.scale;
                        Vector3 q = closestOnSegment(pt.pos, capsules[c].first, capsules[c].second);
                        Vector3 d = sub(pt.pos, q);
                        float len = length(d);
                        if (len < radius && len > 1e-6f) pt.pos = add(q, mul(d, radius / len));
                    }
                }
            }
        }
    }

    // 3. Move each cloth vertex by its cell's particle offset.
    auto &offsets = offsetScratch_;
    offsets.assign(kCols * kRows, Vector3{0, 0, 0});
    for (int p = 0; p < kCols * kRows; p++) {
        if (particles_[p].active) offsets[p] = offsetToRaw(sub(particles_[p].pos, particles_[p].target), frame);
    }
    for (const auto &b : bindings_) {
        Vector3 disp{0, 0, 0};
        float total = 0.0f;
        for (int k = 0; k < 4; k++) {
            if (!particles_[b.cell[k]].active) continue;
            disp = add(disp, mul(offsets[b.cell[k]], b.weight[k]));
            total += b.weight[k];
        }
        if (total <= 1e-4f) continue;
        Vector3 &pos = positions[b.vertex];
        pos = add(pos, mul(disp, b.influence / total));
    }
}
