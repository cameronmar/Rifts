#ifndef RIFTS_SPELLFX_H
#define RIFTS_SPELLFX_H

#include <GLES3/gl3.h>
#include <vector>
#include "Utility.h"
#include "GameEnums.h"
#include "Model.h"

// What spells look like in flight and on impact: a fireball trailing flame
// and smoke, a water bolt shedding droplets, a spinning wind crescent, a
// tumbling stone in a dust trail - plus the glow gathering in the casting
// hand and the burst where each one lands.
//
// Everything is camera-facing particles from a small procedural texture
// atlas, drawn with their own tiny shader (per-particle colour and fade),
// in two batches: additive (light: fire, glows, wind) and alpha (smoke,
// dust, water, rock). A few hundred particles at most - phone-cheap.
class SpellFx {
public:
    // GL objects: call with a current context (and again after it was lost).
    bool init();
    void contextLost() { program_ = 0; texture_ = 0; }

    // A spell in flight this frame: draws its core and sheds its trail.
    // tier: SpellTier (bullet, bolt, spikes, spears, wave, nova, ultimate) -
    // each has its own shape, and the higher it is the more aura it carries.
    // ground: the ground's height under it (the tornadoes and walls run along it); anchor: the
    // caster's hand or chest, which Flame Lash's whip runs back to (null: none).
    void projectile(Element element, int tier, const Vector3& pos, const Vector3& dir, float dt,
                    float ground = -1e9f, const Vector3* anchor = nullptr);
    // Where a spell lands.
    void impact(Element element, int tier, const Vector3& pos);
    // The glow gathering in the casting hand before the release; strong
    // spells also draw a rune circle and rising light round the caster's feet.
    void castGlow(Element element, int tier, const Vector3& handPos, const Vector3& feet, float dt);
    // The magic circle a spell comes out of, standing in front of the caster and facing `dir`, this
    // frame of the wind-up (progress 0..1): rune circles turning against each other, more of them
    // stacked along dir, and bigger, the bigger the spell.
    void castCircle(Element element, int tier, const Vector3& pos, const Vector3& dir, float progress);
    static float circleRadius(int tier);
    // The dark an enemy comes out of, this frame, its feet at `pos`: thick while it gathers, then
    // wisps trailing off whoever steps out of it.
    void dark(const Vector3& pos, bool gathering, float dt);
    // The spell leaving that circle along `dir`: the circle bursts open and fades, a flash and a
    // tongue of it thrown forward; from spikes up the ground catches.
    void castBurst(Element element, int tier, const Vector3& pos, const Vector3& dir, float groundY);
    // An arrow in flight this frame (dir: unit travel direction).
    void arrow(const Vector3& pos, const Vector3& dir);
    // A thrown chakram this frame: a spinning steel ring.
    void chakram(const Vector3& pos, const Vector3& dir);
    // Wards (docs/CINEMATIC.md section N): a shield of the element standing in front of the caster.
    // center: the shield's middle (chest height, ahead of the body); face: the way it faces (unit,
    // horizontal). wardRaise is the moment it forms; wardShield draws it this frame (k: how much of
    // it shows, 0..1; raise: 0..1 as it forms, 1 once formed; flare: 0..1 just after it took a hit);
    // wardHit is a blow it turns aside.
    void wardRaise(Element element, const Vector3& center, const Vector3& face, float groundY);
    void wardShield(Element element, const Vector3& center, const Vector3& face, float groundY,
                    float k, float raise, float flare, float dt);
    void wardHit(Element element, const Vector3& center, const Vector3& face);
    static constexpr float kWardRadius = 1.0f;
    // A weapon's swipe this frame: the blade's recent path as a ribbon from
    // base[i] to tip[i] (oldest first), fading toward the old end and the base.
    void swipe(const std::vector<Vector3>& base, const std::vector<Vector3>& tip, const Vector4& color);
    // Sparks shed from the blade's tip while it moves (vel: the tip's speed).
    void swipeSparks(const Vector3& tip, const Vector3& vel, const Vector4& color, float dt);
    // A blade landing: a flash, a slash mark across the target along cutDir
    // (unit) and sparks thrown along it; heavy blows are bigger.
    void slashHit(const Vector3& pos, const Vector3& cutDir, const Vector4& color, bool heavy);
    // The anime slash: a bright crescent across the blow and a ring of light (docs/CINEMATIC.md).
    void slashCrescent(const Vector3& pos, const Vector3& cutDir, const Vector4& color, bool heavy);
    // Cinematic combat B: a body slammed into the ground at `pos` (on it): a shock ring along
    // the ground, stones and clods flung, a low wall of dust. And a skidding foot's dust kicked
    // up along `dir` (world, horizontal; its length is how hard).
    void groundSlam(const Vector3& pos, float strength);
    void skidDust(const Vector3& pos, const Vector3& dir);
    // A body's end: soft dust, or (ash) a curl of dark smoke with a black flake and now and then an ember.
    void puff(const Vector3& pos, const Vector3& vel, bool ash);
    // A coin or a crystal catching the light as it lands.
    void glint(const Vector3& pos, bool gold);
    // Cinematic combat C: one frame of a showpiece's blur at the feet `pos`, moving along `dir`:
    // streaks of the weapon's colour trailing the body and dust off the ground.
    void dashTrail(const Vector3& pos, const Vector3& dir, const Vector4& color);

    void update(float dt);
    // camRight/camUp: unit vectors spanning the screen plane in world space.
    void draw(const float* viewProj, const Vector3& camRight, const Vector3& camUp);

private:
    enum Cell { DOT, CRESCENT, RING, STREAK, ROCK, RUNE, STAR, CELL_COUNT };
    struct Particle {
        Vector3 pos{0, 0, 0}, vel{0, 0, 0};   // (vel was left unset: still bursts and rings drifted off at random)
        float age = 0, life = 1;
        float size0 = 0.2f, size1 = 0.2f;
        Vector4 color0{1, 1, 1, 1}, color1{1, 1, 1, 0};
        float gravity = 0, drag = 0;
        float rot = 0, spin = 0;
        float stretch = 0;          // >0: drawn along its velocity, this long
        Cell cell = DOT;
        bool additive = true;
        bool flat = false;          // lies on the ground instead of facing the camera
        bool upright = false;       // stands square to `face` (a unit, horizontal direction)
        Vector3 face{0, 0, 1};
    };
    // Spells drawn as what their names say (14 Dec 2026, Cameron: "the spells still shoot fireballs.
    // i dont see flame whips or fire tornadoes"): Flame Lash a whip of flame from the hand; Cinderstorm,
    // Cyclone Burst and Maelstrom a funnel running along the ground; Pyroclasm, Tsunami Surge and
    // Tectonic Slam a wall rolling along it (flame, a breaking wave, a ridge of rock).
    void whip(Element element, float s, const Vector3& pos, const Vector3& dir, const Vector3& anchor, float dt);
    void funnel(Element element, float s, const Vector3& pos, const Vector3& dir, float ground, float dt);
    void wall(Element element, float s, const Vector3& pos, const Vector3& dir, float ground, float dt);
        // One element's projectile body (the bolt look); trail scales its shedding.
    void body(Element element, float s, const Vector3& pos, const Vector3& dir, float dt, float trail);
    // The halo, orbiting motes and rune rings that grow with the tier.
    void aura(Element element, int tier, float s, const Vector3& pos, float dt);
    float clock_ = 0;               // drives spins and pulses
    void add(const Particle& p);
    static float rnd(float lo, float hi);
    static Vector3 rndDir();

    std::vector<Particle> particles_;
    struct Swipe { std::vector<Vector3> base, tip; Vector4 color; };
    std::vector<Swipe> swipes_;    // this frame's, cleared after drawing
    struct FxVertex { float pos[3]; float uv[2]; float color[4]; };
    std::vector<FxVertex> verts_;
    std::vector<GLushort> indices_;
    GLuint program_ = 0, texture_ = 0;
    GLint aPos_ = -1, aUV_ = -1, aColor_ = -1, uViewProj_ = -1, uTex_ = -1;
    static constexpr size_t kMaxParticles = 1500;
};

#endif //RIFTS_SPELLFX_H
