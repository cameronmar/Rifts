#include "Renderer.h"
#include "MaryTest.h"
#include "ForgeCraft.h"
#include "Lighting.h"
#include "OrderSystem.h"
#include "ThirdParty/json.hpp"
#include "EnemyCards.h"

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
    // The world is a single flat green plane for now (ROADMAP.md Phase 0) -
    // the old forest/tundra/swamp terrain meshes were removed so movement
    // and combat can be built and tuned on clean, predictable ground before
    // the procedural terrain (Phase 3) goes back in. Tag pre-reset has the
    // old world if anything from it is needed again.
    //
    // The play area spans [-k, k] on X and Z (each story zone's world sets k:
    // Settlement::ZoneWorld::playHalfExtent), and clampToMapBounds() keeps
    // the player inside it.
    float worldHalfExtent() { return Terrain::world().playHalfExtent; }
    constexpr float kGroundThickness = 0.1f;

    // Model files come in two tiers: models/game/ for normal play and
    // models/hero/ for close-ups (the creator, cutscenes) - the same names,
    // the hero ones more detailed. A hero scene takes the hero file where
    // there is one, else the game one.
    std::string modelFile(AAssetManager* assetManager, const std::string& name, bool hero = false) {
        if (hero) {
            std::string path = "models/hero/" + name;
            if (AAsset* a = AAssetManager_open(assetManager, path.c_str(), AASSET_MODE_UNKNOWN)) {
                AAsset_close(a);
                return path;
            }
        }
        return "models/game/" + name;
    }
    constexpr float kVoidDeathY = -15.0f;
    constexpr float kVoidGravity = 9.8f;
    // How long the white hit-flash tint lasts on player/monster after a hit
    // lands - see playerHitTimer_/monsterHitTimer_ in render().
    constexpr float kHitFlashDuration = 0.2f;

    // --- Player movement tuning (see Renderer::updatePlayerMovement()) ---
    // Uniform draw scale for the rigged player.
    constexpr float kPlayerDrawScale = 0.95f;
    // Character creator camera: distance in front of the character, and how
    // far the view is shifted so they stand right of centre.
    constexpr float kCreatorCameraDistance = 3.9f;
    constexpr float kCreatorFrameShift = 0.75f;
    // Close-up on the face: distance, aim height (fraction of body height,
    // like the 0.9 the whole-figure view aims at), shift (the face in the
    // gap between the panels) and how long the move takes.
    constexpr float kCreatorFaceDistance = 0.95f;
    constexpr float kCreatorFaceHeight = 1.62f;
    constexpr float kCreatorFaceShift = 0.24f;
    constexpr float kCreatorZoomSeconds = 0.6f;
    // Characters are normalized to 2 units tall; the orc foot soldier is
    // ~8 ft against the Warden's ~6 ft.
    constexpr float kOrcDrawScale = 1.25f;
    // Enemy movement and reach (world units; the Warden is ~1.9 tall).
    constexpr float kOrcWalkSpeed = 1.5f;
    constexpr float kOrcRunSpeed = 3.6f;
    constexpr float kOrcTurnRateDegPerSec = 300.0f;
    constexpr float kOrcNoticeRange = 9.0f;
    constexpr float kOrcAttackStart = 1.9f;      // starts a swing inside this distance
    constexpr float kOrcReach = 2.6f;            // the swing connects inside this...
    constexpr float kOrcReachCos = 0.35f;        // ...and within ~70 deg of its facing
    constexpr float kOrcImpactFraction = 0.5f;   // impact point in an attack clip
    constexpr float kParryWindow = 0.35f;        // seconds before an enemy swing lands that a press parries it
    constexpr float kParryStagger = 1.6f;        // a parried enemy's recovery before it attacks again
    constexpr long long kParryMashMs = 350;      // a press this soon after the last one can't parry
    constexpr float kSwingGap = 0.45f;           // the least time between two enemies starting a swing
    constexpr float kJoinFightMaxDelay = 0.6f;   // seconds, so a wave doesn't set off in step
    constexpr float kRecoverMin = 0.5f;          // seconds after a swing before the next...
    constexpr float kRecoverSpread = 2.2f;       // ...plus up to this
    // Bodies on the ground (radius, world units).
    constexpr float kPlayerBodyRadius = 0.45f;
    constexpr float kOrcBodyRadius = 0.65f;
    // Soft pools of shade underfoot (radius, world units).
    constexpr float kFootShadowPlayer = 0.75f;
    constexpr float kFootShadowEnemy = 1.25f;
    constexpr float kFootShadowStrength = 0.55f;
    // Speeds the Warden walk/run clips were authored at, in model space
    // (metres/s) - measured offline from the planted foot's backward slide
    // in warden.glb's Casual_Walk/Run_03 (both in-place, no root motion).
    // Moving at exactly these speeds (scaled to world units) is what keeps
    // the feet from sliding; playback rate stretches the clip to cover
    // speeds in between.
    constexpr float kWardenWalkSpeedModel = 0.75f;
    constexpr float kWardenRunSpeedModel = 4.5f;
    // Stick input: ignore tiny thumb drift, and split the remaining throw
    // into a walk zone and a run zone so each gait plays near its natural
    // rate instead of one clip being stretched across every speed.
    constexpr float kStickDeadzone = 0.12f;
    constexpr float kWalkRunSplit = 0.55f;
    // World units/s^2 - reaching full run speed takes ~0.2s, stopping ~0.15s.
    constexpr float kMoveAcceleration = 28.0f;
    constexpr float kMoveDeceleration = 36.0f;
    constexpr float kTurnRateDegPerSec = 720.0f;
    // Dodge: short, sharp hop (away from facing, or along the stick if it's
    // held). Roll: longer burst along the stick, or forward.
    constexpr float kDodgeDuration = 0.18f;
    constexpr float kDodgeSpeed = 11.0f;
    constexpr float kDodgeStaminaCost = 30.0f;
    constexpr float kRollDuration = 0.45f;
    constexpr float kRollSpeed = 8.0f;
    constexpr float kRollStaminaCost = 40.0f;

    // Level-up burst (see drawLevelUpEffect()).
    constexpr float kLevelUpDuration = 1.6f;
    // The blast wave is also a weak area attack: an enemy within its reach
    // takes kLevelUpBlastDamage x the player's attack when the leading ring
    // reaches it.
    constexpr float kLevelUpWaveLife = 0.7f;
    constexpr float kLevelUpBlastDamage = 0.5f;
    // Leading ring's radius t seconds into the level-up (world units).
    float levelUpWaveRadius(float t) {
        float k = std::max(0.0f, std::min(1.0f, t / kLevelUpWaveLife));
        return 0.4f + 4.2f * (1.0f - (1.0f - k) * (1.0f - k));
    }
    constexpr float kLevelUpWaveReach = 4.6f;

    // How long clip changes crossfade (see CharacterAnimState::fadeClip).
    constexpr float kAnimCrossfadeSeconds = 0.18f;
    // How long a weapon stance takes to ease in or out (see Renderer::easeStance).
    constexpr float kStanceBlendSeconds = 0.2f;
    // The creator's weapon draw: seconds from away to its stance, and the
    // point (0-1) where the hand closes on the weapon and it appears.
    constexpr float kDrawSeconds = 1.1f;
    constexpr float kDrawGrab = 0.4f;
    float smoothStep(float x) {
        x = std::clamp(x, 0.0f, 1.0f);
        return x * x * (3.0f - 2.0f * x);
    }

    // Hand shapes: each digit's two joint curls in degrees (thumb, index,
    // middle, ring, pinky).
    using HandShape = float[HandRig::kDigits][2];
    const HandShape kHandRelaxed = {{12, 8}, {14, 18}, {20, 24}, {26, 30}, {32, 36}};
    const HandShape kHandLoose = {{25, 20}, {40, 45}, {45, 50}, {50, 55}, {55, 60}};
    const HandShape kHandFist = {{45, 40}, {88, 100}, {90, 100}, {92, 100}, {94, 100}};
    const HandShape kHandGrip = {{40, 25}, {75, 82}, {80, 85}, {84, 85}, {88, 85}};
    const HandShape kHandOpen = {{0, 0}, {4, 4}, {3, 3}, {4, 4}, {6, 6}};
    const HandShape kHandBowString = {{40, 30}, {35, 45}, {35, 45}, {70, 80}, {80, 85}};
    // Fraction of the dodge clip after which stick input can cut it short.
    constexpr float kDodgeCancelableAt = 0.6f;

    // One-handed sword moveset. Tapping ATK chains combo1 -> combo2 ->
    // combo3; holding it does heavy. Times are seconds into each clip,
    // measured offline from the sword hand's speed peak (impact) - a tap
    // during a hit is buffered and the next hit starts at chainAt; moving
    // the stick cuts the recovery short after cancelAt.
    struct AttackMove {
        const char* clip;
        float impact;
        float chainAt;   // < 0: last hit, no chain
        float cancelAt;
        float damageMul;
        float rate = 1.0f;   // playback speed (times above are clip seconds)
    };
    constexpr AttackMove kOneHandedMoves[] = {
        {"combo1", 0.54f, 0.75f, 0.85f, 1.0f},   // Right-hand Sword Slash
        {"combo2", 1.08f, 1.30f, 1.40f, 1.1f},   // Attack
        {"combo3", 1.50f, -1.0f, 1.90f, 1.5f},   // Thrust Slash (finisher)
        {"heavy",  2.33f, -1.0f, 2.75f, 2.5f},   // Jump Attack
    };
    // Two-handed (greatswords, axes): slower, heavier blows, both hands on the
    // grip - each move starts where the last ended (tools/warden/gs_clips.py).
    constexpr AttackMove kTwoHandedMoves[] = {
        {"2h1", 1.06f, 1.25f, 1.35f, 1.75f},   // Overhead cleave
        {"2h2", 1.11f, 1.22f, 1.30f, 1.9f},    // Flat sweep
        {"2h3", 0.90f, -1.0f, 1.60f, 2.5f},    // Spinning cut (finisher)
        {"2hHeavy", 1.14f, -1.0f, 1.60f, 3.75f},   // Charged cut
    };
    // Unarmed: quick, light hits.
    constexpr AttackMove kUnarmedMoves[] = {
        {"fist1", 0.47f, 0.60f, 0.75f, 0.6f, 1.2f},   // Right Jab
        {"fist2", 0.31f, 0.45f, 0.60f, 0.7f},         // Left Hook
        {"fist3", 0.53f, -1.0f, 0.75f, 1.0f},         // Right Uppercut (finisher)
        {"fistHeavy", 1.49f, -1.0f, 1.90f, 1.6f},     // Roundhouse Kick
    };
    // Bow: each move looses an arrow at `impact` (the release).
    constexpr AttackMove kBowMoves[] = {
        {"bow1", 0.90f, 0.92f, 0.95f, 0.9f},          // quick shot
        {"bow2", 4.10f, 4.25f, 4.40f, 1.1f, 2.2f},    // full draw
        {"bow1", 0.90f, -1.0f, 0.95f, 1.3f},          // quick shot (finisher)
        {"bowHeavy", 7.00f, -1.0f, 7.30f, 2.4f, 2.5f},   // draw from the back, long aim
    };
    // The greatsword's styles (docs/WEAPON_STYLES_GREATSWORD.md). Each clip's
    // own events (tools/warden/gs_styles.py) time its hit windows and when it
    // can chain or be cancelled; the times here only stand in for a clip
    // without them. [0..2] the combo, [3] what a held press does, [4] extra.
    constexpr AttackMove kMontanteMoves[] = {
        {"mt_talho", 0.52f, 0.86f, 0.86f, 1.5f},        // forehand
        {"mt_reves", 0.22f, 0.56f, 0.56f, 1.5f},        // backhand
        {"mt_altibaxo", 0.95f, -1.0f, 1.20f, 1.3f},     // rising, then falling (two hits)
        {"mt_spin_clear", 0.90f, -1.0f, 1.75f, 2.4f},   // finisher, out of the cycle
        {"mt_cycle", 0.32f, -1.0f, 0.0f, 0.9f},         // the held figure-eight (each pass)
    };
    constexpr AttackMove kZweiLongMoves[] = {
        {"zw_overhead", 1.04f, 1.90f, 1.90f, 2.6f},
        {"zw_sweep", 1.32f, -1.0f, 1.85f, 2.3f},
        {"zw_sweep", 1.32f, -1.0f, 1.85f, 2.3f},        // (a two-hit combo)
        {"zw_grip_switch", 0.50f, -1.0f, 0.90f, 0.0f},  // to the half-sword
        {"zw_grip_switch", 0.50f, -1.0f, 0.90f, 0.0f},
    };
    constexpr AttackMove kZweiHalfMoves[] = {
        {"zw_half_thrust", 0.48f, 0.72f, 0.72f, 1.4f},
        {"zw_pommel", 0.55f, 0.85f, 0.85f, 1.3f},
        {"zw_hook_pull", 0.43f, -1.0f, 0.95f, 1.0f},    // disarms
        {"zw_grip_return", 0.32f, -1.0f, 0.90f, 0.0f},  // back to the long grip
        {"zw_grip_return", 0.32f, -1.0f, 0.90f, 0.0f},
    };
    constexpr AttackMove kSpadoneHeadMoves[] = {
        {"sp_pass_cut", 0.51f, 1.20f, 1.20f, 1.8f},
        {"sp_feint", 0.79f, 1.05f, 1.05f, 2.0f},
        {"sp_thrust", 0.61f, -1.0f, 1.05f, 2.4f},       // ends in porta di ferro
        {"sp_guard_change", 0.50f, -1.0f, 0.90f, 0.0f},
        {"sp_parry_riposte", 0.75f, -1.0f, 1.10f, 2.8f},   // after a parry
    };
    constexpr AttackMove kSpadoneIronMoves[] = {
        {"sp_thrust", 0.61f, 1.05f, 1.05f, 2.4f},
        {"sp_pass_cut", 0.51f, 1.20f, 1.20f, 1.8f},
        {"sp_feint", 0.79f, -1.0f, 1.05f, 2.0f},
        {"sp_guard_change_back", 0.50f, -1.0f, 0.90f, 0.0f},
        {"sp_parry_riposte", 0.75f, -1.0f, 1.10f, 2.8f},
    };
    enum Moveset { ONE_HANDED_SET, TWO_HANDED_SET, UNARMED_SET, BOW_SET,
                   MONTANTE_SET, ZW_LONG_SET, ZW_HALF_SET, SP_HEAD_SET, SP_IRON_SET };
    constexpr int kLastSet = SP_IRON_SET;
    const AttackMove* movesOf(int set) {
        switch (set) {
            case TWO_HANDED_SET: return kTwoHandedMoves;
            case UNARMED_SET:    return kUnarmedMoves;
            case BOW_SET:        return kBowMoves;
            case MONTANTE_SET:   return kMontanteMoves;
            case ZW_LONG_SET:    return kZweiLongMoves;
            case ZW_HALF_SET:    return kZweiHalfMoves;
            case SP_HEAD_SET:    return kSpadoneHeadMoves;
            case SP_IRON_SET:    return kSpadoneIronMoves;
            default:             return kOneHandedMoves;
        }
    }
    bool isGsSet(int set) { return set >= MONTANTE_SET; }
    int movesIn(int set) { return isGsSet(set) ? 5 : 4; }
    constexpr int kComboLength = 3;
    int comboLengthOf(int set) { return set == ZW_LONG_SET ? 2 : kComboLength; }
    constexpr int kExtraMove = 4;
    // Montante: how long the button is held before the figure-eight starts,
    // and what each pass of it costs.
    constexpr float kCycleHoldSeconds = 0.3f;
    constexpr float kCycleStaminaPerPass = 12.0f;
    // A big hit (this share of max health) cuts a greatsword move short,
    // unless the move is in an armour window.
    constexpr float kGsInterruptShare = 0.12f;
    constexpr float kGsSheatheAfter = 6.0f;   // seconds out of a fight before the sword goes on the back
    constexpr float kGsDisarmSeconds = 8.0f;
    bool isGsHit(const std::string& c) { return c == "gs_hit_light" || c == "gs_hit_heavy" || c == "gs_stagger"; }
    bool isHitClip(const std::string& c) { return c == "hit" || isGsHit(c); }
    bool isDodgeClip(const std::string& c) { return c == "dodge" || c == "gs_dodge"; }
    bool isParryClip(const std::string& c) { return c == "parry" || c == "gs_block"; }
    bool isDeathClip(const std::string& c) { return c == "death" || c == "gs_death"; }
    // Weapon mastery (0..1): up to this much faster swings, and this much of
    // a swing's sideways root motion removed.
    constexpr float kSwingSpeedAtMastery = 0.4f;
    constexpr float kSwingSteadyAtMastery = 0.8f;
    constexpr float kSwipeTrailSeconds = 0.24f;
    constexpr float kCampDrawDistance = 18.0f;
    constexpr float kFigureDrawDistance = 32.0f;   // the den's people, seen down the ravine
    constexpr float kComboGrace = 0.5f;
    constexpr int kHeavyMove = 3;
    constexpr float kBowRange = 26.0f;
    constexpr float kLockOnRange = 18.0f;      // attacks and casts lock onto enemies this close
    constexpr float kLockOnStickiness = 1.5f;  // another enemy must be this much nearer to steal the lock
    constexpr float kCameraTurnRate = 1.6f;    // how fast the camera swings round to the target (1/s)

    // Off-hand spell combo (Meshy casts mirrored to the left hand): each
    // cast releases its spell at `release` (clip seconds); a cast queued
    // during it chains into the next step at `chainAt`, and movement
    // cancels the rest after `cancelAt`. The finisher doesn't chain - the
    // next cast starts the combo over. Long clips play faster (`rate`).
    struct CastStep {
        const char* clip;
        float release, chainAt, cancelAt;
        float rate;
        float damageScale;
    };
    constexpr CastStep kCastCombo[] = {
            {"cast",  0.62f, 0.80f, 0.85f, 1.0f, 1.0f},   // Mage Spell Cast: quick off-hand flick
            {"cast2", 1.42f, 1.75f, 1.85f, 1.5f, 1.2f},   // lunging two-handed push
            {"cast3", 1.67f, -1.0f, 2.00f, 1.3f, 1.6f},   // finisher: gathers low, rises, releases
    };
    constexpr int kCastComboLength = 3;

    bool isCastClip(const std::string& clip) {
        return clip == "cast" || clip == "cast2" || clip == "cast3";
    }

    bool isAttackClip(const std::string& clip) {
        if (clip.empty()) return false;
        for (int set = 0; set <= kLastSet; set++)
            for (int k = 0; k < movesIn(set); k++) if (clip == movesOf(set)[k].clip) return true;
        return clip.rfind("mt_cycle", 0) == 0;
    }
    // A strike lands on an enemy inside the strike zone: a circle of
    // kStrikeRadius centred kStrikeOffset in front of the player - so it
    // reaches ~2.3 units ahead, covers the flanks at close range, and never
    // hits anything behind.
    constexpr float kStrikeOffset = 0.9f;
    constexpr float kStrikeRadius = 1.4f;
    // The blade itself hits whatever it passes through around the impact
    // (clip seconds, so a wind-up behind the player can't).
    constexpr float kBladeSweepWindow = 0.4f;

    // The rotation part of a model matrix (column-major 3x3, scale removed),
    // which turns normals for lighting.
    void normalMatrixOf(const float* m, float* out) {
        for (int c = 0; c < 3; c++) {
            float x = m[c * 4], y = m[c * 4 + 1], z = m[c * 4 + 2];
            float len = sqrtf(x * x + y * y + z * z);
            if (len < 1e-6f) len = 1.0f;
            out[c * 3] = x / len; out[c * 3 + 1] = y / len; out[c * 3 + 2] = z / len;
        }
    }

    // Seconds for animated surfaces: from a double, wrapped every 10 minutes,
    // so a float still has sub-millisecond steps (the raw clock as a float
    // only changes every few hundredths of a second - the water stuttered).
    float animClock(std::chrono::steady_clock::time_point t) {
        return (float) fmod(std::chrono::duration<double>(t.time_since_epoch()).count(), 600.0);
    }
    float yawDegFromDirection(float dirX, float dirZ) {
        return atan2f(dirX, dirZ) * (180.0f / 3.14159265f);
    }
    // Turns yaw toward target by at most maxStep degrees.
    float turnToward(float yaw, float target, float maxStep) {
        float delta = std::fmod(target - yaw + 540.0f, 360.0f) - 180.0f;
        yaw += std::max(-maxStep, std::min(delta, maxStep));
        return std::fmod(yaw + 540.0f, 360.0f) - 180.0f;
    }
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
        // Center of the world plane.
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
// The model's rotation, so normals (and the light on them) turn with it.
uniform mat3 uNormalMat;

void main() {
    fragUV = inUV;
    fragNormal = uNormalMat * inNormal;
    gl_Position = uMVP * vec4(inPosition, 1.0);
    passWorld(fragNormal);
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
// 1 = unlit glow for effects (light column, blast wave), 0 = lit.
uniform float uEmissive;

uniform vec3 uLight;   // Lighting.h
out vec4 outColor;

void main() {
    vec4 c = texture(uTexture, fragUV);
    if (c.a < 0.5 && uEmissive < 0.5) discard;   // (effects fade softly)
    vec3 n = normalize(fragNormal);
    // Soft light (Lighting.h): the sun wrapped past the terminator so shading
    // rolls off smoothly, in its shadow map; sky light from above, bounce
    // from below; the fires near by.
    float wrap = sunWrap(n, 0.4);
    vec3 lighting = ambientOf(n) + uSunCol * wrap * sunShadow(n) + pointsAt(n);
    vec3 lit = finish(c.rgb * lighting, 1.0);
    outColor = vec4(mix(lit, c.rgb, uEmissive) * uTintColor.rgb, c.a * uTintColor.a);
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
    // steady_clock, not system_clock: system_clock can jump (NTP/user clock
    // changes) and millisecond resolution alone quantizes a 16.7ms frame to
    // 16 or 17, which shows up as movement jitter.
    using PerfClock = std::chrono::steady_clock;
    static PerfClock::time_point lastFrameStart;
    static bool hasLastFrame = false;
    PerfClock::time_point frameStart = PerfClock::now();
    float deltaTime = hasLastFrame ? std::chrono::duration<float>(frameStart - lastFrameStart).count() : 0.016f;
    // Clamp so a long stall (app resumed, GC pause) can't teleport anything.
    deltaTime = std::min(deltaTime, 0.1f);
    if (worldPaused_.load()) deltaTime = 0.0f;
    if (story_.paused() && !creatorMode_) deltaTime = 0.0f;   // the world holds while the story is read
    if (hasLastFrame) frameStats_.frameMs += std::chrono::duration<double, std::milli>(frameStart - lastFrameStart).count();
    lastFrameStart = frameStart;
    hasLastFrame = true;
    frameDeltaTime_ = deltaTime;
    spellFx_.update(deltaTime);
    if (int w = wardFxElement_.exchange(-1); w >= 0) spellFx_.ward((Element) w, playerPos_);
    trialResultTimer_ = std::max(0.0f, trialResultTimer_ - deltaTime);
    hudFlashTimer_.store(std::max(0.0f, hudFlashTimer_.load() - deltaTime));
    applyCreatorRequests();
    // (A debug zone goes first: its arrival would overwrite the spot.)
    if (player_ && !creatorMode_ && debugZonePending_.load() < 0 && debugTeleportPending_.exchange(false)) {
        playerPos_.x = debugTeleportX_.load();
        playerPos_.z = debugTeleportZ_.load();
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
    }

    if (!player_) {
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        eglSwapBuffers(display_, surface_);
        return;
    }

    // The story follows the character: bound once it's made (not the
    // creator's previews) and again after a save loads.
    if (creatorMode_) {
        if (storyBoundTo_) { story_.unbind(); storyBoundTo_ = nullptr; }
    } else if (storyBoundTo_ != player_.get() || storyRebind_.exchange(false)) {
        story_.bind(player_->getQuestManager(), player_->getStoryZone(), player_->getStoryVisited(),
                    player_->getSavedQuests(), player_->getSavedFlags());
        if (!player_->getSavedTracked().empty()) story_.setTracked(player_->getSavedTracked());
        storyBoundTo_ = player_.get();
        storyNpcsZone_ = -1;
    }
    if (storyBoundTo_) {
        int dz = debugZonePending_.exchange(-1);
        if (dz >= 0) story_.debugEnter(dz);
    }
    {
        std::string skip;
        { std::lock_guard<std::mutex> lock(debugSkipMutex_); skip.swap(debugSkipTo_); }
        if (!skip.empty() && storyBoundTo_) story_.debugSkipTo(skip);
    }
    if (player_ && debugSpendPending_.exchange(false)) {
        const Attribute order[] = {Attribute::ATTACK, Attribute::CONSTITUTION, Attribute::DEXTERITY};
        for (int k = 0; player_->getAttributePoints() > 0 && k < 1000; ++k) player_->investAttributePoint(order[k % 3]);
        for (const auto& node : SkillTreeData::kOneHandedTree)
            for (int k = 0; player_->getSkillPoints() > 0 && k < 100; ++k) {
                int before = player_->getSkillPoints();
                player_->investPoint(node.name);
                if (player_->getSkillPoints() == before) break;
            }
        aout << "DEBUG: spent points" << std::endl;
    }
    if (debugForgeKitPending_.exchange(false)) {
        // Test kit (debug builds): every metal and stone grade, gold, and
        // enough skill points to take every Smithing node to its cap. Rank
        // locks on metals are lifted for the rest of this session.
        for (int m = 0; m <= (int) MetalType::ADAMANTIUM; m++) player_->addMetal((MetalType) m, 60);
        for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; r++) player_->grantManaStone((ManaStoneRank) r, 25);
        DropResult gold{}; gold.gold = 20000; player_->addLoot(gold);
        int fill = 0;
        for (const auto& node : SkillTreeData::kSmithingTree)
            fill += std::max(0, SkillTreeData::kTierCaps[node.tier] - player_->getSkillLevel(node.name));
        player_->grantSkillPoints(fill);
        player_->grantFreeXp(5000.0f);
        forgeAnyMetal_ = true;
        aout << "DEBUG: forge kit (+" << fill << " skill points)" << std::endl;
    }
    if (debugDumpPending_.exchange(false)) {
        aout << "DEBUG: at " << playerPos_.x << "," << playerPos_.z << " level " << player_->getLevel()
             << " hp% " << player_->getHealthPercent() << " | " << story_.debugDump() << std::endl;
        if (const StoryZone* z = story_.zoneData())
            for (int k = 0; k < (int) z->npcs.size(); k++) {
                Vector3 p = storyNpcPos(k);
                aout << "DEBUG: npc " << z->npcs[k] << " at " << p.x << "," << p.z << " present " << story_.npcPresent(k)
                     << " marker " << story_.marker(k) << std::endl;
            }
        for (const auto& e : story_.entrances()) aout << "DEBUG: entrance at " << e.x << "," << e.z << std::endl;
        aout << "DEBUG: " << MaryTest::debugLine(player_->getQuestManager().flags(), player_->getOrder())
             << " | orders " << player_->orderCount() << std::endl;
        {
            std::string sv = player_->saveData();
            size_t f = sv.find("|fog"), tr = sv.find("|track");
            aout << "DEBUG: save " << sv.size() << " chars, fog " << (f == std::string::npos ? 0 : (int) (sv.find('|', f + 1) == std::string::npos ? sv.size() - f : sv.find('|', f + 1) - f))
                 << " chars, track " << (tr == std::string::npos ? std::string("-") : sv.substr(tr + 6, sv.find('|', tr + 1) - tr - 6)) << std::endl;
        }
        {
            auto c = compass();
            auto t = story_.target();
            aout << "DEBUG: compass has " << c[0] << " bearing " << c[1] << " dist " << c[2] << " kind " << c[3]
                 << " | target " << t.quest << " : " << t.label << " (" << (int) t.kind << ") markers " << mapMarkers().size() << std::endl;
            // Balance bot: where the target is, and whether it's the main story.
            bool main = false;
            QuestManager& qm = player_->getQuestManager();
            if (!t.questId.empty()) {
                const Quest* q = qm.find(t.questId);
                main = q && (q->type == QuestType::MAIN || q->type == QuestType::DUNGEON || q->type == QuestType::RAID);
            } else
                for (const auto& id : qm.order())
                    if (const Quest* q = qm.find(id); q && q->giver == t.npc && q->type != QuestType::SIDE && qm.isAvailable(*q)) main = true;
            aout << "DEBUG: goal kind " << (int) t.kind << " main " << main << " quest " << (t.questId.empty() ? "-" : t.questId)
                 << " npc " << (t.npc.empty() ? "-" : t.npc) << " at " << t.x << "," << t.z << std::endl;
        }
        {
            int oneH = 0;
            for (const auto& node : SkillTreeData::kOneHandedTree) oneH += player_->getSkillLevel(node.name);
            aout << "DEBUG: power attack " << player_->getTotalAttack() << " maxhp " << player_->getMaxHealth()
                 << " atk " << player_->getAttributeValue(Attribute::ATTACK) << " con " << player_->getAttributeValue(Attribute::CONSTITUTION)
                 << " dex " << player_->getAttributeValue(Attribute::DEXTERITY) << " attrpts " << player_->getAttributePoints()
                 << " skillpts " << player_->getSkillPoints() << " 1h " << oneH << " ath " << player_->getSkillLevel(SkillTreeData::kAthleticismTree[0].name)
                 << " freexp " << (int) player_->getFreeXp() << " gold " << player_->getGold() << std::endl;
        }
        aout << "DEBUG: monsters " << (currentMonster_ ? 1 : 0) + (int) squadMonsters_.size() << " enemy at " << enemyPos_.x << "," << enemyPos_.z << " submap " << inSubMap_ << std::endl;
    }
    syncWorld();
    for (const auto& e : story_.takeEvents()) {
        switch (e.kind) {
            case StoryDirector::Event::REWARD: {
                requestAutosave();   // a quest handed in
                playSfx(SFX_QUEST);
                player_->addOverallExperience((float) e.a);
                if (e.b > 0) { DropResult gold{}; gold.gold = e.b; player_->addLoot(gold); }
                aout << "REWARD: " << e.text << " +" << e.a << " XP, +" << e.b << " gold" << std::endl;
                break;
            }
            case StoryDirector::Event::TRAVEL: {
                requestAutosave();
                // Each zone starts at its hub, the camp, with the field quiet -
                // or where its opening plays (Act 1: the Horizon Camp's cages).
                // You come to whole: the rift took a night.
                syncWorld();
                player_->restoreAll();
                isMonsterDying_ = false;
                currentMonster_ = nullptr;
                { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
                state_ = GameState::COMBAT;
                hordeMode_ = false;
                StoryDirector::Place at = story_.arrival();
                playerPos_ = {at.x, 0.0f, at.z};
                playerVelocity_ = {0, 0, 0};
                playerGroundedYInitialized_ = false;
                fieldPackTimer_ = 6.0f;
                break;
            }
            case StoryDirector::Event::TONE:
                player_->getPersonality().addChoice((ResponseType) e.a);
                break;
            case StoryDirector::Event::ITEM:   // a quest's materials, for the forge
                if (e.a >= 0 && e.a <= (int) MetalType::ADAMANTIUM) player_->addMetal((MetalType) e.a, e.b);
                else if (e.a >= 10 && e.a <= 10 + (int) ManaStoneRank::LEGENDARY) player_->grantManaStone((ManaStoneRank) (e.a - 10), e.b);
                else { DropResult parts{}; parts.componentCount = e.b; player_->addLoot(parts); }
                aout << "REWARD: " << e.text << " item " << e.a << " x" << e.b << std::endl;
                break;
            case StoryDirector::Event::TO_HUB:
                // Carried off after the opening (the raid): wake at the hub,
                // patched up by the beasts.
                player_->restoreAll();
                playerPos_ = {story_.world().wake.x, 0.0f, story_.world().wake.z};
                playerVelocity_ = {0, 0, 0};
                playerGroundedYInitialized_ = false;
                fieldPackTimer_ = 8.0f;
                break;
        }
    }
    if (storyBoundTo_) player_->setStoryPlace(story_.zone(), story_.visited());
    // Getting your breath back: a few seconds out of a fight, health comes
    // back slowly anywhere (full in about a minute), and quickly on safe
    // ground - the den (the beasts keep it) and the hub's fire (the levy post).
    if (currentMonster_ || isMonsterDying_) outOfCombat_ = 0.0f;
    else outOfCombat_ += deltaTime;
    if (storyBoundTo_ && outOfCombat_ > 4.0f) {
        float hx = playerPos_.x - Camp::x(), hz = playerPos_.z - Camp::z();
        bool safe = Terrain::ravine(playerPos_.x, playerPos_.z) > 0.05f || hx * hx + hz * hz < 8.0f * 8.0f;
        player_->heal((safe ? 0.06f : 0.016f) * deltaTime);
    }

    player_->update(deltaTime);
    if (player_->isDead()) {
        const SkeletalModel* skel = currentPlayerSkeletal();
        if (!playerDying_ && skel && skel->hasClip("death")) {
            playerDying_ = true;
            std::string fall = gsArmed() && !gsSheathed_ ? gsClip("death") : "death";
            playerDyingTimer_ = skel->clipDuration(fall) + 0.8f;
            triggerOneShot(playerAnim_, skel, fall);
            gsReset(); currentMove_ = -1; gsCycling_ = false;
            playerVelocity_ = {0, 0, 0};
        } else if (!playerDying_ || (playerDyingTimer_ -= deltaTime) <= 0.0f) {
            playerDying_ = false;
            handlePlayerDeath();
        }
    }
    player_->getMap().setZone(worldZone_, Terrain::meshHalfExtent());
    player_->getMap().updateFog(playerPos_);
    refreshNav(deltaTime);
    updateRenderArea();

    if ((autosaveTimer_ += deltaTime) >= kAutosaveSeconds) { autosaveTimer_ = 0.0f; requestAutosave(); }
    if (player_->getLevel() > lastKnownPlayerLevel_) {
        requestAutosave();
        playSfx(SFX_LEVEL_UP);
        lastKnownPlayerLevel_ = player_->getLevel();
        playerLevelUpTimer_ = kLevelUpDuration;
        levelUpOrigin_ = playerPos_;
        levelUpBlastHit_.clear();
    }

    if (shaderNeedsNewProjectionMatrix_) {
        camera_->setPerspective(45.0f * (3.14159f / 180.0f), float(width_) / height_, 0.5f, 100.0f);
        shaderNeedsNewProjectionMatrix_ = false;
    }

    updatePlayerMovement(deltaTime);
    if (player_ && !creatorMode_) updateCamp(deltaTime);
    if (player_ && !creatorMode_) updateStory(deltaTime);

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

    // Locked isometric camera: the eye offset's y and z components are
    // equal, a true fixed 45-degree angle above the follow point, at one
    // constant distance. Near the enemy, the focus leans partway toward it
    // so both stay on screen - a lean rather than the old midpoint +
    // zoom-out, which pumped the zoom in and out every time the player
    // crossed the framing range. (Phase 2 replaces the fixed (0,-5) enemy.)
    constexpr Vector3 kCameraFollowOffset = {0.0f, 10.0f, 10.0f};
    constexpr float kCombatFramingRange = 10.0f;
    constexpr float kCombatFramingLean = 0.35f; // 0 = player only, 0.5 = midpoint
    Vector3 camFocus = playerGroundedPos;
    Vector3 enemyGroundedPos = {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z), enemyPos_.z};
    float toEnemyX = enemyGroundedPos.x - playerGroundedPos.x;
    float toEnemyZ = enemyGroundedPos.z - playerGroundedPos.z;
    if (state_ == GameState::COMBAT && currentMonster_ &&
        toEnemyX * toEnemyX + toEnemyZ * toEnemyZ <= kCombatFramingRange * kCombatFramingRange) {
        camFocus.x += toEnemyX * kCombatFramingLean;
        camFocus.z += toEnemyZ * kCombatFramingLean;
    }
    // Ease the focus point toward its target instead of snapping, so
    // starting/stopping and the combat lean above glide rather than jolt. Snap on the first frame, while falling, and on
    // teleports (respawn/stage entry) so the camera doesn't sweep across
    // the map to catch up.
    constexpr float kCameraFollowRate = 10.0f; // higher = tighter follow
    constexpr float kCameraSnapDistance = 15.0f;
    float focusDx = camFocus.x - cameraFocus_.x, focusDz = camFocus.z - cameraFocus_.z;
    if (!cameraFocusInitialized_ || playerFalling_ ||
        focusDx * focusDx + focusDz * focusDz > kCameraSnapDistance * kCameraSnapDistance) {
        cameraFocus_ = camFocus;
        cameraFocusInitialized_ = true;
    } else {
        float follow = std::min(1.0f, kCameraFollowRate * deltaTime);
        cameraFocus_.x += (camFocus.x - cameraFocus_.x) * follow;
        cameraFocus_.y += (camFocus.y - cameraFocus_.y) * follow;
        cameraFocus_.z += (camFocus.z - cameraFocus_.z) * follow;
    }
    camera_->setTarget(cameraFocus_);
    // Camera turn: in a fight it swings round behind the player to look at
    // the target; out of one it eases back to the default view.
    {
        float want = camYawRad_;
        bool engaged = state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !inSubMap_;
        float ex = playerGroundedPos.x - enemyPos_.x, ez = playerGroundedPos.z - enemyPos_.z;
        if (engaged && ex * ex + ez * ez <= kLockOnRange * kLockOnRange && ex * ex + ez * ez > 1.0f) want = atan2f(ex, ez);
        else if (state_ != GameState::COMBAT) want = 0.0f;
        float diff = remainderf(want - camYawRad_, 6.2831853f);
        camYawRad_ = remainderf(camYawRad_ + diff * std::min(1.0f, kCameraTurnRate * deltaTime), 6.2831853f);
    }
    float cy = cosf(camYawRad_), sy = sinf(camYawRad_);
    Vector3 camEye = {cameraFocus_.x + kCameraFollowOffset.x * cy + kCameraFollowOffset.z * sy,
                       cameraFocus_.y + kCameraFollowOffset.y,
                       cameraFocus_.z - kCameraFollowOffset.x * sy + kCameraFollowOffset.z * cy};
    // Never inside a hill behind the player (the mountains at the edges).
    camEye.y = std::max(camEye.y, groundHeight(camEye.x, camEye.z) + 2.0f);
    if (creatorMode_) {
        // Character creator: a close, level view from the front, the
        // character standing right of centre (the creator's panels are on
        // the left); the player turns them with a drag.
        playerYawDeg_ = creatorYawDeg_.load();
        // Picking the face, the camera eases in on it.
        float zoomTarget = creatorCloseUp_.load() ? 1.0f : 0.0f;
        float zoomStep = deltaTime / kCreatorZoomSeconds;
        creatorZoom_ = zoomTarget > creatorZoom_ ? std::min(zoomTarget, creatorZoom_ + zoomStep)
                                                 : std::max(zoomTarget, creatorZoom_ - zoomStep);
        float z = smoothStep(creatorZoom_);
        float h = player_->getAppearance().height;
        float dist = kCreatorCameraDistance + (kCreatorFaceDistance - kCreatorCameraDistance) * z;
        Vector3 focus = {playerGroundedPos.x - (kCreatorFrameShift + (kCreatorFaceShift - kCreatorFrameShift) * z),
                         playerGroundedPos.y + (0.9f + (kCreatorFaceHeight - 0.9f) * z) * h, playerGroundedPos.z};
        camEye = {focus.x, focus.y + 0.35f * (1.0f - z) + 0.03f * z, focus.z + dist};
        cameraFocus_ = focus;
        camera_->setTarget(focus);
    }
    camera_->setPosition(camEye);
    {
        Vector3 f = {cameraFocus_.x - camEye.x, cameraFocus_.y - camEye.y, cameraFocus_.z - camEye.z};
        float len = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
        if (len > 1e-4f) gpuSkinner_.setViewDir({f.x / len, f.y / len, f.z / len});
        if (creatorMode_ && len > 1e-4f) {
            // The creator's portrait light rides with the camera: a key from
            // its upper left and a fill from its right, so the face keeps its
            // shade and highlight however the player turns the character.
            Vector3 fwd = {f.x / len, f.y / len, f.z / len};
            Vector3 right = {-fwd.z, 0.0f, fwd.x};
            float rl = sqrtf(right.x * right.x + right.z * right.z);
            if (rl > 1e-4f) { right.x /= rl; right.z /= rl; } else right = {1, 0, 0};
            Vector3 up = {right.y * fwd.z - right.z * fwd.y, right.z * fwd.x - right.x * fwd.z, right.x * fwd.y - right.y * fwd.x};
            auto unit = [](Vector3 v) {
                float l = sqrtf(v.x * v.x + v.y * v.y + v.z * v.z);
                return Vector3{v.x / l, v.y / l, v.z / l};
            };
            Vector3 key = unit({-fwd.x * 0.80f - right.x * 0.55f + up.x * 0.65f,
                                -fwd.y * 0.80f - right.y * 0.55f + up.y * 0.65f,
                                -fwd.z * 0.80f - right.z * 0.55f + up.z * 0.65f});
            Vector3 fill = unit({-fwd.x * 0.55f + right.x * 0.90f + up.x * 0.10f,
                                 -fwd.y * 0.55f + right.y * 0.90f + up.y * 0.10f,
                                 -fwd.z * 0.55f + right.z * 0.90f + up.z * 0.10f});
            gpuSkinner_.setHeroLight(1.0f, key, fill);
            creatorKey_ = key;
        } else {
            gpuSkinner_.setHeroLight(0.0f, {-0.45f, 0.55f, 0.70f}, {0.8f, 0.1f, 0.6f});
        }
    }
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

    if (Lighting::gLook.fixedSky) bg_color = {Lighting::gLook.sky[0], Lighting::gLook.sky[1], Lighting::gLook.sky[2]};
    if (inSilo_) bg_color = {0.01f, 0.01f, 0.012f};   // nothing outside silo seven's walls
    glClearColor(bg_color.x, bg_color.y, bg_color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Deferred from wherever currentZone_ last changed - see groundColorDirty_'s
    // declaration in Renderer.h for why this can't just run there directly.
    if (groundColorDirty_) {
        refreshGroundColor();
        groundColorDirty_ = false;
    }

    // Update enemy animation state (the player's is advanced alongside its
    // movement in updatePlayerMovement()).
    updateEnemies(deltaTime);

    // Update Timers & Logic
    if (monsterHitTimer_ > 0) monsterHitTimer_ -= deltaTime;
    if (playerHitTimer_ > 0) playerHitTimer_ -= deltaTime;
    if (playerLevelUpTimer_ > 0) {
        playerLevelUpTimer_ -= deltaTime;
        // Level-up blast: each enemy within reach is hit once, as the
        // leading ring reaches it.
        if (state_ == GameState::COMBAT && player_) {
            float waveRadius = levelUpWaveRadius(kLevelUpDuration - playerLevelUpTimer_);
            float damage = player_->getTotalAttack() * kLevelUpBlastDamage;
            auto reached = [&](const Vector3& pos, const Monster* who) {
                if (std::find(levelUpBlastHit_.begin(), levelUpBlastHit_.end(), who) != levelUpBlastHit_.end()) return false;
                float dx = pos.x - levelUpOrigin_.x, dz = pos.z - levelUpOrigin_.z;
                float dist = sqrtf(dx * dx + dz * dz);
                if (dist > kLevelUpWaveReach || waveRadius < dist) return false;
                levelUpBlastHit_.push_back(who);
                return true;
            };
            // The active target (at the fixed spot the draw code uses).
            if (currentMonster_ && !isMonsterDying_ && reached(enemyPos_, currentMonster_.get())) {
                aout << "COMBAT: Level-up blast wave hits for " << damage << std::endl;
                processHit(damage);
            }
            // Waiting squad members flinch and take the damage too, but it
            // can't finish them - they're not in the fight yet, so a kill
            // here would skip them out of the wave order.
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (auto& member : squadMonsters_) {
                if (!member.monster || member.falling() || !reached(member.pos, member.monster.get())) continue;
                float dealt = std::min(damage, std::max(0.0f, member.monster->getHealth() - 1.0f));
                if (dealt > 0.0f) member.monster->takeDamage(dealt);
                triggerOneShot(member.anim, kindFor(member.race, MonsterClass::FOOT_SOLDIER).skel, "hit");
                aout << "COMBAT: Level-up blast wave hits a squad orc for " << dealt << std::endl;
            }
        }
    }

    if (isMonsterDying_) {
        monsterDeathTimer_ -= deltaTime;
        // The last of a wave can fall together: a new wave would pop the
        // squad's bodies away mid-fall.
        bool anyFalling = false, anyStanding = false;
        {
            std::lock_guard<std::mutex> lock(squadMutex_);
            for (const auto& m : squadMonsters_) (m.falling() ? anyFalling : anyStanding) = true;
        }
        if (monsterDeathTimer_ <= 0 && (anyStanding || !anyFalling)) {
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
                    auto next = std::find_if(squadMonsters_.begin(), squadMonsters_.end(),
                                             [](const SquadMonster& m) { return !m.falling(); });
                    if (next != squadMonsters_.end()) {
                        targetPinned_ = false;
                        currentMonster_ = std::move(next->monster);
                        currentMonsterRace_ = next->race;
                        enemyAnim_ = next->anim;
                        enemyPos_ = next->pos;
                        enemyYawDeg_ = next->yawDeg;
                        enemyBrain_ = next->brain;   // (mid-swing stays mid-swing)
                        squadMonsters_.erase(next);
                        promoted = true;
                    }
                }
                if (!promoted) {
                    // In the horde, waves climb indefinitely (see the
                    // class-rotation comment in spawnMonster()); in the
                    // story, updateStory() decides what comes next.
                    if (player_) player_->onOrderEvent(OrderSystem::ContractKind::CLEAR_WAVES);
                    addTrialScore(OrderSystem::kScorePerWave * currentWave_);
                    currentWave_++;
                    if (hordeMode_ || rankTrialActive_ || !story_.bound()) spawnMonster();
                }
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
    activeDamageTexts_.erase(std::remove_if(activeDamageTexts_.begin(), activeDamageTexts_.end(),
                                            [](const DamageText& d) { return !d.active; }), activeDamageTexts_.end());

    // Update Projectiles
    for (auto& p : activeProjectiles_) {
        if (!p.active) continue;

        Vector3 dir = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
        float dist = sqrtf(dir.x*dir.x + dir.y*dir.y + dir.z*dir.z);

        if (dist < 0.5f) {
            p.active = false;
            if (p.isMagic) spellFx_.impact(p.element, p.tier, p.pos);
            if (p.isMagic && player_ && currentMonster_ && !isMonsterDying_)
                player_->onOrderEvent(OrderSystem::ContractKind::SPELL_HITS);
            float landed = p.damage;
            if (!p.isMagic && currentMonster_) landed = currentMonster_->afterDefense(landed);
            processHit(landed, p.specialEffect, p.skillName, p.isHeavy);
        } else {
            p.pos.x += (dir.x / dist) * p.speed * deltaTime;
            p.pos.y += (dir.y / dist) * p.speed * deltaTime;
            p.pos.z += (dir.z / dist) * p.speed * deltaTime;
            if (p.isMagic) spellFx_.projectile(p.element, p.tier, p.pos, {dir.x / dist, dir.y / dist, dir.z / dist}, deltaTime);
            else spellFx_.arrow(p.pos, {dir.x / dist, dir.y / dist, dir.z / dist});
        }
    }

    // A jump of more than a few metres in one frame (travel, the beasts
    // carrying you to the den, a respawn) mid-swing would join the blade's
    // trail from where you were to where you are - and a scene's lines pause
    // the game, so it wouldn't age out. Drop it. (The cloak sees jumps itself.)
    {
        float jx = playerPos_.x - jumpAnchor_.x, jz = playerPos_.z - jumpAnchor_.z;
        if (jx * jx + jz * jz > 5.0f * 5.0f) swipeTrail_.clear();
        jumpAnchor_ = playerPos_;
    }

    PerfClock::time_point drawStart = PerfClock::now();
    if (!models_.empty()) {
        float viewProjection[16];
        Utility::multiplyMatrices(viewProjection, camera_->getProjectionMatrix(), camera_->getViewMatrix());
        // This frame's light (Lighting.h): the zone's look (silo seven's room
        // has its own), the camera, fog into the sky colour, the fires and
        // spells near the player.
        Lighting::gLook = inSilo_ ? Lighting::kSiloInside : Lighting::gWorldLook;
        if (creatorMode_) {
            Lighting::gLook.sunDir[0] = creatorKey_.x; Lighting::gLook.sunDir[1] = creatorKey_.y; Lighting::gLook.sunDir[2] = creatorKey_.z;
        }
        Lighting::gFrame.shadowOffset = creatorMode_ ? 0.12f : 1.0f;
        Lighting::gFrame.serial++;
        Lighting::invert(viewProjection, Lighting::gFrame.invViewProj);
        Lighting::gFrame.eye[0] = camEye.x; Lighting::gFrame.eye[1] = camEye.y; Lighting::gFrame.eye[2] = camEye.z;
        Lighting::gFrame.fogCol[0] = bg_color.x; Lighting::gFrame.fogCol[1] = bg_color.y; Lighting::gFrame.fogCol[2] = bg_color.z;
        Lighting::gFrame.fogScale = (creatorMode_ || inSilo_) ? 0.0f : 1.0f;
        gatherLights(animClock(frameStart));
        if (debugGfxOff_.load() & 2) Lighting::gFrame.points = 0;
        if (debugGfxOff_.load() & 4) Lighting::gFrame.fogScale = 0.0f;

        // 1. Draw Ground - the terrain (forest, tundra, swamp, mountains);
        // the flat green plane only if it couldn't be built.
        bool hall = creatorMode_ && drawCreatorBackdrop();
        if (hall) {
            drawFootShadows(viewProjection);
            shader_->activate();
        } else if (terrain_.ready()) {
            // Inside silo seven the room is the whole world: no field outside it.
            if (!inSilo_) terrain_.draw(viewProjection);
            drawSiloInside(viewProjection);
            if (!inSilo_) terrain_.drawWater(viewProjection, animClock(frameStart));
            drawFootShadows(viewProjection);
            if (!inSilo_) props_.draw(viewProjection, cameraFocus_, camEye);
            shader_->activate();
        } else
            renderModel(models_[MODEL_GROUND], viewProjection, {0, -kGroundThickness * 0.5f, 0}, {0, 0, 0},
                        {worldHalfExtent() * 2.0f, kGroundThickness, worldHalfExtent() * 2.0f});

        // The characters cast shadows (recorded as they're drawn, drawn into
        // the map at the end of the frame).
        bool casting = shadow_.ready();
        shadow_.setRecording(casting);
        gpuSkinner_.setRecording(casting);

        // 2. Draw Player (Always visible in both states)
        Vector3 playerRot = {0, playerYawDeg_, 0};
        Vector3 playerScale = {0.8f, 1.5f, 0.5f}; // only used by the no-rig fallback cubes below
        Vector3 playerRenderPos = playerGroundedPos; // computed above, also drives the camera follow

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
            if (creatorMode_) updateCreatorDraw(frameDeltaTime_);
            else easeStance(playerAnim_, playerStanceName(), frameDeltaTime_);
            updatePlayerHands(frameDeltaTime_);
            buildPlayerPose(*pSkel);
            ClothFrame cloakFrame;
            cloakFrame.worldOrigin = playerRenderPos;
            cloakFrame.yawRad = playerYawDeg_ * (3.14159265f / 180.0f);
            // Height and build from character creation scale the body and
            // its gear together, about the feet.
            const Appearance& look = player_->getAppearance();
            const float bodyScale = playerBodyScale();
            cloakFrame.scale = pSkel->normScale() * bodyScale * look.height;
            cloakFrame.normOrigin = pSkel->normOrigin();
            Vector3 drawScale = {bodyScale * look.build, bodyScale * look.height, bodyScale * look.build};
            GpuSkinner::Recolor recolor = playerRecolor();
            if (pSkel == playerSkeletalMale_.get() && playerCloak_.ready()) {
                // Cloth moves vertices after skinning, so this one is CPU-skinned.
                Model skinned = skinFor(*pSkel, playerAnim_, &playerCloak_, &cloakFrame, &playerPose_);
                renderModel(skinned, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            } else {
                // A head preset replaces the body's own head (hidden by its cover bit).
                const HeadPreset* head = playerHeadPreset();
                uint32_t hide = wornGearMask() | (head ? 1u << kHeadCoverBit : 0u);
                drawSkinned(*pSkel, playerAnim_, viewProjection, playerRenderPos, playerRot, drawScale, playerTint,
                            &skinJoints_, &skinJointMatrices_, hide, &recolor, &playerPose_);
                if (head) {
                    float modelMatrix[16], mvp[16];
                    Utility::buildModelMatrix(modelMatrix, playerRenderPos, playerRot, drawScale);
                    Utility::multiplyMatrices(mvp, viewProjection, modelMatrix);
                    GpuSkinner::Recolor headRecolor = playerRecolor(true);
                    gpuSkinner_.draw(*head->model, gpuBones_, mvp, pSkel->normOrigin(), pSkel->normScale(), playerTint,
                                     0.0f, 0u, &headRecolor);
                }
                drawPlayerGear(*pSkel, viewProjection, playerRenderPos, playerRot, drawScale, playerTint, cloakFrame);
            }
            Model weapon({}, std::vector<Index>{}, nullptr);
            bool bladeOut = false;
            if (!story_.unarmed() && buildWeaponModel(*pSkel, weapon)) {
                renderModel(weapon, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
                auto held = player_->getEquippedItem(Slot::HAND_R);
                bladeOut = held && held->getWeaponType() != WeaponType::RANGED;
            }
            // Swipe trail: the blade's last moments while a melee swing plays,
            // brighter and warmer the better the player knows the weapon.
            for (auto& sm : swipeTrail_) sm.age += frameDeltaTime_;
            swipeTrail_.erase(std::remove_if(swipeTrail_.begin(), swipeTrail_.end(),
                              [](const SwipeSample& sm) { return sm.age > kSwipeTrailSeconds; }), swipeTrail_.end());
            if (bladeOut && currentMove_ >= 0 && !playerAnim_.oneShot.empty() && gsTrailOn()) {
                float mm[16];
                Utility::buildModelMatrix(mm, playerRenderPos, playerRot, drawScale);
                auto world = [&](const Vector3& p) {
                    return Vector3{mm[0] * p.x + mm[4] * p.y + mm[8] * p.z + mm[12],
                                   mm[1] * p.x + mm[5] * p.y + mm[9] * p.z + mm[13],
                                   mm[2] * p.x + mm[6] * p.y + mm[10] * p.z + mm[14]};
                };
                // The arc reaches further than the blade with Strength and
                // Dexterity (both what it hits and the trail it leaves).
                Vector3 bladeBase = world(playerBlade_[0]), bladeTip = world(playerBlade_[1]);
                float arc = 1.0f + player_->arcBonus();
                bladeTip = {bladeBase.x + (bladeTip.x - bladeBase.x) * arc, bladeBase.y + (bladeTip.y - bladeBase.y) * arc,
                            bladeBase.z + (bladeTip.z - bladeBase.z) * arc};
                swipeTrail_.push_back({bladeBase, bladeTip, 0.0f});
                if (swipeTrail_.size() >= 2 && frameDeltaTime_ > 0.0f) {
                    const Vector3& now = swipeTrail_.back().tip;
                    const Vector3& was = swipeTrail_[swipeTrail_.size() - 2].tip;
                    Vector3 vel = {(now.x - was.x) / frameDeltaTime_, (now.y - was.y) / frameDeltaTime_, (now.z - was.z) / frameDeltaTime_};
                    swipeVelocity_ = vel;
                    // Only the fast part of a swing, not the wind-up.
                    if (vel.x * vel.x + vel.y * vel.y + vel.z * vel.z > 16.0f) {
                        spellFx_.swipeSparks(now, vel, swipeColor(), frameDeltaTime_);
                        strikeAlongBlade(swipeTrail_[swipeTrail_.size() - 2], swipeTrail_.back());
                    }
                }
            }
            if (swipeTrail_.size() >= 2) {
                std::vector<Vector3> base, tip;
                for (const auto& sm : swipeTrail_) { base.push_back(sm.base); tip.push_back(sm.tip); }
                spellFx_.swipe(base, tip, swipeColor());
            }
            // Off-hand position in the world, for spells cast from it.
            if (playerLeftHandJoint_ >= 0 && playerLeftHandJoint_ < (int) skinJoints_.size()) {
                Vector3 raw = skinJoints_[playerLeftHandJoint_];
                Vector3 o = pSkel->normOrigin();
                float s = pSkel->normScale() * bodyScale;
                float lx = (raw.x - o.x) * s * look.build, ly = (raw.y - o.y) * s * look.height, lz = (raw.z - o.z) * s * look.build;
                float c = cosf(cloakFrame.yawRad), sn = sinf(cloakFrame.yawRad);
                offhandX_.store(playerRenderPos.x + c * lx + sn * lz);
                offhandY_.store(playerRenderPos.y + ly);
                offhandZ_.store(playerRenderPos.z - sn * lx + c * lz);
                offhandValid_.store(true);
            }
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

        if (!creatorMode_) { drawPersistent_ = true; drawCamp(viewProjection); drawStory(viewProjection); drawPersistent_ = false; }
        if (creatorMode_) {
            // Only the character in the creator.
        } else if (state_ == GameState::BASE) {
            // 3. Draw Settlement NPCs
            float xOffset = -4.0f;
            for (const auto& npc : currentZone_.settlementNPCs) {
                renderModel(models_[MODEL_NPC_BODY], viewProjection, {xOffset, 0, -2}, {0, 0, 0}, {0.5f, 1.2f, 0.5f});
                xOffset += 2.0f;
            }
        } else {
            // 4. Draw Enemy (Combat Mode)
            if (currentMonster_) {
                const SkeletalModel* eSkelDraw = currentEnemySkeletal();
                // Rigged enemies show hits and death with clips; only the
                // fallback meshes pulse and shrink.
                float pulse = (monsterHitTimer_ > 0 && !eSkelDraw) ? 1.2f : 1.0f;
                float deathShrink = (isMonsterDying_ && !eSkelDraw) ? monsterDeathTimer_ : 1.0f;

                Vector3 enemyBasePos = {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z), enemyPos_.z};
                Vector3 enemyRot = {0, enemyYawDeg_, 0};

                // Race recolor, boosted toward white while the hit-flash
                // timer is running - same priority order as playerTint.
                Vector4 enemyTint = enemyRaceTint(currentMonsterRace_);
                if (monsterHitTimer_ > 0.0f) {
                    float flash = monsterHitTimer_ / kHitFlashDuration;
                    enemyTint = {enemyTint.r + flash * 2.5f, enemyTint.g + flash * 2.5f, enemyTint.b + flash * 2.5f, enemyTint.a};
                }

                const SkeletalModel* eSkel = currentEnemySkeletal();
                float s = (eSkel ? engagedKind().drawScale : 1.0f) * deathShrink * pulse;
                Vector3 enemyPulseScale = {s, s, s};
                if (eSkel) {
                    drawSkinned(*eSkel, enemyAnim_, viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint,
                                nullptr, &enemyJointMatrices_);
                    Model held({}, std::vector<Index>{}, nullptr);
                    if (engagedWeapon() && buildHeldModel(*eSkel, enemyJointMatrices_, *engagedWeapon(), held, &enemyAnim_))
                        renderModel(held, viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint);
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
            // if the rig failed to load), race-tinted, flashing when hit.
            for (const auto& squadMember : squadMonsters_) {
                EnemyKind kind = kindFor(squadMember.race, MonsterClass::FOOT_SOLDIER);
                Vector4 squadTint = enemyRaceTint(squadMember.race);
                if (squadMember.hitFlash > 0.0f) {
                    float flash = squadMember.hitFlash / kHitFlashDuration;
                    squadTint = {squadTint.r + flash * 2.5f, squadTint.g + flash * 2.5f, squadTint.b + flash * 2.5f, squadTint.a};
                }
                if (kind.skel) {
                    Vector3 rot = {0, squadMember.yawDeg, 0};
                    Vector3 scale = {kind.drawScale, kind.drawScale, kind.drawScale};
                    drawSkinned(*kind.skel, squadMember.anim, viewProjection, squadMember.pos, rot,
                                scale, squadTint, nullptr, &enemyJointMatrices_);
                    Model held({}, std::vector<Index>{}, nullptr);
                    if (kind.weapon && buildHeldModel(*kind.skel, enemyJointMatrices_, *kind.weapon, held, &squadMember.anim))
                        renderModel(held, viewProjection, squadMember.pos, rot, scale, squadTint);
                } else if (const Model* sMesh = orcModel_.get()) {
                    renderModel(*sMesh, viewProjection, squadMember.pos, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, squadTint);
                }
            }

            // Draw Sub-Map Entrance if active
            if (subMapActive_) {
                renderModel(models_[MODEL_SUBMAP], viewProjection, subMapPos_, {0,0,0}, {2.0f, 0.1f, 2.0f}); // Trapdoor look
            }
        }

        shadow_.setRecording(false);
        gpuSkinner_.setRecording(false);

        // 4. Draw Projectiles
        // Arrows (the only physical projectiles) are drawn by SpellFx below.
        // Spell effects: camera-facing, so they need the screen-plane axes.
        {
            Vector3 f = {cameraFocus_.x - camEye.x, cameraFocus_.y - camEye.y, cameraFocus_.z - camEye.z};
            float fl = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
            f = {f.x / fl, f.y / fl, f.z / fl};
            Vector3 right = {-f.z, 0.0f, f.x};   // forward x world up
            float rl = sqrtf(right.x * right.x + right.z * right.z);
            right = rl > 1e-5f ? Vector3{right.x / rl, 0.0f, right.z / rl} : Vector3{1, 0, 0};
            Vector3 up = {right.y * f.z - right.z * f.y, right.z * f.x - right.x * f.z, right.x * f.y - right.y * f.x};
            spellFx_.draw(viewProjection, right, up);
            shader_->activate();
        }

        // 5. Damage numbers: projected to the screen for the Android overlay
        // (DamagePopupView), which draws them as text.
        {
            std::vector<float> popups;
            for (const auto& dt : activeDamageTexts_) {
                if (!dt.active) continue;
                const float* m = viewProjection;
                float cx = m[0] * dt.pos.x + m[4] * dt.pos.y + m[8] * dt.pos.z + m[12];
                float cy = m[1] * dt.pos.x + m[5] * dt.pos.y + m[9] * dt.pos.z + m[13];
                float cw = m[3] * dt.pos.x + m[7] * dt.pos.y + m[11] * dt.pos.z + m[15];
                if (cw <= 0.01f) continue;
                float sx = (cx / cw * 0.5f + 0.5f) * width_;
                float sy = (1.0f - (cy / cw * 0.5f + 0.5f)) * height_;
                popups.insert(popups.end(), {sx, sy, dt.damage, 1.0f - std::max(0.0f, dt.timer), dt.onPlayer ? 1.0f : 0.0f});
            }
            std::lock_guard<std::mutex> lock(popupMutex_);
            popupData_.swap(popups);
        }
        if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
            drawLockOnRing(viewProjection, animClock(frameStart));
        }

        // 6. Draw Dust (Exploding Monster)
        for (const auto& d : activeDust_) {
            renderModel(models_[MODEL_DUST], viewProjection, d.pos, {0,0,0}, {0.05f, 0.05f, 0.05f});
        }

        // 6b. Draw Loot Pop
        for (const auto& lp : activeLootParticles_) {
            renderModel(models_[lp.isGold ? MODEL_LOOT_GOLD : MODEL_LOOT_STONE], viewProjection, lp.pos, {0,0,0}, {0.1f, 0.1f, 0.1f});
        }

        // 7. Level-up light burst and blast wave
        if (playerLevelUpTimer_ > 0) {
            drawLevelUpEffect(viewProjection, playerGroundedPos, kLevelUpDuration - playerLevelUpTimer_);
        }
    }

    shadowPass(camEye);
    trimMeshCache();
    if (int want = settingSwapInterval_.load(); want != swapInterval_) {
        eglSwapInterval(display_, want);
        swapInterval_ = want;
    }
    PerfClock::time_point swapStart = PerfClock::now();
    eglSwapBuffers(display_, surface_);
    PerfClock::time_point swapEnd = PerfClock::now();
    updateUI();

    frameStats_.drawMs += std::chrono::duration<double, std::milli>(swapStart - drawStart).count();
    frameStats_.swapMs += std::chrono::duration<double, std::milli>(swapEnd - swapStart).count();
    if (++frameStats_.frames >= 120) {
        double n = frameStats_.frames;
        aout << "PERF: avg frame " << frameStats_.frameMs / n << "ms (" << (1000.0 * n / frameStats_.frameMs)
             << " fps) | draw " << frameStats_.drawMs / n << "ms (skinning " << frameStats_.skinMs / n
             << "ms) | shadow " << frameStats_.shadowMs / n << "ms (" << (int) (frameStats_.casters / n) << " casters, " << (int) (frameStats_.casterVerts / n) << " static verts, props redrawn " << (int) frameStats_.staticRedraws << "x) | swap " << frameStats_.swapMs / n << "ms | at " << (int) playerPos_.x << "," << (int) playerPos_.z
             << std::endl;
        frameStats_ = FrameStats{};
    }
}

// buildSkinnedModel() for st's current pose, with its cost added to
// frameStats_.skinMs so the PERF line can separate CPU skinning from the
// rest of the draw.
// The equipped right-hand weapon, posed with the hand: its vertices are in
// the hand joint's local space, so the joint's world matrix from this
// frame's skinning puts them in the hand, then the same normalization the
// character mesh gets makes it drawable with the player's transform.
// One-handed weapons use sword.glb; other types have no model yet.
bool Renderer::buildWeaponModel(const SkeletalModel& skel, Model& out) {
    if (!player_ || !swordModel_ || playerRightHandJoint_ < 0) return false;
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    // The creator's greatsword waits on the back until the hand takes it.
    if (creatorGsDraw() && creatorDraw_ < creatorGrabAt() && (creatorArmed_ || creatorDraw_ > 0.0f) &&
        greatswordModel_ && skel.socket("BackSheath"))
        return buildHeldModel(skel, skinJointMatrices_, *greatswordModel_, out, nullptr, "BackSheath");
    // The model follows the held weapon's type (placeholder until items carry a model id).
    switch (heldWeaponType()) {
        case WeaponType::TWO_HANDED:
            if (!greatswordModel_) return false;
            if (gsArmed()) {
                if (gsDropped_ && playerDying_) {
                    // Out of the hands as the body falls: down to the ground,
                    // turning flat as it lands.
                    float m[16];
                    std::copy(gsDropM_, gsDropM_ + 16, m);
                    Vector3 o = skel.normOrigin();
                    float k = std::min(1.0f, gsDropT_ / 0.45f);
                    float fall = k * k;
                    Vector3 y = {m[4], m[5], m[6]};
                    float len = sqrtf(y.x * y.x + y.y * y.y + y.z * y.z);
                    Vector3 yu = {y.x / len, y.y / len, y.z / len};
                    Vector3 flat = {yu.x, 0.0f, yu.z};
                    float fl = sqrtf(flat.x * flat.x + flat.z * flat.z);
                    flat = fl > 1e-3f ? Vector3{flat.x / fl, 0.0f, flat.z / fl} : Vector3{1, 0, 0};
                    // Turn the blade toward the flat direction by `fall` of the angle between.
                    Vector3 ax = {yu.y * flat.z - yu.z * flat.y, yu.z * flat.x - yu.x * flat.z, yu.x * flat.y - yu.y * flat.x};
                    float sa = sqrtf(ax.x * ax.x + ax.y * ax.y + ax.z * ax.z), ca = yu.x * flat.x + yu.y * flat.y + yu.z * flat.z;
                    float ang = atan2f(sa, ca) * fall;
                    if (sa > 1e-4f) {
                        ax = {ax.x / sa, ax.y / sa, ax.z / sa};
                        float c = cosf(ang), sn = sinf(ang), t = 1.0f - c;
                        float R[9] = {t * ax.x * ax.x + c, t * ax.x * ax.y + sn * ax.z, t * ax.x * ax.z - sn * ax.y,
                                      t * ax.x * ax.y - sn * ax.z, t * ax.y * ax.y + c, t * ax.y * ax.z + sn * ax.x,
                                      t * ax.x * ax.z + sn * ax.y, t * ax.y * ax.z - sn * ax.x, t * ax.z * ax.z + c};
                        for (int col = 0; col < 3; col++) {
                            float x = m[col * 4], yv = m[col * 4 + 1], z = m[col * 4 + 2];
                            m[col * 4] = R[0] * x + R[3] * yv + R[6] * z;
                            m[col * 4 + 1] = R[1] * x + R[4] * yv + R[7] * z;
                            m[col * 4 + 2] = R[2] * x + R[5] * yv + R[8] * z;
                        }
                    }
                    // The grip comes down to just above the ground (raw y = the body's floor).
                    float ground = o.y + 0.04f / std::max(1e-4f, skel.normScale());
                    m[13] = m[13] + (ground - m[13]) * fall;
                    buildPlacedModel(skel, m, *greatswordModel_, out, nullptr);
                    return true;
                }
                if (gsSheathed_ && skel.socket("BackSheath"))
                    return buildHeldModel(skel, skinJointMatrices_, *greatswordModel_, out, nullptr, "BackSheath");
            }
            return buildHeldModel(skel, skinJointMatrices_, *greatswordModel_, out, &playerAnim_,
                                  "RightHand", playerBlade_, gsGripM_);
        case WeaponType::RANGED:   // the bow sits in the left hand
            return bowModel_ && buildHeldModel(skel, skinJointMatrices_, *bowModel_, out, &playerAnim_, "LeftHand");
        case WeaponType::ONE_HANDED: break;
        default: return false;
    }
    const Model* model = swordModel_.get();
    if (weapon && weapon->getName().find("Cleaver") != std::string::npos && orcWeaponModel_) model = orcWeaponModel_.get();
    return buildHeldModel(skel, skinJointMatrices_, *model, out, &playerAnim_, "RightHand", playerBlade_);
}

bool Renderer::buildHeldModel(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                              Model& out, const CharacterAnimState* st, const char* hand, Vector3* blade, float* placed) const {
    // The weapon is in the shared weapon convention and sits at
    // jointWorld * socket (see SkeletalModel::Socket).
    const Socket* grip = skel.socket(hand);
    if (!grip || jointMatrices.size() < (size_t) (grip->joint + 1) * 16) return false;
    float m[16];
    Utility::multiplyMatrices(m, &jointMatrices[grip->joint * 16], grip->matrix);
    // Wrist correction for this clip, eased in/out over 0.2s so the blade
    // turns rather than snaps.
    if (st && !st->oneShot.empty()) {
        auto adj = grip->clipAdjustDeg.find(st->oneShot);
        if (adj != grip->clipAdjustDeg.end()) {
            float dur = skel.clipDuration(st->oneShot);
            float w = std::max(0.0f, std::min({1.0f, st->oneShotTime / 0.2f, (dur - st->oneShotTime) / 0.2f}));
            const float d2r = 3.14159265f / 180.0f;
            float ax = adj->second.x * w * d2r, ay = adj->second.y * w * d2r, az = adj->second.z * w * d2r;
            float cx = cosf(ax), sx = sinf(ax), cy = cosf(ay), sy = sinf(ay), cz = cosf(az), sz = sinf(az);
            // Column-major Rz * Ry * Rx.
            float rot[16] = {cz * cy, sz * cy, -sy, 0,
                             cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx, 0,
                             cz * sy * cx + sz * sx, sz * sy * cx - cz * sx, cy * cx, 0,
                             0, 0, 0, 1};
            float base[16];
            std::copy(m, m + 16, base);
            Utility::multiplyMatrices(m, base, rot);
        }
    }
    if (placed) std::copy(m, m + 16, placed);
    buildPlacedModel(skel, m, weapon, out, blade);
    return true;
}

void Renderer::buildPlacedModel(const SkeletalModel& skel, const float* m, const Model& weapon, Model& out, Vector3* blade) const {
    Vector3 o = skel.normOrigin();
    float s = skel.normScale();
    const auto& src = weapon.vertices();
    std::vector<Vertex> verts;
    verts.reserve(src.size());
    float bladeLen = 0.0f;
    for (const auto& v : src) {
        bladeLen = std::max(bladeLen, v.position.y);   // weapons point their blade up +Y
        const Vector3& p = v.position;
        const Vector3& n = v.normal;
        Vector3 raw = {m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12],
                       m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13],
                       m[2] * p.x + m[6] * p.y + m[10] * p.z + m[14]};
        Vector3 rn = {m[0] * n.x + m[4] * n.y + m[8] * n.z,
                      m[1] * n.x + m[5] * n.y + m[9] * n.z,
                      m[2] * n.x + m[6] * n.y + m[10] * n.z};
        float len = sqrtf(rn.x * rn.x + rn.y * rn.y + rn.z * rn.z);
        if (len > 1e-6f) rn = {rn.x / len, rn.y / len, rn.z / len};
        verts.emplace_back(Vector3{(raw.x - o.x) * s, (raw.y - o.y) * s, (raw.z - o.z) * s}, v.uv, rn);
    }
    out = Model(std::move(verts), weapon.sharedIndices(), weapon.sharedTexture());
    if (blade) {
        // Blade base (just past the guard) and tip, in the body's model space.
        for (int k = 0; k < 2; k++) {
            float y = bladeLen * (k ? 1.0f : 0.25f);
            Vector3 raw = {m[4] * y + m[12], m[5] * y + m[13], m[6] * y + m[14]};
            blade[k] = {(raw.x - o.x) * s, (raw.y - o.y) * s, (raw.z - o.z) * s};
        }
    }
}

void Renderer::easeStance(CharacterAnimState& st, const std::string& want, float deltaTime) {
    float target = want.empty() || st.stance != want || !st.oneShot.empty() ? 0.0f : 1.0f;
    float step = deltaTime / kStanceBlendSeconds;
    st.stanceWeight = target > st.stanceWeight ? std::min(target, st.stanceWeight + step)
                                               : std::max(target, st.stanceWeight - step);
    if (st.stance != want && st.stanceWeight <= 0.0f) st.stance = want;
}

std::string Renderer::playerStanceName() const {
    if (gsArmed()) return {};
    switch (heldWeaponType()) {
        case WeaponType::ONE_HANDED: return "one_handed";
        case WeaponType::TWO_HANDED: return "two_handed";
        default: return {};
    }
}

bool Renderer::creatorGsDraw() const {
    if (!creatorMode_ || creatorHeld_ != WeaponType::TWO_HANDED) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("gs_draw") && skel->hasClip("mt_idle");
}

float Renderer::creatorGrabAt() const {
    if (creatorGsDraw()) {
        const SkeletalModel* skel = currentPlayerSkeletal();
        float grab = skel->clipEvent("gs_draw", "grab");
        float d = skel->clipDuration("gs_draw");
        if (grab > 0.0f && d > 0.0f) return grab / d;
    }
    return kDrawGrab;
}

WeaponType Renderer::heldWeaponType() const {
    if (creatorMode_) return creatorDraw_ >= creatorGrabAt() ? creatorHeld_ : WeaponType::NONE;
    auto weapon = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    return weapon ? weapon->getWeaponType() : WeaponType::NONE;
}

void Renderer::updateCreatorDraw(float deltaTime) {
    auto weapon = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    WeaponType kit = weapon ? weapon->getWeaponType() : WeaponType::NONE;
    // A different weapon is only taken up once the last one is put away.
    if (creatorHeld_ != kit && creatorDraw_ <= 0.0f) creatorHeld_ = kit;
    float target = creatorArmed_ && creatorHeld_ == kit && kit != WeaponType::NONE ? 1.0f : 0.0f;
    // The greatsword comes up and over the shoulder: a longer draw (the
    // game's own, gs_draw, where the body has it).
    float drawSeconds = creatorHeld_ == WeaponType::TWO_HANDED ? kDrawSeconds * 1.4f : kDrawSeconds;
    if (creatorGsDraw()) drawSeconds = currentPlayerSkeletal()->clipDuration("gs_draw");
    float step = deltaTime / drawSeconds;
    creatorDraw_ = target > creatorDraw_ ? std::min(target, creatorDraw_ + step) : std::max(target, creatorDraw_ - step);
    // Drawn, the arms settle from the draw's last pose into the style's guard.
    creatorGsHold_ = creatorDraw_ >= 1.0f ? std::min(1.0f, creatorGsHold_ + deltaTime / 0.5f)
                                          : std::max(0.0f, creatorGsHold_ - deltaTime / 0.25f);
}

void Renderer::addHands(PoseOverlay& pose, const SkeletalModel& skel, const HandPose* hands) {
    const HandRig& rig = skel.hands();
    if (rig.firstJoint < 0) return;
    const float d2r = 3.14159265f / 180.0f;
    for (int h = 0; h < 2; h++)
        for (int d = 0; d < HandRig::kDigits; d++)
            for (int k = 0; k < 2; k++) {
                int j = rig.joint[h][d][k];
                if (j >= (int) pose.weight.size()) continue;
                pose.rotation[j] = quatAxisAngle(rig.axis[h][d], hands[h].deg[d][k] * d2r);
                pose.weight[j] = 1.0f;
            }
}

void Renderer::updatePlayerHands(float deltaTime) {
    handClock_ += deltaTime;
    const std::string& action = playerAnim_.oneShot;
    const std::string& clip = action.empty() ? playerAnim_.clip : action;
    WeaponType held = heldWeaponType();
    // Unarmed: fists for punches - and in the creator once the Kit tab is up.
    bool fists = clip.rfind("fist", 0) == 0 || (creatorMode_ && creatorArmed_ && creatorHeld_ == WeaponType::NONE);
    bool bowShot = clip.rfind("bow", 0) == 0;
    // How loosely curled a free hand is: at rest, walking, running.
    float loose = clip == "run" || clip == "roll" || clip == "dodge" || clip == "hit" ? 1.0f
                : clip == "walk" ? 0.4f : action.empty() ? 0.0f : 0.6f;
    // The creator's draw: the drawing hand opens as it reaches, then closes on the weapon.
    float reachOpen = 0.0f, reachClose = 0.0f;
    if (creatorMode_ && creatorDraw_ > 0.0f && creatorDraw_ < kDrawGrab) {
        float p = creatorDraw_ / kDrawGrab;
        reachOpen = smoothStep(p / 0.6f);
        reachClose = smoothStep((p - 0.7f) / 0.3f);
    }
    int drawingHand = creatorHeld_ == WeaponType::RANGED ? 1 : 0;
    for (int h = 0; h < 2; h++) {
        float target[HandRig::kDigits][2];
        for (int d = 0; d < HandRig::kDigits; d++)
            for (int k = 0; k < 2; k++) target[d][k] = kHandRelaxed[d][k] + (kHandLoose[d][k] - kHandRelaxed[d][k]) * loose;
        auto mix = [&](const HandShape& s, float w) {
            for (int d = 0; d < HandRig::kDigits; d++)
                for (int k = 0; k < 2; k++) target[d][k] += (s[d][k] - target[d][k]) * w;
        };
        // How much of the drift a hand keeps: one holding something barely moves.
        float drift = 1.0f;
        if (fists) { mix(kHandFist, 1.0f); drift = 0.3f; }
        if (creatorGsDraw()) {
            // The creator's greatsword draw: the right hand takes the hilt at
            // the grab, the left joins it as the blade comes down to guard.
            float u = creatorDraw_;
            float on = h == 0 ? smoothStep((u - 0.27f) / 0.06f) : smoothStep((u - 0.68f) / 0.15f);
            mix(kHandGrip, on);
            drift -= 0.8f * on;
        } else if (gsArmed()) {
            // The greatsword: the right hand holds it unless it's on the back
            // (or falling); the left joins it except in the shoulder carry
            // and the draw's first half.
            float on = 1.0f;
            if (gsSheathed_ || gsDropped_) on = 0.0f;
            if (h == 1 && (clip == "gs_walk" || clip == "gs_run")) on = 0.0f;
            if (!gsSheath_.empty()) {
                float d = std::max(0.001f, currentPlayerSkeletal() ? currentPlayerSkeletal()->clipDuration(gsSheath_) : 1.3f);
                float u = gsSheathT_ / d;
                on = h == 0 ? (gsSheath_ == "gs_draw" ? smoothStep((u - 0.25f) / 0.1f) : 1.0f - smoothStep((u - 0.65f) / 0.1f))
                            : (gsSheath_ == "gs_draw" ? smoothStep((u - 0.68f) / 0.15f) : 1.0f - smoothStep((u - 0.1f) / 0.15f));
            }
            mix(kHandGrip, on);
            drift -= 0.8f * on;
        } else if (h == 0) {
            if (held == WeaponType::ONE_HANDED || held == WeaponType::TWO_HANDED) { mix(kHandGrip, 1.0f); drift = 0.2f; }
            else if (held == WeaponType::RANGED && bowShot) mix(kHandBowString, 1.0f);
        } else {
            if (held == WeaponType::RANGED) { mix(kHandGrip, 1.0f); drift = 0.2f; }
            else if (held == WeaponType::TWO_HANDED) {
                // On the grip while the guard is held: the stance, or in the
                // creator's draw the last of its three swings (the guard).
                float on = creatorMode_ ? std::clamp(smoothStep((creatorDraw_ - kDrawGrab) / (1.0f - kDrawGrab)) * 3.0f - 2.0f, 0.0f, 1.0f)
                         : clip.rfind("2h", 0) == 0 ? 1.0f : playerAnim_.stanceWeight;
                mix(kHandGrip, on);
                drift -= 0.8f * on;
            }
            if (isCastClip(clip)) mix(kHandOpen, 1.0f);
        }
        if (h == drawingHand && reachOpen > 0.0f) {
            mix(kHandOpen, reachOpen);
            mix(kHandGrip, reachClose);
        }
        // Slow, uneven drift: each digit on its own rhythm, the whole hand
        // breathing a little - so a resting hand is never quite still.
        float breath = 3.0f * sinf(handClock_ * 0.35f + h * 1.7f);
        float ease = 1.0f - expf(-deltaTime * 10.0f);
        for (int d = 0; d < HandRig::kDigits; d++) {
            float wave = 5.0f * sinf(handClock_ * (0.55f + 0.13f * d) + d * 2.1f + h * 0.9f);
            for (int k = 0; k < 2; k++) {
                float want = target[d][k] + drift * (wave * (k ? 1.2f : 0.8f) + breath);
                playerHands_[h].deg[d][k] += (want - playerHands_[h].deg[d][k]) * ease;
            }
        }
    }
}

void Renderer::buildPlayerPose(const SkeletalModel& skel) {
    size_t n = skel.jointCount();
    playerPose_.rotation.assign(n, Quaternion{});
    playerPose_.weight.assign(n, 0.0f);
    auto lay = [&](const PoseOverlay* p, float w) {
        if (!p || w <= 0.0f) return;
        for (size_t k = 0; k < n && k < p->weight.size(); k++)
            if (p->weight[k] > 0.0f) { playerPose_.rotation[k] = p->rotation[k]; playerPose_.weight[k] = p->weight[k] * w; }
    };
    if (creatorGsDraw()) {
        // The greatsword: the game's draw off the back (gs_draw) over the arms,
        // then the chosen style's guard (its idle's arms), as in play.
        float d = skel.clipDuration("gs_draw");
        float w = smoothStep(creatorDraw_ / 0.08f);
        std::string guard = gsClip("idle");
        if (!skel.hasClip(guard)) guard = "mt_idle";
        float gt = fmodf(handClock_, std::max(0.1f, skel.clipDuration(guard)));
        static const char* kArms[] = {"RightShoulder", "RightArm", "RightForeArm", "RightHand",
                                      "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand"};
        for (const char* name : kArms) {
            int j = skel.jointIndex(name);
            if (j < 0 || j >= (int) n || w <= 0.0f) continue;
            Quaternion r = skel.clipRotation("gs_draw", j, std::min(creatorDraw_, 0.999f) * d);
            if (creatorGsHold_ > 0.0f) r = quatNlerp(r, skel.clipRotation(guard, j, gt), smoothStep(creatorGsHold_));
            playerPose_.rotation[j] = r;
            playerPose_.weight[j] = w;
        }
    } else if (creatorMode_) {
        // The draw: the reach to where the weapon is carried eases in while
        // it's away; once the hand has it, the arm runs through the chain of
        // poses into the weapon's stance (or, with no stance, back into the
        // idle clip). Put away, the same in reverse.
        const PoseOverlay* chain[4] = {};
        int len = 0;
        auto add = [&](const char* name) { chain[len++] = name ? skel.stance(name) : nullptr; };
        switch (creatorHeld_) {
            case WeaponType::ONE_HANDED: add("reach_hip"); add("one_handed"); break;
            // Up out of the back and over the shoulder: straight from the
            // back to the guard would swing the blade through the head.
            case WeaponType::TWO_HANDED: add("reach_back"); add("draw_lift"); add("draw_over"); add("two_handed"); break;
            case WeaponType::RANGED: add("reach_back_l"); add(nullptr); break;
            default: break;
        }
        float p = creatorDraw_;
        if (len && p < kDrawGrab) {
            lay(chain[0], smoothStep(p / kDrawGrab));
        } else if (len) {
            float at = smoothStep((p - kDrawGrab) / (1.0f - kDrawGrab)) * (len - 1);
            int i = std::min((int) at, len - 2);
            float c = at - i;
            const PoseOverlay *x = chain[i], *y = chain[i + 1];
            for (size_t k = 0; k < n; k++) {
                bool inX = x && k < x->weight.size() && x->weight[k] > 0.0f;
                bool inY = y && k < y->weight.size() && y->weight[k] > 0.0f;
                if (inX && inY) { playerPose_.rotation[k] = quatNlerp(x->rotation[k], y->rotation[k], c); playerPose_.weight[k] = 1.0f; }
                else if (inX) { playerPose_.rotation[k] = x->rotation[k]; playerPose_.weight[k] = 1.0f - c; }
                else if (inY) { playerPose_.rotation[k] = y->rotation[k]; playerPose_.weight[k] = c; }
            }
        }
    } else if (!playerAnim_.stance.empty()) {
        lay(skel.stance(playerAnim_.stance), playerAnim_.stanceWeight);
    }
    if (!gsSheath_.empty() && skel.hasClip(gsSheath_)) {
        // The greatsword's draw or sheathe, over whatever the legs are doing:
        // its arms and shoulders, eased in and out.
        float d = skel.clipDuration(gsSheath_);
        float w = std::min({1.0f, gsSheathT_ / 0.15f, (d - gsSheathT_) / 0.15f});
        if (w > 0.0f) {
            static const char* kArms[] = {"RightShoulder", "RightArm", "RightForeArm", "RightHand",
                                          "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand"};
            for (const char* name : kArms) {
                int j = skel.jointIndex(name);
                if (j < 0 || j >= (int) n) continue;
                playerPose_.rotation[j] = skel.clipRotation(gsSheath_, j, gsSheathT_);
                playerPose_.weight[j] = w;
            }
        }
    }
    addHands(playerPose_, skel, playerHands_);
}

Model Renderer::skinFor(const SkeletalModel& skel, const CharacterAnimState& st, ClothSim* cloth, const ClothFrame* frame,
                       const PoseOverlay* pose) {
    auto start = std::chrono::steady_clock::now();
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = st.oneShot.empty() ? st.time : st.oneShotTime;
    float fadeWeight = st.fadeRemaining > 0.0f ? st.fadeRemaining / kAnimCrossfadeSeconds : 0.0f;
    const PoseOverlay* stance = pose ? pose : st.stance.empty() ? nullptr : skel.stance(st.stance);
    float stanceWeight = pose ? 1.0f : st.stanceWeight;
    Model skinned = [&]() {
        if (!cloth || !frame)
            return skel.buildSkinnedModel(clip, time, st.fadeClip, st.fadeTime, fadeWeight, stance, stanceWeight);
        skel.skinRaw(clip, time, st.fadeClip, st.fadeTime, fadeWeight, skinPositions_, skinNormals_, &skinJoints_,
                     &skinJointMatrices_, stance, stanceWeight);
        if (cloth->ready()) cloth->step(frameDeltaTime_, skinPositions_, skinNormals_, skinJoints_, *frame);
        return skel.assembleModel(skinPositions_, skinNormals_);
    }();
    frameStats_.skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    return skinned;
}

void Renderer::drawSkinned(const SkeletalModel& skel, const CharacterAnimState& st, const float* viewProj,
                           Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint,
                           std::vector<Vector3>* jointOrigins, std::vector<float>* jointMatrices,
                           uint32_t hideMask, const GpuSkinner::Recolor* recolor, const PoseOverlay* pose) {
    auto start = std::chrono::steady_clock::now();
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = st.oneShot.empty() ? st.time : st.oneShotTime;
    float fadeWeight = st.fadeRemaining > 0.0f ? st.fadeRemaining / kAnimCrossfadeSeconds : 0.0f;
    const PoseOverlay* stance = pose ? pose : st.stance.empty() ? nullptr : skel.stance(st.stance);
    skel.poseSkinMatrices(clip, time, st.fadeClip, st.fadeTime, fadeWeight, gpuBones_, jointOrigins, jointMatrices,
                          stance, pose ? 1.0f : st.stanceWeight);
    float modelMatrix[16], mvp[16], normalMat[9];
    Utility::buildModelMatrix(modelMatrix, pos, rot, scale);
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    normalMatrixOf(modelMatrix, normalMat);
    gpuSkinner_.setNormalMatrix(normalMat);   // gear and heads drawn next share it
    bool drawn = gpuSkinner_.draw(skel, gpuBones_, mvp, skel.normOrigin(), skel.normScale(), tint, 0.0f, hideMask, recolor);
    frameStats_.skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (!drawn) renderModel(skinFor(skel, st, nullptr, nullptr, pose), viewProj, pos, rot, scale, tint);
}

void Renderer::updateEnemyBrain(EnemyFighter& e, float deltaTime, bool& parryOpen) {
    EnemyBrain& brain = e.brain;
    float dx = playerPos_.x - e.pos.x, dz = playerPos_.z - e.pos.z;
    float dist = sqrtf(dx * dx + dz * dz);
    float toPlayerYaw = yawDegFromDirection(dx, dz);
    float reach = kOrcAttackStart * e.size;
    bool reacting = e.anim.oneShot == "hit";
    brain.disarmed = std::max(0.0f, brain.disarmed - deltaTime);
    if (reacting && brain.ai == EnemyAI::Attack) {
        // A hit interrupts the swing: no damage from it.
        brain.strikeDone = true;
        brain.ai = EnemyAI::Recover;
        brain.timer = 0.4f;
    }
    switch (brain.ai) {
        case EnemyAI::Idle:
            if (dist < kOrcNoticeRange) squadAlerted_ = true;
            if (!squadAlerted_) break;
            if (e.leader) {
                brain.ai = EnemyAI::Notice;
                triggerOneShot(e.anim, e.skel, "taunt");
            } else {
                brain.ai = EnemyAI::Recover;
                brain.timer = (rand() % 100) / 100.0f * kJoinFightMaxDelay;
            }
            break;
        case EnemyAI::Notice:
            e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * deltaTime);
            if (e.anim.oneShot.empty()) brain.ai = EnemyAI::Chase;
            break;
        case EnemyAI::Chase:
            if (reacting) break;
            e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * deltaTime);
            if (dist > reach) {
                float ux = dx / dist, uz = dz / dist;
                e.running = dist > 7.0f;
                float step = (e.running ? kOrcRunSpeed : kOrcWalkSpeed) * deltaTime;
                step = std::min(step, dist - reach * 0.9f);
                e.pos.x += ux * step;
                e.pos.z += uz * step;
                e.moving = true;
            } else if (swingGap_ <= 0.0f) {
                static const char* kSwings[] = {"attack", "attack2", "attack3"};
                const char* swing = kSwings[brain.attackVariant++ % 3];
                if (!e.skel || !e.skel->hasClip(swing)) swing = "attack";
                triggerOneShot(e.anim, e.skel, swing);
                brain.strikeDone = false;
                brain.ai = EnemyAI::Attack;
                swingGap_ = kSwingGap;
            }
            break;
        case EnemyAI::Attack: {
            // Small tracking turn during the wind-up only.
            float impact = (e.skel && !e.anim.oneShot.empty())
                    ? e.skel->clipDuration(e.anim.oneShot) * kOrcImpactFraction : 0.5f;
            if (e.anim.oneShotTime < impact * 0.7f)
                e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * 0.4f * deltaTime);
            parryOpen = parryOpen || (!brain.strikeDone && e.anim.oneShotTime >= impact - kParryWindow &&
                                      dist <= kOrcReach * e.size);
            if (!brain.strikeDone && e.anim.oneShotTime >= impact && parryPending_.exchange(false)) {
                // Parried: the blow is turned aside and the enemy staggers.
                brain.strikeDone = true;
                triggerOneShot(e.anim, e.skel, "hit");
                e.hitFlash = kHitFlashDuration;
                brain.ai = EnemyAI::Recover;
                brain.timer = kParryStagger;
                activeDamageTexts_.push_back({-2.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
                player_->addSkillExperience("Luck", 4.0f);
                aout << "COMBAT: Parried the swing - enemy staggered" << std::endl;
                playSfx(SFX_PARRY);
                player_->onOrderEvent(OrderSystem::ContractKind::PARRIES);
                addTrialScore(OrderSystem::kScoreParry);
                break;
            }
            if (!brain.strikeDone && e.anim.oneShotTime >= impact) {
                brain.strikeDone = true;
                float yawRad = e.yawDeg * (3.14159265f / 180.0f);
                float facing = dist > 0.001f ? (sinf(yawRad) * dx + cosf(yawRad) * dz) / dist : 1.0f;
                // Rolling or side-stepping through the swing avoids it.
                const SkeletalModel* pSkel = currentPlayerSkeletal();
                float evadeFor = playerAnim_.oneShot == "roll" ? 0.7f : isDodgeClip(playerAnim_.oneShot) ? 0.6f : 0.0f;
                bool evaded = evadeFor > 0.0f && pSkel &&
                              playerAnim_.oneShotTime < pSkel->clipDuration(playerAnim_.oneShot) * evadeFor;
                if (evaded && dist <= kOrcReach * e.size) {
                    activeDamageTexts_.push_back({-1.0f, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 0.9f, true, true});
                    aout << "COMBAT: Dodged the orc's swing" << std::endl;
                    playSfx(SFX_DODGE);
                    player_->onOrderEvent(OrderSystem::ContractKind::DODGES);
                    addTrialScore(OrderSystem::kScoreDodge);
                } else if (dist <= kOrcReach * e.size && facing >= kOrcReachCos) {
                    auto result = CombatSystem::calculateMonsterAttack(e.monster, *player_);
                    if (brain.disarmed > 0.0f) result.damage *= 0.5f;   // its weapon was torn aside
                    playSfx(result.damage > 0 ? SFX_HURT : SFX_BLOCK);
                    if (result.damage > 0) {
                        player_->takeDamage(result.damage);
                        playerHitTimer_ = kHitFlashDuration;
                        activeDamageTexts_.push_back({result.damage, {playerPos_.x, playerPos_.y + 2.2f, playerPos_.z}, 1.0f, true, true});
                        if (dist > 0.001f) {
                            playerVelocity_.x += dx / dist * 2.5f;
                            playerVelocity_.z += dz / dist * 2.5f;
                        }
                        float share = result.damage / std::max(1.0f, player_->getMaxHealth());
                        if (gsArmed() && !gsSheathed_) {
                            // The greatsword: a big hit cuts a move short unless
                            // it's in an armour window; the reaction's weight
                            // follows the blow's.
                            bool inMove = currentMove_ >= 0 && isGsSet(currentMoveset_);
                            if (inMove && share >= kGsInterruptShare && !gsArmor_) {
                                triggerOneShot(playerAnim_, currentPlayerSkeletal(), gsClip("hit_heavy"));
                                currentMove_ = -1; gsCycling_ = false; gsReset();
                                aout << "COMBAT: greatsword move interrupted" << std::endl;
                            } else if (!inMove && (playerAnim_.oneShot.empty() || isHitClip(playerAnim_.oneShot))) {
                                triggerOneShot(playerAnim_, currentPlayerSkeletal(),
                                               gsClip(share >= 0.18f ? "stagger" : share >= 0.08f ? "hit_heavy" : "hit_light"));
                            }
                        } else if (playerAnim_.oneShot.empty() || playerAnim_.oneShot == "hit")
                            triggerOneShot(playerAnim_, currentPlayerSkeletal(), "hit");
                        aout << "!!! MONSTER ATTACK! Dealt " << result.damage << " damage. Player HP: "
                             << player_->getHealthPercent() << "% !!!" << std::endl;
                    } else {
                        aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
                    }
                } else {
                    aout << "COMBAT: Orc swing missed (dist " << dist << ")" << std::endl;
                }
            }
            if (e.anim.oneShot.empty()) {
                brain.ai = EnemyAI::Recover;
                // Widely spread, so a crowd's swings don't come in volleys.
                brain.timer = kRecoverMin + (rand() % 100) / 100.0f * kRecoverSpread;
            }
            break;
        }
        case EnemyAI::Recover:
            e.yawDeg = turnToward(e.yawDeg, toPlayerYaw, kOrcTurnRateDegPerSec * deltaTime);
            brain.timer -= deltaTime;
            if (brain.timer <= 0.0f && !reacting) brain.ai = EnemyAI::Chase;
            break;
    }
}

void Renderer::updateEnemies(float deltaTime) {
    const SkeletalModel* eSkel = currentEnemySkeletal();
    bool fighting = state_ == GameState::COMBAT && currentMonster_ && player_ && !playerDying_;
    bool engagedActive = fighting && !isMonsterDying_;
    bool enemyMoving = false, enemyRunning = false;
    bool parryOpen = false;
    swingGap_ = std::max(0.0f, swingGap_ - deltaTime);

    if (engagedActive) {
        EnemyFighter e{*currentMonster_, enemyPos_, enemyYawDeg_, enemyAnim_, enemyBrain_, monsterHitTimer_, eSkel, engagedSize(), true};
        updateEnemyBrain(e, deltaTime, parryOpen);
        enemyMoving = e.moving;
        enemyRunning = e.running;
        enemyPos_.x += enemyKnock_.x * deltaTime;
        enemyPos_.z += enemyKnock_.z * deltaTime;
    }
    float knockDecay = expf(-9.0f * deltaTime);
    enemyKnock_ = {enemyKnock_.x * knockDecay, 0.0f, enemyKnock_.z * knockDecay};
    advanceAnimState(enemyAnim_, eSkel, enemyMoving, enemyRunning, deltaTime);

    // The rest of the wave fight at the same time.
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (auto& m : squadMonsters_) {
            m.hitFlash = std::max(0.0f, m.hitFlash - deltaTime);
            m.pos.x += m.knock.x * deltaTime;
            m.pos.z += m.knock.z * deltaTime;
            m.knock = {m.knock.x * knockDecay, 0.0f, m.knock.z * knockDecay};
            EnemyKind kind = kindFor(m.race, MonsterClass::FOOT_SOLDIER);
            if (m.falling()) {
                m.deathTimer -= deltaTime;
                if (m.deathTimer <= 0.0f) { m.deathTimer = 0.0f; m.monster.reset(); }
                advanceAnimState(m.anim, kind.skel, false, false, deltaTime);
                continue;
            }
            EnemyFighter e{*m.monster, m.pos, m.yawDeg, m.anim, m.brain, m.hitFlash, kind.skel, kind.size, false};
            if (fighting) updateEnemyBrain(e, deltaTime, parryOpen);
            advanceAnimState(m.anim, kind.skel, e.moving, e.running, deltaTime);
        }
        squadMonsters_.erase(std::remove_if(squadMonsters_.begin(), squadMonsters_.end(),
                             [](const SquadMonster& m) { return !m.monster; }), squadMonsters_.end());
    }
    parryWindowOpen_.store(parryOpen);
    if (state_ == GameState::COMBAT) resolveBodyCollisions();
    refreshTargetCard(deltaTime);
}

// A move's blow against this much defense.
float Renderer::playerBlowOn(float defense, int move) const {
    return EnemyCards::afterDefense(player_->getStrikePower() * movesOf(movesetInHand())[move].damageMul, defense);
}

// A hit from an enemy with this card, after the player's armour.
float Renderer::blowOnPlayer(float damage) const {
    return damage * (1.0f - player_->getArmorNegation()) * (1.0f - player_->getDamageReduction());
}

// The HUD's card for the locked target, built here on the render thread
// (the UI thread can't safely follow currentMonster_).
void Renderer::refreshTargetCard(float deltaTime) {
    targetCardTimer_ -= deltaTime;
    if (targetCardTimer_ > 0.0f) return;
    targetCardTimer_ = 0.15f;
    std::string card;
    if (state_ == GameState::COMBAT && player_ && currentMonster_ && !isMonsterDying_) {
        const Monster& m = *currentMonster_;
        char line[200];
        // Story enemies go by their own names; the rest by race and class.
        std::string who = m.getName().empty()
            ? EnemyCards::race(m.getRace()).name + " " + EnemyCards::className(m.getMonsterClass()) : m.getName();
        snprintf(line, sizeof line, "%s|%d|%d|%d|%d|%d|%d", who.c_str(), m.getLevel(),
                 (int) ceilf(100.0f * m.getHealth() / m.getMaxHealth()), (int) ceilf(m.getHealth()),
                 (int) roundf(playerBlowOn(m.getDefense(), 0)), (int) roundf(playerBlowOn(m.getDefense(), kHeavyMove)),
                 (int) roundf(blowOnPlayer(m.getDamage())));
        card = line;
    }
    std::lock_guard<std::mutex> lock(targetCardMutex_);
    targetCard_ = card;
}

std::string Renderer::targetCard() {
    std::lock_guard<std::mutex> lock(targetCardMutex_);
    return targetCard_;
}

// The Enemy Cards screen: one row per listed race at this class and level.
// name|blurb|health|damage|defense|xp|attacks with|hit|heavy|hits to kill|it hits|hits to fall|resists
jobjectArray Renderer::enemyCardRows(JNIEnv* env, int level, int enemyClass) {
    std::vector<std::string> rows;
    MonsterClass mc = (MonsterClass) std::clamp(enemyClass, 0, EnemyCards::kClassCount - 1);
    for (int r = 0; r < EnemyCards::kRaceCount && player_; r++) {
        const auto& race = EnemyCards::race((MonsterRace) r);
        if (!race.show) continue;
        auto card = EnemyCards::stats((MonsterRace) r, mc, level);
        float hit = playerBlowOn(card.defense, 0), heavy = playerBlowOn(card.defense, kHeavyMove), taken = blowOnPlayer(card.damage);
        std::string resists;
        for (int e = 0; e < (int) Element::NONE; e++) {
            float v = race.resist[e] + card.resistAll;
            if (fabsf(v) < 0.001f) continue;
            char one[40];
            snprintf(one, sizeof one, "%s%s %+d%%", resists.empty() ? "" : ", ", EnemyCards::elementName((Element) e), (int) roundf(-v * 100.0f));
            resists += one;
        }
        char nums[160];
        snprintf(nums, sizeof nums, "%d|%d|%d|%d|%s|%d|%d|%d|%d|%d", (int) card.health, (int) roundf(card.damage), (int) roundf(card.defense), (int) card.xp,
                 EnemyCards::elementName(race.attack), (int) roundf(hit), (int) roundf(heavy), (int) ceilf(card.health / std::max(hit, 1.0f)),
                 (int) roundf(taken), (int) ceilf(player_->getMaxHealth() / std::max(taken, 1.0f)));
        rows.push_back((race.boss ? race.name : race.name + " " + EnemyCards::className(mc)) + "|" + race.blurb + "|" + nums + "|" + resists);
    }
    jobjectArray out = env->NewObjectArray((jsize) rows.size(), env->FindClass("java/lang/String"), nullptr);
    for (size_t k = 0; k < rows.size(); k++) {
        jstring row = env->NewStringUTF(rows[k].c_str());
        env->SetObjectArrayElement(out, (jsize) k, row);
        env->DeleteLocalRef(row);
    }
    return out;
}

void Renderer::resolveBodyCollisions() {
    // Every body is a circle on the ground. The player is pushed out of
    // orcs (they are far heavier), orcs push each other apart evenly. A few
    // passes settle a crowd.
    std::vector<Vector3*> orcs;
    std::vector<float> radius;
    if (currentMonster_ && !isMonsterDying_) { orcs.push_back(&enemyPos_); radius.push_back(kOrcBodyRadius * engagedSize()); }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) {
        if (m.falling()) continue;
        orcs.push_back(&m.pos);
        radius.push_back(kOrcBodyRadius * kindFor(m.race, MonsterClass::FOOT_SOLDIER).size);
    }
    for (int pass = 0; pass < 3; pass++) {
        for (size_t k = 0; k < orcs.size(); k++) {
            Vector3* o = orcs[k];
            float dx = playerPos_.x - o->x, dz = playerPos_.z - o->z;
            float d = sqrtf(dx * dx + dz * dz), minD = kPlayerBodyRadius + radius[k];
            if (d >= minD) continue;
            if (d < 1e-4f) { dx = 0.0f; dz = 1.0f; d = 1.0f; }
            playerPos_.x = o->x + dx / d * minD;
            playerPos_.z = o->z + dz / d * minD;
        }
        for (size_t a = 0; a < orcs.size(); a++) {
            for (size_t b = a + 1; b < orcs.size(); b++) {
                float dx = orcs[b]->x - orcs[a]->x, dz = orcs[b]->z - orcs[a]->z;
                float d = sqrtf(dx * dx + dz * dz), minD = radius[a] + radius[b];
                if (d >= minD) continue;
                if (d < 1e-4f) { dx = 1.0f; dz = 0.0f; d = 1.0f; }
                float push = (minD - d) * 0.5f;
                orcs[a]->x -= dx / d * push; orcs[a]->z -= dz / d * push;
                orcs[b]->x += dx / d * push; orcs[b]->z += dz / d * push;
            }
        }
    }
    clampToMapBounds(playerPos_);
    for (Vector3* o : orcs) clampToMapBounds(*o);
    siloCollide(playerPos_, 0.4f);
    for (Vector3* o : orcs) siloCollide(*o, 0.6f);
    // Tree trunks and boulders are solid.
    props_.collide(playerPos_, 0.4f);
    for (Vector3* o : orcs) props_.collide(*o, 0.6f);
}

std::string Renderer::gearSetOf(const Item& item) {
    // Named sets first; otherwise each armour class wears its order's look.
    const std::string& n = item.getName();
    if (n.find("Vanguard") != std::string::npos) return "vanguard";
    if (n.find("Templar") != std::string::npos) return "templar";
    if (n.find("Sentinel") != std::string::npos) return "sentinel";
    if (n.find("Warden") != std::string::npos) return "warden";
    switch (item.getArmorClass()) {
        case ArmorClass::HEAVY: return "templar";
        case ArmorClass::LIGHT: return "sentinel";
        default:                return "warden";
    }
}

const Renderer::GearPiece* Renderer::wornPiece(Slot slot) const {
    if (!player_) return nullptr;
    // An empty slot - and every slot while the creator sets armour aside -
    // shows the underclothes (which have no cloak or helm).
    auto item = creatorMode_ && creatorBareBody_ ? nullptr : player_->getEquippedItem(slot);
    std::string set = item ? gearSetOf(*item) : "under";
    bool female = playerIsFemale();
    for (const auto& g : playerGear_) if (g.slot == slot && g.set == set && g.female == female) return &g;
    return nullptr;
}

uint32_t Renderer::wornGearMask() const {
    uint32_t mask = 0;
    for (const auto& g : playerGear_) if (wornPiece(g.slot) == &g) mask |= 1u << g.coverBit;
    return mask;
}

void Renderer::drawPlayerGear(const SkeletalModel& body, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale,
                              Vector4 tint, const ClothFrame& cloakFrame) {
    if (!player_ || playerGear_.empty()) return;
    auto start = std::chrono::steady_clock::now();
    float modelMatrix[16], mvp[16];
    Utility::buildModelMatrix(modelMatrix, pos, rot, scale);
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    for (const auto& g : playerGear_) {
        if (!g.model || wornPiece(g.slot) != &g) continue;
        if (g.cloth && g.cloth->ready()) {
            // Posed by the body, then the cloak sim swings it (CPU path).
            g.model->skinWith(gpuBones_, gearPositions_, gearNormals_);
            g.cloth->step(frameDeltaTime_, gearPositions_, gearNormals_, skinJoints_, cloakFrame);
            renderModel(g.model->assembleModel(gearPositions_, gearNormals_, body.normOrigin(), body.normScale()),
                        viewProj, pos, rot, scale, tint);
            continue;
        }
        // A glove has finger joints of its own, at its own knuckles.
        const std::vector<float>* bones = &gpuBones_;
        int fingers = body.hands().firstJoint;
        if (fingers >= 0 && g.model->jointCount() == body.jointCount()) {
            gearBones_ = gpuBones_;
            g.model->reposeFrom(fingers, skinJointMatrices_, &playerPose_, gearBones_);
            bones = &gearBones_;
        }
        if (!gpuSkinner_.draw(*g.model, *bones, mvp, body.normOrigin(), body.normScale(), tint)) {
            g.model->skinWith(*bones, gearPositions_, gearNormals_);
            renderModel(g.model->assembleModel(gearPositions_, gearNormals_, body.normOrigin(), body.normScale()),
                        viewProj, pos, rot, scale, tint);
        }
    }
    frameStats_.skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void Renderer::loadGear(AAssetManager* assetManager, const std::string& manifestPath, bool female) {
    size_t before = playerGear_.size();
    AAsset* asset = AAssetManager_open(assetManager, manifestPath.c_str(), AASSET_MODE_BUFFER);
    if (!asset) return;
    std::string text((const char*) AAsset_getBuffer(asset), AAsset_getLength(asset));
    AAsset_close(asset);
    auto doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded() || !doc.contains("pieces")) return;
    static const std::map<std::string, Slot> kSlotNames = {
        {"TORSO", Slot::TORSO}, {"FOREARM_L", Slot::FOREARM_L}, {"FOREARM_R", Slot::FOREARM_R},
        {"LEG_L", Slot::LEG_L}, {"FOOT_R", Slot::FOOT_R}, {"CLOAK", Slot::CLOAK}, {"HEAD", Slot::HEAD}};
    for (auto it = doc["pieces"].begin(); it != doc["pieces"].end(); ++it) {
        const auto& p = it.value();
        auto slot = kSlotNames.find(p.value("slot", std::string()));
        if (slot == kSlotNames.end()) continue;
        GearPiece g;
        g.name = it.key();
        g.set = doc.value("set", std::string("warden"));
        g.slot = slot->second;
        g.coverBit = p.value("coverBit", 0);
        g.female = female;
        g.file = p.value("file", std::string());
        g.model = SkeletalModel::load(assetManager, modelFile(assetManager, g.file), "", {});
        if (!g.model) continue;
        if (female && !g.model->hasOwnTexture()) {
            // Refitted pieces ship without images: they wear the male piece's.
            auto src = std::find_if(playerGear_.begin(), playerGear_.end(), [&](const GearPiece& m) {
                return !m.female && m.set == g.set && m.name == g.name; });
            if (src == playerGear_.end()) continue;
            g.model->shareTextures(*src->model);
        }
        g.lod = loadLod(assetManager, modelFile(assetManager, p.value("file", std::string())), *g.model);
        if (g.slot == Slot::CLOAK) {
            g.cloth = std::make_shared<ClothSim>();
            g.cloth->init(*g.model);
        }
        playerGear_.push_back(g);
    }
    aout << "Gear: " << playerGear_.size() - before << " pieces from " << manifestPath << std::endl;
}

namespace {
    // Flat ring in the XZ plane, inner..outer radius (unit outer = scale).
    Model buildRingModel(float inner, int segments, const std::shared_ptr<TextureAsset>& tex) {
        std::vector<Vertex> v;
        std::vector<Index> idx;
        for (int i = 0; i <= segments; i++) {
            float a = 6.2831853f * i / segments, c = cosf(a), s = sinf(a);
            v.emplace_back(Vector3{c * inner, 0, s * inner}, Vector2{0.5f, 0.5f}, Vector3{0, 1, 0});
            v.emplace_back(Vector3{c, 0, s}, Vector2{0.5f, 0.5f}, Vector3{0, 1, 0});
        }
        for (int i = 0; i < segments; i++) {
            Index a = i * 2, b = a + 1, c = a + 2, d = a + 3;
            idx.insert(idx.end(), {a, c, b, b, c, d});
        }
        return Model(std::move(v), std::move(idx), tex);
    }
    // Open cylinder, radius 1, from y=0 to y=1 (both windings so it's
    // visible from inside and out).
    Model buildColumnModel(int segments, const std::shared_ptr<TextureAsset>& tex) {
        std::vector<Vertex> v;
        std::vector<Index> idx;
        for (int i = 0; i <= segments; i++) {
            float a = 6.2831853f * i / segments, c = cosf(a), s = sinf(a);
            v.emplace_back(Vector3{c, 0, s}, Vector2{0.5f, 0.5f}, Vector3{c, 0, s});
            v.emplace_back(Vector3{c, 1, s}, Vector2{0.5f, 0.5f}, Vector3{c, 0, s});
        }
        for (int i = 0; i < segments; i++) {
            Index a = i * 2, b = a + 1, c = a + 2, d = a + 3;
            idx.insert(idx.end(), {a, b, c, b, d, c, a, c, b, b, c, d});
        }
        return Model(std::move(v), std::move(idx), tex);
    }
    // Low-poly UV sphere, radius 1.
    Model buildSphereModel(int rings, int segments, const std::shared_ptr<TextureAsset>& tex) {
        std::vector<Vertex> v;
        std::vector<Index> idx;
        for (int r = 0; r <= rings; r++) {
            float phi = 3.14159265f * r / rings;
            for (int i = 0; i <= segments; i++) {
                float a = 6.2831853f * i / segments;
                Vector3 p{sinf(phi) * cosf(a), cosf(phi), sinf(phi) * sinf(a)};
                v.emplace_back(p, Vector2{0.5f, 0.5f}, p);
            }
        }
        for (int r = 0; r < rings; r++) {
            for (int i = 0; i < segments; i++) {
                Index a = r * (segments + 1) + i, b = a + segments + 1;
                idx.insert(idx.end(), {a, b, (Index) (a + 1), (Index) (a + 1), b, (Index) (b + 1)});
            }
        }
        return Model(std::move(v), std::move(idx), tex);
    }
    float easeOut(float t) { t = std::max(0.0f, std::min(1.0f, t)); return 1.0f - (1.0f - t) * (1.0f - t); }
}

// A soft dark pool under everyone standing, so they sit on the ground. Drawn
// right after the terrain with no depth test: only the ground is there yet,
// and a flat disc on a slope would otherwise sink into it.
void Renderer::drawFootShadows(const float* viewProj) {
    if (!footShadow_) {
        constexpr int kSize = 64;
        std::vector<uint8_t> px(kSize * kSize * 4, 0);
        for (int y = 0; y < kSize; y++)
            for (int x = 0; x < kSize; x++) {
                float dx = (x + 0.5f) / kSize * 2.0f - 1.0f, dy = (y + 0.5f) / kSize * 2.0f - 1.0f;
                float fall = std::max(0.0f, 1.0f - (dx * dx + dy * dy));
                px[(y * kSize + x) * 4 + 3] = (uint8_t) (fall * fall * 255.0f);
            }
        std::vector<Vertex> v = {{Vector3{-1, 0, -1}, Vector2{0, 0}, Vector3{0, 1, 0}}, {Vector3{1, 0, -1}, Vector2{1, 0}, Vector3{0, 1, 0}},
                                 {Vector3{-1, 0, 1}, Vector2{0, 1}, Vector3{0, 1, 0}}, {Vector3{1, 0, 1}, Vector2{1, 1}, Vector3{0, 1, 0}}};
        footShadow_ = std::make_unique<Model>(std::move(v), std::vector<Index>{0, 2, 1, 1, 2, 3}, TextureAsset::createFromPixels(px, kSize, kSize));
    }
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    shader_->activate();
    shader_->setEmissive(1.0f);
    auto pool = [&](const Vector3& at, float radius, float strength) {
        float model[16], mvp[16];
        Utility::buildModelMatrix(model, {at.x, groundHeight(at.x, at.z), at.z}, {0, 0, 0}, {radius, 1.0f, radius});
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->setProjectionMatrix(mvp);
        shader_->setTintColor(1.0f, 1.0f, 1.0f, kFootShadowStrength * strength);
        shader_->drawModel(*footShadow_);
    };
    if (player_) pool(playerPos_, kFootShadowPlayer, 1.0f);
    if (!creatorMode_ && state_ == GameState::COMBAT) {
        if (currentMonster_) pool(enemyPos_, kFootShadowEnemy * engagedSize(), isMonsterDying_ ? std::clamp(monsterDeathTimer_, 0.0f, 1.0f) : 1.0f);
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& m : squadMonsters_) {
            if (!m.monster) continue;
            pool(m.pos, kFootShadowEnemy * kindFor(m.race, MonsterClass::FOOT_SOLDIER).size, m.falling() ? std::min(m.deathTimer, 1.0f) : 1.0f);
        }
    }
    if (!creatorMode_ && player_) {
        for (int i = 0; i < Camp::kNpcCount; i++) {
            const auto& n = Camp::kNpcs[i];
            if (!campNpcShown(n)) continue;
            Vector3 at = {Camp::x() + n.x, 0.0f, Camp::z() + n.z};
            float dx = playerPos_.x - at.x, dz = playerPos_.z - at.z;
            if (dx * dx + dz * dz < kCampDrawDistance * kCampDrawDistance) pool(at, kFootShadowPlayer, 1.0f);
        }
    }
    shader_->setEmissive(0.0f);
    shader_->setTintColor(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

// The engaged enemy's lock-on marker: a softly pulsing gold ring on the
// ground under it.
void Renderer::drawLockOnRing(const float* viewProj, float timeSeconds) {
    if (!effectRing_) {
        auto white = TextureAsset::createSolidColor(255, 255, 255);
        effectRing_ = std::make_unique<Model>(buildRingModel(0.82f, 48, white));
        effectColumn_ = std::make_unique<Model>(buildColumnModel(24, white));
        effectSphere_ = std::make_unique<Model>(buildSphereModel(8, 16, white));
    }
    float pulse = 1.0f + 0.06f * sinf(timeSeconds * 4.0f);
    float r = 0.6f * kOrcDrawScale * engagedSize() * pulse;
    // Its swing is about to land: the ring flashes - the parry cue.
    bool parryCue = parryWindowOpen_.load();
    if (parryCue) r *= 1.15f;
    float model[16], mvp[16];
    Utility::buildModelMatrix(model, {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z) + 0.03f, enemyPos_.z}, {0, 0, 0}, {r, 1.0f, r});
    Utility::multiplyMatrices(mvp, viewProj, model);
    glDepthMask(GL_FALSE);
    shader_->activate();
    shader_->setProjectionMatrix(mvp);
    if (parryCue) shader_->setTintColor(1.0f, 0.97f, 0.85f, 0.95f);
    else shader_->setTintColor(1.0f, 0.82f, 0.45f, 0.6f);
    shader_->setEmissive(1.0f);
    shader_->drawModel(*effectRing_);
    glDepthMask(GL_TRUE);
}

// Level-up: a bright flash at the chest, a column of light, and two blast
// rings racing out across the ground. Additive and unlit, so it reads as
// light rather than geometry; t is seconds since the level up.
void Renderer::drawLevelUpEffect(const float* viewProj, const Vector3& at, float t) {
    if (!effectRing_) {
        auto white = TextureAsset::createSolidColor(255, 255, 255);
        effectRing_ = std::make_unique<Model>(buildRingModel(0.82f, 48, white));
        effectColumn_ = std::make_unique<Model>(buildColumnModel(24, white));
        effectSphere_ = std::make_unique<Model>(buildSphereModel(8, 16, white));
    }
    // Normal alpha blending with near-white light: additive blending turned
    // the gold lime-green over the green ground. Depth writes off so the
    // layers don't hide each other.
    glDepthMask(GL_FALSE);
    auto draw = [&](const Model& m, Vector3 pos, Vector3 scale, Vector4 color) {
        float model[16], mvp[16];
        Utility::buildModelMatrix(model, pos, {0, 0, 0}, scale);
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->activate();
        shader_->setProjectionMatrix(mvp);
        shader_->setTintColor(color.r, color.g, color.b, color.a);
        shader_->setEmissive(1.0f);
        shader_->drawModel(m);
    };
    const Vector4 gold = {1.0f, 0.93f, 0.7f, 1.0f};   // warm white-gold

    // Flash: a bright core at the chest that swells and fades in 0.35s.
    if (t < 0.35f) {
        float k = t / 0.35f;
        float r = 0.4f + 1.2f * easeOut(k);
        draw(*effectSphere_, {at.x, at.y + 1.0f, at.z}, {r, r, r}, {gold.r, gold.g, gold.b, 0.9f * (1.0f - k)});
    }
    // Column: shoots up, then thins and fades.
    {
        float k = t / kLevelUpDuration;
        float height = 9.0f * easeOut(std::min(1.0f, t / 0.25f));
        float radius = 0.5f * (1.0f - 0.7f * k);
        float alpha = 0.55f * (1.0f - k);
        draw(*effectColumn_, at, {radius, height, radius}, {gold.r, gold.g, gold.b, alpha});
        draw(*effectColumn_, at, {radius * 0.45f, height, radius * 0.45f}, {1.0f, 1.0f, 0.9f, alpha});
    }
    // Blast wave: two rings racing outward, the second a beat later.
    for (int ring = 0; ring < 2; ring++) {
        float start = ring * 0.12f, life = 0.7f;
        float k = (t - start) / life;
        if (k < 0.0f || k > 1.0f) continue;
        float radius = levelUpWaveRadius(t - start);
        float alpha = (ring == 0 ? 0.85f : 0.55f) * (1.0f - k);
        draw(*effectRing_, {at.x, at.y + 0.04f, at.z}, {radius, 1.0f, radius}, {gold.r, gold.g, gold.b, alpha});
    }
    glDepthMask(GL_TRUE);
}

const Renderer::MeshCache* Renderer::cachedMesh(const Model& model) {
    size_t n = model.getVertexCount();
    if (n == 0 || model.getIndexCount() == 0) return nullptr;
    const Vertex* v = model.getVertexData();
    const Vertex& a = v[n / 3];
    const Vertex& b = v[n - 1];
    float probe[6] = {a.position.x, a.position.y, a.position.z, b.position.x, b.position.y, b.position.z};
    MeshCache& c = meshCache_[&model];
    bool same = c.vbo && c.data == (const void*) v && c.verts == n && c.indexCount == (GLsizei) model.getIndexCount() &&
                std::equal(probe, probe + 6, c.probe);
    if (!same) {
        if (!c.vbo) { glGenBuffers(1, &c.vbo); glGenBuffers(1, &c.ibo); }
        glBindBuffer(GL_ARRAY_BUFFER, c.vbo);
        glBufferData(GL_ARRAY_BUFFER, n * sizeof(Vertex), v, GL_STATIC_DRAW);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, c.ibo);
        glBufferData(GL_ELEMENT_ARRAY_BUFFER, model.getIndexCount() * sizeof(Index), model.getIndexData(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
        c.data = v; c.verts = n; c.indexCount = (GLsizei) model.getIndexCount();
        std::copy(probe, probe + 6, c.probe);
    }
    c.lastFrame = meshFrame_;
    return &c;
}

void Renderer::trimMeshCache() {
    ++meshFrame_;
    if (meshFrame_ % 60) return;
    for (auto it = meshCache_.begin(); it != meshCache_.end();) {
        if (meshFrame_ - it->second.lastFrame > 240) {
            glDeleteBuffers(1, &it->second.vbo);
            glDeleteBuffers(1, &it->second.ibo);
            it = meshCache_.erase(it);
        } else ++it;
    }
}

void Renderer::renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    float modelMatrix[16];
    Utility::buildModelMatrix(modelMatrix, pos, rot, scale);

    float mvp[16];
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);

    float normalMat[9];
    normalMatrixOf(modelMatrix, normalMat);
    const MeshCache* mc = drawPersistent_ ? cachedMesh(model) : nullptr;
    if (shadow_.recording()) {
        if (mc) shadow_.recordBuffers(mc->vbo, mc->ibo, mc->indexCount, modelMatrix);
        else shadow_.record(model, modelMatrix, false);
    }
    shader_->activate();
    Lighting::objectPoints(shader_->program(), true, pos.x, pos.y, pos.z);
    shader_->setProjectionMatrix(mvp);
    shader_->setNormalMatrix(normalMat);
    shader_->setTintColor(tint.r, tint.g, tint.b, tint.a);
    shader_->setEmissive(0.0f);
    if (mc) shader_->drawBuffers(mc->vbo, mc->ibo, mc->indexCount, model.getTexture().getTextureID());
    else shader_->drawModel(model);
    Lighting::objectPoints(shader_->program(), false);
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
    // Every 4th wave is a Lizard-Men warband (they have their own rig now).
    if (lizardSkeletalModel_ && currentWave_ % 4 == 0 && mc < MonsterClass::CAPTAIN) race = MonsterRace::LIZARD_MEN;
    if (currentStageIndex_ > 1) {
        if (currentZone_.env == EnvironmentType::SANDY_DESERT) race = MonsterRace::CAEL_HARAN;
        else if (currentZone_.env == EnvironmentType::FIERY_CITADEL) race = MonsterRace::DEMON;
        else if (currentStageIndex_ == 4) race = MonsterRace::FALLEN;
    }
    // The land decides who comes: on the tundra a Frost Troll leads the
    // orcs, in the swamp the whole warband is Bog Lizardmen.
    MonsterRace squadRace = race;
    if (currentStageIndex_ <= 1 && !inSubMap_) {
        Terrain::Biome here = Terrain::biome(playerPos_.x, playerPos_.z);
        if (here.tundra > 0.5f && trollSkeletalModel_) race = MonsterRace::FROST_TROLL;
        else if (here.swamp > 0.5f && bogLizardSkeletalModel_) race = squadRace = MonsterRace::BOG_LIZARD;
    }
    // Commander and General waves are led by one of the Fallen; its warband stays as it was.
    if (fallenSkeletalModel_ && mc >= MonsterClass::COMMANDER && !inSubMap_) race = MonsterRace::FALLEN;

    currentMonster_ = std::make_unique<Monster>(race, mc, currentWave_);
    currentMonsterRace_ = race;
    // The wave gathers a few strides ahead of wherever the player stands.
    enemyPos_ = {playerPos_.x, 0.0f, playerPos_.z - 7.0f};
    clampToMapBounds(enemyPos_);
    enemyPos_.y = groundHeight(enemyPos_.x, enemyPos_.z);
    enemyYawDeg_ = 0.0f;   // facing the player (+Z)
    enemyBrain_ = EnemyBrain{};
    squadAlerted_ = false;
    swingGap_ = 0.0f;

    // 4 concurrent rigged orcs per wave: currentMonster_ above is always the
    // locked target; the other 3 are squadMonsters_ (fully rigged/animated,
    // fighting at the same time as currentMonster_ - see updateEnemies()) and
    // get promoted into currentMonster_ one at a time as each kill clears
    // (see the isMonsterDying_ handling in render()). Sub-map
    // guardian fights stay a single one-off encounter.
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        squadMonsters_.clear();
        if (!inSubMap_) {
            static constexpr Vector3 kSquadOffsets[] = {{-2.5f, 0, -0.5f}, {2.5f, 0, 0.5f}, {0.0f, 0, -1.5f}};
            for (Vector3 off : kSquadOffsets) {
                Vector3 pos = {enemyPos_.x + off.x, 0.0f, enemyPos_.z + off.z};
                clampToMapBounds(pos);
                pos.y = groundHeight(pos.x, pos.z);
                SquadMonster member{std::make_unique<Monster>(squadRace, MonsterClass::FOOT_SOLDIER, currentWave_), squadRace, pos};
                member.anim.time = (float)(rand() % 100) / 100.0f * 1.5f; // stagger idle phase so they don't move in lockstep
                squadMonsters_.push_back(std::move(member));
            }
        }
    }

    static const char* kRaceNames[] = {"Beast-Men", "Cael-Haran", "Ironblood", "Demon", "Fallen", "Angelic", "Human", "Lizard-Men", "Orc", "Frost Troll", "Bog Lizardman", "Bouda", "Kobold", "Werewolf"};
    static const char* kClassNames[] = {"Foot Soldier", "Elite", "Captain", "Commander", "General"};
    aout << "--- WAVE " << currentWave_ << ": " << kClassNames[(int)mc] << " " << kRaceNames[(int)race]
         << " appeared! (HP: " << currentMonster_->getHealth() << ", XP: " << currentMonster_->getXPReward()
         << ", +" << squadMonsters_.size() << " squad) ---" << std::endl;
}


void Renderer::spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic, const std::string& specialEffect, Element element, const std::string& skillName, bool isHeavy, int tier) {
    activeProjectiles_.push_back({start, target, 20.0f, damage, true, isMagic, element, specialEffect, skillName, isHeavy, tier});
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
    playSfx(isHeavy ? SFX_HIT_HEAVY : SFX_HIT);
    triggerOneShot(enemyAnim_, currentEnemySkeletal(), "hit");

    // Add "Damage Text" proxy (a small cube that floats up)
    activeDamageTexts_.push_back({damage, {enemyPos_.x, enemyPos_.y + 2.5f, enemyPos_.z}, 1.0f, true});

    if (!specialEffect.empty()) aout << "COMBAT: " << specialEffect << std::endl;
    aout << "COMBAT: HIT! Damage: " << damage << " Monster HP: " << currentMonster_->getHealth() << std::endl;

    if (player_ && !skillName.empty()) player_->addCombatSkillExperience(skillName, 5.0f, isHeavy);

    if (currentMonster_->isDead()) {
        aout << "--- MONSTER DEFEATED! ---" << std::endl;
        playSfx(SFX_ENEMY_DIE);
        isMonsterDying_ = true;
        monsterDeathTimer_ = 1.0f;
        // Rigged enemies fall with their death clip and are removed when it ends.
        if (const SkeletalModel* eSkel = currentEnemySkeletal(); eSkel && eSkel->hasClip("death")) {
            triggerOneShot(enemyAnim_, eSkel, "death");
            monsterDeathTimer_ = std::max(1.0f, eSkel->clipDuration("death") + 0.4f);
        }

        grantKillRewards(*currentMonster_, enemyPos_, skillName, isHeavy);
    }
}

void Renderer::grantKillRewards(const Monster& monster, const Vector3& pos, const std::string& skillName, bool isHeavy) {
    if (!player_) return;

    if (!skillName.empty()) player_->addCombatSkillExperience(skillName, 10.0f, isHeavy);

    // Spawn Dust Particles - grounded at the monster's actual death spot
    // rather than a flat y, so they don't pop out of thin air above/below
    // the visible (undulating) forest terrain.
    float deathGroundY = groundHeight(pos.x, pos.z);
    for (int i = 0; i < 30; ++i) {
        Vector3 vel = { (float)(rand()%100-50)/20.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/20.0f };
        activeDust_.push_back({ {pos.x, deathGroundY + 1, pos.z}, vel, 1.0f });
    }

    auto drops = LootSystem::generateLoot(monster, player_->getLuckLevel(), player_->getAppraisalLevel());
    player_->addLoot(drops);
    player_->incrementKills();
    story_.onKill((int) monster.getRace(), monster.getName());
    // The Horde's kinds count as Beast Men too ("Ambush the tribute guards").
    MonsterRace r = monster.getRace();
    if (r == MonsterRace::KOBOLD || r == MonsterRace::WEREWOLF || r == MonsterRace::BOUDA)
        story_.onKill((int) MonsterRace::BEAST_MEN, "");
    aout << "[KILLS: " << player_->getMonsterKills() << "]" << std::endl;
    int killClass = (int) monster.getMonsterClass();
    if (monster.getMonsterClass() >= MonsterClass::CAPTAIN) player_->onOrderEvent(OrderSystem::ContractKind::SLAY_LEADERS);
    addTrialScore(OrderSystem::kScorePerKillRank * (killClass + 1));

    int levelBeforeXP = player_->getLevel();
    float xpReward = monster.getXPReward();
    player_->addOverallExperience(xpReward);
    aout << "XP GAINED: " << xpReward << " (" << player_->getExperience() << "/" << player_->getXPToNextLevel()
         << " to Level " << (player_->getLevel() + 1) << ")" << std::endl;
    if (player_->getLevel() > levelBeforeXP) {
        aout << "!!! LEVEL UP! Now Level " << player_->getLevel() << " - " << player_->getSkillPoints()
             << " skill points available !!!" << std::endl;
    }

    aout << "LOOT DROPPED: " << drops.gold << " Gold, " << drops.stoneCount << " Mana Stones." << std::endl;

    // Spawn Loot Particles
    for (int i = 0; i < 10; ++i) {
        Vector3 vel = { (float)(rand()%100-50)/30.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/30.0f };
        activeLootParticles_.push_back({ {pos.x, deathGroundY + 0.5f, pos.z}, vel, 2.0f, (i < 5) });
    }
}

void Renderer::handleNPCTalk(int npcIndex) {
    if (!player_) return;
    if (npcIndex >= 0 && npcIndex < currentZone_.settlementNPCs.size()) {
        const auto& npc = currentZone_.settlementNPCs[npcIndex];
        if (npc.role == NPC::Role::QUEST_GIVER) {
            for (const auto& beat : player_->getQuestManager().talk(npc.name).beats)
                aout << "NPC DIALOGUE (" << npc.name << "): " << beat.line << std::endl;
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

// Called from the UI thread on every joystick touch event - just records
// the stick vector. Movement itself happens per frame in
// updatePlayerMovement(), so speed no longer depends on how often the
// touchscreen reports events, and holding the stick still keeps moving.
void Renderer::handleMove(float dx, float dy) {
    float len = sqrtf(dx * dx + dy * dy);
    if (len > 1.0f) { dx /= len; dy /= len; } // circular, so diagonals aren't faster
    moveInputX_.store(dx);
    moveInputY_.store(dy);
}

void Renderer::updatePlayerMovement(float deltaTime) {
    const SkeletalModel* skel = currentPlayerSkeletal();
    // Authored clip speeds -> world units/s for the rig as actually drawn.
    float worldPerModelUnit = skel ? skel->normScale() * playerBodyScale() : 1.1f;
    float walkSpeed = kWardenWalkSpeedModel * worldPerModelUnit;
    float runSpeed = kWardenRunSpeedModel * worldPerModelUnit;
    if (playerDying_) {
        // Hold the last frame of the fall instead of standing back up.
        if (skel && isDeathClip(playerAnim_.oneShot)) {
            // The greatsword leaves the hands partway through the fall.
            float drop = skel->clipEvent(playerAnim_.oneShot, "sword_drop");
            if (drop >= 0.0f && !gsDropped_ && playerAnim_.oneShotTime >= drop) {
                gsDropped_ = true;
                gsDropT_ = 0.0f;
                std::copy(gsGripM_, gsGripM_ + 16, gsDropM_);
            }
            if (gsDropped_) gsDropT_ += deltaTime;
            if (playerAnim_.oneShotTime + deltaTime >= skel->clipDuration(playerAnim_.oneShot) - 0.05f) return;
        }
        advanceAnimState(playerAnim_, skel, false, false, deltaTime);
        return;
    }

    bool canMove = player_ && (state_ == GameState::BASE || state_ == GameState::COMBAT);

    // Stick -> unit direction + 0..1 throw (rescaled past the deadzone).
    float sx = moveInputX_.load(), sy = moveInputY_.load();
    float stickLen = sqrtf(sx * sx + sy * sy);
    Vector3 stickDir = {0, 0, 0};
    float stick = 0.0f;
    if (canMove && stickLen > kStickDeadzone) {
        // Screen-relative: rotate by the camera's yaw so "up" is always away from the camera.
        float c = cosf(camYawRad_), s = sinf(camYawRad_);
        float ux = sx / stickLen, uz = sy / stickLen;
        stickDir = {ux * c + uz * s, 0, -ux * s + uz * c};
        stick = std::min(1.0f, (stickLen - kStickDeadzone) / (1.0f - kStickDeadzone));
    }

    // Button presses queued by the UI thread (consumed every frame so a
    // press during another action is dropped rather than buffered).
    bool wantDodge = dodgeRequested_.exchange(false);
    if (switchTargetRequested_.exchange(false)) cycleTarget();
    bool wantRoll = rollRequested_.exchange(false);
    bool wantAttack = attackAnimRequested_.exchange(false);
    bool wantParry = parryAnimRequested_.exchange(false);

    // What the current one-shot allows: roll/attack own the player's
    // movement until they finish (their root motion moves the player), the
    // dodge holds still until kDodgeCancelableAt, and hit/parry reactions
    // give way as soon as the stick moves.
    const std::string& action = playerAnim_.oneShot;
    float actionDuration = (skel && !action.empty()) ? std::max(0.001f, skel->clipDuration(action)) : 1.0f;
    bool dodgeLocked = isDodgeClip(action) && playerAnim_.oneShotTime / actionDuration < kDodgeCancelableAt;
    bool dashing = dodgeTimer_ > 0.0f || rollTimer_ > 0.0f; // fallback bursts when a rig lacks the clip
    bool attacking = isAttackClip(action);
    bool casting = isCastClip(action);
    bool busy = action == "roll" || attacking || casting || dodgeLocked || dashing ||
                action == "zw_grip_switch" || action == "zw_grip_return";

    float yawRad = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 facing = {sinf(yawRad), 0, cosf(yawRad)};
    auto startRootMotionAction = [&](const char* clipName) {
        triggerOneShot(playerAnim_, skel, clipName);
        rootMotionPrev_ = {0, 0, 0};
        rootMotionYawDeg_ = playerYawDeg_;
        playerVelocity_ = {0, 0, 0};
    };

    if (canMove && !busy && (wantRoll || wantDodge)) {
        // consumeStamina() is what makes stamina an actual dodge/roll gate
        // (and feeds Athleticism's stamina-depletion XP).
        if (player_->consumeStamina(wantRoll ? kRollStaminaCost : kDodgeStaminaCost)) {
            if (wantRoll) {
                Vector3 dir = (stick > 0.0f) ? stickDir : facing;
                playerYawDeg_ = yawDegFromDirection(dir.x, dir.z);
                if (skel && skel->hasRootMotion("roll")) {
                    startRootMotionAction("roll");
                } else {
                    dashDir_ = dir;
                    dashSpeed_ = kRollSpeed;
                    rollTimer_ = kRollDuration;
                }
                aout << "INPUT: Executing Roll!" << std::endl;
                playSfx(SFX_DODGE);
            } else {
                // The dodge clip is an in-place evasive lean, so the player
                // holds position for it rather than sliding.
                std::string side = gsArmed() && !gsSheathed_ ? gsClip("dodge") : "dodge";
                if (skel && skel->hasClip(side)) {
                    if (gsCycling_) { gsCycling_ = false; currentMove_ = -1; gsReset(); }
                    triggerOneShot(playerAnim_, skel, side);
                    playerVelocity_ = {0, 0, 0};
                } else {
                    dashDir_ = (stick > 0.0f) ? stickDir : Vector3{-facing.x, 0, -facing.z};
                    dashSpeed_ = kDodgeSpeed;
                    dodgeTimer_ = kDodgeDuration;
                }
                player_->addSkillExperience("Luck", 1.0f);
                aout << "INPUT: Executing Dodge!" << std::endl;
                playSfx(SFX_DODGE);
            }
        } else {
            aout << "INPUT: Not enough stamina to " << (wantRoll ? "roll" : "dodge") << "!" << std::endl;
        }
    } else if (canMove && wantAttack && skel && (!busy || attacking) && !(gsArmed() && gsPressCycled_)) {
        bool heavy = attackHeavyRequested_.load();
        int set = movesetInHand();
        if (isGsSet(set)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }   // a swing pulls it straight off the back
            if (set == MONTANTE_SET) heavy = false;   // the montante's hold is the cycle, not a heavy
        }
        int len = comboLengthOf(set);
        if (!attacking) {
            bool continueCombo = !heavy && comboGraceTimer_ > 0.0f && lastMove_ >= 0 && lastMove_ < len - 1;
            startMove(heavy ? kHeavyMove : (continueCombo ? lastMove_ + 1 : 0), skel);
        } else if (heavy && isGsSet(currentMoveset_) && currentMoveset_ != MONTANTE_SET) {
            // A grip or guard change out of a swing: now if it's finished, else when it is.
            if (gsCancel_) startMove(kHeavyMove, skel); else gsHeavyQueued_ = true;
        } else if (!heavy && currentMove_ >= 0 && currentMove_ < comboLengthOf(currentMoveset_) - 1) {
            comboQueued_ = true;   // chained when this hit reaches its chainAt
        }
    } else if (canMove && wantParry && skel && (!busy || attacking)) {
        // A parry cuts a swing short. The spadone answers it at once.
        if (gsArmed() && gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
        if (gsArmed() && gsStyle() == GsStyle::SPADONE) {
            gsCycling_ = false;
            startMove(kExtraMove, skel);
        } else {
            std::string clip = gsArmed() ? gsClip("parry") : "parry";
            gsCycling_ = false;
            triggerOneShot(playerAnim_, skel, clip);
            currentMove_ = -1;
            gsReset();
        }
        comboQueued_ = false;
    }
    // The release that ended a cycle isn't a tap.
    if (wantAttack && gsPressCycled_ && !attackHeld_.load()) gsPressCycled_ = false;

    // Off-hand cast: start a queued one when free (or chain it once the
    // current cast has released its spell).
    {
        bool haveCast;
        { std::lock_guard<std::mutex> lock(castMutex_); haveCast = !castQueue_.empty(); }
        const CastStep& now = kCastCombo[castStep_];
        bool chainCast = casting && castReleased_ && now.chainAt >= 0.0f && playerAnim_.oneShotTime >= now.chainAt;
        if (haveCast && canMove && skel && skel->hasClip("cast") && (!busy || chainCast)) {
            { std::lock_guard<std::mutex> lock(castMutex_); activeCast_ = castQueue_.front(); castQueue_.erase(castQueue_.begin()); }
            int step = chainCast ? castStep_ + 1 : 0;
            if (step >= kCastComboLength || !skel->hasClip(kCastCombo[step].clip)) step = 0;
            castStep_ = step;
            lockOnNearest();   // face the target before the spell leaves the hand
            triggerOneShot(playerAnim_, skel, kCastCombo[step].clip);
            playSfx(SFX_SPELL);
            playerAnim_.oneShotRate = kCastCombo[step].rate;
            activeCast_.damage *= kCastCombo[step].damageScale;
            aout << "COMBAT: Spell combo cast " << (step + 1) << " (" << kCastCombo[step].clip << ")" << std::endl;
            castReleased_ = false;
            playerVelocity_ = {0, 0, 0};
        }
    }
    if (isCastClip(playerAnim_.oneShot)) {
        const CastStep& cast = kCastCombo[castStep_];
        if (!castReleased_ && offhandValid_.load())
            spellFx_.castGlow(activeCast_.element, activeCast_.tier, {offhandX_.load(), offhandY_.load(), offhandZ_.load()}, playerPos_, deltaTime);
        if (!castReleased_ && playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate >= cast.release) {
            castReleased_ = true;
            Vector3 castFrom = offhandValid_.load()
                    ? Vector3{offhandX_.load(), offhandY_.load(), offhandZ_.load()} : playerPos_;
            spawnProjectile(castFrom, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, activeCast_.damage, true, activeCast_.effect, activeCast_.element, activeCast_.skill, false, activeCast_.tier);
        }
        if (stick > 0.0f && castReleased_ && playerAnim_.oneShotTime >= cast.cancelAt) {
            beginCrossfade(playerAnim_);
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
        }
    }

    if (currentMove_ >= 0 && isAttackClip(playerAnim_.oneShot) && skel && !skel->clipEvents(playerAnim_.oneShot).empty()) {
        // A greatsword move: its own events say when it hits and when it can
        // chain or be cancelled.
        const std::string clip = playerAnim_.oneShot;
        float t0 = playerAnim_.oneShotTime, t1 = t0 + deltaTime * playerAnim_.oneShotRate;
        float dur = skel->clipDuration(clip);
        gsEvents(skel, clip, t0, std::min(t1, dur));
        if (gsCycling_ && t1 >= dur - 1e-4f) {
            // The figure-eight goes round again while the button is held (and
            // the stamina lasts), stepping in or back with the stick.
            if (attackHeld_.load() && player_->consumeStamina(kCycleStaminaPerPass)) {
                float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
                float along = stick > 0.0f ? (stickDir.x * sinf(yaw) + stickDir.z * cosf(yaw)) * stick : 0.0f;
                const char* next = along > 0.4f ? "mt_cycle_advance" : along < -0.4f ? "mt_cycle_retreat" : "mt_cycle";
                if (!skel->hasClip(next)) next = "mt_cycle";
                if (clip != next) { beginCrossfade(playerAnim_); playerAnim_.oneShot = next; }
                playerAnim_.oneShotTime = t0 - dur;   // advanceAnimState() adds this frame's step
                rootMotionPrev_ = {0, 0, 0};
                lockOnNearest();
                strikeHits_.clear();
                gsEvents(skel, next, 0.0f, std::max(0.0f, t1 - dur));
            } else {
                gsCycling_ = false;
                startMove(kHeavyMove, skel);   // out of breath or let go: the spin clears the ground
            }
        } else if (gsHeavyQueued_ && gsCancel_ && currentMove_ < kHeavyMove) {
            startMove(kHeavyMove, skel);
        } else if (comboQueued_ && strikeDone_ && gsCancel_ && currentMove_ < comboLengthOf(currentMoveset_) - 1) {
            startMove(currentMove_ + 1, skel);
        } else if (stick > 0.0f && gsCancel_ && !gsCycling_) {
            beginCrossfade(playerAnim_);   // the swing is done - let the player move off
            std::string guard = skel->clipGuard(clip);
            if (!guard.empty()) gsIron_ = guard == "iron";
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            currentMove_ = -1;
            gsReset();
        }
    } else if (currentMove_ >= 0 && isAttackClip(playerAnim_.oneShot)) {
        const AttackMove& move = movesOf(currentMoveset_)[currentMove_];
        float nextTime = playerAnim_.oneShotTime + deltaTime * move.rate;
        if (!strikeDone_ && nextTime >= move.impact && move.damageMul > 0.0f) {   // (a guard change strikes nothing)
            if (currentMoveset_ == BOW_SET) looseArrow(); else performMeleeStrike();
            strikeDone_ = true;
        }
        if (comboQueued_ && strikeDone_ && move.chainAt >= 0.0f && playerAnim_.oneShotTime >= move.chainAt) {
            startMove(currentMove_ + 1, skel);
        } else if (stick > 0.0f && playerAnim_.oneShotTime >= move.cancelAt) {
            beginCrossfade(playerAnim_); // swing is done - let the player move off
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            currentMove_ = -1;
        }
    } else {
        if (currentMove_ >= 0) {   // clip just finished (or was interrupted)
            lastMove_ = currentMove_;
            comboGraceTimer_ = kComboGrace;
            gsReset();
            gsCycling_ = false;
        }
        currentMove_ = -1;
        comboQueued_ = false;
        comboGraceTimer_ = std::max(0.0f, comboGraceTimer_ - deltaTime);
    }

    const std::string& current = playerAnim_.oneShot;
    dashing = dodgeTimer_ > 0.0f || rollTimer_ > 0.0f;
    if (skel && !current.empty() && skel->hasRootMotion(current)) {
        // Root-motion action: move by exactly the clip's own travel this
        // frame, turned to the facing the action started with - the feet
        // and the body's path stay in sync by construction.
        float nextTime = std::min(playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate, skel->clipDuration(current));
        Vector3 motion = skel->rootMotion(current, nextTime);
        float dx = motion.x - rootMotionPrev_.x, dz = motion.z - rootMotionPrev_.z;
        rootMotionPrev_ = motion;
        // Swings: the sideways lurch in the clip steadies with mastery
        // (forward steps stay - they carry the blow).
        if (currentMove_ >= 0) dx *= 1.0f - kSwingSteadyAtMastery * swingMastery_;
        float actionYaw = rootMotionYawDeg_ * (3.14159265f / 180.0f);
        float c = cosf(actionYaw), s = sinf(actionYaw);
        // Same yaw rotation Utility::buildModelMatrix() applies to the mesh.
        playerPos_.x += (c * dx + s * dz) * worldPerModelUnit;
        playerPos_.z += (-s * dx + c * dz) * worldPerModelUnit;
        playerVelocity_ = {0, 0, 0};
    } else if (dashing) {
        // Fixed-speed burst (only for rigs without a roll/dodge clip).
        playerVelocity_ = {dashDir_.x * dashSpeed_, 0, dashDir_.z * dashSpeed_};
        dodgeTimer_ = std::max(0.0f, dodgeTimer_ - deltaTime);
        rollTimer_ = std::max(0.0f, rollTimer_ - deltaTime);
        if (dodgeTimer_ <= 0.0f && rollTimer_ <= 0.0f) {
            float exitSpeed = std::min(dashSpeed_, runSpeed);
            playerVelocity_ = {dashDir_.x * exitSpeed, 0, dashDir_.z * exitSpeed};
        }
    } else {
        bool holdStill = isDodgeClip(current) && playerAnim_.oneShotTime /
                std::max(0.001f, skel ? skel->clipDuration(current) : 1.0f) < kDodgeCancelableAt;
        if (stick > 0.0f && !holdStill && (isHitClip(current) || isParryClip(current) || isDodgeClip(current) ||
                                           current == "sp_guard_change" || current == "sp_guard_change_back")) {
            // Moving cuts a reaction short (crossfading into locomotion).
            beginCrossfade(playerAnim_);
            playerAnim_.oneShot.clear();
            playerAnim_.oneShotTime = 0.0f;
        }

        float targetSpeed = 0.0f;
        if (stick > 0.0f && !holdStill) {
            if (stick < kWalkRunSplit) {
                float t = stick / kWalkRunSplit;
                targetSpeed = walkSpeed * (0.4f + (1.15f - 0.4f) * t);
            } else {
                float t = (stick - kWalkRunSplit) / (1.0f - kWalkRunSplit);
                targetSpeed = runSpeed * (0.8f + (1.0f - 0.8f) * t);
            }
        }
        Vector3 targetVel = {stickDir.x * targetSpeed, 0, stickDir.z * targetSpeed};
        float currentSpeed = sqrtf(playerVelocity_.x * playerVelocity_.x + playerVelocity_.z * playerVelocity_.z);
        float rate = (targetSpeed > currentSpeed) ? kMoveAcceleration : kMoveDeceleration;
        float diffX = targetVel.x - playerVelocity_.x, diffZ = targetVel.z - playerVelocity_.z;
        float diffLen = sqrtf(diffX * diffX + diffZ * diffZ);
        float maxStep = rate * deltaTime;
        if (diffLen <= maxStep) {
            playerVelocity_ = targetVel;
        } else {
            playerVelocity_.x += diffX / diffLen * maxStep;
            playerVelocity_.z += diffZ / diffLen * maxStep;
        }

        // Turn toward the stick (not the velocity) so facing responds as
        // soon as the thumb moves, at a capped rate so it reads as a turn.
        if (stick > 0.0f && !holdStill) {
            float targetYaw = yawDegFromDirection(stickDir.x, stickDir.z);
            float delta = std::fmod(targetYaw - playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
            float maxTurn = kTurnRateDegPerSec * deltaTime;
            playerYawDeg_ += std::max(-maxTurn, std::min(delta, maxTurn));
            playerYawDeg_ = std::fmod(playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
        }
    }

    playerPos_.x += playerVelocity_.x * deltaTime;
    playerPos_.z += playerVelocity_.z * deltaTime;
    Vector3 unclamped = playerPos_;
    clampToMapBounds(playerPos_);
    if (playerPos_.x != unclamped.x) playerVelocity_.x = 0.0f; // stop pushing into the world edge
    if (playerPos_.z != unclamped.z) playerVelocity_.z = 0.0f;

    // Locomotion clip + playback rate from actual ground speed: the walk/run
    // switch sits halfway between the walk zone's top speed and the run
    // zone's bottom, and the rate stretches each clip to the current speed
    // so planted feet stay planted.
    float speed = sqrtf(playerVelocity_.x * playerVelocity_.x + playerVelocity_.z * playerVelocity_.z);
    float gaitSwitchSpeed = (walkSpeed * 1.15f + runSpeed * 0.8f) * 0.5f;
    bool moving = speed > 0.1f;
    bool running = speed > gaitSwitchSpeed;
    float playbackRate = running ? speed / runSpeed : speed / walkSpeed;
    playbackRate = std::max(0.5f, std::min(playbackRate, 1.6f));
    updateGreatsword(skel, deltaTime, stick, stickDir, canMove);
    bool gsOut = gsArmed() && !gsSheathed_;
    playerAnim_.idleClip = gsOut ? gsClip("idle") : "idle";
    playerAnim_.walkClip = gsOut ? gsClip("walk") : "walk";
    playerAnim_.runClip = gsOut ? gsClip("run") : "run";
    advanceAnimState(playerAnim_, skel, moving, running, deltaTime, playbackRate);
}

void Renderer::handleAttack(bool isHeavy, long long durationMs) {
    if (state_ != GameState::COMBAT || !currentMonster_ || playerDying_) return;

    // Parry: a press in the last moments of the engaged enemy's wind-up
    // (the window the render thread keeps open, lock-on ring flashing)
    // turns that swing aside - resolved at its impact moment. It has to be
    // a deliberate press: one that follows another within kParryMashMs is
    // just another swing, so mashing attack never parries. Mid-swing a press
    // always carries the combo on: in a crowd some enemy is nearly always
    // about to land, and a parry would keep cutting the combo short.
    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
    bool deliberate = now - lastAttackPressMs_ > kParryMashMs;
    lastAttackPressMs_ = now;
    if (deliberate && currentMove_ < 0 && parryWindowOpen_.load()) {
        if (!parryPending_.exchange(true)) parryAnimRequested_.store(true);
        return;
    }

    // The swing itself starts on the render thread (updatePlayerMovement())
    // and deals its damage there at the clip's impact moments, to whatever
    // is in front of the player - this used to fire a homing projectile at
    // the enemy's spot that hit from anywhere, whichever way the player
    // faced.
    attackHeavyRequested_.store(isHeavy);
    attackAnimRequested_.store(true);
}

// --- The greatsword's styles ---

void Renderer::handleAttackHold(bool down) {
    if (down) {
        attackDownMs_.store(std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count());
        gsPressCycled_ = false;
    }
    attackHeld_.store(down);
}

void Renderer::setGreatswordStyle(int style) {
    style = std::clamp(style, 0, 2);
    gsStyle_.store(style);
    if (player_) player_->setGreatswordStyle(style);
    gsHalf_ = gsIron_ = false;   // each style starts in its first guard
    aout << "STYLE: greatsword style " << style << std::endl;
}

int Renderer::greatswordStyle() const { return player_ ? player_->getGreatswordStyle() : gsStyle_.load(); }

Renderer::GsStyle Renderer::gsStyle() const {
    return (GsStyle) std::clamp(player_ ? player_->getGreatswordStyle() : gsStyle_.load(), 0, 2);
}

bool Renderer::gsArmed() const {
    if (creatorMode_ || !player_ || story_.unarmed() || heldWeaponType() != WeaponType::TWO_HANDED) return false;
    const SkeletalModel* skel = currentPlayerSkeletal();
    return skel && skel->hasClip("gs_walk") && skel->hasClip("mt_idle");
}

std::string Renderer::gsClip(const char* role) const {
    std::string r = role;
    GsStyle st = gsStyle();
    if (r == "idle") {
        if (st == GsStyle::ZWEIHANDER) return gsHalf_ ? "zw_half_idle" : "zw_idle";
        if (st == GsStyle::SPADONE) return gsIron_ ? "sp_guard_iron" : "sp_guard_head";
        return "mt_idle";
    }
    if (r == "walk" || r == "run" || r == "dodge" || r == "hit_light" || r == "hit_heavy" || r == "death") return "gs_" + r;
    if (r == "stagger") return "gs_stagger";
    if (r == "parry") return st == GsStyle::SPADONE ? "sp_parry_riposte" : "gs_block";
    return r;
}

void Renderer::gsReset() {
    gsWindow_ = gsCancel_ = gsArmor_ = false;
}

bool Renderer::gsTrailOn() const {
    const SkeletalModel* skel = currentPlayerSkeletal();
    if (!skel || playerAnim_.oneShot.empty()) return true;
    const auto& ev = skel->clipEvents(playerAnim_.oneShot);
    if (ev.empty()) return true;
    bool on = false;
    for (const auto& e : ev) {
        if (e.second > playerAnim_.oneShotTime) break;
        if (e.first == "trail_on") on = true;
        else if (e.first == "trail_off") on = false;
    }
    return on;
}

void Renderer::gsDisarm(const Monster* who) {
    auto tear = [&](EnemyBrain& b) {
        b.disarmed = kGsDisarmSeconds;
        b.strikeDone = true;
        b.ai = EnemyAI::Recover;
        b.timer = 1.6f;
    };
    if (currentMonster_ && who == currentMonster_.get()) { tear(enemyBrain_); return; }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_)
        if (m.monster.get() == who) { tear(m.brain); triggerOneShot(m.anim, kindFor(m.race, MonsterClass::FOOT_SOLDIER).skel, "hit"); }
}

void Renderer::gsEvents(const SkeletalModel* skel, const std::string& clip, float t0, float t1) {
    const auto& ev = skel->clipEvents(clip);
    for (size_t k = 0; k < ev.size(); k++) {
        const auto& [name, t] = ev[k];
        if (!(t > t0 || (t0 <= 0.0f && t <= 0.0f)) || t > t1) continue;
        if (name == "hit_open") {
            // Each window may strike everyone again (the montante's passes).
            gsWindow_ = true;
            strikeHits_.clear();
            strikeHeavy_ = false;
            for (size_t j = k + 1; j < ev.size() && ev[j].first != "hit_close"; j++)
                if (ev[j].first == "knockback") strikeHeavy_ = true;
        } else if (name == "hit_close") {
            performMeleeStrike();   // whoever stands in the strike zone and the blade missed
            gsWindow_ = false;
            strikeDone_ = true;
        } else if (name == "cancel_open") {
            gsCancel_ = true;
        } else if (name == "armor_open") {
            gsArmor_ = true;
        } else if (name == "armor_close") {
            gsArmor_ = false;
        } else if (name == "grip_switch") {
            gsHalf_ = clip == "zw_grip_switch";
        } else if (name == "disarm") {
            for (const Monster* who : strikeHits_) gsDisarm(who);
            if (!strikeHits_.empty()) aout << "COMBAT: disarmed " << strikeHits_.size() << std::endl;
        }
        // footstep_l/_r, trail_on/_off (gsTrailOn), parry_open/_close and
        // feint are read where they matter, or are for later (dust, sound).
    }
}

void Renderer::updateGreatsword(const SkeletalModel* skel, float deltaTime, float stick, const Vector3& stickDir, bool canMove) {
    if (!gsArmed() || !skel) {
        gsSheath_.clear();
        gsCycling_ = false;
        return;
    }
    if (!playerDying_) gsDropped_ = false;
    // A guard the last clip ended in (the spadone's thrust ends in porta di ferro).
    if (!playerAnim_.oneShot.empty()) {
        float d = skel->clipDuration(playerAnim_.oneShot);
        if (playerAnim_.oneShotTime + deltaTime * playerAnim_.oneShotRate >= d) {
            std::string guard = skel->clipGuard(playerAnim_.oneShot);
            if (!guard.empty()) gsIron_ = guard == "iron";
        }
    }
    // The montante: a held press keeps the blade going round.
    if (gsStyle() == GsStyle::MONTANTE && attackHeld_.load() && !gsCycling_ && !gsPressCycled_ && canMove && !playerDying_) {
        long long now = std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::steady_clock::now().time_since_epoch()).count();
        bool free = playerAnim_.oneShot.empty() ||
                    (currentMove_ >= 0 && currentMoveset_ == MONTANTE_SET && gsCancel_);
        if (now - attackDownMs_.load() >= (long long) (kCycleHoldSeconds * 1000) && free &&
            player_->consumeStamina(kCycleStaminaPerPass)) {
            if (gsSheathed_) { gsSheathed_ = false; gsSheath_.clear(); }
            float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
            float along = stick > 0.0f ? (stickDir.x * sinf(yaw) + stickDir.z * cosf(yaw)) * stick : 0.0f;
            const char* variant = along > 0.4f ? "mt_cycle_advance" : along < -0.4f ? "mt_cycle_retreat" : "mt_cycle";
            startMove(kExtraMove, skel, skel->hasClip(variant) ? variant : "mt_cycle");
            gsCycling_ = true;
            gsPressCycled_ = true;
            aout << "COMBAT: montante cycle" << std::endl;
        }
    }
    if (gsCycling_ && !attackHeld_.load() && playerAnim_.oneShot.rfind("mt_cycle", 0) == 0) {
        gsCycling_ = false;
        startMove(kHeavyMove, skel);   // let go: the spin clears the ground
    }
    // Drawn when a fight starts, on the back again a while after it ends -
    // over the arms only, so it can happen on the move.
    if (gsSheath_.empty()) {
        bool fighting = outOfCombat_ < 0.5f;
        bool quiet = playerAnim_.oneShot.empty() && currentMove_ < 0 && !playerDying_;
        if (gsSheathed_ && fighting && quiet && skel->hasClip("gs_draw")) {
            gsSheath_ = "gs_draw"; gsSheathT_ = 0.0f;
        } else if (!gsSheathed_ && outOfCombat_ > kGsSheatheAfter && quiet && skel->hasClip("gs_sheathe")) {
            gsSheath_ = "gs_sheathe"; gsSheathT_ = 0.0f;
            gsHalf_ = false; gsIron_ = false;
        }
    }
    if (!gsSheath_.empty()) {
        float t0 = gsSheathT_;
        gsSheathT_ += deltaTime;
        float grab = skel->clipEvent(gsSheath_, gsSheath_ == "gs_draw" ? "grab" : "release");
        if (grab >= 0.0f && t0 < grab && gsSheathT_ >= grab) gsSheathed_ = gsSheath_ == "gs_sheathe";
        if (gsSheathT_ >= skel->clipDuration(gsSheath_)) gsSheath_.clear();
        if (!playerAnim_.oneShot.empty() && !isHitClip(playerAnim_.oneShot)) {
            // Something else took the arms: finish at once.
            gsSheathed_ = gsSheath_ == "gs_sheathe" && gsSheathT_ >= grab ? true : gsSheath_ == "gs_draw" ? false : gsSheathed_;
            gsSheath_.clear();
        }
    }
}

// Starts one move from the one-handed moveset: plays its clip (moving the
// player by its root motion) and locks in this swing's damage and skill.
int Renderer::movesetInHand() const {
    if (story_.unarmed()) return UNARMED_SET;   // collared, with nothing but your hands
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    WeaponType type = weapon ? weapon->getWeaponType() : WeaponType::NONE;
    if (type == WeaponType::TWO_HANDED && gsArmed()) {
        switch (gsStyle()) {
            case GsStyle::ZWEIHANDER: return gsHalf_ ? ZW_HALF_SET : ZW_LONG_SET;
            case GsStyle::SPADONE: return gsIron_ ? SP_IRON_SET : SP_HEAD_SET;
            default: return MONTANTE_SET;
        }
    }
    return type == WeaponType::TWO_HANDED ? TWO_HANDED_SET
         : type == WeaponType::RANGED ? BOW_SET
         : type == WeaponType::ONE_HANDED ? ONE_HANDED_SET : UNARMED_SET;
}

void Renderer::startMove(int move, const SkeletalModel* skel, const char* clipOverride) {
    // The moveset follows what's in hand; a combo keeps the set it began with.
    if (move == 0 || move >= kHeavyMove || currentMove_ < 0) {
        currentMoveset_ = movesetInHand();
    }
    if (move >= movesIn(currentMoveset_)) return;
    const AttackMove& m = movesOf(currentMoveset_)[move];
    const char* clipName = clipOverride ? clipOverride : m.clip;
    if (!skel || !skel->hasClip(clipName)) return;
    triggerOneShot(playerAnim_, skel, clipName);
    gsReset();
    gsHeavyQueued_ = false;
    // A grip or guard change isn't a swing.
    bool swing = m.damageMul > 0.0f;
    if (swing) playSfx(move == kHeavyMove ? SFX_SWING_HEAVY : SFX_SWING);
    // Mastery of the weapon in hand quickens the swing (looser and slower
    // while learning, crisp at mastery).
    {
        auto w = player_->getEquippedItem(Slot::HAND_R);
        swingMastery_ = player_->weaponMastery(w ? w->getWeaponType() : WeaponType::NONE);
    }
    playerAnim_.oneShotRate = m.rate * (1.0f + kSwingSpeedAtMastery * swingMastery_) * (1.0f + player_->swingSpeedBonus());
    rootMotionPrev_ = {0, 0, 0};
    lockOnNearest();
    if (currentMoveset_ == BOW_SET && state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        if (dx * dx + dz * dz < kBowRange * kBowRange) playerYawDeg_ = yawDegFromDirection(dx, dz);   // archers aim further
    }
    rootMotionYawDeg_ = playerYawDeg_;   // strikes land along this facing
    playerVelocity_ = {0, 0, 0};
    currentMove_ = move;
    strikeDone_ = false;
    strikeHits_.clear();
    comboQueued_ = false;
    strikeHeavy_ = move == kHeavyMove && !isGsSet(currentMoveset_);
    strikeDamage_ = player_->getStrikePower() * m.damageMul;
    if (!swing) { aout << "COMBAT: " << clipName << std::endl; return; }
    // Which skill the swing feeds comes from the equipped weapon's type
    // (see Item::getWeaponType); unarmed/untyped falls back to Athleticism.
    strikeSkill_ = "Athleticism";
    if (auto weapon = player_->getEquippedItem(Slot::HAND_R)) {
        switch (weapon->getWeaponType()) {
            case WeaponType::ONE_HANDED: strikeSkill_ = "One-Handed"; break;
            case WeaponType::TWO_HANDED: strikeSkill_ = "Two-Handed"; break;
            case WeaponType::RANGED:     strikeSkill_ = "Ranged"; break;
            default: break;
        }
    }
    player_->addCombatSkillExperience(strikeSkill_, 1.0f, strikeHeavy_ || (isGsSet(currentMoveset_) && move >= kHeavyMove));
    aout << "COMBAT: " << clipName << " - damage " << strikeDamage_ << ", speed x" << playerAnim_.oneShotRate
         << ", arc x" << (1.0f + player_->arcBonus()) << std::endl;
}

// The engaged slot and a squad member trade places (the old target rejoins the squad).
void Renderer::swapEngagedWith(int i) {
    SquadMonster& m = squadMonsters_[i];
    std::swap(currentMonster_, m.monster);
    std::swap(currentMonsterRace_, m.race);
    std::swap(enemyAnim_, m.anim);
    std::swap(enemyPos_, m.pos);
    std::swap(enemyYawDeg_, m.yawDeg);
    std::swap(enemyBrain_, m.brain);
}

void Renderer::lockOnNearest() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_ || inSubMap_) return;
    auto dist2 = [&](const Vector3& p) { float dx = p.x - playerPos_.x, dz = p.z - playerPos_.z; return dx * dx + dz * dz; };
    // A pinned target (TGT button) holds while it's in range.
    if (targetPinned_ && dist2(enemyPos_) > (kLockOnRange + 4.0f) * (kLockOnRange + 4.0f)) targetPinned_ = false;
    if (!targetPinned_) {
        std::lock_guard<std::mutex> lock(squadMutex_);
        float best = sqrtf(dist2(enemyPos_)) - kLockOnStickiness;
        int pick = -1;
        for (int i = 0; i < (int) squadMonsters_.size(); i++) {
            if (squadMonsters_[i].falling()) continue;
            float d = sqrtf(dist2(squadMonsters_[i].pos));
            if (d < best) { best = d; pick = i; }
        }
        if (pick >= 0) swapEngagedWith(pick);
    }
    if (dist2(enemyPos_) <= kLockOnRange * kLockOnRange) {
        playerYawDeg_ = yawDegFromDirection(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z);
        rootMotionYawDeg_ = playerYawDeg_;
    }
}

// TGT button: the next enemy clockwise around the player (within lock
// range) becomes the target, and stays it until it dies or is left behind.
void Renderer::cycleTarget() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_ || inSubMap_) return;
    std::lock_guard<std::mutex> lock(squadMutex_);
    float a0 = atan2f(enemyPos_.x - playerPos_.x, enemyPos_.z - playerPos_.z);
    float best = 1e9f;
    int pick = -1;
    for (int i = 0; i < (int) squadMonsters_.size(); i++) {
        if (squadMonsters_[i].falling()) continue;
        float dx = squadMonsters_[i].pos.x - playerPos_.x, dz = squadMonsters_[i].pos.z - playerPos_.z;
        if (dx * dx + dz * dz > kLockOnRange * kLockOnRange) continue;
        float delta = fmodf(atan2f(dx, dz) - a0 + 4.0f * 3.14159265f, 2.0f * 3.14159265f);
        if (delta < 1e-3f) delta += 2.0f * 3.14159265f;
        if (delta < best) { best = delta; pick = i; }
    }
    if (pick >= 0) swapEngagedWith(pick);
    targetPinned_ = true;
    aout << "COMBAT: target switched (" << squadMonsters_.size() + 1 << " in the warband)" << std::endl;
}

// A bow move's release: an arrow flies from the bow at the engaged enemy.
void Renderer::looseArrow() {
    if (state_ != GameState::COMBAT || !currentMonster_ || isMonsterDying_) return;
    float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
    if (dx * dx + dz * dz > kBowRange * kBowRange) return;
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 from = {playerPos_.x + sinf(yaw) * 0.6f, playerGroundedY_ + 1.45f, playerPos_.z + cosf(yaw) * 0.6f};
    spawnProjectile(from, {enemyPos_.x, enemyPos_.y + 1.2f, enemyPos_.z}, strikeDamage_, false, "", Element::NONE,
                    strikeSkill_, strikeHeavy_);
}

void Renderer::performMeleeStrike() {
    if (state_ != GameState::COMBAT) return;
    float yawRad = rootMotionYawDeg_ * (3.14159265f / 180.0f);
    float zoneX = playerPos_.x + sinf(yawRad) * kStrikeOffset;
    float zoneZ = playerPos_.z + cosf(yawRad) * kStrikeOffset;
    // Whatever the blade didn't touch on its way here but stands in the
    // strike zone (a blow shouldn't pass someone by a hair).
    float reach = kStrikeRadius * (1.0f + player_->arcBonus());
    strikeCaught([&](const Vector3& pos, float) {
        float dx = pos.x - zoneX, dz = pos.z - zoneZ;
        return dx * dx + dz * dz <= reach * reach;
    });
    if (strikeHits_.empty()) aout << "COMBAT: Sword strike missed" << std::endl;
}

void Renderer::strikeAlongBlade(const SwipeSample& was, const SwipeSample& now) {
    if (state_ != GameState::COMBAT || currentMove_ < 0 || was.age > 0.1f) return;
    const AttackMove& move = movesOf(currentMoveset_)[currentMove_];
    const SkeletalModel* pSkel = currentPlayerSkeletal();
    if (pSkel && !pSkel->clipEvents(playerAnim_.oneShot).empty()) {
        if (!gsWindow_) return;   // a greatsword move cuts only in its hit windows
    } else if (fabsf(playerAnim_.oneShotTime - move.impact) > kBladeSweepWindow) return;
    // On the ground: the blade's reach matters, not how high the arm is. A
    // few blades across the frame's sweep, or a fast swing would skip bodies.
    constexpr int kSteps = 4;
    strikeCaught([&](const Vector3& pos, float radius) {
        for (int k = 0; k <= kSteps; k++) {
            float t = (float) k / kSteps;
            float ax = was.base.x + (now.base.x - was.base.x) * t, az = was.base.z + (now.base.z - was.base.z) * t;
            float bx = was.tip.x + (now.tip.x - was.tip.x) * t, bz = was.tip.z + (now.tip.z - was.tip.z) * t;
            float ex = bx - ax, ez = bz - az, px = pos.x - ax, pz = pos.z - az;
            float len2 = ex * ex + ez * ez;
            float along = len2 > 1e-6f ? std::clamp((px * ex + pz * ez) / len2, 0.0f, 1.0f) : 0.0f;
            float dx = px - ex * along, dz = pz - ez * along;
            if (dx * dx + dz * dz <= radius * radius) return true;
        }
        return false;
    });
}

void Renderer::strikeCaught(const std::function<bool(const Vector3&, float)>& caught) {
    if (state_ != GameState::COMBAT) return;
    // The slash mark runs the way the blade was travelling.
    Vector3 cut = swipeVelocity_;
    float cutLen = sqrtf(cut.x * cut.x + cut.y * cut.y + cut.z * cut.z);
    cut = cutLen > 0.01f ? Vector3{cut.x / cutLen, cut.y / cutLen, cut.z / cutLen} : Vector3{0.8f, 0.6f, 0.0f};
    auto land = [&](const Monster* who, const Vector3& pos, float radius) {
        if (std::find(strikeHits_.begin(), strikeHits_.end(), who) != strikeHits_.end() || !caught(pos, radius)) return false;
        strikeHits_.push_back(who);
        spellFx_.slashHit({pos.x, pos.y + 1.2f, pos.z}, cut, swipeColor(), strikeHeavy_);
        return true;
    };
    auto shoveFrom = [&](const Vector3& pos) {
        float kx = pos.x - playerPos_.x, kz = pos.z - playerPos_.z;
        float kd = std::max(0.001f, sqrtf(kx * kx + kz * kz));
        float shove = strikeHeavy_ ? 4.5f : 2.0f;
        return Vector3{kx / kd * shove, 0.0f, kz / kd * shove};
    };
    if (currentMonster_ && !isMonsterDying_ && land(currentMonster_.get(), enemyPos_, kOrcBodyRadius * engagedSize())) {
        aout << "COMBAT: Sword strike connects with the target" << std::endl;
        enemyKnock_ = shoveFrom(enemyPos_);
        processHit(currentMonster_->afterDefense(strikeDamage_), "", strikeSkill_, strikeHeavy_);
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) {
        if (!m.monster || m.falling()) continue;
        if (!land(m.monster.get(), m.pos, kOrcBodyRadius * kindFor(m.race, MonsterClass::FOOT_SOLDIER).size)) continue;
        m.knock = shoveFrom(m.pos);
        strikeSquadMember(m);
    }
}

void Renderer::strikeSquadMember(SquadMonster& m) {
    squadAlerted_ = true;
    float dealt = m.monster->afterDefense(strikeDamage_);
    m.monster->takeDamage(dealt);
    m.hitFlash = kHitFlashDuration;
    playSfx(strikeHeavy_ ? SFX_HIT_HEAVY : SFX_HIT);
    const SkeletalModel* skel = kindFor(m.race, MonsterClass::FOOT_SOLDIER).skel;
    triggerOneShot(m.anim, skel, "hit");
    activeDamageTexts_.push_back({dealt, {m.pos.x, m.pos.y + 2.5f, m.pos.z}, 1.0f, true});
    aout << "COMBAT: Sword arc catches a squad enemy! Damage: " << dealt << " HP: " << m.monster->getHealth() << std::endl;
    if (player_) player_->addCombatSkillExperience(strikeSkill_, 5.0f, strikeHeavy_);
    if (!m.monster->isDead()) return;
    aout << "--- SQUAD ENEMY DEFEATED! ---" << std::endl;
    playSfx(SFX_ENEMY_DIE);
    m.deathTimer = 1.0f;
    if (skel && skel->hasClip("death")) {
        triggerOneShot(m.anim, skel, "death");
        m.deathTimer = skel->clipDuration("death") - 0.05f;   // off before the clip lets it stand
    }
    grantKillRewards(*m.monster, m.pos, strikeSkill_, strikeHeavy_);
}

void Renderer::handleSpell(int index) {
    if (!player_) return;
    if (storyBoundTo_ && story_.collared()) {
        // On Earth there's nothing there yet; in Eden the collar takes it.
        hudFlash_.store(story_.zone() == StoryData::kSiloLine ? 1 : 2);
        hudFlashTimer_.store(2.5f);
        return;
    }
    auto equippedNames = player_->getEquippedSpells();
    if (index >= 0 && index < equippedNames.size()) {
        const Spell* spell = player_->findSpellByName(equippedNames[index]);
        if (!spell) {
            aout << "COMBAT: Equipped spell '" << equippedNames[index] << "' not found." << std::endl;
            return;
        }

        {
            // One cast may wait while another plays - more taps than that
            // are ignored rather than spending mana on casts that never fire.
            std::lock_guard<std::mutex> lock(castMutex_);
            if (!castQueue_.empty()) return;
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
            if (state_ == GameState::COMBAT) player_->onOrderEvent(OrderSystem::ContractKind::WARDS);
            wardFxElement_.store((int) spell->element);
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
            // Cast from the off (left) hand: the render thread plays the
            // cast and fires this at the release moment (see the cast block
            // in updatePlayerMovement()).
            {
                std::lock_guard<std::mutex> lock(castMutex_);
                castQueue_.push_back({result.damage, result.specialEffect, spell->element, elementSkill, (int) spell->tier});
            }
            aout << "COMBAT: Casting " << spell->name << "! (" << result.damage << " incoming damage)" << std::endl;
        } else {
            aout << "COMBAT: Casting " << spell->name << " (no target)" << std::endl;
        }
    } else {
        aout << "INPUT: Empty spell slot " << index << ". Opening skill tree." << std::endl;
        // In a real app, we'd trigger a UI change here via JNI or return a flag
    }
}

// UI-thread button handlers - just queue the request; the burst itself
// (stamina check, direction, movement) starts on the render thread in
// updatePlayerMovement().
void Renderer::handleDodge() {
    dodgeRequested_.store(true);
}

void Renderer::handleRoll() {
    rollRequested_.store(true);
}

bool Renderer::setSpellSlot(int slot, const std::string& spellName) {
    return player_ && player_->setSpellSlot(slot, spellName);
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

std::vector<std::string> Renderer::getShopItems(int kind) {
    if (!player_) return {};
    std::vector<std::string> lines;
    for (const auto& item : ShopSystem::stock((ShopKind) kind, *player_)) {
        bool locked = (ShopKind) kind == ShopKind::QUARTERMASTER && player_->getRank() < item.minRank;
        std::string desc = item.desc;
        if (locked) desc += "\nOpens at " + ManagementSystem::getRankName(item.minRank) + ".";
        lines.push_back(item.name + "|" + std::to_string(ShopSystem::price((ShopKind) kind, item, *player_)) + "|"
                        + (locked ? "1" : "0") + "|" + desc);
    }
    return lines;
}

int Renderer::buyShopItem(int kind, int index) {
    if (!player_) return 3;
    auto result = ShopSystem::buy((ShopKind) kind, index, *player_);
    aout << "SHOP: buy " << kind << "/" << index << " -> " << (int) result << " (" << player_->getGold() << "g left)" << std::endl;
    return (int) result;
}

std::string Renderer::getShopHeader(int kind) {
    if (!player_) return "";
    std::stringstream ss;
    if ((ShopKind) kind == ShopKind::QUARTERMASTER) {
        ss << "QUARTERMASTER - " << player_->getOrderName() << "s  |  "
           << (int) std::lround(ShopSystem::quartermasterDiscount(*player_) * 100) << "% off as "
           << ManagementSystem::getRankName(player_->getRank());
    } else {
        int d = (int) std::lround(ShopSystem::marketDiscount(*player_) * 100);
        ss << "MARKET  |  ";
        if (d > 0) ss << d << "% off for your ranks in other orders";
        else ss << "no discount - ranks in other orders earn one";
    }
    return ss.str();
}

std::string Renderer::monsterDisplayName() const {
    if (currentMonster_ && !currentMonster_->getName().empty()) return currentMonster_->getName();
    switch (currentMonsterRace_) {
        case MonsterRace::ORC:        return "Orc Raider";
        case MonsterRace::LIZARD_MEN: return "Lizardkin Raider";
        case MonsterRace::FROST_TROLL: return "Frost Troll";
        case MonsterRace::BOG_LIZARD: return "Bog Lizardman";
        case MonsterRace::BOUDA:      return "Bouda Slaver";
        case MonsterRace::KOBOLD:     return "Kobold";
        case MonsterRace::WEREWOLF:   return "Werewolf";
        case MonsterRace::BEAST_MEN:  return "Beastkin Skirmisher";
        case MonsterRace::DEMON:      return "Demon Enforcer";
        case MonsterRace::ANGELIC:    return "Celestial Guardian";
        case MonsterRace::FALLEN:
            return currentMonster_ && currentMonster_->getMonsterClass() >= MonsterClass::GENERAL && sythaelSkeletalModel_
                   ? "Sythael, General of the Fallen" : "Fallen";
        default: return "Rift Invader";
    }
}

void Renderer::applyMonsterAttack() {
    if (!player_ || !currentMonster_) return;
    auto result = CombatSystem::calculateMonsterAttack(*currentMonster_, *player_);
    playSfx(result.damage > 0 ? SFX_HURT : SFX_BLOCK);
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
    ss << ManagementSystem::getRankName(player_->getRank()) << " of the " << player_->getOrderName() << "s"
       << "  (" << player_->getClassName() << ")\n";
    ss << "Salary " << (int)ManagementSystem::getSalary(player_->getRank()) << "g/hr\n";
    {
        MilitaryRank r = player_->getRank();
        ss << "Quartermaster: " << Materials::getProperties(ShopSystem::metalForRank(r)).name << " grade, "
           << (int) std::lround(ShopSystem::quartermasterDiscount(*player_) * 100) << "% off\n";
        std::string forge;
        for (int m = 0; m <= (int) MetalType::ADAMANTIUM; ++m)
            if (r >= ShopSystem::rankToForge((MetalType) m))
                forge += (forge.empty() ? "" : ", ") + Materials::getProperties((MetalType) m).name;
        ss << "Forge: " << forge << "\n";
        int md = (int) std::lround(ShopSystem::marketDiscount(*player_) * 100);
        ss << "Market: " << (md > 0 ? std::to_string(md) + "% off" : std::string("no discount (needs ranks in other orders)")) << "\n\n";
    }
    const auto* step = player_->nextRankStep();
    if (!step) {
        ss << "You hold the highest rank of your order.";
        return ss.str();
    }
    ss << "TO BECOME " << ManagementSystem::getRankName((MilitaryRank)((int)player_->getRank() + 1)) << ":\n";
    auto line = [&](bool ok, const std::string& text) { ss << (ok ? "[x] " : "[ ] ") << text << "\n"; };
    for (auto m : OrderSystem::valuedMasteries(player_->getOrder())) {
        float pct = player_->masteryPercent(m);
        char buf[96];
        snprintf(buf, sizeof(buf), "%s %.1f%% / %.0f%%", OrderSystem::masteryName(m), pct, step->masteryPercent);
        line(pct >= step->masteryPercent, buf);
    }
    line(player_->getContractsCompleted() >= step->contracts,
         "Order contracts " + std::to_string(player_->getContractsCompleted()) + " / " + std::to_string(step->contracts));
    line(player_->getMonsterKills() >= step->kills,
         "Enemies defeated " + std::to_string(player_->getMonsterKills()) + " / " + std::to_string(step->kills));
    ss << "\nCurrent contract - " << player_->getContractText() << "\n\n";
    if (player_->rankTrialUnlocked())
        ss << "RANK TRIAL OPEN: score " << step->trialScore << " in Quell the Horde to earn the rank.";
    else
        ss << "Meet every requirement to unlock the rank trial.";
    return ss.str();
}

std::string Renderer::objectiveText() const {
    if (!player_) return "";
    if (rankTrialActive_)
        return "RANK TRIAL - score " + std::to_string(trialScore_) + " / " + std::to_string(trialTarget_);
    if (trialResultTimer_ > 0.0f) return trialResult_;
    if (hudFlashTimer_.load() > 0.0f) {
        switch (hudFlash_.load()) {
            case 1: return "No magic in you. Not yet";
            case 2: return "The collar drinks it";
            case 3: return "Your magic is awake";
            case 4: return "The beasts cover you";
            case 5: return "You fell back. Try again from the beacon";
        }
    }
    if (std::string fight = story_.encounterName(); !fight.empty()) return fight;
    std::string quest = player_->getQuestManager().getActiveObjectiveText();
    if (!quest.empty()) return quest;
    if (std::string hint = story_.hint(); !hint.empty()) return hint;
    if (story_.bound() && story_.hasFlag("demo_end_seen")) return "Act 1 complete. Act 2 is coming";
    if (story_.bound()) return "Explore the steppe";   // the story's zones have no order contracts
    if (player_->rankTrialUnlocked()) return "Rank trial ready - Quell the Horde";
    return player_->getContractText();
}

bool Renderer::isRankTrialUnlocked() const { return player_ && player_->rankTrialUnlocked(); }

void Renderer::startRankTrial() {
    if (!player_ || !player_->rankTrialUnlocked()) return;
    startHordeMode();
    rankTrialActive_ = true;
    trialScore_ = 0;
    trialTarget_ = player_->nextRankStep()->trialScore;
    aout << "--- RANK TRIAL: reach " << trialTarget_ << " ---" << std::endl;
}

void Renderer::addTrialScore(int points) {
    if (!rankTrialActive_) return;
    trialScore_ += points;
    if (trialScore_ >= trialTarget_) endRankTrial(true);
}

void Renderer::endRankTrial(bool earned) {
    rankTrialActive_ = false;
    if (earned && player_) {
        player_->promote();
        trialResult_ = "Promoted to " + ManagementSystem::getRankName(player_->getRank()) + "!";
    } else {
        trialResult_ = "Trial failed: " + std::to_string(trialScore_) + " / " + std::to_string(trialTarget_);
    }
    trialResultTimer_ = 8.0f;
    aout << "--- RANK TRIAL ENDED: " << trialResult_ << " ---" << std::endl;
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
    if (player_->getFreeXp() >= 1.0f) ss << "  ·  Free XP: " << (int) player_->getFreeXp();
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
    if (!player_) return;
    draftCheck();
    int before = player_->getSkillLevel(skillName);
    player_->investPoint(skillName);
    if (player_->getSkillLevel(skillName) > before) draft_.push_back({false, skillName});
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
            if (player_->investAttributePoint(a)) { draftCheck(); draft_.push_back({true, attrName}); }
            return;
        }
    }
}

bool Renderer::refundAttributePoint(const std::string& attrName) {
    if (!player_) return false;
    draftCheck();
    for (int i = (int) draft_.size() - 1; i >= 0; i--) {
        if (!draft_[i].first || draft_[i].second != attrName) continue;
        for (auto a : kAllAttributes)
            if (Character::getAttributeName(a) == attrName && player_->refundAttributePoint(a)) {
                draft_.erase(draft_.begin() + i);
                return true;
            }
        return false;
    }
    return false;
}

bool Renderer::refundSkillPoint(const std::string& skillName) {
    if (!player_) return false;
    draftCheck();
    for (int i = (int) draft_.size() - 1; i >= 0; i--) {
        if (draft_[i].first || draft_[i].second != skillName) continue;
        // The last thing done to this skill: a point or a pour of free XP.
        if (draft_[i].freeXp ? !player_->refundFreeXp(skillName, draft_[i].fx) : !player_->refundSkillPoint(skillName)) return false;
        draft_.erase(draft_.begin() + i);
        return true;
    }
    return false;
}

void Renderer::commitPoints() {
    draftCheck();
    if (draft_.empty()) return;
    draft_.clear();
    requestAutosave();
}

void Renderer::revertPoints() {
    if (!player_) return;
    draftCheck();
    while (!draft_.empty()) {   // newest first, so prerequisites come off last
        auto d = draft_.back(); draft_.pop_back();
        if (d.first) { for (auto a : kAllAttributes) if (Character::getAttributeName(a) == d.second) player_->refundAttributePoint(a); }
        else if (d.freeXp) player_->refundFreeXp(d.second, d.fx);
        else player_->refundSkillPoint(d.second);
    }
}

bool Renderer::spendFreeXp(const std::string& skillName) {
    if (!player_) return false;
    draftCheck();
    auto r = player_->spendFreeXp(skillName);
    if (r.used <= 0.0f) return false;
    DraftSpend d{false, skillName}; d.freeXp = true; d.fx = r;
    draft_.push_back(d);
    return true;
}

int Renderer::draftPoints() { draftCheck(); return (int) draft_.size(); }
int Renderer::draftCount(const std::string& name) {
    draftCheck();
    int n = 0;
    for (const auto& e : draft_) if (e.second == name) n++;
    return n;
}

std::vector<std::string> Renderer::getEquipmentSlotsInfo() {
    if (!player_) return {};
    static const std::pair<Slot, const char*> kSlots[] = {
        {Slot::HEAD, "Head"}, {Slot::CLOAK, "Cloak"}, {Slot::TORSO, "Chest"},
        {Slot::FOREARM_L, "Left Bracer"}, {Slot::FOREARM_R, "Right Bracer"}, {Slot::LEG_L, "Legs"},
        {Slot::FOOT_R, "Boots"}, {Slot::HAND_R, "Weapon"}, {Slot::FINGER_R1, "Ring"}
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
    if (!player_->getName().empty()) ss << player_->getName() << "  ·  ";
    ss << "Level " << player_->getLevel() << "  ·  " << player_->getClassName()
       << "  ·  " << player_->getOrderName() << "  ·  " << Character::getOriginName(player_->getOrigin())
       << "\nRenown: " << Camp::renownName(player_->getRenown()) << " (" << player_->getRenown() << ")";
    for (Order o : {Order::SENTINEL, Order::WARDEN, Order::TEMPLAR})
        if (o != player_->getOrder())
            ss << "  ·  " << Character::getOrderName(o) << "s: " << Camp::standingName(player_->getRecognition(o));
    ss << "\n" << player_->getArmorSummary();
    if (float d = player_->getArmourDefence(); d > 0.5f)
        ss << "  ·  Armour Defence " << (int) roundf(d) << " (blows " << (int) roundf((1.0f - player_->armourDamageMult()) * 100.0f) << "% softer)";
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
    if (!player_ || !inSafePlace()) return false;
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

    if (!forgeAnyMetal_ && player_->getRank() < ShopSystem::rankToForge(metal)) return false;   // rank opens the metal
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

// --- The forge (ForgeCraft.h) -------------------------------------------
namespace {
    ForgeCraft::Smith smithOf(const Character& c, std::vector<std::string>& names) {
        ForgeCraft::Smith s;
        int sum = 0;
        names.clear();
        for (const auto& node : SkillTreeData::kSmithingTree) {
            int lv = c.getSkillLevel(node.name);
            s.nodeLevels.push_back(lv);
            names.push_back(node.name);
            sum += lv;
        }
        s.level = std::max(1, sum - 4);
        s.luck = c.getAttributeValue(Attribute::LUCK);
        return s;
    }
    const char* smithTierName(const ForgeCraft::Smith& s) {
        static const char* k[] = {"Novice", "Apprentice", "Journeyman", "Master", "Grand Master"};
        int tier = 0;   // the furthest node past its first level
        for (int i = 0; i < (int) s.nodeLevels.size(); i++) if (s.nodeLevels[i] > 1) tier = i;
        return k[std::clamp(tier, 0, 4)];
    }
    std::string fmt(float v) {
        char b[24];
        if (fabsf(v) < 1.0f) snprintf(b, sizeof b, "%.3f", v); else snprintf(b, sizeof b, "%.1f", v);
        return b;
    }
    ForgeCraft::Plan planOf(int technique, int blueprint, int metal, int stone, int stones, int mask, int maxProps, int weight) {
        ForgeCraft::Plan p;
        p.weight = std::clamp(weight, 0, 2);
        p.technique = std::clamp(technique, 0, (int) ForgeCraft::techniques().size() - 1);
        p.blueprint = std::clamp(blueprint, 0, (int) ForgeCraft::blueprints().size() - 1);
        p.metal = std::clamp(metal, 0, (int) MetalType::ADAMANTIUM);
        p.stone = std::clamp(stone, 0, (int) ManaStoneRank::LEGENDARY);
        p.stones = std::max(0, stones);
        for (int i = 0; i < ForgeCraft::kPropertyCount && (int) p.properties.size() < maxProps; i++)
            if (mask & (1 << i)) p.properties.push_back(i);
        return p;
    }
}

std::vector<std::string> Renderer::gearRows() {
    std::vector<std::string> out;
    if (!player_) return out;
    auto f = [](float v) { char b[24]; snprintf(b, sizeof b, fabsf(v) < 1.0f ? "%.3f" : "%.1f", v); return std::string(b); };
    auto row = [&](const std::shared_ptr<Item>& it) {
        auto& s = it->getStats();
        int used = 0;
        for (const auto& so : it->getSockets()) if (so != "Empty") used++;
        std::string traits;
        for (const auto& a : it->getMagicAttributes()) traits += (traits.empty() ? "" : ";") + a;
        return it->getName() + "|" + std::to_string((int) it->getRank()) + "|" + std::to_string((int) it->getArmorClass()) + "|" +
               std::to_string((int) it->getWeaponType()) + "|" + f(s.rawDamage) + "|" + f(s.defense) + "|" + f(s.attack) + "|" +
               f(s.intelligence) + "|" + f(s.constitution) + "|" + f(s.blockChanceBonus) + "|" + f(s.durability) + "|" +
               f(s.maxDurability) + "|" + std::to_string(used) + "|" + std::to_string(it->getSockets().size()) + "|" + traits;
    };
    for (const auto& [slot, it] : player_->getEquipment())
        if (it) out.push_back("E|" + std::to_string((int) slot) + "|" + row(it));
    const auto& inv = player_->getInventory();
    for (int i = 0; i < (int) inv.size(); i++)
        if (inv[i]) out.push_back("I|" + std::to_string(i) + "|" + std::to_string((int) inv[i]->getSlot()) + "|" + row(inv[i]));

    // What everything worn adds up to (T|label|value), and the effects in
    // play (F|text) - for the inventory's summary panel.
    const Character& c = *player_;
    float dmg = 0, atk = 0, intel = 0, con = 0, block = 0, resist = 0, hp = 0, mana = 0, sta = 0, magic = 0, red = 0;
    float cls[3][6] = {};   // per class: attack, int, con, mana, stamina, (magic or reduction)
    int count[3] = {0, 0, 0}, stonesSet = 0;
    std::vector<std::string> traits;
    for (const auto& [slot, it] : c.getEquipment()) {
        if (!it) continue;
        const auto& s = it->getStats();
        if (slot == Slot::HAND_R || slot == Slot::HAND_L) dmg += s.rawDamage;
        atk += s.attack; intel += s.intelligence; con += s.constitution; block += s.blockChanceBonus; resist += s.resistBonus;
        for (const auto& so : it->getSockets()) {
            if (so == "Legendary Stone") { hp += 100; mana += 50; stonesSet++; }
            else if (so != "Empty") { hp += 20; mana += 10; stonesSet++; }
        }
        ArmorClass ac = it->getArmorClass();
        if (ac != ArmorClass::NONE) {
            auto p = ArmorSystem::profile(ac);
            int k = ac == ArmorClass::LIGHT ? 0 : ac == ArmorClass::MEDIUM ? 1 : 2;
            count[k]++;
            cls[k][0] += p.attack; cls[k][1] += p.intelligence; cls[k][2] += p.constitution;
            cls[k][3] += p.maxMana; cls[k][4] += p.maxStamina; cls[k][5] += p.magicDamage + p.damageReduction;
            atk += p.attack; intel += p.intelligence; con += p.constitution; mana += p.maxMana; sta += p.maxStamina;
            magic += p.magicDamage; red += p.damageReduction;
        }
        for (const auto& a : it->getMagicAttributes()) traits.push_back(a + "  (" + it->getName() + ")");
    }
    auto n = [](float v) { return std::to_string((int) roundf(v)); };
    auto plus = [&](float v) { return (v >= 0 ? "+" : "") + n(v); };
    auto pc = [](float v) { return std::to_string((int) roundf(v * 100.0f)) + "%"; };
    if (dmg > 0) out.push_back("T|Weapon damage|" + n(dmg));
    out.push_back("T|Armour Defence|" + n(c.getArmourDefence()) + "  (" + pc(1.0f - c.armourDamageMult()) + " softer)");
    if (fabsf(atk) > 0.01f) out.push_back("T|Attack|" + plus(atk));
    if (fabsf(intel) > 0.01f) out.push_back("T|Intelligence|" + plus(intel));
    if (fabsf(con) > 0.01f) out.push_back("T|Constitution|" + plus(con));
    if (block > 0.0005f) out.push_back("T|Block chance|+" + pc(block));
    if (resist > 0.0005f) out.push_back("T|Resist|+" + pc(resist));
    if (hp > 0) out.push_back("T|Health|+" + n(hp));
    if (mana > 0) out.push_back("T|Mana|+" + n(mana));
    if (sta > 0) out.push_back("T|Stamina|+" + n(sta));
    if (magic > 0.0005f) out.push_back("T|Spell damage|+" + pc(magic));
    if (red > 0.0005f) out.push_back("T|Damage taken|-" + pc(red));

    auto stats = [&](int k) {
        std::string s;
        const char* names[] = {"Attack", "Intelligence", "Constitution", "mana", "stamina"};
        for (int i = 0; i < 5; i++) if (cls[k][i] > 0) s += (s.empty() ? "" : ", ") + plus(cls[k][i]) + " " + names[i];
        return s;
    };
    if (count[0]) out.push_back("F|Light armour x" + std::to_string(count[0]) + ": " + stats(0) +
                                (cls[0][5] > 0 ? ", +" + pc(cls[0][5]) + " spell damage" : ""));
    if (count[1]) out.push_back("F|Medium armour x" + std::to_string(count[1]) + ": " + stats(1));
    if (count[2]) {
        out.push_back("F|Heavy armour x" + std::to_string(count[2]) + ": " + stats(2) +
                      (cls[2][5] > 0 ? ", damage taken -" + pc(cls[2][5]) : ""));
        int need = count[2] * ArmorSystem::kHeavyConPerPiece, have = c.getAttributeValue(Attribute::CONSTITUTION);
        if (have >= need) out.push_back("F|Heavy armour needs " + std::to_string(need) + " Constitution: you have " + std::to_string(have) + ", no penalty");
        else {
            float short_ = 1.0f - (float) have / need;
            out.push_back("F|!Heavy armour needs " + std::to_string(need) + " Constitution, you have " + std::to_string(have) +
                          ": stamina -" + pc(ArmorSystem::kMaxStaminaPenalty * short_) + ", dodges and rolls cost +" +
                          pc(ArmorSystem::kMaxCostPenalty * short_));
        }
    }
    if (stonesSet) out.push_back("F|" + std::to_string(stonesSet) + " mana stone" + (stonesSet > 1 ? "s" : "") + " set: +" + n(hp) + " health, +" + n(mana) + " mana");
    for (const auto& t : traits) out.push_back("F|" + t);
    switch (c.getOrder()) {
        case Order::WARDEN: out.push_back("F|Warden: health x1.5, Attack and Intelligence x1.05"); break;
        case Order::SENTINEL: out.push_back("F|Sentinel: health and Intelligence x1.1"); break;
        case Order::TEMPLAR: out.push_back("F|Templar: health x2, Attack x1.05"); break;
        default: break;
    }
    return out;
}

bool Renderer::unequipSlot(int slot) {
    if (!player_ || slot < 0 || slot > (int) Slot::CLOAK) return false;
    return player_->unequipToInventory((Slot) slot);
}

std::vector<std::string> Renderer::derivedStats() {
    std::vector<std::string> out;
    if (!player_) return out;
    const Character& c = *player_;
    auto n = [](float v) { return std::to_string((int) roundf(v)); };
    auto pc = [](float v) { return std::to_string((int) roundf(v * 100.0f)) + "%"; };
    out.push_back("Offence|Strike power|" + n(c.getStrikePower()));
    out.push_back("Offence|Attack|" + n(c.getTotalAttack()));
    out.push_back("Offence|Intelligence|" + n(c.getTotalInt()));
    out.push_back("Offence|Spell damage|+" + pc(c.getMagicDamageMult() - 1.0f));
    out.push_back("Defence|Health|" + n(c.getMaxHealth()));
    out.push_back("Defence|Armour Defence|" + n(c.getArmourDefence()) + "  (blows " + pc(1.0f - c.armourDamageMult()) + " softer)");
    out.push_back("Defence|Armour rating|" + pc(c.getArmorNegation()));
    out.push_back("Defence|Block chance|" + pc(c.getBlockChance()));
    if (c.getDamageReduction() > 0.001f) out.push_back("Defence|Heavy armour|-" + pc(c.getDamageReduction()) + " damage");
    out.push_back("Resources|Mana|" + n(c.getMaxMana()));
    out.push_back("Resources|Stamina|" + n(c.getMaxStamina()));
    out.push_back("Progress|Experience|" + n(c.getExperience()) + " / " + n(Character::getXPRequiredForLevel(c.getLevel())));
    out.push_back("Progress|Skill points|" + std::to_string(c.getSkillPoints()));
    out.push_back("Progress|Enemies defeated|" + std::to_string(c.getMonsterKills()));
    return out;
}

bool Renderer::pollAutosave() {
    if (!player_ || creatorMode_ || !autosaveWanted_.load()) return false;
    if (playerDying_ || player_->getHealthPercent() <= 0) return false;
    if (currentMonster_ || story_.inEncounter() || story_.busy()) return false;   // not mid-fight, not mid-scene
    if (!draft_.empty() && draftOwner_ == player_.get()) return false;               // points not yet committed
    autosaveWanted_.store(false);
    autosaveTimer_ = 0.0f;
    return true;
}

std::vector<std::string> Renderer::forgeOptions() {
    std::vector<std::string> out;
    if (!player_) return out;
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    out.push_back("S|" + std::to_string(s.level) + "|" + smithTierName(s) + "|" + std::to_string(s.luck) + "|" +
                  std::to_string(player_->getGold()) + "|" + std::to_string(ForgeCraft::maxStones(s)));
    const auto& ts = ForgeCraft::techniques();
    for (int i = 0; i < (int) ts.size(); i++) {
        const auto& t = ts[i];
        std::string needs = t.needNode[0] ? std::string(t.needNode) + " level " + std::to_string(t.needLevel) : "";
        out.push_back("T|" + std::to_string(i) + "|" + t.name + "|" + t.about + "|" + (ForgeCraft::unlocked(t, s, names) ? "1" : "0") +
                      "|" + needs + "|" + std::to_string(t.strikes) + "|" + fmt(t.spot) + "|" + fmt(t.cool) + "|" + std::to_string(t.extraProperties));
    }
    const auto& bs = ForgeCraft::blueprints();
    for (int i = 0; i < (int) bs.size(); i++) out.push_back("I|" + std::to_string(i) + "|" + bs[i].name + "|" + std::to_string(bs[i].metal) + "|" + (bs[i].armour() ? "1" : "0"));
    for (int i = 0; i < ForgeCraft::kPropertyCount; i++) out.push_back("P|" + std::to_string(i) + "|" + ForgeCraft::propertyName(i));
    for (int i = 0; i <= (int) MetalType::ADAMANTIUM; i++) {
        MetalType m = (MetalType) i;
        out.push_back("M|" + std::to_string(i) + "|" + Materials::getProperties(m).name + "|" + std::to_string(player_->getMetalCount(m)) +
                      "|" + (forgeAnyMetal_ || player_->getRank() >= ShopSystem::rankToForge(m) ? "1" : "0"));
    }
    static const char* kStone[] = {"Common", "Uncommon", "Rare", "Legendary"};
    for (int i = 0; i <= (int) ManaStoneRank::LEGENDARY; i++)
        out.push_back("G|" + std::to_string(i) + "|" + kStone[i] + "|" + std::to_string(player_->getManaStoneCount((ManaStoneRank) i)));
    return out;
}

std::vector<std::string> Renderer::forgePreview(int technique, int blueprint, int metal, int stone, int stones, int mask, int weight) {
    std::vector<std::string> out;
    if (!player_) return out;
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    const auto& t = ForgeCraft::techniques()[std::clamp(technique, 0, (int) ForgeCraft::techniques().size() - 1)];
    int maxProps = ForgeCraft::maxProperties(s, t);
    auto p = planOf(technique, blueprint, metal, stone, std::min(stones, ForgeCraft::maxStones(s)), mask, maxProps, weight);
    for (const auto& r : ForgeCraft::ranges(s, p)) out.push_back("R|" + r.name + "|" + fmt(r.lo) + "|" + fmt(r.hi));
    int bars = p.bars();
    int gold = ForgeCraft::goldCost(p);
    std::string why;
    MetalType m = (MetalType) p.metal;
    if (!ForgeCraft::unlocked(t, s, names)) why = "You haven't learned " + std::string(t.name) + " yet";
    else if (!forgeAnyMetal_ && player_->getRank() < ShopSystem::rankToForge(m)) why = "Your rank is too low to work " + Materials::getProperties(m).name;
    else if (player_->getMetalCount(m) < bars) why = "Not enough " + Materials::getProperties(m).name + " (" + std::to_string(bars) + " bars)";
    else if (p.stones > 0 && player_->getManaStoneCount((ManaStoneRank) p.stone) < p.stones) why = "Not enough mana stones";
    else if (player_->getGold() < gold) why = "Not enough gold";
    else if (!inSafePlace()) why = "Not while you're fighting";
    out.push_back("C|" + std::to_string(gold) + "|" + std::to_string(bars) + "|" + std::to_string(maxProps) + "|" +
                  std::to_string(ForgeCraft::maxStones(s)) + "|" + std::to_string((int) roundf(ForgeCraft::overChance(s, 1.0f) * 100.0f)) +
                  "|" + (why.empty() ? "1" : "0") + "|" + why);
    return out;
}

std::vector<std::string> Renderer::forgeMake(int technique, int blueprint, int metal, int stone, int stones, int mask,
                                             int weight, const std::vector<float>& strikes) {
    std::vector<std::string> out;
    if (!player_) return {"E|No smith"};
    auto check = forgePreview(technique, blueprint, metal, stone, stones, mask, weight);
    std::vector<std::string> c;   // the C row: gold|bars|props|stones|luck|ok|why
    { std::stringstream ss(check.empty() ? "" : check.back()); std::string f; while (std::getline(ss, f, '|')) c.push_back(f); }
    if (c.size() < 7 || c[6] != "1") return {"E|" + (c.size() > 7 ? c[7] : std::string("Can't forge that"))};
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    const auto& t = ForgeCraft::techniques()[std::clamp(technique, 0, (int) ForgeCraft::techniques().size() - 1)];
    auto p = planOf(technique, blueprint, metal, stone, std::min(stones, ForgeCraft::maxStones(s)), mask, ForgeCraft::maxProperties(s, t), weight);
    if (!player_->spendGold(ForgeCraft::goldCost(p))) return {"E|Not enough gold"};
    player_->addMetal((MetalType) p.metal, -p.bars());
    if (p.stones > 0) player_->grantManaStone((ManaStoneRank) p.stone, -p.stones);
    auto r = ForgeCraft::forge(s, p, strikes);
    player_->addItemToInventory(r.item);
    player_->addSkillExperience("Smithing", r.xp);
    requestAutosave();
    out.push_back("N|" + r.item->getName() + "|" + std::to_string((int) r.item->getRank()));
    for (const auto& st : r.stats)
        out.push_back("R|" + st.name + "|" + fmt(st.lo) + "|" + fmt(st.hi) + "|" + fmt(st.value) + "|" + (st.over ? "1" : "0"));
    out.push_back("X|" + fmt(r.xp) + "|" + fmt(r.accuracy));
    aout << "FORGE: " << r.item->getName() << " accuracy " << r.accuracy << " xp " << r.xp << std::endl;
    return out;
}

bool Renderer::upgradeEquippedWeapon(int stoneRankIndex) {
    if (!player_ || !inSafePlace()) return false;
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
    // Polled before character creation too: player_ may be null.
    constexpr int N = MapSystem::GRID_SIZE * MapSystem::GRID_SIZE;
    jbooleanArray result = env->NewBooleanArray(N);
    if (!player_) return result;
    std::vector<uint8_t> fog = player_->getMap().currentFog();
    std::vector<jboolean> temp(N);
    for (int i = 0; i < N && i < (int) fog.size(); ++i) temp[i] = fog[i] ? JNI_TRUE : JNI_FALSE;
    env->SetBooleanArrayRegion(result, 0, N, temp.data());
    return result;
}

std::vector<uint8_t> Renderer::mapFog() {
    if (!player_) return {};
    return player_->getMap().currentFog();
}

bool Renderer::mapImage(std::vector<int32_t>& out, float& halfExtent, int& version) {
    if (!Terrain::copyMap(out, halfExtent, version)) return false;
    // The settlements: each piece a dark footprint (gone ones left off).
    constexpr int M = Terrain::kMapRes;
    float px = M / (2.0f * halfExtent);
    for (const auto& place : Terrain::world().places) {
        for (const auto& pc : place.pieces) {
            if (!pc.goneAfter.empty() && story_.bound() && story_.questDone(pc.goneAfter)) continue;
            if (!pc.shownAfter.empty() && (!story_.bound() || !story_.questDone(pc.shownAfter))) continue;
            int cx = (int) ((pc.x + halfExtent) * px), cz = (int) ((pc.z + halfExtent) * px);
            int r = std::max(1, (int) (1.6f * pc.scale * px));
            for (int z = cz - r; z <= cz + r; z++)
                for (int x = cx - r; x <= cx + r; x++) {
                    if (x < 0 || x >= M || z < 0 || z >= M || (x - cx) * (x - cx) + (z - cz) * (z - cz) > r * r) continue;
                    uint32_t c = (uint32_t) out[z * M + x];
                    uint32_t rr = ((c >> 16) & 255) * 45 / 100, gg = ((c >> 8) & 255) * 40 / 100, bb = (c & 255) * 35 / 100;
                    out[z * M + x] = (int32_t) (0xFF000000u | (rr + 40) << 16 | (gg + 28) << 8 | (bb + 18));
                }
        }
    }
    return true;
}

// The map's markers and the compass's target, a few times a second.
void Renderer::refreshNav(float deltaTime) {
    if ((navTimer_ -= deltaTime) > 0.0f) return;
    navTimer_ = 0.2f;
    auto f = [](float v) { char b[16]; snprintf(b, sizeof b, "%.1f", v); return std::string(b); };
    std::vector<std::string> m;
    m.push_back("P|" + f(playerPos_.x) + "|" + f(playerPos_.z) + "|" + f(playerYawDeg_));
    // Monsters, the nearest kept for a kill objective.
    float bestD = 1e9f, bestX = 0, bestZ = 0;
    auto enemy = [&](float x, float z) {
        m.push_back("E|" + f(x) + "|" + f(z));
        float dx = x - playerPos_.x, dz = z - playerPos_.z;
        if (dx * dx + dz * dz < bestD) { bestD = dx * dx + dz * dz; bestX = x; bestZ = z; }
    };
    if (currentMonster_ && !isMonsterDying_) enemy(enemyPos_.x, enemyPos_.z);
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& sq : squadMonsters_) if (!sq.falling()) enemy(sq.pos.x, sq.pos.z);
    }
    const auto& w = Terrain::world();
    m.push_back("C|" + f(Camp::x()) + "|" + f(Camp::z()));
    for (const auto& place : w.places)
        if (!place.name.empty()) m.push_back("L|" + f(place.x) + "|" + f(place.z) + "|" + place.name);
    // People: the camp's and the story's, with their ! and ?.
    for (int i = 0; i < Camp::kNpcCount; i++) {
        const auto& n = Camp::kNpcs[i];
        if (!campNpcShown(n)) continue;
        m.push_back("N|" + f(Camp::x() + n.x) + "|" + f(Camp::z() + n.z) + "|" + n.name + "|" +
                    std::to_string(player_->getQuestManager().markerFor(n.name)));
    }
    StoryDirector::Target t;
    bool has = false;
    float tx = 0, tz = 0;
    if (story_.bound()) {
        const StoryZone* z = story_.zoneData();
        int nz = z ? (int) z->npcs.size() : 0;
        t = story_.target();
        for (int k = 0; k < nz; k++) {
            if (!story_.npcPresent(k)) continue;
            Vector3 at = storyNpcPos(k);
            m.push_back("N|" + f(at.x) + "|" + f(at.z) + "|" + z->npcs[k] + "|" + std::to_string(story_.marker(k)));
            if (t.kind == StoryDirector::Target::NPC && z->npcs[k] == t.npc) { has = true; tx = at.x; tz = at.z; }
        }
        for (const auto& e : story_.entrances()) m.push_back("B|" + f(e.x) + "|" + f(e.z));
        if (t.kind == StoryDirector::Target::POINT) { has = true; tx = t.x; tz = t.z; }
        if (t.kind == StoryDirector::Target::ENEMY && bestD < 1e8f) { has = true; tx = bestX; tz = bestZ; }
        if (has) m.push_back("Q|" + f(tx) + "|" + f(tz) + "|" + t.label);
    }
    std::lock_guard<std::mutex> l(navMutex_);
    navMarkers_.swap(m);
    navHasTarget_ = has;
    navTargetX_ = tx; navTargetZ_ = tz;
    navTargetKind_ = (int) t.kind;
    navPlayerX_ = playerPos_.x; navPlayerZ_ = playerPos_.z;
    navCamYaw_ = camYawRad_;
}

std::vector<float> Renderer::compass() {
    std::lock_guard<std::mutex> l(navMutex_);
    float north = navCamYaw_ * (180.0f / 3.14159265f);   // where north (-z) is on screen, clockwise from the top
    if (!navHasTarget_) return {0, 0, 0, 0, north};
    float dx = navTargetX_ - navPlayerX_, dz = navTargetZ_ - navPlayerZ_;
    // The camera looks along (-sin yaw, -cos yaw); screen right is (cos yaw, -sin yaw).
    float c = cosf(navCamYaw_), sn = sinf(navCamYaw_);
    float fwd = -sn * dx - c * dz, right = c * dx - sn * dz;
    float deg = atan2f(right, fwd) * (180.0f / 3.14159265f);
    return {1, deg, sqrtf(dx * dx + dz * dz), (float) navTargetKind_, north};
}

jobjectArray Renderer::getMapEntities(JNIEnv* env) {
    // Same as getFogOfWar() above: this is polled before player_ exists too.
    if (!player_) return (jobjectArray) env->NewObjectArray(0, env->FindClass("java/lang/String"), env->NewStringUTF(""));

    // Return player pos and monster pos
    std::vector<std::string> entities;
    entities.push_back("PLAYER|" + std::to_string(playerPos_.x) + "|" + std::to_string(playerPos_.z));
    if (currentMonster_) {
        entities.push_back("ENEMY|" + std::to_string(enemyPos_.x) + "|" + std::to_string(enemyPos_.z));
    }
    {
        // squadMonsters_ is written from the render thread (spawnMonster()/
        // render()) while this runs on the UI thread (Kotlin's minimap
        // refresh timer calls straight into this JNI method) - must lock
        // to read it safely. See squadMutex_'s declaration in Renderer.h.
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& squadMember : squadMonsters_) {
            if (squadMember.falling()) continue;
            entities.push_back("ENEMY|" + std::to_string(squadMember.pos.x) + "|" + std::to_string(squadMember.pos.z));
        }
    }

    entities.push_back("CAMP|" + std::to_string(Camp::x()) + "|" + std::to_string(Camp::z()));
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
    if (!inSafePlace()) {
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

// The title screen's save slots: "name|level|where you are in the story".
// Where = the first main quest not yet done (the demo's last stage once all are).
std::string Renderer::getSaveSummary() {
    if (!player_) return "";
    QuestManager& qm = player_->getQuestManager();
    std::string stage;
    for (const auto& id : qm.order()) {
        const Quest* q = qm.find(id);
        if (!q || (q->type != QuestType::MAIN && q->type != QuestType::DUNGEON) || q->hidden) continue;
        stage = q->title;
        if (q->status != QuestStatus::COMPLETED) break;
    }
    return player_->getName() + "|" + std::to_string(player_->getLevel()) + "|" + stage;
}

void Renderer::loadSerializedCharacterData(const std::string& data) {
    if (!player_) return;
    player_->loadData(data);
    // Sync so a restored high level doesn't look like a level-up that just happened.
    lastKnownPlayerLevel_ = player_->getLevel();
    storyRebind_.store(true);   // the story picks up where the save left it
}

void Renderer::initializeCharacter(int order, int gender) {
    {
        // Continue after backing out of the creator: drop its pending
        // requests (a queued cancel would delete this character).
        std::lock_guard<std::mutex> lock(creatorMutex_);
        creatorRequest_ = CreatorRequest();
        creatorMode_ = false;
    }
    Order chosenOrder = (Order)order;
    Gender chosenGender = (Gender)gender;
    player_ = std::make_unique<Character>(chosenOrder, chosenGender);
    playerGender_ = chosenGender;
    lastKnownPlayerLevel_ = player_->getLevel();
    aout << "INITIALIZE: Character created with Order " << order << " and Gender " << gender << std::endl;

    // Immediately jump to Forest Stage 1 for Test
    enterStage(1);
}

void Renderer::beginCreator() {
    std::lock_guard<std::mutex> lock(creatorMutex_);
    creatorRequest_ = CreatorRequest();
    creatorRequest_.begin = true;
    creatorYawDeg_.store(0.0f);
    creatorCloseUp_.store(false);
}

void Renderer::cancelCreator() {
    std::lock_guard<std::mutex> lock(creatorMutex_);
    creatorRequest_.cancel = true;
}

void Renderer::updateCreator(int order, int kit, const Appearance& look, bool bareBody, bool armed) {
    std::lock_guard<std::mutex> lock(creatorMutex_);
    creatorRequest_.update = true;
    creatorRequest_.order = std::clamp(order, 0, 2);
    creatorRequest_.kit = std::clamp(kit, 0, (int)StartingKit::COUNT - 1);
    creatorRequest_.look = look;
    creatorRequest_.bareBody = bareBody;
    creatorRequest_.armed = armed;
}

void Renderer::rotateCreator(float degrees) {
    creatorYawDeg_.store(remainderf(creatorYawDeg_.load() + degrees, 360.0f));
}

void Renderer::setCreatorCloseUp(bool closeUp) {
    creatorCloseUp_.store(closeUp);
}

void Renderer::finishCreator(const CreationChoices& choices) {
    std::lock_guard<std::mutex> lock(creatorMutex_);
    creatorRequest_.finish = true;
    creatorRequest_.choices = choices;
}

void Renderer::applyCreatorRequests() {
    CreatorRequest req;
    {
        std::lock_guard<std::mutex> lock(creatorMutex_);
        if (!creatorRequest_.begin && !creatorRequest_.cancel && !creatorRequest_.update && !creatorRequest_.finish) return;
        req = creatorRequest_;
        creatorRequest_.begin = creatorRequest_.cancel = creatorRequest_.update = creatorRequest_.finish = false;
    }
    if (req.cancel) {
        creatorMode_ = false;
        useHeroModels(false);
        player_.reset();
        return;
    }
    if (req.begin) {
        creatorMode_ = true;
        useHeroModels(true);
        creatorOrder_ = creatorKit_ = -1;
        creatorArmed_ = false;
        creatorHeld_ = WeaponType::NONE;
        creatorDraw_ = 0.0f;
        state_ = GameState::BASE;
        currentMonster_ = nullptr;
        {
            std::lock_guard<std::mutex> lock(squadMutex_);
            squadMonsters_.clear();
        }
        playerPos_ = {0, 0, 0};
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
        if (!req.update) { req.update = true; req.order = (int)Order::WARDEN; req.kit = 0; }
    }
    if (!creatorMode_) return;
    if (req.update) {
        // A new order wears different armour and a new kit holds a different
        // weapon: build a fresh preview character for either.
        if (req.order != creatorOrder_ || req.kit != creatorKit_ || !player_) {
            player_ = std::make_unique<Character>((Order)req.order, req.look.gender);
            player_->applyStartingKit((StartingKit)req.kit);
            lastKnownPlayerLevel_ = player_->getLevel();
            creatorOrder_ = req.order;
            creatorKit_ = req.kit;
        }
        player_->setAppearance(req.look);
        playerGender_ = req.look.gender;
        creatorBareBody_ = req.bareBody;
        creatorArmed_ = req.armed;
    }
    if (req.finish && player_) {
        CreationChoices c = req.choices;
        // The kit is already in hand from the preview.
        c.kit = (StartingKit)creatorKit_;
        Appearance look = player_->getAppearance();
        auto order = (Order)creatorOrder_;
        player_ = std::make_unique<Character>(order, look.gender);
        player_->setAppearance(look);
        player_->applyCreation(c);
        lastKnownPlayerLevel_ = player_->getLevel();
        creatorMode_ = false;
        useHeroModels(false);
        aout << "CREATOR: " << player_->getName() << ", " << player_->getOrderName() << ", "
             << Character::getOriginName(player_->getOrigin()) << std::endl;
        enterStage(1);
    }
}

std::shared_ptr<SkeletalModel> Renderer::loadLod(AAssetManager* assetManager, const std::string& path,
                                                 const SkeletalModel& full) {
    // <name>_lod.glb ships without images: it wears the full model's.
    auto lod = SkeletalModel::load(assetManager, path.substr(0, path.size() - 4) + "_lod.glb", "", {});
    if (lod) lod->shareTextures(full);
    return lod;
}

void Renderer::loadHeads(AAssetManager* assetManager) {
    AAsset* asset = AAssetManager_open(assetManager, modelFile(assetManager, "heads.json").c_str(), AASSET_MODE_BUFFER);
    if (!asset) return;
    std::string text((const char*) AAsset_getBuffer(asset), AAsset_getLength(asset));
    AAsset_close(asset);
    auto doc = nlohmann::json::parse(text, nullptr, false);
    if (doc.is_discarded()) return;
    const std::string bodyMaps[2] = {modelFile(assetManager, "warden_regions.png"), modelFile(assetManager, "warden_f_regions.png")};
    for (int g = 0; g < 2; g++) {
        playerHeads_[g].clear();
        for (const auto& h : doc.value(g ? "female" : "male", nlohmann::json::array())) {
            HeadPreset p;
            p.name = h.value("name", std::string());
            auto luma = h.value("luma", std::vector<float>{});
            for (int k = 0; k < 3 && k < (int) luma.size(); k++) p.luma[k] = luma[k];
            auto skin = h.value("skin", std::vector<float>{});
            for (int k = 0; k < 3 && k < (int) skin.size(); k++) p.skin[k] = skin[k];
            if (playerHeads_[g].empty()) {
                // The first entry's luma is the body's (its skin shows at the
                // neck and hands whatever head is worn).
                bodyRecolor_[g].map = TextureAsset::loadAsset(assetManager, bodyMaps[g]);
                for (int k = 0; k < 3; k++) bodyRecolor_[g].luma[k] = p.luma[k];
                auto headLuma = h.value("headLuma", std::vector<float>{});
                for (int k = 0; k < 3 && k < (int) headLuma.size(); k++) p.luma[k] = headLuma[k];
            }
            if (h.contains("file")) {
                p.file = h.value("file", std::string());
                p.mask = h.value("mask", std::string());
                p.model = SkeletalModel::load(assetManager, modelFile(assetManager, h.value("file", std::string())), "", {});
                if (!p.model && !playerHeads_[g].empty()) continue;
                if (p.model) {
                    p.lod = loadLod(assetManager, modelFile(assetManager, h.value("file", std::string())), *p.model);
                    p.regionMap = TextureAsset::loadAsset(assetManager, modelFile(assetManager, h.value("mask", std::string())));
                } else {
                    p.file.clear(); p.mask.clear();   // no file: the body's own head
                }
            }
            if (!p.model) p.regionMap = bodyRecolor_[g].map;
            playerHeads_[g].push_back(p);
        }
    }
    aout << "Heads: " << playerHeads_[0].size() << " male, " << playerHeads_[1].size() << " female" << std::endl;
}

const Renderer::HeadPreset* Renderer::playerHeadPreset() const {
    if (!player_) return nullptr;
    const auto& heads = playerHeads_[playerIsFemale() ? 1 : 0];
    int face = player_->getAppearance().face;
    if (face < 0 || face >= (int) heads.size() || !heads[face].model) return nullptr;
    return &heads[face];
}

GpuSkinner::Recolor Renderer::playerRecolor(bool forHead) const {
    GpuSkinner::Recolor r;
    const HeadPreset* head = forHead ? playerHeadPreset() : nullptr;
    const auto& body = bodyRecolor_[playerIsFemale() ? 1 : 0];
    const auto& map = head ? head->regionMap : body.map;
    const float* kRegionRefLuma = head ? head->luma : body.luma;
    if (!player_ || (forHead && !head) || !map) return r;
    const Appearance& a = player_->getAppearance();
    const uint32_t colors[3] = {a.skin, a.hair, a.eyes};
    bool any = false;
    for (int k = 0; k < 3; k++) {
        uint32_t c = colors[k];
        // 0 keeps the texture's colour (w = 0 skips the region in the shader).
        r.colors[k] = {((c >> 16) & 0xFF) / 255.0f, ((c >> 8) & 0xFF) / 255.0f, (c & 0xFF) / 255.0f,
                       c ? kRegionRefLuma[k] : 0.0f};
        any = any || c;
    }
    // Natural skin: the body takes the worn face's colour.
    const HeadPreset* worn = forHead ? nullptr : playerHeadPreset();
    if (!a.skin && worn && worn->skin[0] > 0.0f) {
        r.colors[0] = {worn->skin[0], worn->skin[1], worn->skin[2], kRegionRefLuma[0]};
        any = true;
    }
    if (any) r.regionMap = map->getTextureID();
    return r;
}

// Resets to the fixed combat spot at the world's center. There's one
// world, not separate teleport-in stages, so `stageIndex` no longer picks
// between terrains/zones - kept as a parameter only because both existing
// call sites (initializeCharacter() and the portal button's
// onPortalClicked() JNI handler) always pass 1. The portal button's role
// is "return to the fight" after wandering off, not a stage teleport.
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
    // BASE mode.
    playerPos_ = {0, 0, 0};
    playerGroundedYInitialized_ = false; // snap cleanly instead of easing in from the old position's height

    currentZone_ = WorldSystem::getZone(EnvironmentType::GREEN_FOREST);
    groundColorDirty_ = true; // see groundColorDirty_'s declaration - enterStage() can run on the UI thread

    // No sub-map (trapdoor) entrances roll here while the world is a bare
    // plane (ROADMAP.md Phase 0) - enterSubMap()/exitSubMap() stay intact
    // for when the world gets real content again.
    subMapActive_ = false;

    // The story places the player and brings the fights (updateStory()).
    hordeMode_ = false;
    fieldPackTimer_ = 6.0f;
    aout << "--- ENTERING " << currentZone_.name << " ---" << std::endl;
}

void Renderer::startHordeMode() {
    // See the player_ guard note in spawnMonster() - onGauntletClicked() is
    // reachable before initializeCharacter() has run.
    if (!player_) return;
    state_ = GameState::COMBAT;
    hordeMode_ = true;
    story_.abandonEncounter();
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
    hordeMode_ = false;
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
    if (rankTrialActive_) endRankTrial(false);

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
    // In the story you wake at the camp (in the zone's opening, back at its
    // start: the cage line), and the fight that felled you can be tried again.
    if (story_.bound()) {
        story_.abandonEncounter();
        story_.resetEscorts();   // whoever you were escorting goes back to wait
        hordeMode_ = false;
        state_ = GameState::COMBAT;
        StoryDirector::Place at = story_.arrival();
        playerPos_ = {at.x, 0.0f, at.z};
        fieldPackTimer_ = 8.0f;
    }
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
        jstring questText = env->NewStringUTF(objectiveText().c_str());
        jstring rankName = env->NewStringUTF(ManagementSystem::getRankName(player_->getRank()).c_str());
        jstring titleName = env->NewStringUTF(player_->getCurrentTitleName().c_str());

        bool canPortal = (state_ == GameState::BASE);

        // Find quest status for exclamation mark logic
        int questStatus = 0; // 0: None, 1: New (!), 2: Complete (?)
        for (const auto& npc : currentZone_.settlementNPCs) {
            if (npc.role == NPC::Role::QUEST_GIVER)
                questStatus = std::max(questStatus, player_->getQuestManager().markerFor(npc.name));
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
    // 4x MSAA: without it the scanned Warden's thin slivers and dark edges
    // crawl and blink between frames (reads as glitching and pin-holes).
    // Nearly free on tile-based phone GPUs; falls back if unsupported.
    constexpr EGLint msaaAttribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_BLUE_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_RED_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_SAMPLE_BUFFERS, 1,
            EGL_SAMPLES, 4,
            EGL_NONE
    };

    // The default display is probably what you want on Android
    auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(display, nullptr, nullptr);

    // figure out how many configs there are
    EGLint numConfigs = 0;
    const EGLint *chosenAttribs = msaaAttribs;
    eglChooseConfig(display, chosenAttribs, nullptr, 0, &numConfigs);
    if (numConfigs <= 0) {
        chosenAttribs = attribs;
        eglChooseConfig(display, chosenAttribs, nullptr, 0, &numConfigs);
    }
    aout << "MSAA " << (chosenAttribs == msaaAttribs ? "4x" : "off") << std::endl;

    // get the list of configurations
    std::unique_ptr<EGLConfig[]> supportedConfigs(new EGLConfig[numConfigs]);
    eglChooseConfig(display, chosenAttribs, supportedConfigs.get(), numConfigs, &numConfigs);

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
    swapInterval_ = 0;   // a new surface: the frame-rate setting goes on again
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
            Shader::loadShader(Lighting::withVertex(vertex), Lighting::withFragment(fragment), "inPosition", "inUV", "inNormal", "uMVP"));
    assert(shader_);

    // Note: there's only one shader in this demo, so I'll activate it here. For a more complex game
    // you'll want to track the active shader and activate/deactivate it as necessary
    // Fresh context: the old one's buffers died with it.
    gpuSkinner_.contextLost();
    spellFx_.contextLost();
    Lighting::contextLost();
    shadow_.contextLost();
    meshCache_.clear();   // their buffers died with the context
    groundDetail_.reset();
    creatorHall_.reset(); creatorHallTried_ = false; backdropQuad_.reset();
    if (!spellFx_.init()) aout << "Spell effects unavailable" << std::endl;
    if (!gpuSkinner_.init()) aout << "GPU skinning unavailable, using CPU skinning" << std::endl;
    if (!shadow_.init()) aout << "Shadows unavailable" << std::endl;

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

namespace {
    // Rigged/animated characters (idle clip supplies mesh+skin+texture,
    // the rest are animation-only clips merged in by shared node index).
    const std::vector<EmbeddedClip> kPlayerClips =
            {{"idle", "Idle_Life"},   // Idle_02 with weight shifts (tools/warden/idle_life.py)
             {"walk", "Casual_Walk"},
             {"run", "Run_03"},
             {"roll", "Roll_Dodge_1", true},
             {"dodge", "Stand_Dodge"},
             {"combo1", "Right_Hand_Sword_Slash", true},
             {"combo2", "Attack", true},
             {"combo3", "Thrust_Slash", true},
             {"heavy", "Basic_Jump", true},
             {"2h1", "GS_Cleave", true},
             {"2h2", "GS_Sweep", true},
             {"2h3", "GS_Spin", true},
             {"2hHeavy", "GS_Heavy", true},
             {"fist1", "Right_Jab_from_Guard", true},
             {"fist2", "Left_Hook_from_Guard", true},
             {"fist3", "Right_Uppercut_from_Guard", true},
             {"fistHeavy", "Roundhouse_Kick", true},
             {"bow1", "Archery_Shot_1"},
             {"bow2", "Archery_Shot"},
             {"bowHeavy", "Draw_and_Shoot_from_Back"},
             {"cast", "Mage_Cast_Left"},
             {"cast2", "Mage_Cast2_Left"},
             {"cast3", "Mage_Cast3_Left"},
             {"hit", "Hit_Reaction_1"},
             {"parry", "Sword_Parry_Backward"},
             {"death", "dying_backwards"},
             // The greatsword's styles (tools/warden/gs_styles.py), under their own names.
             {"gs_walk", "gs_walk"}, {"gs_run", "gs_run"}, {"gs_draw", "gs_draw"}, {"gs_sheathe", "gs_sheathe"},
             {"gs_dodge", "gs_dodge"}, {"gs_block", "gs_block"}, {"gs_hit_light", "gs_hit_light"},
             {"gs_hit_heavy", "gs_hit_heavy"}, {"gs_stagger", "gs_stagger"}, {"gs_death", "gs_death"},
             {"mt_idle", "mt_idle"}, {"mt_talho", "mt_talho", true}, {"mt_reves", "mt_reves", true},
             {"mt_altibaxo", "mt_altibaxo", true}, {"mt_cycle", "mt_cycle"},
             {"mt_cycle_advance", "mt_cycle_advance", true}, {"mt_cycle_retreat", "mt_cycle_retreat", true},
             {"mt_spin_clear", "mt_spin_clear", true},
             {"zw_idle", "zw_idle"}, {"zw_overhead", "zw_overhead", true}, {"zw_sweep", "zw_sweep", true},
             {"zw_grip_switch", "zw_grip_switch"}, {"zw_half_idle", "zw_half_idle"},
             {"zw_half_thrust", "zw_half_thrust", true}, {"zw_pommel", "zw_pommel", true},
             {"zw_hook_pull", "zw_hook_pull", true}, {"zw_grip_return", "zw_grip_return"},
             {"sp_guard_head", "sp_guard_head"}, {"sp_guard_iron", "sp_guard_iron"},
             {"sp_guard_change", "sp_guard_change"}, {"sp_guard_change_back", "sp_guard_change_back"},
             {"sp_pass_cut", "sp_pass_cut", true}, {"sp_feint", "sp_feint", true}, {"sp_thrust", "sp_thrust", true},
             {"sp_parry_riposte", "sp_parry_riposte", true}};
}

std::shared_ptr<SkeletalModel> Renderer::loadPlayerBody(AAssetManager* assetManager, const std::string& name, bool hero) {
    // (sockets, stances and fingers are the same for both tiers)
    std::string glb = modelFile(assetManager, name + ".glb", hero);
    std::string sockets = modelFile(assetManager, name + "_sockets.json");
    std::string stances = modelFile(assetManager, name + "_stances.json");
    auto body = SkeletalModel::load(assetManager, glb, "", {}, 55, 110, 195, kPlayerClips);
    if (!body) return body;
    body->loadSockets(assetManager, sockets);
    body->loadStances(assetManager, stances);
    body->loadFingers(assetManager, modelFile(assetManager, name + "_fingers.json"));
    // The left hand's grip (for the bow) mirrors the right hand's across
    // the rig's symmetric joint frames.
    if (const Socket* rh = body->socket("RightHand")) {
        int lj = body->jointIndex("LeftHand");
        if (lj >= 0 && !body->socket("LeftHand")) {
            Socket lh = *rh;
            lh.joint = lj;
            lh.clipAdjustDeg.clear();
            const float d[4] = {-1, 1, 1, 1};
            for (int c = 0; c < 4; c++)
                for (int r = 0; r < 4; r++) lh.matrix[c * 4 + r] = rh->matrix[c * 4 + r] * d[r] * d[c];
            body->setSocket("LeftHand", lh);
        }
    }
    return body;
}

void Renderer::useHeroModels(bool on) {
    if (on == heroSwap_.active) return;
    auto assetManager = app_->activity->assetManager;
    auto hasHero = [&](const std::string& name) {
        return modelFile(assetManager, name, true) != modelFile(assetManager, name);
    };
    auto drop = [&](std::shared_ptr<SkeletalModel>& m) {
        if (m) gpuSkinner_.release(*m);
        m.reset();
    };
    std::shared_ptr<SkeletalModel>* bodies[2] = {&playerSkeletalMale_, &playerSkeletalFemale_};
    const char* names[2] = {"warden", "warden_f"};
    if (on) {
        for (int g = 0; g < 2; g++) {
            if (!*bodies[g] || !hasHero(std::string(names[g]) + ".glb")) continue;
            if (auto hero = loadPlayerBody(assetManager, names[g], true)) {
                heroSwap_.body[g] = *bodies[g];
                *bodies[g] = hero;
            }
        }
        for (size_t i = 0; i < playerGear_.size(); i++) {
            auto& p = playerGear_[i];
            if (p.file.empty() || !hasHero(p.file)) continue;
            if (auto hero = SkeletalModel::load(assetManager, modelFile(assetManager, p.file, true), "", {})) {
                if (p.female && !hero->hasOwnTexture()) {
                    // A refitted piece wears the male piece's images (as loadGear()).
                    auto src = std::find_if(playerGear_.begin(), playerGear_.end(), [&](const GearPiece& m) {
                        return !m.female && m.set == p.set && m.name == p.name; });
                    if (src == playerGear_.end()) continue;
                    hero->shareTextures(*src->model);
                }
                heroSwap_.gear.push_back({i, p.model, p.cloth});
                p.model = hero;
                if (p.cloth) {
                    p.cloth = std::make_shared<ClothSim>();
                    p.cloth->init(*p.model);
                }
            }
        }
        const char* maps[2] = {"warden_regions.png", "warden_f_regions.png"};
        for (int g = 0; g < 2; g++)
            for (int k = 0; k < (int) playerHeads_[g].size(); k++) {
                auto& h = playerHeads_[g][k];
                std::string mask = h.file.empty() ? maps[g] : h.mask;
                bool model = !h.file.empty() && hasHero(h.file), map = !mask.empty() && hasHero(mask);
                if (!model && !map) continue;
                heroSwap_.heads.push_back({g, k, h.model, h.regionMap});
                if (model) {
                    if (auto hero = SkeletalModel::load(assetManager, modelFile(assetManager, h.file, true), "", {})) h.model = hero;
                }
                if (map) {
                    if (auto hero = TextureAsset::loadAsset(assetManager, modelFile(assetManager, mask, true))) h.regionMap = hero;
                }
            }
        aout << "Hero models in: " << (heroSwap_.body[0] ? 1 : 0) + (heroSwap_.body[1] ? 1 : 0) << " bodies, "
             << heroSwap_.gear.size() << " gear pieces, " << heroSwap_.heads.size() << " heads" << std::endl;
    } else {
        for (int g = 0; g < 2; g++)
            if (heroSwap_.body[g]) {
                drop(*bodies[g]);
                *bodies[g] = heroSwap_.body[g];
                heroSwap_.body[g].reset();
            }
        for (auto& h : heroSwap_.gear) {
            drop(playerGear_[h.i].model);
            playerGear_[h.i].model = h.model;
            playerGear_[h.i].cloth = h.cloth;
        }
        heroSwap_.gear.clear();
        for (auto& h : heroSwap_.heads) {
            auto& p = playerHeads_[h.g][h.k];
            if (p.model != h.model) drop(p.model);
            p.model = h.model;
            p.regionMap = h.regionMap;
        }
        heroSwap_.heads.clear();
        aout << "Hero models out" << std::endl;
    }
    heroSwap_.active = on;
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
    {
        auto t0 = std::chrono::steady_clock::now();
        terrain_.contextLost();   // a fresh context: the old buffers died with it
        if (!terrain_.init()) aout << "Terrain unavailable, using the flat ground" << std::endl;
        loadGroundDetail();
        props_.contextLost();
        if (!props_.init(assetManager)) aout << "Props unavailable" << std::endl;
        aout << "Terrain built in " << std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
    }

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
    playerModelMale_ = GLBLoader::load(assetManager, modelFile(assetManager, "warden_male.glb"), 55, 110, 195);
    playerModelFemale_ = GLBLoader::load(assetManager, modelFile(assetManager, "warden_female.glb"), 55, 110, 195);
    orcModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "orc.glb"), 145, 55, 30);
    guardianModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "celestial_guardian.glb"), 200, 200, 230);
    weaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "stonehorn_maul.glb"), 120, 120, 130);

    // --- Rigged/animated characters (idle clip supplies mesh+skin+texture,
    // the rest are animation-only clips merged in by shared node index).
    // Warden: one Meshy-rigged GLB (30k tris, rebuilt from the original
    // 2M-tri scan) holding every clip by name. Roll and attack travel in
    // the animation itself, so their root motion is extracted and applied
    // to the player in updatePlayerMovement() instead of sliding the mesh.
    playerSkeletalMale_ = loadPlayerBody(assetManager, "warden", false);
    playerSkeletalFemale_ = loadPlayerBody(assetManager, "warden_f", false);
    loadHeads(assetManager);
    if (AAsset* cards = AAssetManager_open(assetManager, "enemies.json", AASSET_MODE_BUFFER)) {
        EnemyCards::load(std::string((const char*) AAsset_getBuffer(cards), AAsset_getLength(cards)));
        AAsset_close(cards);
    }
    if (playerSkeletalMale_) {
        playerGear_.clear();
        // "under": the linen underclothes worn in any slot without armour.
        for (const char* set : {"warden", "vanguard", "sentinel", "templar", "under"}) {
            loadGear(assetManager, modelFile(assetManager, std::string(set) + "_gear.json"));
            if (playerSkeletalFemale_) loadGear(assetManager, modelFile(assetManager, std::string(set) + "_gear_f.json"), true);
        }
        playerCloak_.init(*playerSkeletalMale_);
        playerRightHandJoint_ = playerSkeletalMale_->jointIndex("RightHand");
        playerLeftHandJoint_ = playerSkeletalMale_->jointIndex("LeftHand");
    }
    // Weapons are separate resources now (see buildWeaponModel()), loaded
    // un-normalized because they're authored in the hand joint's space.
    swordModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "sword.glb"), 150, 150, 160, false);
    greatswordModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "greatsword.glb"), 160, 160, 170, false);
    bowModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "longbow.glb"), 110, 80, 50, false);
    // Orc foot soldier (reforged): clean A-pose rig, every clip in one file
    // by name, empty hands - the cleaver is held through its grip socket.
    const std::vector<EmbeddedClip> orcClips = {
            {"idle", "Axe_Breathe_and_Look_Around"},
            {"walk", "Monster_Walk"},
            {"run", "Run_03"},
            // The chop kneels for 3.35 s and recovers for 2.5 s after the blow;
            // the hammer swing has a slow lift. Played from risen to blow.
            {"attack", "Charged_Axe_Chop", false, 3.35f, 5.2f},
            {"attack2", "Heavy_Hammer_Swing", false, 0.4f},
            {"attack3", "Axe_Spin_Attack"},
            {"hit", "Hit_Reaction_1"},
            {"death", "dying_backwards"},
            {"taunt", "Chest_Pound_Taunt"}};
    orcSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "orc_footsoldier.glb"), "", {}, 145, 55, 30, orcClips);
    if (orcSkeletalModel_) orcSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "orc_sockets.json"));
    // The Captain: same rig and clips, taller and more muscular, a war axe.
    captainSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "orc_captain.glb"), "", {}, 145, 55, 30, orcClips);
    if (captainSkeletalModel_) captainSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "orc_captain_sockets.json"));
    captainWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "orc_waraxe.glb"), 120, 110, 100, false);
    lizardSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "lizardman.glb"), "", {}, 40, 40, 40,
            {{"idle", "Idle_02"},
             {"walk", "Monster_Walk"},
             {"run", "Run_03"},
             {"attack", "Right_Hand_Sword_Slash"},
             {"attack2", "Attack"},
             {"attack3", "Thrust_Slash"},
             {"hit", "Hit_Reaction_1"},
             {"death", "dying_backwards"},
             {"taunt", "Zombie_Scream"}});
    if (lizardSkeletalModel_) lizardSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "lizardman_sockets.json"));
    lizardWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "lizard_blade.glb"), 220, 210, 190, false);
    // The Frost Troll swings its club with the orc's heavy-weapon clips.
    trollSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "frost_troll.glb"), "", {}, 170, 190, 210, orcClips);
    if (trollSkeletalModel_) trollSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "frost_troll_sockets.json"));
    trollWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "troll_club.glb"), 200, 210, 220, false);
    bogLizardSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "bog_lizard.glb"), "", {}, 70, 90, 50,
            {{"idle", "Idle_02"},
             {"walk", "Monster_Walk"},
             {"run", "Run_03"},
             {"attack", "Right_Hand_Sword_Slash"},
             {"attack2", "Attack"},
             {"attack3", "Thrust_Slash"},
             {"hit", "Hit_Reaction_1"},
             {"death", "dying_backwards"},
             {"taunt", "Zombie_Scream"}});
    if (bogLizardSkeletalModel_) bogLizardSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "bog_lizard_sockets.json"));
    fallenSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "fallen.glb"), "", {}, 40, 35, 50,
            {{"idle", "Idle_02"},
             {"walk", "Monster_Walk"},
             {"run", "Run_03"},
             {"attack", "Right_Hand_Sword_Slash"},
             {"attack2", "Attack"},
             {"attack3", "Thrust_Slash"},
             {"hit", "Hit_Reaction_1"},
             {"death", "dying_backwards"},
             {"taunt", "Zombie_Scream"}});
    if (fallenSkeletalModel_) fallenSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "fallen_sockets.json"));
    fallenWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "fallen_blade.glb"), 40, 35, 50, false);
    sythaelSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "sythael.glb"), "", {}, 40, 35, 50,
            {{"idle", "Idle_02"},
             {"walk", "Monster_Walk"},
             {"run", "Run_03"},
             {"attack", "Right_Hand_Sword_Slash"},
             {"attack2", "Attack"},
             {"attack3", "Thrust_Slash"},
             {"hit", "Hit_Reaction_1"},
             {"death", "dying_backwards"},
             {"taunt", "Zombie_Scream"}});
    if (sythaelSkeletalModel_) sythaelSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "sythael_sockets.json"));
    sythaelWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "sythael_blade.glb"), 60, 55, 70, false);
    orcWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "orc_cleaver.glb"), 120, 110, 100, false);
    // The Bouda (People & Races): hyena slavers who keep the Horde's camps,
    // club and chains built in, on the orc's clips (tools/races/build_regal.sh).
    boudaSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "bouda.glb"), "", {}, 150, 120, 80, orcClips);
    // Kobolds (dog-headed engine crews) and werewolves (the Horde's core), the same way.
    koboldSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "kobold.glb"), "", {}, 150, 120, 80, orcClips);
    werewolfSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "werewolf.glb"), "", {}, 110, 110, 110, orcClips);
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

bool Renderer::playerIsFemale() const {
    // The character's own look decides (a loaded save carries it); before
    // there is one, the last chosen gender.
    Gender g = player_ ? player_->getAppearance().gender : playerGender_;
    return g == Gender::FEMALE && playerSkeletalFemale_;
}

float Renderer::playerBodyScale() const {
    return kPlayerDrawScale * (playerIsFemale() ? 1.70f / 1.80f : 1.0f);
}

const SkeletalModel* Renderer::currentPlayerSkeletal() const {
    return playerIsFemale() ? playerSkeletalFemale_.get() : playerSkeletalMale_.get();
}

const SkeletalModel* Renderer::currentEnemySkeletal() const {
    if (inSubMap_) return nullptr; // Celestial Guardian has no rig yet - falls back to its static mesh
    return engagedKind().skel;
}

Renderer::EnemyKind Renderer::kindFor(MonsterRace race, MonsterClass cls) const {
    if (race == MonsterRace::FALLEN && cls >= MonsterClass::GENERAL && sythaelSkeletalModel_)
        return {sythaelSkeletalModel_.get(), sythaelWeaponModel_.get(), 2.0f * 13.0f / 12.0f, 1.75f};
    if (race == MonsterRace::FALLEN && fallenSkeletalModel_)
        return {fallenSkeletalModel_.get(), fallenWeaponModel_.get(), 2.0f, 1.6f};
    if (race == MonsterRace::LIZARD_MEN && lizardSkeletalModel_)
        return {lizardSkeletalModel_.get(), lizardWeaponModel_.get(), 0.97f, 0.8f};
    if (race == MonsterRace::FROST_TROLL && trollSkeletalModel_)
        return {trollSkeletalModel_.get(), trollWeaponModel_.get(), 1.55f, 1.35f};
    // Heights: an orc foot soldier is 2.1 m at kOrcDrawScale.
    if (race == MonsterRace::KOBOLD && koboldSkeletalModel_)
        return {koboldSkeletalModel_.get(), nullptr, kOrcDrawScale * 1.1f / 2.1f, 0.6f};
    if (race == MonsterRace::WEREWOLF && werewolfSkeletalModel_)
        return {werewolfSkeletalModel_.get(), nullptr, kOrcDrawScale * 2.4f / 2.1f * (cls >= MonsterClass::CAPTAIN ? 1.12f : 1.0f),
                cls >= MonsterClass::CAPTAIN ? 1.25f : 1.1f};
    if (race == MonsterRace::BOUDA && boudaSkeletalModel_)
        return {boudaSkeletalModel_.get(), nullptr, kOrcDrawScale * 1.9f / 2.1f * (cls >= MonsterClass::CAPTAIN ? 1.1f : 1.0f), 0.9f};
    if (race == MonsterRace::BOG_LIZARD && bogLizardSkeletalModel_)
        return {bogLizardSkeletalModel_.get(), lizardWeaponModel_.get(), 1.0f, 0.82f};
    if (cls >= MonsterClass::CAPTAIN && captainSkeletalModel_)
        return {captainSkeletalModel_.get(), captainWeaponModel_.get(), kOrcDrawScale * 1.12f, 1.12f};
    return {orcSkeletalModel_.get(), orcWeaponModel_.get(), kOrcDrawScale, 1.0f};
}

Renderer::EnemyKind Renderer::engagedKind() const {
    if (!currentMonster_ || inSubMap_) return kindFor(MonsterRace::ORC, MonsterClass::FOOT_SOLDIER);
    return kindFor(currentMonsterRace_, currentMonster_->getMonsterClass());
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
        case MonsterRace::LIZARD_MEN: return lizardSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.55f, 1.0f, 0.5f, 1.0f};
        case MonsterRace::FROST_TROLL: return trollSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.7f, 0.85f, 1.0f, 1.0f};
        case MonsterRace::BOG_LIZARD: return bogLizardSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.5f, 0.7f, 0.4f, 1.0f};
        case MonsterRace::BOUDA:      return boudaSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.85f, 0.7f, 0.45f, 1.0f};
        case MonsterRace::KOBOLD:     return koboldSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.8f, 0.65f, 0.5f, 1.0f};
        case MonsterRace::WEREWOLF:   return werewolfSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.6f, 0.6f, 0.65f, 1.0f};
        case MonsterRace::BEAST_MEN:  return {0.8f, 0.65f, 0.5f, 1.0f};
        case MonsterRace::CAEL_HARAN: return {1.0f, 0.85f, 0.55f, 1.0f};
        case MonsterRace::DEMON:      return {1.0f, 0.35f, 0.3f, 1.0f};
        case MonsterRace::FALLEN:     return fallenSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.55f, 0.5f, 0.65f, 1.0f};
        case MonsterRace::ANGELIC:    return {1.0f, 1.0f, 0.75f, 1.0f};
        default: return {1.0f, 1.0f, 1.0f, 1.0f};
    }
}

void Renderer::advanceAnimState(CharacterAnimState& st, const SkeletalModel* skel, bool moving, bool running, float deltaTime,
                                float playbackRate) {
    if (!skel) return;
    st.fadeRemaining = std::max(0.0f, st.fadeRemaining - deltaTime);

    if (!st.oneShot.empty()) {
        st.oneShotTime += deltaTime * st.oneShotRate;
        if (!skel->hasClip(st.oneShot) || st.oneShotTime >= skel->clipDuration(st.oneShot)) {
            beginCrossfade(st);
            st.oneShot.clear();
            st.oneShotTime = 0.0f;
        }
        return; // let attack/hit-react play to completion before resuming locomotion
    }

    std::string desired = moving ? (running ? st.runClip : st.walkClip) : st.idleClip;
    if (!skel->hasClip(desired)) desired = moving ? (running ? "run" : "walk") : "idle";
    if (!skel->hasClip(desired)) desired = "idle";
    if (desired != st.clip) {
        // Walk<->run carries the stride phase across (same point in the
        // step cycle, scaled to the new clip's length) so switching gait
        // doesn't restart the step and hitch the feet.
        auto gait = [&](const std::string& c) { return c == "walk" || c == "run" || c == st.walkClip || c == st.runClip; };
        bool gaitSwap = gait(st.clip) && gait(desired);
        float phase = 0.0f;
        float oldDuration = skel->clipDuration(st.clip);
        if (gaitSwap && oldDuration > 0.0001f) phase = std::fmod(st.time, oldDuration) / oldDuration;
        beginCrossfade(st);
        st.clip = desired;
        st.time = phase * skel->clipDuration(desired);
    }
    st.time += deltaTime * playbackRate;
}

void Renderer::triggerOneShot(CharacterAnimState& st, const SkeletalModel* skel, const std::string& clipName) {
    if (skel && skel->hasClip(clipName)) {
        beginCrossfade(st);
        st.oneShot = clipName;
        st.oneShotTime = 0.0f;
        st.oneShotRate = 1.0f;
    }
}

void Renderer::beginCrossfade(CharacterAnimState& st) {
    st.fadeClip = st.oneShot.empty() ? st.clip : st.oneShot;
    st.fadeTime = st.oneShot.empty() ? st.time : st.oneShotTime;
    st.fadeRemaining = kAnimCrossfadeSeconds;
}

// Who of the camp's people stand at this hub. The story zones have their own
// people: none on Earth (the prologue), and in the den only the resistance's
// quartermaster, smith and healer - no order emissaries in Eden.
bool Renderer::campNpcShown(const Camp::Npc& n) const {
    if (!Camp::present(n, player_->getOrder())) return false;
    if (!story_.bound()) return true;
    if (story_.zone() == StoryData::kSiloLine) return false;
    if (story_.zone() == StoryData::kSteppe) return n.role != Camp::Role::EMISSARY;
    return true;
}

void Renderer::updateCamp(float deltaTime) {
    float dx = playerPos_.x - Camp::x(), dz = playerPos_.z - Camp::z();
    bool inCamp = dx * dx + dz * dz < Camp::kRadius * Camp::kRadius;
    if (!inCamp && playerInCamp_.load()) std::fill(std::begin(campSpoke_), std::end(campSpoke_), false);
    playerInCamp_.store(inCamp);

    // People: idle, turning to the player when they come close.
    int nearest = -1;
    float nearestD = Camp::kTalkRange;
    for (int i = 0; i < Camp::kNpcCount; i++) {
        const auto& n = Camp::kNpcs[i];
        auto& st = campNpcs_[i];
        float x = Camp::x() + n.x, z = Camp::z() + n.z;
        if (!st.placed) {
            st.yawDeg = yawDegFromDirection(Camp::x() - x, Camp::z() - z);   // facing the fire
            st.placed = true;
        }
        if (!campNpcShown(n)) continue;
        float px = playerPos_.x - x, pz = playerPos_.z - z;
        float d = sqrtf(px * px + pz * pz);
        float face = d < 6.0f ? yawDegFromDirection(px, pz) : yawDegFromDirection(Camp::x() - x, Camp::z() - z);
        st.yawDeg = turnToward(st.yawDeg, face, 120.0f * deltaTime);
        if (d < nearestD) { nearestD = d; nearest = i; }
    }
    // The story's people round the fire.
    for (int k = 0; k < (int) storyNpcs_.size(); k++) {
        if (!story_.npcPresent(k)) continue;
        Vector3 at = storyNpcPos(k);
        float px = playerPos_.x - at.x, pz = playerPos_.z - at.z;
        float d = sqrtf(px * px + pz * pz);
        float face = d < 6.0f ? yawDegFromDirection(px, pz) : storyNpcRestYaw(k, at);
        storyNpcs_[k].yawDeg = turnToward(storyNpcs_[k].yawDeg, face, 120.0f * deltaTime);
        if (d < nearestD) { nearestD = d; nearest = StoryDirector::kNpcBase + k; }
    }
    campNearbyNpc_.store(nearest);

    // Sanctuary: nothing hostile crosses the camp's edge - except a story
    // fight, which happens where it happens.
    if (state_ != GameState::COMBAT || story_.inEncounter()) return;
    const float edge = Camp::kRadius + 0.8f;
    auto holdOut = [&](Vector3& p) {
        float ex = p.x - Camp::x(), ez = p.z - Camp::z();
        float d = sqrtf(ex * ex + ez * ez);
        if (d >= edge) return;
        if (d < 0.01f) { ex = 1.0f; ez = 0.0f; d = 1.0f; }
        p.x = Camp::x() + ex / d * edge;
        p.z = Camp::z() + ez / d * edge;
    };
    if (currentMonster_) holdOut(enemyPos_);
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) holdOut(m.pos);
}

void Renderer::poseCampNpc(int i) {
    const auto& n = Camp::kNpcs[i];
    poseFigure(campNpcs_[i], n.female, n.head, n.gearSet, i);
}

void Renderer::poseFigure(CampNpcState& st, bool female, int headIndex, const std::string& gearSet, int i) {
    st.posed.clear();
    const SkeletalModel* skel = female ? playerSkeletalFemale_.get() : playerSkeletalMale_.get();
    if (!skel) return;
    const auto& heads = playerHeads_[female ? 1 : 0];
    const HeadPreset* head = headIndex >= 0 && headIndex < (int) heads.size() && heads[headIndex].model ? &heads[headIndex] : nullptr;
    std::vector<const SkeletalModel*> gear;
    uint32_t hide = head ? 1u << kHeadCoverBit : 0u;
    for (const auto& g : playerGear_)
        if (g.set == gearSet && g.female == female && g.model) {
            gear.push_back(g.lod ? g.lod.get() : g.model.get());
            hide |= 1u << g.coverBit;
        }
    std::vector<float> bones, joints;
    std::vector<Vector3> pos, nrm;
    // Resting hands, each figure's fingers a little different.
    PoseOverlay pose;
    pose.rotation.assign(skel->jointCount(), Quaternion{});
    pose.weight.assign(skel->jointCount(), 0.0f);
    HandPose hands[2];
    for (int h = 0; h < 2; h++)
        for (int d = 0; d < HandRig::kDigits; d++)
            for (int k = 0; k < 2; k++) hands[h].deg[d][k] = kHandRelaxed[d][k] + 6.0f * sinf(i * 2.3f + d * 1.1f + h);
    addHands(pose, *skel, hands);
    skel->poseSkinMatrices("idle", 0.37f * i, "", 0.0f, 0.0f, bones, nullptr, &joints, &pose, 1.0f);
    // The body, minus what the gear and head cover.
    skel->skinWith(bones, pos, nrm);
    Model body = skel->assembleModel(pos, nrm);
    const auto& src = skel->vertices();
    const auto& all = *skel->sharedIndices();
    std::vector<Index> kept;
    for (size_t t = 0; t + 2 < all.size(); t += 3) {
        bool hidden = true;
        for (int k = 0; k < 3 && hidden; k++) hidden = (src[all[t + k]].coverMask & hide) != 0;
        if (!hidden) kept.insert(kept.end(), {all[t], all[t + 1], all[t + 2]});
    }
    st.posed.emplace_back(body.vertices(), std::move(kept), body.sharedTexture());
    if (head) gear.push_back(head->lod ? head->lod.get() : head->model.get());
    for (const SkeletalModel* piece : gear) {
        std::vector<float> own = bones;
        if (skel->hands().firstJoint >= 0 && piece->jointCount() == skel->jointCount())
            piece->reposeFrom(skel->hands().firstJoint, joints, &pose, own);
        piece->skinWith(own, pos, nrm);
        st.posed.push_back(piece->assembleModel(pos, nrm, skel->normOrigin(), skel->normScale()));
    }
}

void Renderer::drawCamp(const float* viewProj) {
    if (!player_) return;
    // The settlements' fires (Settlement.h), lit near the player.
    for (const auto& place : Terrain::world().places) {
        for (const auto& f : place.fires) {
            float dx = playerPos_.x - f.x, dz = playerPos_.z - f.z;
            if (dx * dx + dz * dz > 28.0f * 28.0f) continue;
            float y = groundHeight(f.x, f.z);
            spellFx_.castGlow(Element::FIRE, 1, {f.x, y + 0.3f, f.z}, {f.x, y, f.z}, frameDeltaTime_);
        }
    }
    // The places' people (the den's freed captives), posed once per world.
    {
        const Vector4 plain = {1, 1, 1, 1};
        size_t i = 0;
        for (const auto& place : Terrain::world().places) {
            for (const auto& f : place.people) {
                if (i >= placeFigures_.size()) placeFigures_.emplace_back();
                bool gone = i < placeFiguresGone_.size() && placeFiguresGone_[i];
                auto& st = placeFigures_[i++];
                if (gone) continue;
                float dx = playerPos_.x - f.x, dz = playerPos_.z - f.z;
                if (dx * dx + dz * dz > kFigureDrawDistance * kFigureDrawDistance) continue;
                if (st.posed.empty()) poseFigure(st, f.female, f.head, f.gear, 20 + (int) i);
                float s = kPlayerDrawScale * (f.female ? 1.70f / 1.80f : 1.0f);
                Vector3 pos = {f.x, groundHeight(f.x, f.z) + f.lift, f.z};
                float yaw = f.yaw * 57.2957795f;
                for (const Model& m : st.posed) renderModel(m, viewProj, pos, {0, yaw, 0}, {s, s, s}, plain);
            }
        }
    }
    // Only near the player: the camera sees about this far.
    float fx = Camp::x(), fz = Camp::z(), fy = groundHeight(fx, fz);
    float pdx = playerPos_.x - fx, pdz = playerPos_.z - fz;
    if (pdx * pdx + pdz * pdz > (kCampDrawDistance + Camp::kRadius) * (kCampDrawDistance + Camp::kRadius)) return;
    spellFx_.castGlow(Element::FIRE, 1, {fx, fy + 0.35f, fz}, {fx, fy, fz}, frameDeltaTime_);
    const Vector4 tint = {1, 1, 1, 1};
    for (int i = 0; i < Camp::kNpcCount; i++) {
        const auto& n = Camp::kNpcs[i];
        if (!campNpcShown(n)) continue;
        float x = Camp::x() + n.x, z = Camp::z() + n.z;
        float ndx = playerPos_.x - x, ndz = playerPos_.z - z;
        if (ndx * ndx + ndz * ndz > kCampDrawDistance * kCampDrawDistance) continue;
        if (campNpcs_[i].posed.empty()) poseCampNpc(i);
        float s = kPlayerDrawScale * (n.female ? 1.70f / 1.80f : 1.0f);
        Vector3 pos = {x, groundHeight(x, z), z};
        Vector3 rot = {0, campNpcs_[i].yawDeg, 0};
        for (const Model& m : campNpcs_[i].posed) renderModel(m, viewProj, pos, rot, {s, s, s}, tint);
    }
}

// ---------------------------------------------------------------------------
// The story (StoryDirector.h): its people at the camp, its fights, its markers
// ---------------------------------------------------------------------------

namespace {
    // How the story's people look. People wear the player's bodies, heads and
    // gear sets; the Regal Beasts keep their four-legged beast forms (People &
    // Races) and have models of their own (tools/races/build_static.sh),
    // drawn at their height in metres to the top of the head.
    struct StoryLook { const char* name; bool female; int head; const char* gearSet;
                       const char* beast = nullptr; float heightM = 0.0f; };
    constexpr StoryLook kStoryLooks[] = {
        {"Sgt. Rewi", false, 2, "vanguard"}, {"Pvt. Hale", false, 1, "under"}, {"Sister Mary", true, 3, "under"},
        {"Haska", false, 3, "warden", "haska.glb", 1.75f}, {"Mother Vell", true, 2, "templar", "vell.glb", 5.2f},
        {"Ennis Marlow", false, 2, "under"}, {"Ardan", false, 1, "vanguard", "ardan.glb", 2.4f},
        {"The Collar-Smith", false, 3, "under"}, {"Tamsin", true, 1, "under"},
    };
    StoryLook storyLook(const std::string& name) {
        for (const auto& l : kStoryLooks) if (name == l.name) return l;
        return {"", false, 0, "under"};
    }
    constexpr float kStoryRingRadius = 6.2f;   // round the camp fire, outside the camp's own people
}

const Model* Renderer::storyBeast(const char* file) {
    auto it = storyBeasts_.find(file);
    if (it == storyBeasts_.end()) {
        auto m = GLBLoader::load(app_->activity->assetManager, modelFile(app_->activity->assetManager, file), 150, 140, 120);
        if (!m) aout << "STORY: no beast model " << file << std::endl;
        it = storyBeasts_.emplace(file, std::move(m)).first;
    }
    return it->second.get();
}

int Renderer::storyLevel() const {
    const StoryZone* z = story_.zoneData();
    int level = player_ ? player_->getLevel() : 1;
    return z ? std::clamp(level, z->minLevel, z->maxLevel) : level;
}

// A zone's stand for this story person (Settlement::Stand), if it has one.
const Settlement::Stand* Renderer::storyStand(int k) const {
    const StoryZone* z = story_.zoneData();
    if (!z || k < 0 || k >= (int) z->npcs.size()) return nullptr;
    for (const auto& st : Terrain::world().stands) if (st.name == z->npcs[k]) return &st;
    return nullptr;
}

// Where they face when you're not near: their stand's mark, or the fire.
float Renderer::storyNpcRestYaw(int k, Vector3 at) const {
    if (const Settlement::Stand* st = storyStand(k)) return yawDegFromDirection(st->faceX - at.x, st->faceZ - at.z);
    return yawDegFromDirection(Camp::x() - at.x, Camp::z() - at.z);
}

Vector3 Renderer::storyNpcPos(int k) const {
    if (const StoryZone* z = story_.zoneData(); z && k >= 0 && k < (int) z->npcs.size()) {
        StoryDirector::Place f;
        if (story_.escortPos(z->npcs[k], f)) return {f.x, groundHeight(f.x, f.z), f.z};   // walking with you
    }
    if (const Settlement::Stand* st = storyStand(k)) return {st->x, groundHeight(st->x, st->z), st->z};
    int n = std::max(1, (int) storyNpcs_.size());
    float a = 0.35f + 6.2831853f * (float) k / (float) n;
    float x = Camp::x() + kStoryRingRadius * sinf(a), z = Camp::z() + kStoryRingRadius * cosf(a);
    return {x, groundHeight(x, z), z};
}

void Renderer::spawnStoryGroup(const std::vector<EncounterWave>& group, bool adds) {
    if (!player_ || group.empty()) return;
    state_ = GameState::COMBAT;
    // In a raid the Regal Beasts fight beside you: between waves they cover
    // you long enough to get your breath back.
    if (const Encounter* e = StoryData::encounter(story_.zone(), story_.encounterId()); e && e->kind == EncounterKind::RAID) {
        player_->heal(adds ? 0.2f : 0.4f);
        hudFlash_.store(4);
        hudFlashTimer_.store(2.5f);
    }
    int level = storyLevel();
    auto make = [&](const EncounterWave& w) {
        auto m = std::make_unique<Monster>(w.race, w.cls, level);
        m->setName(w.name);
        return m;
    };
    // The first of a fresh group is the locked target; the rest fight beside it.
    std::vector<const EncounterWave*> members;
    for (const auto& w : group) for (int i = 0; i < std::max(1, w.count); i++) members.push_back(&w);
    size_t first = 0;
    if (!adds) {
        currentMonster_ = make(*members[0]);
        currentMonsterRace_ = members[0]->race;
        // In front of you, or the first way round that's clear of buildings
        // (a fight under the silo row mustn't start inside a silo).
        float sdx = 0.0f, sdz = -1.0f;
        for (int k = 0; k < 8; k++) {
            float a = 3.14159265f * (float) k / 4.0f, dx = -sinf(a), dz = -cosf(a);
            float cx = playerPos_.x + 7.0f * dx, cz = playerPos_.z + 7.0f * dz;
            bool clear = true;
            for (const auto& place : Terrain::world().places)
                for (const auto& pc : place.pieces) {
                    float r = std::max(2.5f, Settlement::spec(pc.piece).height * 0.4f * pc.scale) + 2.5f;
                    if ((pc.x - cx) * (pc.x - cx) + (pc.z - cz) * (pc.z - cz) < r * r) clear = false;
                }
            if (clear) { sdx = dx; sdz = dz; break; }
        }
        enemyPos_ = {playerPos_.x + 7.0f * sdx, 0.0f, playerPos_.z + 7.0f * sdz};
        clampToMapBounds(enemyPos_);
        enemyPos_.y = groundHeight(enemyPos_.x, enemyPos_.z);
        enemyYawDeg_ = 0.0f;
        enemyBrain_ = EnemyBrain{};
        squadAlerted_ = false;
        swingGap_ = 0.0f;
        targetPinned_ = false;
        first = 1;
    }
    std::lock_guard<std::mutex> lock(squadMutex_);
    if (!adds) squadMonsters_.clear();
    for (size_t i = first; i < members.size(); i++) {
        int slot = (int) (i - first) + (adds ? 3 : 0);
        Vector3 pos = {enemyPos_.x + 2.5f * (float) ((slot % 3) - 1), 0.0f, enemyPos_.z - 1.5f * (float) (slot / 3) - (adds ? 3.0f : 0.5f)};
        clampToMapBounds(pos);
        pos.y = groundHeight(pos.x, pos.z);
        SquadMonster member{make(*members[i]), members[i]->race, pos};
        member.anim.time = (float) (rand() % 100) / 100.0f * 1.5f;
        squadMonsters_.push_back(std::move(member));
    }
    aout << "STORY: " << members.size() << (adds ? " join the fight" : " come on") << ", led by " << members[0]->name << std::endl;
}

void Renderer::updateStory(float deltaTime) {
    if (!story_.bound() || hordeMode_ || rankTrialActive_ || story_.paused()) return;
    updateSiloInside();
    story_.updateWorld(playerPos_.x, playerPos_.z, deltaTime);   // side quests' spots, escorts
    // A protect or hold fight is held where it is: walk away and it's lost
    // (tried again from its beacon).
    if (story_.inEncounter()) {
        if (const Encounter* e = StoryData::encounter(story_.zone(), story_.encounterId()); e && e->placed) {
            float dx = playerPos_.x - e->atX, dz = playerPos_.z - e->atZ;
            if (dx * dx + dz * dz > 30.0f * 30.0f) {
                story_.abandonEncounter();
                currentMonster_.reset();
                { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
                state_ = GameState::BASE;
                hudFlash_.store(5);
                hudFlashTimer_.store(3.0f);
                aout << "STORY: left the fight at " << e->name << std::endl;
                return;
            }
        }
    }
    fieldPackTimer_ -= deltaTime;
    // A story fight takes over from a roaming pack: stepping onto its beacon
    // starts it even mid-skirmish, and the pack melts away (the encounter's
    // own wave can't come on while it's alive).
    if (fieldPackActive_ && !story_.inEncounter()) story_.maybeStartEncounter(playerPos_.x, playerPos_.z);
    if (fieldPackActive_ && story_.inEncounter()) {
        fieldPackActive_ = false;
        if (currentMonster_ && !isMonsterDying_) {
            currentMonster_.reset();
            std::lock_guard<std::mutex> lock(squadMutex_);
            squadMonsters_.clear();
            state_ = GameState::BASE;
            aout << "STORY: the roaming pack falls back" << std::endl;
        }
    }
    if (currentMonster_ || isMonsterDying_) {
        // A raid boss calls its pack at two-thirds and one-third health.
        if (currentMonster_ && !isMonsterDying_ && story_.lastWave() &&
            currentMonster_->getMonsterClass() >= MonsterClass::CAPTAIN) {
            auto adds = story_.bossHealth(currentMonster_->getHealth() / std::max(1.0f, currentMonster_->getMaxHealth()));
            if (!adds.empty()) spawnStoryGroup(adds, true);
        }
        return;
    }
    if (story_.inEncounter()) {
        EncounterWave wave;
        int index = 0;
        if (story_.nextWave(wave, index)) spawnStoryGroup({wave}, false);
        else {
            // Won: what's left of the fight (a boss's pack) breaks and runs,
            // and a breather before the field stirs.
            std::lock_guard<std::mutex> lock(squadMutex_);
            squadMonsters_.clear();
            state_ = GameState::BASE;
            fieldPackTimer_ = 10.0f;
        }
        return;
    }
    if (story_.maybeStartEncounter(playerPos_.x, playerPos_.z)) return;
    // Roaming packs, out past the camp - not while the zone's opening plays
    // (collared in the Horizon Camp, the only fight is the raid).
    const StoryZone* z = story_.zoneData();
    if (story_.inOpening()) return;
    // Nothing's come through on the silo line until the rift opens over seven.
    if (story_.zone() == StoryData::kSiloLine && !story_.questDone("p_six_rounds")) return;
    // The den is safe ground (the beasts keep it), and nothing jumps you mid-scene.
    if (Terrain::ravine(playerPos_.x, playerPos_.z) > 0.05f || story_.busy()) return;
    float dx = playerPos_.x - Camp::x(), dz = playerPos_.z - Camp::z();
    if (!z || z->field.empty() || fieldPackTimer_ > 0.0f || dx * dx + dz * dz < (Camp::kRadius + 6.0f) * (Camp::kRadius + 6.0f)) return;
    spawnStoryGroup(z->field, false);
    fieldPackActive_ = true;
    fieldPackTimer_ = 25.0f;   // a pack, then a long quiet: the field is crossed, not held
}

void Renderer::drawStory(const float* viewProj) {
    if (!player_ || !story_.bound()) return;
    // Entrances the quests are waiting on: a beacon of light at the clearing.
    for (const auto& p : story_.entrances()) {
        float y = groundHeight(p.x, p.z);
        spellFx_.castGlow(Element::LIGHT, 3, {p.x, y + 1.4f, p.z}, {p.x, y, p.z}, frameDeltaTime_);
    }
    const StoryZone* z = story_.zoneData();
    if (!z) return;
    if (storyNpcsZone_ != story_.zone()) {
        storyNpcs_.assign(z->npcs.size(), CampNpcState{});
        storyNpcsZone_ = story_.zone();
    }
    const Vector4 tint = {1, 1, 1, 1};
    beastClock_ += frameDeltaTime_;
    for (int k = 0; k < (int) storyNpcs_.size(); k++) {
        if (!story_.npcPresent(k)) continue;
        Vector3 at = storyNpcPos(k);
        float dx = playerPos_.x - at.x, dz = playerPos_.z - at.z;
        if (dx * dx + dz * dz > kCampDrawDistance * kCampDrawDistance) continue;
        StoryLook look = storyLook(z->npcs[k]);
        auto& st = storyNpcs_[k];
        if (!st.placed) { st.yawDeg = storyNpcRestYaw(k, at); st.placed = true; }
        const Model* beast = look.beast ? storyBeast(look.beast) : nullptr;
        if (st.posed.empty() && !beast) poseFigure(st, look.female, look.head, look.gearSet, 7 + k);
        // Models are 2 units tall; the player's 1.8 m draws at kPlayerDrawScale.
        float s = beast ? kPlayerDrawScale * look.heightM / 1.8f
                        : kPlayerDrawScale * (look.female ? 1.70f / 1.80f : 1.0f);
        if (beast) {
            // Breathing: the beasts have no rig, so the chest rises and falls a little.
            float breath = 1.0f + 0.012f * sinf(beastClock_ * 1.7f + 1.3f * k);
            renderModel(*beast, viewProj, at, {0, st.yawDeg + 2.0f * sinf(beastClock_ * 0.4f + k)}, {s, s * breath, s}, tint);
        }
        for (const Model& m : st.posed) renderModel(m, viewProj, at, {0, st.yawDeg, 0}, {s, s, s}, tint);
        // Over their heads: gold for new work (!), blue for work to hand in (?).
        if (int mark = story_.marker(k))
            spellFx_.castGlow(mark == 2 ? Element::WATER : Element::FIRE, 1, {at.x, at.y + 2.0f * s + 0.35f, at.z}, at, frameDeltaTime_);
    }
}

std::vector<std::string> Renderer::campDialogue(int npc, int option) {
    enum Act { TRADE, FORGE, HEAL, ERRAND_ASK, ERRAND_TURN_IN, ERRAND_STATUS, KIND, HARD, LEAVE };
    if (npc >= StoryDirector::kScene) return story_.dialogue(npc, option);
    if (!player_ || npc < 0 || npc >= Camp::kNpcCount) return {"@close"};
    const auto& n = Camp::kNpcs[npc];
    const std::string orders = Character::getOrderName(n.order) + "s";
    std::string line;
    if (option >= 0 && option < (int) campOptions_.size()) {
        switch (campOptions_[option]) {
            case TRADE: return {"@shop"};
            case FORGE: return {"@forge"};
            case LEAVE: return {"@close"};
            case HEAL:
                player_->restoreAll();
                line = "There - good as new. Try not to undo my work too quickly.";
                break;
            case ERRAND_ASK:
                player_->startErrand(n.order);
                line = "Then hear the " + orders + "' errand. " + player_->getErrandText() +
                       ". Come back to me when it's done.";
                break;
            case ERRAND_TURN_IN: {
                int pay = player_->turnInErrand();
                line = "Well done. Take this - " + std::to_string(pay) + " gold. The " + orders + " count you " +
                       (player_->getRecognition(n.order) < 3 ? "an " : "a ") +
                       Camp::standingName(player_->getRecognition(n.order)) + " now.";
                break;
            }
            case ERRAND_STATUS:
                line = "Still at it? " + player_->getErrandText() + ".";
                break;
            case KIND:
            case HARD: {
                auto& p = player_->getPersonality();
                p.addChoice(campOptions_[option] == KIND ? ResponseType::FRIENDLY : ResponseType::AGGRESSIVE);
                campSpoke_[npc] = true;
                line = Camp::reply(campOptions_[option] == KIND ? 0 : 1, Camp::tone(p));
                break;
            }
        }
    } else {
        line = Camp::greeting(n, *player_);
    }

    std::vector<std::string> labels;
    campOptions_.clear();
    auto add = [&](int act, const char* label) { campOptions_.push_back(act); labels.push_back(label); };
    switch (n.role) {
        case Camp::Role::QUARTERMASTER: add(TRADE, "Trade"); break;
        case Camp::Role::SMITH:         add(FORGE, "Use the forge"); break;
        case Camp::Role::HEALER:        add(HEAL, "Heal me"); break;
        case Camp::Role::EMISSARY:
            if (player_->getErrandOrder() == n.order) {
                if (player_->errandDone()) add(ERRAND_TURN_IN, "The errand is done");
                else add(ERRAND_STATUS, "About my errand...");
            } else if (player_->getErrandOrder() == Order::NONE) {
                add(ERRAND_ASK, "Any work for me?");
            } else if (option < 0) {
                line += " You already run an errand for the " + Character::getOrderName(player_->getErrandOrder()) + "s.";
            }
            break;
    }
    if (!campSpoke_[npc]) { add(KIND, "Kind word"); add(HARD, "Hard word"); }
    add(LEAVE, "Farewell");
    std::vector<std::string> out = {std::string(n.name) + "  \u00b7  " + n.title, line};
    out.insert(out.end(), labels.begin(), labels.end());
    return out;
}

// Flat plane for now (ROADMAP.md Phase 0) - every caller already routes
// through here, so Phase 3's terrain only has to change this one function.
//
// (syncWorld, below, swaps the ground for each story zone.)
float Renderer::groundHeight(float worldX, float worldZ) const {
    return Terrain::height(worldX, worldZ);   // the same function the ground mesh is built from
}

// The ground follows the story's zone: the wilds for the prologue, the
// steppe and the Horizon Camp for Act 1. Rebuilds the terrain mesh and the
// props on a change (render thread, GL current), and keeps the settlements'
// story-gated pieces (the Horizon Camp's east wall) in step with the quests.
void Renderer::syncWorld() {
    int zone = storyBoundTo_ ? story_.zone() : 99;   // 99: outside the story (horde mode, trials): the wilds
    if (zone != worldZone_) {
        worldZone_ = zone;
        Terrain::setWorld(zone);
        const auto& w = Terrain::world();
        Camp::moveTo(w.hub.x, w.hub.z);
        auto t0 = std::chrono::steady_clock::now();
        if (terrain_.ready()) {
            terrain_.release();
            if (!terrain_.init()) aout << "Terrain unavailable, using the flat ground" << std::endl;
        loadGroundDetail();
        }
        props_.setWorld(zone);
        placeFigures_.clear();
        placeFiguresGone_.clear();
        gateTimer_ = 0.0f;
        aout << "World for zone " << zone << " built in "
             << std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
    }
    // The collar broken: the element chosen wakes (once; the flag remembers).
    if (storyBoundTo_ && !story_.hasFlag("awakened")) {
        static const struct { const char* flag; Element e; } kAff[] = {
            {"affinity_fire", Element::FIRE}, {"affinity_water", Element::WATER},
            {"affinity_earth", Element::EARTH}, {"affinity_wind", Element::WIND}};
        for (const auto& a : kAff)
            if (story_.hasFlag(a.flag)) {
                player_->awakenElement(a.e);
                story_.setFlag("awakened");
                hudFlash_.store(3);
                hudFlashTimer_.store(4.0f);
                aout << "STORY: magic awakened to " << a.flag << std::endl;
                break;
            }
    }
    // The story's time of day (Lighting.h): the prologue is midnight on the
    // silo line; Act 1 wakes under a bruise-coloured dusk, the raids come at
    // night, and the den between them is day.
    if (!storyBoundTo_) Lighting::gWorldLook = Lighting::kDay;
    else if (zone == StoryData::kSiloLine) Lighting::gWorldLook = Lighting::kMidnight;
    else if (zone == StoryData::kSteppe) {
        std::string enc = story_.encounterName();
        bool night = enc == "The Raid" || enc == "The Pens" || (story_.questDone("a1_wake") && !story_.questDone("a1_raid"));
        Lighting::gWorldLook = night ? Lighting::kMidnight : !story_.questDone("a1_raid") ? Lighting::kSteppeDusk : Lighting::kDay;
    } else Lighting::gWorldLook = Lighting::kDay;
    Lighting::gLook = Lighting::gWorldLook;
    gateTimer_ -= frameDeltaTime_;
    if (gateTimer_ <= 0.0f) {
        gateTimer_ = 0.5f;
        props_.refreshGates([this](const std::string& id) { return story_.questDone(id); });
        // The places' people go the same way (Hale's cage rolled off, the cages emptied).
        placeFiguresGone_.clear();
        for (const auto& place : Terrain::world().places)
            for (const auto& f : place.people)
                placeFiguresGone_.push_back(!f.goneAfter.empty() && story_.questDone(f.goneAfter));
    }
}

bool Renderer::isPlayerWithinMapBounds(float worldX, float worldZ) const {
    return fabsf(worldX) <= worldHalfExtent() && fabsf(worldZ) <= worldHalfExtent();
}

// Keeps pos inside the plane (with a little inset so floating-point edge
// cases can't land exactly on the fall-trigger line), so ordinary joystick
// movement can never walk the player off the edge of the world.
namespace {
    // Settlement::kSiloInside: the room's centre, how far you can walk from it,
    // and what stands in it (game x,z; the model's Blender y is -z).
    constexpr float kSiloRoomR = 9.3f;
    struct SiloBlock { float x, z, r; };
    constexpr SiloBlock kSiloBlocks[] = {{7.3f, 3.3f, 1.5f}, {-6.0f, 6.0f, 0.8f}, {-7.0f, -2.5f, 1.0f}};
}

// The sun's shadow map for the next frame: a box round the ground the camera
// sees (centred a little ahead of the player, toward the top of the screen),
// the props there, then this frame's recorded characters.
void Renderer::shadowPass(Vector3 camEye) {
    auto t0 = std::chrono::steady_clock::now();
    if (!shadow_.ready() || (!creatorMode_ && !terrain_.ready()) || (debugGfxOff_.load() & 1) || !settingShadows_.load()) {
        shadow_.clear();
        gpuSkinner_.clearShadows();
        Lighting::gFrame.shadowOn = 0.0f;
        return;
    }
    float fx = cameraFocus_.x - camEye.x, fz = cameraFocus_.z - camEye.z;
    float fl = sqrtf(fx * fx + fz * fz);
    if (fl > 1e-3f) { fx /= fl; fz /= fl; }
    // In the creator: a tight box round the character from the portrait key
    // (fine enough for the brows and nose to shade the face).
    float kRadius = creatorMode_ ? 1.25f : 22.0f;
    float centre[3] = {cameraFocus_.x + fx * 6.0f, groundHeight(cameraFocus_.x, cameraFocus_.z), cameraFocus_.z + fz * 6.0f};
    if (creatorMode_) { centre[0] = playerPos_.x; centre[1] = playerPos_.y + 1.0f; centre[2] = playerPos_.z; }
    frameStats_.casters += shadow_.staticCount() + gpuSkinner_.shadowCasts();
    frameStats_.casterVerts += shadow_.staticVerts();
    int off = debugGfxOff_.load();
    bool props = !inSilo_ && !creatorMode_ && !(off & 8);
    if (!props) {
        // The creator (the key turns with the camera) and silo seven: a fresh box every frame.
        shadow_.aim(centre, Lighting::gLook.sunDir, kRadius, creatorMode_ ? 8.0f : 70.0f);
        shadow_.forgetStatic();
        shadow_.begin();
    } else {
        // The props' map is redrawn only when the box moves (Shadows.h).
        if (shadow_.needStatic(centre, Lighting::gLook.sunDir)) {
            shadow_.aim(centre, Lighting::gLook.sunDir, kRadius, 70.0f);
            shadow_.beginStatic();
            props_.drawShadows(shadow_.lightViewProj(), {centre[0], centre[1], centre[2]}, kRadius * 1.15f,
                               shadow_.depthProgram(), shadow_.depthMVP(), shadow_.depthPosition());
            frameStats_.staticRedraws += 1;
        }
        shadow_.begin(true);
    }
    if (off & 32) shadow_.clear();
    if (off & 16) gpuSkinner_.clearShadows();
    shadow_.drawStatics();
    // Characters: the ones in the fight round the player (each is skinned
    // again for its shadow - on a busy steppe, every figure on screen cost
    // ~7 ms); further off they keep their soft foot shadows.
    {
        float near[3] = {playerPos_.x, playerPos_.y, playerPos_.z};
        gpuSkinner_.drawShadows(shadow_.lightViewProj(), Lighting::gFrame.invViewProj, creatorMode_ ? centre : near, creatorMode_ ? 4.0f : 12.0f);
    }
    shadow_.end(width_, height_);
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D, shadow_.texture());
    glActiveTexture(GL_TEXTURE0);
    std::copy(shadow_.textureMatrix(), shadow_.textureMatrix() + 16, Lighting::gFrame.shadowMat);
    Lighting::gFrame.shadowTexel = shadow_.texel();
    Lighting::gFrame.shadowOn = inSilo_ ? 0.0f : 1.0f;
    frameStats_.shadowMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
}

// The ground's drawn detail (relief and grain), tiled and mipmapped.
void Renderer::loadGroundDetail() {
    if (!groundDetail_) groundDetail_ = TextureAsset::loadAsset(app_->activity->assetManager, "textures/ground_detail.png");
    if (!groundDetail_) { terrain_.setDetail(0); return; }
    GLuint t = groundDetail_->getTextureID();
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    terrain_.setDetail(t);
}

bool Renderer::drawCreatorBackdrop() {
    if (!creatorHallTried_) {
        creatorHallTried_ = true;
        creatorHall_ = TextureAsset::loadAsset(app_->activity->assetManager, "ui/creator/hall.jpg");
        if (!creatorHall_) aout << "CREATOR: no hall backdrop" << std::endl;
        std::vector<Vertex> v = {{Vector3{-1, -1, 0.999f}, Vector2{0, 1}, Vector3{0, 0, 1}}, {Vector3{1, -1, 0.999f}, Vector2{1, 1}, Vector3{0, 0, 1}},
                                 {Vector3{-1, 1, 0.999f}, Vector2{0, 0}, Vector3{0, 0, 1}}, {Vector3{1, 1, 0.999f}, Vector2{1, 0}, Vector3{0, 0, 1}}};
        backdropQuad_ = std::make_unique<Model>(std::move(v), std::vector<Index>{0, 1, 2, 1, 3, 2}, creatorHall_);
    }
    if (!creatorHall_ || !backdropQuad_) return false;
    // Centre-cropped to the screen (the picture is 1600 x 720). With the
    // close-up the camera nears the face: the hall grows a little round the
    // face's place in it and slides to where the face is framed.
    float imgAspect = 1600.0f / 720.0f, scrAspect = height_ > 0 ? (float) width_ / height_ : imgAspect;
    float sx = 1.0f, sy = 1.0f;
    if (scrAspect > imgAspect) sy = scrAspect / imgAspect; else sx = imgAspect / scrAspect;
    float z = smoothStep(creatorZoom_);
    float k = 1.0f + 0.32f * z;
    float px = 0.60f * 2.0f - 1.0f, py = 1.0f - 0.27f * 2.0f;          // the face's place in the picture (NDC)
    float qx = px + (0.64f * 2.0f - 1.0f - px) * z, qy = py + (1.0f - 0.46f * 2.0f - py) * z;
    // ...but never so far that the picture's edge comes onto the screen.
    float tx = std::clamp(qx - px * k * sx, 1.0f - k * sx, k * sx - 1.0f);
    float ty = std::clamp(qy - py * k * sy, 1.0f - k * sy, k * sy - 1.0f);
    float m[16] = {sx * k, 0, 0, 0,  0, sy * k, 0, 0,  0, 0, 1, 0,  tx, ty, 0, 1};
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    shader_->activate();
    shader_->setProjectionMatrix(m);
    shader_->setTintColor(1, 1, 1, 1);
    shader_->setEmissive(1.0f);
    shader_->drawModel(*backdropQuad_);
    shader_->setEmissive(0.0f);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    return true;
}

// Fires, spells and beacons light what's near them (Lighting.h keeps the
// nearest few to the player).
void Renderer::gatherLights(float clock) {
    auto flick = [&](float seed) { return 0.86f + 0.08f * sinf(clock * 9.1f + seed) + 0.06f * sinf(clock * 15.7f + seed * 1.7f); };
    auto within = [&](float x, float z, float r) { float dx = x - playerPos_.x, dz = z - playerPos_.z; return dx * dx + dz * dz < r * r; };
    if (!creatorMode_) {
        int k = 0;
        for (const auto& place : Terrain::world().places) {
            for (const auto& f : place.fires) {
                if (!within(f.x, f.z, 40.0f)) continue;
                float y = groundHeight(f.x, f.z), i = 1.55f * flick((float) k++);
                Lighting::offer(f.x, y + 0.7f, f.z, 10.0f, 1.0f * i, 0.50f * i, 0.20f * i);
            }
        }
        float fx = Camp::x(), fz = Camp::z();
        if (within(fx, fz, 40.0f)) {
            float i = 1.55f * flick(7.0f);
            Lighting::offer(fx, groundHeight(fx, fz) + 0.7f, fz, 10.0f, 1.0f * i, 0.50f * i, 0.20f * i);
        }
        if (story_.bound())
            for (const auto& p : story_.entrances())
                if (within(p.x, p.z, 40.0f)) Lighting::offer(p.x, groundHeight(p.x, p.z) + 1.5f, p.z, 6.5f, 0.85f, 0.78f, 0.55f);
        if (inSilo_) {   // the grain chute's gold under the roof light
            const auto& in = Settlement::kSiloInside;
            Lighting::offer(in.x, groundHeight(in.x, in.z) + 4.0f, in.z - 4.5f, 15.0f, 0.95f, 0.72f, 0.40f);
        }
    }
    auto elementColour = [](Element e) -> Vector3 {
        switch (e) {
            case Element::FIRE: return {1.0f, 0.48f, 0.18f};
            case Element::WATER: case Element::ICE: return {0.40f, 0.62f, 1.0f};
            case Element::LIGHTNING: return {0.65f, 0.70f, 1.0f};
            case Element::EARTH: return {1.0f, 0.72f, 0.38f};
            case Element::PLANT: return {0.55f, 0.95f, 0.45f};
            case Element::WIND: return {0.70f, 0.90f, 0.85f};
            default: return {1.0f, 0.92f, 0.70f};
        }
    };
    for (const auto& p : activeProjectiles_) {
        if (!p.active || !p.isMagic) continue;
        Vector3 c = elementColour(p.element);
        Lighting::offer(p.pos.x, p.pos.y, p.pos.z, 6.0f, c.x * 1.3f, c.y * 1.3f, c.z * 1.3f);
    }
    if (!castReleased_ && offhandValid_.load()) {
        Vector3 c = elementColour(activeCast_.element);
        Lighting::offer(offhandX_.load(), offhandY_.load(), offhandZ_.load(), 4.0f, c.x, c.y, c.z);
    }
    if (playerLevelUpTimer_ > 0.0f) {
        float k = std::min(1.0f, playerLevelUpTimer_ / kLevelUpDuration);
        Lighting::offer(playerPos_.x, playerPos_.y + 1.5f, playerPos_.z, 9.0f, 1.2f * k, 1.05f * k, 0.7f * k);
    }
    Lighting::choosePoints(playerPos_.x, playerPos_.z);
}

void Renderer::updateSiloInside() {
    const auto& in = Settlement::kSiloInside;
    bool want = story_.zone() == StoryData::kSiloLine && story_.inEncounter() && story_.encounterId() == "silo_seven";
    float dx = playerPos_.x - in.x, dz = playerPos_.z - in.z;
    bool there = dx * dx + dz * dz < (kSiloRoomR + 2.0f) * (kSiloRoomR + 2.0f);
    if (want && !inSilo_) {
        // In through the door on the south wall, facing the chute.
        inSilo_ = true;
        playerPos_ = {in.x, groundHeight(in.x, in.z + 7.5f), in.z + 7.5f};
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
        playerYawDeg_ = yawDegFromDirection(0.0f, -1.0f);
        aout << "STORY: inside silo seven" << std::endl;
    } else if (!want && inSilo_) {
        // Out at seven's door (unless a death already took you elsewhere).
        inSilo_ = false;
        if (there) {
            const auto& door = Terrain::world().dungeon;
            playerPos_ = {door.x, groundHeight(door.x, door.z + 2.0f), door.z + 2.0f};
            playerVelocity_ = {0, 0, 0};
            playerGroundedYInitialized_ = false;
            playerYawDeg_ = yawDegFromDirection(0.0f, 1.0f);
        }
        aout << "STORY: out of silo seven" << std::endl;
    }
}

void Renderer::siloCollide(Vector3& pos, float radius) const {
    if (!inSilo_) return;
    const auto& in = Settlement::kSiloInside;
    float dx = pos.x - in.x, dz = pos.z - in.z, d = sqrtf(dx * dx + dz * dz), lim = kSiloRoomR - radius;
    if (d > lim && d > 1e-4f) { pos.x = in.x + dx / d * lim; pos.z = in.z + dz / d * lim; }
    for (const auto& b : kSiloBlocks) {
        float bx = pos.x - (in.x + b.x), bz = pos.z - (in.z + b.z), bd = sqrtf(bx * bx + bz * bz), m = b.r + radius;
        if (bd < m && bd > 1e-4f) { pos.x = in.x + b.x + bx / bd * m; pos.z = in.z + b.z + bz / bd * m; }
    }
}

void Renderer::drawSiloInside(const float* viewProj) {
    if (!inSilo_) return;
    if (!siloInside_ && !siloInsideTried_) {
        siloInsideTried_ = true;
        siloInside_ = GLBLoader::load(app_->activity->assetManager, "models/game/settlements/silo_inside.glb", 120, 120, 120, false);
        if (!siloInside_) aout << "STORY: no silo_inside model" << std::endl;
    }
    if (!siloInside_) return;
    const auto& in = Settlement::kSiloInside;
    float modelMatrix[16], mvp[16], normalMat[9];
    Utility::buildModelMatrix(modelMatrix, {in.x, groundHeight(in.x, in.z), in.z}, {0, 0, 0}, {1, 1, 1});
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    normalMatrixOf(modelMatrix, normalMat);
    shader_->activate();
    shader_->setProjectionMatrix(mvp);
    shader_->setNormalMatrix(normalMat);
    shader_->setTintColor(1, 1, 1, 1);
    // A little self-lit: the tear's light comes in through the roof hatch
    // and the walls hold it (the texture has the light painted in).
    shader_->setEmissive(0.35f);
    // The walls face inward: culling the backs drops the wall nearest the
    // camera away, so the room reads as a cut-away.
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    shader_->drawModel(*siloInside_);
    glDisable(GL_CULL_FACE);
    shader_->setEmissive(0.0f);
}

void Renderer::clampToMapBounds(Vector3& pos) const {
    constexpr float kClampInset = 0.5f;
    const float kLimit = worldHalfExtent() - kClampInset;
    pos.x = std::max(-kLimit, std::min(pos.x, kLimit));
    pos.z = std::max(-kLimit, std::min(pos.z, kLimit));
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
