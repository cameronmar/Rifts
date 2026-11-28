#ifndef RIFTS_LIGHTING_H
#define RIFTS_LIGHTING_H

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <vector>

// The scene's light, shared by every lit shader (Renderer's static shader,
// GpuSkinning, Props, Terrain and its water). Each draws its fragments with
// the GLSL in kGlsl below: a sun (or moon) from a direction with a soft
// wrap, sky light from above and bounce from below, up to kMaxPoints fires
// and spells lighting what's near them, the shadow map (Renderer's
// shadowPass), distance fog into the sky colour, and a soft highlight
// shoulder so bright surfaces keep their shading instead of clipping.
//
// A story zone picks the Look (Renderer::syncWorld); Renderer::render fills
// gFrame once a frame (camera, fog colour = the sky behind everything, the
// lights near the player) and each program uploads it the first time it's
// used that frame (apply).
namespace Lighting {
    struct Look {
        float light[3];      // multiplies the old flat light (water still uses it)
        float sky[3];        // the clear colour behind everything (fixedSky)
        bool fixedSky;
        float sunDir[3];     // toward the sun or moon
        float sunCol[3];     // its direct light
        float skyAmb[3];     // light from the sky above
        float groundAmb[3];  // bounce from the ground below
        float fog[3];        // start (m from the eye), end, how far it goes at the end (0..1)
    };
    inline Look gLook = {{1.0f, 1.0f, 1.0f}, {0.4f, 0.6f, 0.9f}, false,
                         {0.42f, 0.78f, 0.46f}, {0.70f, 0.65f, 0.56f}, {0.50f, 0.56f, 0.68f}, {0.33f, 0.30f, 0.26f},
                         {28.0f, 85.0f, 0.45f}};
    inline const float* light() { return gLook.light; }

    // Day: a high sun a little behind the camera's left (the camera looks
    // north-ish), so faces turned to the player are lit and shadows fall away.
    constexpr Look kDay = {{1.0f, 1.0f, 1.0f}, {0.4f, 0.6f, 0.9f}, false,
                           {0.42f, 0.78f, 0.46f}, {0.70f, 0.65f, 0.56f}, {0.50f, 0.56f, 0.68f}, {0.33f, 0.30f, 0.26f},
                           {28.0f, 85.0f, 0.45f}};
    // Midnight: a bright moon - readable, still night; the fires carry the warmth.
    constexpr Look kMidnight = {{0.60f, 0.64f, 0.84f}, {0.04f, 0.05f, 0.11f}, true,
                                {-0.35f, 0.80f, 0.48f}, {0.52f, 0.58f, 0.82f}, {0.20f, 0.24f, 0.38f}, {0.10f, 0.10f, 0.13f},
                                {14.0f, 52.0f, 0.80f}};
    // The steppe's bruise-coloured dusk: a low sun in the west, long shadows.
    constexpr Look kSteppeDusk = {{0.92f, 0.84f, 0.86f}, {0.36f, 0.30f, 0.42f}, true,
                                  {-0.80f, 0.42f, 0.30f}, {0.98f, 0.64f, 0.44f}, {0.40f, 0.36f, 0.52f}, {0.28f, 0.21f, 0.19f},
                                  {20.0f, 70.0f, 0.60f}};
    // Inside silo seven: no moon, the roof's light and the chute's gold (a point light).
    constexpr Look kSiloInside = {{0.60f, 0.64f, 0.84f}, {0.01f, 0.01f, 0.012f}, true,
                                  {0.15f, 1.0f, 0.25f}, {0.44f, 0.40f, 0.33f}, {0.32f, 0.30f, 0.27f}, {0.19f, 0.17f, 0.14f},
                                  {40.0f, 90.0f, 0.0f}};
    inline Look gWorldLook = kDay;   // the zone's (syncWorld); gLook is this frame's

    constexpr int kMaxPoints = 4;
    struct Frame {
        int serial = 0;
        float invViewProj[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float eye[3] = {0, 10, 10};
        float fogCol[3] = {0.4f, 0.6f, 0.9f};
        float fogScale = 1.0f;   // 0 = no fog (the creator, silo seven's room)
        int points = 0;
        float pointPos[kMaxPoints * 4] = {};
        float pointCol[kMaxPoints * 4] = {};
        // The shadow map: light-space matrix (world -> 0..1 texture + depth).
        float shadowMat[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float shadowOn = 0.0f;
        GLuint shadowTex = 0;
        float shadowTexel = 1.0f / 1024.0f;
        float shadowOffset = 1.0f;   // how far the lookup is nudged off the surface (1 = world scale)
        // The colour grade (GAMEPLAY_UPGRADE_1 step 5): shadows and highlights tinted toward
        // the zone's grade, a gentle contrast curve; and the soft four-tap shadow edge (High).
        float gradeShadow[3] = {1, 1, 1}, gradeHigh[3] = {1, 1, 1};
        float gradeAmount = 0.0f, contrast = 0.0f, softShadow = 0.0f;
        // ...the soft edge only in a ring round the player (shadow-map u, v, radius): beyond it one
        // tap (Cameron, 29 Nov: the detail where the fight is; the ring shrinks in a crowd).
        float softRing[3] = {0.5f, 0.5f, 2.0f};
    };
    // Each zone's grade: {shadow tint, highlight tint, contrast}.
    struct Grade { float shadow[3], high[3], contrast; };
    // The prologue's midnight: cold blue in the dark, the lamps kept warm.
    constexpr Grade kGradeMidnight = {{0.86f, 0.95f, 1.18f}, {1.06f, 1.00f, 0.90f}, 0.16f};
    // The steppe: dusty gold, a little rose in the shade.
    constexpr Grade kGradeSteppe = {{1.02f, 0.94f, 0.98f}, {1.12f, 1.02f, 0.80f}, 0.12f};
    constexpr Grade kGradeNeutral = {{1, 1, 1}, {1, 1, 1}, 0.08f};
    inline Frame gFrame;
    inline void setGrade(const Grade& g, float amount) {
        for (int i = 0; i < 3; i++) { gFrame.gradeShadow[i] = g.shadow[i]; gFrame.gradeHigh[i] = g.high[i]; }
        gFrame.gradeAmount = amount;
        gFrame.contrast = g.contrast * amount;
    }

    // Lights offered this frame; the nearest kMaxPoints to the focus are kept.
    struct Point { float x, y, z, r, cr, cg, cb, d2; };
    inline std::vector<Point> gOffered;
    inline void offer(float x, float y, float z, float radius, float r, float g, float b) {
        gOffered.push_back({x, y, z, radius, r, g, b, 0.0f});
    }
    inline void choosePoints(float fx, float fz) {
        for (auto& p : gOffered) p.d2 = (p.x - fx) * (p.x - fx) + (p.z - fz) * (p.z - fz) - p.r * p.r;
        std::sort(gOffered.begin(), gOffered.end(), [](const Point& a, const Point& b) { return a.d2 < b.d2; });
        int n = std::min((int) gOffered.size(), kMaxPoints);
        gFrame.points = n;
        for (int i = 0; i < n; i++) {
            const Point& p = gOffered[i];
            float* q = gFrame.pointPos + i * 4; q[0] = p.x; q[1] = p.y; q[2] = p.z; q[3] = p.r;
            float* c = gFrame.pointCol + i * 4; c[0] = p.cr; c[1] = p.cg; c[2] = p.cb; c[3] = 1.0f;
        }
        gOffered.clear();
    }

    // Column-major 4x4 inverse (double inside, for the view-projection).
    inline bool invert(const float* m, float* out) {
        double inv[16], d[16];
        for (int i = 0; i < 16; i++) d[i] = m[i];
        inv[0] = d[5] * d[10] * d[15] - d[5] * d[11] * d[14] - d[9] * d[6] * d[15] + d[9] * d[7] * d[14] + d[13] * d[6] * d[11] - d[13] * d[7] * d[10];
        inv[4] = -d[4] * d[10] * d[15] + d[4] * d[11] * d[14] + d[8] * d[6] * d[15] - d[8] * d[7] * d[14] - d[12] * d[6] * d[11] + d[12] * d[7] * d[10];
        inv[8] = d[4] * d[9] * d[15] - d[4] * d[11] * d[13] - d[8] * d[5] * d[15] + d[8] * d[7] * d[13] + d[12] * d[5] * d[11] - d[12] * d[7] * d[9];
        inv[12] = -d[4] * d[9] * d[14] + d[4] * d[10] * d[13] + d[8] * d[5] * d[14] - d[8] * d[6] * d[13] - d[12] * d[5] * d[10] + d[12] * d[6] * d[9];
        inv[1] = -d[1] * d[10] * d[15] + d[1] * d[11] * d[14] + d[9] * d[2] * d[15] - d[9] * d[3] * d[14] - d[13] * d[2] * d[11] + d[13] * d[3] * d[10];
        inv[5] = d[0] * d[10] * d[15] - d[0] * d[11] * d[14] - d[8] * d[2] * d[15] + d[8] * d[3] * d[14] + d[12] * d[2] * d[11] - d[12] * d[3] * d[10];
        inv[9] = -d[0] * d[9] * d[15] + d[0] * d[11] * d[13] + d[8] * d[1] * d[15] - d[8] * d[3] * d[13] - d[12] * d[1] * d[11] + d[12] * d[3] * d[9];
        inv[13] = d[0] * d[9] * d[14] - d[0] * d[10] * d[13] - d[8] * d[1] * d[14] + d[8] * d[2] * d[13] + d[12] * d[1] * d[10] - d[12] * d[2] * d[9];
        inv[2] = d[1] * d[6] * d[15] - d[1] * d[7] * d[14] - d[5] * d[2] * d[15] + d[5] * d[3] * d[14] + d[13] * d[2] * d[7] - d[13] * d[3] * d[6];
        inv[6] = -d[0] * d[6] * d[15] + d[0] * d[7] * d[14] + d[4] * d[2] * d[15] - d[4] * d[3] * d[14] - d[12] * d[2] * d[7] + d[12] * d[3] * d[6];
        inv[10] = d[0] * d[5] * d[15] - d[0] * d[7] * d[13] - d[4] * d[1] * d[15] + d[4] * d[3] * d[13] + d[12] * d[1] * d[7] - d[12] * d[3] * d[5];
        inv[14] = -d[0] * d[5] * d[14] + d[0] * d[6] * d[13] + d[4] * d[1] * d[14] - d[4] * d[2] * d[13] - d[12] * d[1] * d[6] + d[12] * d[2] * d[5];
        inv[3] = -d[1] * d[6] * d[11] + d[1] * d[7] * d[10] + d[5] * d[2] * d[11] - d[5] * d[3] * d[10] - d[9] * d[2] * d[7] + d[9] * d[3] * d[6];
        inv[7] = d[0] * d[6] * d[11] - d[0] * d[7] * d[10] - d[4] * d[2] * d[11] + d[4] * d[3] * d[10] + d[8] * d[2] * d[7] - d[8] * d[3] * d[6];
        inv[11] = -d[0] * d[5] * d[11] + d[0] * d[7] * d[9] + d[4] * d[1] * d[11] - d[4] * d[3] * d[9] - d[8] * d[1] * d[7] + d[8] * d[3] * d[5];
        inv[15] = d[0] * d[5] * d[10] - d[0] * d[6] * d[9] - d[4] * d[1] * d[10] + d[4] * d[2] * d[9] + d[8] * d[1] * d[6] - d[8] * d[2] * d[5];
        double det = d[0] * inv[0] + d[1] * inv[4] + d[2] * inv[8] + d[3] * inv[12];
        if (std::fabs(det) < 1e-20) return false;
        det = 1.0 / det;
        for (int i = 0; i < 16; i++) out[i] = (float) (inv[i] * det);
        return true;
    }

    // Shared GLSL. The vertex stage does nearly all of it, per vertex (a
    // phone's fragment budget is small): the world position (from the clip
    // position), where it falls in the shadow map (nudged off the surface
    // along its normal), the fires' light and the fog. The fragment stage
    // reads the shadow map once (a hardware 2x2 compare) and lights.
    inline const char* kVertexGlsl = R"glsl(
uniform highp mat4 uInvVP;
uniform highp mat4 uShadowMat;
uniform float uShadowOffset;
uniform mediump vec3 uSunDir;
uniform highp vec3 uEye;
uniform vec3 uFogK;
uniform highp vec4 uPointPos[4];
uniform vec4 uPointCol[4];
uniform int uPointCount;
// Characters: the fires' light worked out once for the whole figure (on the
// CPU, objectPoints) instead of at every vertex - they're small, and many.
uniform vec3 uObjPoint;
uniform float uObjPointOn;
out highp vec3 vShadowL;
out mediump vec3 vPointL;
out mediump float vFogL;
void passWorld(vec3 nIn) {
    highp vec4 w4 = uInvVP * gl_Position;
    highp vec3 w = w4.xyz / w4.w;
    vec3 n = normalize(nIn);
    float ndl = dot(n, uSunDir);
    highp vec3 p = w + (n * 0.05 + uSunDir * mix(0.10, 0.03, clamp(ndl, 0.0, 1.0))) * uShadowOffset;
    vShadowL = (uShadowMat * vec4(p, 1.0)).xyz;
    vec3 sum = uObjPoint;
    for (int i = 0; i < 4; i++) {
        if (i >= uPointCount || uObjPointOn > 0.5) break;
        highp vec3 d = uPointPos[i].xyz - w;
        highp float dist = length(d);
        float k = clamp(1.0 - dist / uPointPos[i].w, 0.0, 1.0);
        float lit = clamp(dot(n, d / max(dist, 0.001)) * 0.65 + 0.35, 0.0, 1.0);
        sum += uPointCol[i].rgb * (k * k) * lit;
    }
    vPointL = sum;
    highp float e = distance(w, uEye);
    float f = clamp((e - uFogK.x) / max(1.0, uFogK.y - uFogK.x), 0.0, 1.0);
    vFogL = f * f * (3.0 - 2.0 * f) * uFogK.z;
}
)glsl";

    inline const char* kGlsl = R"glsl(
in highp vec3 vShadowL;
in mediump vec3 vPointL;
in mediump float vFogL;
uniform mediump vec3 uSunDir;
uniform vec3 uSunCol;
uniform vec3 uSkyAmb;
uniform vec3 uGroundAmb;
uniform vec3 uFogCol;
uniform float uShadowOn;
uniform highp sampler2DShadow uShadowMap;
uniform highp float uShadowOffset;   // (also the vertex stage's; highp there by default, so highp here too)
uniform float uSoftShadow;    // the four-tap edge (the creator, and High quality)
uniform highp vec3 uSoftRing; // ...within this ring of the player (shadow-map xy, radius)

vec3 ambientOf(vec3 n) { return mix(uGroundAmb, uSkyAmb, n.y * 0.5 + 0.5); }
float sunShadow(vec3 n) {
    if (uShadowOn < 0.5) return 1.0;
    highp vec3 q = vShadowL;
    if (q.x < 0.0 || q.x > 1.0 || q.y < 0.0 || q.y > 1.0 || q.z > 1.0) return 1.0;
    // Four taps a texel and a half apart (each a hardware 2x2 compare): soft edges, and a grazing surface's
    // shadow breaking up into steps (a chin's on the neck in the creator) averages out.
    const float t = 1.5 / 1536.0;
    float z = q.z - 0.0006;
    // (the creator only - uShadowOffset under 0.5 - so the game's frame doesn't pay for three more taps)
    float sh = texture(uShadowMap, vec3(q.xy, z));
    float soft = uShadowOffset < 0.5 ? 1.0 : uSoftShadow * clamp((uSoftRing.z - distance(q.xy, uSoftRing.xy)) * 4.0 / uSoftRing.z, 0.0, 1.0);
    if (soft > 0.0)
        sh = mix(sh, 0.25 * (texture(uShadowMap, vec3(q.xy + vec2(-t, -t * 0.5), z)) + texture(uShadowMap, vec3(q.xy + vec2(t, t * 0.5), z))
                   + texture(uShadowMap, vec3(q.xy + vec2(-t * 0.5, t), z)) + texture(uShadowMap, vec3(q.xy + vec2(t * 0.5, -t), z))), soft);
    vec2 e = min(q.xy, 1.0 - q.xy);
    return mix(1.0, sh, clamp(min(e.x, e.y) * 12.0, 0.0, 1.0));
}
float sunWrap(vec3 n, float spread) { return clamp((dot(n, uSunDir) + spread) / (1.0 + spread), 0.0, 1.0); }
vec3 pointsAt(vec3 n) { return vPointL; }
// Fog into the sky colour, then a soft shoulder over the brightest light so
// highlights keep some shape.
vec3 finish(vec3 c, float fogAmount) {
    c = mix(c, uFogCol, vFogL * fogAmount);
    vec3 over = max(c - 0.82, vec3(0.0));
    c = c - over + over / (1.0 + 1.6 * over);
    return c;
}
)glsl";

    // A shader's sources with the shared parts spliced in after the first
    // line that starts with "precision" (fragment) or "#version" (vertex).
    inline std::string withFragment(const char* src) {
        std::string s(src);
        size_t p = s.find("precision");
        if (p == std::string::npos) return s;
        p = s.find('\n', p);
        return s.substr(0, p + 1) + kGlsl + s.substr(p + 1);
    }
    inline std::string withVertex(const char* src) {
        std::string s(src);
        size_t p = s.find('\n');
        return s.substr(0, p + 1) + kVertexGlsl + s.substr(p + 1);
    }

    // Uploads the frame's lighting to program (once a frame per program;
    // GL keeps a program's uniforms). Call after glUseProgram.
    struct Locs { int serial = -1; GLint inv, sunDir, sunCol, sky, ground, fogCol, fogK, eye, pPos, pCol, pCount, sMat, sOn, sTexel, sMap, light, sOff, oPoint, oOn, gS, gH, gA, soft, ring; };
    inline std::unordered_map<GLuint, Locs> gLocs;
    inline void contextLost() { gLocs.clear(); }
    // The fires' light on a figure standing at (x, y, z) - lit from all round
    // (the vertex loop's wrap, averaged) - set for the program's next draws;
    // on = false goes back to lighting each vertex (props, the room).
    inline void objectPoints(GLuint program, bool on, float x = 0, float y = 0, float z = 0) {
        auto it = gLocs.find(program);
        if (it == gLocs.end() || it->second.oOn < 0) return;
        float sum[3] = {0, 0, 0};
        if (on)
            for (int i = 0; i < gFrame.points; i++) {
                const float* p = gFrame.pointPos + i * 4;
                float dx = p[0] - x, dy = p[1] - (y + 1.0f), dz = p[2] - z;
                float k = std::max(0.0f, 1.0f - std::sqrt(dx * dx + dy * dy + dz * dz) / p[3]);
                for (int c = 0; c < 3; c++) sum[c] += gFrame.pointCol[i * 4 + c] * k * k * 0.62f;
            }
        glUniform1f(it->second.oOn, on ? 1.0f : 0.0f);
        glUniform3fv(it->second.oPoint, 1, sum);
    }
    inline void apply(GLuint program) {
        auto it = gLocs.find(program);
        if (it == gLocs.end()) {
            Locs l;
            l.inv = glGetUniformLocation(program, "uInvVP");
            l.sunDir = glGetUniformLocation(program, "uSunDir");
            l.sunCol = glGetUniformLocation(program, "uSunCol");
            l.sky = glGetUniformLocation(program, "uSkyAmb");
            l.ground = glGetUniformLocation(program, "uGroundAmb");
            l.fogCol = glGetUniformLocation(program, "uFogCol");
            l.fogK = glGetUniformLocation(program, "uFogK");
            l.eye = glGetUniformLocation(program, "uEye");
            l.pPos = glGetUniformLocation(program, "uPointPos");
            l.pCol = glGetUniformLocation(program, "uPointCol");
            l.pCount = glGetUniformLocation(program, "uPointCount");
            l.sMat = glGetUniformLocation(program, "uShadowMat");
            l.sOn = glGetUniformLocation(program, "uShadowOn");
            l.sTexel = glGetUniformLocation(program, "uShadowTexel");
            l.sMap = glGetUniformLocation(program, "uShadowMap");
            l.light = glGetUniformLocation(program, "uLight");
            l.sOff = glGetUniformLocation(program, "uShadowOffset");
            l.oPoint = glGetUniformLocation(program, "uObjPoint");
            l.oOn = glGetUniformLocation(program, "uObjPointOn");
            l.gS = glGetUniformLocation(program, "uGradeShadow");
            l.gH = glGetUniformLocation(program, "uGradeHigh");
            l.gA = glGetUniformLocation(program, "uGrade");
            l.soft = glGetUniformLocation(program, "uSoftShadow");
            l.ring = glGetUniformLocation(program, "uSoftRing");
            it = gLocs.emplace(program, l).first;
        }
        Locs& l = it->second;
        if (l.serial == gFrame.serial) return;
        l.serial = gFrame.serial;
        const Look& k = gLook;
        float len = std::sqrt(k.sunDir[0] * k.sunDir[0] + k.sunDir[1] * k.sunDir[1] + k.sunDir[2] * k.sunDir[2]);
        if (l.inv >= 0) glUniformMatrix4fv(l.inv, 1, GL_FALSE, gFrame.invViewProj);
        if (l.sunDir >= 0) glUniform3f(l.sunDir, k.sunDir[0] / len, k.sunDir[1] / len, k.sunDir[2] / len);
        // The zone's grade rides on the light itself (a per-pixel grade cost the phone 5 fps):
        // the ambient (what lights the shadows) toward the shadow tint, the sun or moon toward
        // the highlight tint.
        const float ga = gFrame.gradeAmount;
        float sun[3], sky[3], ground[3];
        for (int i = 0; i < 3; i++) {
            float sh = 1.0f + (gFrame.gradeShadow[i] - 1.0f) * ga, hi = 1.0f + (gFrame.gradeHigh[i] - 1.0f) * ga;
            sun[i] = k.sunCol[i] * hi; sky[i] = k.skyAmb[i] * sh; ground[i] = k.groundAmb[i] * sh;
        }
        if (l.sunCol >= 0) glUniform3fv(l.sunCol, 1, sun);
        if (l.sky >= 0) glUniform3fv(l.sky, 1, sky);
        if (l.ground >= 0) glUniform3fv(l.ground, 1, ground);
        if (l.fogCol >= 0) glUniform3fv(l.fogCol, 1, gFrame.fogCol);
        if (l.fogK >= 0) glUniform3f(l.fogK, k.fog[0], k.fog[1], k.fog[2] * gFrame.fogScale);
        if (l.eye >= 0) glUniform3fv(l.eye, 1, gFrame.eye);
        if (l.pPos >= 0) glUniform4fv(l.pPos, kMaxPoints, gFrame.pointPos);
        if (l.pCol >= 0) glUniform4fv(l.pCol, kMaxPoints, gFrame.pointCol);
        if (l.pCount >= 0) glUniform1i(l.pCount, gFrame.points);
        if (l.sMat >= 0) glUniformMatrix4fv(l.sMat, 1, GL_FALSE, gFrame.shadowMat);
        if (l.sOn >= 0) glUniform1f(l.sOn, gFrame.shadowOn);
        if (l.sTexel >= 0) glUniform1f(l.sTexel, gFrame.shadowTexel);
        if (l.sMap >= 0) glUniform1i(l.sMap, 5);   // the shadow map lives on unit 5
        if (l.light >= 0) glUniform3fv(l.light, 1, k.light);
        if (l.sOff >= 0) glUniform1f(l.sOff, gFrame.shadowOffset);
        if (l.soft >= 0) glUniform1f(l.soft, gFrame.softShadow);
        if (l.ring >= 0) glUniform3fv(l.ring, 1, gFrame.softRing);
    }
}

#endif //RIFTS_LIGHTING_H
