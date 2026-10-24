#include "Renderer.h"

#include <game-activity/native_app_glue/android_native_app_glue.h>
#include <GLES3/gl3.h>
#include <memory>
#include <vector>
#include <sstream>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <limits>
#include <android/imagedecoder.h>

#include "AndroidOut.h"
#include "Shader.h"
#include "Utility.h"
#include "TextureAsset.h"
#include "CombatSystem.h"
#include "LegendaryItems.h"
#include "Character.h"
#include "Monster.h"
#include "LootSystem.h"
#include "SmithingSystem.h"
#include "Materials.h"
#include "ModelLoader.h"
#include "GLBLoader.h"
#include "StageManager.h"
#include "ShopSystem.h"
#include "ManagementSystem.h"

namespace {
    // Stage-1 (Orc Forest) terrain transform - forest_stage.glb is placed at
    // this position/scale in render(). Shared with groundHeight() below
    // so entity grounding stays in sync with wherever the terrain itself is
    // drawn (see the retuning note by kForestTerrainScale's use in render()).
    constexpr float kForestTerrainScale = 5.0f;
    constexpr float kForestSurfaceOffset = 1.0f * kForestTerrainScale;
    // -6 (the original value) put the terrain's world Z footprint at
    // [-15.93, 3.93] - short of the player's z=+5 spawn point entirely, so
    // the player stood off the edge of the visible island with nothing
    // beneath them. -1 centers the footprint on [-10.93, 8.93], comfortably
    // covering the full player/enemy play corridor (z=[-5,5]).
    constexpr float kForestTerrainWorldZ = -1.0f;

    // Open-world regions east (Frozen Tundra) / west (Swamplands) of the
    // forest arena - see regionAt() below for how a world position maps to
    // one of these. Unlike the forest island, both source meshes are
    // square slabs (~21 world units across at these scales, flat underside)
    // with no tall baked-in trees, so there's no tree-height constraint
    // driving scale - it's chosen purely to give a footprint comparable to
    // the forest terrain's ~20-unit width. Their ground isn't flat, though
    // (tundra's surface spans ~-0.2..0.3 world units, swamp's mounds reach
    // ~1.2), so groundHeight() samples a per-region TerrainHeightField built
    // from each mesh at load time - see buildTerrainHeightField().
    //
    // kTundraSurfaceOffset/kSwampSurfaceOffset: GLBLoader normalizes every
    // model's lowest point to local y=0 and its highest to local y=2, so
    // world-placing the model at y=-offset puts *some* reference raw-Y
    // level at world y=0 - the question is which raw-Y level is actually
    // "the ground". The original offsets here (0.908161f/0.979259f)
    // assumed that was raw Y=0 - the same "walkable surface sits at the
    // source mesh's own origin" assumption that worked for forest, whose
    // bounding box really is near-symmetric around 0.
    //
    // That assumption doesn't hold for these two: became checkable for the
    // first time this session (tundra/swamp were unreachable before the
    // open-world stitch, so this was never actually seen in a live
    // render). Parsed each GLB's real POSITION vertex data directly (not
    // just the bounding box) to check - swamp is extremely decisive: ~80%
    // of all ~75k vertices sit in one narrow band at raw Y~=-0.156, a flat
    // marsh plane, nowhere near raw Y=0 (only reachable by the sparse
    // reeds/high ground in the long tail above it). Tundra is less sharply
    // peaked (more genuinely undulating terrain, no single dominant flat
    // plane) but its vertex mode is still at raw Y~=-0.048, well off 0 too.
    // Both offsets below are recomputed from each mesh's actual modal
    // (most common) Y level instead of the raw-Y=0 assumption. If either
    // still looks off, this is still the number to retune - a proper
    // per-cell height grid like forest's would need actually sampling the
    // mesh at many XZ points instead of one global "the ground is here"
    // constant, which is a bigger undertaking than this fix.
    //
    // kTundraTerrainWorldX/kSwampTerrainWorldX recenter each region off to
    // the side of the forest (radius kOtherStageBoundsRadius each) so all
    // three terrains coexist in one continuous world without overlapping -
    // forest spans roughly X:[-13,13], so 32/-32 leaves an ~8-unit walkable
    // gap on each side. Placing new regions further out along X (or north/
    // south, unused so far) is how future terrain gets slotted in - see
    // regionAt().
    constexpr float kTundraTerrainScale = 1.75f;
    constexpr float kTundraSurfaceOffset = 0.605f * kTundraTerrainScale;
    constexpr float kTundraTerrainWorldX = 32.0f;
    constexpr float kTundraTerrainWorldZ = 0.0f;

    constexpr float kSwampTerrainScale = 2.5f;
    constexpr float kSwampSurfaceOffset = 0.305f * kSwampTerrainScale;
    constexpr float kSwampTerrainWorldX = -32.0f;
    constexpr float kSwampTerrainWorldZ = 0.0f;

    // Precomputed ground-surface height field for forest_stage.glb, in the
    // model's own normalized local space (2-units-tall, feet/lowest point at
    // y=0 - GLBLoader's standard normalization, *before* kForestTerrainScale
    // and the world position offset are applied).
    //
    // The mesh bakes trees, rocks, and the underside/roots of the floating
    // island into one merged surface with no separation by material or node,
    // so there's no way to query "just the ground" at runtime. This grid was
    // computed offline (per-cell modal height, after filtering out the lower
    // ~35% of the model's Y range to drop underside/root geometry) precisely
    // to solve that: it's what let characters/loot stop rendering underground
    // relative to the visible terrain (see groundHeight()).
    constexpr int kForestHeightGridSize = 14;
    constexpr float kForestHeightGridX0 = -2.2099876f, kForestHeightGridX1 = 2.2099876f;
    constexpr float kForestHeightGridZ0 = -1.985684f, kForestHeightGridZ1 = 1.985684f;
    constexpr float kForestHeightGrid[kForestHeightGridSize][kForestHeightGridSize] = {
        {1.282f, 1.196f, 1.020f, 1.080f, 1.080f, 1.080f, 1.080f, 1.128f, 1.200f, 1.320f, 1.320f, 1.080f, 1.200f, 1.260f},
        {1.320f, 1.245f, 1.112f, 0.960f, 1.320f, 1.440f, 0.960f, 1.080f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.236f},
        {1.329f, 1.320f, 1.320f, 0.840f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.080f},
        {1.440f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.200f, 1.440f, 1.320f, 1.320f, 1.320f},
        {1.560f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 0.840f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 0.840f},
        {1.320f, 1.320f, 1.320f, 1.320f, 1.200f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 0.720f, 1.320f, 1.320f, 1.320f},
        {1.560f, 1.320f, 1.320f, 1.320f, 1.320f, 1.200f, 1.320f, 1.320f, 1.320f, 0.720f, 1.320f, 1.320f, 1.320f, 1.320f},
        {1.920f, 1.680f, 1.680f, 0.960f, 1.320f, 1.200f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.200f, 1.290f, 1.310f},
        {1.680f, 1.320f, 1.320f, 1.320f, 1.320f, 0.720f, 0.720f, 1.320f, 1.320f, 1.320f, 1.320f, 1.282f, 1.271f, 1.290f},
        {1.680f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 0.840f, 0.840f, 0.840f, 1.080f, 1.251f, 1.281f, 1.281f, 1.281f},
        {1.320f, 1.320f, 1.440f, 1.320f, 1.320f, 1.320f, 0.840f, 1.080f, 1.320f, 1.123f, 1.184f, 1.249f, 1.273f, 1.278f},
        {1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.320f, 1.211f, 1.209f, 1.191f, 1.224f, 1.256f, 1.269f},
        {1.440f, 1.680f, 1.320f, 1.320f, 1.320f, 1.320f, 1.440f, 1.298f, 1.260f, 1.218f, 1.211f, 1.220f, 1.242f, 1.256f},
        {1.560f, 1.512f, 1.560f, 1.320f, 1.680f, 1.680f, 1.200f, 1.299f, 1.269f, 1.239f, 1.222f, 1.224f, 1.236f, 1.245f},
    };

    // Per-region footprint used by regionAt() below to tell forest/tundra/
    // swamp apart (forest's own rectangle comes from kForestHeightGrid's
    // real extent; tundra/swamp have no baked geometry to derive real
    // bounds from, so they use a circular radius sized to match the
    // "~20-unit-wide" footprint the kTundraTerrainScale/kSwampTerrainScale
    // comment already targets).
    constexpr float kOtherStageBoundsRadius = 11.0f;

    // The world as a whole (forest + tundra + swamp + the walkable gaps
    // between them) - what actually makes the map one continuous Pangea
    // instead of three separate walled-off zones. isPlayerWithinMapBounds()/
    // clampToMapBounds() use this single box rather than picking a
    // per-region shape, so ordinary movement can cross freely between
    // regions and only trips the void at the outer edge of the whole
    // landmass. Sized to clear tundra/swamp's outer edges (centered at
    // +-32, radius 11 -> outer edge at +-43) with a few units of margin;
    // widen this if a future region (see the terrain-transform comments
    // above) lands outside it.
    constexpr float kWorldBoundsMinX = -46.0f;
    constexpr float kWorldBoundsMaxX = 46.0f;
    constexpr float kWorldBoundsMinZ = -14.0f;
    constexpr float kWorldBoundsMaxZ = 12.0f;

    // Base world floor (MODEL_GROUND, a unit cube scaled flat) under the
    // whole open world - see its draw call in render(). Its top surface is
    // what groundHeight() returns in the walkable gaps between regions, so
    // characters stand on the floor that's actually drawn there instead of
    // hovering ~1 unit above it at y=0.
    constexpr float kBaseFloorCenterY = -1.0f;
    constexpr float kBaseFloorThickness = 0.1f;
    constexpr float kBaseFloorTopY = kBaseFloorCenterY + kBaseFloorThickness * 0.5f;

    constexpr float kVoidDeathY = -15.0f;
    constexpr float kVoidGravity = 9.8f;
    // How long the white hit-flash tint lasts on player/monster after a hit
    // lands - see playerHitTimer_/monsterHitTimer_ in render().
    constexpr float kHitFlashDuration = 0.2f;

    // kForestHeightGrid, despiked with a 3x3 median filter (edge-clamped,
    // applied repeatedly to convergence) and cached on first use.
    //
    // A mean box-blur was tried here first to smooth out the pits noted in
    // kForestHeightGrid's own comment, but it made things worse in a
    // different way: averaging pulls down the *real* high points too (a
    // spot that's genuinely on a hill gets diluted by its lower
    // neighbors), so the character ended up rendering visibly sunk into
    // the terrain mesh almost everywhere instead of just popping at the
    // handful of actually-contaminated cells.
    //
    // A median filter doesn't have that problem: for the plateau this grid
    // mostly is (~1.30 almost everywhere), the 3x3 median around a lone
    // contaminated cell is whatever its healthy neighbors agree on, not an
    // average dragged toward the contamination - e.g. the pit at [8][5]
    // (0.72, surrounded by eight neighbors clustered at ~1.2-1.32) comes
    // back out at 1.32, fully restored, while a cell genuinely in the
    // middle of a multi-cell slope/hill keeps reading close to its
    // original value since its neighbors already agree with it (verified
    // by hand against the actual grid data: every isolated 1-2-cell pit
    // fully recovers to its surrounding plateau value, while multi-cell
    // features like the rise at row 3 col 10 or the highland at row 12
    // col 1 settle at their own distinct value and hold it exactly -
    // confirmed stable for 10+ additional passes, not eroding away). One
    // 3-wide pit (row 9, cols 6-8) needed 6 passes to fully resolve since
    // enough of its own contaminated neighbors "vote" for each other in
    // the first couple of passes - repeating to a fixed point (instead of
    // a hardcoded pass count) is what makes that converge cleanly instead
    // of leaving a partial dent.
    const float (&despikedForestHeightGrid())[kForestHeightGridSize][kForestHeightGridSize] {
        static float despiked[kForestHeightGridSize][kForestHeightGridSize];
        static bool initialized = false;
        if (!initialized) {
            auto median3x3 = [](const float src[kForestHeightGridSize][kForestHeightGridSize], float dst[kForestHeightGridSize][kForestHeightGridSize]) {
                for (int z = 0; z < kForestHeightGridSize; ++z) {
                    for (int x = 0; x < kForestHeightGridSize; ++x) {
                        float window[9];
                        int count = 0;
                        for (int dz = -1; dz <= 1; ++dz) {
                            for (int dx = -1; dx <= 1; ++dx) {
                                int sx = std::max(0, std::min(x + dx, kForestHeightGridSize - 1));
                                int sz = std::max(0, std::min(z + dz, kForestHeightGridSize - 1));
                                window[count++] = src[sz][sx];
                            }
                        }
                        std::sort(window, window + 9);
                        dst[z][x] = window[4]; // median of 9
                    }
                }
            };
            float a[kForestHeightGridSize][kForestHeightGridSize];
            float b[kForestHeightGridSize][kForestHeightGridSize];
            std::memcpy(a, kForestHeightGrid, sizeof(a));
            // Fixed-point iteration: keep filtering until a pass changes
            // nothing (confirmed above to happen by pass 6 for this grid,
            // capped here so this can never loop indefinitely).
            for (int pass = 0; pass < 20; ++pass) {
                median3x3(a, b);
                if (memcmp(a, b, sizeof(a)) == 0) break;
                std::memcpy(a, b, sizeof(a));
            }
            std::memcpy(despiked, a, sizeof(despiked));
            initialized = true;
        }
        return despiked;
    }

    // Bilinearly samples the despiked forest height field at a point in the
    // terrain's own normalized local space.
    float sampleForestGroundHeightLocal(float localX, float localZ) {
        const auto& grid = despikedForestHeightGrid();
        float gx = (localX - kForestHeightGridX0) / (kForestHeightGridX1 - kForestHeightGridX0) * (kForestHeightGridSize - 1);
        float gz = (localZ - kForestHeightGridZ0) / (kForestHeightGridZ1 - kForestHeightGridZ0) * (kForestHeightGridSize - 1);
        gx = std::max(0.0f, std::min(gx, (float)(kForestHeightGridSize - 1)));
        gz = std::max(0.0f, std::min(gz, (float)(kForestHeightGridSize - 1)));
        int x0 = (int) gx, z0 = (int) gz;
        int x1 = std::min(x0 + 1, kForestHeightGridSize - 1);
        int z1 = std::min(z0 + 1, kForestHeightGridSize - 1);
        float fx = gx - x0, fz = gz - z0;
        float h00 = grid[z0][x0], h10 = grid[z0][x1];
        float h01 = grid[z1][x0], h11 = grid[z1][x1];
        float h0 = h00 + (h10 - h00) * fx;
        float h1 = h01 + (h11 - h01) * fx;
        return h0 + (h1 - h0) * fz;
    }

    enum class WorldRegion { FOREST, TUNDRA, SWAMP, WILDERNESS };

    // Which open-world region a world (x,z) position falls in - forest's
    // own rectangle, tundra/swamp's circles at their offset centers (see
    // the terrain-transform comments above), or WILDERNESS for the
    // walkable gaps between them and anywhere else inside the world bounds.
    // Checked as a plain ordered sequence rather than anything cleverer, so
    // adding a future region is "add one more block here, add its Zone
    // case in WorldSystem::getZone()" - not a rewrite of this function.
    WorldRegion regionAt(float worldX, float worldZ) {
        float forestMinX = kForestHeightGridX0 * kForestTerrainScale;
        float forestMaxX = kForestHeightGridX1 * kForestTerrainScale;
        float forestMinZ = kForestHeightGridZ0 * kForestTerrainScale + kForestTerrainWorldZ;
        float forestMaxZ = kForestHeightGridZ1 * kForestTerrainScale + kForestTerrainWorldZ;
        if (worldX >= forestMinX && worldX <= forestMaxX && worldZ >= forestMinZ && worldZ <= forestMaxZ) {
            return WorldRegion::FOREST;
        }

        float tdx = worldX - kTundraTerrainWorldX, tdz = worldZ - kTundraTerrainWorldZ;
        if (tdx * tdx + tdz * tdz <= kOtherStageBoundsRadius * kOtherStageBoundsRadius) {
            return WorldRegion::TUNDRA;
        }

        float sdx = worldX - kSwampTerrainWorldX, sdz = worldZ - kSwampTerrainWorldZ;
        if (sdx * sdx + sdz * sdz <= kOtherStageBoundsRadius * kOtherStageBoundsRadius) {
            return WorldRegion::SWAMP;
        }

        return WorldRegion::WILDERNESS;
    }

    // One 3x3 median pass over a size*size grid, ignoring NaN (no-data)
    // cells - a NaN cell with any data around it takes its neighbors'
    // median, so repeating this also fills small holes.
    void medianPass(const std::vector<float>& src, std::vector<float>& dst, int size) {
        for (int z = 0; z < size; ++z) {
            for (int x = 0; x < size; ++x) {
                float window[9];
                int count = 0;
                for (int dz = -1; dz <= 1; ++dz) {
                    for (int dx = -1; dx <= 1; ++dx) {
                        int sx = x + dx, sz = z + dz;
                        if (sx < 0 || sz < 0 || sx >= size || sz >= size) continue;
                        float v = src[sz * size + sx];
                        if (!std::isnan(v)) window[count++] = v;
                    }
                }
                if (count == 0) { dst[z * size + x] = NAN; continue; }
                std::sort(window, window + count);
                dst[z * size + x] = window[count / 2];
            }
        }
    }

    // Builds a ground height grid from a terrain mesh's own triangles (in
    // its GLBLoader-normalized local space): every cell center takes the
    // highest upward-facing surface directly above/below it, then the same
    // converging 3x3 median used for the forest grid (see
    // despikedForestHeightGrid()) knocks out lone rocks/reeds so the
    // player walks through them at ground level instead of popping up onto
    // their tops - multi-cell mounds/hills survive it and stay walkable.
    //
    // "Upward-facing" (normal.y > 0.5) excludes the slabs' flat undersides
    // and steep rock walls - checked offline against both GLBs before
    // writing this: tundra settles at ~-0.2..0.3 world units, swamp at
    // ~0..1.2, against raw rock/tree tops of 1.7 and 3.6.
    Renderer::TerrainHeightField buildTerrainHeightField(const Model& model) {
        constexpr int kGridSize = 48;
        Renderer::TerrainHeightField field;
        const Vertex* verts = model.getVertexData();
        const Index* indices = model.getIndexData();
        size_t vertexCount = model.getVertexCount();
        size_t indexCount = model.getIndexCount();
        if (vertexCount == 0 || indexCount < 3) return field;

        field.minX = field.minZ = std::numeric_limits<float>::max();
        field.maxX = field.maxZ = -std::numeric_limits<float>::max();
        for (size_t i = 0; i < vertexCount; ++i) {
            field.minX = std::min(field.minX, verts[i].position.x);
            field.maxX = std::max(field.maxX, verts[i].position.x);
            field.minZ = std::min(field.minZ, verts[i].position.z);
            field.maxZ = std::max(field.maxZ, verts[i].position.z);
        }
        field.size = kGridSize;
        field.heights.assign(kGridSize * kGridSize, NAN);
        float cellX = (field.maxX - field.minX) / kGridSize;
        float cellZ = (field.maxZ - field.minZ) / kGridSize;

        for (size_t t = 0; t + 2 < indexCount; t += 3) {
            const Vector3& a = verts[indices[t]].position;
            const Vector3& b = verts[indices[t + 1]].position;
            const Vector3& c = verts[indices[t + 2]].position;
            float ux = b.x - a.x, uy = b.y - a.y, uz = b.z - a.z;
            float vx = c.x - a.x, vy = c.y - a.y, vz = c.z - a.z;
            float nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
            float len = sqrtf(nx * nx + ny * ny + nz * nz);
            if (len < 1e-12f || ny / len <= 0.5f) continue;

            float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
            if (fabsf(det) < 1e-12f) continue;
            int x0 = std::max(0, (int) floorf((std::min({a.x, b.x, c.x}) - field.minX) / cellX - 0.5f));
            int x1 = std::min(kGridSize - 1, (int) ceilf((std::max({a.x, b.x, c.x}) - field.minX) / cellX - 0.5f));
            int z0 = std::max(0, (int) floorf((std::min({a.z, b.z, c.z}) - field.minZ) / cellZ - 0.5f));
            int z1 = std::min(kGridSize - 1, (int) ceilf((std::max({a.z, b.z, c.z}) - field.minZ) / cellZ - 0.5f));
            for (int gz = z0; gz <= z1; ++gz) {
                float pz = field.minZ + (gz + 0.5f) * cellZ;
                for (int gx = x0; gx <= x1; ++gx) {
                    float px = field.minX + (gx + 0.5f) * cellX;
                    float l1 = ((b.z - c.z) * (px - c.x) + (c.x - b.x) * (pz - c.z)) / det;
                    float l2 = ((c.z - a.z) * (px - c.x) + (a.x - c.x) * (pz - c.z)) / det;
                    float l3 = 1.0f - l1 - l2;
                    if (l1 < -1e-5f || l2 < -1e-5f || l3 < -1e-5f) continue;
                    float y = l1 * a.y + l2 * b.y + l3 * c.y;
                    float& cell = field.heights[gz * kGridSize + gx];
                    if (std::isnan(cell) || y > cell) cell = y;
                }
            }
        }

        // Fixed-point iteration, same as despikedForestHeightGrid(). NaN
        // never equals itself, so compare cell-by-cell treating NaN==NaN.
        std::vector<float> next(field.heights.size());
        for (int pass = 0; pass < 30; ++pass) {
            medianPass(field.heights, next, kGridSize);
            bool changed = false;
            for (size_t i = 0; i < next.size() && !changed; ++i) {
                bool aNan = std::isnan(field.heights[i]), bNan = std::isnan(next[i]);
                changed = (aNan != bNan) || (!aNan && field.heights[i] != next[i]);
            }
            field.heights.swap(next);
            if (!changed) break;
        }
        return field;
    }
}

// Bilinear sample at a point in the terrain's normalized local space.
// False outside the mesh's footprint (or if no ground was found nearby),
// so groundHeight() can fall through to the base world floor.
bool Renderer::TerrainHeightField::sample(float localX, float localZ, float& outY) const {
    if (size == 0 || localX < minX || localX > maxX || localZ < minZ || localZ > maxZ) return false;
    float gx = (localX - minX) / (maxX - minX) * size - 0.5f;
    float gz = (localZ - minZ) / (maxZ - minZ) * size - 0.5f;
    gx = std::max(0.0f, std::min(gx, (float)(size - 1)));
    gz = std::max(0.0f, std::min(gz, (float)(size - 1)));
    int x0 = (int) gx, z0 = (int) gz;
    int x1 = std::min(x0 + 1, size - 1), z1 = std::min(z0 + 1, size - 1);
    float fx = gx - x0, fz = gz - z0;
    float h00 = heights[z0 * size + x0], h10 = heights[z0 * size + x1];
    float h01 = heights[z1 * size + x0], h11 = heights[z1 * size + x1];
    if (std::isnan(h00) || std::isnan(h10) || std::isnan(h01) || std::isnan(h11)) return false;
    float h0 = h00 + (h10 - h00) * fx;
    float h1 = h01 + (h11 - h01) * fx;
    outY = h0 + (h1 - h0) * fz;
    return true;
}

Renderer::Renderer(android_app *pApp) :
        app_(pApp),
        display_(EGL_NO_DISPLAY),
        surface_(EGL_NO_SURFACE),
        context_(EGL_NO_CONTEXT),
        width_(0),
        height_(0),
        shaderNeedsNewProjectionMatrix_(true),
        state_(GameState::BASE),
        currentWave_(0),
        currentStageIndex_(1),
        currentZone_(WorldSystem::getZone(EnvironmentType::LUSH_PLAINS)),
        camera_(std::make_unique<Camera>()),
        player_(nullptr),
        env_(nullptr),
        monsterHitTimer_(0.0f),
        playerLevelUpTimer_(0.0f),
        lastKnownPlayerLevel_(1),
        dodgeTimer_(0.0f),
        rollTimer_(0.0f),
        monsterDeathTimer_(0.0f),
        isMonsterDying_(false),
        monsterAttackTimer_(0.0f),
        monsterAttackCooldown_(3.0f),
        lastMonsterAttackTimeMs_(0),
        // Near the forest terrain's own center (kForestTerrainWorldZ) rather
        // than its edge, so the player-follow camera always has margin on
        // every side instead of grazing the island's boundary.
        playerPos_({0, 0, 0}),
        subMapActive_(false),
        inSubMap_(false),
        currentSubMapType_(SubMapType::NONE),
        lastSafeZoneEnv_(EnvironmentType::LUSH_PLAINS) {
    onSurfaceCreated();
}

//! executes glGetString and outputs the result to logcat
#define PRINT_GL_STRING(s) {aout << #s": "<< glGetString(s) << std::endl;}

/*!
 * @brief if glGetString returns a space separated list of elements, prints each one on a new line
 *
 * This works by creating an istringstream of the input c-style string. Then that is used to create
 * a vector -- each element of the vector is a new element in the input string. Finally a foreach
 * loop consumes this and outputs it to logcat using @a aout
 */
#define PRINT_GL_STRING_AS_LIST(s) { \
std::istringstream extensionStream((const char *) glGetString(s));\
std::vector<std::string> extensionList(\
        std::istream_iterator<std::string>{extensionStream},\
        std::istream_iterator<std::string>());\
aout << #s":\n";\
for (auto& extension: extensionList) {\
    aout << extension << "\n";\
}\
aout << std::endl;\
}

//! Color for cornflower blue. Can be sent directly to glClearColor
#define CORNFLOWER_BLUE 100 / 255.f, 149 / 255.f, 237 / 255.f, 1

// Vertex shader, you'd typically load this from assets
static const char *vertex = R"vertex(#version 300 es
in vec3 inPosition;
in vec2 inUV;
in vec3 inNormal;

out vec2 fragUV;
out vec3 fragNormal;

uniform mat4 uMVP;

void main() {
    fragUV = inUV;
    fragNormal = inNormal;
    gl_Position = uMVP * vec4(inPosition, 1.0);
}
)vertex";

// Fragment shader, you'd typically load this from assets
static const char *fragment = R"fragment(#version 300 es
precision mediump float;

in vec2 fragUV;
in vec3 fragNormal;

uniform sampler2D uTexture;
// Multiplied onto the sampled color; {1,1,1,1} (the default every draw
// resets to) is a no-op. Used for race recoloring on shared placeholder
// meshes and for hit-flash/status tinting - see Renderer::renderModel().
uniform vec4 uTintColor;

out vec4 outColor;

void main() {
    vec4 c = texture(uTexture, fragUV);
    if (c.a < 0.5) discard;
    vec3 n = normalize(fragNormal);
    vec3 lightDir = normalize(vec3(0.4, 1.0, 0.35));
    float ndotl = max(dot(n, lightDir), 0.0);
    float lighting = 0.6 + 0.5 * ndotl;
    outColor = vec4(c.rgb * min(lighting, 1.2) * uTintColor.rgb, c.a * uTintColor.a);
}
)fragment";

/*!
 * Half the height of the projection matrix. This gives you a renderable area of height 4 ranging
 * from -2 to 2
 */
static constexpr float kProjectionHalfHeight = 2.f;

/*!
 * The near plane distance for the projection matrix. Since this is an orthographic projection
 * matrix, it's convenient to have negative values for sorting (and avoiding z-fighting at 0).
 */
static constexpr float kProjectionNearPlane = -1.f;

/*!
 * The far plane distance for the projection matrix. Since this is an orthographic porjection
 * matrix, it's convenient to have the far plane equidistant from 0 as the near plane.
 */
static constexpr float kProjectionFarPlane = 1.f;

Renderer::~Renderer() {
    onSurfaceDestroyed();
}

void Renderer::onSurfaceDestroyed() {
    // Tears down only the EGL surface/context/GPU resources - game state
    // (player_, currentMonster_, etc.) is untouched, so a later
    // onSurfaceCreated() picks back up where things left off. See the
    // onSurfaceCreated()/onSurfaceDestroyed() comment in Renderer.h.
    if (display_ != EGL_NO_DISPLAY) {
        eglMakeCurrent(display_, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (context_ != EGL_NO_CONTEXT) {
            eglDestroyContext(display_, context_);
            context_ = EGL_NO_CONTEXT;
        }
        if (surface_ != EGL_NO_SURFACE) {
            eglDestroySurface(display_, surface_);
            surface_ = EGL_NO_SURFACE;
        }
        eglTerminate(display_);
        display_ = EGL_NO_DISPLAY;
    }
}

void Renderer::render() {
    static long long lastTime = 0;
    long long now_ts = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
    float deltaTime = (lastTime == 0) ? 0.016f : (float)(now_ts - lastTime) / 1000.0f;
    lastTime = now_ts;

    if (!player_) {
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        eglSwapBuffers(display_, surface_);
        return;
    }

    player_->update(deltaTime);
    if (player_->isDead()) handlePlayerDeath();
    player_->getMap().updateFog(playerPos_);
    updateRenderArea();

    if (player_->getLevel() > lastKnownPlayerLevel_) {
        lastKnownPlayerLevel_ = player_->getLevel();
        playerLevelUpTimer_ = 2.0f;
    }

    if (shaderNeedsNewProjectionMatrix_) {
        camera_->setPerspective(45.0f * (3.14159f / 180.0f), float(width_) / height_, 0.1f, 100.0f);
        shaderNeedsNewProjectionMatrix_ = false;
    }

    // Camera used to sit fixed at the world origin (eye={0,10,12}, target=
    // {0,0,0}) framing the *whole* terrain island. That made sense when the
    // ground was a small flat placeholder cube, but against the real
    // (~20-unit-wide) forest terrain it meant the ~2-unit-tall player/enemy
    // were tiny, easy-to-miss specks against a huge backdrop, and if the
    // player wandered away from the origin they could shrink further or
    // leave the frame entirely. The camera now follows the player at a much
    // closer distance, keeping the same isometric look/angle as before but
    // framing a nearby patch of terrain with the character clearly visible
    // in it, instead of the whole island from far away.
    Vector3 playerGroundedPos = playerPos_;
    if (isPlayerWithinMapBounds(playerPos_.x, playerPos_.z)) {
        playerFalling_ = false;
        playerFallVelocityY_ = 0.0f;
        float targetGroundY = groundHeight(playerPos_.x, playerPos_.z);
        if (!playerGroundedYInitialized_) {
            // First grounded frame (stage entry/respawn) - snap instead of
            // easing in from the stale/default value.
            playerGroundedY_ = targetGroundY;
            playerGroundedYInitialized_ = true;
        } else {
            constexpr float kGroundFollowRate = 8.0f; // higher = snappier, lower = smoother
            playerGroundedY_ += (targetGroundY - playerGroundedY_) * std::min(1.0f, kGroundFollowRate * deltaTime);
        }
        playerGroundedPos.y = playerGroundedY_;
    } else {
        // Walked past the terrain edge - start (or continue) free-falling
        // from wherever they were last grounded instead of the ground clamp.
        if (!playerFalling_) {
            playerFalling_ = true;
            playerFallVelocityY_ = 0.0f;
            playerFallY_ = playerGroundedY_;
            aout << "VOID-FALL TRIGGERED at playerPos (" << playerPos_.x << ", " << playerPos_.z
                 << ") stage=" << currentStageIndex_ << std::endl;
        }
        playerFallVelocityY_ -= kVoidGravity * deltaTime;
        playerFallY_ += playerFallVelocityY_ * deltaTime;
        playerGroundedPos.y = playerFallY_;
        playerGroundedY_ = playerFallY_;
        if (playerFallY_ < kVoidDeathY) {
            handlePlayerFallDeath();
            playerGroundedPos = playerPos_;
            playerGroundedY_ = groundHeight(playerPos_.x, playerPos_.z);
            playerGroundedPos.y = playerGroundedY_;
        }
    }

    // During combat, frame the midpoint between player and enemy (pulled
    // back further) instead of tightly following just the player - the
    // enemy is fixed and doesn't move with the camera, so a pure player-
    // follow would frequently push it out of frame.
    //
    // Locked isometric camera (IMPLEMENTATION_GUIDE_2.5D.md): the eye
    // offset's y and z components are equal, which puts the camera at a
    // true fixed 45-degree angle above the follow point in every mode -
    // only the focus point and pull-back distance move, never the angle.
    constexpr Vector3 kCameraFollowOffset = {0.0f, 5.0f, 5.0f};
    Vector3 camFocus = playerGroundedPos;
    float camDistanceMul = 1.0f;
    // state_ stays COMBAT the whole time the player is out in the open
    // world now (nothing resets it to BASE just from wandering off - see
    // the open-world stitch), so this used to keep averaging the player's
    // position with the enemy's fixed (0,-5) even after the player walked
    // tens of units away into tundra/swamp - the camera would focus on the
    // empty midpoint of that gap instead of either of them, nowhere near
    // what's actually on screen. Only do the midpoint framing while
    // actually in the forest region (where the fixed arena lives); a
    // player who's wandered out of it gets plain player-following instead,
    // same as being in BASE.
    if (state_ == GameState::COMBAT && currentMonster_ && regionAt(playerPos_.x, playerPos_.z) == WorldRegion::FOREST) {
        Vector3 enemyGroundedPos = {0, groundHeight(0, -5), -5};
        camFocus = {(playerGroundedPos.x + enemyGroundedPos.x) * 0.5f,
                    (playerGroundedPos.y + enemyGroundedPos.y) * 0.5f,
                    (playerGroundedPos.z + enemyGroundedPos.z) * 0.5f};
        camDistanceMul = 1.8f;
    } else if (regionAt(playerPos_.x, playerPos_.z) != WorldRegion::FOREST) {
        // Tundra/swamp have real tall mountain/rock geometry (unlike
        // forest's gentler terrain this follow distance was tuned
        // against), so pull back further while exploring them for more
        // breathing room against nearby peaks.
        camDistanceMul = 1.6f;
    }
    camera_->setTarget(camFocus);
    Vector3 camEye = {camFocus.x + kCameraFollowOffset.x * camDistanceMul,
                       camFocus.y + kCameraFollowOffset.y * camDistanceMul,
                       camFocus.z + kCameraFollowOffset.z * camDistanceMul};
    camera_->setPosition(camEye);
    camera_->updateViewMatrix();

    // 1. Day/Night Background Color based on Real Time
    // Stage 1 is the Orc combat/leveling stress test (STAGE_1_2.5D_STRESS_TEST.md) -
    // it pins static mid-day lighting instead of the real-clock day/night
    // cycle so sprite/model visibility during the test doesn't depend on
    // what time it happens to be when someone plays it.
    Vector3 bg_color = {0.4f, 0.6f, 0.9f};
    if (currentStageIndex_ != 1) {
        time_t t_now = time(0);
        struct tm * now_tm = localtime(&t_now);
        int hour = (now_tm) ? now_tm->tm_hour : 12;

        if (hour >= 17 && hour < 20) bg_color = {0.8f, 0.4f, 0.2f};
        else if (hour >= 20 || hour < 5) bg_color = {0.05f, 0.05f, 0.1f};
        else if (hour >= 5 && hour < 7) bg_color = {0.6f, 0.5f, 0.7f};
    }

    glClearColor(bg_color.x, bg_color.y, bg_color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Deferred from wherever currentZone_ last changed - see groundColorDirty_'s
    // declaration in Renderer.h for why this can't just run there directly.
    if (groundColorDirty_) {
        refreshGroundColor();
        groundColorDirty_ = false;
    }

    // Update character animation state - locomotion is derived from actual
    // frame-to-frame player displacement (moveInput_ is unused/unwired by the
    // input layer) so it stays correct regardless of what drives movement.
    {
        float dx = playerPos_.x - lastFramePlayerPos_.x;
        float dz = playerPos_.z - lastFramePlayerPos_.z;
        float moveSpeed = (deltaTime > 0.0001f) ? sqrtf(dx * dx + dz * dz) / deltaTime : 0.0f;
        lastFramePlayerPos_ = playerPos_;
        bool playerMoving = moveSpeed > 0.05f;
        bool playerRunning = moveSpeed > 2.5f;
        advanceAnimState(playerAnim_, currentPlayerSkeletal(), playerMoving, playerRunning, deltaTime);
        advanceAnimState(enemyAnim_, currentEnemySkeletal(), false, false, deltaTime);
        // Squad members idle in place (they're not moving/attacking until
        // promoted into currentMonster_) but still need their own animation
        // state advanced so they don't render as a static frozen pose.
        for (auto& squadMember : squadMonsters_) {
            advanceAnimState(squadMember.anim, orcSkeletalModel_.get(), false, false, deltaTime);
        }
    }

    // Update Timers & Logic
    if (monsterHitTimer_ > 0) monsterHitTimer_ -= deltaTime;
    if (playerHitTimer_ > 0) playerHitTimer_ -= deltaTime;
    if (playerLevelUpTimer_ > 0) playerLevelUpTimer_ -= deltaTime;
    if (dodgeTimer_ > 0) dodgeTimer_ -= deltaTime;
    if (rollTimer_ > 0) rollTimer_ -= deltaTime;

    if (isMonsterDying_) {
        monsterDeathTimer_ -= deltaTime;
        if (monsterDeathTimer_ <= 0) {
            isMonsterDying_ = false;
            currentMonster_ = nullptr;
            if (inSubMap_) {
                // Sub-map guardian fights are a one-off detour, not part of
                // the wave count - clearing one just resumes the wave that
                // was paused when the player stepped in.
                exitSubMap();
            } else {
                // Promote the next squad member into the active target
                // instead of spawning a fresh wave - this is what makes a
                // wave of 4 enemies clear one at a time rather than all at
                // once. Carry its own idle anim state over too, so it keeps
                // animating smoothly instead of snapping to whatever pose
                // the just-killed enemy's (unrelated) anim state was in.
                // Lock scope stays tight around just the squad check/pop -
                // the no-squad-left branch below calls spawnMonster(), which
                // takes this same (non-recursive) mutex itself to repopulate
                // the squad, so it must run after the lock is released.
                bool promoted = false;
                {
                    std::lock_guard<std::mutex> lock(squadMutex_);
                    if (!squadMonsters_.empty()) {
                        currentMonster_ = std::move(squadMonsters_.front().monster);
                        currentMonsterRace_ = squadMonsters_.front().race;
                        enemyAnim_ = squadMonsters_.front().anim;
                        squadMonsters_.erase(squadMonsters_.begin());
                        promoted = true;
                    }
                }
                if (!promoted) {
                    // Waves climb indefinitely (see the class-rotation
                    // comment in spawnMonster()) rather than returning to
                    // base after a fixed count - the Stage 1 stress test
                    // needs an uninterrupted run through wave/kill 18
                    // (level 6) with no dialogue or base trip breaking it.
                    currentWave_++;
                    spawnMonster();
                }
            }
        }
    }

    if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
        monsterAttackTimer_ += deltaTime;
        if (monsterAttackTimer_ >= monsterAttackCooldown_) {
            lastMonsterAttackTimeMs_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            monsterAttackParried_ = false;
            monsterAttackTimer_ = 0;

            // Melee range check - this used to land full damage every
            // cooldown no matter how far playerPos_ had wandered from the
            // enemy's fixed position, so simply walking away from the
            // fight didn't stop it: unavoidable "random" damage/death and
            // a parry window that never lined up with actually being
            // engaged, both reported as bugs. {0,-5} matches enemyBasePos
            // in the draw call below - the enemy doesn't move, so this is
            // the same fixed point regardless of which monster is
            // currently active (see spawnMonster()'s squad promotion).
            constexpr Vector3 kEnemyPos = {0.0f, 0.0f, -5.0f};
            constexpr float kMonsterMeleeRange = 2.0f;
            float dx = playerPos_.x - kEnemyPos.x;
            float dz = playerPos_.z - kEnemyPos.z;
            bool inMeleeRange = (dx * dx + dz * dz) <= (kMonsterMeleeRange * kMonsterMeleeRange);

            if (inMeleeRange) {
                auto result = CombatSystem::calculateMonsterAttack(*currentMonster_, *player_);
                triggerOneShot(enemyAnim_, currentEnemySkeletal(), "attack");
                if (result.damage > 0) {
                    player_->takeDamage(result.damage);
                    triggerOneShot(playerAnim_, currentPlayerSkeletal(), "hit");
                    aout << "!!! MONSTER ATTACK! Dealt " << result.damage << " damage. Player HP: "
                         << player_->getHealthPercent() << "% !!!" << std::endl;
                } else {
                    aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
                }
            } else {
                aout << "COMBAT: Monster attack whiffed - player out of melee range (dist="
                     << sqrtf(dx * dx + dz * dz) << ", playerPos=(" << playerPos_.x << "," << playerPos_.z << "))" << std::endl;
            }
        }
    }

    // Update Dust Particles
    for (auto& d : activeDust_) {
        d.pos.x += d.vel.x * deltaTime;
        d.pos.y += d.vel.y * deltaTime;
        d.pos.z += d.vel.z * deltaTime;
        d.life -= deltaTime;
    }
    activeDust_.erase(std::remove_if(activeDust_.begin(), activeDust_.end(), [](const DustParticle& d){ return d.life <= 0; }), activeDust_.end());

    // Update Loot Particles
    for (auto& lp : activeLootParticles_) {
        lp.pos.x += lp.vel.x * deltaTime;
        lp.pos.y += lp.vel.y * deltaTime;
        lp.pos.z += lp.vel.z * deltaTime;
        lp.vel.y -= 9.8f * deltaTime; // Gravity
        float floorY = groundHeight(lp.pos.x, lp.pos.z);
        if (lp.pos.y < floorY) { lp.pos.y = floorY; lp.vel.x *= 0.5f; lp.vel.z *= 0.5f; lp.vel.y = 0; }
        lp.life -= deltaTime;
    }
    activeLootParticles_.erase(std::remove_if(activeLootParticles_.begin(), activeLootParticles_.end(), [](const LootParticle& lp){ return lp.life <= 0; }), activeLootParticles_.end());

    for (auto& dt : activeDamageTexts_) {
        if (!dt.active) continue;
        dt.timer -= deltaTime;
        dt.pos.y += 1.0f * deltaTime;
        if (dt.timer <= 0) dt.active = false;
    }

    // Update Projectiles
    for (auto& p : activeProjectiles_) {
        if (!p.active) continue;

        Vector3 dir = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
        float dist = sqrtf(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);

        if (dist < 0.5f) {
            p.active = false;
            processHit(p.damage, p.specialEffect, p.skillName, p.isHeavy);
        } else {
            p.pos.x += (dir.x / dist) * p.speed * deltaTime;
            p.pos.y += (dir.y / dist) * p.speed * deltaTime;
            p.pos.z += (dir.z / dist) * p.speed * deltaTime;
        }
    }

    if (!models_.empty()) {
        float viewProjection[16];
        Utility::multiplyMatrices(viewProjection, camera_->getProjectionMatrix(), camera_->getViewMatrix());

        // 1. Draw Ground - all three terrains draw every frame now (open
        // world, not one-stage-at-a-time instancing), each at its own
        // world position (see the terrain-transform comments at the top of
        // this file for how forest/tundra/swamp are laid out side by side).
        //
        // forest_stage.glb's source bounding box is Y:[-0.432, 0.432] (near-perfectly
        // symmetric), which strongly suggests the walkable top surface sits at the
        // model's original y=0. GLBLoader normalizes every model's *lowest* point to
        // local y=0 (right for characters, whose feet are their lowest point), so
        // here that maps the walkable surface to local y = -minY * (2/height) ~= 1.0
        // pre-scale. kForestTerrainScale below is applied both to the render scale
        // and to this offset so they stay in sync - if the island still looks
        // mis-leveled with the player, this offset is the one number to retune.
        //
        // Scale was 9.0 originally, but geometry inspection showed that scale
        // put the mesh's baked-in decorative trees at 2.4-3.7 world units tall
        // right at the player/enemy's fixed play position (x=0, z=[-5,5]) -
        // taller than the ~1.9-unit-tall characters, so they visually swallowed
        // them from the isometric camera angle. 5.0 brings the tallest nearby
        // tree down to ~2.1 units, close to character height, while keeping a
        // reasonably sized backdrop. kForestTerrainScale/kForestSurfaceOffset
        // now live at file scope (top of this file) so groundHeight()
        // can share them - characters/loot used to render at a flat y=0 while
        // this terrain undulates well above that, making them look buried in
        // the ground; groundHeight() below fixes that per-position.
        // Base world floor, covering the whole open world (kWorldBounds*)
        // so the walkable gaps *between* forest/tundra/swamp - which have
        // no terrain mesh of their own - aren't just empty void under the
        // player's feet. Drawn first/lowest (top surface ~Y=-0.9, matching
        // the old no-terrain-loaded fallback's positioning below) so the
        // three real terrain meshes simply draw over/above it wherever
        // they actually cover the ground.
        // cube.obj spans -0.5..0.5 per axis, so scale is the *full* extent, not
        // a half-extent - {92, .., 26} here is what actually reaches every edge
        // of kWorldBounds (X:[-46,46], Z:[-14,12] centered on this cube's
        // position z=-1) rather than only half that reach.
        renderModel(models_[MODEL_GROUND], viewProjection, {0, kBaseFloorCenterY, -1}, {0, 0, 0}, {92, kBaseFloorThickness, 26});

        if (forestStageModel_) {
            renderModel(*forestStageModel_, viewProjection, {0, -kForestSurfaceOffset, kForestTerrainWorldZ}, {0, 0, 0},
                        {kForestTerrainScale, kForestTerrainScale, kForestTerrainScale});
        }
        if (tundraStageModel_) {
            renderModel(*tundraStageModel_, viewProjection, {kTundraTerrainWorldX, -kTundraSurfaceOffset, kTundraTerrainWorldZ}, {0, 0, 0},
                        {kTundraTerrainScale, kTundraTerrainScale, kTundraTerrainScale});
        }
        if (swampStageModel_) {
            renderModel(*swampStageModel_, viewProjection, {kSwampTerrainWorldX, -kSwampSurfaceOffset, kSwampTerrainWorldZ}, {0, 0, 0},
                        {kSwampTerrainScale, kSwampTerrainScale, kSwampTerrainScale});
        }

        // 1b. Draw Props
        for (const auto& prop : currentZone_.props) {
            renderModel(models_[MODEL_PROP], viewProjection, prop.pos, {0,0,0}, prop.scale);
        }

        // 1c. Stage 1 (Orc Forest) landmark: an ornate standing panel/monument
        // (gold/silver/stone, ~0.5 wide x 2 tall x 0.16 thick once normalized -
        // a tall thin slab, not a building) planted near the player's path.
        if (currentStageIndex_ == 1 && medievalPropModel_) {
            // GLBLoader anchors every model's feet/base at local y=0, same as
            // the player/enemy meshes; groundHeight() places that base
            // on the actual (undulating) terrain surface at this spot instead
            // of assuming a flat y=0.
            renderModel(*medievalPropModel_, viewProjection, {-4, groundHeight(-4, -2), -2}, {0, 0, 0}, {1.3f, 1.3f, 1.3f});
        }

        // 2. Draw Player (Always visible in both states)
        Vector3 playerRot = {0, 0, 0};
        Vector3 playerScale = {0.8f, 1.5f, 0.5f};
        Vector3 playerRenderPos = playerGroundedPos; // computed above, also drives the camera follow

        if (dodgeTimer_ > 0) {
            playerRenderPos.z -= 1.0f;
            playerScale.y = 1.0f;
        } else if (rollTimer_ > 0) {
            playerRot.x = rollTimer_ * 720.0f;
            playerScale = {0.8f, 0.8f, 0.8f};
        }

        // Status/hit tinting - hit-flash (white, brief) takes priority over
        // a standing status tint (bleed/burn) since it's the more urgent
        // signal; values above 1.0 blow the channel out toward white once
        // clamped at the framebuffer (see uTintColor in the fragment shader).
        Vector4 playerTint = {1.0f, 1.0f, 1.0f, 1.0f};
        if (playerHitTimer_ > 0.0f) {
            float flash = playerHitTimer_ / kHitFlashDuration;
            playerTint = {1.0f + flash * 2.5f, 1.0f + flash * 2.5f, 1.0f + flash * 2.5f, 1.0f};
        } else if (player_ && player_->getEffects().hasEffect(EffectType::BURN)) {
            playerTint = {1.3f, 0.55f, 0.35f, 1.0f};
        } else if (player_ && player_->getEffects().hasEffect(EffectType::BLEED)) {
            playerTint = {1.3f, 0.4f, 0.4f, 1.0f};
        }

        const SkeletalModel* pSkel = currentPlayerSkeletal();
        if (pSkel) {
            const std::string& clip = playerAnim_.oneShot.empty() ? playerAnim_.clip : playerAnim_.oneShot;
            float time = playerAnim_.oneShot.empty() ? playerAnim_.time : playerAnim_.oneShotTime;
            Model skinned = pSkel->buildSkinnedModel(clip, time);
            renderModel(skinned, viewProjection, playerRenderPos, playerRot, {0.95f, 0.95f, 0.95f}, playerTint);
        } else {
            const Model* pMesh = currentPlayerModel();
            if (pMesh) {
                renderModel(*pMesh, viewProjection, playerRenderPos, playerRot, {0.95f, 0.95f, 0.95f}, playerTint);
            } else {
                // Fallback assembled form
                renderModel(models_[MODEL_PLAYER_BODY], viewProjection, playerRenderPos, playerRot, playerScale);
                Vector3 playerHeadPos = playerRenderPos;
                playerHeadPos.y += (playerScale.y * 0.5f) + 0.25f;
                renderModel(models_[MODEL_PLAYER_HEAD], viewProjection, playerHeadPos, playerRot, {0.5f, 0.5f, 0.5f});
            }
        }

        if (state_ == GameState::BASE) {
            // 3. Draw Settlement NPCs
            float xOffset = -4.0f;
            for (const auto& npc : currentZone_.settlementNPCs) {
                renderModel(models_[MODEL_NPC_BODY], viewProjection, {xOffset, 0, -2}, {0, 0, 0}, {0.5f, 1.2f, 0.5f});
                xOffset += 2.0f;
            }
        } else {
            // 4. Draw Enemy (Combat Mode)
            if (currentMonster_) {
                float pulse = (monsterHitTimer_ > 0) ? 1.2f : 1.0f;
                float deathShrink = isMonsterDying_ ? monsterDeathTimer_ : 1.0f;

                Vector3 enemyBasePos = {0, groundHeight(0, -5), -5};

                // Race recolor, boosted toward white while the hit-flash
                // timer is running - same priority order as playerTint.
                Vector4 enemyTint = enemyRaceTint(currentMonsterRace_);
                if (monsterHitTimer_ > 0.0f) {
                    float flash = monsterHitTimer_ / kHitFlashDuration;
                    enemyTint = {enemyTint.r + flash * 2.5f, enemyTint.g + flash * 2.5f, enemyTint.b + flash * 2.5f, enemyTint.a};
                }

                const SkeletalModel* eSkel = currentEnemySkeletal();
                Vector3 enemyPulseScale = {1.0f * deathShrink * pulse, 1.0f * deathShrink * pulse, 1.0f * deathShrink * pulse};
                if (eSkel) {
                    const std::string& clip = enemyAnim_.oneShot.empty() ? enemyAnim_.clip : enemyAnim_.oneShot;
                    float time = enemyAnim_.oneShot.empty() ? enemyAnim_.time : enemyAnim_.oneShotTime;
                    Model skinned = eSkel->buildSkinnedModel(clip, time);
                    renderModel(skinned, viewProjection, enemyBasePos, {0, 0, 0}, enemyPulseScale, enemyTint);
                } else if (const Model* eMesh = currentEnemyModel()) {
                    renderModel(*eMesh, viewProjection, enemyBasePos, {0, 0, 0}, enemyPulseScale, enemyTint);
                } else {
                    // Fallback assembled form
                    float classSize = 1.0f;
                    switch (currentMonster_->getMonsterClass()) {
                        case MonsterClass::ELITE: classSize = 1.15f; break;
                        case MonsterClass::CAPTAIN: classSize = 1.3f; break;
                        case MonsterClass::COMMANDER: classSize = 1.5f; break;
                        case MonsterClass::GENERAL: classSize = 1.75f; break;
                        default: break;
                    }
                    Vector3 enemyScale = {1.5f * pulse * deathShrink * classSize, 2.0f * pulse * deathShrink * classSize, 1.5f * pulse * deathShrink * classSize};
                    Vector3 enemyPos = enemyBasePos;
                    renderModel(models_[MODEL_ENEMY_BODY], viewProjection, enemyPos, {0, 0, 0}, enemyScale);

                    Vector3 enemyHeadPos = enemyPos;
                    enemyHeadPos.y += (enemyScale.y * 0.5f) + 0.4f * deathShrink;
                    renderModel(models_[MODEL_ENEMY_HEAD], viewProjection, enemyHeadPos, {0, 0, 0}, {0.8f * pulse * deathShrink, 0.8f * pulse * deathShrink, 0.8f * pulse * deathShrink});
                }
            }

            // 4b. Draw Squad (extra wave members waiting to become the
            // active target - see spawnMonster()). Same rigged/animated Orc
            // model as currentMonster_ (falling back to the static mesh only
            // if the rig failed to load), race-tinted, no hit-flash/
            // death-shrink since they aren't attackable yet.
            for (const auto& squadMember : squadMonsters_) {
                if (orcSkeletalModel_) {
                    const std::string& clip = squadMember.anim.oneShot.empty() ? squadMember.anim.clip : squadMember.anim.oneShot;
                    float time = squadMember.anim.oneShot.empty() ? squadMember.anim.time : squadMember.anim.oneShotTime;
                    Model skinned = orcSkeletalModel_->buildSkinnedModel(clip, time);
                    renderModel(skinned, viewProjection, squadMember.pos, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, enemyRaceTint(squadMember.race));
                } else if (const Model* sMesh = orcModel_.get()) {
                    renderModel(*sMesh, viewProjection, squadMember.pos, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, enemyRaceTint(squadMember.race));
                }
            }

            // Draw Sub-Map Entrance if active
            if (subMapActive_) {
                renderModel(models_[MODEL_SUBMAP], viewProjection, subMapPos_, {0,0,0}, {2.0f, 0.1f, 2.0f}); // Trapdoor look
            }
        }

        // 4. Draw Projectiles
        for (const auto& p : activeProjectiles_) {
            if (p.active) {
                renderModel(models_[p.isMagic ? MODEL_MAGIC_PROJECTILE : MODEL_PROJECTILE], viewProjection, p.pos, {0,0,0}, {0.2f, 0.2f, 0.2f});
            }
        }

        // 5. Draw Damage Texts (as small floating cubes)
        for (const auto& dt : activeDamageTexts_) {
            if (dt.active) {
                renderModel(models_[MODEL_DAMAGE_TEXT], viewProjection, dt.pos, {0,0,0}, {0.1f, 0.1f, 0.1f});
            }
        }

        // 6. Draw Dust (Exploding Monster)
        for (const auto& d : activeDust_) {
            renderModel(models_[MODEL_DUST], viewProjection, d.pos, {0,0,0}, {0.05f, 0.05f, 0.05f});
        }

        // 6b. Draw Loot Pop
        for (const auto& lp : activeLootParticles_) {
            renderModel(models_[lp.isGold ? MODEL_LOOT_GOLD : MODEL_LOOT_STONE], viewProjection, lp.pos, {0,0,0}, {0.1f, 0.1f, 0.1f});
        }

        // 7. Level Up Burst (Diablo-style pillar of light)
        if (playerLevelUpTimer_ > 0) {
            float beamScale = playerLevelUpTimer_ * 5.0f;
            renderModel(models_[MODEL_BEAM], viewProjection, playerPos_, {0,0,0}, {1.0f * beamScale, 10.0f, 1.0f * beamScale}); // Light beam
        }
    }

    eglSwapBuffers(display_, surface_);
    updateUI();
}

void Renderer::renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    float modelMatrix[16];
    Utility::buildModelMatrix(modelMatrix, pos, rot, scale);

    float mvp[16];
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);

    shader_->activate();
    shader_->setProjectionMatrix(mvp);
    shader_->setTintColor(tint.r, tint.g, tint.b, tint.a);
    shader_->drawModel(model);
}

void Renderer::spawnMonster() {
    // player_ guard: startHordeMode()/enterStage() can be reached (e.g. the
    // HUD's Gauntlet button/tab) before initializeCharacter() has ever run,
    // in which case player_ is still null - this used to dereference it
    // unconditionally a few lines down (Monster's constructor takes
    // Character&), crashing with a null pointer dereference in
    // Character::getMaxHealth() via Monster::calculateScaling().
    if (state_ != GameState::COMBAT || !player_) return;

    // Escalating class rotation - Commander/General only start showing up on longer
    // Gauntlet runs, since horde mode's wave count climbs indefinitely.
    MonsterClass mc = MonsterClass::FOOT_SOLDIER;
    if (currentWave_ % 20 == 0) mc = MonsterClass::GENERAL;
    else if (currentWave_ % 10 == 0) mc = MonsterClass::COMMANDER;
    else if (currentWave_ % 5 == 0) mc = MonsterClass::CAPTAIN;
    else if (currentWave_ % 3 == 0) mc = MonsterClass::ELITE;

    // Sub-map encounters are a one-off "guardian" fight, tougher than
    // whatever the wave cycle would otherwise spawn.
    if (inSubMap_) mc = (MonsterClass)std::min((int)MonsterClass::GENERAL, (int)mc + 1);

    // ORC is the default/Orc Forest race - the only enemy with a dedicated
    // rig/mesh (see currentEnemyModel()/currentEnemySkeletal()). Every other
    // race shares that same Orc mesh with just a color tint, so using one
    // of them here would still look like an orc on screen despite a
    // different race name/log line - stick with the one race whose name
    // actually matches what's rendered.
    MonsterRace race = MonsterRace::ORC;
    if (currentStageIndex_ > 1) {
        if (currentZone_.env == EnvironmentType::SANDY_DESERT) race = MonsterRace::CAEL_HARAN;
        else if (currentZone_.env == EnvironmentType::FIERY_CITADEL) race = MonsterRace::DEMON;
        else if (currentStageIndex_ == 4) race = MonsterRace::FALLEN;
    }

    currentMonster_ = std::make_unique<Monster>(race, mc, currentWave_, *player_);
    currentMonsterRace_ = race;

    // 4 concurrent rigged orcs per wave: currentMonster_ above is always the
    // interactive target; the other 3 stand nearby as squadMonsters_ (fully
    // rigged/animated, same as currentMonster_ - see the anim advance in
    // render()) and get promoted into currentMonster_ one at a time as each
    // kill clears (see the isMonsterDying_ handling in render()). Sub-map
    // guardian fights stay a single one-off encounter.
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        squadMonsters_.clear();
        if (!inSubMap_) {
            static constexpr Vector3 kSquadOffsets[] = {{-2.5f, 0, -5.5f}, {2.5f, 0, -4.5f}, {0.0f, 0, -6.5f}};
            for (Vector3 pos : kSquadOffsets) {
                pos.y = groundHeight(pos.x, pos.z);
                SquadMonster member{std::make_unique<Monster>(race, MonsterClass::FOOT_SOLDIER, currentWave_, *player_), race, pos};
                member.anim.time = (float)(rand() % 100) / 100.0f * 1.5f; // stagger idle phase so they don't move in lockstep
                squadMonsters_.push_back(std::move(member));
            }
        }
    }

    static const char* kRaceNames[] = {"Beast-Men", "Cael-Haran", "Hren-Dar", "Demon", "Fallen", "Angelic", "Human", "Lizard-Men", "Orc"};
    static const char* kClassNames[] = {"Foot Soldier", "Elite", "Captain", "Commander", "General"};
    aout << "--- WAVE " << currentWave_ << ": " << kClassNames[(int)mc] << " " << kRaceNames[(int)race]
         << " appeared! (HP: " << currentMonster_->getHealth() << ", XP: " << currentMonster_->getXPReward()
         << ", +" << squadMonsters_.size() << " squad) ---" << std::endl;
}


void Renderer::spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic, const std::string& specialEffect, Element element, const std::string& skillName, bool isHeavy) {
    activeProjectiles_.push_back({start, target, 20.0f, damage, true, isMagic, element, specialEffect, skillName, isHeavy});
}

void Renderer::processHit(float damage, const std::string& specialEffect, const std::string& skillName, bool isHeavy) {
    // isMonsterDying_ guard: without it, landing another hit during the
    // ~1s death animation re-enters the isDead() branch below on an
    // already-dead monster - re-granting XP/loot/kills every hit and
    // re-resetting monsterDeathTimer_, which (with fast enough input) can
    // stall it at 1.0 forever and freeze the wave/squad from ever advancing.
    if (!currentMonster_ || isMonsterDying_) return;

    currentMonster_->takeDamage(damage);
    monsterHitTimer_ = kHitFlashDuration;
    triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");

    // Add "Damage Text" proxy (a small cube that floats up)
    activeDamageTexts_.push_back({damage, {0.0f, 2.5f, -5.0f}, 1.0f, true});

    if (!specialEffect.empty()) aout << "COMBAT: " << specialEffect << std::endl;
    aout << "COMBAT: HIT! Damage: " << damage << " Monster HP: " << currentMonster_->getHealth() << std::endl;

    if (player_ && !skillName.empty()) player_->addCombatSkillExperience(skillName, 5.0f, isHeavy);

    if (currentMonster_->isDead()) {
        aout << "--- MONSTER DEFEATED! ---" << std::endl;
        isMonsterDying_ = true;
        monsterDeathTimer_ = 1.0f;

        grantKillRewards(skillName, isHeavy);
    }
}

void Renderer::grantKillRewards(const std::string& skillName, bool isHeavy) {
    if (!player_ || !currentMonster_) return;

    if (!skillName.empty()) player_->addCombatSkillExperience(skillName, 10.0f, isHeavy);

    // Spawn Dust Particles - grounded at the monster's actual death spot
    // rather than a flat y, so they don't pop out of thin air above/below
    // the visible (undulating) forest terrain.
    float deathGroundY = groundHeight(0, -5);
    for (int i = 0; i < 30; ++i) {
        Vector3 vel = { (float)(rand()%100-50)/20.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/20.0f };
        activeDust_.push_back({ {0, deathGroundY + 1, -5}, vel, 1.0f });
    }

    auto drops = LootSystem::generateLoot(*currentMonster_, player_->getLuckLevel(), player_->getAppraisalLevel());
    player_->addLoot(drops);
    player_->incrementKills();
    aout << "[KILLS: " << player_->getMonsterKills() << "]" << std::endl;

    int levelBeforeXP = player_->getLevel();
    float xpReward = currentMonster_->getXPReward();
    player_->addOverallExperience(xpReward);
    aout << "XP GAINED: " << xpReward << " (" << player_->getExperience() << "/" << player_->getXPToNextLevel()
         << " to Level " << (player_->getLevel() + 1) << ")" << std::endl;
    if (player_->getLevel() > levelBeforeXP) {
        aout << "!!! LEVEL UP! Now Level " << player_->getLevel() << " - " << player_->getSkillPoints()
             << " skill points available !!!" << std::endl;
    }

    // Check for coincidental completion
    if (currentWave_ % 5 == 0) player_->getQuestManager().onPlayerKilledBoss("Mini Boss");
    if (drops.gold > 50) player_->getQuestManager().onPlayerObtainedItem("locket_01");

    aout << "LOOT DROPPED: " << drops.gold << " Gold, " << drops.stoneCount << " Mana Stones." << std::endl;

    // Spawn Loot Particles
    for (int i = 0; i < 10; ++i) {
        Vector3 vel = { (float)(rand()%100-50)/30.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/30.0f };
        activeLootParticles_.push_back({ {0, deathGroundY + 0.5f, -5}, vel, 2.0f, (i < 5) });
    }
}

void Renderer::handleNPCTalk(int npcIndex) {
    if (!player_) return;
    if (npcIndex >= 0 && npcIndex < currentZone_.settlementNPCs.size()) {
        const auto& npc = currentZone_.settlementNPCs[npcIndex];
        if (npc.role == NPC::Role::QUEST_GIVER) {
            std::string text = player_->getQuestManager().getNPCDialogue(npc.questId);
            aout << "NPC DIALOGUE (" << npc.name << "): " << text << std::endl;
            player_->getQuestManager().advanceQuest(npc.questId);
        } else if (npc.role == NPC::Role::SHOP) {
            aout << "NPC (" << npc.name << "): OPENING SHOP" << std::endl;
            // handleNPCTalk() runs on the input thread (via handleTap()/
            // handleInput()), not the render thread that owns env_ (set in
            // updateUI() via AttachCurrentThread) - reusing that stale env_
            // here crashes with "JNI calls without being attached" the
            // first time a Shop/Blacksmith NPC is tapped. Attach this
            // thread properly instead, same as updateUI()/handlePlayerDeath().
            JNIEnv *env;
            app_->activity->vm->AttachCurrentThread(&env, nullptr);
            jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
            jmethodID methodID = env->GetMethodID(clazz, "openShopUI", "()V");
            if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
        } else if (npc.role == NPC::Role::BLACKSMITH) {
            aout << "NPC (" << npc.name << "): OPENING FORGE" << std::endl;
            JNIEnv *env;
            app_->activity->vm->AttachCurrentThread(&env, nullptr);
            jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
            jmethodID methodID = env->GetMethodID(clazz, "openForgeUI", "()V");
            if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
        } else if (npc.role == NPC::Role::HEALER) {
            aout << "NPC (" << npc.name << "): I have restored your vitality." << std::endl;
            player_->restoreAll();
        }
    }
}

void Renderer::handleMove(float dx, float dy) {
    if (state_ == GameState::BASE || state_ == GameState::COMBAT) {
        playerPos_.x += dx * 0.1f;
        playerPos_.z += dy * 0.1f;
        clampToMapBounds(playerPos_);
    }
}

void Renderer::handleAttack(bool isHeavy, long long durationMs) {
    if (state_ != GameState::COMBAT || !currentMonster_) return;

    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

    // Parry Logic: 150ms window around the monster's attack, one parry per
    // monster attack. This was a +-500ms window (1s out of every 3s
    // monsterAttackCooldown_ - a third of the whole fight) with no
    // per-attack guard, so spamming the attack button reliably triggered
    // "PERFECT PARRY" - skipping real damage - over and over for what's
    // really one monster swing, reported as the stagger playing far too
    // often. +-150ms is still generous for human reflexes (the 5ms this
    // replaced was the unhittable extreme at the other end) but no longer
    // covers a third of the fight, and monsterAttackParried_ makes it a
    // single opportunity per swing instead of every attack landing in the
    // window counting separately.
    long long diff = std::abs(now - lastMonsterAttackTimeMs_);
    if (diff <= 150 && !monsterAttackParried_) {
        monsterAttackParried_ = true;
        aout << "!!! PERFECT PARRY !!! Monster Staggered!" << std::endl;
        monsterHitTimer_ = 1.0f; // Stagger effect
        player_->addSkillExperience("Luck", 4.0f);
        return;
    }

    float baseDmg = player_->getTotalAttack();
    float finalDmg = isHeavy ? baseDmg * 2.5f : baseDmg;

    triggerOneShot(playerAnim_, currentPlayerSkeletal(), "attack");

    // Which skill this swing feeds is decided by the equipped weapon's type
    // (see Item::getWeaponType) - unarmed or an untyped item (e.g. gear from
    // before this system existed) falls back to Athleticism.
    std::string weaponSkill = "Athleticism";
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    if (weapon) {
        switch (weapon->getWeaponType()) {
            case WeaponType::ONE_HANDED: weaponSkill = "One-Handed"; break;
            case WeaponType::TWO_HANDED: weaponSkill = "Two-Handed"; break;
            case WeaponType::RANGED:     weaponSkill = "Ranged"; break;
            default: break;
        }
    }
    player_->addCombatSkillExperience(weaponSkill, 1.0f, isHeavy);
    spawnProjectile(playerPos_, {0, 0, -5}, finalDmg, false, "", Element::NONE, weaponSkill, isHeavy);
    aout << "COMBAT: " << (isHeavy ? "Heavy" : "Fast") << " Attack! Damage: " << finalDmg << std::endl;
}

void Renderer::handleSpell(int index) {
    if (!player_) return;
    auto equippedNames = player_->getEquippedSpells();
    if (index >= 0 && index < equippedNames.size()) {
        const Spell* spell = player_->findSpellByName(equippedNames[index]);
        if (!spell) {
            aout << "COMBAT: Equipped spell '" << equippedNames[index] << "' not found." << std::endl;
            return;
        }

        if (!player_->canCastSpell(*spell)) {
            aout << "COMBAT: Not enough mana to cast " << spell->name << "!" << std::endl;
            return;
        }

        player_->castSpell(*spell);

        if (spell->isWard) {
            // Defensive Magic's XP comes from setWard() itself (+1 out of
            // combat / +8 in combat, on the activation edge) rather than the
            // generic elemental cast-XP below, and a ward has no
            // projectile/damage - it just raises the player's guard.
            player_->setWard(spell->element, true, state_ == GameState::COMBAT);
            aout << "COMBAT: Ward raised!" << std::endl;
            return;
        }

        // "Using the skill on its own" - awarded on every successful cast,
        // independent of whether it goes on to hit/kill anything below.
        // Fire/Water/Wind/Earth route straight into that element's
        // Offensive branch tree now (see Character::routeMigratedSkillExperience()).
        std::string elementSkill = MagicSystem::getElementName(spell->element);
        player_->addSkillExperience(elementSkill, 1.0f);

        if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
            auto result = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, *spell);
            spawnProjectile(playerPos_, {0, 0, -5}, result.damage, true, result.specialEffect, spell->element, elementSkill);
            aout << "COMBAT: Casting " << spell->name << "! (" << result.damage << " incoming damage)" << std::endl;
        } else {
            aout << "COMBAT: Casting " << spell->name << " (no target)" << std::endl;
        }
    } else {
        aout << "INPUT: Empty spell slot " << index << ". Opening skill tree." << std::endl;
        // In a real app, we'd trigger a UI change here via JNI or return a flag
    }
}

void Renderer::handleDodge() {
    if (!player_) return;
    // consumeStamina() previously had no caller at all despite the "dodge/roll
    // gate" comment on it in Character.h - dodge/roll were free and stamina
    // only ever regenerated. This is what actually makes it a gate, and what
    // lets Athleticism's stamina-depletion XP (see Character::consumeStamina)
    // ever fire.
    constexpr float kDodgeStaminaCost = 30.0f;
    if (!player_->consumeStamina(kDodgeStaminaCost)) {
        aout << "INPUT: Not enough stamina to dodge!" << std::endl;
        return;
    }
    aout << "INPUT: Executing Dodge!" << std::endl;
    dodgeTimer_ = 0.3f; // 0.3s dash
    player_->addSkillExperience("Luck", 1.0f);
}

void Renderer::handleRoll() {
    if (!player_) return;
    constexpr float kRollStaminaCost = 40.0f;
    if (!player_->consumeStamina(kRollStaminaCost)) {
        aout << "INPUT: Not enough stamina to roll!" << std::endl;
        return;
    }
    aout << "INPUT: Executing Roll!" << std::endl;
    rollTimer_ = 0.5f; // 0.5s roll
}

void Renderer::toggleSpellEquip(const std::string& skillName) {
    if (!player_) return;
    if (player_->isSpellEquipped(skillName)) {
        player_->unequipSpell(skillName);
        aout << "SKILL TREE: Unequipped " << skillName << std::endl;
    } else {
        if (player_->equipSpell(skillName)) {
            aout << "SKILL TREE: Equipped " << skillName << std::endl;
        } else {
            aout << "SKILL TREE: Slots full! Cannot equip " << skillName << std::endl;
        }
    }
}

std::vector<std::string> Renderer::getEquippedSpells() {
    if (!player_) return {};
    return player_->getEquippedSpells();
}

bool Renderer::areSpellSlotsFull() {
    if (!player_) return false;
    return player_->areSpellSlotsFull();
}

std::vector<std::string> Renderer::getKnownSpellNames() {
    if (!player_) return {};
    return player_->getKnownSpellNames();
}

void Renderer::buyMap() {
    if (player_) {
        player_->getMap().revealAll();
        aout << "SHOP: Map purchased! Zone revealed." << std::endl;
    }
}

std::vector<std::string> Renderer::getShopItems() {
    if (!player_) return {};
    std::vector<std::string> lines;
    for (const auto& item : ShopSystem::getMerchantInventory(player_->getRank())) {
        int price = ShopSystem::calculatePrice(item.basePrice, player_->getRank());
        lines.push_back(item.name + " - " + std::to_string(price) + "g");
    }
    return lines;
}

bool Renderer::buyShopItem(int index) {
    if (!player_) return false;
    auto stock = ShopSystem::getMerchantInventory(player_->getRank());
    if (index < 0 || index >= stock.size()) return false;

    const auto& item = stock[index];
    int price = ShopSystem::calculatePrice(item.basePrice, player_->getRank());
    if (!player_->spendGold(price)) {
        aout << "SHOP: Not enough gold for " << item.name << " (need " << price << ")" << std::endl;
        return false;
    }

    if (item.name == "Healing Potion") {
        player_->restoreAll();
    } else if (item.name == "Mana Stone (Common)") {
        player_->grantManaStone(ManaStoneRank::COMMON, 1);
    } else if (item.name == "Zone Map (Reveal)") {
        player_->getMap().revealAll();
    } else if (item.name == "Steel Ingot") {
        player_->addMetal(MetalType::STEEL, 1);
    } else if (item.name == "Orichalcum Ore") {
        player_->addMetal(MetalType::ORICHALCUM, 1);
    } else if (item.name == "Titanium Plate") {
        player_->addMetal(MetalType::TITANIUM, 1);
    }

    aout << "SHOP: Purchased " << item.name << " for " << price << "g (" << player_->getGold() << "g remaining)" << std::endl;
    return true;
}

std::string Renderer::monsterDisplayName() const {
    switch (currentMonsterRace_) {
        case MonsterRace::ORC:        return "Orc Raider";
        case MonsterRace::LIZARD_MEN: return "Lizardkin Raider";
        case MonsterRace::BEAST_MEN:  return "Beastkin Skirmisher";
        case MonsterRace::DEMON:      return "Demon Enforcer";
        case MonsterRace::ANGELIC:    return "Celestial Guardian";
        default: return "Rift Invader";
    }
}

void Renderer::applyMonsterAttack() {
    if (!player_ || !currentMonster_) return;
    auto result = CombatSystem::calculateMonsterAttack(*currentMonster_, *player_);
    if (result.damage > 0) {
        player_->takeDamage(result.damage);
        playerHitTimer_ = kHitFlashDuration;
        aout << "!!! MONSTER ATTACK! Dealt " << result.damage << " damage. Player HP: "
             << player_->getHealthPercent() << "% !!!" << std::endl;
    } else {
        aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
    }
}

std::string Renderer::getMinesInfoText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "--- LIBERATED MINES ---\n";
    for (const auto& [type, mine] : player_->getMines()) {
        std::string metalName;
        switch (type) {
            case MetalType::IRON: metalName = "Iron"; break;
            case MetalType::STEEL: metalName = "Steel"; break;
            case MetalType::ORICHALCUM: metalName = "Orichalcum"; break;
            case MetalType::TITANIUM: metalName = "Titanium"; break;
            case MetalType::ADAMANTIUM: metalName = "Adamantium"; break;
            default: metalName = "Unknown"; break;
        }
        if (mine.liberated) {
            ss << metalName << " Mine: " << mine.activeMiners << " miner(s) (" << mine.productionRate << "/hr each)\n";
        } else {
            ss << metalName << " Mine: Locked\n";
        }
    }
    ss << "\n[TAP TO HIRE AN IRON MINER - 500g]";
    return ss.str();
}

std::string Renderer::getMissionsInfoText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "--- ACTIVE MISSIONS ---\n";
    if (player_->getActiveMissions().empty()) {
        ss << "None dispatched.\n\n--- AVAILABLE ---\n";
        for (const auto& m : ManagementSystem::getAvailableMissions()) {
            ss << m.name << ": " << m.durationHours << "hr, " << (int)(m.successChance * 100) << "% success\n";
        }
        ss << "\n[TAP TO DISPATCH FIRST AVAILABLE MISSION]";
    } else {
        for (const auto& am : player_->getActiveMissions()) {
            ss << am.mission.name << ": in progress\n";
        }
    }
    return ss.str();
}

void Renderer::hireIronMiner() {
    if (player_) player_->hireMiner(MetalType::IRON);
}

void Renderer::dispatchFirstMission() {
    if (player_) player_->dispatchMission(0);
}

int Renderer::getPlayerGold() {
    if (!player_) return 0;
    return player_->getGold();
}

std::string Renderer::getRankInfoText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "--- MILITARY RANK ---\n";
    ss << "Rank: " << ManagementSystem::getRankName(player_->getRank()) << "\n";
    ss << "Salary: " << (int)ManagementSystem::getSalary(player_->getRank()) << "g/hr\n";
    ss << "Level: " << player_->getLevel() << "\n";
    ss << "Monster Kills: " << player_->getMonsterKills() << "\n";
    ss << "Equipment Score: " << (int)player_->getEquipmentScore() << "\n";
    return ss.str();
}

std::string Renderer::getSquadInfoText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "--- YOUR SQUAD ---\n";
    if (player_->getSquad().empty()) {
        ss << "No squad members recruited.\n\n[TAP TO RECRUIT A RIFT SCOUT]";
    } else {
        for (const auto& npc : player_->getSquad()) {
            ss << npc.name << " (Lv." << npc.level << ", Power " << (int)npc.power << ")\n";
        }
        ss << "\n[TAP TO RECRUIT ANOTHER]";
    }
    return ss.str();
}

void Renderer::recruitTestSquadMember() {
    if (player_) player_->addSquadMember({"Rift Scout", player_->getLevel(), 50.0f});
}

std::string Renderer::getSkillTreeHeaderText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "Level " << player_->getLevel() << "  ·  XP " << (int)player_->getExperience() << "/"
       << (int)player_->getXPToNextLevel() << "  ·  Skill Points: " << player_->getSkillPoints();
    return ss.str();
}

std::vector<std::string> Renderer::getSkillsInfo() {
    if (!player_) return {};
    std::vector<std::string> lines;
    for (const auto& [name, skill] : player_->getSkills()) {
        // Fire's 15 tiered nodes (see SkillTreeData.h) have their own
        // dedicated tree screen/JNI call (getFireTreeInfo()) instead of
        // showing up in this flat legacy list.
        if (SkillTreeData::findNode(name)) continue;
        std::stringstream ss;
        ss << name << "|" << skill->getLevel() << "|" << skill->getMasteryLimit();
        lines.push_back(ss.str());
    }
    return lines;
}

namespace {
    // Shared by every tree screen (Fire/Water/Wind/Earth's 3-branch trees,
    // and every weapon/utility singular chain) - one line per node:
    // name|level|cap|branch|tier|prerequisite|xpProgressPercent|unlocked|tierName
    // tierName is included directly (rather than making Kotlin re-derive it
    // from `kind`) since Novice/Apprentice/Adept/... (elements), Recruit/
    // Fighter/Warrior/... (weapons), and Novice/Apprentice/Journeyman/...
    // (utility) all share the same tier *indices* but different names.
    template<size_t N>
    std::vector<std::string> buildTreeInfoLines(Character* player, const std::array<SkillTreeData::SkillNode, N>& tree, SkillTreeData::TreeKind kind) {
        std::vector<std::string> lines;
        const char* const* tierNames = SkillTreeData::tierNamesFor(kind);
        for (const auto& node : tree) {
            int level = player->getSkillLevel(node.name);
            const auto* prereq = SkillTreeData::findPrerequisiteNode(node);
            bool unlocked = !prereq || player->getSkillLevel(prereq->name) >= SkillTreeData::kPrerequisiteLevel;
            float xpProgress = 0.0f;
            if (player->getSkills().count(node.name)) xpProgress = player->getSkills().at(node.name)->getXPProgress();

            std::stringstream ss;
            ss << node.name << "|" << level << "|" << SkillTreeData::kTierCaps[node.tier]
               << "|" << (int)node.branch << "|" << node.tier << "|" << node.prerequisite
               << "|" << (int)(xpProgress * 100.0f) << "|" << (unlocked ? 1 : 0)
               << "|" << tierNames[node.tier];
            lines.push_back(ss.str());
        }
        return lines;
    }
}

std::vector<std::string> Renderer::getTreeInfo(const std::string& treeId) {
    if (!player_) return {};
    using namespace SkillTreeData;
    if (treeId == "Fire")  return buildTreeInfoLines(player_.get(), kFireTree, TreeKind::ELEMENT);
    if (treeId == "Water") return buildTreeInfoLines(player_.get(), kWaterTree, TreeKind::ELEMENT);
    if (treeId == "Wind")  return buildTreeInfoLines(player_.get(), kWindTree, TreeKind::ELEMENT);
    if (treeId == "Earth") return buildTreeInfoLines(player_.get(), kEarthTree, TreeKind::ELEMENT);
    if (treeId == "One-Handed") return buildTreeInfoLines(player_.get(), kOneHandedTree, TreeKind::WEAPON);
    if (treeId == "Two-Handed") return buildTreeInfoLines(player_.get(), kTwoHandedTree, TreeKind::WEAPON);
    if (treeId == "Ranged")     return buildTreeInfoLines(player_.get(), kRangedTree, TreeKind::WEAPON);
    if (treeId == "Shield")     return buildTreeInfoLines(player_.get(), kShieldTree, TreeKind::WEAPON);
    if (treeId == "Smithing")       return buildTreeInfoLines(player_.get(), kSmithingTree, TreeKind::UTILITY);
    if (treeId == "Lock picking")   return buildTreeInfoLines(player_.get(), kLockpickingTree, TreeKind::UTILITY);
    if (treeId == "Sneak")          return buildTreeInfoLines(player_.get(), kSneakTree, TreeKind::UTILITY);
    if (treeId == "Cartographer")   return buildTreeInfoLines(player_.get(), kCartographerTree, TreeKind::UTILITY);
    if (treeId == "Appraisal")      return buildTreeInfoLines(player_.get(), kAppraisalTree, TreeKind::UTILITY);
    if (treeId == "Athleticism")    return buildTreeInfoLines(player_.get(), kAthleticismTree, TreeKind::UTILITY);
    if (treeId == "Transfiguration")return buildTreeInfoLines(player_.get(), kTransfigurationTree, TreeKind::UTILITY);
    if (treeId == "Support")        return buildTreeInfoLines(player_.get(), kSupportTree, TreeKind::UTILITY);
    if (treeId == "Summoning")      return buildTreeInfoLines(player_.get(), kSummoningTree, TreeKind::UTILITY);
    if (treeId == "Enchanting")     return buildTreeInfoLines(player_.get(), kEnchantingTree, TreeKind::UTILITY);
    if (treeId == "Alteration")     return buildTreeInfoLines(player_.get(), kAlterationTree, TreeKind::UTILITY);
    return {};
}

void Renderer::investSkillPoint(const std::string& skillName) {
    if (player_) player_->investPoint(skillName);
}

namespace {
    // Fixed display/iteration order for the 6 primary attributes - shared by
    // getAttributesInfo() and investAttributePoint() so the row order the UI
    // shows always matches what a tapped "+" button actually invests in.
    constexpr Attribute kAllAttributes[] = {
        Attribute::ATTACK, Attribute::DEFENSE, Attribute::CONSTITUTION,
        Attribute::DEXTERITY, Attribute::INTELLIGENCE, Attribute::LUCK
    };
}

int Renderer::getAttributePoints() {
    return player_ ? player_->getAttributePoints() : 0;
}

std::vector<std::string> Renderer::getAttributesInfo() {
    if (!player_) return {};
    std::vector<std::string> lines;
    for (auto a : kAllAttributes) {
        lines.push_back(Character::getAttributeName(a) + "|" + std::to_string(player_->getAttributeValue(a)));
    }
    return lines;
}

void Renderer::investAttributePoint(const std::string& attrName) {
    if (!player_) return;
    for (auto a : kAllAttributes) {
        if (Character::getAttributeName(a) == attrName) {
            player_->investAttributePoint(a);
            return;
        }
    }
}

std::vector<std::string> Renderer::getEquipmentSlotsInfo() {
    if (!player_) return {};
    static const std::pair<Slot, const char*> kSlots[] = {
        {Slot::HEAD, "Head"}, {Slot::TORSO, "Chest"}, {Slot::HAND_L, "Gloves"},
        {Slot::HAND_R, "Weapon"}, {Slot::FINGER_R1, "Ring"}, {Slot::FOOT_R, "Boots"}
    };
    std::vector<std::string> lines;
    for (auto& [slot, label] : kSlots) {
        auto item = player_->getEquippedItem(slot);
        lines.push_back(std::string(label) + "|" + (item ? item->getName() : "Empty"));
    }
    return lines;
}

std::string Renderer::getClassSummaryText() {
    if (!player_) return "";
    std::stringstream ss;
    ss << "Level " << player_->getLevel() << "  ·  " << player_->getClassName()
       << "  ·  " << player_->getOrderName();
    return ss.str();
}

std::vector<std::string> Renderer::getForgeMaterialsInfo() {
    if (!player_) return {};
    std::vector<std::string> lines;
    for (int i = 0; i <= (int)MetalType::ADAMANTIUM; ++i) {
        MetalType type = (MetalType)i;
        lines.push_back(Materials::getProperties(type).name + "|" + std::to_string(player_->getMetalCount(type)));
    }
    return lines;
}

std::vector<std::string> Renderer::getForgeStonesInfo() {
    if (!player_) return {};
    static const char* kNames[] = {"Common", "Uncommon", "Rare", "Legendary"};
    std::vector<std::string> lines;
    for (int i = 0; i < 4; ++i) {
        lines.push_back(std::string(kNames[i]) + "|" + std::to_string(player_->getManaStoneCount((ManaStoneRank)i)));
    }
    return lines;
}

std::string Renderer::getForgeWeaponInfo() {
    if (!player_) return "No weapon equipped|0|0";
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    if (!weapon) return "No weapon equipped|0|0";
    std::stringstream ss;
    ss << weapon->getName() << "|" << (int)weapon->getStats().rawDamage << "|" << (int)weapon->getStats().defense;
    return ss.str();
}

bool Renderer::craftWeapon(int metalIndex, int stoneRankIndex, int weaponTypeIndex) {
    if (!player_ || state_ != GameState::BASE) return false;
    if (metalIndex < 0 || metalIndex > (int)MetalType::ADAMANTIUM) return false;
    if (stoneRankIndex < 0 || stoneRankIndex > (int)ManaStoneRank::LEGENDARY) return false;
    if (weaponTypeIndex < 0 || weaponTypeIndex > (int)WeaponType::RANGED) return false;

    MetalType metal = (MetalType)metalIndex;
    ManaStoneRank rank = (ManaStoneRank)stoneRankIndex;
    WeaponType weaponType = (WeaponType)weaponTypeIndex;
    // Flat, simple costs - not balance-tuned, just enough to make crafting
    // actually consume real inventory instead of being free.
    constexpr int kMetalCost = 3;
    constexpr int kStoneCost = 1;
    int goldCost = 100 * (metalIndex + 1);

    if (player_->getMetalCount(metal) < kMetalCost) return false;
    if (player_->getManaStoneCount(rank) < kStoneCost) return false;
    if (!player_->spendGold(goldCost)) return false;

    player_->addMetal(metal, -kMetalCost);
    player_->grantManaStone(rank, -kStoneCost);

    auto newItem = SmithingSystem::createGear(Materials::getProperties(metal).name + " Blade", Slot::HAND_R, metal, kStoneCost, rank, weaponType);
    // Lands in inventory rather than auto-equipping - the player equips it
    // explicitly (equipInventoryItem), same as any looted item.
    player_->addItemToInventory(newItem);
    player_->addSkillExperience("Smithing", 2.0f);
    aout << "SMITHING: Crafted " << newItem->getName() << " and added it to inventory." << std::endl;
    return true;
}

bool Renderer::upgradeEquippedWeapon(int stoneRankIndex) {
    if (!player_ || state_ != GameState::BASE) return false;
    if (stoneRankIndex < 0 || stoneRankIndex > (int)ManaStoneRank::LEGENDARY) return false;

    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    if (!weapon) return false;

    ManaStoneRank rank = (ManaStoneRank)stoneRankIndex;
    constexpr int kStoneCost = 1;
    int goldCost = 500 * (stoneRankIndex + 1);

    if (player_->getManaStoneCount(rank) < kStoneCost) return false;
    if (!player_->spendGold(goldCost)) return false;

    player_->grantManaStone(rank, -kStoneCost);
    SmithingSystem::improveGear(weapon, 1, rank);
    player_->addSkillExperience("Smithing", 5.0f);
    aout << "SMITHING: Upgraded " << weapon->getName() << "!" << std::endl;
    return true;
}

bool Renderer::equipInventoryItem(int index) {
    if (!player_) return false;
    return player_->equipItemFromInventory(index);
}

jbooleanArray Renderer::getFogOfWar(JNIEnv* env) {
    // The minimap poller starts ticking in onCreate(), well before character
    // creation - player_ is null until initializeCharacter() runs, so this must
    // not touch it (was an unguarded null deref, crashing ~500ms after launch).
    if (!player_) return env->NewBooleanArray(MapSystem::GRID_SIZE * MapSystem::GRID_SIZE);

    jbooleanArray result = env->NewBooleanArray(MapSystem::GRID_SIZE * MapSystem::GRID_SIZE);
    jboolean temp[MapSystem::GRID_SIZE * MapSystem::GRID_SIZE];
    for (int i = 0; i < MapSystem::GRID_SIZE; ++i) {
        for (int j = 0; j < MapSystem::GRID_SIZE; ++j) {
            temp[i * MapSystem::GRID_SIZE + j] = player_->getMap().fogOfWar[i][j];
        }
    }
    env->SetBooleanArrayRegion(result, 0, MapSystem::GRID_SIZE * MapSystem::GRID_SIZE, temp);
    return result;
}

jobjectArray Renderer::getMapEntities(JNIEnv* env) {
    // Same as getFogOfWar() above: this is polled before player_ exists too.
    if (!player_) return (jobjectArray) env->NewObjectArray(0, env->FindClass("java/lang/String"), env->NewStringUTF(""));

    // Return player pos and monster pos
    std::vector<std::string> entities;
    entities.push_back("PLAYER|" + std::to_string(playerPos_.x) + "|" + std::to_string(playerPos_.z));
    if (currentMonster_) {
        entities.push_back("ENEMY|0|-5");
    }
    {
        // squadMonsters_ is written from the render thread (spawnMonster()/
        // render()) while this runs on the UI thread (Kotlin's minimap
        // refresh timer calls straight into this JNI method) - must lock
        // to read it safely. See squadMutex_'s declaration in Renderer.h.
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& squadMember : squadMonsters_) {
            entities.push_back("ENEMY|" + std::to_string(squadMember.pos.x) + "|" + std::to_string(squadMember.pos.z));
        }
    }

    // If cartographer, add secrets
    if (player_->hasCartographerSkill()) {
        entities.push_back("SECRET|10|-10");
    }

    jobjectArray ret = (jobjectArray)env->NewObjectArray(entities.size(), env->FindClass("java/lang/String"), env->NewStringUTF(""));
    for (int i = 0; i < entities.size(); i++) {
        env->SetObjectArrayElement(ret, i, env->NewStringUTF(entities[i].c_str()));
    }
    return ret;
}

bool Renderer::handleForgeRequest() {
    if (state_ != GameState::BASE) {
        aout << "Cannot forge in combat!" << std::endl;
        return false;
    }
    auto newItem = SmithingSystem::createGear("Steel Sword", Slot::HAND_R, MetalType::STEEL, 3, ManaStoneRank::UNCOMMON);
    player_->equipItem(newItem);
    aout << "SMITHING: Equipped new forged item!" << std::endl;
    return true;
}

void Renderer::handleChoiceRequest(int choice) {
    ResponseType type = ResponseType::NONE;
    if (choice == 0) type = ResponseType::FRIENDLY;
    else if (choice == 1) type = ResponseType::AGGRESSIVE;
    else if (choice == 2) type = ResponseType::APATHETIC;

    player_->getPersonality().addChoice(type);
    aout << "PERSONALITY: " << (int)type << " choice recorded. Respect: " << player_->getPersonality().respect << ", Fear: " << player_->getPersonality().fear << std::endl;
}

std::vector<std::string> Renderer::getPlayerInventoryNames() {
    if (!player_) return {};
    return player_->getInventoryItemNames();
}

std::string Renderer::getGuildName() {
    if (player_ && player_->getGuild()) return player_->getGuild()->name;
    return "";
}

std::string Renderer::getGuildTitleName() {
    if (!player_) return "NONE";
    switch (player_->getGuildTitle()) {
        case GuildTitle::LEADER: return "Leader";
        case GuildTitle::VICE: return "Vice";
        case GuildTitle::RECRUITER: return "Recruiter";
        case GuildTitle::WARRIOR: return "Warrior";
        case GuildTitle::ADMINISTRATOR: return "Administrator";
        default: return "NONE";
    }
}

void Renderer::joinTestGuild() {
    if (player_) {
        auto testGuild = std::make_shared<Guild>("The Rift Walkers");
        player_->setGuild(testGuild, GuildTitle::LEADER);
        aout << "GUILD: Joined 'The Rift Walkers' as Leader!" << std::endl;
    }
}

std::string Renderer::getSerializedCharacterData() {
    // Reachable via the Save button before initializeCharacter() has ever
    // run (player_ still null) - see the player_ guard note in
    // spawnMonster() for the same class of bug found the same way.
    if (!player_) return "";
    return player_->saveData();
}

void Renderer::loadSerializedCharacterData(const std::string& data) {
    if (!player_) return;
    player_->loadData(data);
    // Sync so a restored high level doesn't look like a level-up that just happened.
    lastKnownPlayerLevel_ = player_->getLevel();
}

void Renderer::initializeCharacter(int order, int gender) {
    Order chosenOrder = (Order)order;
    Gender chosenGender = (Gender)gender;
    player_ = std::make_unique<Character>(chosenOrder, chosenGender);
    playerGender_ = chosenGender;
    lastKnownPlayerLevel_ = player_->getLevel();
    aout << "INITIALIZE: Character created with Order " << order << " and Gender " << gender << std::endl;

    // Immediately jump to Forest Stage 1 for Test
    enterStage(1);
}

// Resets to the fixed combat arena in the forest region. The world is one
// continuous open map now (see the terrain-transform/regionAt() comments
// at the top of this file), not separate teleport-in stages, so
// `stageIndex` no longer picks between different terrains/zones - kept as
// a parameter only because both existing call sites (initializeCharacter()
// and the portal button's onPortalClicked() JNI handler) already always
// pass 1, and changing either's signature isn't worth it for a value that
// was never anything else. The portal button's role is now "return to the
// fight" after wandering off into tundra/swamp, rather than a stage
// teleport.
void Renderer::enterStage(int stageIndex) {
    // Reachable via onPortalClicked() before initializeCharacter() has run
    // (player_ still null) the same way startHordeMode() is - see the
    // player_ guard note in spawnMonster().
    if (!player_) return;
    state_ = GameState::COMBAT;
    currentWave_ = 1;

    // The enemy always spawns at a fixed world position (0,-5) and the
    // combat camera frames the midpoint between player and enemy - snap the
    // player back to a known spot near the terrain center so that midpoint
    // always has good margin, regardless of where the player wandered to in
    // BASE mode (or how far out into tundra/swamp).
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    currentZone_ = WorldSystem::getZone(EnvironmentType::GREEN_FOREST);
    groundColorDirty_ = true; // see groundColorDirty_'s declaration - enterStage() can run on the UI thread

    // Sub-Map Entrance Chance
    subMapActive_ = ((float)rand() / RAND_MAX < currentZone_.subMapChance);
    if (subMapActive_) {
        subMapPos_ = { (float)(rand()%10 - 5), 0, (float)(rand()%5 - 8) };
        aout << "WORLD: A sub-map entrance (Cave/Cellar) has appeared in the distance!" << std::endl;
    }

    spawnMonster();
    aout << "--- ENTERING " << currentZone_.name << " ---" << std::endl;
}

void Renderer::startHordeMode() {
    // See the player_ guard note in spawnMonster() - onGauntletClicked() is
    // reachable before initializeCharacter() has run.
    if (!player_) return;
    state_ = GameState::COMBAT;
    currentWave_ = 1;
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height
    spawnMonster();
    aout << "--- THE GAUNTLET HAS BEGUN (Horde Mode) ---" << std::endl;
}

void Renderer::returnToBase() {
    // Record this as the respawn checkpoint before switching state - this is
    // the last zone the player reached BASE in safely, not wherever they
    // happen to be fighting when they later die.
    lastSafeZoneEnv_ = currentZone_.env;
    state_ = GameState::BASE;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    aout << "--- RETURNING TO BASE ---" << std::endl;
}

void Renderer::enterSubMap() {
    if (currentZone_.possibleSubMaps.empty()) return;
    currentSubMapType_ = currentZone_.possibleSubMaps[rand() % currentZone_.possibleSubMaps.size()];
    inSubMap_ = true;
    subMapActive_ = false; // entrance consumed until the next stage entry rolls a new one

    static const char* kSubMapNames[] = {"Cave", "Cellar", "Crypt"};
    aout << "WORLD: Entered the " << kSubMapNames[(int)currentSubMapType_] << "! A guardian blocks the way..." << std::endl;

    spawnMonster(); // escalated to a tougher "guardian" via the inSubMap_ check inside spawnMonster()
}

void Renderer::exitSubMap() {
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    aout << "WORLD: Sub-map cleared, returning to " << currentZone_.name << "." << std::endl;
    spawnMonster(); // resume the wave that was paused when the sub-map was entered
}

void Renderer::handlePlayerDeath() {
    if (!player_) return;
    aout << "!!! YOU HAVE FALLEN !!! Respawning at the last safe zone..." << std::endl;

    isMonsterDying_ = false;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    subMapActive_ = false;

    // Quest progress lives in QuestManager and isn't touched here, so the
    // player keeps working the same quest after respawning.
    currentZone_ = WorldSystem::getZone(lastSafeZoneEnv_);
    groundColorDirty_ = true;
    state_ = GameState::BASE;
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    player_->restoreAll();
    notifyPlayerDied();
}

// Native->Java hook telling Kotlin to show the death screen (see
// onPlayerDied() in MainActivity.kt), shared by handlePlayerDeath() and
// handlePlayerFallDeath() - both have already finished respawning the
// player at their last safe zone by the time this runs. Mirrors the
// openShopUI/openForgeUI native->Java hooks used elsewhere for UI triggers
// driven from engine state.
void Renderer::notifyPlayerDied() {
    JNIEnv *env;
    app_->activity->vm->AttachCurrentThread(&env, nullptr);
    jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
    jmethodID methodID = env->GetMethodID(clazz, "onPlayerDied", "()V");
    if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
}

void Renderer::handlePlayerFallDeath() {
    if (!player_) return;
    aout << "!!! YOU FELL INTO THE VOID !!! Respawning at the last safe zone..." << std::endl;

    playerFalling_ = false;
    playerFallVelocityY_ = 0.0f;
    playerFallY_ = 0.0f;

    isMonsterDying_ = false;
    currentMonster_ = nullptr;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    inSubMap_ = false;
    currentSubMapType_ = SubMapType::NONE;
    subMapActive_ = false;

    currentZone_ = WorldSystem::getZone(lastSafeZoneEnv_);
    groundColorDirty_ = true;
    state_ = GameState::BASE;
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    player_->restoreAll();
    notifyPlayerDied();
}

void Renderer::updateUI() {
    if (!player_) return;
    JNIEnv *env;
    app_->activity->vm->AttachCurrentThread(&env, nullptr);
    setJNIEnv(env);

    jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
    jmethodID methodID = env->GetMethodID(clazz, "updateHUD", "(ILjava/lang/String;Ljava/lang/String;IIIIZLjava/lang/String;IILjava/lang/String;Ljava/lang/String;I)V");

    if (methodID) {
        jstring orderName = env->NewStringUTF(player_->getOrderName().c_str());
        jstring className = env->NewStringUTF(player_->getClassName().c_str());
        jstring questText = env->NewStringUTF(player_->getQuestManager().getActiveObjectiveText().c_str());
        jstring rankName = env->NewStringUTF(ManagementSystem::getRankName(player_->getRank()).c_str());
        jstring titleName = env->NewStringUTF(player_->getCurrentTitleName().c_str());

        bool canPortal = (state_ == GameState::BASE);

        // Find quest status for exclamation mark logic
        int questStatus = 0; // 0: None, 1: New (!), 2: Complete (?)
        for (const auto& npc : currentZone_.settlementNPCs) {
            if (npc.role == NPC::Role::QUEST_GIVER) {
                QuestStatus s = player_->getQuestManager().getQuestStatus(npc.questId);
                if (s == QuestStatus::NOT_STARTED) questStatus = 1;
                else if (s == QuestStatus::READY_TO_TURN_IN) questStatus = 2;
                break;
            }
        }

        env->CallVoidMethod(app_->activity->javaGameActivity, methodID,
                            player_->getLevel(),
                            orderName,
                            className,
                            player_->getHealthPercent(),
                            player_->getManaPercent(),
                            player_->getStaminaPercent(),
                            player_->getReputation().getReputation(),
                            canPortal,
                            questText,
                            player_->getPersonality().respect,
                            player_->getPersonality().fear,
                            rankName,
                            titleName,
                            questStatus);

        env->DeleteLocalRef(orderName);
        env->DeleteLocalRef(className);
        env->DeleteLocalRef(questText);
        env->DeleteLocalRef(rankName);
        env->DeleteLocalRef(titleName);
    }

    app_->activity->vm->DetachCurrentThread();
}

void Renderer::testMagicSystem() {
    aout << "--- Testing Elemental System ---" << std::endl;

    // 1. Start as Pure Fire
    player_->addSkill("Fire", 10);
    // Since investPoint is private/missing, let's just use it if I add it.
    // For now, let's assume we unlocked it via initialization.
}

void Renderer::onSurfaceCreated() {
    // Choose your render attributes
    constexpr EGLint attribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_BLUE_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_RED_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_NONE
    };

    // The default display is probably what you want on Android
    auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(display, nullptr, nullptr);

    // figure out how many configs there are
    EGLint numConfigs;
    eglChooseConfig(display, attribs, nullptr, 0, &numConfigs);

    // get the list of configurations
    std::unique_ptr<EGLConfig[]> supportedConfigs(new EGLConfig[numConfigs]);
    eglChooseConfig(display, attribs, supportedConfigs.get(), numConfigs, &numConfigs);

    // Find a config we like.
    // Could likely just grab the first if we don't care about anything else in the config.
    // Otherwise hook in your own heuristic
    auto config = *std::find_if(
            supportedConfigs.get(),
            supportedConfigs.get() + numConfigs,
            [&display](const EGLConfig &config) {
                EGLint red, green, blue, depth;
                if (eglGetConfigAttrib(display, config, EGL_RED_SIZE, &red)
                    && eglGetConfigAttrib(display, config, EGL_GREEN_SIZE, &green)
                    && eglGetConfigAttrib(display, config, EGL_BLUE_SIZE, &blue)
                    && eglGetConfigAttrib(display, config, EGL_DEPTH_SIZE, &depth)) {

                    aout << "Found config with " << red << ", " << green << ", " << blue << ", "
                         << depth << std::endl;
                    return red == 8 && green == 8 && blue == 8 && depth == 24;
                }
                return false;
            });

    aout << "Found " << numConfigs << " configs" << std::endl;
    aout << "Chose " << config << std::endl;

    // create the proper window surface
    EGLint format;
    eglGetConfigAttrib(display, config, EGL_NATIVE_VISUAL_ID, &format);
    EGLSurface surface = eglCreateWindowSurface(display, config, app_->window, nullptr);

    // Create a GLES 3 context
    EGLint contextAttribs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
    EGLContext context = eglCreateContext(display, config, nullptr, contextAttribs);

    // get some window metrics
    auto madeCurrent = eglMakeCurrent(display, surface, surface, context);
    assert(madeCurrent);

    display_ = display;
    surface_ = surface;
    context_ = context;

    // make width and height invalid so it gets updated the first frame in @a updateRenderArea()
    width_ = -1;
    height_ = -1;
    shaderNeedsNewProjectionMatrix_ = true; // recompute for the new surface/context, even if dimensions end up unchanged

    PRINT_GL_STRING(GL_VENDOR);
    PRINT_GL_STRING(GL_RENDERER);
    PRINT_GL_STRING(GL_VERSION);
    PRINT_GL_STRING_AS_LIST(GL_EXTENSIONS);

    shader_ = std::unique_ptr<Shader>(
            Shader::loadShader(vertex, fragment, "inPosition", "inUV", "inNormal", "uMVP"));
    assert(shader_);

    // Note: there's only one shader in this demo, so I'll activate it here. For a more complex game
    // you'll want to track the active shader and activate/deactivate it as necessary
    shader_->activate();

    // setup any other gl related global states
    glClearColor(CORNFLOWER_BLUE);

    // enable alpha globally for now, you probably don't want to do this in a game
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // Enable Depth Testing for 3D
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);

    // get some demo models into memory
    createModels();

    // Process Management Earnings on Start
    if (player_) player_->calculateOfflineEarnings();
}

void Renderer::updateRenderArea() {
    EGLint width;
    eglQuerySurface(display_, surface_, EGL_WIDTH, &width);

    EGLint height;
    eglQuerySurface(display_, surface_, EGL_HEIGHT, &height);

    if (width != width_ || height != height_) {
        width_ = width;
        height_ = height;
        glViewport(0, 0, width, height);

        // make sure that we lazily recreate the projection matrix before we render
        shaderNeedsNewProjectionMatrix_ = true;
    }
}

/**
 * @brief Build the low-poly "blocky" placeholder cast: one flat-colored unit cube
 * per part (Roblox/Minecraft-style voxel look) so the scene is visually testable
 * before real art exists. All variants reuse the same cube.obj geometry and only
 * differ by a procedurally generated solid-color texture (see TextureAsset::createSolidColor).
 */
void Renderer::createModels() {
    auto assetManager = app_->activity->assetManager;
    models_.clear();

    auto addCube = [&](uint8_t r, uint8_t g, uint8_t b) {
        auto tex = TextureAsset::createSolidColor(r, g, b);
        auto cube = ModelLoader::loadOBJ(assetManager, "cube.obj", tex);
        if (cube) models_.push_back(*cube);
    };

    addCube(60, 140, 60);      // MODEL_GROUND (grass green)
    addCube(200, 200, 200);    // MODEL_PLAYER_SPRITE (unused)
    addCube(200, 200, 200);    // MODEL_ENEMY_SPRITE (unused)
    addCube(200, 200, 200);    // MODEL_TREE_SPRITE (unused)
    addCube(60, 110, 210);     // MODEL_PLAYER_BODY (blue torso)
    addCube(240, 200, 150);    // MODEL_PLAYER_HEAD (skin tone)
    addCube(40, 40, 40);       // MODEL_PLAYER_LIMB
    addCube(150, 110, 70);     // MODEL_NPC_BODY
    addCube(90, 100, 90);      // MODEL_PROP (placeholder)
    addCube(101, 67, 33);      // MODEL_PROP_TRUNK
    addCube(0, 100, 0);        // MODEL_PROP_LEAVES
    addCube(190, 40, 40);      // MODEL_ENEMY_BODY (red)
    addCube(90, 15, 15);       // MODEL_ENEMY_HEAD (dark red)
    addCube(230, 230, 230);    // MODEL_PROJECTILE
    addCube(120, 200, 255);    // MODEL_MAGIC_PROJECTILE
    addCube(120, 100, 80);     // MODEL_DUST
    addCube(255, 215, 0);      // MODEL_LOOT_GOLD
    addCube(140, 140, 180);    // MODEL_LOOT_STONE
    addCube(255, 255, 255);    // MODEL_DAMAGE_TEXT
    addCube(40, 30, 20);       // MODEL_SUBMAP
    addCube(255, 250, 200);    // MODEL_BEAM (level-up light)

    refreshGroundColor();

    // --- High-Res 3D Model Loading (from Desktop assets) ---
    playerModelMale_ = GLBLoader::load(assetManager, "models/warden_male.glb", 55, 110, 195);
    playerModelFemale_ = GLBLoader::load(assetManager, "models/warden_female.glb", 55, 110, 195);
    orcModel_ = GLBLoader::load(assetManager, "models/orc.glb", 145, 55, 30);
    guardianModel_ = GLBLoader::load(assetManager, "models/celestial_guardian.glb", 200, 200, 230);
    weaponModel_ = GLBLoader::load(assetManager, "models/stonehorn_maul.glb", 120, 120, 130);
    medievalPropModel_ = GLBLoader::load(assetManager, "models/medieval_prop.glb", 120, 110, 95);
    forestStageModel_ = GLBLoader::load(assetManager, "models/forest_stage.glb", 70, 120, 60);
    tundraStageModel_ = GLBLoader::load(assetManager, "models/frozen_tundra_terrain.glb", 210, 225, 235);
    swampStageModel_ = GLBLoader::load(assetManager, "models/swamplands_terrain.glb", 70, 90, 55);
    tundraHeightField_ = tundraStageModel_ ? buildTerrainHeightField(*tundraStageModel_) : TerrainHeightField{};
    swampHeightField_ = swampStageModel_ ? buildTerrainHeightField(*swampStageModel_) : TerrainHeightField{};
    auto logHeightRange = [](const char* name, const TerrainHeightField& field, float scale, float surfaceOffset) {
        float lo = std::numeric_limits<float>::max(), hi = -std::numeric_limits<float>::max();
        int empty = 0;
        for (float h : field.heights) {
            if (std::isnan(h)) { ++empty; continue; }
            lo = std::min(lo, h); hi = std::max(hi, h);
        }
        aout << "TERRAIN: " << name << " height field " << field.size << "x" << field.size
             << ", world ground y " << (lo * scale - surfaceOffset) << ".." << (hi * scale - surfaceOffset)
             << ", empty cells " << empty << std::endl;
    };
    logHeightRange("tundra", tundraHeightField_, kTundraTerrainScale, kTundraSurfaceOffset);
    logHeightRange("swamp", swampHeightField_, kSwampTerrainScale, kSwampSurfaceOffset);

    // --- Rigged/animated characters (idle clip supplies mesh+skin+texture,
    // the rest are animation-only clips merged in by shared node index).
    playerSkeletalMale_ = SkeletalModel::load(assetManager, "models/warden_anim.glb", "idle",
            {{"walk", "models/warden_walk.glb"},
             {"run", "models/warden_run.glb"},
             {"attack", "models/warden_attack.glb"},
             {"hit", "models/warden_hit.glb"}},
            55, 110, 195);
    orcSkeletalModel_ = SkeletalModel::load(assetManager, "models/orc_anim.glb", "idle",
            {{"walk", "models/orc_walk.glb"},
             {"run", "models/orc_run.glb"},
             {"attack", "models/orc_attack.glb"},
             {"hit", "models/orc_hit.glb"}},
            145, 55, 30);
}

/*!
 * Re-tints the ground cube using the current zone's Zone::groundColor so each
 * environment (plains/forest/desert/citadel) reads as visually distinct.
 */
void Renderer::refreshGroundColor() {
    if (models_.empty()) return;
    auto tex = TextureAsset::createSolidColor(
            (uint8_t)(currentZone_.groundColor.x * 255),
            (uint8_t)(currentZone_.groundColor.y * 255),
            (uint8_t)(currentZone_.groundColor.z * 255));
    auto assetManager = app_->activity->assetManager;
    auto cube = ModelLoader::loadOBJ(assetManager, "cube.obj", tex);
    if (cube) models_[MODEL_GROUND] = *cube;
}

const Model* Renderer::currentPlayerModel() const {
    if (playerGender_ == Gender::FEMALE) return playerModelFemale_.get();
    return playerModelMale_.get();
}

const Model* Renderer::currentEnemyModel() const {
    // The Guardian mesh is the sub-map boss's dedicated model - only show it
    // for that one-off encounter (see enterSubMap()). Every regular-wave
    // enemy, whatever its MonsterRace, shares the Orc placeholder body and
    // is recolored via enemyRaceTint() instead, since only Orc/Warden have
    // dedicated art so far.
    if (inSubMap_) return guardianModel_.get();
    return orcModel_.get();
}

const SkeletalModel* Renderer::currentPlayerSkeletal() const {
    // Only one animated rig was supplied (Warden); both genders share it
    // until a separate female animation set exists.
    return playerSkeletalMale_.get();
}

const SkeletalModel* Renderer::currentEnemySkeletal() const {
    if (inSubMap_) return nullptr; // Celestial Guardian has no rig yet - falls back to its static mesh
    return orcSkeletalModel_.get();
}

Vector4 Renderer::enemyRaceTint(MonsterRace race) const {
    // Orc's own rig/mesh needs no recoloring - it's the actual race, not a
    // stand-in. Every other race sharing that same placeholder body gets a
    // multiply-tint, but this only shifts color - the silhouette, armor and
    // face are still unmistakably the Orc mesh, so a tint alone reads as "a
    // recolored orc," not a different creature. Stage 1 deliberately spawns
    // ORC (untinted) rather than a tinted stand-in race for exactly that
    // reason - see spawnMonster(). These other tints remain for the later
    // stages that already used them (desert/citadel/etc.) where the
    // mismatch is less front-and-center than it was for Stage 1's dedicated
    // combat test.
    switch (race) {
        case MonsterRace::ORC:        return {1.0f, 1.0f, 1.0f, 1.0f};
        case MonsterRace::HREN_DAR:   return {1.0f, 0.75f, 0.45f, 1.0f};
        case MonsterRace::LIZARD_MEN: return {0.55f, 1.0f, 0.5f, 1.0f};
        case MonsterRace::BEAST_MEN:  return {0.8f, 0.65f, 0.5f, 1.0f};
        case MonsterRace::CAEL_HARAN: return {1.0f, 0.85f, 0.55f, 1.0f};
        case MonsterRace::DEMON:      return {1.0f, 0.35f, 0.3f, 1.0f};
        case MonsterRace::FALLEN:     return {0.55f, 0.5f, 0.65f, 1.0f};
        case MonsterRace::ANGELIC:    return {1.0f, 1.0f, 0.75f, 1.0f};
        default: return {1.0f, 1.0f, 1.0f, 1.0f};
    }
}

void Renderer::advanceAnimState(CharacterAnimState& st, const SkeletalModel* skel, bool moving, bool running, float deltaTime) {
    if (!skel) return;

    if (!st.oneShot.empty()) {
        st.oneShotTime += deltaTime;
        if (!skel->hasClip(st.oneShot) || st.oneShotTime >= skel->clipDuration(st.oneShot)) {
            st.oneShot.clear();
            st.oneShotTime = 0.0f;
        }
        return; // let attack/hit-react play to completion before resuming locomotion
    }

    std::string desired = moving ? (running ? "run" : "walk") : "idle";
    if (!skel->hasClip(desired)) desired = "idle";
    if (desired != st.clip) {
        st.clip = desired;
        st.time = 0.0f;
    }
    st.time += deltaTime;
}

void Renderer::triggerOneShot(CharacterAnimState& st, const SkeletalModel* skel, const std::string& clipName) {
    if (skel && skel->hasClip(clipName)) {
        st.oneShot = clipName;
        st.oneShotTime = 0.0f;
    }
}

float Renderer::groundHeight(float worldX, float worldZ) const {
    if (regionAt(worldX, worldZ) == WorldRegion::FOREST && forestStageModel_) {
        float localX = worldX / kForestTerrainScale;
        float localZ = (worldZ - kForestTerrainWorldZ) / kForestTerrainScale;
        float groundLocalY = sampleForestGroundHeightLocal(localX, localZ);
        return groundLocalY * kForestTerrainScale - kForestSurfaceOffset;
    }
    // Tundra/swamp go by their height field's own footprint (the real mesh
    // extent) rather than regionAt()'s approximate circle, so standing on
    // the slab's corners still reads the slab, and stepping off its edge
    // drops onto the base floor exactly where the mesh ends.
    float localY;
    if (tundraHeightField_.sample((worldX - kTundraTerrainWorldX) / kTundraTerrainScale,
                                  (worldZ - kTundraTerrainWorldZ) / kTundraTerrainScale, localY)) {
        return localY * kTundraTerrainScale - kTundraSurfaceOffset;
    }
    if (swampHeightField_.sample((worldX - kSwampTerrainWorldX) / kSwampTerrainScale,
                                 (worldZ - kSwampTerrainWorldZ) / kSwampTerrainScale, localY)) {
        return localY * kSwampTerrainScale - kSwampSurfaceOffset;
    }
    return kBaseFloorTopY;
}

// Whether (worldX, worldZ) is still within the open world as a whole -
// forest + tundra + swamp + the walkable gaps between them (kWorldBounds*).
// Not per-region: the player needs to be able to walk out of forest's own
// footprint and across the gap to reach tundra/swamp at all, so this is
// one box around everything rather than "which region's shape contains
// this point" (that's what regionAt() is for, used for ground height/zone
// instead).
bool Renderer::isPlayerWithinMapBounds(float worldX, float worldZ) const {
    return worldX >= kWorldBoundsMinX && worldX <= kWorldBoundsMaxX
        && worldZ >= kWorldBoundsMinZ && worldZ <= kWorldBoundsMaxZ;
}

// Keeps pos within the same box isPlayerWithinMapBounds() checks (with a
// little inset so floating-point edge cases can't land exactly on the
// fall-trigger line) so ordinary joystick movement can never walk the
// player off the edge of the whole landmass. The isometric camera always
// keeps the player centered on screen, which hides how close to the actual
// edge they are - reaching it used to read as a sudden, unexplained "you
// have fallen" with no warning, unrelated to what's actually being tested.
//
// This used to also pull forest's own walkable area in by 5 units to avoid
// its height grid's rougher outer rim (real cliff/rim geometry that
// despiking in sampleForestGroundHeightLocal() correctly leaves alone) -
// removed now that the whole point is to walk *through* that rim and the
// gap beyond it to reach tundra/swamp, not stay clear of it. The rim is
// only ~2 grid cells (~3-4 world units) deep, so it's a brief strip you
// cross in transit now rather than a place to lure the player into
// lingering right at the map's old dead-end edge.
void Renderer::clampToMapBounds(Vector3& pos) const {
    constexpr float kClampInset = 0.5f;
    pos.x = std::max(kWorldBoundsMinX + kClampInset, std::min(pos.x, kWorldBoundsMaxX - kClampInset));
    pos.z = std::max(kWorldBoundsMinZ + kClampInset, std::min(pos.z, kWorldBoundsMaxZ - kClampInset));
}

void Renderer::handleTap(float x, float y) {
    // Basic Raycast Approximation
    // Map screen x,y to normalized device coordinates (-1 to 1)
    float nx = (2.0f * x) / width_ - 1.0f;
    float ny = 1.0f - (2.0f * y) / height_;

    aout << "INPUT: Tap at " << nx << ", " << ny << std::endl;

    if (state_ == GameState::BASE) {
        // Check intersection with settlement NPCs (at z = -2)
        // This is a rough approximation for the demo
        float xOffset = -4.0f;
        for (int i = 0; i < currentZone_.settlementNPCs.size(); ++i) {
            // If tap is roughly in the NPC's screen area
            // (Assuming fixed camera makes nx map to world x roughly)
            float npcScreenX = (xOffset / 10.0f); // Very rough projection
            if (fabs(nx - npcScreenX) < 0.15f) {
                handleNPCTalk(i);
                return;
            }
            xOffset += 2.0f;
        }
    } else {
        // Combat: Tap anywhere to attack
        handleAttack(false, 0);

        // Check for Sub-Map Entrance tap
        if (subMapActive_ && !inSubMap_) {
             float portalScreenX = (subMapPos_.x / 10.0f);
             if (fabs(nx - portalScreenX) < 0.2f && ny < 0.0f) {
                 enterSubMap();
             }
        }
    }
}

void Renderer::handleInput() {
    // handle all queued inputs
    auto *inputBuffer = android_app_swap_input_buffers(app_);
    if (!inputBuffer) {
        return;
    }

    // handle motion events
    for (auto i = 0; i < inputBuffer->motionEventsCount; i++) {
        auto &motionEvent = inputBuffer->motionEvents[i];
        auto action = motionEvent.action;
        auto pointerIndex = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
                >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

        switch (action & AMOTION_EVENT_ACTION_MASK) {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
            {
                float x = GameActivityPointerAxes_getX(&motionEvent.pointers[pointerIndex]);
                float y = GameActivityPointerAxes_getY(&motionEvent.pointers[pointerIndex]);
                handleTap(x, y);
                break;
            }
            default: break;
        }
    }
    // clear the motion input count in this buffer for main thread to re-use.
    android_app_clear_motion_events(inputBuffer);

    // handle input key events.
    for (auto i = 0; i < inputBuffer->keyEventsCount; i++) {
        auto &keyEvent = inputBuffer->keyEvents[i];
        if (keyEvent.action == AKEY_EVENT_ACTION_DOWN && player_) {
            aout << "Key Down - Equipping Legendary Gear!" << std::endl;
            player_->equipItem(LegendaryItems::createCreatorsBlessing());
            player_->equipItem(LegendaryItems::createHeavenBastion());
        }
    }
    // clear the key input count too.
    android_app_clear_key_events(inputBuffer);
}
