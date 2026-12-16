#include "Wheat.h"
#include "Lighting.h"
#include "AndroidOut.h"
#include <algorithm>
#include <cmath>
#include <map>
#include <string>

namespace {
    const char* kVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in float inSeed;
uniform highp mat4 uViewProj;
uniform float uTime;
out vec2 vUV;
out vec3 vNormal;
void main() {
    vUV = inUV;
    // The heads move most: the sway grows up the stalk. Long slow gusts roll across
    // the field, each clump with a little flutter of its own.
    float top = 1.0 - inUV.y;
    float w = top * top;
    float gust = sin(uTime * 0.9 + inPosition.x * 0.19 + inPosition.z * 0.11) * 0.6
               + sin(uTime * 2.1 + inSeed * 6.283) * 0.25;
    vec3 p = inPosition;
    p.x += w * 0.14 * gust;
    p.z += w * 0.07 * gust;
    p.y -= w * 0.03 * abs(gust);
    // Facing up and a little toward the light: cards lit like the field, not as flat walls.
    vNormal = normalize(vec3(0.15 * gust, 1.0, 0.25));
    gl_Position = uViewProj * vec4(p, 1.0);
    passWorld(vNormal);
}
)vertex";

    const char* kFragment = R"fragment(#version 300 es
precision mediump float;
in vec2 vUV;
in vec3 vNormal;
uniform sampler2D uTex;
out vec4 outColor;
void main() {
    vec4 t = texture(uTex, vUV);
    if (t.a < 0.45) discard;
    vec3 n = normalize(vNormal);
    float wrap = sunWrap(n, 0.6);
    vec3 lighting = ambientOf(n) + uSunCol * wrap * sunShadow(n) + pointsAt(n);
    // Darker down in the stalks, where the light doesn't reach.
    float depth = mix(0.55, 1.0, 1.0 - vUV.y);
    // Ripe gold even under the blue moon: warmed against the night's tint.
    outColor = vec4(finish(t.rgb * vec3(1.12, 0.98, 0.72) * lighting * depth, 1.0), 1.0);
}
)fragment";

    GLuint stage(GLenum type, const std::string& src) {
        GLuint s = glCreateShader(type);
        const char* c = src.c_str();
        glShaderSource(s, 1, &c, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            aout << "Wheat: shader failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }
    uint32_t hash(int a, int b, int c) {
        uint32_t h = (uint32_t) a * 374761393u + (uint32_t) b * 668265263u + (uint32_t) c * 2246822519u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return h ^ (h >> 16);
    }
    float rnd(int a, int b, int c) { return (hash(a, b, c) & 0xffffff) / 16777215.0f; }

    // The stalk card: a dozen stalks, each a thin gold line up to a bearded ear.
    std::vector<uint8_t> stalkTexture(int W, int H) {
        std::vector<uint8_t> px(W * H * 4, 0);
        auto put = [&](int x, int y, float r, float g, float b) {
            if (x < 0 || x >= W || y < 0 || y >= H) return;
            uint8_t* p = &px[(y * W + x) * 4];
            auto c8 = [](float v) { return (uint8_t) (std::min(1.0f, std::max(0.0f, v)) * 255.0f); };   // (no wrap past 255)
            p[0] = c8(r); p[1] = c8(g); p[2] = c8(b); p[3] = 255;
        };
        for (int s = 0; s < 12; s++) {
            float x0 = 3.0f + (W - 6.0f) * (s + rnd(s, 1, 9) * 0.8f) / 12.0f;
            float lean = (rnd(s, 2, 9) - 0.5f) * 8.0f;
            int topY = (int) (H * (0.04f + 0.16f * rnd(s, 3, 9)));
            float tone = 0.85f + 0.3f * rnd(s, 4, 9);
            for (int y = topY; y < H; y++) {
                float k = (float) (y - topY) / (H - topY);
                int x = (int) (x0 + lean * (1.0f - k));
                // The stalk: greener low down, straw gold up top.
                put(x, y, (0.62f + 0.2f * (1 - k)) * tone, (0.50f + 0.1f * (1 - k)) * tone, 0.22f * tone);
            }
            // The ear: plump grains in two rows, and the awns above.
            int earLen = H / 6;
            for (int y = topY; y < topY + earLen; y++) {
                int x = (int) (x0 + lean);
                float k = (float) (y - topY) / earLen;
                int half = k < 0.2f || k > 0.85f ? 0 : 1;
                for (int dx = -half; dx <= half; dx++) put(x + dx, y, 0.80f * tone, 0.64f * tone, 0.32f * tone);
            }
            for (int a = 0; a < 6; a++) put((int) (x0 + lean) + (a % 2 ? 2 : -2), topY - 1 - a, 0.85f * tone, 0.70f * tone, 0.35f * tone);
        }
        return px;
    }
}

bool WheatField::init() {
    // (After a lost context the old names are gone with it: start clean.)
    program_ = vbo_ = ibo_ = tex_ = 0;
    chunks_.clear();
    built_ = false;
    std::string vsrc = Lighting::withVertex(kVertex), fsrc = Lighting::withFragment(kFragment);
    GLuint vs = stage(GL_VERTEX_SHADER, vsrc), fs = stage(GL_FRAGMENT_SHADER, fsrc);
    if (!vs || !fs) return false;
    program_ = glCreateProgram();
    glAttachShader(program_, vs);
    glAttachShader(program_, fs);
    glLinkProgram(program_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    aPos_ = glGetAttribLocation(program_, "inPosition");
    aUV_ = glGetAttribLocation(program_, "inUV");
    aSeed_ = glGetAttribLocation(program_, "inSeed");
    uViewProj_ = glGetUniformLocation(program_, "uViewProj");
    uTime_ = glGetUniformLocation(program_, "uTime");
    uTex_ = glGetUniformLocation(program_, "uTex");
    const int W = 64, H = 128;
    std::vector<uint8_t> px = stalkTexture(W, H);
    glGenTextures(1, &tex_);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLint linked = 0;
    glGetProgramiv(program_, GL_LINK_STATUS, &linked);
    aout << "Wheat: program " << program_ << " linked " << linked << " tex " << tex_ << " err " << glGetError()
         << " attribs " << aPos_ << "," << aUV_ << "," << aSeed_ << " uTex " << uTex_ << std::endl;
    return true;
}

void WheatField::release() {
    if (program_) glDeleteProgram(program_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    if (tex_) glDeleteTextures(1, &tex_);
    program_ = vbo_ = ibo_ = tex_ = 0;
    chunks_.clear();
    built_ = false;
}

void WheatField::build(float x0, float x1, float z0, float z1, const std::function<bool(float, float)>& grows,
                       const std::function<float(float, float)>& groundY, float density) {
    struct V { float x, y, z, u, v, seed; };
    std::map<std::pair<int, int>, std::pair<std::vector<V>, std::vector<GLuint>>> byChunk;
    const float cell = 1.0f / sqrtf(density);
    int ni = (int) ((x1 - x0) / cell), nj = (int) ((z1 - z0) / cell);
    clumps_ = 0;
    for (int j = 0; j < nj; j++)
        for (int i = 0; i < ni; i++) {
            float x = x0 + (i + rnd(i, j, 1)) * cell, z = z0 + (j + rnd(i, j, 2)) * cell;
            if (!grows(x, z)) continue;
            float y = groundY(x, z);
            float h = 0.85f + 0.25f * rnd(i, j, 3), half = 0.30f + 0.08f * rnd(i, j, 4);
            float yaw = rnd(i, j, 5) * 3.14159f, seed = rnd(i, j, 6);
            auto& c = byChunk[{(int) floorf(x / 8.0f), (int) floorf(z / 8.0f)}];
            for (int q = 0; q < 3; q++) {
                float a = yaw + q * 1.0472f, dx = cosf(a) * half, dz = sinf(a) * half;
                GLuint b = (GLuint) c.first.size();
                c.first.push_back({x - dx, y - 0.05f, z - dz, 0, 1, seed});
                c.first.push_back({x + dx, y - 0.05f, z + dz, 1, 1, seed});
                c.first.push_back({x + dx, y + h, z + dz, 1, 0, seed});
                c.first.push_back({x - dx, y + h, z - dz, 0, 0, seed});
                c.second.insert(c.second.end(), {b, b + 1, b + 2, b, b + 2, b + 3});
            }
            clumps_++;
        }
    std::vector<V> verts;
    std::vector<GLuint> idx;
    chunks_.clear();
    for (auto& [key, c] : byChunk) {
        GLuint base = (GLuint) verts.size();
        Chunk ch{(key.first + 0.5f) * 8.0f, (key.second + 0.5f) * 8.0f, (GLsizei) idx.size(), (GLsizei) c.second.size(), 0, 0};
        float lo = 1e9f, hi = -1e9f;
        for (const V& v : c.first) { lo = std::min(lo, v.y); hi = std::max(hi, v.y); }
        ch.cy = (lo + hi) * 0.5f; ch.r = 6.6f + (hi - lo) * 0.5f;   // (half an 8 m square's diagonal, the clumps at its edge and their sway)
        verts.insert(verts.end(), c.first.begin(), c.first.end());
        for (GLuint k : c.second) idx.push_back(base + k);
        chunks_.push_back(ch);
    }
    if (!vbo_) glGenBuffers(1, &vbo_);
    if (!ibo_) glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(V), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, idx.size() * sizeof(GLuint), idx.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    built_ = true;
    aout << "Wheat: " << clumps_ << " clumps, " << verts.size() << " vertices in " << chunks_.size() << " chunks" << std::endl;
}

void WheatField::draw(const float* viewProj, float focusX, float focusZ, float timeSeconds, float range) const {
    if (!program_ || !built_ || chunks_.empty()) return;
    glUseProgram(program_);
    Lighting::apply(program_);
    glUniformMatrix4fv(uViewProj_, 1, GL_FALSE, viewProj);
    glUniform1f(uTime_, timeSeconds);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex_);
    glUniform1i(uTex_, 0);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    const GLsizei stride = 6 * sizeof(float);
    glEnableVertexAttribArray(aPos_);
    glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, stride, (const void*) 0);
    if (aUV_ >= 0) { glEnableVertexAttribArray(aUV_); glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (3 * sizeof(float))); }
    if (aSeed_ >= 0) { glEnableVertexAttribArray(aSeed_); glVertexAttribPointer(aSeed_, 1, GL_FLOAT, GL_FALSE, stride, (const void*) (5 * sizeof(float))); }
    GLboolean cull = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    float planes[6][4];   // the view's, as Props::draw
    for (int i = 0; i < 6; i++) {
        for (int c = 0; c < 4; c++) planes[i][c] = viewProj[c * 4 + 3] + (i & 1 ? -1.0f : 1.0f) * viewProj[c * 4 + i / 2];
        float l = sqrtf(planes[i][0] * planes[i][0] + planes[i][1] * planes[i][1] + planes[i][2] * planes[i][2]);
        if (l > 1e-6f) for (float& v : planes[i]) v /= l;
    }
    for (const auto& c : chunks_) {
        float dx = c.cx - focusX, dz = c.cz - focusZ;
        if (dx * dx + dz * dz > (range + 6.0f) * (range + 6.0f)) continue;
        bool out = false;
        for (const auto& p : planes) out = out || p[0] * c.cx + p[1] * c.cy + p[2] * c.cz + p[3] < -c.r;
        if (out && !noCull) { skipped++; continue; }
        glDrawElements(GL_TRIANGLES, c.count, GL_UNSIGNED_INT, (const void*) (c.first * sizeof(GLuint)));
    }
    if (cull) glEnable(GL_CULL_FACE);
    glDisableVertexAttribArray(aPos_);
    if (aUV_ >= 0) glDisableVertexAttribArray(aUV_);
    if (aSeed_ >= 0) glDisableVertexAttribArray(aSeed_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
}
