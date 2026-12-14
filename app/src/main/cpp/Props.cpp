#include "Props.h"
#include "Lighting.h"

#include <cmath>
#include <cstdint>
#include <algorithm>
#include "AndroidOut.h"
#include "GLBLoader.h"
#include "Terrain.h"
#include "Settlement.h"

namespace {
    const char* kVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec2 vUV;
out vec3 vNormal;
#ifdef RISE
out highp float vWorldY;
#endif
void main() {
    vUV = inUV;
    vNormal = mat3(uModel) * inNormal;
    highp vec4 w = uModel * vec4(inPosition, 1.0);
#ifdef RISE
    vWorldY = w.y;
#endif
    gl_Position = uViewProj * w;
    passWorld(vNormal);
}
)vertex";

    const char* kFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in vec3 vNormal;
uniform sampler2D uTex;
uniform float uMipBias;   // the quality preset's sharpening (Props::mipBias)
uniform vec3 uLight;   // Lighting.h
out vec4 outColor;
#ifdef RISE
in highp float vWorldY;
uniform highp float uClipY;   // nothing above this yet
uniform float uEdge;          // how strongly the cut shows as raw timber (0: the camera's cutaway)
#endif
void main() {
    vec3 c = texture(uTex, vUV, uMipBias).rgb;
#ifdef RISE
    if (vWorldY > uClipY) discard;
    // Fresh timber along the line being built.
    c = mix(c, vec3(0.62, 0.47, 0.30), (1.0 - smoothstep(0.0, 0.35, uClipY - vWorldY)) * uEdge);
#endif
    vec3 n = normalize(vNormal);
    // Soft light (Lighting.h).
    float wrap = sunWrap(n, 0.4);
    vec3 lighting = ambientOf(n) + uSunCol * wrap * sunShadow(n) + pointsAt(n);
    outColor = vec4(finish(c * lighting, 1.0), 1.0);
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
            aout << "Props: shader failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    // Deterministic scatter randomness.
    uint32_t hash(int x, int z, int seed) {
        uint32_t h = (uint32_t) x * 374761393u + (uint32_t) z * 668265263u + (uint32_t) seed * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    float rnd01(int x, int z, int seed) { return (hash(x, z, seed) & 0xffffff) / 16777215.0f; }

    enum KindId { OAK, BUSH, PINE, DEADTREE, BOULDER, REEDS, BIOME_KINDS };
    struct KindSpec { const char* file; float height; float solidRadius; };
    // solidRadius is at the base height; it scales with each instance.
    const KindSpec kSpecs[BIOME_KINDS] = {
        {"models/game/props/oak.glb", 7.0f, 0.55f},
        {"models/game/props/bush.glb", 1.1f, 0.0f},
        {"models/game/props/pine.glb", 9.0f, 0.4f},
        {"models/game/props/deadtree.glb", 6.0f, 0.4f},
        {"models/game/props/boulder.glb", 1.6f, 0.75f},
        {"models/game/props/reeds.glb", 1.5f, 0.0f},
    };
    // Settlement pieces follow: kind BIOME_KINDS + Settlement::Piece.
    constexpr int kKindCount = BIOME_KINDS + Settlement::PIECE_COUNT;
}

namespace {
    // "#define RISE" after the #version line.
    std::string withRise(const std::string& s) { size_t nl = s.find('\n'); return s.substr(0, nl + 1) + "#define RISE\n" + s.substr(nl + 1); }
}

bool Props::init(AAssetManager* assets) {
    std::string vsrc = Lighting::withVertex(kVertex), fsrc = Lighting::withFragment(kFragment);
    {
        GLuint rv = compileStage(GL_VERTEX_SHADER, withRise(vsrc).c_str()), rf = compileStage(GL_FRAGMENT_SHADER, withRise(fsrc).c_str());
        if (rv && rf) {
            riseProgram_ = glCreateProgram();
            glAttachShader(riseProgram_, rv);
            glAttachShader(riseProgram_, rf);
            glLinkProgram(riseProgram_);
            rPos_ = glGetAttribLocation(riseProgram_, "inPosition");
            rUV_ = glGetAttribLocation(riseProgram_, "inUV");
            rNormal_ = glGetAttribLocation(riseProgram_, "inNormal");
            rViewProj_ = glGetUniformLocation(riseProgram_, "uViewProj");
            rModel_ = glGetUniformLocation(riseProgram_, "uModel");
            rTex_ = glGetUniformLocation(riseProgram_, "uTex");
            rMipBias_ = glGetUniformLocation(riseProgram_, "uMipBias");
            rClipY_ = glGetUniformLocation(riseProgram_, "uClipY");
            rEdge_ = glGetUniformLocation(riseProgram_, "uEdge");
        }
        if (rv) glDeleteShader(rv);
        if (rf) glDeleteShader(rf);
    }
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
    uModel_ = glGetUniformLocation(program_, "uModel");
    uTex_ = glGetUniformLocation(program_, "uTex");
    uMipBias_ = glGetUniformLocation(program_, "uMipBias");

    // Each kind: normalised to 2 m tall, base at y=0 (GLBLoader), into GPU buffers.
    kinds_.assign(kKindCount, Kind{});
    for (int k = 0; k < kKindCount; k++) {
        Kind& kind = kinds_[k];
        std::string file;
        if (k < BIOME_KINDS) {
            file = kSpecs[k].file;
            kind.height = kSpecs[k].height;
            kind.solidRadius = kSpecs[k].solidRadius;
        } else {
            const auto& sp = Settlement::spec(k - BIOME_KINDS);
            file = sp.file[0] == '@' ? std::string("models/game/") + (sp.file + 1) + ".glb"
                                     : std::string("models/game/settlements/") + sp.file + ".glb";
            kind.height = sp.height;
            kind.building = true;
            // The ground's own pieces: you walk onto them (a plot is where you stand to build).
            const int piece = k - BIOME_KINDS;
            kind.walkOn = piece == Settlement::TOWN_PLOT || piece == Settlement::TOWN_WHEAT || piece == Settlement::TOWN_YARD ||
                          // the farm's low and thin things don't stop you (the fight is at the fence)
                          piece == Settlement::FARM_FENCE || piece == Settlement::FARM_RAIL || piece == Settlement::FARM_PLATFORM ||
                          piece == Settlement::FARM_TOOLBOX || piece == Settlement::FARM_EWE;
            kind.animated = piece >= Settlement::BEAST_WOLF && piece <= Settlement::BEAST_BEAR;   // Renderer::drawRegalPieces
        }
        kind.model = GLBLoader::load(assets, file, 120, 120, 120, true);
        if (!kind.model || kind.model->getVertexCount() > 65535) {
            aout << "Props: couldn't load " << file << std::endl;
            kind.model.reset();
            continue;
        }
        const Model& m = *kind.model;
        {   // The bounding sphere for view culling, in the normalised model's units, round (0, 1, 0).
            const Vertex* v = m.getVertexData();
            float r2 = 0.0f;
            for (size_t i = 0; i < m.getVertexCount(); i++) {
                float x = v[i].position.x, y = v[i].position.y - 1.0f, z = v[i].position.z;
                r2 = std::max(r2, x * x + y * y + z * z);
            }
            kind.cullRadius = sqrtf(r2);
        }
        if (kind.building) {
            // The footprint, in the normalised model's units (2 = its height).
            float hx = 0, hz = 0;
            const Vertex* v = m.getVertexData();
            for (size_t i = 0; i < m.getVertexCount(); i++) {
                hx = std::max(hx, fabsf(v[i].position.x));
                hz = std::max(hz, fabsf(v[i].position.z));
            }
            kind.halfX = hx * 0.85f;   // a little inside the outermost stake or wheel
            kind.halfZ = hz * 0.85f;
        }
        glGenBuffers(1, &kind.vbo);
        glBindBuffer(GL_ARRAY_BUFFER, kind.vbo);
        glBufferData(GL_ARRAY_BUFFER, m.getVertexCount() * sizeof(Vertex), m.getVertexData(), GL_STATIC_DRAW);
        std::vector<GLushort> idx(m.getIndexData(), m.getIndexData() + m.getIndexCount());
        glGenBuffers(1, &kind.ibo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kind.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLushort), idx.data(), GL_STATIC_DRAW);
        kind.indexCount = (GLsizei) idx.size();
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    // Lay out the world again (the first time, or after a lost context).
    // (The first time it is the wilds, as Terrain starts. It was called zone 0, so a prologue entered
    // straight from launch - CONTINUE, a test start - took the farm for already laid out: no farm, the wilds' trees.)
    int zone = zone_ < 0 ? 99 : zone_;
    zone_ = -1;
    setWorld(zone);
    return true;
}

void Props::setWorld(int zone) {
    if (zone == zone_) return;
    zone_ = zone;
    instances_.clear();
    gates_.clear();
    rising_.clear();
    cuts_.clear();
    if (kinds_.empty()) return;   // laid out once the models are in
    // The settlements, as placed.
    for (const auto& place : Terrain::world().places) {
        for (const auto& pc : place.pieces) {
            int k = BIOME_KINDS + pc.piece;
            if (!kinds_[k].model) continue;
            Instance in{k, pc.x, Terrain::height(pc.x, pc.z) - 0.05f + pc.lift, pc.z, pc.yaw, pc.scale};
            auto gateFor = [&](const std::string& q) {
                auto it = std::find(gates_.begin(), gates_.end(), q);
                if (it == gates_.end()) { gates_.push_back(q); return (int) gates_.size() - 1; }
                return (int) (it - gates_.begin());
            };
            if (!pc.goneAfter.empty()) in.gate = gateFor(pc.goneAfter);
            if (!pc.shownAfter.empty()) { in.showGate = gateFor(pc.shownAfter); in.hidden = true; }
            if (!pc.rising.empty()) { in.riseGate = gateFor(pc.rising); in.hidden = true; in.rise = 0.0f; rising_.push_back(instances_.size()); }
            instances_.push_back(in);
        }
    }
    size_t placed = instances_.size();
    scatter();
    aout << "Props: " << placed << " placed, " << instances_.size() - placed << " scattered" << std::endl;
}

// One candidate per 4 m cell, jittered, kept by biome odds.
void Props::scatter() {
    const bool steppe = Terrain::world().world == Settlement::World::STEPPE;
    const bool farm = Terrain::world().world == Settlement::World::FARM;
    constexpr float kCell = 4.0f;
    const float reach = Terrain::meshHalfExtent() - 6.0f, x0 = Terrain::meshCentreX() - reach;
    // Not far past the play area (a zone with westExtra has a wide rim north and south).
    const auto area = Terrain::playArea();
    int cells = (int) (2 * reach / kCell);
    for (int j = 0; j < cells; j++) {
        for (int i = 0; i < cells; i++) {
            float x = x0 + (i + rnd01(i, j, 1)) * kCell, z = -reach + (j + rnd01(i, j, 2)) * kCell;
            if (fabsf(z) > area.halfZ + 30.0f || x < area.minX - 30.0f || x > area.maxX + 30.0f) continue;
            if (Terrain::clearing(x, z) > 0.05f) continue;
            if (Terrain::ravine(x, z) > 0.2f) continue;   // a den's floor is kept for its people
            float h = Terrain::height(x, z);
            if (h > (steppe ? 14.0f : 9.0f)) continue;   // bare mountainsides above
            float slope = fabsf(Terrain::height(x + 0.5f, z) - Terrain::height(x - 0.5f, z)) +
                          fabsf(Terrain::height(x, z + 0.5f) - Terrain::height(x, z - 0.5f));
            if (slope > 0.9f) continue;
            // Odds per kind, weighted by how much of each biome is here.
            float odds[BIOME_KINDS] = {};
            if (farm) {
                // Cleared paddocks: only the odd shrub along a fence line.
                odds[BUSH] = 0.008f;
                odds[BOULDER] = 0.003f;
            } else if (steppe) {
                // Open grass: a little scrub, stones, the odd dead tree.
                odds[BUSH] = 0.045f;
                odds[BOULDER] = 0.02f;
                odds[DEADTREE] = 0.006f;
            } else {
                Terrain::Biome b = Terrain::biome(x, z);
                odds[OAK] = 0.11f * b.forest;
                odds[BUSH] = 0.14f * b.forest + 0.05f * b.swamp;
                odds[PINE] = 0.24f * b.tundra + 0.03f * b.forest;
                odds[DEADTREE] = 0.12f * b.swamp;
                odds[BOULDER] = 0.05f * b.forest + 0.09f * b.tundra + 0.03f * b.swamp;
                odds[REEDS] = h < 0.0f ? 0.35f * b.swamp : 0.0f;   // at the pools
            }
            float r = rnd01(i, j, 3), acc = 0;
            for (int k = 0; k < BIOME_KINDS; k++) {
                acc += odds[k];
                if (r < acc) {
                    if (!kinds_[k].model) break;
                    float s = 0.8f + 0.45f * rnd01(i, j, 4);
                    instances_.push_back({k, x, h - 0.05f * s, z, rnd01(i, j, 5) * 6.2832f, s});
                    break;
                }
            }
        }
    }
    // Reeds in clumps along both banks of each ravine's stream.
    if (!kinds_[REEDS].model) return;
    int n = 0;
    for (const auto& r : Terrain::world().ravines) {
        float length = 0;
        for (size_t i = 0; i + 1 < r.path.size(); i++)
            length += sqrtf(powf(r.path[i + 1].x - r.path[i].x, 2) + powf(r.path[i + 1].z - r.path[i].z, 2));
        for (float s = 5.0f; s < length + 30.0f; s += 2.4f) {
            for (int side = -1; side <= 1; side += 2, n++) {
                if (rnd01(n, 0, 11) > 0.55f) continue;
                float lat = r.streamOffset + side * (r.streamHalf + 0.5f + 0.9f * rnd01(n, 0, 12));
                auto p = Settlement::detail::along(r.path, s + 1.5f * rnd01(n, 0, 13), lat);
                if (fabsf(p.x) > reach || fabsf(p.z) > reach) continue;
                float sc = 0.7f + 0.5f * rnd01(n, 0, 14);
                instances_.push_back({REEDS, p.x, Terrain::height(p.x, p.z) - 0.05f, p.z, rnd01(n, 0, 15) * 6.2832f, sc});
            }
        }
    }
}

void Props::refreshGates(const std::function<bool(const std::string&)>& questDone) {
    if (gates_.empty()) return;
    std::vector<char> gone(gates_.size());
    for (size_t g = 0; g < gates_.size(); g++) gone[g] = questDone(gates_[g]);
    for (auto& in : instances_)
        if (in.gate >= 0 || in.showGate >= 0)
            in.hidden = (in.gate >= 0 && gone[in.gate]) || (in.showGate >= 0 && !gone[in.showGate]);
    for (size_t i : rising_) instances_[i].hidden = !gone[instances_[i].riseGate];
}

void Props::refreshRise(const std::function<float(const std::string&)>& fraction) {
    for (size_t i : rising_) {
        Instance& in = instances_[i];
        if (!in.hidden) in.rise = std::clamp(fraction(gates_[in.riseGate]), 0.0f, 1.0f);
    }
}

void Props::contextLost() {
    program_ = 0;
    riseProgram_ = 0;
    for (auto& k : kinds_) { k.vbo = k.ibo = 0; }
    kinds_.clear();   // models' textures belonged to the old context too
}

void Props::drawShadows(const float* lightVP, Vector3 centre, float range, GLuint program, GLint uMVP, GLint aPos) const {
    if (!program || kinds_.empty()) return;
    glUseProgram(program);
    glEnableVertexAttribArray(aPos);
    for (int k = 0; k < (int) kinds_.size(); k++) {
        const Kind& kind = kinds_[k];
        if (!kind.model || !kind.vbo) continue;
        glBindBuffer(GL_ARRAY_BUFFER, kind.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kind.ibo);
        glVertexAttribPointer(aPos, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*) 0);
        float reach = range + kind.height * 1.5f;
        for (const auto& in : instances_) {
            if (in.kind != k || in.hidden || in.riseGate >= 0) continue;   // (a rising piece casts none)
            float dx = in.x - centre.x, dz = in.z - centre.z;
            if (dx * dx + dz * dz > reach * reach) continue;
            float s = kind.height / 2.0f * in.scale, c = cosf(in.yaw) * s, n = sinf(in.yaw) * s;
            const float m[16] = {c, 0, -n, 0,  0, s, 0, 0,  n, 0, c, 0,  in.x, in.y, in.z, 1};
            float mvp[16];
            for (int cc = 0; cc < 4; cc++)
                for (int r = 0; r < 4; r++)
                    mvp[cc * 4 + r] = lightVP[0 * 4 + r] * m[cc * 4 + 0] + lightVP[1 * 4 + r] * m[cc * 4 + 1] + lightVP[2 * 4 + r] * m[cc * 4 + 2] + lightVP[3 * 4 + r] * m[cc * 4 + 3];
            glUniformMatrix4fv(uMVP, 1, GL_FALSE, mvp);
            glDrawElements(GL_TRIANGLES, kind.indexCount, GL_UNSIGNED_SHORT, (const void*) 0);
        }
    }
    glDisableVertexAttribArray(aPos);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}

void Props::draw(const float* viewProj, Vector3 focus, Vector3 eye) const {
    if (!program_ || kinds_.empty()) return;
    glUseProgram(program_);
    Lighting::apply(program_);
    glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(uTex_, 0);
    glUniform1f(uMipBias_, mipBias);
    glEnableVertexAttribArray(aPos_); glEnableVertexAttribArray(aUV_); glEnableVertexAttribArray(aNormal_);
    constexpr float kDrawRange = 42.0f;       // further than the camera shows
    constexpr float kBuildingRange = 75.0f;   // buildings stand out on the skyline
    const float sx = eye.x - focus.x, sz = eye.z - focus.z, sl2 = sx * sx + sz * sz;
    // The view's six planes (rows of the column-major viewProj, normalized): a prop whose bounding
    // sphere is wholly outside one isn't drawn. (Until 14 Dec everything in range was drawn, behind
    // the camera too: the close views and the cutscenes paid ~9 ms for the camp's tents and cages.)
    float planes[6][4];
    for (int i = 0; i < 3; i++)
        for (int sgn = 0; sgn < 2; sgn++) {
            float* pl = planes[i * 2 + sgn];
            float k = sgn ? -1.0f : 1.0f;
            for (int c = 0; c < 4; c++) pl[c] = viewProj[c * 4 + 3] + k * viewProj[c * 4 + i];
            float l = sqrtf(pl[0] * pl[0] + pl[1] * pl[1] + pl[2] * pl[2]);
            if (l > 1e-6f) for (int c = 0; c < 4; c++) pl[c] /= l;
        }
    auto inView = [&](float x, float y, float z, float r) {
        for (const auto& pl : planes) if (pl[0] * x + pl[1] * y + pl[2] * z + pl[3] < -r) return false;
        return true;
    };
    culled = 0;
    for (int k = 0; k < (int) kinds_.size(); k++) {
        const Kind& kind = kinds_[k];
        if (!kind.model || !kind.vbo || kind.animated) continue;
        glBindTexture(GL_TEXTURE_2D, kind.model->getTexture().getTextureID());
        glBindBuffer(GL_ARRAY_BUFFER, kind.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kind.ibo);
        const GLsizei stride = sizeof(Vertex);
        glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) sizeof(Vector3));
        glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (sizeof(Vector3) + sizeof(Vector2)));
        if (hideFarm && k >= BIOME_KINDS + Settlement::FARM_FLOODLIGHT) continue;
        // Small pieces (a fence section, a ewe, a toolbox) aren't seen on the skyline.
        float range = kind.building && kind.height > 2.5f ? kBuildingRange : kDrawRange;
        if (k >= BIOME_KINDS + Settlement::FARM_FLOODLIGHT)   // the farm's detail follows the quality preset
            range = std::min(range, kind.height > 2.5f ? farmRange : farmRange * 0.6f);
        range *= rangeScale;
        for (const auto& in : instances_) {
            if (in.kind != k || in.hidden || in.riseGate >= 0) continue;
            if (!cuts_.empty() && std::any_of(cuts_.begin(), cuts_.end(), [&](const Cut& c) { return &instances_[c.index] == &in; }))
                continue;   // drawn below, cut down
            float dx = in.x - focus.x, dz = in.z - focus.z;
            if (dx * dx + dz * dz > range * range) continue;
            {   // its bounding sphere (the model's, measured at load), with half a metre to spare
                float s = kind.height / 2.0f * in.scale;
                if (!noCull && !inView(in.x, in.y + s, in.z, kind.cullRadius * s + 0.5f)) {
                    culled++; continue;
                }
            }
            // Cutaway: tall props near the ground line from the focus back
            // towards the camera would cover the player.
            if (kind.height > 2.0f && !noCutaway) {
                float t = sl2 > 1e-4f ? (dx * sx + dz * sz) / sl2 : 0.0f;
                if (t > -0.15f && t < 1.2f) {
                    float px = dx - sx * t, pz = dz - sz * t;
                    float clear = kind.building
                        ? 1.0f + std::min(kind.halfX, kind.halfZ) * kind.height / 2.0f * in.scale   // its near side
                        : 2.2f + 0.25f * kind.height * in.scale;                                   // roughly the canopy
                    if (px * px + pz * pz < clear * clear) continue;
                }
            }
            // Column-major: yaw about Y, uniform scale (to the kind's height), translate.
            float s = kind.height / 2.0f * in.scale, c = cosf(in.yaw) * s, n = sinf(in.yaw) * s;
            const float m[16] = {c, 0, -n, 0,  0, s, 0, 0,  n, 0, c, 0,  in.x, in.y, in.z, 1};
            glUniformMatrix4fv(uModel_, 1, GL_FALSE, m);
            glDrawElements(GL_TRIANGLES, kind.indexCount, GL_UNSIGNED_SHORT, (const void*) 0);
        }
    }
    glDisableVertexAttribArray(aPos_); glDisableVertexAttribArray(aUV_); glDisableVertexAttribArray(aNormal_);
    // Buildings going up: cut off at the height the build has reached.
    bool any = !cuts_.empty();
    for (size_t i : rising_) any |= !instances_[i].hidden;
    if (any && riseProgram_) {
        glUseProgram(riseProgram_);
        Lighting::apply(riseProgram_);
        glUniformMatrix4fv(rViewProj_, 1, GL_FALSE, viewProj);
        glUniform1i(rTex_, 0);
        glUniform1f(rMipBias_, mipBias);
        glEnableVertexAttribArray(rPos_); glEnableVertexAttribArray(rUV_); glEnableVertexAttribArray(rNormal_);
        auto drawClipped = [&](size_t i, float clipY, float edge) {
            const Instance& in = instances_[i];
            if (in.hidden) return;
            const Kind& kind = kinds_[in.kind];
            if (!kind.model || !kind.vbo) return;
            float dx = in.x - focus.x, dz = in.z - focus.z;
            if (dx * dx + dz * dz > kBuildingRange * kBuildingRange) return;
            glBindTexture(GL_TEXTURE_2D, kind.model->getTexture().getTextureID());
            glBindBuffer(GL_ARRAY_BUFFER, kind.vbo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kind.ibo);
            const GLsizei stride = sizeof(Vertex);
            glVertexAttribPointer(rPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
            glVertexAttribPointer(rUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) sizeof(Vector3));
            glVertexAttribPointer(rNormal_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (sizeof(Vector3) + sizeof(Vector2)));
            glUniform1f(rClipY_, clipY);
            glUniform1f(rEdge_, edge);
            float s = kind.height / 2.0f * in.scale, c = cosf(in.yaw) * s, n = sinf(in.yaw) * s;
            const float m[16] = {c, 0, -n, 0,  0, s, 0, 0,  n, 0, c, 0,  in.x, in.y, in.z, 1};
            glUniformMatrix4fv(rModel_, 1, GL_FALSE, m);
            glDrawElements(GL_TRIANGLES, kind.indexCount, GL_UNSIGNED_SHORT, (const void*) 0);
        };
        // A footing shows from the start; the rest follows the build.
        for (size_t i : rising_) {
            const Instance& in = instances_[i];
            drawClipped(i, in.y + kinds_[in.kind].height * in.scale * (0.04f + 0.96f * in.rise), 0.75f);
        }
        for (const Cut& cut : cuts_) {
            const Instance& in = instances_[cut.index];
            float top = kinds_[in.kind].height * in.scale, low = std::min(top, 0.5f);
            drawClipped(cut.index, in.y + top + (low - top) * cut.k, 0.0f);
        }
        glDisableVertexAttribArray(rPos_); glDisableVertexAttribArray(rUV_); glDisableVertexAttribArray(rNormal_);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Props::cutAway(bool on, Vector3 from, Vector3 eye, float dt) {
    if (!on && cuts_.empty()) return;
    constexpr float kMargin = 0.4f;
    auto between = [&](const Instance& in) {
        if (in.kind >= (int) kinds_.size() || in.hidden || in.riseGate >= 0) return false;
        const Kind& kind = kinds_[in.kind];
        if (kind.animated || kind.walkOn) return false;
        float s = kind.height / 2.0f * in.scale, c = cosf(in.yaw), n = sinf(in.yaw);
        for (int i = 0; i <= 16; i++) {
            float t = i / 16.0f;
            float x = from.x + (eye.x - from.x) * t, y = from.y + (eye.y - from.y) * t, z = from.z + (eye.z - from.z) * t;
            if (in.y + kind.height * in.scale < y) continue;
            float dx = x - in.x, dz = z - in.z;
            if (kind.building) {
                if (fabsf(dx * c - dz * n) < kind.halfX * s + kMargin && fabsf(dx * n + dz * c) < kind.halfZ * s + kMargin) return true;
            } else {
                float r = kind.solidRadius * in.scale;
                if (r > 0.0f && dx * dx + dz * dz < (r + kMargin) * (r + kMargin)) return true;
            }
        }
        return false;
    };
    std::vector<size_t> want;
    if (on) for (size_t i = 0; i < instances_.size(); i++) if (between(instances_[i])) want.push_back(i);
    auto wanted = [&](size_t i) { return std::find(want.begin(), want.end(), i) != want.end(); };
    for (size_t i : want)
        if (std::none_of(cuts_.begin(), cuts_.end(), [&](const Cut& c) { return c.index == i; })) cuts_.push_back({i, 0.0f});
    for (Cut& c : cuts_) c.k = std::clamp(c.k + (wanted(c.index) ? 5.0f : -3.0f) * dt, 0.0f, 1.0f);
    cuts_.erase(std::remove_if(cuts_.begin(), cuts_.end(), [&](const Cut& c) { return c.k <= 0.0f && !wanted(c.index); }), cuts_.end());
}

void Props::collide(Vector3& pos, float radius, float below) const {
    for (const auto& in : instances_) {
        if (in.kind >= (int) kinds_.size() || in.hidden || in.riseGate >= 0) continue;   // (scaffolding: walk through)
        const Kind& kind = kinds_[in.kind];
        if (in.y + kind.height * in.scale < below) continue;
        if (kind.walkOn) continue;
        if (kind.building) {
            // A box turned by the piece's yaw: into its frame, out of the box, back.
            float s = kind.height / 2.0f * in.scale;
            float hx = kind.halfX * s + radius, hz = kind.halfZ * s + radius;
            float dx = pos.x - in.x, dz = pos.z - in.z;
            if (dx * dx + dz * dz > (hx + hz) * (hx + hz)) continue;
            float c = cosf(in.yaw), n = sinf(in.yaw);
            // Model +x lies along (c, -n) in the world, +z along (n, c) (draw's matrix).
            float lx = dx * c - dz * n, lz = dx * n + dz * c;
            if (fabsf(lx) >= hx || fabsf(lz) >= hz) continue;
            if (hx - fabsf(lx) < hz - fabsf(lz)) lx = lx < 0 ? -hx : hx;
            else lz = lz < 0 ? -hz : hz;
            pos.x = in.x + lx * c + lz * n;
            pos.z = in.z - lx * n + lz * c;
            continue;
        }
        float r = kind.solidRadius * in.scale;
        if (r <= 0) continue;
        float dx = pos.x - in.x, dz = pos.z - in.z, min = r + radius;
        float d2 = dx * dx + dz * dz;
        if (d2 >= min * min) continue;
        float d = sqrtf(d2);
        if (d < 1e-4f) { dx = 1; dz = 0; d = 1; }
        pos.x = in.x + dx / d * min;
        pos.z = in.z + dz / d * min;
    }
}
