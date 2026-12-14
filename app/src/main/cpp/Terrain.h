#ifndef RIFTS_TERRAIN_H
#define RIFTS_TERRAIN_H

#include <GLES3/gl3.h>
#include "Utility.h"
#include "Settlement.h"

// The world's ground: one continuous procedural heightmap per story zone
// (Settlement.h says which). The wilds: forest in the centre, tundra to the
// north (-z), swamp to the south (+z), blending along noisy borders, with
// mountain ridges past the play area and clearings flattened for fights.
// The steppe: dry grass in long swells to low downs at the edge, the ground
// levelled and trampled under each settlement, its lanes worn to dirt.
//
// height() is the single source of truth - the mesh is built from it and
// Renderer::groundHeight() samples it, so feet land exactly on the ground.
namespace Terrain {
    inline float fineDetail = 1.0f;   // the ground's fine grain up close, 0..1 (Renderer sets it by quality)
    inline float fineRange = 18.0f;   // ...out to this far from the eye (it pulls in when a crowd fights: Renderer::crowd_)
    // The mesh runs past the play area (ZoneWorld::playHalfExtent) so the
    // world's edge is seen rising beyond it.
    // Cells per side: about 2 m each (playHalfExtent 100 -> 128). Bigger zones get
    // more (meshCells()), at most kMaxGridCells (16-bit indices).
    constexpr int kGridCells = 128;
    constexpr int kMaxGridCells = 200;
    int meshCells();

    // The ground for a story zone. The mesh has to be rebuilt after a change
    // (Mesh::init again, with the GL context current).
    void setWorld(int zone);
    // The settlement's streets, painted into the ground on the next build: centre lines
    // and the surface (0 none, 1 mud paths, 2 cobbled streets, 3 paved city streets).
    void setTownStreets(const std::vector<std::pair<Settlement::Spot, Settlement::Spot>>& streets, int tier);
    const Settlement::ZoneWorld& world();
    // The mesh (and the map) is a square of +-meshHalfExtent() round x = meshCentreX(), z = 0,
    // covering the play area (a rectangle when the zone has westExtra) and its rim.
    float meshHalfExtent();
    float meshCentreX();
    // The play area: x in [minX, maxX], z in [-halfZ, halfZ].
    struct PlayArea { float minX, maxX, halfZ, minZ, maxZ; };
    PlayArea playArea();

    float height(float x, float z);

    // Biome weights at a point (sum to 1): forest, tundra, swamp.
    struct Biome { float forest, tundra, swamp; };
    Biome biome(float x, float z);

    // 1 inside a fight clearing, 0 well outside it (props keep away).
    float clearing(float x, float z);

    // Ravines (Settlement::Ravine): 1 on a ravine's floor, 0 above its
    // walls; and how far a point is from the nearest stream's line (metres).
    float ravine(float x, float z);
    float streamDistance(float x, float z);

    // Name of the biome a point is mostly in ("Forest", "Tundra", "Swamp", "Steppe").
    const char* biomeName(float x, float z);

    // The map: the baked colour map at kMapRes^2, ARGB, row = +z, covering
    // +-meshHalfExtent() (the minimap's ground). Written when the mesh is
    // built (render thread), read by the UI thread: copied out under a lock.
    // `version` changes with each new world, so the UI fetches it once.
    constexpr int kMapRes = 512;
    int mapVersion();
    bool copyMap(std::vector<int32_t>& out, float& halfExtent, float& centreX, int& version);

    // The ground on the GPU: static buffers, a baked colour map and a tiled
    // detail texture blended in by its own small shader (lit like the rest).
    class Mesh {
    public:
        bool init();                      // with a current GL context; builds the current world
        void contextLost() {
            program_ = vbo_ = ibo_ = colorTex_ = detailTex_ = 0;
            waterProgram_ = waterVbo_ = waterIbo_ = 0;
            waterCount_ = 0;
        }
        void release();                   // frees the GL objects (before a rebuild)
        bool ready() const { return program_ != 0; }
        void draw(const float* viewProj) const;
        // The streams, blended over the ground (after it, before the rest).
        void drawWater(const float* viewProj, float seconds) const;
        // A drawn detail texture (tools/terrain/ground_detail.py: relief
        // normal in rg, grain in b) used instead of the built-in grain; 0 = none.
        // Owned by the caller; kept across rebuilds.
        void setDetail(GLuint texture) { detailOverride_ = texture; }
    private:
        void buildWater();
        GLuint program_ = 0, vbo_ = 0, ibo_ = 0, colorTex_ = 0, detailTex_ = 0, detailOverride_ = 0;
        GLsizei indexCount_ = 0;
        // The grid in square tiles, each a run of the index buffer with its bounds: only the
        // tiles in view are drawn (the GPU is vertex-bound; half the ground is behind the camera).
        struct Tile { GLsizei first, count; float lo[3], hi[3]; };
        std::vector<Tile> tiles_;
    public:
        mutable int tilesDrawn = 0, tilesTotal = 0;   // last draw (the PERF line)
        bool noCull = false;                  // debug: draw every tile
    private:
        GLint aPos_ = -1, aUV_ = -1, aNormal_ = -1, uViewProj_ = -1, uColor_ = -1, uDetail_ = -1, uFine_ = -1, uFineRange_ = -1;
        GLuint waterProgram_ = 0, waterVbo_ = 0, waterIbo_ = 0;
        GLsizei waterCount_ = 0;
        GLint wPos_ = -1, wUV_ = -1, wViewProj_ = -1, wTime_ = -1;
    };
}

#endif //RIFTS_TERRAIN_H
