#ifndef ANDROIDGLINVESTIGATIONS_SHADER_H
#define ANDROIDGLINVESTIGATIONS_SHADER_H

#include <string>
#include <GLES3/gl3.h>

class Model;

class Shader {
public:
    static Shader *loadShader(
            const std::string &vertexSource,
            const std::string &fragmentSource,
            const std::string &positionAttributeName,
            const std::string &uvAttributeName,
            const std::string &normalAttributeName,
            const std::string &projectionMatrixUniformName);

    inline ~Shader() {
        if (program_) {
            glDeleteProgram(program_);
            program_ = 0;
        }
    }

    void activate() const;
    GLuint program() const { return program_; }
    void deactivate() const;
    void drawModel(const Model &model) const;
    // The same from GPU buffers (vbo of Vertex, ibo of 32-bit indices).
    void drawBuffers(GLuint vbo, GLuint ibo, GLsizei indexCount, GLuint texture) const;
    void setProjectionMatrix(float *projectionMatrix) const;
    // RGB multiplies the sampled texture color (so {1,1,1} is a no-op);
    // alpha multiplies the texture's alpha. Values above 1.0 on a channel
    // are intentional - they blow that channel out toward white/full once
    // clamped at the framebuffer, which is what gives a hit-flash its
    // "flash to white" look without a separate blend pass.
    void setTintColor(float r, float g, float b, float a) const;
    // 1 = unlit glow (ignores the light direction, for effects), 0 = normal.
    void setEmissive(float emissive) const;
    // The model's rotation (column-major 3x3) for lighting. setProjectionMatrix
    // resets it to none, so draws that don't set it never inherit another's.
    void setNormalMatrix(const float *m3) const;

private:
    static GLuint loadShader(GLenum shaderType, const std::string &shaderSource);

    constexpr Shader(
            GLuint program,
            GLint position,
            GLint uv,
            GLint normal,
            GLint projectionMatrix,
            GLint tintColor,
            GLint emissive,
            GLint normalMat)
            : program_(program),
              position_(position),
              uv_(uv),
              normal_(normal),
              projectionMatrix_(projectionMatrix),
              tintColor_(tintColor),
              emissive_(emissive),
              normalMat_(normalMat) {}

    GLuint program_;
    GLint position_;
    GLint uv_;
    GLint normal_;
    GLint projectionMatrix_;
    GLint tintColor_;
    GLint emissive_;
    GLint normalMat_;
};

#endif //ANDROIDGLINVESTIGATIONS_SHADER_H
