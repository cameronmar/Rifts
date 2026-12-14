#include "Shadows.h"

#include <cmath>
#include "AndroidOut.h"
#include "Utility.h"

namespace {
    const char* kDepthVertex = R"vertex(#version 300 es
in vec3 inPosition;
uniform mat4 uMVP;
void main() { gl_Position = uMVP * vec4(inPosition, 1.0); }
)vertex";
    const char* kDepthFragment = R"fragment(#version 300 es
precision mediump float;
out vec4 outColor;
void main() { outColor = vec4(1.0); }
)fragment";

    GLuint compile(GLenum type, const char* src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[512];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            aout << "Shadows: shader failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }

    // Column-major a * b.
    void mul(float* out, const float* a, const float* b) {
        float r[16];
        for (int c = 0; c < 4; c++)
            for (int rr = 0; rr < 4; rr++)
                r[c * 4 + rr] = a[0 * 4 + rr] * b[c * 4 + 0] + a[1 * 4 + rr] * b[c * 4 + 1] + a[2 * 4 + rr] * b[c * 4 + 2] + a[3 * 4 + rr] * b[c * 4 + 3];
        for (int i = 0; i < 16; i++) out[i] = r[i];
    }
}

bool ShadowMap::init() {
    GLuint vs = compile(GL_VERTEX_SHADER, kDepthVertex), fs = compile(GL_FRAGMENT_SHADER, kDepthFragment);
    if (!vs || !fs) return false;
    depthProgram_ = glCreateProgram();
    glAttachShader(depthProgram_, vs);
    glAttachShader(depthProgram_, fs);
    glLinkProgram(depthProgram_);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(depthProgram_, GL_LINK_STATUS, &linked);
    if (!linked) { glDeleteProgram(depthProgram_); depthProgram_ = 0; return false; }
    uMVP_ = glGetUniformLocation(depthProgram_, "uMVP");
    aPos_ = glGetAttribLocation(depthProgram_, "inPosition");

    auto target = [](GLuint& tex, GLuint& fbo) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT16, kSize, kSize, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_SHORT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
        glBindTexture(GL_TEXTURE_2D, 0);
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, tex, 0);
        GLenum none = GL_NONE;
        glDrawBuffers(1, &none);
        glReadBuffer(GL_NONE);
        GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        glBindFramebuffer(GL_FRAMEBUFFER, gSceneFramebuffer);
        if (status != GL_FRAMEBUFFER_COMPLETE) {
            aout << "Shadows: framebuffer incomplete " << status << std::endl;
            glDeleteFramebuffers(1, &fbo); fbo = 0;
        }
    };
    target(depthTex_, fbo_);
    target(staticTex_, staticFbo_);
    if (!fbo_) return false;
    // Cleared once so the first frame reads "nothing in shadow".
    begin();
    end(0, 0);
    aout << "Shadows: " << kSize << " depth map ready" << std::endl;
    return true;
}

void ShadowMap::contextLost() {
    fbo_ = depthTex_ = depthProgram_ = staticFbo_ = staticTex_ = 0;
    staticValid_ = false;
    statics_.clear();
}

void ShadowMap::record(const Model& model, const float* world16, bool persistent) {
    if (!recording() || model.getIndexCount() == 0 || model.getVertexCount() == 0) return;
    Static s;
    if (persistent) s.model = &model;
    else { s.own = std::make_unique<Model>(model); s.model = s.own.get(); }
    for (int i = 0; i < 16; i++) s.world[i] = world16[i];
    statics_.push_back(std::move(s));
}

void ShadowMap::recordBuffers(GLuint vbo, GLuint ibo, GLsizei indexCount, const float* world16) {
    if (!recording() || !vbo || !ibo || indexCount == 0) return;
    Static s;
    s.vbo = vbo; s.ibo = ibo; s.count = indexCount;
    for (int i = 0; i < 16; i++) s.world[i] = world16[i];
    statics_.push_back(std::move(s));
}

void ShadowMap::aim(const float centre[3], const float dir[3], float radius, float depth) {
    for (int i = 0; i < 3; i++) centre_[i] = centre[i];
    radius_ = radius;
    {
        float l = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
        for (int i = 0; i < 3; i++) staticDir_[i] = dir[i] / l;
    }
    float l = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    float d[3] = {dir[0] / l, dir[1] / l, dir[2] / l};
    // The light's axes: z back toward the sun, x and y across.
    float up[3] = {0, 1, 0};
    if (fabsf(d[1]) > 0.98f) { up[0] = 0; up[1] = 0; up[2] = 1; }
    float x[3] = {up[1] * d[2] - up[2] * d[1], up[2] * d[0] - up[0] * d[2], up[0] * d[1] - up[1] * d[0]};
    float xl = sqrtf(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
    for (float& v : x) v /= xl;
    float y[3] = {d[1] * x[2] - d[2] * x[1], d[2] * x[0] - d[0] * x[2], d[0] * x[1] - d[1] * x[0]};
    // View: rows are the axes (no translation - the box's bounds carry it).
    float view[16] = {x[0], y[0], d[0], 0,  x[1], y[1], d[1], 0,  x[2], y[2], d[2], 0,  0, 0, 0, 1};
    float cx = x[0] * centre[0] + x[1] * centre[1] + x[2] * centre[2];
    float cy = y[0] * centre[0] + y[1] * centre[1] + y[2] * centre[2];
    float cz = d[0] * centre[0] + d[1] * centre[1] + d[2] * centre[2];
    float step = 2.0f * radius / kSize;
    cx = floorf(cx / step) * step;
    cy = floorf(cy / step) * step;
    // Orthographic: x,y in [c - r, c + r]; z (toward the sun) from cz + depth/2 down to cz - depth/2.
    float l0 = cx - radius, r0 = cx + radius, b0 = cy - radius, t0 = cy + radius;
    float n0 = -(cz + depth * 0.5f), f0 = -(cz - depth * 0.5f);   // view looks down -z
    float proj[16] = {2.0f / (r0 - l0), 0, 0, 0,
                      0, 2.0f / (t0 - b0), 0, 0,
                      0, 0, -2.0f / (f0 - n0), 0,
                      -(r0 + l0) / (r0 - l0), -(t0 + b0) / (t0 - b0), -(f0 + n0) / (f0 - n0), 1};
    mul(lightVP_, proj, view);
    const float bias[16] = {0.5f, 0, 0, 0, 0, 0.5f, 0, 0, 0, 0, 0.5f, 0, 0.5f, 0.5f, 0.5f, 1};
    mul(texMat_, bias, lightVP_);
}

bool ShadowMap::needStatic(const float centre[3], const float dir[3]) const {
    if (!staticValid_ || !staticFbo_) return true;
    float dx = centre[0] - centre_[0], dz = centre[2] - centre_[2];
    float l = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
    float dot = (dir[0] * staticDir_[0] + dir[1] * staticDir_[1] + dir[2] * staticDir_[2]) / l;
    return dx * dx + dz * dz > 4.0f * 4.0f || dot < 0.99995f;
}

void ShadowMap::beginStatic() {
    float l = sqrtf(lightVP_[2] * lightVP_[2] + lightVP_[6] * lightVP_[6] + lightVP_[10] * lightVP_[10]);
    (void) l;
    glBindFramebuffer(GL_FRAMEBUFFER, staticFbo_ ? staticFbo_ : fbo_);
    glViewport(0, 0, kSize, kSize);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.0f);
    staticValid_ = staticFbo_ != 0;
}

void ShadowMap::begin(bool fromStatic) {
    if (!fromStatic || !staticValid_) { begin(); return; }
    glBindFramebuffer(GL_READ_FRAMEBUFFER, staticFbo_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fbo_);
    glDepthMask(GL_TRUE);
    glBlitFramebuffer(0, 0, kSize, kSize, 0, 0, kSize, kSize, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, kSize, kSize);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.0f);
}

void ShadowMap::begin() {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo_);
    glViewport(0, 0, kSize, kSize);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.6f, 3.0f);
}

void ShadowMap::end(int screenW, int screenH) {
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, gSceneFramebuffer);
    if (screenW > 0) glViewport(0, 0, screenW, screenH);
    glEnable(GL_BLEND);
}

void ShadowMap::drawStatics() {
    if (!depthProgram_) { statics_.clear(); return; }
    glUseProgram(depthProgram_);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glEnableVertexAttribArray(aPos_);
    float mvp[16];
    for (const auto& s : statics_) {
        { float dx = s.world[12] - centre_[0], dz = s.world[14] - centre_[2]; if (dx * dx + dz * dz > 21.0f * 21.0f) continue; }   // on screen (the box may lag 4 m)
        mul(mvp, lightVP_, s.world);
        glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp);
        if (s.vbo) {
            glBindBuffer(GL_ARRAY_BUFFER, s.vbo);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, s.ibo);
            glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (const void*) 0);
            glDrawElements(GL_TRIANGLES, s.count, GL_UNSIGNED_INT, nullptr);
            glBindBuffer(GL_ARRAY_BUFFER, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        } else {
            glVertexAttribPointer(aPos_, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), s.model->getVertexData());
            glDrawElements(GL_TRIANGLES, (GLsizei) s.model->getIndexCount(), GL_UNSIGNED_INT, s.model->getIndexData());
        }
    }
    glDisableVertexAttribArray(aPos_);
    statics_.clear();
}
