#include "ClothSim.h"

#include <algorithm>
#include <cmath>

namespace {
    // Only vertices at least this free count as cloth (see clothWeight).
    constexpr float kMinClothWeight = 0.02f;
    // Strands fan around the back, from one side (-135 deg) through straight
    // back (0) to the other; anything further round binds to the end strand.
    constexpr float kStrandSpreadDeg = 135.0f;
    // Simulation substep (fixed upper bound, so behaviour doesn't depend on
    // frame rate).
    constexpr float kMaxSubstep = 1.0f / 120.0f;
    // Metres/s^2 and 1/s, scaled to world units at runtime. Air drag makes
    // the cloak trail behind movement; kept low so it only lifts a little.
    constexpr float kGravity = 9.8f;
    constexpr float kAirDrag = 0.9f;
    // Pull back toward the modelled drape, so it keeps its shape.
    // Stiffer near the shoulders (where a real cloak is held to the body),
    // looser toward the hem.
    constexpr float kDrapePullTop = 9.5f;
    constexpr float kDrapePullHem = 6.0f;
    // Damping relative to the character's own motion - this is what stops
    // the cloak swinging back and forth like a pendulum: it settles instead.
    constexpr float kFollowDamping = 9.0f;
    // Hard limit on how far any piece of the cloak can lean away from its
    // draped shape, so it can never fly up or fold wildly.
    // Graded the same way: the upper cloak barely leans, the hem a bit more.
    constexpr float kMaxLeanDegTop = 16.0f;
    constexpr float kMaxLeanDegHem = 33.0f;
    // Wind on the lower cloak while moving (bottom half only, scaled by
    // speed up to a run): pushed back against the motion, lifted a little,
    // with a gentle gust ripple that travels down the strands.
    constexpr float kHemWind = 7.0f;
    constexpr float kHemLift = 2.0f;
    constexpr float kHemGust = 3.5f;
    constexpr float kHemGustHz = 1.7f;
    constexpr float kRunSpeed = 4.6f;   // m/s, Warden's run
    // The cloak never gets closer to the body's centre line than this
    // fraction of where its draped shape sits - keeps it outside the body.
    constexpr float kMinBodyClearance = 0.97f;
    // Sleeve springs: slightly underdamped so the fabric trails an arm swing
    // and settles quickly; the lag is capped so a fast swing can't fling it.
    constexpr float kSleeveStiffness = 320.0f;
    constexpr float kSleeveDamping = 26.0f;
    constexpr float kSleeveMaxLag = 0.03f; // metres - more stretches the sleeve into a sheet on fast swings

    // A frame-to-frame jump this far (teleport/respawn) restarts the cloth.
    constexpr float kTeleportDistance = 3.0f;

    Vector3 add(const Vector3 &a, const Vector3 &b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
    Vector3 sub(const Vector3 &a, const Vector3 &b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
    Vector3 mul(const Vector3 &a, float s) { return {a.x * s, a.y * s, a.z * s}; }
    Vector3 lerp3(const Vector3 &a, const Vector3 &b, float t) { return add(a, mul(sub(b, a), t)); }
    float dot(const Vector3 &a, const Vector3 &b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
    Vector3 cross(const Vector3 &a, const Vector3 &b) {
        return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
    }
    float length(const Vector3 &a) { return std::sqrt(dot(a, a)); }

    // Raw skinned space <-> world, the same transform renderModel() applies.
    Vector3 toWorld(const Vector3 &raw, const ClothFrame &f) {
        Vector3 local = mul(sub(raw, f.normOrigin), f.scale);
        float c = std::cos(f.yawRad), s = std::sin(f.yawRad);
        return {f.worldOrigin.x + c * local.x + s * local.z,
                f.worldOrigin.y + local.y,
                f.worldOrigin.z - s * local.x + c * local.z};
    }
    Vector3 toRaw(const Vector3 &world, const ClothFrame &f) {
        Vector3 d = sub(world, f.worldOrigin);
        float c = std::cos(f.yawRad), s = std::sin(f.yawRad);
        float inv = f.scale > 1e-6f ? 1.0f / f.scale : 0.0f;
        Vector3 local = {(c * d.x - s * d.z) * inv, d.y * inv, (s * d.x + c * d.z) * inv};
        return add(local, f.normOrigin);
    }

    // Quaternion (x,y,z,w) turning unit vector a onto unit vector b.
    Quaternion rotationBetween(const Vector3 &a, const Vector3 &b) {
        float d = dot(a, b);
        if (d < -0.9999f) return {1, 0, 0, 0}; // opposite: any perpendicular 180-degree turn
        Vector3 c = cross(a, b);
        Quaternion q{c.x, c.y, c.z, 1.0f + d};
        float n = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
        return {q.x / n, q.y / n, q.z / n, q.w / n};
    }
    Quaternion nlerpQ(Quaternion a, const Quaternion &b, float t) {
        if (a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0) { a.x = -a.x; a.y = -a.y; a.z = -a.z; a.w = -a.w; }
        Quaternion r{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t};
        float n = std::sqrt(r.x * r.x + r.y * r.y + r.z * r.z + r.w * r.w);
        return {r.x / n, r.y / n, r.z / n, r.w / n};
    }
    Vector3 rotate(const Quaternion &q, const Vector3 &v) {
        Vector3 u{q.x, q.y, q.z};
        Vector3 t = mul(cross(u, v), 2.0f);
        return add(add(v, mul(t, q.w)), cross(u, t));
    }

}

void ClothSim::init(const SkeletalModel &skel) {
    bindings_.clear();
    simulating_ = false;
    for (int s = 0; s < kStrands; s++) {
        strands_[s] = Strand{};
        for (int k = 0; k < kPoints; k++) sources_[s][k].clear();
    }

    // Bind pose (an unknown clip falls back to it) for the hips position
    // the strands fan around.
    std::vector<Vector3> bindPos, bindNrm, bindJoints;
    skel.skinRaw("", 0.0f, "", 0.0f, 0.0f, bindPos, bindNrm, &bindJoints);
    int hips = skel.jointIndex("Hips");
    hipsJoint_ = hips;
    neckJoint_ = skel.jointIndex("neck");
    if (hips < 0) return;
    Vector3 axis = bindJoints[hips];

    const auto &verts = skel.vertices();
    const float spread = kStrandSpreadDeg * 3.14159265f / 180.0f;
    const float strandStep = 2.0f * spread / (kStrands - 1);
    // Angle around the body, 0 = straight back (the rig faces +Z).
    auto angleOf = [&](const Vector3 &p) { return std::atan2(p.x - axis.x, -(p.z - axis.z)); };

    // Each strand runs from the top of its slice of cloak to the hem.
    float top[kStrands], bottom[kStrands];
    for (int s = 0; s < kStrands; s++) { top[s] = -1e9f; bottom[s] = 1e9f; }
    for (const auto &v : verts) {
        if (v.clothWeight < kMinClothWeight) continue;
        float a = std::max(-spread, std::min(spread, angleOf(v.position)));
        int s = std::max(0, std::min(kStrands - 1, (int) std::lround((a + spread) / strandStep)));
        top[s] = std::max(top[s], v.position.y);
        bottom[s] = std::min(bottom[s], v.position.y);
    }

    for (uint32_t i = 0; i < verts.size(); i++) {
        const auto &v = verts[i];
        if (v.clothWeight < kMinClothWeight) continue;
        float a = std::max(-spread, std::min(spread, angleOf(v.position)));
        float u = (a + spread) / strandStep;
        int s0 = std::max(0, std::min(kStrands - 2, (int) std::floor(u)));
        float fs = std::max(0.0f, std::min(1.0f, u - s0));

        Binding b;
        b.vertex = i;
        b.influence = v.clothWeight;
        int strandIds[2] = {s0, s0 + 1};
        float strandW[2] = {1.0f - fs, fs};
        for (int n = 0; n < 2; n++) {
            int s = strandIds[n];
            b.strand[n] = (uint8_t) s;
            if (top[s] - bottom[s] < 1e-3f) { strandW[n] = 0.0f; continue; }
            float r = (top[s] - v.position.y) / (top[s] - bottom[s]) * (kPoints - 1);
            r = std::max(0.0f, std::min(r, (float) (kPoints - 1) - 1e-4f));
            int seg = (int) std::floor(r);
            b.segment[n] = (uint8_t) seg;
            b.along[n] = r - seg;
            // This vertex helps define where the strand's points sit.
            sources_[s][seg].push_back({i, strandW[n] * (1.0f - b.along[n])});
            sources_[s][seg + 1].push_back({i, strandW[n] * b.along[n]});
        }
        b.strandWeight[0] = strandW[0];
        b.strandWeight[1] = strandW[1];
        bindings_.push_back(b);
    }

    // A strand is live only if every point has cloth around it; rest
    // lengths come from the bind pose.
    for (int s = 0; s < kStrands; s++) {
        Strand &st = strands_[s];
        st.active = true;
        for (int k = 0; k < kPoints && st.active; k++) {
            Vector3 sum{0, 0, 0};
            float total = 0.0f;
            for (const auto &src : sources_[s][k]) { sum = add(sum, mul(bindPos[src.vertex], src.weight)); total += src.weight; }
            if (total < 1e-3f) st.active = false;
            else st.target[k] = mul(sum, 1.0f / total);
        }
        if (!st.active) continue;
        st.restLength[0] = 0.0f;
        for (int k = 1; k < kPoints; k++) st.restLength[k] = length(sub(st.target[k], st.target[k - 1]));
    }
    // Sleeves: group sleeve vertices by which arm they follow.
    const char *sides[2] = {"Left", "Right"};
    for (int s = 0; s < 2; s++) {
        sleeves_[s] = Sleeve{};
        sleeves_[s].foreArmJoint = skel.jointIndex(std::string(sides[s]) + "ForeArm");
        sleeves_[s].handJoint = skel.jointIndex(std::string(sides[s]) + "Hand");
    }
    for (uint32_t i = 0; i < verts.size(); i++) {
        const auto &v = verts[i];
        if (v.sleeveWeight < kMinClothWeight) continue;
        float sideWeight[2] = {0, 0};
        for (int c = 0; c < 4; c++) {
            for (int s = 0; s < 2; s++) {
                int j = v.jointIndices[c];
                if (j == sleeves_[s].foreArmJoint || j == sleeves_[s].handJoint) sideWeight[s] += v.jointWeights[c];
            }
        }
        int s = sideWeight[1] > sideWeight[0] ? 1 : 0;
        if (sideWeight[s] > 0.0f && sleeves_[s].foreArmJoint >= 0 && sleeves_[s].handJoint >= 0) {
            sleeves_[s].vertices.push_back({i, v.sleeveWeight});
        }
    }

    // Vertices leaning on a dead strand use only the live one.
    for (auto &b : bindings_) {
        for (int n = 0; n < 2; n++) if (!strands_[b.strand[n]].active) b.strandWeight[n] = 0.0f;
        float total = b.strandWeight[0] + b.strandWeight[1];
        if (total > 1e-4f) { b.strandWeight[0] /= total; b.strandWeight[1] /= total; }
        else b.influence = 0.0f;
    }
}

void ClothSim::step(float deltaTime, std::vector<Vector3> &positions, std::vector<Vector3> &normals,
                    const std::vector<Vector3> &jointOrigins, const ClothFrame &frame) {
    bool teleported = simulating_ && length(sub(frame.worldOrigin, lastOrigin_)) > kTeleportDistance;
    // A zero/negative frame time would divide by zero in the velocity
    // update and turn the whole cloak into NaNs - treat it as "no time
    // passed" (still bend the mesh to the current state below).
    bool advance = deltaTime > 1e-5f;
    stepSleeves(deltaTime, positions, jointOrigins, frame, !simulating_ || teleported || !advance);
    if (bindings_.empty()) { simulating_ = true; lastOrigin_ = frame.worldOrigin; return; }

    // 1. Where the rigid (skinned) cloak puts each strand point this frame.
    for (int s = 0; s < kStrands; s++) {
        Strand &st = strands_[s];
        if (!st.active) continue;
        for (int k = 0; k < kPoints; k++) {
            Vector3 sum{0, 0, 0};
            float total = 0.0f;
            for (const auto &src : sources_[s][k]) { sum = add(sum, mul(positions[src.vertex], src.weight)); total += src.weight; }
            st.target[k] = mul(sum, 1.0f / total);
        }
    }

    if (teleported) simulating_ = false;
    lastOrigin_ = frame.worldOrigin;
    if (!simulating_) {
        for (auto &st : strands_) {
            if (!st.active) continue;
            for (int k = 0; k < kPoints; k++) { st.pos[k] = toWorld(st.target[k], frame); st.vel[k] = {0, 0, 0}; }
            st.prevRootWorld = st.pos[0];
        }
        simulating_ = true;
        return;
    }

    // 2. Simulate in world space, in fixed-size substeps.
    deltaTime = std::min(deltaTime, 0.1f);
    if (!advance) deltaTime = 0.0f;
    int substeps = advance ? std::max(1, (int) std::ceil(deltaTime / kMaxSubstep)) : 0;
    time_ += deltaTime;
    float h = advance ? deltaTime / substeps : 0.0f;
    float g = kGravity * frame.scale;
    // The body's centre line, for keeping the cloak outside the body.
    bool haveBody = hipsJoint_ >= 0 && neckJoint_ >= 0 && neckJoint_ < (int) jointOrigins.size();
    Vector3 bodyA = haveBody ? toWorld(jointOrigins[hipsJoint_], frame) : Vector3{0, 0, 0};
    Vector3 bodyB = haveBody ? toWorld(jointOrigins[neckJoint_], frame) : Vector3{0, 0, 0};
    auto bodyAxisAt = [&](float y) { // point on the hips-neck line at height y (clamped)
        float t = (bodyB.y - bodyA.y) != 0.0f ? (y - bodyA.y) / (bodyB.y - bodyA.y) : 0.0f;
        return lerp3(bodyA, bodyB, std::max(0.0f, std::min(1.0f, t)));
    };
    for (int s = 0; s < kStrands; s++) {
        Strand &st = strands_[s];
        if (!st.active) continue;
        Vector3 rootWorld = toWorld(st.target[0], frame);
        Vector3 targetWorld[kPoints];
        for (int k = 0; k < kPoints; k++) targetWorld[k] = toWorld(st.target[k], frame);
        Vector3 rootVel = mul(sub(rootWorld, st.prevRootWorld), 1.0f / std::max(deltaTime, 1e-4f));
        // Wind direction for the hem: opposite the horizontal motion.
        float hSpeed = std::sqrt(rootVel.x * rootVel.x + rootVel.z * rootVel.z);
        float hemWind = std::min(1.0f, hSpeed / (kRunSpeed * frame.scale));
        Vector3 windBack = hSpeed > 1e-4f ? Vector3{-rootVel.x / hSpeed, 0.0f, -rootVel.z / hSpeed} : Vector3{0, 0, 0};
        Vector3 windSide = {-windBack.z, 0.0f, windBack.x};
        float cosMax[kPoints], sinMax[kPoints], drapePull[kPoints];
        for (int k = 1; k < kPoints; k++) {
            float t = (float) (k - 1) / (float) (kPoints - 2); // 0 under the shoulders, 1 at the hem
            float lean = (kMaxLeanDegTop + (kMaxLeanDegHem - kMaxLeanDegTop) * t) * 3.14159265f / 180.0f;
            cosMax[k] = std::cos(lean);
            sinMax[k] = std::sin(lean);
            drapePull[k] = kDrapePullTop + (kDrapePullHem - kDrapePullTop) * t;
        }

        for (int step = 0; step < substeps; step++) {
            float t = (float) (step + 1) / (float) substeps;
            Vector3 root = lerp3(st.prevRootWorld, rootWorld, t);
            Vector3 prev[kPoints];
            for (int k = 1; k < kPoints; k++) {
                prev[k] = st.pos[k];
                Vector3 accel{0, -g, 0};
                accel = add(accel, mul(st.vel[k], -kAirDrag));
                accel = add(accel, mul(sub(targetWorld[k], st.pos[k]), drapePull[k]));
                accel = add(accel, mul(sub(rootVel, st.vel[k]), kFollowDamping));
                if (hemWind > 0.0f && k >= 2) {
                    float hem = (float) (k - 1) / (float) (kPoints - 2);   // 0.2 .. 1 over the lower strand
                    float gust = std::sin(time_ * kHemGustHz * 6.2831853f + s * 1.7f - k * 0.6f);
                    accel = add(accel, mul(windBack, kHemWind * hemWind * hem * frame.scale));
                    accel.y += kHemLift * hemWind * hem * frame.scale;
                    accel = add(accel, mul(windSide, kHemGust * hemWind * hem * gust * frame.scale));
                }
                st.vel[k] = add(st.vel[k], mul(accel, h));
                st.pos[k] = add(st.pos[k], mul(st.vel[k], h));
            }
            // Follow-the-leader: each link back to its rest length from the
            // point above, leaning at most cosMax/sinMax[k] from the draped shape.
            st.pos[0] = root;
            for (int k = 1; k < kPoints; k++) {
                Vector3 d = sub(st.pos[k], st.pos[k - 1]);
                Vector3 r = sub(targetWorld[k], targetWorld[k - 1]);
                float len = length(d), rl = length(r);
                float rest = st.restLength[k] * frame.scale;
                if (len > 1e-6f && rl > 1e-6f) {
                    d = mul(d, 1.0f / len);
                    r = mul(r, 1.0f / rl);
                    float c = dot(d, r);
                    if (c < cosMax[k]) {
                        Vector3 perp = sub(d, mul(r, c));
                        float pl = length(perp);
                        d = pl > 1e-6f ? add(mul(r, cosMax[k]), mul(perp, sinMax[k] / pl)) : r;
                    }
                    st.pos[k] = add(st.pos[k - 1], mul(d, rest));
                }
                if (haveBody) {
                    // Horizontal distance out from the body's centre line
                    // may not shrink below the draped shape's: push straight
                    // back out (gently, no bounce) if it does.
                    Vector3 axisT = bodyAxisAt(targetWorld[k].y);
                    Vector3 out = sub(targetWorld[k], axisT);
                    out.y = 0.0f;
                    float drapeDist = length(out);
                    if (drapeDist > 1e-4f) {
                        out = mul(out, 1.0f / drapeDist);
                        Vector3 axisP = bodyAxisAt(st.pos[k].y);
                        float dist = dot(sub(st.pos[k], axisP), out);
                        float minDist = drapeDist * kMinBodyClearance;
                        if (dist < minDist) st.pos[k] = add(st.pos[k], mul(out, minDist - dist));
                    }
                }
                st.vel[k] = mul(sub(st.pos[k], prev[k]), 1.0f / h);
            }
        }
        st.prevRootWorld = rootWorld;
    }

    // 3. Bend the mesh along the strands. Per strand point: the simulated
    // position (raw space) and the rotation from the rigid link direction
    // to the simulated one, averaged across the links meeting there.
    Vector3 simRaw[kStrands][kPoints];
    Quaternion pointRot[kStrands][kPoints];
    for (int s = 0; s < kStrands; s++) {
        Strand &st = strands_[s];
        if (!st.active) continue;
        Quaternion linkRot[kPoints];
        for (int k = 0; k < kPoints; k++) simRaw[s][k] = toRaw(st.pos[k], frame);
        simRaw[s][0] = st.target[0];
        for (int k = 1; k < kPoints; k++) {
            Vector3 rigidDir = sub(st.target[k], st.target[k - 1]);
            Vector3 simDir = sub(simRaw[s][k], simRaw[s][k - 1]);
            float rl = length(rigidDir), sl = length(simDir);
            linkRot[k] = (rl > 1e-6f && sl > 1e-6f) ? rotationBetween(mul(rigidDir, 1.0f / rl), mul(simDir, 1.0f / sl))
                                                    : Quaternion{};
        }
        pointRot[s][0] = nlerpQ(Quaternion{}, linkRot[1], 0.5f);
        for (int k = 1; k < kPoints - 1; k++) pointRot[s][k] = nlerpQ(linkRot[k], linkRot[k + 1], 0.5f);
        pointRot[s][kPoints - 1] = linkRot[kPoints - 1];
    }

    for (const auto &b : bindings_) {
        if (b.influence <= 0.0f) continue;
        Vector3 &pos = positions[b.vertex];
        Vector3 &nrm = normals[b.vertex];
        Vector3 newPos{0, 0, 0}, newNrm{0, 0, 0};
        for (int n = 0; n < 2; n++) {
            float w = b.strandWeight[n];
            if (w <= 0.0f) continue;
            int s = b.strand[n], k = b.segment[n];
            float t = b.along[n];
            const Strand &st = strands_[s];
            Vector3 rigidAt = lerp3(st.target[k], st.target[k + 1], t);
            Vector3 simAt = lerp3(simRaw[s][k], simRaw[s][k + 1], t);
            Quaternion q = nlerpQ(pointRot[s][k], pointRot[s][k + 1], t);
            newPos = add(newPos, mul(add(simAt, rotate(q, sub(pos, rigidAt))), w));
            newNrm = add(newNrm, mul(rotate(q, nrm), w));
        }
        pos = lerp3(pos, newPos, b.influence);
        nrm = lerp3(nrm, newNrm, b.influence);
    }
}

void ClothSim::stepSleeves(float deltaTime, std::vector<Vector3> &positions,
                           const std::vector<Vector3> &jointOrigins, const ClothFrame &frame, bool reset) {
    for (auto &sl : sleeves_) {
        if (sl.vertices.empty() || sl.foreArmJoint >= (int) jointOrigins.size() || sl.handJoint >= (int) jointOrigins.size()) continue;
        Vector3 target = toWorld(mul(add(jointOrigins[sl.foreArmJoint], jointOrigins[sl.handJoint]), 0.5f), frame);
        if (reset) { sl.pos = target; sl.vel = {0, 0, 0}; continue; }
        float dt = std::min(deltaTime, 0.1f);
        int substeps = std::max(1, (int) std::ceil(dt / kMaxSubstep));
        float h = dt / substeps;
        for (int i = 0; i < substeps; i++) {
            Vector3 accel = sub(mul(sub(target, sl.pos), kSleeveStiffness), mul(sl.vel, kSleeveDamping));
            sl.vel = add(sl.vel, mul(accel, h));
            sl.pos = add(sl.pos, mul(sl.vel, h));
        }
        Vector3 lag = sub(sl.pos, target);
        float maxLag = kSleeveMaxLag * frame.scale;
        float len = length(lag);
        if (len > maxLag) { lag = mul(lag, maxLag / len); sl.pos = add(target, lag); }
        Vector3 rawLag = toRaw(add(frame.worldOrigin, lag), frame);
        rawLag = sub(rawLag, frame.normOrigin);
        for (const auto &v : sl.vertices) positions[v.first] = add(positions[v.first], mul(rawLag, v.second));
    }
}
