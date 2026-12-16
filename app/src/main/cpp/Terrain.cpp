#include "Terrain.h"
#include "Lighting.h"
#include "TextureAsset.h"

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include "AndroidOut.h"
#include <atomic>
#include <mutex>
#include <thread>

namespace {
    uint32_t hash(int x, int z, int seed) {
        uint32_t h = (uint32_t) x * 374761393u + (uint32_t) z * 668265263u + (uint32_t) seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    float lattice(int x, int z, int seed) { return (hash(x, z, seed) & 0xffff) / 32767.5f - 1.0f; }

    // Smooth value noise in -1..1. period > 0 wraps the lattice (tileable).
    float noise(float x, float z, int seed, int period = 0) {
        int xi = (int) floorf(x), zi = (int) floorf(z);
        float fx = x - xi, fz = z - zi;
        float u = fx * fx * (3 - 2 * fx), v = fz * fz * (3 - 2 * fz);
        auto L = [&](int a, int b) {
            if (period > 0) { a = ((a % period) + period) % period; b = ((b % period) + period) % period; }
            return lattice(a, b, seed);
        };
        float a = L(xi, zi), b = L(xi + 1, zi), c = L(xi, zi + 1), d = L(xi + 1, zi + 1);
        return (a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v;
    }
    float fbm(float x, float z, int seed, int octaves) {
        float sum = 0, amp = 0.5f, norm = 0;
        for (int o = 0; o < octaves; o++) {
            sum += noise(x, z, seed + o * 31) * amp;
            norm += amp;
            amp *= 0.5f; x *= 2.03f; z *= 2.03f;
        }
        return sum / norm;
    }
    float sstep(float e0, float e1, float x) {
        float t = std::max(0.0f, std::min(1.0f, (x - e0) / (e1 - e0)));
        return t * t * (3 - 2 * t);
    }
    float mix(float a, float b, float t) { return a + (b - a) * t; }

    constexpr float kWaterLevel = -0.22f;   // swamp pools lie flat at this level

    const Settlement::ZoneWorld* gWorld = nullptr;
    const Settlement::ZoneWorld& world() {
        if (!gWorld) gWorld = &Settlement::forZone(99);
        return *gWorld;
    }
    bool steppe() { return world().world == Settlement::World::STEPPE; }
    bool farm() { return world().world == Settlement::World::FARM; }
    bool openLand() { return steppe() || farm(); }   // settlements' clearings, low downs at the edge

    // The wilds before clearings and mountains.
    float wildsBase(float x, float z) {
        Terrain::Biome b = Terrain::biome(x, z);
        float forest = fbm(x * 0.045f, z * 0.045f, 1, 4) * 2.2f;                 // rolling hills
        float tundra = fbm(x * 0.06f, z * 0.06f, 2, 4) * 3.6f + 0.8f;            // rougher, raised
        float swamp = std::max(kWaterLevel, fbm(x * 0.05f, z * 0.05f, 3, 3) * 0.9f - 0.3f);   // flat, pools
        return b.forest * forest + b.tundra * tundra + b.swamp * swamp;
    }
    // The steppe: long low swells with a little roughness on top.
    float steppeBase(float x, float z) {
        return fbm(x * 0.011f, z * 0.011f, 41, 3) * 7.0f + fbm(x * 0.06f, z * 0.06f, 43, 2) * 0.5f;
    }
    // Farmland: near flat, the faintest roll across the paddocks.
    float farmBase(float x, float z) { return fbm(x * 0.012f, z * 0.012f, 51, 2) * 1.4f; }
    float baseHeight(float x, float z) { return steppe() ? steppeBase(x, z) : farm() ? farmBase(x, z) : wildsBase(x, z); }

    // Flat ground at the land's own level: the wilds' fight clearings, the
    // steppe's settlements.
    struct Clearing { float x, z, r, level = 0.0f, core = 0.55f; };   // core: the share of r that is dead level
    std::vector<Clearing> gClearings;
    const Settlement::ZoneWorld* gClearingsFor = nullptr;
    const std::vector<Clearing>& clearings() {
        if (gClearingsFor != &world()) {
            gClearingsFor = &world();
            gClearings.clear();
            if (openLand()) {
                for (const auto& p : world().places)
                    if (p.flatRadius > 0) gClearings.push_back({p.x, p.z, p.flatRadius, 0.0f, p.flatCore});
                gClearings.push_back({world().dungeon.x, world().dungeon.z, 8.0f});
            } else {
                gClearings = {{0, 0, 15}, {-22, -25, 10}, {22, 25, 10}, {25, -8, 9}, {-25, 10, 9}};
            }
            for (auto& k : gClearings) k.level = std::max(baseHeight(k.x, k.z), kWaterLevel + 0.15f);
        }
        return gClearings;
    }

    // Ravines (Settlement::Ravine): the path with each vertex's distance
    // along it and the floor's level there, stepping down from the head and
    // never rising, so the stream always runs downhill.
    struct RavineCut {
        const Settlement::Ravine* r;
        std::vector<float> s, floor;
    };
    std::vector<RavineCut> gRavines;
    const Settlement::ZoneWorld* gRavinesFor = nullptr;
    const std::vector<RavineCut>& ravines() {
        if (gRavinesFor != &world()) {
            gRavinesFor = &world();
            gRavines.clear();
            for (const auto& r : world().ravines) {
                RavineCut c{&r, {}, {}};
                float s = 0, level = 1e9f;
                for (size_t i = 0; i < r.path.size(); i++) {
                    if (i) {
                        float dx = r.path[i].x - r.path[i - 1].x, dz = r.path[i].z - r.path[i - 1].z;
                        float len = sqrtf(dx * dx + dz * dz);
                        s += len;
                        level -= 0.02f * len;   // a gentle fall
                    }
                    // The land's level here, smoothed over a few metres.
                    float land = 0;
                    for (int k = 0; k < 5; k++) land += baseHeight(r.path[i].x + (k - 2) * 3.0f, r.path[i].z) / 5;
                    level = std::min(level, land - r.depth);
                    c.s.push_back(s);
                    c.floor.push_back(level);
                }
                gRavines.push_back(std::move(c));
            }
        }
        return gRavines;
    }
    // Where a point sits against a ravine: distance along it, signed offset
    // to its left, and the floor's level there.
    struct RavineAt { float s, lateral, floor; };
    RavineAt ravineAt(const RavineCut& c, float x, float z) {
        const auto& P = c.r->path;
        RavineAt best{0, 1e9f, 0};
        float bestD = 1e18f;
        for (size_t i = 0; i + 1 < P.size(); i++) {
            float vx = P[i + 1].x - P[i].x, vz = P[i + 1].z - P[i].z, len2 = vx * vx + vz * vz, len = sqrtf(len2);
            float wx = x - P[i].x, wz = z - P[i].z;
            float t = (wx * vx + wz * vz) / len2;
            // The open mouth runs on past the last vertex; the head is closed.
            float tc = std::clamp(t, 0.0f, i + 2 == P.size() ? 1e9f : 1.0f);
            float dx = wx - vx * tc, dz = wz - vz * tc, d2 = dx * dx + dz * dz;
            if (d2 >= bestD) continue;
            bestD = d2;
            float side = (vx * wz - vz * wx) >= 0 ? 1.0f : -1.0f;   // left = (-vz, vx)
            float lat = sqrtf(d2) * side;
            float tf = std::min(tc, 1.0f);
            best = {c.s[i] + tc * len, lat, mix(c.floor[i], c.floor[i + 1], tf) - std::max(0.0f, tc - 1.0f) * len * 0.02f};
        }
        return best;
    }
    // The ravine's ground at a point, or a huge value outside every one.
    float ravineHeight(float x, float z) {
        float h = 1e9f;
        for (const auto& c : ravines()) {
            const auto& r = *c.r;
            RavineAt a = ravineAt(c, x, z);
            float wobble = fbm(x * 0.09f, z * 0.09f, 51, 2) * 2.2f;   // ragged walls
            float off = fabsf(a.lateral) + wobble;
            if (off > r.wallTo + 4.0f) continue;
            // Floor, then walls climbing steeply to the rim and on past it.
            float wall = off < r.floorHalf ? 0.0f
                       : r.depth * sstep(r.floorHalf, r.wallTo, off) + std::max(0.0f, off - r.wallTo) * 0.8f;
            float fromStream = fabsf(a.lateral - r.streamOffset);
            float channel = 0.45f * (1.0f - sstep(r.streamHalf * 0.5f, r.streamHalf * 1.5f, fromStream));
            float bumps = fbm(x * 0.25f, z * 0.25f, 53, 2) * 0.35f * sstep(r.streamHalf * 1.5f, r.streamHalf * 3.5f, fromStream);
            h = std::min(h, a.floor + wall - channel + bumps);
        }
        return h;
    }

    // How worn the steppe's ground is here, 0..1: inside a settlement, along
    // its lanes, and in a ring round each tent (the marks a horde leaves).
    float distToSegment(float x, float z, Settlement::Spot a, Settlement::Spot b) {
        float vx = b.x - a.x, vz = b.z - a.z, wx = x - a.x, wz = z - a.z;
        float t = std::clamp((wx * vx + wz * vz) / std::max(1e-4f, vx * vx + vz * vz), 0.0f, 1.0f);
        float dx = wx - vx * t, dz = wz - vz * t;
        return sqrtf(dx * dx + dz * dz);
    }
    float trample(float x, float z) {
        float t = 0, ring = 0;
        for (const auto& p : world().places) {
            float dx = x - p.x, dz = z - p.z;
            float spread = p.flatRadius > 0 ? p.flatRadius : 90.0f;   // a den spreads along its ravine
            float reach = spread + 40.0f;   // lanes run out past the wall
            if (dx * dx + dz * dz > reach * reach) continue;
            float d = sqrtf(dx * dx + dz * dz);
            if (p.flatRadius > 0) {
                // Worn as far as the level ground goes (a town's wide apron eases out past it, unworn).
                float worn = p.flatCore > 0.56f ? p.flatRadius * p.flatCore : p.flatRadius;
                t = std::max(t, p.trampled * (1.0f - sstep(worn * 0.8f, worn, d)));
            }
            for (size_t i = 0; i + 1 < p.lanes.size(); i += 2)
                t = std::max(t, 1.0f - sstep(1.6f, 3.2f, distToSegment(x, z, p.lanes[i], p.lanes[i + 1])));
            if (d > spread) continue;
            for (const auto& pc : p.pieces) {
                if (pc.piece != Settlement::YURT && pc.piece != Settlement::HIDE_TENT && pc.piece != Settlement::FIREPIT) continue;
                float r = (pc.piece == Settlement::YURT ? 2.7f : pc.piece == Settlement::HIDE_TENT ? 2.1f : 1.4f) * pc.scale;
                float ex = x - pc.x, ez = z - pc.z, e = sqrtf(ex * ex + ez * ez);
                if (e < r + 1.2f) ring = std::max(ring, 1.0f - sstep(0.3f, 1.0f, fabsf(e - r)));
            }
        }
        return std::clamp(t + ring * 0.3f, 0.0f, 1.0f);
    }

    struct Rgb { float r, g, b; };
    Rgb lerp(Rgb a, Rgb b, float t) { return {mix(a.r, b.r, t), mix(a.g, b.g, t), mix(a.b, b.b, t)}; }
    Rgb scale(Rgb a, float k) { return {a.r * k, a.g * k, a.b * k}; }

    const char* kVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;
uniform mat4 uViewProj;
out vec2 vUV;
out vec2 vWorld;
out vec3 vNormal;
out float vNear;
uniform float uFine;
uniform float uFineRange;
void main() {
    vUV = inUV;
    vWorld = inPosition.xz;
    vNormal = inNormal;
    // The fine grain fades in over the last uFineRange (18 m; ~7 m in a crowded fight) to the eye.
    vNear = uFine * clamp(1.0 - distance(inPosition, uEye) / uFineRange, 0.0, 1.0);
    gl_Position = uViewProj * vec4(inPosition, 1.0);
    passWorld(vNormal);
}
)vertex";

    // Colour map x two scales of tiled detail, lit like the main shader.
    const char* kFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in highp vec2 vWorld;
in vec3 vNormal;
in float vNear;
uniform sampler2D uColor;
uniform sampler2D uDetail;
uniform vec3 uLight;   // Lighting.h
out vec4 outColor;
void main() {
    vec3 c = texture(uColor, vUV).rgb;
    // Two scales of the detail: grain (b) multiplies the colour, relief (rg,
    // a normal) tilts the ground's normal so the sun picks out blades,
    // pebbles and cracks.
    // (Scales: a 3.2 m tile - at play distance a blade is a few pixels - and
    // a 9 m one under it so the repeat doesn't show.)
    vec4 d1 = texture(uDetail, vWorld * 0.11 + vec2(0.37, 0.71));
    vec4 d2 = texture(uDetail, vWorld * 0.31);
    float d = d1.b * 0.4 + d2.b * 0.6;
    vec2 rel = (d1.rg - 0.5) * 0.9 + (d2.rg - 0.5) * 1.6;
    // Higher definition up close (graphics pass, 28 Nov): a third, ~1 m tile of the same
    // detail, turned, near the eye only (the close camera looks right down at it).
    if (vNear > 0.01) {
        vec4 d3 = texture(uDetail, mat2(0.8, -0.6, 0.6, 0.8) * vWorld * 0.97 + vec2(0.53, 0.19));
        d += (d3.b - 0.5) * 0.5 * vNear;   // added on top (an average would flatten the grain)
        rel += (d3.rg - 0.5) * 1.3 * vNear;
    }
    c *= 0.66 + 0.68 * d;
    vec3 n = normalize(normalize(vNormal) + vec3(rel.x, 0.0, rel.y));
    // Soft light (Lighting.h); the grain's dark hollows sit a little out of the sun.
    float wrap = sunWrap(n, 0.4) * (0.9 + 0.2 * d);
    vec3 lighting = ambientOf(n) + uSunCol * wrap * sunShadow(n) + pointsAt(n);
    outColor = vec4(finish(c * lighting, 1.0), 1.0);
}
)fragment";

    // Running water: ripples carried downstream (u is metres along, v -1..1
    // across), the sky caught in it, the edges fading into the banks.
    const char* kWaterVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
uniform mat4 uViewProj;
out vec2 vUV;
void main() {
    vUV = inUV;
    gl_Position = uViewProj * vec4(inPosition, 1.0);
    passWorld(vec3(0.0, 1.0, 0.0));
}
)vertex";
    // The wave speeds are whole turns per 600 s, the renderer clock's wrap.
    // highp: the phases run to hundreds of radians down a long stream, and
    // mediump steps them in half radians (the ripples crawled and jumped).
    const char* kWaterFragment = R"fragment(#version 300 es
precision highp float;
in vec2 vUV;
uniform float uTime;
uniform vec3 uLight;   // Lighting.h
out vec4 outColor;
void main() {
    float u = vUV.x, v = vUV.y, t = uTime;
    float a = sin(u * 1.6 - t * 1.497492 + sin(v * 2.4 + u * 0.5) * 1.1) * 0.5 + 0.5;
    float b = sin(u * 3.7 - t * 2.199115 + v * 1.8 + sin(u * 0.9) * 1.6) * 0.5 + 0.5;
    vec3 deep = vec3(0.09, 0.17, 0.18), sky = vec3(0.46, 0.55, 0.62);
    vec3 c = mix(deep, sky, 0.30 + 0.22 * a + 0.12 * b);
    c += vec3(0.85, 0.82, 0.74) * smoothstep(0.55, 0.95, a * b) * 0.22;   // soft glints, no sparkle
    // The shore: in and out along the bank, thinning to clear over the shallows, a pale lap where it meets it.
    float shore = abs(v) + 0.10 * sin(u * 1.3 + 2.0 * sin(u * 0.47) + sign(v)) + 0.05 * sin(u * 3.9 + v * 2.0);
    float lap = smoothstep(0.34, 0.46, shore) * (1.0 - smoothstep(0.46, 0.60, shore));
    c += vec3(0.55, 0.58, 0.56) * lap * (0.10 + 0.14 * a);
    float edge = (1.0 - smoothstep(0.30, 0.68, shore)) * smoothstep(2.5, 6.0, u);   // rises at the spring
    // The sky's own colour in it, darker in shadow; fires on it.
    vec3 lit = c * (uSkyAmb * 1.25 + uSunCol * 0.45 * sunShadow(vec3(0.0, 1.0, 0.0))) + pointsAt(vec3(0.0, 1.0, 0.0)) * 0.6;
    outColor = vec4(finish(lit, 1.0), 0.82 * edge);
}
)fragment";

    GLuint compileStage(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            aout << "Terrain: shader failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    GLuint uploadTexture(const std::vector<uint8_t>& px, int size, bool repeat) {
        GLuint t;
        glGenTextures(1, &t);
        glBindTexture(GL_TEXTURE_2D, t);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        TextureAsset::applyAnisotropy();
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        GLint wrap = repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE;
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap);
        glBindTexture(GL_TEXTURE_2D, 0);
        return t;
    }
}

namespace {
    std::mutex gMapMutex;
    std::vector<int32_t> gMap;
    float gMapHalf = 0.0f, gMapCentreX = 0.0f;
    int gMapVersion = 0;
    // The settlement's streets (Terrain::setTownStreets) and their surface.
    std::vector<std::pair<Settlement::Spot, Settlement::Spot>> gStreets;
    int gStreetTier = 0;
    float gStreetBox[4] = {0, 0, 0, 0};   // min x, max x, min z, max z (+ the width)
}

namespace Terrain {
    int mapVersion() { std::lock_guard<std::mutex> l(gMapMutex); return gMapVersion; }
    bool copyMap(std::vector<int32_t>& out, float& halfExtent, float& centreX, int& version) {
        std::lock_guard<std::mutex> l(gMapMutex);
        if (gMap.empty()) return false;
        out = gMap; halfExtent = gMapHalf; centreX = gMapCentreX; version = gMapVersion;
        return true;
    }
    void setWorld(int zone) { gWorld = &Settlement::forZone(zone); }
    void setTownStreets(const std::vector<std::pair<Settlement::Spot, Settlement::Spot>>& streets, int tier) {
        gStreets = streets;
        gStreetTier = streets.empty() ? 0 : tier;
        gStreetBox[0] = gStreetBox[2] = 1e9f; gStreetBox[1] = gStreetBox[3] = -1e9f;
        for (const auto& s : streets)
            for (const auto& p : {s.first, s.second}) {
                gStreetBox[0] = std::min(gStreetBox[0], p.x - 4.0f); gStreetBox[1] = std::max(gStreetBox[1], p.x + 4.0f);
                gStreetBox[2] = std::min(gStreetBox[2], p.z - 4.0f); gStreetBox[3] = std::max(gStreetBox[3], p.z + 4.0f);
            }
    }
    const Settlement::ZoneWorld& world() { return ::world(); }
    float meshHalfExtent() { return ::world().playHalfExtent + ::world().westExtra * 0.5f + 24.0f; }
    float meshCentreX() { return -::world().westExtra * 0.5f; }
    PlayArea playArea() {
        const auto& w = ::world();
        if (w.box[1] > w.box[0]) return {w.box[0], w.box[1], std::max(-w.box[2], w.box[3]), w.box[2], w.box[3]};
        return {-(w.playHalfExtent + w.westExtra), w.playHalfExtent, w.playHalfExtent, -w.playHalfExtent, w.playHalfExtent};
    }
    int meshCells() { return std::min(kMaxGridCells, std::max(kGridCells, (int) (meshHalfExtent() / 124.0f * kGridCells + 0.5f))); }

    Biome biome(float x, float z) {
        if (openLand()) return {1.0f, 0.0f, 0.0f};   // grassland: the forest's share of everything
        float zz = z + fbm(x * 0.05f, z * 0.05f, 7, 3) * 9.0f;   // ragged borders
        float tundra = sstep(-11.0f, -25.0f, zz);
        float swamp = sstep(11.0f, 25.0f, zz);
        return {1.0f - tundra - swamp, tundra, swamp};
    }

    float streamDistance(float x, float z) {
        float best = 1e9f;
        for (const auto& c : ravines()) best = std::min(best, fabsf(ravineAt(c, x, z).lateral - c.r->streamOffset));
        return best;
    }

    float ravine(float x, float z) {
        float in = 0;
        for (const auto& c : ravines()) {
            float off = fabsf(ravineAt(c, x, z).lateral);
            in = std::max(in, 1.0f - sstep(c.r->floorHalf, c.r->wallTo, off));
        }
        return in;
    }

    float clearing(float x, float z) {
        float c = 0;
        for (const auto& k : clearings()) {
            float d = sqrtf((x - k.x) * (x - k.x) + (z - k.z) * (z - k.z));
            c = std::max(c, 1.0f - sstep(k.r, k.r + 3.0f, d));
        }
        return c;
    }

    const char* biomeName(float x, float z) {
        if (steppe()) return "Steppe";
        if (farm()) return "Farmland";
        Biome b = biome(x, z);
        if (b.tundra > b.forest && b.tundra > b.swamp) return "Tundra";
        if (b.swamp > b.forest) return "Swamp";
        return "Forest";
    }

    float height(float x, float z) {
        float h = baseHeight(x, z);
        for (const auto& c : clearings()) {
            float d = sqrtf((x - c.x) * (x - c.x) + (z - c.z) * (z - c.z));
            if (d < c.r) h = mix(h, c.level, 1.0f - sstep(c.r * c.core, c.r, d));
        }
        float ax = fabsf(x), az = fabsf(z);
        if (openLand()) {
            // Low downs past the play area: the steppe's horizon, not a wall.
            // (A rectangle when the zone has westExtra: x measured from its middle,
            // less the extra half-width, so the rim keeps the same shape.)
            const float edge = ::world().playHalfExtent, wx = ::world().westExtra * 0.5f;
            ax = std::max(0.0f, fabsf(x + wx) - wx);
            float e = powf(powf(ax, 6) + powf(az, 6), 1.0f / 6.0f) + fbm(x * 0.03f, z * 0.03f, 45, 2) * 6.0f;
            float m = sstep(edge - 2.0f, edge + 20.0f, e);
            if (m > 0) h += m * (9.0f + 7.0f * fbm(x * 0.04f, z * 0.04f, 47, 3));
            return std::min(h, ravineHeight(x, z));   // cut through the downs too
        }
        // Mountains: a rounded square ring rising steeply past the play area.
        float e = powf(powf(ax, 6) + powf(az, 6), 1.0f / 6.0f) + fbm(x * 0.08f, z * 0.08f, 5, 2) * 2.5f;
        float m = sstep(37.0f, 52.0f, e);
        if (m > 0) {
            float ridge = 1.0f - fabsf(fbm(x * 0.07f, z * 0.07f, 9, 4));
            h += m * m * (20.0f + 16.0f * ridge * ridge);
        }
        return h;
    }

    bool Mesh::init() {
        std::string vsrc = Lighting::withVertex(kVertex), fsrc = Lighting::withFragment(kFragment);
        GLuint vs = compileStage(GL_VERTEX_SHADER, vsrc.c_str()), fs = compileStage(GL_FRAGMENT_SHADER, fsrc.c_str());
        if (!vs || !fs) return false;
        program_ = glCreateProgram();
        glAttachShader(program_, vs);
        glAttachShader(program_, fs);
        glLinkProgram(program_);
        glDeleteShader(vs);
        glDeleteShader(fs);
        aPos_ = glGetAttribLocation(program_, "inPosition");
        aUV_ = glGetAttribLocation(program_, "inUV");
        aNormal_ = glGetAttribLocation(program_, "inNormal");
        uViewProj_ = glGetUniformLocation(program_, "uViewProj");
        uColor_ = glGetUniformLocation(program_, "uColor");
        uDetail_ = glGetUniformLocation(program_, "uDetail");
        uFine_ = glGetUniformLocation(program_, "uFine");
        uFineRange_ = glGetUniformLocation(program_, "uFineRange");

        // The mesh: heights on a grid, normals from neighbours.
        const int G = meshCells(), N = G + 1;
        const float H = meshHalfExtent(), step = 2 * H / G, X0 = meshCentreX() - H;
        const bool isSteppe = openLand(), isFarm = farm();
        std::vector<float> hs(N * N);
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) hs[j * N + i] = height(X0 + i * step, -H + j * step);
        auto at = [&](int i, int j) { return hs[std::clamp(j, 0, N - 1) * N + std::clamp(i, 0, N - 1)]; };
        std::vector<float> verts;   // pos3 uv2 normal3
        verts.reserve(N * N * 8);
        for (int j = 0; j < N; j++) {
            for (int i = 0; i < N; i++) {
                float dx = (at(i + 1, j) - at(i - 1, j)) / (2 * step), dz = (at(i, j + 1) - at(i, j - 1)) / (2 * step);
                float l = sqrtf(dx * dx + 1 + dz * dz);
                verts.insert(verts.end(), {X0 + i * step, at(i, j), -H + j * step,
                                           (float) i / G, (float) j / G,
                                           -dx / l, 1 / l, -dz / l});
            }
        }
        std::vector<GLushort> idx;
        idx.reserve(G * G * 6);
        tiles_.clear();
        constexpr int kTile = 16;   // cells per tile side (~32 m)
        for (int tj = 0; tj < G; tj += kTile)
            for (int ti = 0; ti < G; ti += kTile) {
                Tile t{(GLsizei) idx.size(), 0, {1e9f, 1e9f, 1e9f}, {-1e9f, -1e9f, -1e9f}};
                for (int j = tj; j < std::min(G, tj + kTile); j++)
                    for (int i = ti; i < std::min(G, ti + kTile); i++) {
                        GLushort a = j * N + i, b = a + 1, c = a + N, d = c + 1;
                        idx.insert(idx.end(), {a, c, b, b, c, d});
                    }
                for (int j = tj; j <= std::min(G, tj + kTile); j++)
                    for (int i = ti; i <= std::min(G, ti + kTile); i++) {
                        float p[3] = {X0 + i * step, at(i, j), -H + j * step};
                        for (int k = 0; k < 3; k++) { t.lo[k] = std::min(t.lo[k], p[k]); t.hi[k] = std::max(t.hi[k], p[k]); }
                    }
                t.count = (GLsizei) idx.size() - t.first;
                tiles_.push_back(t);
            }
        indexCount_ = (GLsizei) idx.size();
        glGenBuffers(1, &vbo_);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &ibo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLushort), idx.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);

        // The colour map, baked once: biome ground, rock on steep slopes,
        // snow on the peaks, pools in the swamp, trampled earth in clearings.
#ifdef __ANDROID__
        constexpr int T = 1024;
#else
        // (RIFTS_GROUND=1024 in the environment: the phone's, to time the two)
        const int T = getenv("RIFTS_GROUND") && atoi(getenv("RIFTS_GROUND")) == 1024 ? 1024 : 2048;   // the PC: 12 cm a texel, so tufts, pebbles and the banks' edges keep their shape
#endif
        std::vector<uint8_t> px(T * T * 4);
        auto sampleH = [&](float gx, float gz) {   // bilinear over the grid, grid units
            int i = std::clamp((int) gx, 0, N - 2), j = std::clamp((int) gz, 0, N - 2);
            float fx = gx - i, fz = gz - j;
            return mix(mix(at(i, j), at(i + 1, j), fx), mix(at(i, j + 1), at(i + 1, j + 1), fx), fz);
        };
        const Rgb grass{0.31f, 0.48f, 0.19f}, grassDark{0.20f, 0.36f, 0.13f}, dirt{0.45f, 0.37f, 0.25f};
        const Rgb snow{0.90f, 0.92f, 0.96f}, snowShade{0.74f, 0.80f, 0.88f}, scree{0.55f, 0.55f, 0.56f};
        const Rgb mud{0.30f, 0.27f, 0.17f}, moss{0.26f, 0.34f, 0.14f}, water{0.12f, 0.20f, 0.20f};
        const Rgb rock{0.45f, 0.43f, 0.41f}, rockDark{0.31f, 0.30f, 0.29f};
        const Rgb steppeGreen{0.38f, 0.44f, 0.21f}, steppeGold{0.55f, 0.50f, 0.27f}, straw{0.63f, 0.57f, 0.36f};
        const Rgb dirtDark{0.33f, 0.27f, 0.19f}, dust{0.55f, 0.46f, 0.32f}, hollow{0.26f, 0.35f, 0.15f};
        const Rgb wetMud{0.22f, 0.18f, 0.12f}, pebble{0.56f, 0.54f, 0.50f}, pebbleDark{0.36f, 0.34f, 0.31f};
        const Rgb lush{0.25f, 0.42f, 0.15f}, lushDark{0.17f, 0.32f, 0.11f};
        const Rgb bed{0.16f, 0.15f, 0.12f}, bedLight{0.30f, 0.28f, 0.23f};
        auto paintRow = [&](int py) {
            for (int pxi = 0; pxi < T; pxi++) {
                float gx = (pxi + 0.5f) / T * G, gz = (py + 0.5f) / T * G;
                float x = X0 + gx * step, z = -H + gz * step;
                float h = sampleH(gx, gz);
                float slope = sqrtf(powf((sampleH(gx + 0.5f, gz) - sampleH(gx - 0.5f, gz)) / step, 2) +
                                    powf((sampleH(gx, gz + 0.5f) - sampleH(gx, gz - 0.5f)) / step, 2));
                float d1 = fbm(x * 0.35f, z * 0.35f, 11, 3), d2 = fbm(x * 1.6f, z * 1.6f, 13, 2);
                if (isSteppe) {
                    // Dry grass in drifts of gold and green, bare earth where it's worn.
                    float d0 = fbm(x * 0.04f, z * 0.04f, 15, 3);
                    Rgb g = lerp(steppeGreen, steppeGold, sstep(-0.35f, 0.35f, d0 + d1 * 0.35f));
                    g = lerp(g, straw, sstep(0.45f, 0.8f, d1 + d2 * 0.4f) * 0.7f);
                    // Nearer to (Cameron, 16 Dec: the ground was one wash): greener hollows and dry rises a few
                    // metres across, tufts and their light tips at hand size, bare earth showing through.
                    float d3 = fbm(x * 0.13f, z * 0.13f, 17, 3), d4 = fbm(x * 3.9f, z * 3.9f, 19, 2);
                    if (!isFarm) {
                        g = lerp(g, hollow, sstep(0.08f, 0.50f, d3) * 0.60f);
                        g = lerp(g, straw, sstep(0.10f, 0.50f, -d3) * 0.42f);
                        g = lerp(g, scale(g, 0.68f), sstep(0.18f, 0.50f, d4 + d2 * 0.35f) * 0.60f);
                        g = lerp(g, scale(g, 1.24f), sstep(0.20f, 0.52f, d2 * 0.3f - d4) * 0.50f);
                        float bare = sstep(0.30f, 0.48f, fbm(x * 0.21f, z * 0.21f, 23, 3) + d4 * 0.20f);
                        g = lerp(g, lerp(dirt, dirtDark, sstep(-0.3f, 0.4f, d2)), bare * 0.75f);
                    }
                    if (isFarm) {
                        // Harvested stubble in header rows (east-west), the
                        // Petersens' last standing wheat to the south-east.
                        const Rgb stubble{0.66f, 0.56f, 0.33f}, stubbleDark{0.50f, 0.41f, 0.23f};
                        const Rgb wheat{0.78f, 0.64f, 0.30f}, wheatDark{0.62f, 0.49f, 0.20f};
                        float rows = 0.5f + 0.5f * sinf(z * 2.1f + d1 * 0.6f);
                        g = lerp(lerp(stubble, stubbleDark, rows * 0.6f), straw, sstep(0.3f, 0.8f, d2) * 0.35f);
                        float standing = sstep(20.0f, 26.0f, x + fbm(x * 0.05f, z * 0.05f, 53, 2) * 5.0f) * sstep(14.0f, 20.0f, z);
                        g = lerp(g, lerp(wheat, wheatDark, sstep(-0.3f, 0.5f, d1)), standing);
                    }
                    // In a ravine: lush green by the water, wet dark stone under it.
                    for (const auto& rc : ravines()) {
                        RavineAt ra = ravineAt(rc, x, z);
                        if (fabsf(ra.lateral) > rc.r->wallTo + 4.0f) continue;
                        float fs = fabsf(ra.lateral - rc.r->streamOffset) + d1 * 0.45f + d2 * 0.30f, sh = rc.r->streamHalf;   // (a ragged bank)
                        float floorness = 1.0f - sstep(rc.r->floorHalf - 1.0f, rc.r->floorHalf + 3.0f, fabsf(ra.lateral));
                        g = lerp(g, lerp(lush, lushDark, sstep(-0.3f, 0.4f, d1)), (1.0f - sstep(1.5f * sh, 6.5f, fs + d3 * 3.0f + d4 * 1.2f)) * 0.80f * floorness);
                        // Wet mud between the grass and the water, where the bank's always damp.
                        g = lerp(g, lerp(wetMud, dirtDark, sstep(-0.2f, 0.5f, d4)), (1.0f - sstep(1.45f * sh, 2.05f * sh, fs + d4 * 0.5f)) * 0.85f);
                        g = lerp(g, lerp(bed, bedLight, sstep(-0.2f, 0.5f, d2)), 1.0f - sstep(0.6f * sh, 1.6f * sh, fs));
                    }
                    float wear = trample(x, z);
                    Rgb earth = lerp(dirt, dirtDark, sstep(-0.2f, 0.5f, d2 + d1 * 0.5f));
                    if (!isFarm) {   // dusty where it's dry, scuffed; grass holds on in patches
                        earth = lerp(earth, dust, sstep(0.02f, 0.42f, d3 + d2 * 0.25f) * 0.65f);
                        earth = scale(earth, 1.0f + 0.22f * d4);
                        wear *= 1.0f - 0.50f * sstep(0.16f, 0.42f, d4 * 0.25f - d3);
                    }
                    g = lerp(g, earth, sstep(0.15f, 0.85f, wear * (0.85f + 0.3f * d2)));
                    if (!isFarm) {   // pebbles: many on worn ground, a few in the grass
                        constexpr float kCell = 0.46f;
                        int pcx = (int) floorf(x / kCell), pcz = (int) floorf(z / kCell);
                        uint32_t ph = hash(pcx, pcz, 61);
                        if ((int) (ph & 31) < (wear > 0.35f ? 5 : 1)) {
                            float r = 0.07f + 0.09f * (((ph >> 5) & 63) / 63.0f);
                            float ox = (pcx + 0.35f + 0.3f * (((ph >> 11) & 63) / 63.0f)) * kCell, oz = (pcz + 0.35f + 0.3f * (((ph >> 17) & 63) / 63.0f)) * kCell;
                            float pd = sqrtf((x - ox) * (x - ox) + (z - oz) * (z - oz));
                            float on = 1.0f - sstep(r * 0.55f, r, pd);
                            g = lerp(g, lerp(pebble, pebbleDark, sstep(-r * 0.6f, r * 0.8f, z - oz)), on * 0.75f);   // (its south side in shade)
                        }
                    }
                    // The settlement's streets (setTownStreets), by how far the town has come:
                    // 1 mud paths, 2 cobbled streets, 3 paved city streets with kerbs.
                    if (gStreetTier > 0 && x > gStreetBox[0] && x < gStreetBox[1] && z > gStreetBox[2] && z < gStreetBox[3]) {
                        float d = 1e9f;
                        for (const auto& s : gStreets) d = std::min(d, distToSegment(x, z, s.first, s.second));
                        static const float kHalf[4] = {0.0f, 1.3f, 2.0f, 2.6f};
                        float half = kHalf[std::min(gStreetTier, 3)] + (gStreetTier == 1 ? 0.35f * d1 : 0.0f);
                        float on = 1.0f - sstep(half - 0.35f, half + 0.15f, d);
                        if (on > 0.0f) {
                            Rgb street;
                            if (gStreetTier == 1) {
                                // Mud: dark and wet, puddled, rutted along its line.
                                street = lerp(mud, Rgb{0.24f, 0.21f, 0.14f}, sstep(-0.1f, 0.6f, d2));
                                street = lerp(street, water, 0.25f * sstep(0.55f, 0.75f, d1 + d2 * 0.3f));
                            } else if (gStreetTier == 2) {
                                // Cobbles: rounded stones 0.45 m across, each its own shade, dark joints between.
                                float cx = x / 0.45f, cz = z / 0.45f + 0.5f * floorf(x / 0.45f);
                                float fx = cx - floorf(cx), fz = cz - floorf(cz);
                                float joint = sstep(0.36f, 0.5f, std::max(fabsf(fx - 0.5f), fabsf(fz - 0.5f)));
                                float shade = (hash((int) floorf(cx), (int) floorf(cz), 91) & 0xff) / 255.0f;
                                street = lerp(Rgb{0.47f, 0.44f, 0.40f}, Rgb{0.36f, 0.34f, 0.31f}, shade);
                                street = lerp(street, Rgb{0.22f, 0.20f, 0.17f}, joint * 0.8f);
                            } else {
                                // City street: pale flagstones 1.2 by 0.8 m in courses, a dark kerb at each edge.
                                float cx = x / 1.2f + 0.5f * floorf(z / 0.8f), cz = z / 0.8f;
                                float fx = cx - floorf(cx), fz = cz - floorf(cz);
                                float joint = std::max(sstep(0.45f, 0.5f, fabsf(fx - 0.5f)), sstep(0.44f, 0.5f, fabsf(fz - 0.5f)));
                                float shade = (hash((int) floorf(cx), (int) floorf(cz), 93) & 0xff) / 255.0f;
                                street = lerp(Rgb{0.66f, 0.63f, 0.58f}, Rgb{0.56f, 0.54f, 0.50f}, shade);
                                street = lerp(street, Rgb{0.33f, 0.31f, 0.28f}, joint * 0.7f);
                                float kerb = sstep(half - 0.6f, half - 0.35f, d) * (1.0f - sstep(half - 0.1f, half + 0.1f, d));
                                street = lerp(street, Rgb{0.30f, 0.29f, 0.28f}, kerb);
                            }
                            g = lerp(g, street, on);
                        }
                    }
                    // The standing lamps' pools (ZoneWorld::lamps), painted into the ground:
                    // free to draw, where blended quads cost the phone 5 fps (GAMEPLAY_UPGRADE_1 step 4).
                    for (const auto& lp : ::world().lamps) {
                        if (!lp.pool) continue;
                        float ddx = x - lp.x, ddz = z - lp.z, r = lp.radius * 0.62f;
                        float dd = ddx * ddx + ddz * ddz;
                        if (dd > r * r) continue;
                        float k = 1.0f - sqrtf(dd) / r;
                        k = k * k * (3.0f - 2.0f * k);
                        Rgb lit{std::min(1.0f, g.r * 1.7f + 0.10f * lp.r), std::min(1.0f, g.g * 1.7f + 0.10f * lp.g), std::min(1.0f, g.b * 1.6f + 0.08f * lp.b)};
                        g = lerp(g, lit, k);
                    }
                    // Rock where it's steep, banded in layers (a ravine's walls),
                    // and darker the steeper it gets so the cut reads from above.
                    float bands = 0.5f + 0.5f * sinf(h * 2.6f + d1 * 1.8f);
                    Rgb face = lerp(lerp(rock, rockDark, sstep(-0.3f, 0.4f, d2)), lerp(rockDark, dirtDark, 0.5f), bands * 0.55f);
                    float steep = sstep(0.6f, 1.0f, slope);
                    g = lerp(g, face, steep);
                    g = scale(g, (0.94f + 0.06f * d2) * (1.0f - 0.28f * sstep(0.8f, 1.6f, slope)));
                    uint8_t* p = &px[(py * T + pxi) * 4];
                    p[0] = (uint8_t) std::clamp(g.r * 255.0f, 0.0f, 255.0f);
                    p[1] = (uint8_t) std::clamp(g.g * 255.0f, 0.0f, 255.0f);
                    p[2] = (uint8_t) std::clamp(g.b * 255.0f, 0.0f, 255.0f);
                    p[3] = 255;
                    continue;
                }
                Biome b = biome(x, z);
                Rgb f = lerp(grass, grassDark, sstep(-0.2f, 0.4f, d1));
                f = lerp(f, dirt, sstep(0.35f, 0.6f, d1 + d2 * 0.3f));
                Rgb t = lerp(snow, snowShade, sstep(-0.1f, 0.5f, d1));
                t = lerp(t, scree, sstep(0.5f, 0.75f, d2 + d1 * 0.4f) * 0.6f);
                Rgb s = lerp(mud, moss, sstep(-0.3f, 0.3f, d1));
                s = lerp(s, water, sstep(kWaterLevel + 0.04f, kWaterLevel + 0.005f, h));
                Rgb c = {f.r * b.forest + t.r * b.tundra + s.r * b.swamp,
                         f.g * b.forest + t.g * b.tundra + s.g * b.swamp,
                         f.b * b.forest + t.b * b.tundra + s.b * b.swamp};
                // Trampled earth towards the middle of each clearing.
                for (const auto& k : clearings()) {
                    float d = sqrtf((x - k.x) * (x - k.x) + (z - k.z) * (z - k.z));
                    if (d < k.r) c = lerp(c, lerp(dirt, c, 0.45f), (1 - sstep(k.r * 0.3f, k.r * 0.8f, d)) * sstep(-0.3f, 0.3f, d2) * 0.6f);
                }
                c = lerp(c, lerp(rock, rockDark, sstep(-0.3f, 0.4f, d2)), sstep(0.55f, 0.9f, slope));
                c = lerp(c, lerp(snow, snowShade, sstep(0.2f, 1.2f, slope)), sstep(10.0f, 15.0f, h + d1 * 2.5f));
                c = scale(c, 0.94f + 0.06f * d2);
                uint8_t* p = &px[(py * T + pxi) * 4];
                p[0] = (uint8_t) std::clamp(c.r * 255.0f, 0.0f, 255.0f);
                p[1] = (uint8_t) std::clamp(c.g * 255.0f, 0.0f, 255.0f);
                p[2] = (uint8_t) std::clamp(c.b * 255.0f, 0.0f, 255.0f);
                p[3] = 255;
            }
        };
        {   // Rows shared out over the cores (what they read - clearings, ravines - was made with the heights above).
            std::atomic<int> next{0};
            auto work = [&] { for (int py; (py = next.fetch_add(1)) < T;) paintRow(py); };
            std::vector<std::thread> helpers;
            for (int i = 1; i < (int) std::clamp(std::thread::hardware_concurrency(), 1u, 8u); i++) helpers.emplace_back(work);
            work();
            for (auto& h : helpers) h.join();
        }
        colorTex_ = uploadTexture(px, T, false);
        {   // The minimap's copy: box-filtered down to kMapRes.
            const int M = kMapRes, F = T / M;
            std::vector<int32_t> m(M * M);
            for (int my = 0; my < M; my++)
                for (int mx = 0; mx < M; mx++) {
                    int r = 0, g = 0, b = 0;
                    for (int dy = 0; dy < F; dy++)
                        for (int dx = 0; dx < F; dx++) {
                            const uint8_t* q = &px[((my * F + dy) * T + mx * F + dx) * 4];
                            r += q[0]; g += q[1]; b += q[2];
                        }
                    int n = F * F;
                    m[my * M + mx] = (int32_t) (0xFF000000u | ((uint32_t) (r / n) << 16) | ((uint32_t) (g / n) << 8) | (uint32_t) (b / n));
                }
            std::lock_guard<std::mutex> l(gMapMutex);
            gMap.swap(m);
            gMapHalf = H;
            gMapCentreX = meshCentreX();
            gMapVersion++;
        }

        // Detail: tileable grain (blades, pebbles) around a mid-grey of 0.5.
        constexpr int D = 256;
        std::vector<uint8_t> dp(D * D * 4);
        for (int y = 0; y < D; y++) {
            for (int x = 0; x < D; x++) {
                float u = x * 32.0f / D, v = y * 32.0f / D;
                float n = noise(u, v, 21, 32) * 0.5f + noise(u * 2, v * 2, 22, 64) * 0.3f + noise(u * 4, v * 4, 23, 128) * 0.2f;
                uint8_t g = (uint8_t) std::clamp((0.5f + 0.5f * n) * 255.0f, 0.0f, 255.0f);
                uint8_t* p = &dp[(y * D + x) * 4];
                p[0] = p[1] = 128; p[2] = g; p[3] = 255;   // flat relief, grain in b (the drawn detail's layout)
            }
        }
        detailTex_ = uploadTexture(dp, D, true);
        buildWater();
        return true;
    }

    // The streams: a strip along each ravine's stream line, just above its
    // floor, so the water lies wherever the channel dips below it.
    void Mesh::buildWater() {
        waterCount_ = 0;
        if (ravines().empty()) return;
        std::string vsrc = Lighting::withVertex(kWaterVertex), fsrc = Lighting::withFragment(kWaterFragment);
        GLuint vs = compileStage(GL_VERTEX_SHADER, vsrc.c_str()), fs = compileStage(GL_FRAGMENT_SHADER, fsrc.c_str());
        if (!vs || !fs) return;
        waterProgram_ = glCreateProgram();
        glAttachShader(waterProgram_, vs);
        glAttachShader(waterProgram_, fs);
        glLinkProgram(waterProgram_);
        glDeleteShader(vs);
        glDeleteShader(fs);
        wPos_ = glGetAttribLocation(waterProgram_, "inPosition");
        wUV_ = glGetAttribLocation(waterProgram_, "inUV");
        wViewProj_ = glGetUniformLocation(waterProgram_, "uViewProj");
        wTime_ = glGetUniformLocation(waterProgram_, "uTime");
        const float H = meshHalfExtent();
        std::vector<float> verts;   // pos3 uv2, three across
        std::vector<GLushort> idx;
        for (const auto& c : ravines()) {
            const auto& r = *c.r;
            const float halfW = r.streamHalf * 2.0f, step = 1.5f;
            int first = (int) (verts.size() / 5), rows = 0;
            for (float s = 2.5f; s < c.s.back() + 40.0f; s += step) {
                // (along() runs straight on past the mouth.)
                Settlement::Spot a = Settlement::detail::along(r.path, s - 1.0f, 0.0f);
                Settlement::Spot b = Settlement::detail::along(r.path, s + 1.0f, 0.0f);
                float dx = b.x - a.x, dz = b.z - a.z, l = sqrtf(dx * dx + dz * dz);
                dx /= l; dz /= l;
                float nx = -dz, nz = dx;   // left
                float cx = (a.x + b.x) / 2 + nx * r.streamOffset, cz = (a.z + b.z) / 2 + nz * r.streamOffset;
                if (fabsf(cx - meshCentreX()) > H || fabsf(cz) > H) break;
                float y = ravineAt(c, cx, cz).floor - 0.08f;
                for (int k = -1; k <= 1; k++)
                    verts.insert(verts.end(), {cx + nx * halfW * k, y, cz + nz * halfW * k, s, (float) k});
                rows++;
            }
            for (int j = 0; j + 1 < rows; j++)
                for (int k = 0; k < 2; k++) {
                    GLushort a = first + j * 3 + k, b = a + 1, cc = a + 3, d = cc + 1;
                    idx.insert(idx.end(), {a, cc, b, b, cc, d});
                }
        }
        waterCount_ = (GLsizei) idx.size();
        glGenBuffers(1, &waterVbo_);
        glBindBuffer(GL_ARRAY_BUFFER, waterVbo_);
        glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(float), verts.data(), GL_STATIC_DRAW);
        glGenBuffers(1, &waterIbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, waterIbo_);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLushort), idx.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    }

    void Mesh::drawWater(const float* viewProj, float seconds) const {
        if (!waterProgram_ || !waterCount_) return;
        GLboolean blend = glIsEnabled(GL_BLEND);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDepthMask(GL_FALSE);
        glUseProgram(waterProgram_);
        Lighting::apply(waterProgram_);
        glUniformMatrix4fv(wViewProj_, 1, GL_FALSE, viewProj);
        glUniform1f(wTime_, fmodf(seconds, 1000.0f));
        glBindBuffer(GL_ARRAY_BUFFER, waterVbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, waterIbo_);
        const GLsizei stride = 5 * sizeof(float);
        glVertexAttribPointer(wPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer(wUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (3 * sizeof(float)));
        glEnableVertexAttribArray(wPos_); glEnableVertexAttribArray(wUV_);
        glDrawElements(GL_TRIANGLES, waterCount_, GL_UNSIGNED_SHORT, (const void*) 0);
        glDisableVertexAttribArray(wPos_); glDisableVertexAttribArray(wUV_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        glDepthMask(GL_TRUE);
        if (!blend) glDisable(GL_BLEND);
    }

    void Mesh::release() {
        if (program_) glDeleteProgram(program_);
        if (waterProgram_) glDeleteProgram(waterProgram_);
        GLuint bufs[4] = {vbo_, ibo_, waterVbo_, waterIbo_};
        glDeleteBuffers(4, bufs);
        GLuint texs[2] = {colorTex_, detailTex_};
        glDeleteTextures(2, texs);
        contextLost();
    }

    void Mesh::draw(const float* viewProj) const {
        if (!program_) return;
        glUseProgram(program_);
        Lighting::apply(program_);
        glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, colorTex_);
        glUniform1i(uColor_, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, detailOverride_ ? detailOverride_ : detailTex_);
        glUniform1i(uDetail_, 1);
        glUniform1f(uFine_, fineDetail);
        glUniform1f(uFineRange_, std::max(1.0f, fineRange));
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        const GLsizei stride = 8 * sizeof(float);
        glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (3 * sizeof(float)));
        glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (5 * sizeof(float)));
        glEnableVertexAttribArray(aPos_); glEnableVertexAttribArray(aUV_); glEnableVertexAttribArray(aNormal_);
        // Only the tiles in the view: a tile is skipped when all 8 corners of its box are off
        // the same side of the frustum (behind the camera, off to a side, past the far plane).
        // Neighbouring drawn tiles are merged into one call.
        auto visible = [&](const Tile& t) {
            if (noCull) return true;
            int out[6] = {0, 0, 0, 0, 0, 0};
            for (int c = 0; c < 8; c++) {
                float x = c & 1 ? t.hi[0] : t.lo[0], y = c & 2 ? t.hi[1] : t.lo[1], z = c & 4 ? t.hi[2] : t.lo[2];
                float cx = viewProj[0] * x + viewProj[4] * y + viewProj[8] * z + viewProj[12];
                float cy = viewProj[1] * x + viewProj[5] * y + viewProj[9] * z + viewProj[13];
                float cz = viewProj[2] * x + viewProj[6] * y + viewProj[10] * z + viewProj[14];
                float cw = viewProj[3] * x + viewProj[7] * y + viewProj[11] * z + viewProj[15];
                out[0] += cx < -cw; out[1] += cx > cw; out[2] += cy < -cw; out[3] += cy > cw; out[4] += cz < -cw; out[5] += cz > cw;
            }
            for (int k = 0; k < 6; k++) if (out[k] == 8) return false;
            return true;
        };
        tilesTotal = (int) tiles_.size();
        tilesDrawn = 0;
        GLsizei runFirst = 0, runCount = 0;
        for (const Tile& t : tiles_) {
            if (!visible(t)) continue;
            tilesDrawn++;
            if (runCount > 0 && runFirst + runCount == t.first) { runCount += t.count; continue; }
            if (runCount > 0) glDrawElements(GL_TRIANGLES, runCount, GL_UNSIGNED_SHORT, (const void*) (runFirst * sizeof(GLushort)));
            runFirst = t.first; runCount = t.count;
        }
        if (runCount > 0) glDrawElements(GL_TRIANGLES, runCount, GL_UNSIGNED_SHORT, (const void*) (runFirst * sizeof(GLushort)));
        glDisableVertexAttribArray(aPos_); glDisableVertexAttribArray(aUV_); glDisableVertexAttribArray(aNormal_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
}
