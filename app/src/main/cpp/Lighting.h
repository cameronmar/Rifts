#ifndef RIFTS_LIGHTING_H
#define RIFTS_LIGHTING_H

// The scene's light, shared by every lit shader (Renderer's static shader,
// GpuSkinning, Props, Terrain and its water): `light` multiplies the sun and
// sky light (white = the daylight they were tuned in), `sky` is the clear
// colour behind everything. A story zone sets both (Renderer::syncWorld):
// the prologue's silo line is a moonlit midnight.
namespace Lighting {
    struct Look { float light[3]; float sky[3]; bool fixedSky; };
    inline Look gLook = {{1.0f, 1.0f, 1.0f}, {0.4f, 0.6f, 0.9f}, false};
    inline const float* light() { return gLook.light; }

    constexpr Look kDay = {{1.0f, 1.0f, 1.0f}, {0.4f, 0.6f, 0.9f}, false};       // sky follows the clock
    constexpr Look kMidnight = {{0.60f, 0.64f, 0.84f}, {0.04f, 0.05f, 0.11f}, true};   // bright moonlight: readable, still night
    constexpr Look kSteppeDusk = {{0.92f, 0.84f, 0.86f}, {0.36f, 0.30f, 0.42f}, true};  // the bruise-coloured sky
}

#endif //RIFTS_LIGHTING_H
