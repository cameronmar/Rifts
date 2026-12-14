#ifndef RIFTS_PROPS_H
#define RIFTS_PROPS_H

#include <GLES3/gl3.h>
#include <functional>
#include <memory>
#include <string>
#include <vector>
#include <android/asset_manager.h>
#include "Utility.h"
#include "Model.h"

// What stands on the ground: the biomes' props (oaks and bushes in the
// forest, snowy pines on the tundra, dead trees and reeds in the swamp,
// boulders everywhere, sparse scrub on the steppe), scattered from a fixed
// seed by Terrain's biome map and kept out of clearings and settlements;
// and the settlements' buildings (Settlement.h), placed as listed.
//
// Each kind is one static GPU mesh drawn per instance (only those near the
// camera), lit like the terrain. Trunks and boulders are solid circles;
// buildings are solid boxes the size of their footprint.
class Props {
public:
    bool init(AAssetManager* assets);   // with a current GL context
    void contextLost();
    // Lays out the props for a story zone's world (Terrain::setWorld first).
    void setWorld(int zone);
    // Hides the pieces whose goneAfter quest is complete.
    void refreshGates(const std::function<bool(const std::string&)>& questDone);
    // How far up each rising piece (Placed::rising) is built, 0..1, from its id.
    void refreshRise(const std::function<float(const std::string&)>& fraction);
    // Props standing between the camera and its focus are left out, so a
    // tree never hides the player.
    void draw(const float* viewProj, Vector3 cameraFocus, Vector3 cameraEye) const;
    bool hideFarm = false;   // debug timing (--ei gfx 64): the farm pieces off
    float farmRange = 75.0f; // the farm's pieces drawn out to here (the quality preset)
    float mipBias = 0.0f;    // < 0 samples sharper mip levels (the quality preset: higher definition)
    mutable int culled = 0;
    bool noCull = false;     // debug gfx 1048576: no view culling  // props out of view last draw (not drawn)
    bool noCutaway = false;  // the town view: nothing stands between the eye and a player to keep clear
    float rangeScale = 1.0f; // < 1 draws props less far (a crowded fight: Renderer::crowd_)
    // Depth only into the shadow map (Shadows.h): every prop within `range`
    // of centre, with the generic depth program (position attribute, uMVP).
    void drawShadows(const float* lightVP, Vector3 centre, float range, GLuint program, GLint uMVP, GLint aPos) const;
    // Pushes a ground position out of any solid prop it overlaps.
    // below: only things whose top is above this height (the close camera passes over low stakes and walls).
    void collide(Vector3& pos, float radius, float below = -1e9f) const;
    // The close camera backed into props: while `on`, whatever solid stands between `from` (the
    // shoulder) and `eye` is cut down to a low wall (eased in and out) so the camera can stay back.
    void cutAway(bool on, Vector3 from, Vector3 eye, float dt);
    int cutCount() const { return (int) cuts_.size(); }
    size_t instanceCount() const { return instances_.size(); }

private:
    struct Kind {
        GLuint vbo = 0, ibo = 0;
        GLsizei indexCount = 0;
        std::shared_ptr<Model> model;   // CPU copy - keeps its texture alive
        float height = 2.0f;        // metres, before per-instance variation
        float solidRadius = 0.0f;   // trunk/boulder radius at height, 0 = walk-through
        bool building = false;      // solid as a box: halfX, halfZ at height
        bool walkOn = false;        // a building kind you walk onto (a plot's marker, a field, the yard)
        bool animated = false;      // a Regal Beast: solid and casting its shadow here, drawn rigged by the Renderer
        float halfX = 0.5f, halfZ = 0.5f;
        float cullRadius = 2.0f;    // bounding sphere round the model's middle, normalised units (2 = its height)
    };
    struct Instance {
        int kind; float x, y, z, yaw, scale;
        int gate = -1;          // index into gates_: gone once that quest is done (-1 = always there)
        int showGate = -1;      // index into gates_: only there once that quest is done
        bool hidden = false;
        int riseGate = -1;      // index into gates_: a building going up (Placed::rising)
        float rise = 1.0f;      // how much of it stands, 0..1
    };
    void scatter();
    std::vector<Kind> kinds_;
    std::vector<Instance> instances_;
    std::vector<std::string> gates_;
    int zone_ = -1;
    GLuint program_ = 0;
    GLint aPos_ = -1, aUV_ = -1, aNormal_ = -1, uViewProj_ = -1, uModel_ = -1, uTex_ = -1, uMipBias_ = -1, rMipBias_ = -1;
    // Rising pieces: the same shader cut off above a height (its own program, so
    // the discard doesn't cost every other prop the GPU's early depth test).
    GLuint riseProgram_ = 0;
    GLint rPos_ = -1, rUV_ = -1, rNormal_ = -1, rViewProj_ = -1, rModel_ = -1, rTex_ = -1, rClipY_ = -1;
    std::vector<size_t> rising_;   // indices of the rising instances
    struct Cut { size_t index; float k; };   // k: 0 whole .. 1 cut down
    std::vector<Cut> cuts_;
    GLint rEdge_ = -1;
};

#endif //RIFTS_PROPS_H
