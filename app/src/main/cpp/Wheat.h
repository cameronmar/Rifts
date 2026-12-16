#ifndef RIFTS_WHEAT_H
#define RIFTS_WHEAT_H

// Standing wheat as real geometry (docs/PROLOGUE_LAYOUT.md section 2, GAMEPLAY_UPGRADE_1
// step 4): clumps of three crossed stalk cards, waist high, swaying in the wind in the
// vertex shader. One static buffer cut into 8 m chunks; only chunks near the camera's
// focus are drawn. Reusable for Free Ground's farms: give build() the ground it covers.

#include <GLES3/gl3.h>
#include <functional>
#include <vector>

class WheatField {
public:
    bool init();      // shader and texture (GL context needed)
    void release();
    // Plants clumps on every point inside [x0,x1]x[z0,z1] where `grows` says so.
    void build(float x0, float x1, float z0, float z1, const std::function<bool(float, float)>& grows,
               const std::function<float(float, float)>& groundY, float density = 2.2f);
    inline static bool noCull = false;   // debug gfx 1048576
    inline static int skipped = 0;       // chunks out of view, not drawn (the PERF line)
    void clear() { chunks_.clear(); built_ = false; }
    bool built() const { return built_; }
    void draw(const float* viewProj, float focusX, float focusZ, float timeSeconds, float range = 42.0f) const;
    int clumps() const { return clumps_; }

private:
    struct Chunk { float cx, cz; GLsizei first, count; float cy, r; };   // (cy, r: its bounding sphere)
    std::vector<Chunk> chunks_;
    GLuint program_ = 0, vbo_ = 0, ibo_ = 0, tex_ = 0;
    GLint aPos_ = -1, aUV_ = -1, aSeed_ = -1, uViewProj_ = -1, uTime_ = -1, uTex_ = -1;
    bool built_ = false;
    int clumps_ = 0;
};

#endif  // RIFTS_WHEAT_H
