#ifndef RIFTS_SIMSHARED_H
#define RIFTS_SIMSHARED_H

// Tuning and tables shared by the rules (Simulation.cpp) and the drawing
// (Renderer.cpp): movement, the enemies, the movesets, the casts.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <android/asset_manager.h>
#include "SpellSystem.h"
#include "Terrain.h"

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
    constexpr float kParryStunMin = 1.0f, kParryStunMax = 3.0f;   // a parried enemy is stunned this long (Simulation::stunFromParry)
    constexpr float kSwingGap = 0.45f;           // the least time between two enemies starting a swing
    constexpr float kChanceAim = 40.0f;          // a waiting enemy facing the player within this many degrees, in reach, swings
    constexpr float kRollEase = 0.5f;            // the roll: half speed off the mark and getting up, 1.5x through the middle
    constexpr float kHordeClearRadius = 4.0f;    // the Gauntlet starts where nothing solid is this near (Simulation::startHordeMode)
    constexpr float kJoinFightMaxDelay = 0.6f;   // seconds, so a wave doesn't set off in step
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
    constexpr float kSwingCrossfadeSeconds = 0.10f;   // one swing into the next: sharper than a step's blend
    constexpr float kGuardMoveShare = 0.5f;           // walking or running in the PC's held guard: this share of the speed
    // The PC's guard (Cameron, 17 Dec 2026). Pressed just before a blow lands it's a perfect parry: the enemy is laid
    // open, and the next blow kills it, or takes a great bite out of a captain or a boss. Held, it only softens what
    // comes from in front, for stamina, and a kick goes past it. (Before: held, every blow did 1 point, free.)
    // Proctor Dunmore, the first boss, a heavy (the project's boss-types notes).
    constexpr int   kProctorPlates = 4;              // breastplate, two shoulders, a forearm
    constexpr float kPlateSoaks = 0.25f;             // an ordinary blow loses this share to a plate that's still on
    constexpr float kPlateWear = 2.0f;               // the plates crack by this times the share of his health a blow takes (heavy: twice)
    constexpr float kBatonStuck = 3.0f;              // a perfect roll through his heavy: seconds his baton's in the ground
    constexpr float kBehindCos = -0.866f;            // within thirty degrees of his back (never shown)
    constexpr float kProctorSecond = 0.6f;           // his second stage's health, of the first's
    constexpr float kPerfectEvade = 0.2f;             // a dodge or roll begun this close before a blow that would have hit: perfect
    constexpr float kEvadeMashGap = 1.0f;             // ...and not this soon after the last one (mashing doesn't earn it)
    constexpr float kPerfectGuard = 0.25f;            // seconds from the press to the blow, at most
    constexpr float kGuardMash = 0.45f;               // a press this soon after the last one can't be perfect
    constexpr float kGuardHeldShare = 0.70f;          // how much of a blow the held guard takes
    constexpr float kGuardStamina = 20.0f;            // what each guarded blow costs, times the move's weight
    constexpr float kGuardBrokenFor = 1.5f;           // no stamina for a blow: the guard's down this long
    constexpr float kOpenFor = 2.5f;                  // a perfect parry lays the enemy open this long
    constexpr float kOpenBossMult = 4.0f;             // what the blow does to a captain or worse, at least...
    constexpr float kOpenBossShare[] = {0.0f, 0.0f, 0.15f, 0.12f, 0.08f};   // ...or this share of its full health, by class
    // Bosses (captains and up). Their heavy blows go through a held guard: roll, dodge, or parry just in time. Below half
    // their health they press harder: less of a pause between swings, and more of the heavy ones.
    constexpr float kBossHeavy = 1.6f;                // a move of this weight or more is one
    constexpr float kBossPressAt = 0.5f;
    // The healing potion: drunk in a fight, at half speed and with no swing till it's down. A blow spills nothing but
    // stops you; so does a roll. Full again a few seconds after the fight; an elite or better leaves one back.
    constexpr int kFlasks = 3;
    constexpr float kDrinkFor = 0.8f;                 // seconds to get it down
    constexpr float kFlaskHeals = 0.40f;              // of full health...
    constexpr float kFlaskOver = 1.2f;                // ...over this long after
    constexpr float kGuardGripTurn = 0.16f;           // seconds to turn the sword over in the hand for the guard (and back)
    constexpr float kGuardHoldAt = 0.20f;             // guard_x: where the PC's held guard stops (its pose is in by 0.18)
    constexpr float kSwordEase = 0.35f;               // the starting sword's ease: speed 0.65 at the ends, 1.35 at the blow (swordWarp; 0 = off)
    constexpr float kPolishedSharpen = 0.55f;          // cineWarp's held breath and whip on the performed moves (0 = off)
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

    // One-handed sword moveset, with nothing in the other hand (tools/warden/
    // sw_styles.py). Tapping ATK chains the first three; holding it does the
    // fourth. Times are seconds into each clip (impact is inside its hit
    // window) - a tap during a hit is buffered and the next hit starts at
    // chainAt; moving the stick cuts the recovery short after cancelAt.
    // Quicker than the stock swings these replaced (3.6 over 3.95 s, the
    // heavy 2.5 over 2.75 s): the shares keep the same damage a second.
    struct AttackMove {
        const char* clip;
        float impact;
        float chainAt;   // < 0: last hit, no chain
        float cancelAt;
        float damageMul;
        float rate = 1.0f;   // playback speed (times above are clip seconds)
    };
    constexpr AttackMove kOneHandedMoves[] = {
        {"sw_cut", 0.50f, 0.73f, 0.73f, 0.67f},    // forehand, down across
        {"sw_back", 0.42f, 0.66f, 0.66f, 0.60f},    // backhand, up and out
        {"sw_lunge", 0.49f, 0.84f, 0.84f, 0.77f},   // the long thrust
        {"sw_heavy", 0.72f, -1.0f, 1.13f, 1.05f},    // coiled, raised, brought down
        {"sw_slice", 0.40f, -1.0f, 0.71f, 0.75f},    // the fourth tap: flat through the middle, bending into it (finisher)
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
        {"gs_mt_talho", 0.51f, 0.86f, 0.86f, 1.5f},        // forehand
        {"gs_mt_reves", 0.30f, 0.56f, 0.56f, 1.5f},        // backhand
        {"gs_mt_altibaxo", 0.35f, -1.0f, 1.20f, 1.3f},     // rising, then falling (two hits)
        {"gs_mt_spin_clear", 0.90f, -1.0f, 1.75f, 2.4f},   // finisher, out of the cycle
        {"gs_mt_cycle", 0.32f, -1.0f, 0.0f, 0.9f},         // the held figure-eight (each pass)
    };
    constexpr AttackMove kZweiLongMoves[] = {
        {"gs_zw_overhead", 1.05f, 1.90f, 1.90f, 2.6f},
        {"gs_zw_sweep", 1.32f, -1.0f, 1.85f, 2.3f},
        {"gs_zw_sweep", 1.32f, -1.0f, 1.85f, 2.3f},        // (a two-hit combo)
        {"gs_zw_grip_switch", 0.50f, -1.0f, 0.90f, 0.0f},  // to the half-sword
        {"gs_zw_grip_switch", 0.50f, -1.0f, 0.90f, 0.0f},
    };
    constexpr AttackMove kZweiHalfMoves[] = {
        {"gs_zw_half_thrust", 0.48f, 0.72f, 0.72f, 1.4f},
        {"gs_zw_pommel", 0.55f, 0.85f, 0.85f, 1.3f},
        {"gs_zw_hook_pull", 0.43f, -1.0f, 0.95f, 1.0f},    // disarms
        {"gs_zw_grip_return", 0.32f, -1.0f, 0.90f, 0.0f},  // back to the long grip
        {"gs_zw_grip_return", 0.32f, -1.0f, 0.90f, 0.0f},
    };
    constexpr AttackMove kSpadoneHeadMoves[] = {
        {"gs_sp_pass_cut", 0.51f, 1.20f, 1.20f, 1.8f},
        {"gs_sp_feint", 0.79f, 1.05f, 1.05f, 2.0f},
        {"gs_sp_thrust", 0.61f, -1.0f, 1.05f, 2.4f},       // ends in porta di ferro
        {"gs_sp_guard_change", 0.50f, -1.0f, 0.90f, 0.0f},
        {"gs_sp_parry_riposte", 0.75f, -1.0f, 1.10f, 2.8f},   // after a parry
    };
    constexpr AttackMove kSpadoneIronMoves[] = {
        {"gs_sp_thrust", 0.61f, 1.05f, 1.05f, 2.4f},
        {"gs_sp_pass_cut", 0.51f, 1.20f, 1.20f, 1.8f},
        {"gs_sp_feint", 0.79f, -1.0f, 1.05f, 2.0f},
        {"gs_sp_guard_change_back", 0.50f, -1.0f, 0.90f, 0.0f},
        {"gs_sp_parry_riposte", 0.75f, -1.0f, 1.10f, 2.8f},
    };
    // Sword and shield (docs/weapon_styles/02_SWORD_AND_SHIELD.md): the style
    // is the shield carried. [0..2] the combo, [3] unused (holding raises the
    // shield), [4] the counter after a parry.
    constexpr AttackMove kBucklerMoves[] = {
        {"ss_buck_cut", 0.42f, 0.70f, 0.70f, 1.3f},
        {"ss_buck_thrust", 0.39f, 0.62f, 0.62f, 1.3f},
        {"ss_buck_shield_strike", 0.82f, -1.0f, 1.10f, 1.8f},   // pins, then cuts
        {"ss_buck_cut", 0.42f, -1.0f, 0.70f, 1.3f},
        {"ss_buck_shield_strike", 0.82f, -1.0f, 1.10f, 2.2f},
    };
    constexpr AttackMove kShieldWallMoves[] = {
        {"ss_wall_stab", 0.38f, 0.62f, 0.62f, 1.2f},             // the shield stays up
        {"ss_wall_stab", 0.38f, 0.62f, 0.62f, 1.2f},
        {"ss_wall_boss_punch", 0.48f, -1.0f, 0.80f, 1.5f},       // knocks back
        {"ss_wall_stab", 0.38f, -1.0f, 0.62f, 1.2f},
        {"ss_wall_boss_punch", 0.48f, -1.0f, 0.80f, 1.9f},
    };
    constexpr AttackMove kRoundShieldMoves[] = {
        {"ss_round_cut", 0.52f, 0.80f, 0.80f, 1.4f},
        {"ss_round_rim_strike", 0.47f, 0.75f, 0.75f, 1.2f},      // knocks back
        {"ss_round_hook_pull", 0.98f, -1.0f, 1.25f, 1.8f},       // drags the guard aside, then cuts
        {"ss_round_cut", 0.52f, -1.0f, 0.80f, 1.4f},
        {"ss_round_combo", 1.60f, -1.0f, 2.00f, 1.3f},           // three hits
    };
    // The bow (docs/weapon_styles/12_BOW.md): each shot's `release` event
    // looses its arrow. [0..2] a tap, [3] a held press (the draw, or the
    // horse-archer's rapid three), [4] what the held draw becomes on letting go.
    constexpr AttackMove kHorseBowMoves[] = {
        {"bow_horse_quick_shot", 0.40f, 0.55f, 0.55f, 0.9f},
        {"bow_horse_quick_shot", 0.40f, 0.55f, 0.55f, 0.9f},
        {"bow_horse_quick_shot", 0.40f, 0.55f, 0.55f, 1.0f},
        {"bow_horse_rapid", 0.27f, -1.0f, 1.50f, 0.8f},           // three arrows
        {"bow_melee_bash", 0.45f, -1.0f, 0.75f, 0.8f},
    };
    constexpr AttackMove kLongBowMoves[] = {
        {"bow_long_volley", 1.10f, -1.0f, 1.35f, 1.0f},           // a high arc onto an area
        {"bow_long_volley", 1.10f, -1.0f, 1.35f, 1.0f},
        {"bow_long_volley", 1.10f, -1.0f, 1.35f, 1.0f},
        {"bow_long_draw_hold", 1.10f, -1.0f, 1.50f, 0.0f},        // the heavy draw, held
        {"bow_long_release", 0.04f, -1.0f, 0.40f, 2.0f},
    };
    constexpr AttackMove kKyudoMoves[] = {
        {"bow_kyu_aimed_shot", 2.60f, -1.0f, 3.00f, 1.6f},
        {"bow_kyu_aimed_shot", 2.60f, -1.0f, 3.00f, 1.6f},
        {"bow_kyu_aimed_shot", 2.60f, -1.0f, 3.00f, 1.6f},
        {"bow_kyu_raise_draw", 1.90f, -1.0f, 2.20f, 0.0f},        // raise, draw down, held
        {"bow_kyu_release", 0.04f, -1.0f, 0.95f, 2.0f},
    };
    // The spear (docs/weapon_styles/03_SPEAR.md). [3] a held press (the
    // qiang's spin; Fiore's guard change and the shield's block need no move), [4] the counter.
    constexpr AttackMove kQiangMoves[] = {
        {"spr_qiang_thrust", 0.40f, 0.62f, 0.62f, 1.3f},
        {"spr_qiang_lan_na_zha", 0.60f, 0.85f, 0.85f, 1.4f},
        {"spr_qiang_sweep", 1.05f, -1.0f, 1.55f, 1.6f},           // knocks back
        {"spr_qiang_spin", 0.90f, -1.0f, 1.70f, 1.6f},            // clears the ground round you
        {"spr_qiang_lan_na_zha", 0.60f, -1.0f, 0.85f, 1.9f},
    };
    constexpr AttackMove kFioreSpearMoves[] = {
        {"spr_fior_overhead_thrust", 0.42f, 0.68f, 0.68f, 1.4f},
        {"spr_fior_cover_thrust", 0.70f, 1.0f, 1.0f, 1.5f},
        {"spr_fior_butt_strike", 0.45f, -1.0f, 0.80f, 1.3f},      // knocks back
        {"spr_fior_overhead_thrust", 0.42f, -1.0f, 0.68f, 1.4f},
        {"spr_fior_cover_thrust", 0.70f, -1.0f, 1.0f, 1.9f},
    };
    constexpr AttackMove kSpearShieldMoves[] = {
        {"spr_shld_overhand_stab", 0.36f, 0.58f, 0.58f, 1.2f},
        {"spr_shld_overhand_stab", 0.36f, 0.58f, 0.58f, 1.2f},
        {"spr_shld_hook_stab", 0.70f, -1.0f, 0.95f, 1.6f},
        {"spr_shld_overhand_stab", 0.36f, -1.0f, 0.58f, 1.2f},
        {"spr_shld_hook_stab", 0.70f, -1.0f, 0.95f, 1.9f},
    };
    // The longsword (docs/weapon_styles/01_LONGSWORD.md). [3] a held press,
    // [4] the counter after a parry.
    constexpr AttackMove kLiechtenauerMoves[] = {
        {"ls_lich_zornhau", 0.43f, 0.60f, 0.60f, 1.3f},
        {"ls_lich_zwerchhau", 0.36f, 0.56f, 0.56f, 1.3f},
        {"ls_lich_scheitelhau", 0.50f, -1.0f, 0.72f, 1.5f},
        {"ls_lich_combo", 1.50f, -1.0f, 1.70f, 1.2f},             // three hits, held
        {"ls_lich_krumphau", 0.37f, -1.0f, 0.58f, 1.6f},          // may disarm
    };
    constexpr AttackMove kFioreSwordMoves[] = {
        {"ls_fior_fendente", 0.41f, 0.70f, 0.70f, 1.3f},
        {"ls_fior_boar_thrust", 0.57f, 0.90f, 0.90f, 1.4f},
        {"ls_fior_pommel_throw", 0.51f, -1.0f, 1.30f, 1.5f},      // grabs, then throws
        {"ls_fior_guard_window", 0.30f, -1.0f, 0.50f, 0.0f},      // posta di finestra
        {"ls_fior_cross_disarm", 0.93f, -1.0f, 1.15f, 1.8f},
    };
    constexpr AttackMove kHarnischLongMoves[] = {
        {"ls_lich_zornhau", 0.43f, 0.60f, 0.60f, 1.3f},
        {"ls_lich_zwerchhau", 0.36f, 0.56f, 0.56f, 1.3f},
        {"ls_lich_scheitelhau", 0.50f, -1.0f, 0.72f, 1.5f},
        {"ls_harn_grip_switch", 0.46f, -1.0f, 0.80f, 0.0f},       // to the half-sword
        {"ls_lich_krumphau", 0.37f, -1.0f, 0.58f, 1.6f},
    };
    constexpr AttackMove kHarnischHalfMoves[] = {
        {"ls_harn_thrust", 0.42f, 0.62f, 0.62f, 1.3f},
        {"ls_harn_thrust", 0.42f, 0.62f, 0.62f, 1.3f},
        {"ls_harn_mordhau", 1.03f, -1.0f, 1.60f, 2.0f},           // the crossguard as a hammer
        {"ls_harn_grip_return", 0.30f, -1.0f, 0.80f, 0.0f},
        {"ls_harn_bind_throw", 0.95f, -1.0f, 1.20f, 1.4f},        // a lever throw
    };
    // Twin blades (docs/weapon_styles/05_TWIN_BLADES.md): [3] held (the weave's
    // loop; long and short's trap), [4] the counter.
    constexpr AttackMove kWeaveMoves[] = {
        {"tb_weave_scissor", 0.40f, 0.68f, 0.68f, 1.0f},          // both blades: two hits
        {"tb_weave_scissor", 0.40f, 0.68f, 0.68f, 1.0f},
        {"tb_weave_lunge", 0.60f, -1.0f, 1.10f, 1.3f},
        {"tb_weave_cycle", 0.30f, -1.0f, 0.0f, 0.7f},             // the loop, held
        {"tb_weave_spin", 1.00f, -1.0f, 1.70f, 1.4f},
    };
    constexpr AttackMove kLongShortMoves[] = {
        {"tb_ls_thrust", 0.42f, 0.62f, 0.62f, 1.2f},
        {"tb_ls_close_stab", 0.37f, 0.62f, 0.62f, 1.1f},
        {"tb_ls_trap", 0.60f, -1.0f, 0.90f, 1.3f},                // grabs, disarms
        {"tb_ls_trap", 0.60f, -1.0f, 0.90f, 1.3f},
        {"tb_ls_parry_strike", 0.40f, -1.0f, 0.70f, 1.6f},        // the dagger parries, the sword answers
    };
    // Daggers (06_DAGGERS.md).
    constexpr AttackMove kReverseGripMoves[] = {
        {"dg_rev_slash_combo", 0.25f, -1.0f, 1.10f, 0.55f},       // four hits
        {"dg_rev_hook", 0.35f, 0.80f, 0.80f, 1.0f},
        {"dg_rev_down_stab", 0.42f, -1.0f, 0.65f, 1.4f},
        {"dg_rev_backstab", 0.58f, -1.0f, 0.85f, 1.6f},           // held: behind them (x2 from behind)
        {"dg_rev_hook", 0.35f, -1.0f, 0.80f, 1.2f},
    };
    constexpr AttackMove kDaggerLockMoves[] = {
        {"dg_lock_arm_break", 0.56f, 0.95f, 0.95f, 1.3f},
        {"dg_lock_catch_disarm", 0.62f, 0.95f, 0.95f, 1.0f},
        {"dg_lock_throw", 0.85f, -1.0f, 1.20f, 0.8f},
        {"dg_lock_throw", 0.85f, -1.0f, 1.20f, 0.8f},
        {"dg_lock_catch_disarm", 0.62f, -1.0f, 0.95f, 1.3f},
    };
    constexpr AttackMove kThrownKnifeMoves[] = {
        {"dg_throw_single", 0.30f, 0.50f, 0.50f, 0.8f},
        {"dg_throw_single", 0.30f, 0.50f, 0.50f, 0.8f},
        {"dg_throw_fan", 0.45f, -1.0f, 0.80f, 0.7f},              // three knives
        {"dg_throw_draw", 0.30f, -1.0f, 0.60f, 0.0f},             // knives from the belt
        {"dg_lock_catch_disarm", 0.62f, -1.0f, 0.95f, 1.0f},
    };
    // Fist weapons (07_FIST_WEAPONS.md) and the staff (11_STAFF.md).
    constexpr AttackMove kCaestusMoves[] = {
        {"fst_cae_jab", 0.18f, 0.40f, 0.40f, 0.8f},
        {"fst_cae_cross", 0.32f, 0.62f, 0.62f, 1.3f},             // knocks back
        {"fst_cae_overhand", 0.56f, -1.0f, 0.85f, 1.6f},          // armour, knocks back
        {"fst_cae_ground_slam", 0.78f, -1.0f, 1.25f, 1.4f},       // held: a shockwave round you
        {"fst_cae_cross", 0.32f, -1.0f, 0.62f, 1.6f},
    };
    constexpr AttackMove kPankrationMoves[] = {
        {"fst_pank_strike_combo", 0.30f, 1.75f, 1.75f, 0.7f},     // punch, punch, kick
        {"fst_pank_clinch", 0.34f, 0.70f, 0.70f, 0.0f},           // grabs
        {"fst_pank_hip_throw", 0.88f, -1.0f, 1.15f, 1.2f},        // throws who you hold
        {"fst_pank_knee", 0.30f, -1.0f, 1.00f, 1.0f},             // held: knees, twice
        {"fst_pank_ground_pound", 0.28f, -1.0f, 1.30f, 0.8f},     // three blows
    };
    constexpr AttackMove kFocusMoves[] = {
        {"fst_foc_cast_bolt", 0.34f, 0.58f, 0.58f, 1.0f},         // casts (cast event)
        {"fst_foc_cast_bolt", 0.34f, 0.58f, 0.58f, 1.0f},
        {"fst_foc_palm_strike", 0.28f, -1.0f, 0.60f, 1.0f},       // a blow and a burst
        {"fst_foc_cast_charged", 0.98f, -1.0f, 1.25f, 1.0f},      // held: charges at draw_full
        {"fst_foc_ward", 0.22f, -1.0f, 0.85f, 0.0f},              // the ward: a block
    };
    constexpr AttackMove kQuarterstaffMoves[] = {
        {"stf_qs_overhead", 0.52f, 0.78f, 0.78f, 1.3f},
        {"stf_qs_back_end", 0.52f, 0.80f, 0.80f, 1.3f},
        {"stf_qs_thrust", 0.40f, -1.0f, 0.66f, 1.4f},             // knocks back
        {"stf_qs_block", 0.18f, -1.0f, 0.80f, 0.0f},              // held: the haft across
        {"stf_qs_thrust", 0.40f, -1.0f, 0.66f, 1.6f},
    };
    constexpr AttackMove kBojutsuMoves[] = {
        {"stf_bo_combo", 0.40f, -1.0f, 1.55f, 0.8f},              // three hits
        {"stf_bo_sweep", 0.85f, -1.0f, 1.30f, 1.3f},              // knocks back
        {"stf_bo_vault", 0.70f, -1.0f, 0.95f, 1.4f},
        {"stf_bo_spin", 0.30f, -1.0f, 0.0f, 0.6f},                // held: the loop
        {"stf_bo_sweep", 0.85f, -1.0f, 1.30f, 1.3f},
    };
    constexpr AttackMove kCasterStaffMoves[] = {
        {"stf_cast_bolt", 0.32f, 0.56f, 0.56f, 0.85f},
        {"stf_cast_bolt", 0.32f, 0.56f, 0.56f, 0.85f},
        {"stf_cast_push", 0.71f, -1.0f, 0.97f, 0.97f},             // knocks back
        {"stf_cast_channel", 1.37f, -1.0f, 1.66f, 1.11f},          // held: charges at draw_full
        {"stf_cast_ground", 0.57f, -1.0f, 1.01f, 1.15f},           // an area spell
    };
    // Axes (09_AXES.md) and maces and hammers (10_MACES_AND_HAMMERS.md).
    constexpr AttackMove kDaneAxeMoves[] = {
        {"ax_dane_diagonal", 0.70f, 1.50f, 1.50f, 0.9f},          // two diagonals
        {"ax_dane_overhead", 1.00f, 1.40f, 1.40f, 1.8f},          // armour, knocks back
        {"ax_dane_spin", 0.90f, -1.0f, 1.70f, 1.4f},              // clears a circle
        {"ax_dane_hook_pull", 0.55f, -1.0f, 1.25f, 1.2f},         // held: the beard hooks and pulls
        {"ax_dane_haft_jab", 0.40f, -1.0f, 0.62f, 0.8f},          // knocks back
    };
    constexpr AttackMove kBeardedAxeMoves[] = {
        {"ax_beard_chop", 0.48f, 0.70f, 0.70f, 1.2f},
        {"ax_beard_combo", 0.42f, 1.80f, 1.80f, 0.8f},            // chop, shield punch, chop
        {"ax_beard_hook_chop", 1.08f, -1.0f, 1.30f, 1.5f},        // hooks, then chops
        {"ax_beard_shield_hook", 0.42f, -1.0f, 0.80f, 0.0f},      // held: the shield yanked aside
        {"ax_beard_hook_chop", 1.08f, -1.0f, 1.30f, 1.6f},
    };
    constexpr AttackMove kThrownAxeMoves[] = {
        {"ax_throw", 0.56f, 0.80f, 0.80f, 1.4f},
        {"ax_throw", 0.56f, 0.80f, 0.80f, 1.4f},
        {"ax_throw_charge", 0.56f, -1.0f, 1.15f, 1.5f},           // thrown on the run
        {"ax_throw_charge", 0.56f, -1.0f, 1.15f, 1.5f},
        {"ax_beard_chop", 0.48f, -1.0f, 0.70f, 1.2f},
    };
    constexpr AttackMove kMaceMoves[] = {
        {"mh_mace_strike", 0.44f, 0.64f, 0.64f, 1.1f},
        {"mh_mace_backhand", 0.46f, 0.66f, 0.66f, 1.1f},
        {"mh_mace_stun_blow", 0.78f, -1.0f, 1.10f, 1.5f},         // stuns
        {"mh_mace_stun_blow", 0.78f, -1.0f, 1.10f, 1.5f},
        {"mh_mace_backhand", 0.46f, -1.0f, 0.66f, 1.3f},
    };
    constexpr AttackMove kPollaxeMoves[] = {
        {"mh_poll_top_thrust", 0.40f, 0.66f, 0.66f, 1.2f},
        {"mh_poll_hammer", 0.85f, 1.30f, 1.30f, 1.7f},            // armour, knocks back
        {"mh_poll_hook", 0.55f, -1.0f, 1.20f, 1.2f},              // grabs
        {"mh_poll_haft_block", 0.18f, -1.0f, 0.80f, 0.0f},        // held: the haft takes the blow
        {"mh_poll_butt_jab", 0.40f, -1.0f, 0.62f, 1.1f},
    };
    constexpr AttackMove kGreatHammerMoves[] = {
        {"mh_great_swing", 1.10f, 1.90f, 1.90f, 1.9f},            // armour, knocks back
        {"mh_great_slam", 1.05f, -1.0f, 1.70f, 2.2f},             // a shockwave
        {"mh_great_spin", 0.95f, -1.0f, 1.95f, 1.6f},
        {"mh_great_slam", 1.05f, -1.0f, 1.70f, 2.2f},
        {"mh_great_swing", 1.10f, -1.0f, 1.90f, 1.9f},
    };
    // The katana (04_KATANA.md) and the chakram (08_CHAKRAM.md).
    constexpr AttackMove kIaiMoves[] = {
        {"kat_iai_nukitsuke", 0.30f, 0.70f, 0.70f, 1.6f},         // the draw-cut (from the scabbard)
        {"kat_iai_kirioroshi", 0.52f, 0.80f, 0.80f, 1.5f},
        {"kat_iai_chiburi", 0.20f, -1.0f, 0.80f, 0.0f},           // the flick; the return follows
        {"kat_iai_ready", 0.40f, -1.0f, 1.00f, 0.0f},             // held: still, charging the draw
        {"kat_iai_noto", 1.30f, -1.0f, 1.40f, 0.0f},              // the return to the scabbard
    };
    constexpr AttackMove kKenjutsuMoves[] = {
        {"kat_ken_kesa_giri", 0.50f, 0.74f, 0.74f, 1.3f},
        {"kat_ken_kiri_age", 0.50f, 0.74f, 0.74f, 1.3f},
        {"kat_ken_tsuki", 0.36f, -1.0f, 0.62f, 1.4f},
        {"kat_ken_stance_jodan", 0.45f, -1.0f, 0.60f, 0.0f},      // held: up to jodan
        {"kat_ken_combo", 0.44f, -1.0f, 1.70f, 1.1f},             // kesa, kiri-age, tsuki
    };
    constexpr AttackMove kNihangMoves[] = {
        {"chk_nih_flat_throw", 0.36f, 0.55f, 0.55f, 1.2f},
        {"chk_nih_flat_throw", 0.36f, 0.55f, 0.55f, 1.2f},
        {"chk_nih_double", 0.64f, -1.0f, 0.85f, 1.1f},            // both rings
        {"chk_nih_finger_spin", 0.98f, -1.0f, 1.10f, 1.4f},       // held: spun up, charging
        {"chk_nih_double", 0.64f, -1.0f, 0.85f, 1.1f},
    };
    constexpr AttackMove kHeldRingMoves[] = {
        {"chk_held_slash_combo", 0.25f, 1.20f, 1.20f, 0.8f},      // three slashes
        {"chk_held_throw_close", 0.40f, 0.60f, 0.60f, 1.2f},
        {"chk_held_slash_combo", 0.25f, -1.0f, 1.20f, 0.8f},
        {"chk_held_parry", 0.15f, -1.0f, 0.55f, 0.0f},            // held: the blade caught in the ring
        {"chk_held_parry", 0.15f, -1.0f, 0.55f, 0.0f},
    };
    enum Moveset { ONE_HANDED_SET, TWO_HANDED_SET, UNARMED_SET, BOW_SET,
                   MONTANTE_SET, ZW_LONG_SET, ZW_HALF_SET, SP_HEAD_SET, SP_IRON_SET,
                   SS_BUCK_SET, SS_WALL_SET, SS_ROUND_SET, BOW_HORSE_SET, BOW_LONG_SET, BOW_KYU_SET,
                   SPR_QIANG_SET, SPR_FIOR_SET, SPR_SHLD_SET, LS_LICH_SET, LS_FIOR_SET, LS_HARN_SET, LS_HALF_SET,
                   TB_WEAVE_SET, TB_LS_SET, DG_REV_SET, DG_LOCK_SET, DG_THROW_SET,
                   FST_CAE_SET, FST_PANK_SET, FST_FOC_SET, STF_QS_SET, STF_BO_SET, STF_CAST_SET,
                   AX_DANE_SET, AX_BEARD_SET, AX_THROW_SET, MH_MACE_SET, MH_POLL_SET, MH_GREAT_SET,
                   KAT_IAI_SET, KAT_KEN_SET, CHK_NIH_SET, CHK_HELD_SET };
    constexpr int kLastSet = CHK_HELD_SET;
    constexpr int kRings = 2;                    // chakram carried
    constexpr int kRingBounces = 2;              // a thrown ring strikes up to three in turn, then comes back
    constexpr float kIaiChargeMax = 1.0f;        // a held iai draw adds up to this much (at 1.5 s)
    constexpr int kThrowingAxes = 3;            // thrown axes on the belt
    constexpr float kBluntLands = 0.7f;         // a blunt blow lands at least this much through armour
    constexpr float kStunSeconds = 2.0f;
    constexpr float kForceMana = 6.0f;          // a weapon's cast with no spell to hand: raw force
    constexpr float kWeaponBlockShare = 0.7f;   // a staff's haft or a ward takes this much of a blow
    constexpr int kKnives = 8;                   // thrown knives on the belt
    constexpr float kBackstabBonus = 2.0f;       // a stab from behind
    constexpr float kChainBonus = 0.1f;          // Liechtenauer: each hit chained without a gap adds this (up to 3)
    constexpr float kThrowDistance = 3.0f;       // a thrown enemy lands this far away
    constexpr float kSpearReach = 1.8f;          // a spear's strike zone reaches this much further
    constexpr float kThrowRange = 5.0f;          // a tap at a target further than this throws the spear
    constexpr int kQuiverSize = 24;              // arrows; out of a fight it fills one every half second
    constexpr float kVolleyRadius = 2.5f;        // a longbow volley lands on everyone this close to the target
    constexpr float kBashRange = 1.3f;           // closer than this (a foe right on you), a tap strikes with the bow
    // How much of a blow from the front a raised shield takes, and what each blocked blow costs.
    constexpr float kBlockShare[] = {0.0f, 0.5f, 0.85f, 0.7f};   // (none), buckler, scutum, round shield
    constexpr float kBlockStamina = 8.0f;
    constexpr float kBlockHoldSeconds = 0.3f;   // the press held this long raises the shield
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
            case SS_BUCK_SET:    return kBucklerMoves;
            case SS_WALL_SET:    return kShieldWallMoves;
            case SS_ROUND_SET:   return kRoundShieldMoves;
            case BOW_HORSE_SET:  return kHorseBowMoves;
            case BOW_LONG_SET:   return kLongBowMoves;
            case BOW_KYU_SET:    return kKyudoMoves;
            case SPR_QIANG_SET:  return kQiangMoves;
            case SPR_FIOR_SET:   return kFioreSpearMoves;
            case SPR_SHLD_SET:   return kSpearShieldMoves;
            case LS_LICH_SET:    return kLiechtenauerMoves;
            case LS_FIOR_SET:    return kFioreSwordMoves;
            case LS_HARN_SET:    return kHarnischLongMoves;
            case LS_HALF_SET:    return kHarnischHalfMoves;
            case TB_WEAVE_SET:   return kWeaveMoves;
            case TB_LS_SET:      return kLongShortMoves;
            case DG_REV_SET:     return kReverseGripMoves;
            case DG_LOCK_SET:    return kDaggerLockMoves;
            case DG_THROW_SET:   return kThrownKnifeMoves;
            case FST_CAE_SET:    return kCaestusMoves;
            case FST_PANK_SET:   return kPankrationMoves;
            case FST_FOC_SET:    return kFocusMoves;
            case STF_QS_SET:     return kQuarterstaffMoves;
            case STF_BO_SET:     return kBojutsuMoves;
            case STF_CAST_SET:   return kCasterStaffMoves;
            case AX_DANE_SET:    return kDaneAxeMoves;
            case AX_BEARD_SET:   return kBeardedAxeMoves;
            case AX_THROW_SET:   return kThrownAxeMoves;
            case MH_MACE_SET:    return kMaceMoves;
            case MH_POLL_SET:    return kPollaxeMoves;
            case MH_GREAT_SET:   return kGreatHammerMoves;
            case KAT_IAI_SET:    return kIaiMoves;
            case KAT_KEN_SET:    return kKenjutsuMoves;
            case CHK_NIH_SET:    return kNihangMoves;
            case CHK_HELD_SET:   return kHeldRingMoves;
            default:             return kOneHandedMoves;
        }
    }
    bool isGsSet(int set) { return set >= MONTANTE_SET; }
    int movesIn(int set) { return isGsSet(set) || set == ONE_HANDED_SET ? 5 : 4; }
    constexpr int kComboLength = 3;
    // The starting sword's combo is four taps: its fourth (the flat slice) sits after the held move, at [4].
    int comboLengthOf(int set) { return set == ZW_LONG_SET ? 2 : set == ONE_HANDED_SET ? 4 : kComboLength; }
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
    constexpr float kSwipeTrailSeconds = 0.22f;   // a clean line behind the blade (0.3 until 15 Dec 2026)
    constexpr float kCampDrawDistance = 18.0f;
    constexpr float kFigureDrawDistance = 32.0f;   // the den's people, seen down the ravine
    constexpr float kComboGrace = 0.5f;
    constexpr float kNotoVulnerable = 1.5f;   // blows taken while the katana goes back in its saya
    constexpr int kHeavyMove = 3;
    // The move a combo goes on to, and whether a move is one of a combo's taps (not the held one or a counter).
    inline int comboNext(int set, int move) { return set == ONE_HANDED_SET && move + 1 == kHeavyMove ? kExtraMove : move + 1; }
    inline bool isComboTap(int set, int move) { return move >= 0 && (move < kHeavyMove || (set == ONE_HANDED_SET && move == kExtraMove)); }
    constexpr float kBowRange = 26.0f;
    constexpr float kLockOnRange = 18.0f;      // attacks and casts lock onto enemies this close
    constexpr float kLockSideShare = 0.62f, kLockBackShare = 0.5f;   // locked on: of a run, going round the target, and back from it
    constexpr float kLockCameraTurnRate = 4.0f;   // and the camera keeps up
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
        int hand = 0;   // where the spell leaves: 0 the left hand, 1 the right, 2 both, 3 the staff's head
    };
    constexpr CastStep kCastCombo[] = {
            {"cast",  0.62f, 0.80f, 0.85f, 1.0f, 1.0f},   // Mage Spell Cast: quick off-hand flick
            {"cast2", 1.42f, 1.75f, 1.85f, 1.5f, 1.2f},   // lunging two-handed push
            {"cast3", 1.67f, -1.0f, 2.00f, 1.3f, 1.6f},   // finisher: gathers low, rises, releases
    };
    // Fire's casts are punches (tools/warden/mag_styles.py; docs/CINEMATIC.md section I). The spell
    // leaves as the fist lands (between the clip's hit_open and hit_close). Ember Spark has a combo
    // of three; its shares keep the old combo's damage a second (3.8 over 4.0 s standing, 3.5 s
    // moving; now 2.2 over 2.4 and 2.0 s). Every bigger spell has its own blow, its wind-up longer
    // the bigger it is, its share its time to the next cast (the ultimate, charged by kills: 1).
    constexpr CastStep kFireSpark[] = {
            {"mag_fire_jab", 0.28f, 0.49f, 0.49f, 1.0f, 0.58f},
            {"mag_fire_hook", 0.36f, 0.58f, 0.58f, 1.0f, 0.65f},
            {"mag_fire_drive", 0.51f, -1.0f, 0.83f, 1.0f, 0.90f},
    };
    constexpr CastStep kFireLash[] = {{"mag_fire_lash", 0.42f, 0.82f, 0.82f, 1.0f, 0.84f}};
    constexpr CastStep kFireRise[] = {{"mag_fire_rise", 0.61f, 1.01f, 1.01f, 1.0f, 1.03f}};
    constexpr CastStep kFireSweep[] = {{"mag_fire_sweep", 0.88f, 1.29f, 1.29f, 1.0f, 1.27f}};
    constexpr CastStep kFireCataclysm[] = {{"mag_fire_cataclysm", 1.11f, -1.0f, 1.71f, 1.0f, 1.00f}};

    // Empty-handed: either fist, or both (the same times and shares).
    constexpr CastStep kBareSpark[] = {
            {"mag_fire_jab", 0.28f, 0.49f, 0.49f, 1.0f, 0.58f, 0},
            {"mag_fire_cross", 0.30f, 0.53f, 0.53f, 1.0f, 0.59f, 1},
            {"mag_fire_twin", 0.60f, -1.0f, 0.87f, 1.0f, 0.94f, 2},
    };
    constexpr CastStep kBareRise[] = {{"mag_fire_rise2", 0.77f, 1.10f, 1.10f, 1.0f, 1.12f, 2}};
    constexpr CastStep kBareSweep[] = {{"mag_fire_sweep2", 0.95f, 1.45f, 1.45f, 1.0f, 1.43f, 2}};
    constexpr CastStep kBareCataclysm[] = {{"mag_fire_cataclysm2", 2.31f, -1.0f, 2.65f, 1.0f, 1.00f, 2}};
    // With a staff in hand every element is cast from its head: the caster's staff's own clips under
    // other names (Renderer.cpp's kPlayerClips), so a cast isn't taken for one of its blows. The
    // shares keep the shared combo's damage a second (2.5 over 2.7 s standing, 2.3 s moving).
    constexpr CastStep kStaffSpark[] = {
            {"mag_staff_bolt", 0.32f, 0.56f, 0.56f, 1.0f, 0.64f, 3},
            {"mag_staff_bolt", 0.32f, 0.56f, 0.56f, 1.0f, 0.64f, 3},
            {"mag_staff_push", 0.71f, -1.0f, 0.97f, 1.0f, 0.97f, 3},
    };
    constexpr CastStep kStaffPush[] = {{"mag_staff_push", 0.71f, 0.97f, 0.97f, 1.0f, 0.97f, 3}};
    constexpr CastStep kStaffGround[] = {{"mag_staff_ground", 0.57f, 1.01f, 1.01f, 1.0f, 1.06f, 3}};
    constexpr CastStep kStaffChannel[] = {{"mag_staff_channel", 1.37f, 1.66f, 1.66f, 1.0f, 1.55f, 3}};
    constexpr CastStep kStaffUltimate[] = {{"mag_staff_channel", 1.37f, -1.0f, 1.66f, 1.0f, 1.00f, 3}};
    // Each element's second to fourth spells their own move from the staff (14 Dec 2026), the motions of
    // the empty hands' (the first spell's combo and the ultimate stay the staff's own). Times from moves.py.
    constexpr CastStep kStaffSweep[] = {{"mag_staff_sweep", 0.40f, 0.76f, 0.76f, 1.0f, 0.76f, 3}};
    constexpr CastStep kStaffRise[] = {{"mag_staff_rise", 0.61f, 1.01f, 1.01f, 1.0f, 1.01f, 3}};
    constexpr CastStep kStaffCircle[] = {{"mag_staff_circle", 0.88f, 1.29f, 1.29f, 1.0f, 1.29f, 3}};
    constexpr CastStep kStaffCut[] = {{"mag_staff_cut", 0.58f, 0.87f, 0.87f, 1.0f, 0.87f, 3}};
    constexpr CastStep kStaffSpin[] = {{"mag_staff_spin", 0.78f, 1.16f, 1.16f, 1.0f, 1.16f, 3}};
    constexpr CastStep kStaffFlurry[] = {{"mag_staff_flurry", 1.50f, 1.76f, 1.76f, 1.0f, 1.76f, 3}};
    constexpr CastStep kStaffThrust[] = {{"mag_staff_thrust", 0.88f, 1.26f, 1.26f, 1.0f, 1.26f, 3}};
    constexpr CastStep kStaffLeap[] = {{"mag_staff_leap", 1.45f, 1.90f, 1.90f, 1.0f, 1.90f, 3}};

    // Each spell its own move (14 Dec 2026; one combo per element from 29 Nov, kCastCombo before that):
    // the first spell a combo of three (water: jet, jet, push; wind: three cutting sweeps; earth: a pitch,
    // an over-arm hurl, a stone scooped up and thrown), then the second (Tidal Slash a sweep, Wind Blade a
    // turning cut, Rockslide a shove), third (Maelstrom circled, Cyclone a spin, Quake Fist a slam), fourth
    // (Tsunami heaved up from a crouch, Tempest a flurry, Tectonic Slam leapt into) and the ultimate. Times
    // from moves.py. Armed, the left hand's; empty-handed, the hand the move uses. A combo blow's share
    // follows its time to the next cast, so the damage a second holds.
    constexpr CastStep kWaterFirst[] = {
            {"mag_water_a", 0.28f, 0.49f, 0.49f, 1.0f, 0.55f, 0},
            {"mag_water_b", 0.30f, 0.53f, 0.53f, 1.0f, 0.62f, 0},
            {"mag_water_c", 0.67f, -1.0f, 0.99f, 1.0f, 1.03f, 0},
    };
    constexpr CastStep kWaterSecond[] = {{"mag_water_bolt", 0.40f, 0.76f, 0.76f, 1.0f, 0.76f, 0}};
    constexpr CastStep kWaterWide[] = {{"mag_water_wide", 0.88f, 1.29f, 1.29f, 1.0f, 1.29f, 0}};
    constexpr CastStep kWaterWave[] = {{"mag_water_wave", 1.01f, 1.41f, 1.41f, 1.0f, 1.41f, 0}};
    constexpr CastStep kWaterUlt[] = {{"mag_water_ult", 1.38f, -1.0f, 2.12f, 1.0f, 1.00f, 0}};
    constexpr CastStep kBareWaterFirst[] = {
            {"mag_water_a", 0.28f, 0.49f, 0.49f, 1.0f, 0.55f, 0},
            {"mag_water_b2", 0.30f, 0.53f, 0.53f, 1.0f, 0.62f, 1},
            {"mag_water_c2", 0.67f, -1.0f, 0.99f, 1.0f, 1.03f, 2},
    };
    constexpr CastStep kBareWaterSecond[] = {{"mag_water_bolt2", 0.40f, 0.76f, 0.76f, 1.0f, 0.76f, 1}};
    constexpr CastStep kBareWaterWide[] = {{"mag_water_wide2", 0.88f, 1.29f, 1.29f, 1.0f, 1.29f, 1}};
    constexpr CastStep kBareWaterWave[] = {{"mag_water_wave2", 1.01f, 1.41f, 1.41f, 1.0f, 1.41f, 2}};
    constexpr CastStep kBareWaterUlt[] = {{"mag_water_ult2", 1.38f, -1.0f, 2.12f, 1.0f, 1.00f, 2}};
    constexpr CastStep kWindFirst[] = {
            {"mag_wind_a", 0.27f, 0.44f, 0.44f, 1.0f, 0.50f, 0},
            {"mag_wind_b", 0.36f, 0.53f, 0.53f, 1.0f, 0.62f, 0},
            {"mag_wind_c", 0.30f, -1.0f, 0.54f, 1.0f, 0.58f, 0},
    };
    constexpr CastStep kWindSecond[] = {{"mag_wind_bolt", 0.58f, 0.87f, 0.87f, 1.0f, 0.87f, 0}};
    constexpr CastStep kWindWide[] = {{"mag_wind_wide", 0.78f, 1.16f, 1.16f, 1.0f, 1.16f, 0}};
    constexpr CastStep kWindWave[] = {{"mag_wind_wave", 0.64f, 0.92f, 0.92f, 1.0f, 0.92f, 0}};
    constexpr CastStep kWindUlt[] = {{"mag_wind_ult", 1.52f, -1.0f, 1.95f, 1.0f, 1.00f, 0}};
    constexpr CastStep kBareWindFirst[] = {
            {"mag_wind_a", 0.27f, 0.44f, 0.44f, 1.0f, 0.50f, 0},
            {"mag_wind_b2", 0.36f, 0.53f, 0.53f, 1.0f, 0.62f, 1},
            {"mag_wind_c2", 0.30f, -1.0f, 0.54f, 1.0f, 0.58f, 1},
    };
    constexpr CastStep kBareWindSecond[] = {{"mag_wind_bolt2", 0.58f, 0.87f, 0.87f, 1.0f, 0.87f, 1}};
    constexpr CastStep kBareWindWide[] = {{"mag_wind_wide2", 0.78f, 1.16f, 1.16f, 1.0f, 1.16f, 1}};
    constexpr CastStep kBareWindWave[] = {{"mag_wind_wave2", 0.64f, 0.92f, 0.92f, 1.0f, 0.92f, 2}};
    constexpr CastStep kBareWindUlt[] = {{"mag_wind_ult2", 1.52f, -1.0f, 1.95f, 1.0f, 1.00f, 2}};
    constexpr CastStep kEarthFirst[] = {
            {"mag_earth_a", 0.42f, 0.62f, 0.62f, 1.0f, 0.68f, 0},
            {"mag_earth_b", 0.42f, 0.62f, 0.62f, 1.0f, 0.71f, 0},
            {"mag_earth_c", 0.98f, -1.0f, 1.26f, 1.0f, 1.30f, 0},
    };
    constexpr CastStep kEarthSecond[] = {{"mag_earth_bolt", 0.88f, 1.26f, 1.26f, 1.0f, 1.26f, 0}};
    constexpr CastStep kEarthWide[] = {{"mag_earth_wide", 0.63f, 1.06f, 1.06f, 1.0f, 1.06f, 0}};
    constexpr CastStep kEarthWave[] = {{"mag_earth_wave", 1.45f, 1.90f, 1.90f, 1.0f, 1.90f, 0}};
    constexpr CastStep kEarthUlt[] = {{"mag_earth_ult", 1.38f, -1.0f, 2.02f, 1.0f, 1.00f, 0}};
    constexpr CastStep kBareEarthFirst[] = {
            {"mag_earth_a", 0.42f, 0.62f, 0.62f, 1.0f, 0.68f, 0},
            {"mag_earth_b2", 0.42f, 0.62f, 0.62f, 1.0f, 0.71f, 1},
            {"mag_earth_c2", 0.86f, -1.0f, 1.15f, 1.0f, 1.19f, 1},
    };
    constexpr CastStep kBareEarthSecond[] = {{"mag_earth_bolt2", 0.50f, 0.81f, 0.81f, 1.0f, 0.81f, 2}};
    constexpr CastStep kBareEarthWide[] = {{"mag_earth_wide2", 0.63f, 1.06f, 1.06f, 1.0f, 1.06f, 1}};
    constexpr CastStep kBareEarthWave[] = {{"mag_earth_wave2", 1.45f, 1.90f, 1.90f, 1.0f, 1.90f, 1}};
    constexpr CastStep kBareEarthUlt[] = {{"mag_earth_ult2", 1.38f, -1.0f, 2.02f, 1.0f, 1.00f, 2}};

    // Wards (docs/CINEMATIC.md section N): raised with the element's own forward finisher, and the
    // shield forms where its circle stood. Fire drives a punch through it, water pours it out, wind
    // whips it round, earth stomps the wall up; a mage's staff pushes it out from its head. They
    // don't chain. (Hidden magic is raised with its first parent's: Simulation::queueWard.)
    constexpr CastStep kWardFire[] = {{"mag_fire_drive", 0.51f, -1.0f, 0.83f, 1.0f, 1.0f, 0}};
    constexpr CastStep kWardFireBare[] = {{"mag_fire_twin", 0.60f, -1.0f, 0.87f, 1.0f, 1.0f, 2}};
    constexpr CastStep kWardWater[] = {{"mag_water_c", 0.67f, -1.0f, 0.99f, 1.0f, 1.0f, 0}};
    constexpr CastStep kWardWaterBare[] = {{"mag_water_c2", 0.67f, -1.0f, 0.99f, 1.0f, 1.0f, 2}};
    constexpr CastStep kWardWind[] = {{"mag_wind_c", 0.30f, -1.0f, 0.54f, 1.0f, 1.0f, 0}};
    constexpr CastStep kWardWindBare[] = {{"mag_wind_c2", 0.30f, -1.0f, 0.54f, 1.0f, 1.0f, 1}};
    constexpr CastStep kWardEarth[] = {{"mag_earth_wide", 0.63f, -1.0f, 1.06f, 1.0f, 1.0f, 0}};
    constexpr CastStep kWardEarthBare[] = {{"mag_earth_wide2", 0.63f, -1.0f, 1.06f, 1.0f, 1.0f, 1}};
    constexpr CastStep kWardStaff[] = {{"mag_staff_push", 0.71f, -1.0f, 0.97f, 1.0f, 1.0f, 3}};
    constexpr CastStep kWardPlain[] = {{"cast", 0.62f, -1.0f, 0.85f, 1.0f, 1.0f}};

    // What's in the hands as a cast starts.
    enum CastHands { CAST_ARMED, CAST_BARE, CAST_STAFF };
    // The casts a spell is thrown with: the staff's, its element's own, or the shared three.
    struct CastSet { const CastStep* steps; int count; };
    CastSet castSetFor(Element element, int tier, int hands) {
        if (hands == CAST_STAFF) {
            // second (BOLT), third (SPIKES/SPEARS), fourth (WAVE/NOVA) spells: the element's own motions
            const CastStep* own[4][3] = {
                    {kStaffSweep, kStaffRise, kStaffCircle},      // fire: Flame Lash, Cinderstorm, Pyroclasm
                    {kStaffSweep, kStaffCircle, kStaffChannel},   // water: Tidal Slash, Maelstrom, Tsunami Surge
                    {kStaffCut, kStaffSpin, kStaffFlurry},        // wind: Wind Blade, Cyclone Burst, Tempest Fury
                    {kStaffThrust, kStaffGround, kStaffLeap}};    // earth: Rockslide, Quake Fist, Tectonic Slam
            int e = element == Element::FIRE ? 0 : element == Element::WATER ? 1 : element == Element::WIND ? 2 : element == Element::EARTH ? 3 : -1;
            SpellTier t = (SpellTier) tier;
            int slot = t == SpellTier::BOLT ? 0 : (t == SpellTier::SPIKES || t == SpellTier::SPEARS) ? 1 : (t == SpellTier::WAVE || t == SpellTier::NOVA) ? 2 : -1;
            if (e >= 0 && slot >= 0) return {own[e][slot], 1};
        }
        if (hands == CAST_STAFF) switch ((SpellTier) tier) {
            case SpellTier::BULLET: return {kStaffSpark, 3};
            case SpellTier::BOLT: return {kStaffPush, 1};
            case SpellTier::SPIKES: case SpellTier::SPEARS: return {kStaffGround, 1};
            case SpellTier::ULTIMATE: return {kStaffUltimate, 1};
            default: return {kStaffChannel, 1};
        }
        if (element == Element::FIRE && hands == CAST_BARE) switch ((SpellTier) tier) {
            case SpellTier::BULLET: return {kBareSpark, 3};
            case SpellTier::SPIKES: case SpellTier::SPEARS: return {kBareRise, 1};
            case SpellTier::WAVE: case SpellTier::NOVA: return {kBareSweep, 1};
            case SpellTier::ULTIMATE: return {kBareCataclysm, 1};
            default: break;   // the lash is one-handed either way
        }
        if (element == Element::FIRE) switch ((SpellTier) tier) {
            case SpellTier::BULLET: return {kFireSpark, 3};
            case SpellTier::BOLT: return {kFireLash, 1};
            case SpellTier::SPIKES: case SpellTier::SPEARS: return {kFireRise, 1};
            case SpellTier::WAVE: case SpellTier::NOVA: return {kFireSweep, 1};
            case SpellTier::ULTIMATE: return {kFireCataclysm, 1};
            default: break;
        }
        const bool bare = hands == CAST_BARE;
        // Each spell its own move (Cameron, 14 Dec 2026: the moves didn't match the spells' names).
        auto of = [&](const CastStep* first, const CastStep* second, const CastStep* wide, const CastStep* wave, const CastStep* ult) -> CastSet {
            switch ((SpellTier) tier) {
                case SpellTier::BULLET: return {first, 3};
                case SpellTier::BOLT: return {second, 1};
                case SpellTier::SPIKES: case SpellTier::SPEARS: return {wide, 1};
                case SpellTier::WAVE: case SpellTier::NOVA: return {wave, 1};
                case SpellTier::ULTIMATE: return {ult, 1};
                default: return {kCastCombo, 3};
            }
        };
        if (element == Element::WATER) return bare ? of(kBareWaterFirst, kBareWaterSecond, kBareWaterWide, kBareWaterWave, kBareWaterUlt)
                                        : of(kWaterFirst, kWaterSecond, kWaterWide, kWaterWave, kWaterUlt);
        if (element == Element::WIND) return bare ? of(kBareWindFirst, kBareWindSecond, kBareWindWide, kBareWindWave, kBareWindUlt)
                                       : of(kWindFirst, kWindSecond, kWindWide, kWindWave, kWindUlt);
        if (element == Element::EARTH) return bare ? of(kBareEarthFirst, kBareEarthSecond, kBareEarthWide, kBareEarthWave, kBareEarthUlt)
                                        : of(kEarthFirst, kEarthSecond, kEarthWide, kEarthWave, kEarthUlt);
        return {kCastCombo, 3};
    }
    // The cast a ward of `element` (one of the four, or anything else for the plain one) is raised with.
    CastSet wardCastFor(Element element, int hands) {
        const bool bare = hands == CAST_BARE;
        if (hands == CAST_STAFF) return {kWardStaff, 1};
        switch (element) {
            case Element::FIRE: return {bare ? kWardFireBare : kWardFire, 1};
            case Element::WATER: return {bare ? kWardWaterBare : kWardWater, 1};
            case Element::WIND: return {bare ? kWardWindBare : kWardWind, 1};
            case Element::EARTH: return {bare ? kWardEarthBare : kWardEarth, 1};
            default: return {kWardPlain, 1};
        }
    }

    bool isCastClip(const std::string& clip) {
        return clip == "cast" || clip == "cast2" || clip == "cast3" || clip.rfind("mag_", 0) == 0;
    }

    bool isAttackClip(const std::string& clip) {
        if (clip.empty()) return false;
        for (int set = 0; set <= kLastSet; set++)
            for (int k = 0; k < movesIn(set); k++) if (clip == movesOf(set)[k].clip) return true;
        // Clips a tap plays in place of the moveset's own (Simulation::startMove's override):
        // the spear's throw at range, the horse archer's shots on the move.
        return clip.rfind("gs_mt_cycle", 0) == 0 || clip == "bow_aim_walk" || clip == "spr_throw" ||
               clip == "bow_horse_run_shot" || clip == "bow_horse_back_shot";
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

#endif // RIFTS_SIMSHARED_H
