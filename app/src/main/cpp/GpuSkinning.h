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
    inline static bool noCull = false;          // debug gfx 1048576: figures out of view drawn too
    inline static int skipped = 0;              // ...and how many draws were skipped (the PERF line)
    inline static bool debugNoNormal = false;   // debug gfx 131072: normal maps off (timing)
    // Joints a skeleton may have to use this path (uniform space: 48 mat4 =
    // 192 of the 256 vec4 uniforms GLES 3.0 guarantees).
    static constexpr int kMaxJoints = 48;

    // Compiles the skinned program. Must run on the GL thread with a current
    // context; false if it failed to build.
    bool init();

    // Forgets every GL object without deleting it - call when the GL context
    // was destroyed (its objects died with it) before creating new ones.
    void contextLost();
    // Frees skel's buffers (before skel itself goes - they're keyed by its address).
    void release(const SkeletalModel &skel);

    // Draws skel posed by skinMatrices16 (from SkeletalModel::poseSkinMatrices).
    // mvp is the full model-view-projection for the draw; normOrigin/
    // normScale map raw skinned space to the normalized model space the
    // CPU path produces, so both paths line up exactly. hideMask: triangles
    // whose three vertices are all covered (SkinnedVertexSource::coverMask)
    // by a worn gear piece in this mask are skipped. False if this skeleton
    // can't use the GPU path (too many joints / not initialized).
    // Repaints regions of the texture (character-creation colours): the
    // region map's r/g/b mark skin/hair/eyes; colors[k].rgb is the region's
    // new colour and .a the mean luminance of its texels in the texture.
    struct Recolor {
        GLuint regionMap = 0;
        Vector4 colors[3];
        // Tattoos (a body type's <name>_tattoo.png, tools/warden/tattoo_bake.py): one design per channel,
        // tattooPick the chosen one's channel (all 0: none). Drawn only with a regionMap.
        GLuint tattooMap = 0;
        Vector3 tattooPick = {0, 0, 0};
        // The Proctor's plates (proctor_plates.png in tattooMap, a plate per channel, tools/warden/plate_mask.py):
        // the fallen ones (1 in their channel) are painted in his coat's colour.
        Vector4 plateGone = {0, 0, 0, 0};
        Vector3 plateColor = {0.17f, 0.19f, 0.24f};
    };

    // The rotation (column-major 3x3) of the model matrix in the following
    // draws, for lighting; gear drawn after its body shares the body's.
    void setNormalMatrix(const float *m3) { std::copy(m3, m3 + 9, normalMat_); }
    // The camera's forward direction (world space, normalized), for the rim light.
    void setViewDir(Vector3 d) { viewDir_ = d; }
    // A coloured edge where the figure turns away from the camera ({0,0,0}: none), on the figures drawn next.
    void setRim(Vector3 c) { rim_ = c; }
    // Portrait light for close-ups (the character creator): amount 0..1 blends
    // it over the world light; key and fill are unit world-space directions
    // towards the lights.
    void setHeroLight(float amount, Vector3 key, Vector3 fill) { hero_ = amount; keyDir_ = key; fillDir_ = fill; }
    // Skin grain in close-ups: 1 for the head (its UVs are face-sized), 0 for everything else.
    void setGrain(float g) { grain_ = g; }
    // Fades the next draws in from modelled height y over w (0: off), through alpha to coverage.
    void setFade(float y, float w) { fadeY_ = y; fadeW_ = w; }
    // Material maps (SkeletalModel::ormTexture) on or off: off draws every model the older way (A/B, debug gfx 2048).
    void setMaterialMaps(bool on) { ormOn_ = on; }

    bool draw(const SkeletalModel &skel, const std::vector<float> &skinMatrices16, const float *mvp,
              Vector3 normOrigin, float normScale, Vector4 tint, float emissive = 0.0f, uint32_t hideMask = 0,
              const Recolor *recolor = nullptr);

    // Shadow casters (Shadows.h): while recording, each draw is kept (its
    // pose copied); drawShadows draws them again depth-only from the light
    // (lightVP) - their model matrices come back out of their mvp through
    // the camera's inverse view-projection - and forgets them.
    void setRecording(bool on) { recording_ = on; }
    void drawShadows(const float *lightVP, const float *invCameraVP, const float *centre, float reach);
    void clearShadows() { casts_ = 0; }
    // A lighter mesh drawn in full's place into the shadow map only (made by make_lod.py --shadow: same
    // bones, same raw space, no texture). Ignored unless the joint counts match.
    void setShadowStandIn(const SkeletalModel &full, const SkeletalModel *standIn);
    size_t shadowCasts() const { return casts_; }

private:
    struct Indices {
        GLuint ibo = 0;
        GLsizei count = 0;
    };
    struct Mesh {
        GLuint vbo = 0;
        std::unordered_map<uint32_t, Indices> byMask; // 0 = every triangle
    };
    Mesh &meshFor(const SkeletalModel &skel);
    const Indices &indicesFor(const SkeletalModel &skel, Mesh &mesh, uint32_t hideMask);

    struct Cast {
        const SkeletalModel *skel = nullptr;
        std::vector<float> bones;
        float mvp[16];
        Vector3 origin;
        float scale = 1.0f;
        uint32_t mask = 0;
    };
    std::vector<Cast> castPool_;
    std::unordered_map<const SkeletalModel *, const SkeletalModel *> shadowStandIns_;
    size_t casts_ = 0;
    bool recording_ = false;
    GLuint depthProgram_ = 0;
    GLint dPos_ = -1, dJoints_ = -1, dWeights_ = -1, dMVP_ = -1, dBones_ = -1, dOrigin_ = -1, dScale_ = -1;

    GLuint program_ = 0;
    GLint aPosition_ = -1, aUV_ = -1, aNormal_ = -1, aTangent_ = -1, aJoints_ = -1, aWeights_ = -1;
    GLint uNormalMat_ = -1;
    float normalMat_[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};
    GLint uViewDir_ = -1, uRim_ = -1;
    Vector3 rim_ = {0, 0, 0};
    GLint uHero_ = -1, uKeyDir_ = -1, uFillDir_ = -1, uGrain_ = -1, uFadeY_ = -1, uFadeW_ = -1;
    Vector3 viewDir_ = {0, -0.5f, -0.85f};
    float hero_ = 0.0f;
    float grain_ = 0.0f;
    float fadeY_ = 0.0f, fadeW_ = 0.0f;
    Vector3 keyDir_ = {-0.45f, 0.55f, 0.70f};
    Vector3 fillDir_ = {0.8f, 0.1f, 0.6f};
    GLint uMVP_ = -1, uBones_ = -1, uNormOrigin_ = -1, uNormScale_ = -1, uTint_ = -1, uEmissive_ = -1;
    GLint uNormalStrength_ = -1, uRecolor_ = -1, uOrm_ = -1, uOrmAO_ = -1;
    bool ormOn_ = true;
    GLint uRegionColors_[3] = {-1, -1, -1};
    GLint uTattooPick_ = -1, uPlateGone_ = -1, uPlateColor_ = -1;
    // The bones last sent to program_: a body's gear and head are drawn with
    // its pose straight after it, so they skip sending the same matrices again.
    std::vector<float> lastBones_;
    std::unordered_map<const SkeletalModel *, Mesh> meshes_;
};

#endif //RIFTS_GPUSKINNING_H
