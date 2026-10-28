#ifndef RIFTS_TERRAIN_H
#define RIFTS_TERRAIN_H

#include <GLES3/gl3.h>
#include "Utility.h"

// The world's ground: one continuous procedural heightmap. Forest in the
// centre, tundra to the north (-z), swamp to the south (+z), blending into
// each other along noisy borders; mountain ridges rise past the play area
// as the world's edge; clearings are flattened where fights happen.
//
// height() is the single source of truth - the mesh is built from it and
// Renderer::groundHeight() samples it, so feet land exactly on the ground.
namespace Terrain {
    // The play area stays +-40 (Renderer's kWorldHalfExtent); the mesh runs
    // further so the mountains are seen rising beyond it.
    constexpr float kMeshHalfExtent = 64.0f;
    constexpr int kGridCells = 128;          // per side: 129^2 vertices, 32k triangles

    float height(float x, float z);

    // Biome weights at a point (sum to 1): forest, tundra, swamp.
    struct Biome { float forest, tundra, swamp; };
    Biome biome(float x, float z);

    // 1 inside a fight clearing, 0 well outside it (props keep away).
    float clearing(float x, float z);

    // Name of the biome a point is mostly in ("Forest", "Tundra", "Swamp").
    const char* biomeName(float x, float z);

    // The ground on the GPU: static buffers, a baked colour map and a tiled
    // detail texture blended in by its own small shader (lit like the rest).
    class Mesh {
    public:
        bool init();                      // with a current GL context
        void contextLost() { program_ = vbo_ = ibo_ = colorTex_ = detailTex_ = 0; }
        bool ready() const { return program_ != 0; }
        void draw(const float* viewProj) const;
    private:
        GLuint program_ = 0, vbo_ = 0, ibo_ = 0, colorTex_ = 0, detailTex_ = 0;
        GLsizei indexCount_ = 0;
        GLint aPos_ = -1, aUV_ = -1, aNormal_ = -1, uViewProj_ = -1, uColor_ = -1, uDetail_ = -1;
    };
}

#endif //RIFTS_TERRAIN_H
