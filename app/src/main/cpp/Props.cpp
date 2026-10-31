#include "Props.h"

#include <cmath>
#include <cstdint>
#include <algorithm>
#include "AndroidOut.h"
#include "GLBLoader.h"
#include "Terrain.h"

namespace {
    const char* kVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;
uniform mat4 uViewProj;
uniform mat4 uModel;
out vec2 vUV;
out vec3 vNormal;
void main() {
    vUV = inUV;
    vNormal = mat3(uModel) * inNormal;
    gl_Position = uViewProj * uModel * vec4(inPosition, 1.0);
}
)vertex";

    const char* kFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in vec3 vNormal;
uniform sampler2D uTex;
out vec4 outColor;
void main() {
    vec3 c = texture(uTex, vUV).rgb;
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

    enum KindId { OAK, BUSH, PINE, DEADTREE, BOULDER, REEDS, KIND_COUNT };
    struct KindSpec { const char* file; float height; float solidRadius; };
    // solidRadius is at the base height; it scales with each instance.
    const KindSpec kSpecs[KIND_COUNT] = {
        {"models/game/props/oak.glb", 7.0f, 0.55f},
        {"models/game/props/bush.glb", 1.1f, 0.0f},
        {"models/game/props/pine.glb", 9.0f, 0.4f},
        {"models/game/props/deadtree.glb", 6.0f, 0.4f},
        {"models/game/props/boulder.glb", 1.6f, 0.75f},
        {"models/game/props/reeds.glb", 1.5f, 0.0f},
    };
}

bool Props::init(AAssetManager* assets) {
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
    uModel_ = glGetUniformLocation(program_, "uModel");
    uTex_ = glGetUniformLocation(program_, "uTex");

    // Each kind: normalised to 2 m tall, base at y=0 (GLBLoader), into GPU buffers.
    kinds_.assign(KIND_COUNT, Kind{});
    for (int k = 0; k < KIND_COUNT; k++) {
        Kind& kind = kinds_[k];
        kind.height = kSpecs[k].height;
        kind.solidRadius = kSpecs[k].solidRadius;
        kind.model = GLBLoader::load(assets, kSpecs[k].file, 120, 120, 120, true);
        if (!kind.model || kind.model->getVertexCount() > 65535) {
            aout << "Props: couldn't load " << kSpecs[k].file << std::endl;
            kind.model.reset();
            continue;
        }
        const Model& m = *kind.model;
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

    // Scatter: one candidate per 4 m cell, jittered, kept by biome odds.
    if (instances_.empty()) {
        constexpr float kCell = 4.0f, kReach = 58.0f;
        int cells = (int) (2 * kReach / kCell);
        for (int j = 0; j < cells; j++) {
            for (int i = 0; i < cells; i++) {
                float x = -kReach + (i + rnd01(i, j, 1)) * kCell, z = -kReach + (j + rnd01(i, j, 2)) * kCell;
                if (Terrain::clearing(x, z) > 0.05f) continue;
                float h = Terrain::height(x, z);
                if (h > 9.0f) continue;   // bare mountainsides above
                float slope = fabsf(Terrain::height(x + 0.5f, z) - Terrain::height(x - 0.5f, z)) +
                              fabsf(Terrain::height(x, z + 0.5f) - Terrain::height(x, z - 0.5f));
                if (slope > 0.9f) continue;
                Terrain::Biome b = Terrain::biome(x, z);
                // Odds per kind, weighted by how much of each biome is here.
                float odds[KIND_COUNT] = {};
                odds[OAK] = 0.11f * b.forest;
                odds[BUSH] = 0.14f * b.forest + 0.05f * b.swamp;
                odds[PINE] = 0.24f * b.tundra + 0.03f * b.forest;
                odds[DEADTREE] = 0.12f * b.swamp;
                odds[BOULDER] = 0.05f * b.forest + 0.09f * b.tundra + 0.03f * b.swamp;
                odds[REEDS] = h < 0.0f ? 0.35f * b.swamp : 0.0f;   // at the pools
                float r = rnd01(i, j, 3), acc = 0;
                for (int k = 0; k < KIND_COUNT; k++) {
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
        aout << "Props: " << instances_.size() << " scattered" << std::endl;
    }
    return true;
}

void Props::contextLost() {
    program_ = 0;
    for (auto& k : kinds_) { k.vbo = k.ibo = 0; }
    kinds_.clear();   // models' textures belonged to the old context too
}

void Props::draw(const float* viewProj, Vector3 focus, Vector3 eye) const {
    if (!program_ || kinds_.empty()) return;
    glUseProgram(program_);
    glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(uTex_, 0);
    glEnableVertexAttribArray(aPos_); glEnableVertexAttribArray(aUV_); glEnableVertexAttribArray(aNormal_);
    constexpr float kDrawRange = 42.0f;   // further than the camera shows
    for (int k = 0; k < (int) kinds_.size(); k++) {
        const Kind& kind = kinds_[k];
        if (!kind.model || !kind.vbo) continue;
        glBindTexture(GL_TEXTURE_2D, kind.model->getTexture().getTextureID());
        glBindBuffer(GL_ARRAY_BUFFER, kind.vbo);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, kind.ibo);
        const GLsizei stride = sizeof(Vertex);
        glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
        glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) sizeof(Vector3));
        glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (sizeof(Vector3) + sizeof(Vector2)));
        for (const auto& in : instances_) {
            if (in.kind != k) continue;
            float dx = in.x - focus.x, dz = in.z - focus.z;
            if (dx * dx + dz * dz > kDrawRange * kDrawRange) continue;
            // Cutaway: tall props near the ground line from the focus back
            // towards the camera would cover the player.
            if (kind.height > 2.0f) {
                float sx = eye.x - focus.x, sz = eye.z - focus.z, sl2 = sx * sx + sz * sz;
                float t = sl2 > 1e-4f ? (dx * sx + dz * sz) / sl2 : 0.0f;
                if (t > -0.15f && t < 1.2f) {
                    float px = dx - sx * t, pz = dz - sz * t;
                    float clear = 2.2f + 0.25f * kind.height * in.scale;   // roughly the canopy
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
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Props::collide(Vector3& pos, float radius) const {
    for (const auto& in : instances_) {
        if (in.kind >= (int) kinds_.size()) continue;
        float r = kinds_[in.kind].solidRadius * in.scale;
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
