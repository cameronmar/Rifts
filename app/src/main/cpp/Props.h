#ifndef RIFTS_PROPS_H
#define RIFTS_PROPS_H

#include <GLES3/gl3.h>
#include <memory>
#include <vector>
#include <android/asset_manager.h>
#include "Utility.h"
#include "Model.h"

// The biomes' props: oaks and bushes in the forest, snowy pines on the
// tundra, dead trees and reeds in the swamp, boulders everywhere - scattered
// once from a fixed seed by Terrain's biome map, kept out of the clearings
// where fights happen and off the steep mountainsides.
//
// Each kind is one static GPU mesh drawn per instance (only those near the
// camera), lit like the terrain. Trunks and boulders are solid to the player.
class Props {
public:
    bool init(AAssetManager* assets);   // with a current GL context
    void contextLost();
    // Props standing between the camera and its focus are left out, so a
    // tree never hides the player.
    void draw(const float* viewProj, Vector3 cameraFocus, Vector3 cameraEye) const;
    // Pushes a ground position out of any solid prop it overlaps.
    void collide(Vector3& pos, float radius) const;
    size_t instanceCount() const { return instances_.size(); }

private:
    struct Kind {
        GLuint vbo = 0, ibo = 0;
        GLsizei indexCount = 0;
        std::shared_ptr<Model> model;   // CPU copy - keeps its texture alive
        float height = 2.0f;        // metres, before per-instance variation
        float solidRadius = 0.0f;   // trunk/boulder radius at height, 0 = walk-through
    };
    struct Instance { int kind; float x, y, z, yaw, scale; };
    std::vector<Kind> kinds_;
    std::vector<Instance> instances_;
    GLuint program_ = 0;
    GLint aPos_ = -1, aUV_ = -1, aNormal_ = -1, uViewProj_ = -1, uModel_ = -1, uTex_ = -1;
};

#endif //RIFTS_PROPS_H
