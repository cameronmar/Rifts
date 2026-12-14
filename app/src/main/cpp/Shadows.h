#ifndef RIFTS_SHADOWS_H
#define RIFTS_SHADOWS_H

#include <GLES3/gl3.h>
#include <memory>
#include <vector>
#include "Model.h"

// The sun's shadow map. Every frame's casters (characters and their gear,
// NPCs, props near the player) are recorded as they're drawn; at the end of
// the frame they're drawn again, depth only, from the sun into a depth
// texture round the player, and the next frame's lit shaders read it
// (Lighting.h's sunShadow) - one frame behind, which keeps the renderer's
// draw order as it was (its blended edges need the ground drawn first).
//
// GpuSkinner records and draws its own skinned casters (it owns their
// buffers); this records the static ones (Renderer::renderModel) and owns
// the texture, the depth program and the light's matrices.
// The framebuffer the world is drawn into: 0, the window's, on the phone; the PC draws into its own
// (pc_gl_native.cpp: a render scale and MSAA it can change while running) and sets this.
inline GLuint gSceneFramebuffer = 0;

class ShadowMap {
public:
    // 1536 x 16-bit: a third of the memory traffic of 2048 x 24-bit (which
    // cost ~4 ms a frame on the phone just to clear and store), ~3 cm texels.
    static constexpr int kSize = 1536;

    bool init();
    void contextLost();
    bool ready() const { return fbo_ != 0; }

    // Recording on for the frame's main draws (off in passes that aren't the scene).
    void setRecording(bool on) { recording_ = on; }
    bool recording() const { return recording_ && fbo_ != 0; }
    // A static caster. Models drawn from storage that outlives the frame pass
    // persistent = true (only the pointer is kept); temporaries are copied.
    void record(const Model& model, const float* world16, bool persistent);
    // A caster already in GPU buffers (Renderer's mesh cache).
    void recordBuffers(GLuint vbo, GLuint ibo, GLsizei indexCount, const float* world16);

    // The light: an orthographic box `radius` across round `centre`, looking
    // along -dir. Snapped to whole texels so the shadows don't crawl as the
    // player moves.
    void aim(const float centre[3], const float dir[3], float radius, float depth);
    const float* lightViewProj() const { return lightVP_; }
    // world -> shadow-map texture coordinates and depth (0..1), for sampling.
    const float* textureMatrix() const { return texMat_; }
    float texel() const { return 1.0f / kSize; }
    GLuint texture() const { return depthTex_; }

    // Binds the map's framebuffer, clears it and readies depth-only drawing;
    // end() puts the screen back (viewport w x h).
    void begin();
    // The props don't move: their shadows go into a map of their own, drawn
    // again only when the box has to move (the player walked off, the sun
    // turned). needStatic says so; beginStatic draws into that map; begin
    // with fromStatic copies it into the frame's map instead of clearing,
    // and the characters go on top.
    bool needStatic(const float centre[3], const float dir[3]) const;
    void beginStatic();
    void begin(bool fromStatic);
    void forgetStatic() { staticValid_ = false; }
    void end(int screenW, int screenH);
    // Draws the recorded static casters and forgets them.
    void drawStatics();
    // Generic depth program (position only, uMVP): Props draws with it.
    GLuint depthProgram() const { return depthProgram_; }
    GLint depthMVP() const { return uMVP_; }
    GLint depthPosition() const { return aPos_; }
    void clear() { statics_.clear(); }
    size_t staticCount() const { return statics_.size(); }
    size_t staticVerts() const { size_t n = 0; for (const auto& s : statics_) if (s.model) n += s.model->getVertexCount(); return n; }
    // Is a caster standing at (x, z) inside the box (with room for its size)?
    bool inBox(float x, float z, float pad = 4.0f) const {
        float dx = x - centre_[0], dz = z - centre_[2], r = radius_ * 1.42f + pad;
        return dx * dx + dz * dz < r * r;
    }
    const float* centre() const { return centre_; }

private:
    struct Static {
        const Model* model = nullptr;
        std::unique_ptr<Model> own;
        GLuint vbo = 0, ibo = 0;
        GLsizei count = 0;
        float world[16];
    };
    float centre_[3] = {0, 0, 0};
    float radius_ = 20.0f;
    std::vector<Static> statics_;
    bool recording_ = false;
    GLuint fbo_ = 0, depthTex_ = 0, depthProgram_ = 0;
    GLuint staticFbo_ = 0, staticTex_ = 0;
    bool staticValid_ = false;
    float staticDir_[3] = {0, 1, 0};
    GLint uMVP_ = -1, aPos_ = -1;
    float lightVP_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    float texMat_[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
};

#endif //RIFTS_SHADOWS_H
