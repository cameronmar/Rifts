#include "GpuSkinning.h"

#include <cstddef>
#include "AndroidOut.h"
#include "SkeletalModel.h"

namespace {
    // Linear blend skinning; positions stay in raw skinned space until the
    // same normalization the CPU path applies ((p - origin) * scale).
    // Normals stay in model space like the static shader's (the lighting
    // there is in model space too).
    const char *kSkinnedVertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;
in vec4 inJoints;
in vec4 inWeights;

out vec2 fragUV;
out vec3 fragNormal;

uniform mat4 uMVP;
uniform mat4 uBones[48];
uniform vec3 uNormOrigin;
uniform float uNormScale;

void main() {
    mat4 skin = uBones[int(inJoints.x)] * inWeights.x
              + uBones[int(inJoints.y)] * inWeights.y
              + uBones[int(inJoints.z)] * inWeights.z
              + uBones[int(inJoints.w)] * inWeights.w;
    vec3 p = (skin * vec4(inPosition, 1.0)).xyz;
    fragNormal = mat3(skin) * inNormal;
    fragUV = inUV;
    gl_Position = uMVP * vec4((p - uNormOrigin) * uNormScale, 1.0);
}
)vertex";

    struct GpuVertex {
        float position[3];
        float uv[2];
        float normal[3];
        uint8_t joints[4];
        float weights[4];
    };

    GLuint compile(GLenum type, const char *src) {
        GLuint s = glCreateShader(type);
        glShaderSource(s, 1, &src, nullptr);
        glCompileShader(s);
        GLint ok = 0;
        glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
        if (!ok) {
            char log[1024];
            glGetShaderInfoLog(s, sizeof(log), nullptr, log);
            aout << "GpuSkinner: shader compile failed: " << log << std::endl;
            glDeleteShader(s);
            return 0;
        }
        return s;
    }
}

bool GpuSkinner::init(const char *fragmentSource) {
    GLuint vs = compile(GL_VERTEX_SHADER, kSkinnedVertex);
    GLuint fs = compile(GL_FRAGMENT_SHADER, fragmentSource);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    GLuint p = glCreateProgram();
    glAttachShader(p, vs);
    glAttachShader(p, fs);
    glLinkProgram(p);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[1024];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        aout << "GpuSkinner: link failed: " << log << std::endl;
        glDeleteProgram(p);
        return false;
    }
    program_ = p;
    aPosition_ = glGetAttribLocation(p, "inPosition");
    aUV_ = glGetAttribLocation(p, "inUV");
    aNormal_ = glGetAttribLocation(p, "inNormal");
    aJoints_ = glGetAttribLocation(p, "inJoints");
    aWeights_ = glGetAttribLocation(p, "inWeights");
    uMVP_ = glGetUniformLocation(p, "uMVP");
    uBones_ = glGetUniformLocation(p, "uBones");
    uNormOrigin_ = glGetUniformLocation(p, "uNormOrigin");
    uNormScale_ = glGetUniformLocation(p, "uNormScale");
    uTint_ = glGetUniformLocation(p, "uTintColor");
    uEmissive_ = glGetUniformLocation(p, "uEmissive");
    aout << "GpuSkinner ready" << std::endl;
    return true;
}

void GpuSkinner::contextLost() {
    program_ = 0;
    meshes_.clear();
}

GpuSkinner::Mesh &GpuSkinner::meshFor(const SkeletalModel &skel) {
    auto it = meshes_.find(&skel);
    if (it != meshes_.end()) return it->second;

    const auto &src = skel.vertices();
    std::vector<GpuVertex> verts(src.size());
    for (size_t i = 0; i < src.size(); i++) {
        const auto &s = src[i];
        GpuVertex &d = verts[i];
        d.position[0] = s.position.x; d.position[1] = s.position.y; d.position[2] = s.position.z;
        d.uv[0] = s.uv.x; d.uv[1] = s.uv.y;
        d.normal[0] = s.normal.x; d.normal[1] = s.normal.y; d.normal[2] = s.normal.z;
        for (int c = 0; c < 4; c++) {
            // An out-of-range joint would read past uBones: give its weight to nothing.
            bool valid = s.jointIndices[c] < skel.jointCount();
            d.joints[c] = valid ? s.jointIndices[c] : 0;
            d.weights[c] = valid ? s.jointWeights[c] : 0.0f;
        }
    }
    Mesh m;
    glGenBuffers(1, &m.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(GpuVertex), verts.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return meshes_[&skel] = m;
}

const GpuSkinner::Indices &GpuSkinner::indicesFor(const SkeletalModel &skel, Mesh &mesh, uint32_t hideMask) {
    auto it = mesh.byMask.find(hideMask);
    if (it != mesh.byMask.end()) return it->second;
    // Built once per combination of worn gear (equipment changes are rare).
    const auto &all = *skel.sharedIndices();
    const auto &src = skel.vertices();
    std::vector<Index> kept;
    kept.reserve(all.size());
    for (size_t t = 0; t + 2 < all.size(); t += 3) {
        bool hidden = hideMask != 0;
        for (int k = 0; k < 3 && hidden; k++) {
            Index v = all[t + k];
            hidden = v < src.size() && (src[v].coverMask & hideMask) != 0;
        }
        if (!hidden) kept.insert(kept.end(), {all[t], all[t + 1], all[t + 2]});
    }
    Indices out;
    glGenBuffers(1, &out.ibo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, out.ibo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, kept.size() * sizeof(Index), kept.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    out.count = (GLsizei) kept.size();
    return mesh.byMask[hideMask] = out;
}

bool GpuSkinner::draw(const SkeletalModel &skel, const std::vector<float> &skinMatrices16, const float *mvp,
                      Vector3 normOrigin, float normScale, Vector4 tint, float emissive, uint32_t hideMask) {
    size_t joints = skel.jointCount();
    if (!program_ || joints == 0 || joints > (size_t) kMaxJoints || skinMatrices16.size() < joints * 16 || !skel.texture())
        return false;
    Mesh &m = meshFor(skel);
    const Indices &idx = indicesFor(skel, m, hideMask);

    glUseProgram(program_);
    glUniformMatrix4fv(uMVP_, 1, GL_FALSE, mvp);
    glUniformMatrix4fv(uBones_, (GLsizei) joints, GL_FALSE, skinMatrices16.data());
    glUniform3f(uNormOrigin_, normOrigin.x, normOrigin.y, normOrigin.z);
    glUniform1f(uNormScale_, normScale);
    glUniform4f(uTint_, tint.r, tint.g, tint.b, tint.a);
    if (uEmissive_ != -1) glUniform1f(uEmissive_, emissive);

    glBindBuffer(GL_ARRAY_BUFFER, m.vbo);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, idx.ibo);
    const GLsizei stride = sizeof(GpuVertex);
    glVertexAttribPointer(aPosition_, 3, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, position));
    glVertexAttribPointer(aUV_, 2, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, uv));
    glVertexAttribPointer(aNormal_, 3, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, normal));
    glVertexAttribPointer(aJoints_, 4, GL_UNSIGNED_BYTE, GL_FALSE, stride, (void *) offsetof(GpuVertex, joints));
    glVertexAttribPointer(aWeights_, 4, GL_FLOAT, GL_FALSE, stride, (void *) offsetof(GpuVertex, weights));
    GLint attribs[] = {aPosition_, aUV_, aNormal_, aJoints_, aWeights_};
    for (GLint a : attribs) glEnableVertexAttribArray(a);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, skel.texture()->getTextureID());
    glDrawElements(GL_TRIANGLES, idx.count, GL_UNSIGNED_INT, nullptr);

    for (GLint a : attribs) glDisableVertexAttribArray(a);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    return true;
}
