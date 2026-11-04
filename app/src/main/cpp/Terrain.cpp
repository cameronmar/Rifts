#include "Terrain.h"
#include "TextureAsset.h"

#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>
#include "AndroidOut.h"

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
        if (!gWorld) gWorld = &Settlement::forZone(0);
        return *gWorld;
    }
    bool steppe() { return world().world == Settlement::World::STEPPE; }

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
    float baseHeight(float x, float z) { return steppe() ? steppeBase(x, z) : wildsBase(x, z); }

    // Flat ground at the land's own level: the wilds' fight clearings, the
    // steppe's settlements.
    struct Clearing { float x, z, r, level; };
    std::vector<Clearing> gClearings;
    const Settlement::ZoneWorld* gClearingsFor = nullptr;
    const std::vector<Clearing>& clearings() {
        if (gClearingsFor != &world()) {
            gClearingsFor = &world();
            gClearings.clear();
            if (steppe()) {
                for (const auto& p : world().places) gClearings.push_back({p.x, p.z, p.flatRadius});
                gClearings.push_back({world().dungeon.x, world().dungeon.z, 8.0f});
            } else {
                gClearings = {{0, 0, 15}, {-22, -25, 10}, {22, 25, 10}, {25, -8, 9}, {-25, 10, 9}};
            }
            for (auto& k : gClearings) k.level = std::max(baseHeight(k.x, k.z), kWaterLevel + 0.15f);
        }
        return gClearings;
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
            float reach = p.flatRadius + 40.0f;   // lanes run out past the wall
            if (dx * dx + dz * dz > reach * reach) continue;
            float d = sqrtf(dx * dx + dz * dz);
            t = std::max(t, p.trampled * (1.0f - sstep(p.flatRadius * 0.8f, p.flatRadius, d)));
            for (size_t i = 0; i + 1 < p.lanes.size(); i += 2)
                t = std::max(t, 1.0f - sstep(1.6f, 3.2f, distToSegment(x, z, p.lanes[i], p.lanes[i + 1])));
            if (d > p.flatRadius) continue;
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
void main() {
    vUV = inUV;
    vWorld = inPosition.xz;
    vNormal = inNormal;
    gl_Position = uViewProj * vec4(inPosition, 1.0);
}
)vertex";

    // Colour map x two scales of tiled detail, lit like the main shader.
    const char* kFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in vec2 vWorld;
in vec3 vNormal;
uniform sampler2D uColor;
uniform sampler2D uDetail;
out vec4 outColor;
void main() {
    vec3 c = texture(uColor, vUV).rgb;
    float d = texture(uDetail, vWorld * 0.31).r * 0.55 + texture(uDetail, vWorld * 1.37).r * 0.45;
    c *= 0.7 + 0.6 * d;
    vec3 n = normalize(vNormal);
    // Soft light - same as the static shader in Renderer.cpp.
    vec3 sun = normalize(vec3(0.4, 1.0, 0.35));
    float wrap = clamp((dot(n, sun) + 0.4) / 1.4, 0.0, 1.0);
    vec3 ambient = mix(vec3(0.36, 0.33, 0.30), vec3(0.55, 0.60, 0.70), n.y * 0.5 + 0.5);
    outColor = vec4(c * (ambient + vec3(0.62, 0.59, 0.54) * wrap), 1.0);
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

namespace Terrain {
    void setWorld(int zone) { gWorld = &Settlement::forZone(zone); }
    const Settlement::ZoneWorld& world() { return ::world(); }
    float meshHalfExtent() { return ::world().playHalfExtent + 24.0f; }

    Biome biome(float x, float z) {
        if (steppe()) return {1.0f, 0.0f, 0.0f};   // grassland: the forest's share of everything
        float zz = z + fbm(x * 0.05f, z * 0.05f, 7, 3) * 9.0f;   // ragged borders
        float tundra = sstep(-11.0f, -25.0f, zz);
        float swamp = sstep(11.0f, 25.0f, zz);
        return {1.0f - tundra - swamp, tundra, swamp};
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
        Biome b = biome(x, z);
        if (b.tundra > b.forest && b.tundra > b.swamp) return "Tundra";
        if (b.swamp > b.forest) return "Swamp";
        return "Forest";
    }

    float height(float x, float z) {
        float h = baseHeight(x, z);
        for (const auto& c : clearings()) {
            float d = sqrtf((x - c.x) * (x - c.x) + (z - c.z) * (z - c.z));
            if (d < c.r) h = mix(h, c.level, 1.0f - sstep(c.r * 0.55f, c.r, d));
        }
        float ax = fabsf(x), az = fabsf(z);
        if (steppe()) {
            // Low downs past the play area: the steppe's horizon, not a wall.
            const float edge = ::world().playHalfExtent;
            float e = powf(powf(ax, 6) + powf(az, 6), 1.0f / 6.0f) + fbm(x * 0.03f, z * 0.03f, 45, 2) * 6.0f;
            float m = sstep(edge - 2.0f, edge + 20.0f, e);
            if (m > 0) h += m * (9.0f + 7.0f * fbm(x * 0.04f, z * 0.04f, 47, 3));
            return h;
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
        GLuint vs = compileStage(GL_VERTEX_SHADER, kVertex), fs = compileStage(GL_FRAGMENT_SHADER, kFragment);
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

        // The mesh: heights on a grid, normals from neighbours.
        constexpr int N = kGridCells + 1;
        const float H = meshHalfExtent(), step = 2 * H / kGridCells;
        const bool isSteppe = steppe();
        std::vector<float> hs(N * N);
        for (int j = 0; j < N; j++)
            for (int i = 0; i < N; i++) hs[j * N + i] = height(-H + i * step, -H + j * step);
        auto at = [&](int i, int j) { return hs[std::clamp(j, 0, N - 1) * N + std::clamp(i, 0, N - 1)]; };
        std::vector<float> verts;   // pos3 uv2 normal3
        verts.reserve(N * N * 8);
        for (int j = 0; j < N; j++) {
            for (int i = 0; i < N; i++) {
                float dx = (at(i + 1, j) - at(i - 1, j)) / (2 * step), dz = (at(i, j + 1) - at(i, j - 1)) / (2 * step);
                float l = sqrtf(dx * dx + 1 + dz * dz);
                verts.insert(verts.end(), {-H + i * step, at(i, j), -H + j * step,
                                           (float) i / kGridCells, (float) j / kGridCells,
                                           -dx / l, 1 / l, -dz / l});
            }
        }
        std::vector<GLushort> idx;
        idx.reserve(kGridCells * kGridCells * 6);
        for (int j = 0; j < kGridCells; j++) {
            for (int i = 0; i < kGridCells; i++) {
                GLushort a = j * N + i, b = a + 1, c = a + N, d = c + 1;
                idx.insert(idx.end(), {a, c, b, b, c, d});
            }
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
        constexpr int T = 1024;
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
        const Rgb dirtDark{0.33f, 0.27f, 0.19f};
        for (int py = 0; py < T; py++) {
            for (int pxi = 0; pxi < T; pxi++) {
                float gx = (pxi + 0.5f) / T * kGridCells, gz = (py + 0.5f) / T * kGridCells;
                float x = -H + gx * step, z = -H + gz * step;
                float h = sampleH(gx, gz);
                float slope = sqrtf(powf((sampleH(gx + 0.5f, gz) - sampleH(gx - 0.5f, gz)) / step, 2) +
                                    powf((sampleH(gx, gz + 0.5f) - sampleH(gx, gz - 0.5f)) / step, 2));
                float d1 = fbm(x * 0.35f, z * 0.35f, 11, 3), d2 = fbm(x * 1.6f, z * 1.6f, 13, 2);
                if (isSteppe) {
                    // Dry grass in drifts of gold and green, bare earth where it's worn.
                    float d0 = fbm(x * 0.04f, z * 0.04f, 15, 3);
                    Rgb g = lerp(steppeGreen, steppeGold, sstep(-0.35f, 0.35f, d0 + d1 * 0.35f));
                    g = lerp(g, straw, sstep(0.45f, 0.8f, d1 + d2 * 0.4f) * 0.7f);
                    float wear = trample(x, z);
                    Rgb earth = lerp(dirt, dirtDark, sstep(-0.2f, 0.5f, d2 + d1 * 0.5f));
                    g = lerp(g, earth, sstep(0.15f, 0.85f, wear * (0.85f + 0.3f * d2)));
                    g = lerp(g, lerp(rock, rockDark, sstep(-0.3f, 0.4f, d2)), sstep(0.7f, 1.1f, slope));
                    g = scale(g, 0.94f + 0.06f * d2);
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
        }
        colorTex_ = uploadTexture(px, T, false);

        // Detail: tileable grain (blades, pebbles) around a mid-grey of 0.5.
        constexpr int D = 256;
        std::vector<uint8_t> dp(D * D * 4);
        for (int y = 0; y < D; y++) {
            for (int x = 0; x < D; x++) {
                float u = x * 32.0f / D, v = y * 32.0f / D;
                float n = noise(u, v, 21, 32) * 0.5f + noise(u * 2, v * 2, 22, 64) * 0.3f + noise(u * 4, v * 4, 23, 128) * 0.2f;
                uint8_t g = (uint8_t) std::clamp((0.5f + 0.5f * n) * 255.0f, 0.0f, 255.0f);
                uint8_t* p = &dp[(y * D + x) * 4];
                p[0] = p[1] = p[2] = g; p[3] = 255;
            }
        }
        detailTex_ = uploadTexture(dp, D, true);
        return true;
    }

    void Mesh::release() {
        if (program_) glDeleteProgram(program_);
        GLuint bufs[2] = {vbo_, ibo_};
        glDeleteBuffers(2, bufs);
        GLuint texs[2] = {colorTex_, detailTex_};
        glDeleteTextures(2, texs);
        contextLost();
    }

    void Mesh::draw(const float* viewProj) const {
        if (!program_) return;
        glUseProgram(program_);
        glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, colorTex_);
        glUniform1i(uColor_, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, detailTex_);
        glUniform1i(uDetail_, 1);
        glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
        const GLsizei stride = 8 * sizeof(float);
        glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (3 * sizeof(float)));
        glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (5 * sizeof(float)));
        glEnableVertexAttribArray(aPos_); glEnableVertexAttribArray(aUV_); glEnableVertexAttribArray(aNormal_);
        glDrawElements(GL_TRIANGLES, indexCount_, GL_UNSIGNED_SHORT, (const void*) 0);
        glDisableVertexAttribArray(aPos_); glDisableVertexAttribArray(aUV_); glDisableVertexAttribArray(aNormal_);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glActiveTexture(GL_TEXTURE0);
    }
}
