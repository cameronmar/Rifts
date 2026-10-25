#ifndef RIFTS_GPUSKINNING_H
#define RIFTS_GPUSKINNING_H

#include <GLES3/gl3.h>
#include <string>
#include <unordered_map>
#include <vector>
#include "Model.h"

class SkeletalModel;

// Skins characters in the vertex shader instead of on the CPU: each
// SkeletalModel's bind-pose mesh (with joint indices/weights) is uploaded to
// GPU buffers once, and a frame only sends its joints' skin matrices
// (~24 x 4x4). CPU skinning was ~10ms of the 16.6ms frame and grew with every
// vertex; this is near-free. Characters whose vertices are moved on the CPU
// after skinning (the cloth sim) keep using SkeletalModel::skinRaw().
class GpuSkinner {
public:
    // Joints a skeleton may have to use this path (uniform space: 48 mat4 =
    // 192 of the 256 vec4 uniforms GLES 3.0 guarantees).
    static constexpr int kMaxJoints = 48;

    // Compiles the skinned program with the shared fragment shader. Must run
    // on the GL thread with a current context; false if it failed to build.
    bool init(const char *fragmentSource);

    // Forgets every GL object without deleting it - call when the GL context
    // was destroyed (its objects died with it) before creating new ones.
    void contextLost();

    // Draws skel posed by skinMatrices16 (from SkeletalModel::poseSkinMatrices).
    // mvp is the full model-view-projection for the draw; normOrigin/
    // normScale map raw skinned space to the normalized model space the
    // CPU path produces, so both paths line up exactly. False if this
    // skeleton can't use the GPU path (too many joints / not initialized).
    bool draw(const SkeletalModel &skel, const std::vector<float> &skinMatrices16, const float *mvp,
              Vector3 normOrigin, float normScale, Vector4 tint, float emissive = 0.0f);

private:
    struct Mesh {
        GLuint vbo = 0, ibo = 0;
        GLsizei indexCount = 0;
    };
    const Mesh *meshFor(const SkeletalModel &skel);

    GLuint program_ = 0;
    GLint aPosition_ = -1, aUV_ = -1, aNormal_ = -1, aJoints_ = -1, aWeights_ = -1;
    GLint uMVP_ = -1, uBones_ = -1, uNormOrigin_ = -1, uNormScale_ = -1, uTint_ = -1, uEmissive_ = -1;
    std::unordered_map<const SkeletalModel *, Mesh> meshes_;
};

#endif //RIFTS_GPUSKINNING_H
