#include "SpellFx.h"

#include <cmath>
#include <cstdlib>
#include "AndroidOut.h"

namespace {
    const char* kFxVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec4 inColor;
uniform mat4 uViewProj;
out vec2 vUV;
out vec4 vColor;
void main() {
    vUV = inUV;
    vColor = inColor;
    gl_Position = uViewProj * vec4(inPosition, 1.0);
}
)vertex";

    // The atlas carries shape in alpha and shading in rgb (only the rock
    // uses it); the particle's own colour tints it.
    const char* kFxFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in vec4 vColor;
uniform sampler2D uTex;
out vec4 outColor;
void main() {
    vec4 t = texture(uTex, vUV);
    outColor = vec4(vColor.rgb * t.rgb, vColor.a * t.a);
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
            aout << "SpellFx: shader failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    constexpr int kCell = 64, kCells = 8;   // atlas: 8 cells of 64x64 in a row

    float smooth(float e0, float e1, float x) {
        float t = std::max(0.0f, std::min(1.0f, (x - e0) / (e1 - e0)));
        return t * t * (3 - 2 * t);
    }

    // Element palettes: core, mid, outer colours.
    struct Palette { Vector4 core, mid, outer; };
    Palette palette(Element e) {
        switch (e) {
            case Element::FIRE:  return {{1.0f, 0.95f, 0.7f, 1}, {1.0f, 0.55f, 0.12f, 1}, {0.85f, 0.15f, 0.05f, 1}};
            case Element::WATER: return {{0.85f, 0.97f, 1.0f, 1}, {0.3f, 0.65f, 1.0f, 1}, {0.1f, 0.35f, 0.85f, 1}};
            case Element::WIND:  return {{0.95f, 1.0f, 1.0f, 1}, {0.65f, 0.95f, 0.9f, 1}, {0.45f, 0.8f, 0.75f, 1}};
            case Element::EARTH: return {{0.75f, 0.6f, 0.42f, 1}, {0.52f, 0.4f, 0.27f, 1}, {0.35f, 0.27f, 0.18f, 1}};
            // Hidden magic (HiddenMagic.h) and the old combination elements, each its own colour.
            case Element::LIGHTNING: return {{0.95f, 0.97f, 1.0f, 1}, {0.6f, 0.7f, 1.0f, 1}, {0.45f, 0.35f, 0.95f, 1}};
            case Element::ICE:   return {{0.95f, 1.0f, 1.0f, 1}, {0.7f, 0.9f, 1.0f, 1}, {0.45f, 0.7f, 0.95f, 1}};
            case Element::PLANT: return {{0.85f, 1.0f, 0.7f, 1}, {0.4f, 0.8f, 0.3f, 1}, {0.2f, 0.5f, 0.15f, 1}};
            case Element::BLAST: return {{1.0f, 1.0f, 0.85f, 1}, {1.0f, 0.75f, 0.35f, 1}, {0.55f, 0.5f, 0.45f, 1}};
            case Element::LAVA:  return {{1.0f, 0.85f, 0.4f, 1}, {0.95f, 0.35f, 0.05f, 1}, {0.35f, 0.1f, 0.05f, 1}};
            case Element::SAND:  return {{0.98f, 0.9f, 0.7f, 1}, {0.85f, 0.72f, 0.48f, 1}, {0.65f, 0.52f, 0.33f, 1}};
            case Element::LIGHT: return {{1.0f, 1.0f, 0.95f, 1}, {1.0f, 0.95f, 0.7f, 1}, {0.95f, 0.85f, 0.5f, 1}};
            default:             return {{1, 1, 1, 1}, {0.8f, 0.8f, 1, 1}, {0.6f, 0.6f, 1, 1}};
        }
    }

    Vector4 withAlpha(Vector4 c, float a) { c.a = a; return c; }
    // SpellTier order: bullet, bolt, spikes, spears, wave, nova, ultimate.
    enum { BULLET, BOLT, SPIKES, SPEARS, WAVE, NOVA, ULTIMATE };
    int clampTier(int tier) { return std::max(0, std::min((int) ULTIMATE, tier)); }
    float tierScale(int tier) {
        static const float k[] = {0.75f, 1.0f, 1.0f, 1.2f, 1.1f, 1.45f, 1.75f};
        return k[clampTier(tier)];
    }
    // 0 (bullet) .. 1 (ultimate): how much aura a tier carries.
    float auraOf(int tier) { return clampTier(tier) / (float) ULTIMATE; }
}

float SpellFx::rnd(float lo, float hi) { return lo + (hi - lo) * (float) rand() / (float) RAND_MAX; }

Vector3 SpellFx::rndDir() {
    for (;;) {
        Vector3 v = {rnd(-1, 1), rnd(-1, 1), rnd(-1, 1)};
        float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
        if (l > 0.05f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
}

bool SpellFx::init() {
    GLuint vs = compileStage(GL_VERTEX_SHADER, kFxVertex), fs = compileStage(GL_FRAGMENT_SHADER, kFxFragment);
    if (!vs || !fs) return false;
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    aPos_ = glGetAttribLocation(program_, "inPosition");
    aUV_ = glGetAttribLocation(program_, "inUV");
    aColor_ = glGetAttribLocation(program_, "inColor");
    uViewProj_ = glGetUniformLocation(program_, "uViewProj");
    uTex_ = glGetUniformLocation(program_, "uTex");

    // Procedural atlas: soft dot, crescent blade, ring, streak, rock.
    const int w = kCell * kCells, h = kCell;
    std::vector<unsigned char> px(w * h * 4, 0);
    for (int cell = 0; cell < CELL_COUNT; cell++) {
        for (int y = 0; y < kCell; y++) {
            for (int x = 0; x < kCell; x++) {
                float u = (x + 0.5f) / kCell * 2 - 1, v = (y + 0.5f) / kCell * 2 - 1;
                float r = sqrtf(u * u + v * v);
                float a = 0, shade = 1;
                switch (cell) {
                    case DOT: a = powf(std::max(0.0f, 1 - r), 1.6f); break;
                    case CRESCENT: {
                        float outer = 1 - smooth(0.82f, 0.95f, r);
                        float cu = u + 0.38f, inner = smooth(0.62f, 0.76f, sqrtf(cu * cu + v * v));
                        a = outer * inner * (0.55f + 0.45f * (1 - fabsf(v)));
                        break;
                    }
                    case RING: a = expf(-powf((r - 0.72f) / 0.11f, 2)); break;
                    case STREAK: a = expf(-powf(v / 0.28f, 2)) * std::max(0.0f, 1 - u * u); break;
                    case ROCK: {
                        // An irregular lumpy outline, lit from the top left.
                        float ang = atan2f(v, u);
                        float edge = 0.78f + 0.09f * sinf(ang * 3 + 0.7f) + 0.06f * sinf(ang * 5 + 2.1f) + 0.04f * sinf(ang * 9);
                        a = 1 - smooth(edge - 0.05f, edge, r);
                        // Lit from the top left, darker towards a rim, with
                        // a smooth mottled grain.
                        float lit = 0.8f - 0.55f * (u * 0.6f - v * 0.8f) / std::max(0.3f, edge);
                        float rim = 1.0f - 0.45f * smooth(edge - 0.22f, edge, r);
                        float grain = 0.86f + 0.07f * sinf(u * 9.1f + v * 3.7f) + 0.07f * sinf(v * 11.3f - u * 5.2f);
                        shade = std::max(0.2f, std::min(1.25f, lit * rim * grain));
                        break;
                    }
                    case RUNE: {
                        // A rune circle: two rings with twelve glyph strokes between.
                        float ang = atan2f(v, u) + 3.14159f;
                        float seg = fmodf(ang, 6.28318f / 12) / (6.28318f / 12);   // 0..1 within a glyph
                        float rings = expf(-powf((r - 0.9f) / 0.035f, 2)) + 0.8f * expf(-powf((r - 0.62f) / 0.03f, 2));
                        float band = smooth(0.66f, 0.68f, r) * (1 - smooth(0.84f, 0.86f, r));
                        float tick = expf(-powf((seg - 0.5f) / 0.06f, 2));
                        float bar = expf(-powf((r - 0.75f) / 0.025f, 2)) * (seg > 0.2f && seg < 0.8f ? 1.0f : 0.0f) * 0.7f;
                        a = std::min(1.0f, rings + band * (tick + bar));
                        break;
                    }
                    case STAR: {
                        // A four-point glint.
                        float au = fabsf(u), av = fabsf(v);
                        a = std::max(expf(-powf(av / 0.07f, 2)) * std::max(0.0f, 1 - au),
                                     expf(-powf(au / 0.07f, 2)) * std::max(0.0f, 1 - av));
                        a = std::min(1.0f, a + powf(std::max(0.0f, 1 - r * 2.2f), 2));
                        break;
                    }
                    default: break;
                }
                unsigned char* p = &px[((y * w) + cell * kCell + x) * 4];
                unsigned char s = (unsigned char) std::min(255.0f, shade * 212);
                p[0] = p[1] = p[2] = cell == ROCK ? s : 255;
                p[3] = (unsigned char) (std::max(0.0f, std::min(1.0f, a)) * 255);
            }
        }
    }
    glGenTextures(1, &texture_);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    return true;
}

void SpellFx::add(const Particle& p) {
    if (particles_.size() < kMaxParticles) particles_.push_back(p);
}

void SpellFx::projectile(Element element, int tier, const Vector3& pos, const Vector3& dir, float dt,
                         float ground, const Vector3* anchor) {
    tier = clampTier(tier);
    float s = tierScale(tier);
    // Sideways and up, square to the flight line, for the formations.
    float hl = sqrtf(dir.x * dir.x + dir.z * dir.z);
    Vector3 side = hl > 1e-4f ? Vector3{-dir.z / hl, 0, dir.x / hl} : Vector3{1, 0, 0};
    auto at = [&](float sx, float uy, float fwd) {
        return Vector3{pos.x + side.x * sx + dir.x * fwd, pos.y + uy + dir.y * fwd, pos.z + side.z * sx + dir.z * fwd};
    };
    // Shapes that follow a spell's name rather than its tier (Cameron, 14 Dec 2026: the moves and
    // the looks didn't match the spells). Water Jet streams, Tidal Slash is a crescent of water,
    // Rockslide a tumble of stones low along the line, Quake Fist a churning heap of rock.
    const bool onGround = ground > -1e8f;
    if (element == Element::FIRE && tier == BOLT && anchor) { whip(element, s, pos, dir, *anchor, dt); return; }
    if (onGround && tier == SPIKES && (element == Element::FIRE || element == Element::WIND || element == Element::WATER)) {
        funnel(element, s, pos, dir, ground, dt);
        return;
    }
    if (onGround && tier == WAVE && (element == Element::FIRE || element == Element::WATER || element == Element::EARTH)) {
        wall(element, s, pos, dir, ground, dt);
        return;
    }
    if (element == Element::WATER && tier == BULLET) {
        Palette pal = palette(element);
        Particle jet; jet.pos = at(0, 0, -0.5f * s); jet.life = 0.001f; jet.cell = STREAK; jet.vel = dir;
        jet.stretch = 1.6f * s; jet.size0 = jet.size1 = 0.13f * s; jet.additive = false;
        jet.color0 = jet.color1 = withAlpha(pal.mid, 0.8f); add(jet);
        body(element, 0.8f * s, pos, dir, dt, 1.2f);
        aura(element, tier, s, pos, dt);
        return;
    }
    if (element == Element::WATER && tier == BOLT) {
        Palette pal = palette(element);
        Particle c; c.pos = pos; c.life = 0.001f; c.cell = CRESCENT; c.rot = atan2f(dir.z, dir.x); c.additive = false;
        c.size0 = c.size1 = 1.05f * s; c.color0 = c.color1 = withAlpha(pal.mid, 0.85f); add(c);
        c.additive = true; c.size0 = c.size1 = 0.75f * s; c.color0 = c.color1 = withAlpha(pal.core, 0.6f); add(c);
        for (int k = -1; k <= 1; k += 2) body(element, 0.45f * s, at(k * 0.45f * s, 0, -0.15f * s), dir, dt, 0.5f);
        aura(element, tier, s, pos, dt);
        return;
    }
    if (element == Element::EARTH && tier == BOLT) {
        for (int k = 0; k < 4; k++) {
            float wob = sinf(clock_ * 7.0f + k * 1.7f) * 0.08f;
            body(element, 0.62f * s, at((k - 1.5f) * 0.3f * s, -0.35f + wob, -0.25f * (k % 2) * s), dir, dt, 0.6f);
        }
        aura(element, tier, s, pos, dt);
        return;
    }
    if (element == Element::EARTH && (tier == SPIKES || tier == SPEARS)) {
        for (int k = 0; k < 5; k++) {
            float a = clock_ * 4.0f + k * 1.2566f;
            body(element, (0.5f + 0.1f * (k % 3)) * s, at(cosf(a) * 0.35f * s, -0.2f + 0.18f * fabsf(sinf(a)), sinf(a) * 0.2f * s), dir, dt, 0.7f);
        }
        aura(element, tier, s, pos, dt);
        return;
    }
    switch (tier) {
        case SPIKES:
            // Three smaller bolts spiralling round the flight line.
            for (int k = 0; k < 3; k++) {
                float a = clock_ * 9.0f + k * 2.0944f;
                body(element, 0.62f * s, at(cosf(a) * 0.3f, sinf(a) * 0.3f, 0), dir, dt, 0.5f);
            }
            break;
        case WAVE:
            // A curved front five wide, the centre leading.
            for (int k = -2; k <= 2; k++)
                body(element, 0.7f * s, at(k * 0.42f * s, -0.1f * abs(k), -0.22f * abs(k) * s), dir, dt, 0.45f);
            break;
        case SPEARS: {
            // A lance: the bolt drawn out into a long bright shaft.
            Palette pal = palette(element);
            Particle shaft; shaft.pos = at(0, 0, -0.55f * s); shaft.life = 0.001f; shaft.cell = STREAK; shaft.vel = dir;
            shaft.stretch = 1.4f * s; shaft.size0 = shaft.size1 = 0.16f * s; shaft.additive = element != Element::EARTH;
            shaft.color0 = shaft.color1 = withAlpha(element == Element::EARTH ? Vector4{0.72f, 0.66f, 0.58f, 1} : pal.mid, 0.85f);
            add(shaft);
            body(element, 0.85f * s, pos, dir, dt, 1.3f);
            break;
        }
        default:
            body(element, s, pos, dir, dt, tier >= NOVA ? 1.6f : 1.0f);
            break;
    }
    aura(element, tier, s, pos, dt);
}

// Flame Lash: a lash of flame from the caster's hand to the head, a wave running down it, thick at the
// hand and fine at the tip, which cracks with a white spark.
void SpellFx::whip(Element element, float s, const Vector3& pos, const Vector3& dir, const Vector3& anchor, float dt) {
    Palette pal = palette(element);
    Vector3 back = {anchor.x - pos.x, anchor.y - pos.y, anchor.z - pos.z};
    float L = sqrtf(back.x * back.x + back.y * back.y + back.z * back.z);
    if (L < 0.05f) return;
    back = {back.x / L, back.y / L, back.z / L};
    L = std::min(L, 7.0f);   // a long throw: the last 7 m of it
    float hl = sqrtf(back.x * back.x + back.z * back.z);
    Vector3 side = hl > 1e-4f ? Vector3{-back.z / hl, 0, back.x / hl} : Vector3{1, 0, 0};
    constexpr int kN = 16;
    Vector3 pts[kN + 1];
    for (int i = 0; i <= kN; i++) {
        float u = (float) i / kN;               // 0 at the tip, 1 at the hand
        float amp = sinf(3.14159f * u) * (0.25f + 0.2f * u) * s;
        float wave = clock_ * 26.0f + u * 10.0f;   // runs out from the hand to the tip
        pts[i] = {pos.x + back.x * u * L + side.x * sinf(wave) * amp,
                  pos.y + back.y * u * L + sinf(wave * 0.7f + 1.3f) * amp * 0.6f,
                  pos.z + back.z * u * L + side.z * sinf(wave) * amp};
    }
    for (int i = 0; i < kN; i++) {
        float u = (i + 0.5f) / kN;
        const Vector3& a = pts[i]; const Vector3& b = pts[i + 1];
        Vector3 d = {b.x - a.x, b.y - a.y, b.z - a.z};
        float dl = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
        Particle seg; seg.life = 0.001f; seg.cell = STREAK; seg.vel = d;
        seg.pos = {(a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f, (a.z + b.z) * 0.5f};
        seg.stretch = dl * 0.62f;
        // An orange body, a hot yellow-white line along it.
        seg.additive = false; seg.size0 = seg.size1 = (0.05f + 0.11f * u) * s;
        seg.color0 = seg.color1 = {1.0f, 0.45f + 0.15f * (1.0f - u), 0.08f, 0.9f}; add(seg);
        seg.additive = true; seg.size0 = seg.size1 = (0.025f + 0.05f * u) * s;
        seg.color0 = seg.color1 = withAlpha(pal.core, 0.95f); add(seg);
        // Flames licking off it and embers thrown from the bends.
        if (rnd(0, 1) < 22.0f * dt) {
            Particle f; f.pos = seg.pos; f.vel = {rnd(-0.6f, 0.6f), rnd(0.8f, 1.8f), rnd(-0.6f, 0.6f)};
            f.life = rnd(0.2f, 0.35f); f.size0 = (0.12f + 0.1f * u) * s; f.size1 = 0.03f; f.additive = false; f.drag = 1.5f;
            f.color0 = {1.0f, 0.55f, 0.12f, 0.85f}; f.color1 = {0.5f, 0.08f, 0.03f, 0.0f}; add(f);
        }
        if (rnd(0, 1) < 6.0f * dt) {
            Particle e; e.pos = seg.pos; e.vel = {rnd(-2, 2), rnd(1, 3), rnd(-2, 2)}; e.gravity = -4.0f;
            e.life = rnd(0.4f, 0.7f); e.size0 = 0.05f; e.size1 = 0.02f; e.color0 = pal.core; e.color1 = withAlpha(pal.outer, 0); add(e);
        }
    }
    // The tip: a white crack of light, flickering.
    Particle t; t.pos = pos; t.life = 0.001f; t.cell = STAR; t.rot = clock_ * 9.0f;
    t.size0 = t.size1 = (0.3f + 0.12f * sinf(clock_ * 40.0f)) * s; t.color0 = t.color1 = withAlpha(pal.core, 1.0f); add(t);
    t.cell = DOT; t.size0 = t.size1 = 0.32f * s; t.color0 = t.color1 = withAlpha(pal.mid, 0.7f); add(t);
}

// Cinderstorm, Cyclone Burst, Maelstrom: a funnel standing on the ground under the spell, narrow at the
// foot and wide at the top, its bands turning fast and its column swaying; flame, air or water.
void SpellFx::funnel(Element element, float s, const Vector3& pos, const Vector3& dir, float ground, float dt) {
    Palette pal = palette(element);
    const bool fire = element == Element::FIRE, water = element == Element::WATER;
    const float H = 3.4f * s;
    constexpr int kRings = 16, kArms = 8;   // many short curved strands: a few long ones read as a cage
    for (int k = 0; k <= kRings; k++) {
        float h01 = (float) k / kRings, h = H * h01;
        float r = (0.22f + 1.0f * powf(h01, 1.25f)) * s;
        Vector3 c = {pos.x + sinf(clock_ * 3.1f + h * 0.9f) * 0.3f * h01, ground + h, pos.z + cosf(clock_ * 2.7f + h * 0.8f) * 0.3f * h01};
        float spin = clock_ * (11.0f - 4.0f * h01) - h * 1.4f;
        if (k % 2 == 0) {
            Particle d; d.life = 0.001f; d.pos = c; d.size0 = d.size1 = r * 1.7f; d.additive = fire;
            d.color0 = d.color1 = fire ? Vector4{1.0f, 0.35f, 0.06f, 0.22f} : water ? withAlpha(pal.mid, 0.25f) : Vector4{0.9f, 0.95f, 1.0f, 0.14f};
            add(d);
        }
        for (int j = 0; j < kArms; j++) {
            float a = spin + j * 6.2832f / kArms + k * 0.9f + 0.35f * sinf(k * 2.3f + j * 1.7f);
            Particle b; b.life = 0.001f; b.cell = STREAK;
            b.pos = {c.x + cosf(a) * r, c.y + 0.06f * sinf(a * 2.0f), c.z + sinf(a) * r};
            b.vel = {-sinf(a), 0.18f, cosf(a)};   // along the turn
            b.stretch = r * 0.32f + 0.05f;
            b.size0 = b.size1 = (0.11f + 0.1f * h01) * s;
            bool front = j % 2 == 0;
            if (fire) {
                b.additive = !front;
                b.color0 = b.color1 = front ? Vector4{1.0f, 0.38f + 0.25f * (1.0f - h01), 0.06f, 0.8f} : withAlpha(pal.core, 0.75f);
            } else if (water) {
                b.additive = false;
                b.color0 = b.color1 = front ? withAlpha(pal.mid, 0.75f) : Vector4{0.85f, 0.95f, 1.0f, 0.6f};
            } else {
                b.additive = false;
                b.color0 = b.color1 = {0.9f, 0.98f, 1.0f, front ? 0.5f : 0.3f};
            }
            add(b);
        }
    }
    // A glow (fire), a churn (water) or dust (air) where it touches the ground.
    Particle g; g.life = 0.001f; g.flat = true; g.pos = {pos.x, ground + 0.05f, pos.z}; g.rot = clock_ * 4.0f;
    g.size0 = g.size1 = 1.1f * s; g.cell = fire ? DOT : RING; g.additive = fire;
    g.color0 = g.color1 = fire ? Vector4{1.0f, 0.45f, 0.1f, 0.45f} : water ? withAlpha(pal.core, 0.6f) : Vector4{0.85f, 0.8f, 0.7f, 0.4f};
    add(g);
    // What it carries: embers spiralling up (fire), spray (water), grit and leaves (air).
    for (int k = 0, n = (int) (60.0f * dt + rnd(0, 1)); k < n; k++) {
        float a = rnd(0, 6.2832f), r = rnd(0.2f, 0.6f) * s;
        Particle e; e.pos = {pos.x + cosf(a) * r, ground + rnd(0.1f, 0.6f), pos.z + sinf(a) * r};
        e.vel = {-sinf(a) * 5.0f, rnd(3.0f, 5.5f), cosf(a) * 5.0f}; e.drag = 0.8f; e.life = rnd(0.5f, 0.8f);
        if (fire) { e.size0 = 0.07f; e.size1 = 0.02f; e.color0 = pal.core; e.color1 = {1.0f, 0.3f, 0.05f, 0.0f}; }
        else if (water) { e.additive = false; e.gravity = -6.0f; e.size0 = 0.1f; e.size1 = 0.05f; e.color0 = withAlpha(pal.core, 0.9f); e.color1 = withAlpha(pal.mid, 0.0f); }
        else { e.additive = false; e.size0 = 0.08f; e.size1 = 0.04f; e.cell = ROCK; e.spin = rnd(-9, 9); e.color0 = {0.6f, 0.52f, 0.4f, 0.9f}; e.color1 = {0.6f, 0.52f, 0.4f, 0.0f}; }
        add(e);
    }
    if (fire && rnd(0, 1) < 10.0f * dt) {   // smoke off the top
        Particle m; m.additive = false; m.pos = {pos.x, ground + H, pos.z}; m.vel = {rnd(-0.5f, 0.5f), 1.2f, rnd(-0.5f, 0.5f)};
        m.life = 1.0f; m.size0 = 0.6f * s; m.size1 = 1.4f * s; m.color0 = {0.2f, 0.18f, 0.17f, 0.35f}; m.color1 = {0.3f, 0.3f, 0.3f, 0.0f}; add(m);
    }
    (void) dir;
}

// Pyroclasm, Tsunami Surge, Tectonic Slam: a wall across the spell's line, its middle leading, rolling
// along the ground: a wall of flame flinging molten rock, a breaking wave, a ridge of rock torn up.
void SpellFx::wall(Element element, float s, const Vector3& pos, const Vector3& dir, float ground, float dt) {
    Palette pal = palette(element);
    float hl = sqrtf(dir.x * dir.x + dir.z * dir.z);
    Vector3 f = hl > 1e-4f ? Vector3{dir.x / hl, 0, dir.z / hl} : Vector3{0, 0, 1};
    Vector3 side = {-f.z, 0, f.x};
    const float W = 2.4f * s;   // half its width
    constexpr int kCols = 17;
    for (int i = 0; i < kCols; i++) {
        float x01 = (float) i / (kCols - 1) * 2.0f - 1.0f;
        float lag = 0.7f * x01 * x01 * s;
        Vector3 b = {pos.x + side.x * x01 * W - f.x * lag, ground, pos.z + side.z * x01 * W - f.z * lag};
        float edge = 1.0f - 0.45f * x01 * x01;   // lower at its ends
        float flick = sinf(clock_ * 9.0f + i * 1.7f);
        if (element == Element::FIRE) {
            float h = (1.5f + 0.35f * flick) * edge * s;
            for (int k = 0; k < 3; k++) {
                float u = (k + 0.5f) / 3.0f;
                Particle p; p.life = 0.001f; p.cell = STREAK; p.vel = {0, 1, 0};
                p.pos = {b.x, b.y + h * u * 0.9f, b.z}; p.stretch = h * 0.24f; p.additive = k > 0;
                p.size0 = p.size1 = (0.5f - 0.12f * k) * s * edge;
                p.color0 = p.color1 = k == 0 ? Vector4{1.0f, 0.4f, 0.07f, 0.85f} : k == 1 ? withAlpha(pal.mid, 0.8f) : withAlpha(pal.core, 0.7f);
                add(p);
            }
            {   // a soft body between the tongues, so it reads as one sheet of fire, not candles
                Particle d; d.life = 0.001f; d.additive = false; d.pos = {b.x, b.y + h * 0.35f, b.z};
                d.size0 = d.size1 = 0.75f * s * edge; d.color0 = d.color1 = {1.0f, 0.42f, 0.08f, 0.5f}; add(d);
                Particle g = d; g.additive = true; g.pos.y = b.y + h * 0.2f; g.size0 = g.size1 = 0.5f * s * edge;
                g.color0 = g.color1 = withAlpha(pal.core, 0.45f); add(g);
            }
            if (rnd(0, 1) < 14.0f * dt) {   // flame tearing off the top
                Particle t; t.pos = {b.x, b.y + h, b.z}; t.vel = {f.x * 1.5f, rnd(1.5f, 3.0f), f.z * 1.5f}; t.drag = 1.2f;
                t.life = rnd(0.25f, 0.4f); t.size0 = 0.3f * s; t.size1 = 0.05f; t.additive = false;
                t.color0 = {1.0f, 0.5f, 0.1f, 0.85f}; t.color1 = {0.45f, 0.06f, 0.02f, 0.0f}; add(t);
            }
            if (rnd(0, 1) < 1.6f * dt) {    // molten rock flung up and forward
                Particle r; r.cell = ROCK; r.additive = false; r.pos = {b.x, b.y + 0.4f, b.z};
                r.vel = {f.x * rnd(2, 4) + rnd(-1, 1), rnd(4, 7), f.z * rnd(2, 4) + rnd(-1, 1)}; r.gravity = -11.0f; r.spin = rnd(-8, 8);
                r.life = 0.9f; r.size0 = r.size1 = rnd(0.12f, 0.22f) * s; r.color0 = {1.0f, 0.55f, 0.2f, 1}; r.color1 = {0.3f, 0.1f, 0.05f, 1}; add(r);
            }
        } else if (element == Element::WATER) {
            // A curling face: up the back, the crest thrown forward over the front.
            float h = (1.9f + 0.15f * flick) * edge * s;
            for (int k = 0; k < 5; k++) {
                float u = (k + 0.5f) / 5.0f;
                float curl = 0.55f * s * u * u;
                Particle p; p.life = 0.001f; p.cell = STREAK; p.additive = false;
                p.pos = {b.x + f.x * curl, b.y + h * u, b.z + f.z * curl};
                p.vel = {f.x * u * 1.2f, 1.0f - 0.6f * u, f.z * u * 1.2f}; p.stretch = h * 0.15f;
                p.size0 = p.size1 = (0.5f - 0.05f * k) * s * edge;
                p.color0 = p.color1 = withAlpha(k < 3 ? pal.outer : pal.mid, 0.82f); add(p);
            }
            {   // the body of water between the columns, so it reads as one wave
                Particle d; d.life = 0.001f; d.additive = false; d.pos = {b.x + f.x * 0.2f * s, b.y + h * 0.4f, b.z + f.z * 0.2f * s};
                d.size0 = d.size1 = 0.8f * s * edge; d.color0 = d.color1 = withAlpha(pal.outer, 0.55f); add(d);
            }
            Particle foam; foam.life = 0.001f; foam.additive = true; foam.pos = {b.x + f.x * 0.55f * s, b.y + h, b.z + f.z * 0.55f * s};
            foam.size0 = foam.size1 = 0.28f * s * edge; foam.color0 = foam.color1 = withAlpha(pal.core, 0.8f); add(foam);
            if (rnd(0, 1) < 12.0f * dt) {   // spray off the crest
                Particle d; d.additive = false; d.pos = foam.pos; d.vel = {f.x * rnd(2, 4), rnd(0.5f, 2.0f), f.z * rnd(2, 4)}; d.gravity = -9.0f;
                d.life = rnd(0.4f, 0.6f); d.size0 = 0.12f; d.size1 = 0.06f; d.color0 = withAlpha(pal.core, 0.9f); d.color1 = withAlpha(pal.mid, 0.0f); add(d);
            }
        } else {
            // Rock thrust up along the front, left standing a moment behind it, then sinking.
            Particle r; r.life = 0.001f; r.cell = ROCK; r.additive = false; r.rot = i * 1.9f;
            float h = (0.55f + 0.2f * fabsf(sinf(i * 2.3f))) * edge * s;
            r.pos = {b.x, b.y + h * 0.6f, b.z}; r.size0 = r.size1 = h; r.color0 = r.color1 = {0.62f, 0.55f, 0.46f, 1}; add(r);
            if (rnd(0, 1) < 9.0f * dt) {
                Particle left; left.cell = ROCK; left.additive = false; left.rot = rnd(0, 6.28f);
                left.pos = r.pos; left.vel = {0, -0.6f, 0}; left.life = 0.9f;
                left.size0 = h * 0.9f; left.size1 = h * 0.4f; left.color0 = {0.58f, 0.51f, 0.42f, 1}; left.color1 = {0.5f, 0.44f, 0.36f, 0.0f}; add(left);
            }
            if (rnd(0, 1) < 10.0f * dt) {   // dust
                Particle d; d.additive = false; d.pos = {b.x, b.y + 0.2f, b.z}; d.vel = {rnd(-0.5f, 0.5f), rnd(0.3f, 0.8f), rnd(-0.5f, 0.5f)};
                d.life = rnd(0.6f, 1.0f); d.size0 = 0.4f * s; d.size1 = 1.0f * s; d.drag = 1.0f;
                d.color0 = withAlpha(pal.mid, 0.4f); d.color1 = withAlpha(pal.mid, 0.0f); add(d);
            }
        }
    }
    // A glow along its foot (flame) or a darker wet line (water).
    if (element == Element::FIRE) {
        Particle g; g.life = 0.001f; g.flat = true; g.pos = {pos.x, ground + 0.05f, pos.z}; g.size0 = g.size1 = W * 0.8f;
        g.color0 = g.color1 = {1.0f, 0.4f, 0.08f, 0.35f}; add(g);
    }
}

void SpellFx::aura(Element element, int tier, float s, const Vector3& pos, float dt) {
    float aura = auraOf(tier);
    if (aura < 0.3f) return;   // bullets, bolts and spikes stay plain
    Palette pal = palette(element);
    Vector4 glow = element == Element::EARTH ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;   // earth glows molten
    // A soft halo, brighter and wider the higher the tier.
    Particle h; h.pos = pos; h.life = 0.001f; h.additive = true;
    h.size0 = h.size1 = (0.6f + 0.35f * aura) * s * (1.0f + 0.06f * sinf(clock_ * 14));
    h.color0 = h.color1 = withAlpha(glow, 0.15f + 0.25f * aura); add(h);
    // Motes orbiting it: one more per tier above spikes.
    int motes = tier - SPIKES;
    for (int k = 0; k < motes; k++) {
        float a = clock_ * (5.0f + k) + k * 6.2832f / motes;
        float tilt = k * 1.1f;
        Particle m; m.life = 0.001f; m.additive = true; m.size0 = m.size1 = 0.08f * s;
        m.pos = {pos.x + cosf(a) * 0.55f * s, pos.y + sinf(a) * cosf(tilt) * 0.55f * s, pos.z + sinf(a) * sinf(tilt) * 0.55f * s};
        m.color0 = m.color1 = pal.core; add(m);
    }
    if (tier >= NOVA) {
        // A pulsing ring round the orb.
        Particle r; r.pos = pos; r.life = 0.001f; r.cell = RING; r.additive = true;
        r.size0 = r.size1 = 0.75f * s * (1.0f + 0.15f * sinf(clock_ * 10));
        r.color0 = r.color1 = withAlpha(glow, 0.55f); add(r);
    }
    if (tier >= ULTIMATE) {
        // Twin rune circles turning against each other, and glints.
        Particle r; r.pos = pos; r.life = 0.001f; r.cell = RUNE; r.additive = true;
        r.size0 = r.size1 = 0.8f * s; r.rot = clock_ * 2.0f; r.color0 = r.color1 = withAlpha(pal.core, 0.7f); add(r);
        r.size0 = r.size1 = 0.6f * s; r.rot = -clock_ * 3.0f; r.color0 = r.color1 = withAlpha(glow, 0.6f); add(r);
        if (rnd(0, 1) < 20 * dt) {
            Vector3 d = rndDir();
            Particle g; g.cell = STAR; g.additive = true; g.pos = {pos.x + d.x * 0.6f * s, pos.y + d.y * 0.6f * s, pos.z + d.z * 0.6f * s};
            g.life = 0.35f; g.size0 = 0.3f; g.size1 = 0.0f; g.rot = rnd(0, 0.8f);
            g.color0 = pal.core; g.color1 = withAlpha(glow, 0); add(g);
        }
    }
}

void SpellFx::body(Element element, float s, const Vector3& pos, const Vector3& dir, float dt, float trail) {
    Palette pal = palette(element);
    auto shed = [&](float perSecond) { return rnd(0, 1) < perSecond * trail * dt; };
    int bits = std::max(1, (int) lroundf(trail * 3));
    Particle p;
    p.pos = pos;
    switch (element) {
        case Element::FIRE: {
            // The fireball: a white-hot core in a flickering orange shell.
            p.life = 0.001f; p.cell = DOT; p.additive = false;
            p.size0 = p.size1 = 0.46f * s * rnd(0.92f, 1.08f); p.color0 = p.color1 = {1.0f, 0.42f, 0.08f, 0.95f}; add(p);
            p.additive = true;
            p.size0 = p.size1 = 0.3f * s; p.color0 = p.color1 = withAlpha(pal.mid, 0.8f); add(p);
            p.size0 = p.size1 = 0.15f * s; p.color0 = p.color1 = pal.core; add(p);
            // Flames streaming back and up, embers, a little smoke.
            for (int k = 0; k < bits; k++) {
                Particle f;
                f.pos = {pos.x + rnd(-0.08f, 0.08f) * s, pos.y + rnd(-0.08f, 0.08f) * s, pos.z + rnd(-0.08f, 0.08f) * s};
                f.vel = {-dir.x * 2.5f + rnd(-0.5f, 0.5f), 0.9f + rnd(0, 0.6f), -dir.z * 2.5f + rnd(-0.5f, 0.5f)};
                f.life = rnd(0.25f, 0.45f); f.size0 = 0.34f * s; f.size1 = 0.08f * s; f.additive = false;
                f.color0 = {1.0f, 0.5f, 0.1f, 0.9f}; f.color1 = {0.55f, 0.08f, 0.03f, 0.0f}; f.drag = 1.5f;
                add(f);
            }
            if (shed(14)) {
                Particle e; e.pos = pos; e.vel = {rndDir().x * 1.5f, 1.5f + rnd(0, 1), rndDir().z * 1.5f};
                e.life = rnd(0.4f, 0.8f); e.size0 = 0.07f * s; e.size1 = 0.03f * s; e.gravity = -3;
                e.color0 = pal.core; e.color1 = withAlpha(pal.outer, 0); add(e);
            }
            if (shed(10)) {
                Particle m; m.pos = pos; m.vel = {rnd(-0.3f, 0.3f), 0.8f, rnd(-0.3f, 0.3f)}; m.additive = false;
                m.life = rnd(0.6f, 1.0f); m.size0 = 0.2f * s; m.size1 = 0.55f * s; m.drag = 0.8f;
                m.color0 = {0.25f, 0.22f, 0.2f, 0.35f}; m.color1 = {0.3f, 0.3f, 0.3f, 0}; add(m);
            }
            break;
        }
        case Element::WATER: {
            // A stretched bolt of water with a bright foam head.
            p.life = 0.001f; p.cell = STREAK; p.vel = dir; p.stretch = 0.9f * s;
            p.size0 = p.size1 = 0.32f * s; p.color0 = p.color1 = withAlpha(pal.mid, 0.95f); p.additive = false; add(p);
            p.cell = DOT; p.stretch = 0; p.size0 = p.size1 = 0.3f * s; p.color0 = p.color1 = withAlpha(pal.core, 0.95f);
            p.additive = true; add(p);
            for (int k = 0; k < std::max(1, bits * 2 / 3); k++) {
                Particle d; d.pos = pos; d.additive = false;
                d.vel = {-dir.x * 1.2f + rnd(-0.6f, 0.6f), rnd(0.2f, 1.2f), -dir.z * 1.2f + rnd(-0.6f, 0.6f)};
                d.life = rnd(0.35f, 0.6f); d.size0 = 0.09f * s; d.size1 = 0.05f * s; d.gravity = -9.0f;
                d.color0 = withAlpha(pal.mid, 0.9f); d.color1 = withAlpha(pal.outer, 0.0f); add(d);
            }
            if (shed(12)) {
                Particle m; m.pos = pos; m.additive = false; m.life = 0.5f; m.size0 = 0.25f * s; m.size1 = 0.6f * s;
                m.color0 = {0.8f, 0.92f, 1.0f, 0.28f}; m.color1 = {0.8f, 0.92f, 1.0f, 0}; add(m);
            }
            break;
        }
        case Element::WIND: {
            // A spinning crescent blade with air streaks swirling round it.
            p.life = 0.001f; p.cell = CRESCENT; p.rot = atan2f(dir.z, dir.x); p.additive = false;
            p.size0 = p.size1 = 0.8f * s; p.color0 = p.color1 = {0.88f, 0.98f, 1.0f, 0.75f}; add(p);
            p.additive = true;
            p.size0 = p.size1 = 0.55f * s; p.color0 = p.color1 = withAlpha(pal.core, 0.55f); add(p);
            for (int k = 0; k < std::max(1, bits * 2 / 3); k++) {
                Vector3 r = rndDir();
                Particle w; w.pos = {pos.x + r.x * 0.35f * s, pos.y + r.y * 0.35f * s, pos.z + r.z * 0.35f * s};
                w.vel = {-dir.x * 3.0f + r.z * 2.0f, r.y * 0.5f, -dir.z * 3.0f - r.x * 2.0f};
                w.cell = STREAK; w.stretch = 0.45f * s; w.life = rnd(0.2f, 0.35f);
                w.size0 = 0.07f * s; w.size1 = 0.02f * s;
                w.additive = false; w.color0 = {0.92f, 1.0f, 1.0f, 0.7f}; w.color1 = {0.8f, 0.95f, 1.0f, 0}; add(w);
            }
            break;
        }
        case Element::EARTH: {
            // A tumbling stone in a trail of dust.
            p.life = 0.001f; p.cell = ROCK; p.additive = false; p.rot = (pos.x + pos.z) * 2.5f;   // tumbles as it flies
            p.size0 = p.size1 = 0.36f * s; p.color0 = p.color1 = {0.78f, 0.72f, 0.64f, 1}; add(p);
            if (shed(30)) {
                Particle d; d.pos = pos; d.additive = false; d.vel = {rnd(-0.4f, 0.4f), rnd(0.1f, 0.5f), rnd(-0.4f, 0.4f)};
                d.life = rnd(0.5f, 0.9f); d.size0 = 0.18f * s; d.size1 = 0.5f * s; d.drag = 1.0f;
                d.color0 = withAlpha(pal.mid, 0.45f); d.color1 = withAlpha(pal.mid, 0); add(d);
            }
            if (shed(8)) {
                Particle g; g.pos = pos; g.additive = false; g.cell = ROCK; g.rot = rnd(0, 6.28f); g.spin = rnd(-8, 8);
                g.vel = {rnd(-0.6f, 0.6f), rnd(0.3f, 1.0f), rnd(-0.6f, 0.6f)}; g.gravity = -9.0f;
                g.life = 0.6f; g.size0 = g.size1 = 0.08f * s; g.color0 = {0.7f, 0.64f, 0.56f, 1}; g.color1 = {0.7f, 0.64f, 0.56f, 0.6f}; add(g);
            }
            break;
        }
        default: {
            p.life = 0.001f; p.size0 = p.size1 = 0.4f * s; p.color0 = p.color1 = withAlpha(pal.mid, 0.9f); add(p);
            break;
        }
    }
}

void SpellFx::impact(Element element, int tier, const Vector3& pos) {
    tier = clampTier(tier);
    Palette pal = palette(element);
    float s = tierScale(tier);
    if (tier == WAVE) s *= 1.6f;   // the whole front lands
    Vector4 glow = element == Element::EARTH ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;
    float groundY = pos.y - 1.2f;  // spells aim at the chest
    if (tier >= SPEARS) {
        // A shockwave racing out across the ground.
        Particle g; g.pos = {pos.x, groundY + 0.05f, pos.z}; g.flat = true; g.cell = RING; g.additive = true;
        g.life = 0.5f; g.size0 = 0.4f * s; g.size1 = (tier >= NOVA ? 4.5f : 2.6f) * s;
        g.color0 = withAlpha(glow, 0.9f); g.color1 = withAlpha(pal.outer, 0); add(g);
    }
    if (tier >= NOVA) {
        // A second, slower ring and a burst of glints.
        Particle g; g.pos = {pos.x, groundY + 0.06f, pos.z}; g.flat = true; g.cell = RING; g.additive = true;
        g.life = 0.9f; g.size0 = 0.3f * s; g.size1 = 3.0f * s;
        g.color0 = withAlpha(pal.core, 0.7f); g.color1 = withAlpha(glow, 0); add(g);
        for (int k = 0; k < 10; k++) {
            Vector3 d = rndDir();
            Particle st; st.cell = STAR; st.pos = pos; st.vel = {d.x * 3, fabsf(d.y) * 3 + 1, d.z * 3}; st.drag = 2;
            st.life = rnd(0.4f, 0.7f); st.size0 = 0.35f; st.size1 = 0; st.rot = rnd(0, 0.8f);
            st.color0 = pal.core; st.color1 = withAlpha(glow, 0); add(st);
        }
    }
    if (tier >= ULTIMATE) {
        // A pillar of light where it lands, and its rune circle burned into the ground.
        for (int k = 0; k < 14; k++) {
            Particle c; c.pos = {pos.x + rnd(-0.4f, 0.4f), groundY + rnd(0, 0.5f), pos.z + rnd(-0.4f, 0.4f)};
            c.vel = {0, rnd(6, 11), 0}; c.drag = 1.0f; c.cell = STREAK; c.stretch = 1.2f;
            c.life = rnd(0.5f, 0.9f); c.size0 = 0.35f; c.size1 = 0.1f;
            c.color0 = withAlpha(pal.core, 0.9f); c.color1 = withAlpha(glow, 0); add(c);
        }
        Particle r; r.pos = {pos.x, groundY + 0.07f, pos.z}; r.flat = true; r.cell = RUNE; r.additive = true;
        r.life = 1.6f; r.size0 = 2.2f; r.size1 = 2.6f; r.spin = 1.2f;
        r.color0 = withAlpha(pal.core, 0.9f); r.color1 = withAlpha(glow, 0); add(r);
    }
    bool light = element == Element::FIRE || element == Element::WIND || element == Element::NONE;
    // The flash and a ring racing out.
    Particle f; f.pos = pos; f.life = 0.18f; f.size0 = 0.6f * s; f.size1 = 1.6f * s; f.additive = light;
    f.color0 = withAlpha(pal.core, light ? 1.0f : 0.8f); f.color1 = withAlpha(pal.mid, 0); add(f);
    Particle r; r.pos = pos; r.cell = RING; r.life = 0.35f; r.size0 = 0.3f * s; r.size1 = 2.0f * s;
    r.additive = light; r.color0 = withAlpha(pal.mid, 0.9f); r.color1 = withAlpha(pal.outer, 0); add(r);
    int n = (int) (22 * s);
    for (int k = 0; k < n; k++) {
        Vector3 d = rndDir();
        Particle b; b.pos = pos;
        switch (element) {
            case Element::FIRE:
                b.vel = {d.x * rnd(2, 5), fabsf(d.y) * rnd(2, 5), d.z * rnd(2, 5)}; b.gravity = -6; b.drag = 1.2f;
                b.cell = STREAK; b.stretch = 0.25f * s; b.life = rnd(0.3f, 0.6f); b.size0 = 0.07f * s; b.size1 = 0.03f * s;
                b.color0 = pal.core; b.color1 = withAlpha(pal.outer, 0);
                break;
            case Element::WATER:
                b.vel = {d.x * rnd(1.5f, 3.5f), rnd(2, 5), d.z * rnd(1.5f, 3.5f)}; b.gravity = -12; b.additive = false;
                b.life = rnd(0.4f, 0.7f); b.size0 = 0.1f * s; b.size1 = 0.05f * s;
                b.color0 = withAlpha(pal.mid, 0.95f); b.color1 = withAlpha(pal.outer, 0);
                break;
            case Element::WIND:
                b.vel = {d.z * 4.0f, d.y * 1.0f, -d.x * 4.0f}; b.drag = 2.5f; b.cell = STREAK; b.stretch = 0.4f * s;
                b.life = rnd(0.25f, 0.45f); b.size0 = 0.06f * s; b.size1 = 0.02f * s;
                b.color0 = withAlpha(pal.core, 0.8f); b.color1 = withAlpha(pal.outer, 0);
                break;
            case Element::EARTH:
                b.vel = {d.x * rnd(1.5f, 4), rnd(2, 5), d.z * rnd(1.5f, 4)}; b.gravity = -12; b.additive = false;
                b.cell = ROCK; b.rot = rnd(0, 6.28f); b.spin = rnd(-10, 10); b.life = rnd(0.5f, 0.9f);
                b.size0 = b.size1 = rnd(0.07f, 0.15f) * s; b.color0 = {0.72f, 0.66f, 0.58f, 1}; b.color1 = {0.6f, 0.55f, 0.48f, 0.4f};
                break;
            default:
                b.vel = {d.x * 3, d.y * 3, d.z * 3}; b.life = 0.4f; b.size0 = 0.08f; b.size1 = 0.02f;
                b.color0 = pal.core; b.color1 = withAlpha(pal.mid, 0);
                break;
        }
        add(b);
    }
    if (!light) {   // dust or spray hanging in the air
        for (int k = 0; k < 6; k++) {
            Particle m; m.pos = {pos.x + rnd(-0.3f, 0.3f), pos.y, pos.z + rnd(-0.3f, 0.3f)}; m.additive = false;
            m.vel = {rnd(-0.6f, 0.6f), rnd(0.2f, 0.8f), rnd(-0.6f, 0.6f)}; m.drag = 1.5f;
            m.life = rnd(0.7f, 1.1f); m.size0 = 0.3f * s; m.size1 = 0.9f * s;
            m.color0 = withAlpha(element == Element::EARTH ? pal.mid : pal.core, 0.35f);
            m.color1 = withAlpha(element == Element::EARTH ? pal.mid : pal.core, 0);
            add(m);
        }
    }
}

void SpellFx::castGlow(Element element, int tier, const Vector3& handPos, const Vector3& feet, float dt) {
    tier = clampTier(tier);
    Palette pal = palette(element);
    float aura = auraOf(tier), grow = 1.0f + aura;
    Vector4 glow = element == Element::EARTH ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;
    Particle g; g.pos = handPos; g.life = 0.001f; g.size0 = g.size1 = rnd(0.24f, 0.3f) * grow; g.additive = false;
    g.color0 = g.color1 = withAlpha(pal.mid, 0.7f); add(g);
    g.additive = true; g.size0 = g.size1 = 0.12f * grow; g.color0 = g.color1 = withAlpha(pal.core, 0.9f); add(g);
    if (tier >= SPEARS) {
        // A rune circle turning under the caster's feet.
        Particle r; r.pos = {feet.x, feet.y + 0.04f, feet.z}; r.life = 0.001f; r.flat = true; r.cell = RUNE; r.additive = true;
        r.size0 = r.size1 = 0.9f + 0.5f * aura; r.rot = clock_ * 1.5f;
        r.color0 = r.color1 = withAlpha(glow, 0.35f + 0.45f * aura); add(r);
    }
    if (tier >= NOVA && rnd(0, 1) < (tier >= ULTIMATE ? 40 : 18) * dt) {
        // Light rising round the caster.
        float a = rnd(0, 6.2832f), rr = rnd(0.5f, 1.0f);
        Particle up; up.pos = {feet.x + cosf(a) * rr, feet.y + rnd(0, 0.3f), feet.z + sinf(a) * rr};
        up.vel = {0, rnd(1.5f, 3.0f), 0}; up.cell = STREAK; up.stretch = 0.35f; up.life = rnd(0.5f, 0.8f);
        up.size0 = 0.07f; up.size1 = 0.02f; up.color0 = withAlpha(pal.core, 0.9f); up.color1 = withAlpha(glow, 0); add(up);
    }
    if (element == Element::FIRE) {
        // The fist alight: flames licking up off it, taller the bigger the spell...
        int n = (rnd(0, 1) < 55 * dt ? 1 : 0) + (rnd(0, 1) < 70 * aura * dt ? 1 : 0);
        for (int i = 0; i < n; i++) {
            Particle f; f.pos = {handPos.x + rnd(-0.06f, 0.06f), handPos.y + rnd(-0.05f, 0.05f), handPos.z + rnd(-0.06f, 0.06f)};
            f.vel = {rnd(-0.3f, 0.3f), rnd(0.9f, 1.5f) * grow, rnd(-0.3f, 0.3f)}; f.drag = 1.2f;
            f.life = rnd(0.2f, 0.4f); f.size0 = 0.17f * grow; f.size1 = 0.03f; f.additive = false;
            f.color0 = {1.0f, 0.55f, 0.12f, 0.9f}; f.color1 = {0.6f, 0.08f, 0.02f, 0.0f}; add(f);
        }
        // ...and from spikes up, embers drawn off the ground to it.
        if (tier >= SPIKES && rnd(0, 1) < (30 + 60 * aura) * dt) {
            float a = rnd(0, 6.2832f), r = rnd(0.7f, 1.4f), life = rnd(0.4f, 0.6f);
            Particle e; e.pos = {feet.x + cosf(a) * r, feet.y + 0.1f, feet.z + sinf(a) * r};
            e.vel = {(handPos.x - e.pos.x) / life, (handPos.y - e.pos.y) / life, (handPos.z - e.pos.z) / life};
            e.life = life; e.size0 = 0.05f; e.size1 = 0.11f; e.color0 = withAlpha(pal.mid, 0.4f); e.color1 = pal.core; add(e);
        }
    }
    // Motes drawn in toward the hand.
    if (rnd(0, 1) < 30 * grow * dt) {
        Vector3 d = rndDir();
        Particle m; m.pos = {handPos.x + d.x * 0.5f, handPos.y + d.y * 0.5f, handPos.z + d.z * 0.5f};
        m.vel = {-d.x * 1.4f, -d.y * 1.4f, -d.z * 1.4f}; m.life = 0.35f; m.size0 = 0.05f; m.size1 = 0.09f;
        m.additive = false; m.color0 = withAlpha(pal.mid, 0.2f); m.color1 = withAlpha(pal.mid, 0.95f); add(m);
    }
}

void SpellFx::dark(const Vector3& pos, bool gathering, float dt) {
    float want = (gathering ? 34.0f : 12.0f) * dt;
    for (int n = (int) want + (rnd(0, 1) < want - (float) (int) want ? 1 : 0); n > 0; n--) {
        float a = rnd(0, 6.2832f), r = rnd(0.0f, gathering ? 0.8f : 0.5f);
        Particle p; p.additive = false;
        p.pos = {pos.x + cosf(a) * r, pos.y + rnd(0.1f, gathering ? 1.9f : 1.3f), pos.z + sinf(a) * r};
        p.vel = {-cosf(a) * 0.25f, rnd(0.1f, 0.5f), -sinf(a) * 0.25f};
        p.life = rnd(0.7f, 1.2f); p.size0 = rnd(0.45f, 0.75f); p.size1 = p.size0 * 1.7f; p.drag = 0.8f;
        p.color0 = {0.015f, 0.012f, 0.025f, gathering ? 0.75f : 0.45f}; p.color1 = {0.03f, 0.02f, 0.05f, 0.0f};
        add(p);
    }
}

float SpellFx::circleRadius(int tier) {
    static const float k[] = {0.48f, 0.58f, 0.72f, 0.82f, 0.95f, 1.1f, 1.35f};
    return k[clampTier(tier)];
}

namespace {
    // How many circles a tier's spell stacks.
    int circleLayers(int tier) {
        static const int k[] = {1, 1, 2, 2, 3, 3, 4};
        return k[clampTier(tier)];
    }
    constexpr float kCircleGap = 0.24f;   // between stacked circles, along the way they face
}

void SpellFx::castCircle(Element element, int tier, const Vector3& pos, const Vector3& dir, float progress) {
    tier = clampTier(tier);
    Palette pal = palette(element);
    Vector4 glow = element == Element::EARTH ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;
    float radius = circleRadius(tier);
    int layers = circleLayers(tier);
    for (int i = 0; i < layers; i++) {
        // Each opens after the one behind it, all of them by two thirds of the wind-up.
        float k = std::clamp((progress - 0.45f * i / layers) / 0.3f, 0.0f, 1.0f);
        if (k <= 0.0f) continue;
        k = 1.0f - (1.0f - k) * (1.0f - k);
        float r = radius * (1.0f - 0.17f * i) * (0.35f + 0.65f * k), turn = clock_ * (i % 2 ? -1.6f : 1.2f) + i * 0.7f;
        Particle c; c.upright = true; c.face = dir; c.life = 0.001f; c.cell = RUNE;
        c.pos = {pos.x + dir.x * kCircleGap * i, pos.y, pos.z + dir.z * kCircleGap * i};
        // The colour laid on first, so it reads against bright ground, then its light.
        c.additive = false; c.size0 = c.size1 = r; c.rot = turn; c.color0 = c.color1 = withAlpha(pal.outer, 0.6f * k); add(c);
        c.additive = true; c.color0 = c.color1 = withAlpha(glow, (0.65f + 0.35f * progress) * k); add(c);
        c.size0 = c.size1 = r * 0.58f; c.rot = -turn * 1.4f; c.color0 = c.color1 = withAlpha(pal.core, 0.75f * k); add(c);
        c.cell = RING; c.size0 = c.size1 = r * 1.06f; c.rot = 0; c.color0 = c.color1 = withAlpha(glow, 0.8f * k); add(c);
    }
    // The spell gathering at its centre.
    Particle g; g.pos = pos; g.life = 0.001f; g.size0 = g.size1 = radius * 0.5f * progress * rnd(0.9f, 1.1f);
    g.color0 = g.color1 = withAlpha(pal.core, 0.8f * progress); add(g);
}

void SpellFx::castBurst(Element element, int tier, const Vector3& pos, const Vector3& dir, float groundY) {
    tier = clampTier(tier);
    Palette pal = palette(element);
    float aura = auraOf(tier), grow = 0.8f + 1.1f * aura;
    {   // The circles burst open and fade.
        Vector4 glow = element == Element::EARTH ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;
        float radius = circleRadius(tier);
        for (int i = 0, layers = circleLayers(tier); i < layers; i++) {
            float r = radius * (1.0f - 0.17f * i);
            Particle c; c.upright = true; c.face = dir; c.cell = RUNE; c.life = 0.35f + 0.25f * aura;
            c.pos = {pos.x + dir.x * kCircleGap * i, pos.y, pos.z + dir.z * kCircleGap * i};
            c.rot = clock_ * (i % 2 ? -1.6f : 1.2f) + i * 0.7f; c.spin = i % 2 ? -5.0f : 5.0f;
            c.size0 = r; c.size1 = r * 1.3f; c.color0 = withAlpha(pal.core, 1.0f); c.color1 = withAlpha(glow, 0); add(c);
            c.cell = RING; c.size0 = r; c.size1 = r * 1.7f; c.color0 = withAlpha(glow, 0.9f); add(c);
        }
    }
    Particle f; f.pos = pos; f.life = 0.12f; f.cell = STAR; f.size0 = 0.9f * grow; f.size1 = 0.2f; f.rot = rnd(0, 0.8f);
    f.color0 = pal.core; f.color1 = withAlpha(pal.mid, 0); add(f);
    Particle r; r.pos = pos; r.life = 0.25f; r.cell = RING; r.size0 = 0.15f; r.size1 = 1.1f * grow;
    r.color0 = withAlpha(pal.mid, 0.8f); r.color1 = withAlpha(pal.outer, 0); add(r);
    // The tongue thrown forward.
    for (int k = 0, n = 8 + (int) (22 * aura); k < n; k++) {
        float spread = 0.9f + 1.4f * aura, v = rnd(3.0f, 7.5f) * grow;
        Particle p; p.pos = pos;
        p.vel = {dir.x * v + rnd(-spread, spread), dir.y * v + rnd(-0.5f, 1.2f), dir.z * v + rnd(-spread, spread)};
        p.drag = 4.0f; p.life = rnd(0.25f, 0.5f); p.size0 = rnd(0.22f, 0.36f) * grow; p.size1 = 0.05f; p.additive = k % 2 == 0;
        p.color0 = p.additive ? withAlpha(pal.mid, 0.85f) : withAlpha(pal.mid, 0.95f); p.color1 = withAlpha(pal.outer, 0); add(p);
    }
    if (tier < SPIKES) return;
    // The ground catches: a ring racing out and flames standing up along it.
    Particle g; g.pos = {pos.x, groundY + 0.05f, pos.z}; g.flat = true; g.cell = RING; g.life = 0.45f;
    g.size0 = 0.4f; g.size1 = 2.0f * grow; g.color0 = withAlpha(pal.mid, 0.9f); g.color1 = withAlpha(pal.outer, 0); add(g);
    for (int k = 0, n = 10 + (int) (18 * aura); k < n; k++) {
        float a = k * 6.2832f / n;
        Particle p; p.pos = {pos.x + cosf(a) * 0.5f, groundY + 0.1f, pos.z + sinf(a) * 0.5f};
        p.vel = {cosf(a) * 2.6f * grow, rnd(0.8f, 2.2f) * grow, sinf(a) * 2.6f * grow}; p.drag = 2.5f;
        p.life = rnd(0.35f, 0.65f); p.size0 = 0.3f * grow; p.size1 = 0.05f; p.additive = false;
        p.color0 = withAlpha(pal.mid, 0.9f); p.color1 = withAlpha(pal.outer, 0); add(p);
    }
}

namespace {
    // What a ward is made of: an element can be more than one (lava is stones in flame).
    struct WardLook { bool flames, water, swirl, stones, arcs, grains, leaves, smoke, frost; };
    WardLook wardLook(Element e) {
        WardLook w{};
        switch (e) {
            case Element::FIRE:  w.flames = true; break;
            case Element::LIGHT: w.flames = true; break;
            case Element::BLAST: w.flames = w.smoke = true; break;
            case Element::LAVA:  w.flames = w.stones = w.smoke = true; break;
            case Element::WATER: w.water = true; break;
            case Element::ICE:   w.water = w.frost = w.stones = true; break;
            case Element::WIND:  w.swirl = true; break;
            case Element::LIGHTNING: w.swirl = w.arcs = true; break;
            case Element::SAND:  w.swirl = w.grains = true; break;
            case Element::EARTH: case Element::METAL: w.stones = true; break;
            case Element::PLANT: w.stones = w.leaves = true; break;
            default: break;   // a plain ward: the rune shield alone
        }
        return w;
    }
    // The stones of an earth wall: where each sits on the shield (fraction of its radius, angle), its size and turn.
    struct WardStone { float r, a, size, rot; };
    constexpr WardStone kWardStones[] = {
            {0.00f, 0.0f, 0.30f, 0.3f},
            {0.48f, 0.3f, 0.27f, 1.1f}, {0.50f, 1.35f, 0.25f, 2.0f}, {0.47f, 2.4f, 0.28f, 0.6f},
            {0.52f, 3.45f, 0.26f, 2.7f}, {0.49f, 4.5f, 0.27f, 1.7f}, {0.51f, 5.5f, 0.25f, 0.2f},
            {0.90f, 0.0f, 0.22f, 2.2f}, {0.88f, 0.8f, 0.24f, 0.9f}, {0.92f, 1.6f, 0.21f, 1.4f}, {0.89f, 2.35f, 0.23f, 2.9f},
            {0.91f, 3.15f, 0.22f, 0.4f}, {0.88f, 3.95f, 0.24f, 1.9f}, {0.90f, 4.7f, 0.22f, 2.5f}, {0.89f, 5.5f, 0.23f, 1.0f},
    };
    constexpr float kWardTau = 6.2831853f;
}

void SpellFx::wardRaise(Element element, const Vector3& C, const Vector3& F, float groundY) {
    Palette pal = palette(element);
    WardLook look = wardLook(element);
    const float R = kWardRadius;
    const Vector3 S = {F.z, 0.0f, -F.x};
    // The flash, and a ring racing out across the face of the shield.
    Particle f; f.pos = C; f.cell = STAR; f.life = 0.18f; f.size0 = 1.3f; f.size1 = 0.3f; f.rot = rnd(0, 0.8f);
    f.color0 = pal.core; f.color1 = withAlpha(pal.mid, 0); add(f);
    Particle r; r.pos = C; r.upright = true; r.face = F; r.cell = RING; r.life = 0.45f; r.size0 = 0.2f; r.size1 = R * 1.7f;
    r.color0 = withAlpha(pal.core, 1.0f); r.color1 = withAlpha(pal.mid, 0); add(r);
    r.cell = RUNE; r.life = 0.5f; r.size0 = R * 0.4f; r.size1 = R * 1.25f; r.spin = 4.0f; r.color0 = withAlpha(pal.mid, 0.9f); add(r);
    // Its stuff thrown out across the shield from the middle, then caught.
    for (int k = 0; k < 34; k++) {
        float a = rnd(0, kWardTau), v = rnd(2.5f, 5.0f);
        Particle p; p.pos = C; p.drag = 5.0f; p.life = rnd(0.3f, 0.55f);
        p.vel = {S.x * cosf(a) * v + F.x * rnd(0, 1.2f), sinf(a) * v, S.z * cosf(a) * v + F.z * rnd(0, 1.2f)};
        p.size0 = rnd(0.12f, 0.22f); p.size1 = 0.03f; p.additive = !(look.water || look.stones || look.grains) || k % 2;
        p.color0 = withAlpha(k % 3 ? pal.mid : pal.core, 0.95f); p.color1 = withAlpha(pal.outer, 0); add(p);
    }
    // The ground takes it.
    Particle g; g.pos = {C.x, groundY + 0.05f, C.z}; g.flat = true; g.cell = RING; g.life = 0.5f; g.size0 = 0.3f; g.size1 = 1.9f;
    g.color0 = withAlpha(pal.mid, 0.85f); g.color1 = withAlpha(pal.outer, 0); add(g);
    if (look.stones || look.grains) {   // dust kicked up where the wall tears out of the ground
        for (int k = 0; k < 16; k++) {
            float a = rnd(0, kWardTau);
            Particle d; d.pos = {C.x + S.x * rnd(-R, R), groundY + 0.15f, C.z + S.z * rnd(-R, R)}; d.additive = false;
            d.vel = {cosf(a) * rnd(0.6f, 1.8f), rnd(0.6f, 2.0f), sinf(a) * rnd(0.6f, 1.8f)}; d.drag = 2.2f;
            d.life = rnd(0.6f, 1.1f); d.size0 = rnd(0.25f, 0.4f); d.size1 = 0.7f;
            d.color0 = withAlpha(pal.outer, 0.55f); d.color1 = withAlpha(pal.outer, 0); add(d);
        }
    }
    if (look.flames) {   // a sheet of flame goes up
        for (int k = 0; k < 26; k++) {
            float x = rnd(-R, R);
            Particle p; p.pos = {C.x + S.x * x, C.y - R * 0.9f, C.z + S.z * x}; p.vel = {F.x * rnd(0, 0.8f), rnd(3.5f, 6.5f), F.z * rnd(0, 0.8f)};
            p.drag = 2.5f; p.life = rnd(0.35f, 0.6f); p.size0 = rnd(0.2f, 0.34f); p.size1 = 0.05f;
            p.color0 = withAlpha(pal.core, 0.95f); p.color1 = withAlpha(pal.outer, 0); add(p);
        }
    }
    if (look.water) {   // a splash as the water stands up
        for (int k = 0; k < 22; k++) {
            float a = rnd(0, kWardTau);
            Particle p; p.pos = {C.x + S.x * cosf(a) * R, C.y + sinf(a) * R, C.z + S.z * cosf(a) * R}; p.additive = false;
            p.vel = {S.x * cosf(a) * 1.5f + F.x * rnd(0.5f, 2.0f), rnd(1.0f, 3.0f), S.z * cosf(a) * 1.5f + F.z * rnd(0.5f, 2.0f)};
            p.gravity = -9.0f; p.life = rnd(0.5f, 0.8f); p.size0 = rnd(0.06f, 0.1f); p.size1 = 0.03f;
            p.color0 = withAlpha(pal.core, 0.95f); p.color1 = withAlpha(pal.mid, 0); add(p);
        }
    }
}

void SpellFx::wardShield(Element element, const Vector3& C, const Vector3& F, float groundY, float k, float raise, float flare, float dt) {
    if (k <= 0.01f) return;
    Palette pal = palette(element);
    WardLook look = wardLook(element);
    const float R = kWardRadius * (0.8f + 0.2f * raise);
    const Vector3 S = {F.z, 0.0f, -F.x};
    const float glow = std::min(1.0f, k * (0.65f + 0.7f * flare));
    // A point on the shield: r out from the middle at angle a (0 to its right side), fwd ahead of its face.
    // It bows outward like a real shield: the middle stands 0.22 m ahead of the rim.
    auto at = [&](float r, float a, float fwd) {
        fwd += 0.22f * std::max(0.0f, 1.0f - (r / R) * (r / R));
        return Vector3{C.x + S.x * r * cosf(a) + F.x * fwd, C.y + r * sinf(a), C.z + S.z * r * cosf(a) + F.z * fwd};
    };
    // A layer of the shield itself, drawn this frame only.
    auto layer = [&](Cell cell, float size, float rot, const Vector4& col, bool additive, float fwd) {
        Particle p; p.upright = true; p.face = F; p.life = 0.001f; p.cell = cell; p.size0 = p.size1 = size;
        p.rot = rot; p.additive = additive; p.color0 = p.color1 = col; p.pos = at(0, 0, fwd); add(p);
    };
    // How many of a thing to shed this frame at `rate` a second.
    auto count = [&](float rate) { float n = rate * dt * k; int c = (int) n; return c + (rnd(0, 1) < n - c ? 1 : 0); };
    const float t = clock_;

    // The face every ward has: the element's colour laid on, its light over it, a turning rune and a rim.
    Vector4 rune = element == Element::EARTH || element == Element::METAL ? Vector4{1.0f, 0.75f, 0.4f, 1} : pal.mid;
    layer(DOT, R * 1.08f, 0, withAlpha(pal.outer, (look.stones ? 0.12f : 0.26f) * glow), false, 0);
    layer(DOT, R * 0.98f, 0, withAlpha(pal.mid, (look.swirl ? 0.12f : 0.26f) * glow), true, 0.01f);
    // The rune sits faint behind the element's own stuff, so the shield reads as fire (water, stone), not a spell circle.
    const bool solid = look.flames || look.stones || look.water;
    layer(RUNE, R * 0.94f, t * 0.7f, withAlpha(rune, (solid ? 0.2f : 0.45f) * glow), true, 0.02f);
    if (!solid) layer(RUNE, R * 0.55f, -t * 1.1f, withAlpha(pal.core, 0.35f * glow), true, 0.03f);
    layer(RING, R * 1.12f, 0, withAlpha(pal.mid, 0.85f * glow), true, 0.02f);
    if (flare > 0.05f) layer(STAR, R * 0.9f * flare, t * 2.0f, withAlpha(pal.core, 0.7f * flare * k), true, 0.05f);

    if (look.flames) {
        // Fire licking up off the rim and the face, embers thrown higher.
        // A wall of flame across the whole face, thickest at the rim, with a hot heart.
        layer(DOT, R * 0.7f, 0, withAlpha(pal.core, 0.32f * glow * (0.85f + 0.15f * sinf(t * 9.0f))), true, 0.2f);
        for (int i = 0, n = count(240.0f + 220.0f * flare); i < n; i++) {
            bool rim = rnd(0, 1) < 0.45f;
            float a = rnd(0, kWardTau), r = rim ? R * rnd(0.85f, 1.05f) : R * sqrtf(rnd(0.0f, 0.75f));
            Particle p; p.pos = at(r, a, rnd(0.0f, 0.08f)); p.drag = 1.6f; p.gravity = 2.5f;
            p.vel = {S.x * cosf(a) * 0.35f + F.x * rnd(0.1f, 0.7f), rnd(0.9f, 2.0f), S.z * cosf(a) * 0.35f + F.z * rnd(0.1f, 0.7f)};
            p.life = rnd(0.25f, 0.45f); p.size0 = rnd(0.17f, 0.3f) * (1.0f + 0.4f * flare); p.size1 = 0.04f; p.rot = rnd(0, 3);
            p.color0 = withAlpha(rim ? pal.mid : pal.core, 0.85f); p.color1 = withAlpha(pal.outer, 0); add(p);
        }
        for (int i = 0, n = count(14.0f); i < n; i++) {
            float a = rnd(0, kWardTau);
            Particle e; e.pos = at(R * rnd(0.6f, 1.0f), a, 0.05f); e.cell = STREAK; e.stretch = 0.07f; e.drag = 0.6f;
            e.vel = {rnd(-0.5f, 0.5f) + F.x * 0.5f, rnd(1.5f, 3.2f), rnd(-0.5f, 0.5f) + F.z * 0.5f};
            e.life = rnd(0.6f, 1.1f); e.size0 = 0.03f; e.size1 = 0.012f;
            e.color0 = withAlpha(pal.core, 1.0f); e.color1 = withAlpha(pal.mid, 0); add(e);
        }
    }
    if (look.smoke) {
        for (int i = 0, n = count(9.0f); i < n; i++) {
            Particle s; s.pos = at(R * rnd(0.7f, 1.0f), rnd(0.3f, 2.8f), 0.0f); s.additive = false; s.drag = 0.8f;
            s.vel = {rnd(-0.2f, 0.2f), rnd(0.6f, 1.2f), rnd(-0.2f, 0.2f)}; s.life = rnd(0.8f, 1.3f); s.size0 = 0.18f; s.size1 = 0.5f;
            s.color0 = {0.18f, 0.16f, 0.15f, 0.35f}; s.color1 = {0.25f, 0.23f, 0.22f, 0.0f}; add(s);
        }
    }
    if (look.water) {
        // Two rims rippling against each other, rings running out from the middle, water running off.
        layer(RING, R * (1.0f + 0.035f * sinf(t * 5.0f)), 0, withAlpha(pal.core, 0.6f * glow), true, 0.03f);
        layer(RING, R * (0.78f + 0.04f * sinf(t * 3.7f + 1.0f)), 0, withAlpha(pal.mid, 0.45f * glow), true, 0.03f);
        for (int i = 0, n = count(2.2f + 6.0f * flare); i < n; i++) {
            Particle w; w.pos = at(0, 0, 0.04f); w.upright = true; w.face = F; w.cell = RING; w.life = 0.8f;
            w.size0 = 0.1f; w.size1 = R; w.color0 = withAlpha(pal.core, 0.7f); w.color1 = withAlpha(pal.mid, 0); add(w);
        }
        if (!look.frost) for (int i = 0, n = count(34.0f); i < n; i++) {
            float a = rnd(3.4f, 6.0f);   // the lower rim
            Particle d; d.pos = at(R * rnd(0.85f, 1.02f), a, 0.03f); d.additive = false; d.gravity = -7.0f;
            d.vel = {F.x * rnd(0.1f, 0.5f), rnd(-0.4f, 0.2f), F.z * rnd(0.1f, 0.5f)}; d.life = rnd(0.35f, 0.6f);
            d.size0 = rnd(0.045f, 0.075f); d.size1 = 0.03f; d.color0 = withAlpha(pal.core, 0.9f); d.color1 = withAlpha(pal.mid, 0); add(d);
        }
    }
    if (look.frost) {
        // Facets of ice catching the light, and a cold breath drifting off.
        for (int i = 0; i < 6; i++) {
            float a = i * kWardTau / 6 + 0.4f, tw = 0.5f + 0.5f * sinf(t * 3.0f + i * 1.7f);
            Particle g; g.pos = at(R * 0.7f, a, 0.06f); g.cell = STAR; g.life = 0.001f; g.size0 = g.size1 = 0.12f + 0.12f * tw;
            g.rot = 0.3f * i; g.color0 = g.color1 = withAlpha(pal.core, 0.8f * tw * glow); add(g);
        }
        for (int i = 0, n = count(10.0f); i < n; i++) {
            Particle m; m.pos = at(R * rnd(0.2f, 1.0f), rnd(0, kWardTau), 0.05f); m.additive = false; m.drag = 1.0f; m.gravity = -0.6f;
            m.vel = {F.x * rnd(0.2f, 0.5f), 0, F.z * rnd(0.2f, 0.5f)}; m.life = rnd(0.7f, 1.2f); m.size0 = 0.12f; m.size1 = 0.35f;
            m.color0 = withAlpha(pal.core, 0.3f); m.color1 = withAlpha(pal.core, 0); add(m);
        }
    }
    if (look.swirl) {
        // Crescents of air wheeling round each other, streaks whipping round the edge.
        for (int i = 0; i < 4; i++) {
            float dir = i % 2 ? -1.0f : 1.0f, size = R * (1.0f - 0.15f * i);
            layer(CRESCENT, size, t * (3.2f + 0.9f * i) * dir + i * 1.6f, withAlpha(i % 2 ? pal.mid : pal.core, 0.55f * glow), true, 0.02f + 0.01f * i);
        }
        for (int i = 0, n = count(55.0f + 80.0f * flare); i < n; i++) {
            float a = rnd(0, kWardTau), r = R * rnd(0.45f, 1.02f), v = rnd(3.0f, 5.0f);
            Particle s; s.pos = at(r, a, 0.03f); s.cell = STREAK; s.stretch = 0.22f; s.life = rnd(0.15f, 0.3f);
            s.vel = {-S.x * sinf(a) * v, cosf(a) * v, -S.z * sinf(a) * v};
            s.size0 = 0.04f; s.size1 = 0.015f; s.color0 = withAlpha(pal.core, 0.8f); s.color1 = withAlpha(pal.mid, 0); add(s);
        }
    }
    if (look.grains) {
        for (int i = 0, n = count(70.0f); i < n; i++) {
            float a = rnd(0, kWardTau), r = R * rnd(0.3f, 1.05f), v = rnd(2.0f, 3.5f);
            Particle g; g.pos = at(r, a, 0.02f); g.additive = false; g.life = rnd(0.25f, 0.45f);
            g.vel = {-S.x * sinf(a) * v, cosf(a) * v, -S.z * sinf(a) * v};
            g.size0 = 0.035f; g.size1 = 0.02f; g.color0 = withAlpha(pal.mid, 0.95f); g.color1 = withAlpha(pal.outer, 0); add(g);
        }
    }
    if (look.arcs) {
        // Lightning crawling across the face: a few jagged bolts, new every frame.
        for (int b = 0, bolts = 2 + (int) (4 * flare); b < bolts; b++) {
            float a0 = rnd(0, kWardTau), a1 = a0 + rnd(2.0f, 4.2f);
            Vector3 p0 = at(R * rnd(0.8f, 1.0f), a0, 0.04f), p1 = at(R * rnd(0.8f, 1.0f), a1, 0.04f);
            Vector3 prev = p0;
            for (int s = 1; s <= 5; s++) {
                float u = s / 5.0f, j = s < 5 ? 0.12f : 0.0f;
                Vector3 q = {p0.x + (p1.x - p0.x) * u + S.x * rnd(-j, j), p0.y + (p1.y - p0.y) * u + rnd(-j, j), p0.z + (p1.z - p0.z) * u + S.z * rnd(-j, j)};
                Vector3 d = {q.x - prev.x, q.y - prev.y, q.z - prev.z};
                float len = sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
                Particle l; l.pos = {(q.x + prev.x) * 0.5f, (q.y + prev.y) * 0.5f, (q.z + prev.z) * 0.5f}; l.vel = d;
                l.cell = STREAK; l.stretch = len * 0.55f; l.life = 0.001f; l.size0 = l.size1 = 0.035f;
                l.color0 = l.color1 = withAlpha(pal.core, 0.95f * glow); add(l);
                l.size0 = l.size1 = 0.12f; l.color0 = l.color1 = withAlpha(pal.outer, 0.45f * glow); add(l);
                prev = q;
            }
        }
    }
    if (look.stones) {
        // A wall of stones: each rises out of the ground to its place as the ward forms, then rides
        // there, rocking a little.
        Vector4 stone = element == Element::LAVA ? Vector4{0.28f, 0.2f, 0.17f, 1} : element == Element::PLANT ? Vector4{0.42f, 0.33f, 0.22f, 1}
                      : element == Element::ICE ? Vector4{0.75f, 0.9f, 1.0f, 1} : pal.mid;
        int i = 0;
        for (const WardStone& s : kWardStones) {
            float stagger = std::clamp((raise - 0.04f * i) / 0.5f, 0.0f, 1.0f);
            stagger = 1.0f - (1.0f - stagger) * (1.0f - stagger);
            Vector3 home = at(R * s.r, s.a, 0.06f);
            Vector3 from = {home.x, groundY - 0.2f, home.z};
            Particle p; p.upright = true; p.face = F; p.life = 0.001f; p.cell = ROCK; p.additive = false;
            p.pos = {from.x + (home.x - from.x) * stagger, from.y + (home.y - from.y) * stagger + 0.02f * sinf(t * 2.0f + i), from.z + (home.z - from.z) * stagger};
            p.size0 = p.size1 = s.size * 1.3f * (0.6f + 0.4f * stagger); p.rot = s.rot + 0.06f * sinf(t * 1.3f + i * 0.9f);
            p.color0 = p.color1 = withAlpha(stone, (element == Element::ICE ? 0.75f : 1.0f) * std::min(1.0f, k * 1.4f)); add(p);
            if (element == Element::LAVA) {   // molten light in the cracks between them
                p.additive = true; p.cell = DOT; p.size0 = p.size1 = s.size * 0.8f;
                p.color0 = p.color1 = withAlpha(pal.mid, 0.35f * glow * (0.8f + 0.2f * sinf(t * 4.0f + i))); add(p);
            }
            i++;
        }
        if (element == Element::ICE) layer(DOT, R * 0.9f, 0, withAlpha(pal.core, 0.18f * glow), true, 0.08f);
        for (int n = count(6.0f); n > 0; n--) {   // grit trickling off the bottom
            Particle d; d.pos = at(R * rnd(0.6f, 0.95f), rnd(3.6f, 5.8f), 0.05f); d.additive = false; d.gravity = -6.0f;
            d.life = rnd(0.4f, 0.7f); d.size0 = 0.05f; d.size1 = 0.03f;
            d.color0 = withAlpha(element == Element::ICE ? pal.core : pal.outer, 0.9f); d.color1 = withAlpha(pal.outer, 0); add(d);
        }
    }
    if (look.leaves) {
        for (int n = count(10.0f); n > 0; n--) {
            Particle l; l.pos = at(R * rnd(0.5f, 1.05f), rnd(0, kWardTau), 0.05f); l.additive = false; l.drag = 1.5f; l.gravity = -1.2f;
            l.vel = {rnd(-0.6f, 0.6f) + F.x * 0.4f, rnd(0.0f, 0.6f), rnd(-0.6f, 0.6f) + F.z * 0.4f}; l.spin = rnd(-5, 5);
            l.cell = CRESCENT; l.life = rnd(0.8f, 1.4f); l.size0 = l.size1 = rnd(0.07f, 0.11f);
            l.color0 = withAlpha(pal.mid, 0.95f); l.color1 = withAlpha(pal.outer, 0); add(l);
        }
    }
}

void SpellFx::wardHit(Element element, const Vector3& C, const Vector3& F) {
    Palette pal = palette(element);
    WardLook look = wardLook(element);
    const float R = kWardRadius;
    const Vector3 S = {F.z, 0.0f, -F.x};
    // Where it struck: a little off the middle. A flash, a ring and its stuff thrown back out.
    float ha = rnd(0, kWardTau), hr = rnd(0.0f, 0.45f) * R;
    Vector3 h = {C.x + S.x * hr * cosf(ha) + F.x * 0.08f, C.y + hr * sinf(ha), C.z + S.z * hr * cosf(ha) + F.z * 0.08f};
    Particle f; f.pos = h; f.cell = STAR; f.life = 0.14f; f.size0 = 0.8f; f.size1 = 0.2f; f.rot = rnd(0, 1);
    f.color0 = pal.core; f.color1 = withAlpha(pal.mid, 0); add(f);
    Particle r; r.pos = h; r.upright = true; r.face = F; r.cell = RING; r.life = 0.35f; r.size0 = 0.1f; r.size1 = R * 1.3f;
    r.color0 = withAlpha(pal.core, 0.95f); r.color1 = withAlpha(pal.mid, 0); add(r);
    for (int k = 0; k < 18; k++) {
        float a = rnd(0, kWardTau), v = rnd(2.0f, 4.5f);
        Particle p; p.pos = h; p.drag = 3.0f; p.life = rnd(0.25f, 0.45f);
        p.vel = {S.x * cosf(a) * v * 0.6f + F.x * v, sinf(a) * v * 0.6f + 0.5f, S.z * cosf(a) * v * 0.6f + F.z * v};
        p.size0 = rnd(0.08f, 0.16f); p.size1 = 0.02f;
        if (look.stones && k % 3 == 0) { p.cell = ROCK; p.additive = false; p.gravity = -9.0f; p.color0 = withAlpha(pal.mid, 1); p.color1 = withAlpha(pal.outer, 0); }
        else if (look.water && k % 2) { p.additive = false; p.gravity = -8.0f; p.color0 = withAlpha(pal.core, 0.95f); p.color1 = withAlpha(pal.mid, 0); }
        else { p.cell = k % 2 ? STREAK : DOT; p.stretch = 0.12f; p.color0 = withAlpha(pal.core, 1); p.color1 = withAlpha(pal.outer, 0); }
        add(p);
    }
}

void SpellFx::arrow(const Vector3& pos, const Vector3& dir) {
    // The shaft (a thin streak along the flight line), a dark head, pale fletching.
    Particle s; s.pos = pos; s.vel = dir; s.life = 0.001f; s.cell = STREAK; s.stretch = 0.42f; s.additive = false;
    s.size0 = s.size1 = 0.035f; s.color0 = s.color1 = {0.42f, 0.30f, 0.18f, 1.0f}; add(s);
    Particle h; h.pos = {pos.x + dir.x * 0.38f, pos.y + dir.y * 0.38f, pos.z + dir.z * 0.38f}; h.life = 0.001f;
    h.additive = false; h.size0 = h.size1 = 0.06f; h.color0 = h.color1 = {0.25f, 0.25f, 0.27f, 1.0f}; add(h);
    Particle f; f.pos = {pos.x - dir.x * 0.36f, pos.y - dir.y * 0.36f, pos.z - dir.z * 0.36f}; f.life = 0.001f;
    f.additive = false; f.cell = STREAK; f.vel = dir; f.stretch = 0.1f; f.size0 = f.size1 = 0.07f;
    f.color0 = f.color1 = {0.9f, 0.88f, 0.8f, 0.9f}; add(f);
}

void SpellFx::chakram(const Vector3& pos, const Vector3& dir) {
    Particle r; r.pos = pos; r.life = 0.001f; r.cell = RING; r.additive = false;
    r.size0 = r.size1 = 0.34f; r.color0 = r.color1 = {0.78f, 0.80f, 0.84f, 1.0f}; add(r);
    Particle g; g.pos = pos; g.life = 0.001f; g.cell = RING; g.additive = true;
    g.size0 = g.size1 = 0.42f; g.color0 = g.color1 = {0.9f, 0.9f, 1.0f, 0.25f}; add(g);
    Particle s; s.pos = {pos.x - dir.x * 0.3f, pos.y - dir.y * 0.3f, pos.z - dir.z * 0.3f}; s.vel = dir; s.life = 0.001f;
    s.cell = STREAK; s.stretch = 0.5f; s.additive = true; s.size0 = s.size1 = 0.08f;
    s.color0 = s.color1 = {0.85f, 0.88f, 0.95f, 0.35f}; add(s);
}

void SpellFx::update(float dt) {
    clock_ = fmodf(clock_ + dt, 1000.0f);
    size_t w = 0;
    for (size_t i = 0; i < particles_.size(); i++) {
        Particle& p = particles_[i];
        if (p.life <= 0.001f) continue;   // one-frame (drawn last frame)
        p.age += dt;
        if (p.age >= p.life) continue;
        float damp = std::max(0.0f, 1.0f - p.drag * dt);
        p.vel = {p.vel.x * damp, p.vel.y * damp + p.gravity * dt, p.vel.z * damp};
        p.pos = {p.pos.x + p.vel.x * dt, p.pos.y + p.vel.y * dt, p.pos.z + p.vel.z * dt};
        p.rot += p.spin * dt;
        particles_[w++] = p;
    }
    particles_.resize(w);
}

void SpellFx::swipe(const std::vector<Vector3>& base, const std::vector<Vector3>& tip, const Vector4& color) {
    if (base.size() >= 2 && base.size() == tip.size()) swipes_.push_back({base, tip, color});
}

void SpellFx::swipeSparks(const Vector3& tip, const Vector3& vel, const Vector4& color, float dt) {
    if (rnd(0, 1) >= 70 * dt) return;
    Particle s; s.pos = tip; s.cell = STREAK; s.stretch = 0.16f; s.life = rnd(0.16f, 0.3f); s.drag = 3.0f; s.gravity = -5.0f;
    s.vel = {vel.x * 0.35f + rnd(-0.6f, 0.6f), vel.y * 0.35f + rnd(0, 0.8f), vel.z * 0.35f + rnd(-0.6f, 0.6f)};
    s.size0 = 0.035f; s.size1 = 0.012f;
    s.color0 = withAlpha({1.0f, 0.97f, 0.88f, 1}, 0.95f); s.color1 = withAlpha(color, 0); add(s);
}

void SpellFx::slashHit(const Vector3& pos, const Vector3& cutDir, const Vector4& color, bool heavy) {
    float s = heavy ? 1.5f : 1.0f;
    Particle f; f.pos = pos; f.cell = STAR; f.life = 0.14f; f.size0 = 0.45f * s; f.size1 = 1.0f * s; f.rot = rnd(0, 1.5f);
    f.color0 = {1.0f, 0.97f, 0.9f, 1.0f}; f.color1 = withAlpha(color, 0); add(f);
    // The slash mark: a long bright streak with a broad glow behind it.
    Particle m; m.pos = pos; m.vel = cutDir; m.cell = STREAK; m.stretch = 1.1f * s; m.life = 0.16f; m.size0 = 0.1f * s; m.size1 = 0.01f;
    m.color0 = {1.0f, 1.0f, 1.0f, 1.0f}; m.color1 = withAlpha(color, 0); add(m);
    m.stretch = 1.3f * s; m.size0 = 0.3f * s; m.size1 = 0.04f; m.life = 0.2f;
    m.color0 = withAlpha(color, 0.65f); add(m);
    int sparks = heavy ? 18 : 11;
    for (int k = 0; k < sparks; k++) {
        float along = rnd(0, 1) < 0.5f ? rnd(3.0f, 7.0f) : rnd(-3.0f, -1.0f);
        Particle p; p.pos = pos; p.cell = STREAK; p.stretch = 0.2f; p.life = rnd(0.18f, 0.38f); p.drag = 3.5f; p.gravity = -7.0f;
        Vector3 d = rndDir();
        p.vel = {cutDir.x * along + d.x * 2.2f, cutDir.y * along + fabsf(d.y) * 2.5f, cutDir.z * along + d.z * 2.2f};
        p.size0 = 0.045f; p.size1 = 0.012f;
        p.color0 = {1.0f, 0.95f, 0.8f, 1.0f}; p.color1 = withAlpha(color, 0); add(p);
    }
}

void SpellFx::slashCrescent(const Vector3& pos, const Vector3& cutDir, const Vector4& color, bool heavy) {
    float s = heavy ? 1.45f : 1.0f, R = 0.95f * s;
    Vector3 d = cutDir;
    // w: across the cut, as near to up as the cut allows; the crescent bows toward it.
    Vector3 up = fabsf(d.y) > 0.9f ? Vector3{1, 0, 0} : Vector3{0, 1, 0};
    float du = d.x * up.x + d.y * up.y + d.z * up.z;
    Vector3 w = {up.x - d.x * du, up.y - d.y * du, up.z - d.z * du};
    float wl = sqrtf(w.x * w.x + w.y * w.y + w.z * w.z);
    w = {w.x / wl, w.y / wl, w.z / wl};
    Vector3 c = {pos.x - w.x * R * 0.55f, pos.y - w.y * R * 0.55f, pos.z - w.z * R * 0.55f};
    constexpr int kSegs = 11;
    for (int k = 0; k < kSegs; k++) {
        float f = (k + 0.5f) / kSegs, th = (f - 0.5f) * 2.3f;
        float fat = sinf(f * 3.14159f);   // thick in the middle, to points at the ends
        Vector3 at = {c.x + R * (w.x * cosf(th) + d.x * sinf(th)), c.y + R * (w.y * cosf(th) + d.y * sinf(th)),
                      c.z + R * (w.z * cosf(th) + d.z * sinf(th))};
        Vector3 tan = {-w.x * sinf(th) + d.x * cosf(th), -w.y * sinf(th) + d.y * cosf(th), -w.z * sinf(th) + d.z * cosf(th)};
        Particle p; p.pos = at; p.cell = STREAK; p.vel = {tan.x * 0.6f + w.x * 0.8f, tan.y * 0.6f + w.y * 0.8f, tan.z * 0.6f + w.z * 0.8f};
        p.stretch = R * 2.3f / kSegs * 0.75f; p.drag = 4.0f;
        p.life = 0.2f + 0.08f * s; p.size0 = (0.05f + 0.07f * fat) * s; p.size1 = 0.005f;
        p.color0 = {1.0f, 1.0f, 1.0f, 1.0f}; p.color1 = withAlpha(color, 0); add(p);
        p.size0 = (0.14f + 0.16f * fat) * s; p.size1 = 0.02f; p.life += 0.06f;
        p.color0 = withAlpha(color, 0.7f); add(p);
    }
    // A ring of light bursting out from the blow, and a flash at its heart.
    Particle r; r.pos = pos; r.cell = RING; r.life = heavy ? 0.32f : 0.22f;
    r.size0 = 0.2f * s; r.size1 = 1.6f * s; r.color0 = withAlpha({1.0f, 0.97f, 0.9f, 1}, 0.85f); r.color1 = withAlpha(color, 0); add(r);
    Particle g; g.pos = pos; g.life = 0.08f; g.size0 = 0.45f * s; g.size1 = 0.8f * s;
    g.color0 = {1.0f, 1.0f, 1.0f, 0.55f}; g.color1 = withAlpha(color, 0); add(g);
}

void SpellFx::groundSlam(const Vector3& pos, float k) {
    const Vector4 earth = {0.62f, 0.55f, 0.46f, 1.0f};
    // The shock: a bright ring running out along the ground, a darker one behind it.
    Particle g; g.pos = {pos.x, pos.y + 0.05f, pos.z}; g.flat = true; g.cell = RING;
    g.life = 0.38f; g.size0 = 0.3f * k; g.size1 = 3.2f * k;
    g.color0 = {1.0f, 0.93f, 0.8f, 0.75f}; g.color1 = {1.0f, 0.85f, 0.6f, 0.0f}; add(g);
    g.additive = false; g.life = 0.6f; g.size0 = 0.4f * k; g.size1 = 2.4f * k;
    g.color0 = withAlpha({0.32f, 0.27f, 0.22f, 1}, 0.55f); g.color1 = withAlpha({0.32f, 0.27f, 0.22f, 1}, 0.0f); add(g);
    // Stones and clods thrown up and out.
    int n = (int) (16 * k);
    for (int i = 0; i < n; i++) {
        float a = rnd(0, 6.2832f), sp = rnd(1.5f, 4.5f) * k;
        Particle b; b.pos = {pos.x + cosf(a) * 0.3f, pos.y + 0.1f, pos.z + sinf(a) * 0.3f};
        b.vel = {cosf(a) * sp, rnd(2.0f, 5.5f) * k, sinf(a) * sp}; b.gravity = -14; b.additive = false;
        b.cell = ROCK; b.rot = rnd(0, 6.28f); b.spin = rnd(-12, 12); b.life = rnd(0.45f, 0.85f);
        b.size0 = b.size1 = rnd(0.05f, 0.12f) * k; b.color0 = earth; b.color1 = withAlpha(earth, 0.5f); add(b);
    }
    // A low wall of dust rolling outward and hanging.
    for (int i = 0; i < 14; i++) {
        float a = 6.2832f * i / 14 + rnd(-0.2f, 0.2f), sp = rnd(1.8f, 3.2f) * k;
        Particle m; m.pos = {pos.x + cosf(a) * 0.4f, pos.y + 0.15f, pos.z + sinf(a) * 0.4f}; m.additive = false;
        m.vel = {cosf(a) * sp, rnd(0.2f, 0.9f), sinf(a) * sp}; m.drag = 2.6f;
        m.life = rnd(0.8f, 1.3f); m.size0 = 0.35f * k; m.size1 = 1.1f * k;
        m.color0 = withAlpha(earth, 0.5f); m.color1 = withAlpha(earth, 0); add(m);
    }
}

void SpellFx::puff(const Vector3& pos, const Vector3& vel, bool ash) {
    Particle m; m.pos = pos; m.additive = false; m.drag = 2.4f;
    m.vel = {vel.x * 0.7f, vel.y * 0.55f + 0.2f, vel.z * 0.7f};
    m.rot = rnd(0, 6.28f); m.spin = rnd(-0.8f, 0.8f);
    Vector4 col = ash ? Vector4{0.10f, 0.095f, 0.10f, 1.0f} : Vector4{0.56f, 0.50f, 0.42f, 1.0f};
    m.life = ash ? rnd(0.9f, 1.6f) : rnd(0.6f, 1.0f);
    m.size0 = rnd(0.14f, 0.22f); m.size1 = rnd(0.45f, 0.75f);
    m.color0 = withAlpha(col, ash ? 0.5f : 0.38f); m.color1 = withAlpha(col, 0.0f); add(m);
    Particle c; c.pos = pos; c.additive = false; c.cell = ROCK; c.gravity = ash ? -3.5f : -11.0f; c.drag = ash ? 1.2f : 0.4f;
    c.vel = {vel.x * 1.2f, vel.y * 1.1f, vel.z * 1.2f}; c.rot = rnd(0, 6.28f); c.spin = rnd(-9, 9);
    c.life = ash ? rnd(0.8f, 1.4f) : rnd(0.4f, 0.7f); c.size0 = c.size1 = rnd(0.025f, 0.055f);
    Vector4 bit = ash ? Vector4{0.05f, 0.045f, 0.05f, 1.0f} : Vector4{0.42f, 0.36f, 0.29f, 1.0f};
    c.color0 = bit; c.color1 = withAlpha(bit, 0.3f); add(c);
    if (ash && rnd(0, 1) < 0.35f) {
        Particle e; e.pos = pos; e.vel = {vel.x * 0.8f, vel.y * 0.9f + 0.5f, vel.z * 0.8f}; e.drag = 1.0f; e.gravity = 0.6f;
        e.life = rnd(0.7f, 1.3f); e.size0 = rnd(0.03f, 0.05f); e.size1 = 0.01f;
        e.color0 = {1.0f, 0.55f, 0.2f, 1.0f}; e.color1 = {0.8f, 0.15f, 0.05f, 0.0f}; add(e);
    }
}

void SpellFx::glint(const Vector3& pos, bool gold) {
    Particle g; g.cell = STAR; g.pos = {pos.x, pos.y + 0.06f, pos.z}; g.life = 0.22f; g.size0 = 0.26f; g.size1 = 0.02f; g.rot = rnd(0, 0.8f);
    g.color0 = gold ? Vector4{1.0f, 0.9f, 0.55f, 0.9f} : Vector4{0.6f, 0.85f, 1.0f, 0.9f}; g.color1 = withAlpha(g.color0, 0.0f); add(g);
}

void SpellFx::skidDust(const Vector3& pos, const Vector3& dir) {
    const Vector4 earth = {0.6f, 0.54f, 0.45f, 1.0f};
    for (int i = 0; i < 2; i++) {
        Particle m; m.pos = {pos.x + rnd(-0.15f, 0.15f), pos.y + 0.08f, pos.z + rnd(-0.15f, 0.15f)}; m.additive = false;
        m.vel = {dir.x * rnd(0.3f, 0.7f) + rnd(-0.4f, 0.4f), rnd(0.3f, 0.9f), dir.z * rnd(0.3f, 0.7f) + rnd(-0.4f, 0.4f)};
        m.drag = 2.2f; m.life = rnd(0.5f, 0.8f); m.size0 = 0.18f; m.size1 = 0.6f;
        m.color0 = withAlpha(earth, 0.45f); m.color1 = withAlpha(earth, 0); add(m);
    }
    Particle c; c.pos = {pos.x, pos.y + 0.05f, pos.z}; c.additive = false; c.cell = ROCK;
    c.vel = {dir.x * 0.8f + rnd(-0.6f, 0.6f), rnd(1.0f, 2.2f), dir.z * 0.8f + rnd(-0.6f, 0.6f)}; c.gravity = -12;
    c.rot = rnd(0, 6.28f); c.spin = rnd(-10, 10); c.life = rnd(0.35f, 0.55f); c.size0 = c.size1 = rnd(0.03f, 0.06f);
    c.color0 = earth; c.color1 = withAlpha(earth, 0.5f); add(c);
}

void SpellFx::dashTrail(const Vector3& pos, const Vector3& dir, const Vector4& color) {
    for (int i = 0; i < 4; i++) {
        float h = rnd(0.3f, 1.8f), side = rnd(-0.35f, 0.35f);
        Particle p; p.pos = {pos.x - dir.z * side, pos.y + h, pos.z + dir.x * side}; p.cell = STREAK;
        p.vel = {-dir.x * rnd(4.0f, 8.0f), 0.0f, -dir.z * rnd(4.0f, 8.0f)}; p.drag = 6.0f;
        p.stretch = rnd(0.5f, 1.1f); p.life = rnd(0.14f, 0.24f); p.size0 = rnd(0.03f, 0.07f); p.size1 = 0.005f;
        p.color0 = {1.0f, 1.0f, 1.0f, 0.9f}; p.color1 = withAlpha(color, 0); add(p);
    }
    if (rnd(0, 1) < 0.5f) skidDust(pos, {-dir.x * 1.5f, 0.0f, -dir.z * 1.5f});
}

void SpellFx::draw(const float* viewProj, const Vector3& R, const Vector3& U) {
    if (!program_ || (particles_.empty() && swipes_.empty())) { swipes_.clear(); return; }
    // Screen-plane normal, for velocity-aligned streaks.
    Vector3 N = {R.y * U.z - R.z * U.y, R.z * U.x - R.x * U.z, R.x * U.y - R.y * U.x};
    glUseProgram(program_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);           // client-side arrays below
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture_);
    glUniform1i(uTex_, 0);
    glDepthMask(GL_FALSE);
    for (int pass = 0; pass < 2; pass++) {
        bool additive = pass == 1;   // alpha first (smoke, dust, water), light on top
        verts_.clear(); indices_.clear();
        for (const Particle& p : particles_) {
            if (p.additive != additive || verts_.size() > 65000) continue;
            float t = std::min(1.0f, p.age / p.life);
            float size = p.size0 + (p.size1 - p.size0) * t;
            float c[4];
            for (int k = 0; k < 4; k++) c[k] = p.color0.idx[k] + (p.color1.idx[k] - p.color0.idx[k]) * t;
            Vector3 a, b;   // half-extent axes
            if (p.stretch > 0) {
                Vector3 v = p.vel;
                float vn = v.x * N.x + v.y * N.y + v.z * N.z;
                v = {v.x - N.x * vn, v.y - N.y * vn, v.z - N.z * vn};
                float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
                if (l < 1e-4f) v = R; else v = {v.x / l, v.y / l, v.z / l};
                Vector3 perp = {N.y * v.z - N.z * v.y, N.z * v.x - N.x * v.z, N.x * v.y - N.y * v.x};
                float len = p.stretch * (1.0f - 0.5f * t);
                a = {v.x * len, v.y * len, v.z * len};
                b = {perp.x * size, perp.y * size, perp.z * size};
            } else if (p.flat) {
                float cr = cosf(p.rot) * size, sr = sinf(p.rot) * size;
                a = {cr, 0, sr};
                b = {-sr, 0, cr};
            } else if (p.upright) {
                float cr = cosf(p.rot) * size, sr = sinf(p.rot) * size;
                a = {p.face.z * cr, sr, -p.face.x * cr};
                b = {-p.face.z * sr, cr, p.face.x * sr};
            } else {
                float cr = cosf(p.rot) * size, sr = sinf(p.rot) * size;
                a = {R.x * cr + U.x * sr, R.y * cr + U.y * sr, R.z * cr + U.z * sr};
                b = {-R.x * sr + U.x * cr, -R.y * sr + U.y * cr, -R.z * sr + U.z * cr};
            }
            float u0 = (float) p.cell / kCells, u1 = (float) (p.cell + 1) / kCells;
            auto base = (GLushort) verts_.size();
            const float corner[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            for (auto& cn : corner) {
                FxVertex fv{};
                fv.pos[0] = p.pos.x + a.x * cn[0] + b.x * cn[1];
                fv.pos[1] = p.pos.y + a.y * cn[0] + b.y * cn[1];
                fv.pos[2] = p.pos.z + a.z * cn[0] + b.z * cn[1];
                fv.uv[0] = cn[0] < 0 ? u0 : u1;
                fv.uv[1] = cn[1] < 0 ? 1.0f : 0.0f;
                for (int k = 0; k < 4; k++) fv.color[k] = c[k];
                verts_.push_back(fv);
            }
            indices_.insert(indices_.end(), {base, (GLushort) (base + 1), (GLushort) (base + 2),
                                             base, (GLushort) (base + 2), (GLushort) (base + 3)});
        }
        // Weapon swipes: light, with the additive pass. The DOT cell's bright
        // centre row, so colour and alpha come from the vertices.
        for (const Swipe& sw : swipes_) {
            if (!additive || verts_.size() > 65000) break;
            float u = (DOT + 0.5f) / kCells;
            // A few samples a frame apart would draw a polygon: smooth them
            // into a crescent (Catmull-Rom through the samples).
            constexpr int kSteps = 8;
            auto curve = [](const std::vector<Vector3>& p, size_t i, float t) {
                const Vector3& a = p[i ? i - 1 : 0];
                const Vector3& b = p[i];
                const Vector3& c = p[i + 1];
                const Vector3& d = p[std::min(i + 2, p.size() - 1)];
                auto at = [t](float p0, float p1, float p2, float p3) {
                    return 0.5f * (2 * p1 + (p2 - p0) * t + (2 * p0 - 5 * p1 + 4 * p2 - p3) * t * t +
                                   (3 * p1 - p0 - 3 * p2 + p3) * t * t * t);
                };
                return Vector3{at(a.x, b.x, c.x, d.x), at(a.y, b.y, c.y, d.y), at(a.z, b.z, c.z, d.z)};
            };
            size_t rows = (sw.base.size() - 1) * kSteps + 1;
            // A clean slash (Cameron, 15 Dec 2026): a thin white line along the path the blade's edge took, widest
            // and brightest at the blade and drawn to a point behind it, over a faint glow. Bands are measured along
            // the blade from the tip down (1 = the tip); `width` is the newest row's, tapering to nothing.
            struct Band { float width, over, alpha; bool hot; };
            const Band bands[] = {{0.30f, 0.03f, 0.22f, false},    // the glow under the line, the weapon's colour
                                  {0.09f, 0.012f, 1.0f, true}};    // the white edge itself
            for (const Band& band : bands) {
                auto first = (GLushort) verts_.size();
                for (size_t r = 0; r < rows; r++) {
                    size_t i = std::min(r / kSteps, sw.base.size() - 2);
                    float t = (r - i * kSteps) / (float) kSteps;
                    float age = (float) r / (float) (rows - 1);   // 0 oldest .. 1 newest
                    float taper = age * (2.0f - age);               // a point at the tail, full at the blade
                    Vector3 b = curve(sw.base, i, t), e = curve(sw.tip, i, t);
                    for (int side = 0; side < 2; side++) {
                        float along = side ? 1.0f + band.over * taper : 1.0f - band.width * taper;
                        FxVertex fv{};
                        fv.pos[0] = b.x + (e.x - b.x) * along;
                        fv.pos[1] = b.y + (e.y - b.y) * along;
                        fv.pos[2] = b.z + (e.z - b.z) * along;
                        fv.uv[0] = u; fv.uv[1] = 0.5f;
                        for (int k = 0; k < 3; k++) fv.color[k] = band.hot ? 1.0f : sw.color.idx[k];
                        // the white edge stays solid along its length and fades only at the very tail
                        float fade = band.hot ? std::min(1.0f, age * 3.0f) : age * age;
                        fv.color[3] = sw.color.w * band.alpha * fade * (side || band.hot ? 1.0f : 0.0f);
                        verts_.push_back(fv);
                    }
                }
                for (size_t i = 0; i + 1 < rows; i++) {
                    auto a = (GLushort) (first + i * 2);
                    indices_.insert(indices_.end(), {a, (GLushort) (a + 1), (GLushort) (a + 3), a, (GLushort) (a + 3), (GLushort) (a + 2)});
                }
            }
        }
        if (indices_.empty()) continue;
        glBlendFunc(GL_SRC_ALPHA, additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
        const GLsizei stride = sizeof(FxVertex);
        glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, &verts_[0].pos);
        glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, &verts_[0].uv);
        glVertexAttribPointer(aColor_, 4, GL_FLOAT, GL_FALSE, stride, &verts_[0].color);
        glEnableVertexAttribArray(aPos_); glEnableVertexAttribArray(aUV_); glEnableVertexAttribArray(aColor_);
        glDrawElements(GL_TRIANGLES, (GLsizei) indices_.size(), GL_UNSIGNED_SHORT, indices_.data());
        glDisableVertexAttribArray(aPos_); glDisableVertexAttribArray(aUV_); glDisableVertexAttribArray(aColor_);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glBindTexture(GL_TEXTURE_2D, 0);
    swipes_.clear();
}
