#ifndef RIFTS_SIMULATION_H
#define RIFTS_SIMULATION_H

// The game's rules, with no drawing in them (BUILD_ORDER.md step 2): the
// player's movement and moves, the enemies and their AI, strikes, damage,
// projectiles, spawning, death and the story's events. A server can run this
// without a screen; the Renderer derives from it and draws what it holds.
//
// What it needs from the drawing side comes through the hooks at the bottom
// (the skeletons it times moves by, the ground's height, the world's build);
// what it shows comes out as FxEvents (sparks, impacts, dust, loot) and Sfx
// ids, which the Renderer plays.
//
// Still to move here (the next pass): story pacing (updateStory, the story
// groups) and the camp, which still pose their people for drawing as they go.

#include <atomic>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

#include "EnemySkills.h"
#include "GameEnums.h"
#include "Monster.h"
#include "SkeletalModel.h"
#include "Item.h"
#include "Character.h"
#include "Camp.h"
#include "StoryDirector.h"
#include "Tutorial.h"
#include "UltCharge.h"
#include "WorldSystem.h"
#include "DungeonStages.h"
#include "RiftRuns.h"
#include "LootSystem.h"
#include "Legendary.h"
#include "LegendaryItems.h"

enum class GameState { BASE, COMBAT };

// Cinematic sword timing and hit beats on (docs/CINEMATIC.md); debug: --ez cine false.
inline std::atomic<bool> gCineOn{true};
// Debug: the race every new wave is made of (MonsterRace ordinal), -1 as the land decides.
inline std::atomic<int> gDebugRace{-1};

class Simulation {
public:
    Simulation();
    virtual ~Simulation() = default;

    // One step of the world, deltaTime seconds (0 while paused).
    void step(float deltaTime);

    void spawnMonster();
    void handleAttack(bool isHeavy, long long durationMs);
    // The attack button going down (true) or up: the montante keeps its
    // figure-eight going while it's held.
    void handleAttackHold(bool down);
    // The greatsword's fighting style (GsStyle), from the pause menu.
    void setGreatswordStyle(int style);
    // Any weapon's style (UI thread): the kind in hand, and its style.
    int heldWeaponKind() const {
        auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
        return w ? (int) w->getWeaponKind() : 0;
    }
    void setFightingStyle(int kind, int style) {
        if (!player_) return;
        if (kind == (int) WeaponKind::GREATSWORD) { setGreatswordStyle(style); return; }
        player_->setFightingStyle((WeaponKind) kind, style);
    }
    int fightingStyle(int kind) const { return player_ ? player_->getFightingStyle((WeaponKind) kind) : 0; }
    int greatswordStyle() const;

    // Autosave: the game asks for a save at good moments (a quest handed in,
    // a journey, a forging, a level) and every kAutosaveSeconds; the UI
    // thread polls pollAutosave(), which says yes once it's also safe (no
    // fight on, no scene playing, alive) and clears the request.
    static constexpr float kAutosaveSeconds = 180.0f;
    void requestAutosave() { autosaveWanted_.store(true); }
    int worldZone() const { return worldZone_; }   // the ground that's built (ambience follows it)
    // Which music fits (Music.kt; set each frame in the fight update): the ground's
    // own (by worldZone), a fight, a boss, underground, or the Horizon Camp.
    static constexpr int kMusicGround = 0, kMusicBattle = 1, kMusicBoss = 2, kMusicUnder = 3, kMusicCamp = 4;
    int musicCue() const { return musicCue_.load(); }
    std::atomic<int> musicCue_{kMusicGround};
    // Sound: the render thread queues effects (Sfx ids, Kotlin's Sfx.kt has
    // the same list); the UI thread drains them and plays them.
    // GAMEPLAY_UPGRADE_1 step 3 appended everything from SFX_SWING_LIGHT on (keep the order in Sfx.kt).
    enum Sfx { SFX_SWING, SFX_SWING_HEAVY, SFX_HIT, SFX_HIT_HEAVY, SFX_ENEMY_DIE, SFX_HURT, SFX_BLOCK, SFX_PARRY,
               SFX_DODGE, SFX_SPELL, SFX_LEVEL_UP, SFX_QUEST, SFX_COIN,
               SFX_SWING_LIGHT, SFX_SWING_BLUNT, SFX_SWING_AXE, SFX_IMPACT_BLADE, SFX_IMPACT_BLUNT, SFX_IMPACT_AXE,
               SFX_CLANG, SFX_BOW, SFX_CARBINE, SFX_CARBINE_CHARGED, SFX_CHEST, SFX_DOOR, SFX_GATE, SFX_PICK,
               SFX_HARVEST, SFX_BLIP, SFX_PICKUP, SFX_MENU_OPEN, SFX_MENU_CLOSE, SFX_ERROR, SFX_WOLF_GROWL,
               SFX_WOLF_HOWL, SFX_WOLF_YELP, SFX_DOGS, SFX_KOBOLD, SFX_LIZARD, SFX_ORC, SFX_BEAST, SFX_RIFT_OPEN,
               SFX_RIFT_CLOSE, SFX_STEP_STUBBLE, SFX_STEP_GRASS, SFX_STEP_DIRT, SFX_STEP_STONE, SFX_STEP_WOOD,
               SFX_STEP_METAL,
               SFX_CRUMBLE,     // DIALOGUE_AND_STANDING: a soulless creature going to ash
               SFX_THUD };      // cinematic combat B: a launched body slammed into the ground
    // Queued as id | gain << 8 | pan << 16 (gain 0..255, pan 0 left .. 255 right).
    void playSfx(int id) { pushSfx(id, 255, 128); }
    // At a place in the world: quieter with distance, panned to its side of the camera.
    void playSfxAt(int id, const Vector3& at, float level = 1.0f, float far = 45.0f) {
        float dx = at.x - playerPos_.x, dz = at.z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
        const float ref = 4.0f;
        if (d > far) return;
        float g = level * (d <= ref ? 1.0f : ref / d) * std::min(1.0f, (far - d) / 10.0f);
        float rx = cosf(camYawRad_), rz = -sinf(camYawRad_);   // the camera's right, on the ground
        float pan = d > 0.01f ? (dx * rx + dz * rz) / d * std::min(1.0f, d / 3.0f) : 0.0f;
        pushSfx(id, (int) (std::clamp(g, 0.0f, 1.0f) * 255.0f), (int) ((pan * 0.5f + 0.5f) * 255.0f));
    }
    void pushSfx(int id, int gain, int pan) {
        if (gain <= 3) return;
        std::lock_guard<std::mutex> l(sfxMutex_);
        if (sfxQueue_.size() < 24) sfxQueue_.push_back(id | (gain & 255) << 8 | (pan & 255) << 16);
    }
    // The weapon in hand by its sound: 0 blade, 1 light (dagger, fist, chakram), 2 blunt, 3 axe, 4 bow.
    int weaponSoundClass() const;
    // A race's voice: when it swings (now and then) and when it falls.
    int raceCry(MonsterRace race, bool dying) const;
    float footPhase_ = 0.0f;                  // the player's last locomotion phase (footsteps)
    int surfaceAt(float x, float z) const;    // SFX_STEP_* under a point
    // Looped sounds that sit in the world (Sfx.kt plays them): gain and pan of
    // the fire nearest, the header's engine, silo seven's grain chute, and the
    // night insects' level. Written by the render thread.
    std::mutex loopMutex_;
    std::vector<float> loopLevels_ = std::vector<float>(7, 0.0f);
    std::vector<float> soundLoops() { std::lock_guard<std::mutex> l(loopMutex_); return loopLevels_; }
    std::vector<int> takeSfx() { std::lock_guard<std::mutex> l(sfxMutex_); std::vector<int> o; o.swap(sfxQueue_); return o; }
    std::mutex sfxMutex_;
    std::vector<int> sfxQueue_;
    bool pollAutosave();
    std::atomic<bool> autosaveWanted_{false};
    float autosaveTimer_ = 0.0f;

    void enterStage(int stageIndex = 1);
    void startHordeMode();   // (debug: --ez gauntlet true) endless waves to test on
    // Rank trial (see OrderSystem.h): dungeon stages back to back, earning the
    // next rank once their score reaches the target; dying ends it.
    bool isRankTrialUnlocked() const;
    void startRankTrial();

    // Dungeon stages (DungeonStages.h, docs/DUNGEONS_AND_RAIDS.md). The UI
    // thread asks; the render thread starts it on its next step. The run takes
    // the player to the arena and back when they leave (or fall).
    void requestDungeonStage(int dungeon, int stage, int tier, bool band) {
        std::lock_guard<std::mutex> l(dungeonMutex_);
        dungeonAsk_ = {true, dungeon, stage, tier, band, false, false};
    }
    // A rift run (RiftRuns.h, BUILD_ORDER step 11) at a level the character has open.
    void requestRift(int level) {
        std::lock_guard<std::mutex> l(dungeonMutex_);
        dungeonAsk_ = {true, 0, 1, 0, false, false, false};
        dungeonAsk_.rift = level;
    }
    void requestLeaveDungeon() { std::lock_guard<std::mutex> l(dungeonMutex_); dungeonAsk_ = {}; dungeonAsk_.leave = true; }
    // A territory's takeover (defend false) or defence battle, fought in the
    // dungeon arena until battle mode exists (docs/TERRITORY_BRIEF.md step 5).
    // Its end goes to onTerritoryBattle, not to the dungeon's progress or pay.
    // `boost`: a title's extra damage there (Against All Odds), as enemies with that much less health.
    // `soldiers`/`mages`: the hired fighters beside the player (the roster is them plus the player,
    // GameConfig::rosterCap at most); the horde and the pay scale with the roster.
    void requestTerritoryBattle(int territory, bool defend, int dungeon, int stage, float boost = 0.0f, int soldiers = 0, int mages = 0) {
        std::lock_guard<std::mutex> l(dungeonMutex_);
        dungeonAsk_ = {true, dungeon, stage, 0, false, false, false};
        dungeonAsk_.territory = territory; dungeonAsk_.defend = defend; dungeonAsk_.boost = boost;
        dungeonAsk_.soldiers = soldiers; dungeonAsk_.mages = mages;
    }
    // The last stage's outcome, once (the result screen):
    // "won|dungeon|stage|tier|stars|first|gold|xp|stone rank|stones|seconds|next open"
    // "lost|dungeon|stage|tier|pull|pulls", "trial|text".
    std::string takeStageResult() { std::lock_guard<std::mutex> l(dungeonMutex_); std::string r; r.swap(stageResult_); return r; }
    bool inDungeon() const { return dungeon_.inside; }
    // Auto-track (the HUD's AUTO): run to the tracked quest's waypoint. The
    // stick cancels it; arriving stops it (autoArrived_, once, for a notice).
    void setAutoTrack(bool on) { autoTrack_.store(on); autoSteerTimer_ = 0.0f; autoStuckTimer_ = 0.0f; autoHold_ = 0.0f; autoSteer_ = 0.0f; }
    bool autoTracking() const { return autoTrack_.load(); }
    bool takeAutoArrived() { return autoArrived_.exchange(false); }
    bool hasAutoTarget() { float x, z; return autoTrackTarget(x, z); }
    Character* playerForDebug() { return player_.get(); }   // debug broadcasts only
    void returnToBase();

    void handleMove(float dx, float dy);
    void handleSpell(int index);
    void handleDodge();
    // TGT button (UI thread): the next enemy clockwise becomes the target.
    // The target button (Cameron, 18 Dec): a press locks on to who you're facing, another takes the next one; held, it lets go.
    void handleSwitchTarget() { switchTargetRequested_.store(true); }
    void handleUnlockTarget() { unlockTargetRequested_.store(true); }
    bool targetLocked() const { return lockShown_.load(); }
    void handleRoll();
    void handleHeal() { healRequested_.store(true); }   // drink a healing potion (updateFlasks)
    int flasksShown() const { return flasksShown_.load(); }   // left | most << 4 | how far down this one is (0..15) << 8 | 1 << 12 once they've drunk one
    void toggleSpellEquip(const std::string& skillName);
    bool setSpellSlot(int slot, const std::string& spellName);

    struct Projectile {
        Vector3 pos;
        Vector3 target;
        float speed;
        float damage;
        bool active = true;
        bool isMagic = false;
        Element element = Element::NONE;
        std::string specialEffect;
        // Which skill "threw" this projectile - carried through to processHit()
        // so the +5 hit / +10 kill usage-XP (see Character::addSkillExperience)
        // lands on the right skill. Empty for anything not tied to a skill.
        std::string skillName;
        // Whether this came from a heavy/strong melee attack - carried through
        // so processHit()/grantKillRewards() apply the 1.5x weapon-skill
        // multiplier + bonus Athleticism XP (Character::addCombatSkillExperience).
        // Always false for spells (only handleAttack() has a heavy variant).
        bool isHeavy = false;
        int tier = 0;   // spell tier (SpellTier order) - scales its effect
        Vector3 start{0, 0, 0};   // where it left from
        float area = 0.0f;   // > 0: lands on everyone within this of where it comes down (a volley)
        // A thrown chakram: curves, strikes up to kRingBounces more in turn, then comes back to the hand.
        // A thrown weapon, drawn as itself: 1 knife, 2 axe (both tumbling end over end), 3 spear.
        int thrown = 0;
        float spin = 0.0f;   // radians turned so far
        bool chakram = false;
        bool returning = false;
        int bounces = 0;
        float curve = 0.0f;
        std::vector<const Monster*> struck;
        // Cinematic skills (CinematicSkills.h): the reaction its hit forces (-1 none), and whether it
        // flies on through everyone in its line instead of stopping at its target.
        int reel = -1;
        bool pierce = false;
        bool shield = false;   // a thrown shield (Shield Toss): flies as a chakram, drawn as the shield
        // A spell thrown with no target: flies straight on to `target`, hits only what it touches
        // (its damage worked out against that foe), and bursts on the ground, a wall or its range's end.
        bool free = false;
        Spell spell{};
        float scale = 1.0f;
    };
    void flyFree(Projectile& p, float deltaTime);

    void spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic = false, const std::string& specialEffect = "", Element element = Element::NONE, const std::string& skillName = "", bool isHeavy = false, int tier = 0);

    void processHit(float damage, const std::string& specialEffect = "", const std::string& skillName = "", bool isHeavy = false);

    // What last hurt the player, for the death screen: who, with what, and what the last few seconds cost.
    struct PlayerBlow {
        enum Kind { NOTHING, STRIKE, HEAVY, KICK, SLAM, ARROW, FALL };
        Kind kind = NOTHING;
        std::string by, race;        // "Savage Orc Captain"; its race, for the portrait
        int level = 0;
        float damage = 0.0f, share = 0.0f;                 // of the player's full health
        int blows = 0, foes = 0; float total = 0.0f, over = 0.0f;   // in the seconds up to it, this one included
        bool spent = false;          // no stamina left to get away with
    };
    const PlayerBlow& lastBlow() const { return lastBlow_; }
    static std::string foeName(const Monster& m);

    struct DamageText {
        float damage;       // -1: a dodge ("Dodged"), -2: a parry ("Parried"), -3: a block ("Blocked")
        Vector3 pos;
        float timer;
        bool active = true;
        bool onPlayer = false;
        bool crit = false;
    };

    std::atomic<bool> worldPaused_{false};

    void setWorldPaused(bool paused) { worldPaused_.store(paused); }

    // What the rules want shown: drained by the Renderer each frame.
    struct FxEvent {
        enum Kind { SLASH_HIT, CAST_GLOW, SPELL_IMPACT, SPELL_TRAIL, ARROW, DUST, LOOT_GOLD, LOOT_STONE, CHAKRAM, ASH,
                    SLAM, SKID, DASH, CAST_BURST, CAST_CIRCLE, DARK } kind;   // DARK: the dark an enemy comes out of (heavy: gathering; dt: the frame)
                       // CAST_CIRCLE: the circle a spell comes out of, facing dir (dt: the wind-up, 0..1); CAST_BURST: the spell leaving it
                          // DASH: a showpiece's blur along dir   // cinematic combat B: a body slammed down (dt = strength), a skidding foot
        Vector3 pos{0, 0, 0}, dir{0, 0, 0};
        Element element = Element::NONE;
        int tier = 0;
        bool heavy = false;
        float dt = 0.0f;
        Vector3 from{0, 0, 0};   // SPELL_TRAIL: where the spell was cast from (Flame Lash's whip runs back to it)
    };
    // The loot window (UI thread): opened on a pile, then "kind|key|count|name" for what's in reach. Empty
    // once it's all taken, a fight starts, or you've walked off.
    bool openLoot(int serial);
    std::vector<std::string> lootRows();
    std::vector<int> lootGearRanks();        // the loot window's gear, in its rows' order
    void takeLoot(int kind, int key);                          // kind -1: all of it
    void closeLoot();
    int ultShown() const { return ultShown_.load(); }
    void debugFillUlt() { debugUltFull_.store(true); }
    std::atomic<bool> debugUltFull_{false};
    std::atomic<int> wardFxElement_{-1};   // a ward was raised (UI thread) - its burst plays next frame
    std::vector<FxEvent> takeFx() { std::vector<FxEvent> o; o.swap(fx_); return o; }

    // --- Mining (StoryData::veins): MINE by a vein swings the pick until it's spent ---
    int nearbyVein() const { return nearVein_.load(); }   // for the HUD's MINE button; -1 none
    void requestMine() { mineRequest_.store(true); }       // UI thread
    std::string mineNotice() const { std::lock_guard<std::mutex> l(mineNoticeMutex_); return mineNotice_; }
    // --- Herbs (StoryData::herbs; claude/gathering-brewing.md): HARVEST by a patch gathers it ---
    int nearbyHerb() const { return nearHerb_.load(); }   // -1 none
    void requestGather(int patch) { gatherRequest_.store(patch); }   // UI thread

protected:
    struct VeinState { int hits = 0; float regrow = 0.0f; };
    bool debugPick_ = false;   // test kit: the pick without the Collar-Smith's quest (TEST MODES' town can mine)
    static constexpr int kVeinHits = 4;            // swings to work a vein out
    static constexpr float kVeinRegrow = 180.0f;   // seconds till a spent vein is back
    std::vector<VeinState> veins_;
    int veinsZone_ = -2;
    std::atomic<int> nearVein_{-1};
    std::atomic<bool> mineRequest_{false};
    int mining_ = -1;              // the vein being worked
    float mineSwing_ = 0.0f;       // seconds into this swing
    bool mineStruck_ = false;      // this swing's blow has landed
    std::string mineNotice_;       // hudFlash_ 6's line
    mutable std::mutex mineNoticeMutex_;
    void updateMining(float deltaTime);
    struct HerbState { bool ready = true; float regrow = 0.0f; };
    static constexpr float kHerbRegrow = 150.0f;   // seconds till a gathered patch is back [placeholder]
    std::vector<HerbState> herbs_;
    int herbsZone_ = -2;
    std::atomic<int> nearHerb_{-1}, gatherRequest_{-1};
    void updateHerbs(float deltaTime);
    void gatherHerb(int patch);
    void startMining(int vein);
    void mineStrike();
    void flashNotice(const std::string& line);
    std::vector<FxEvent> fx_;
    void fx(FxEvent e) { if (fx_.size() < 256) fx_.push_back(e); }

    void applyMonsterAttack();
    void grantKillRewards(const Monster& monster, const Vector3& pos, const std::string& skillName = "", bool isHeavy = false);
    void enterSubMap();
    void exitSubMap();
    void handlePlayerDeath();

    void handlePlayerFallDeath();
    bool isPlayerWithinMapBounds(float worldX, float worldZ) const;
    void clampToMapBounds(Vector3& pos) const;

    Vector3 levelUpOrigin_ = {0, 0, 0};   // where the blast wave started
    std::vector<const Monster*> levelUpBlastHit_;   // enemies this blast already hit

    // --- Skeletal animation: idle/walk/run locomotion plus attack/hit-react
    // one-shots, driven off real gameplay state (frame-to-frame player
    // displacement for locomotion; combat events for one-shots). See
    // SkeletalModel.h for how the clips themselves are loaded/blended.
    struct CharacterAnimState {
        std::string clip = "idle";
        // The locomotion clips this character uses (a greatsword style
        // swaps in its own guard and carry).
        std::string idleClip = "idle", walkClip = "walk", runClip = "run";
        float time = 0.0f;
        std::string oneShot;   // "attack"/"hit"/"roll"/... while playing, empty otherwise
        float oneShotTime = 0.0f;   // clip time
        float oneShotRate = 1.0f;   // clip seconds per real second (reset by triggerOneShot)
        // Crossfade source: the pose being blended away from (its clip,
        // frozen at the time of the switch) and how much of the fade is
        // left - so clip changes blend over kAnimCrossfadeSeconds instead
        // of snapping between poses.
        std::string fadeClip;
        float fadeTime = 0.0f;
        float fadeRemaining = 0.0f;
        float fadeLen = 0.18f;   // this fade's whole length (kAnimCrossfadeSeconds; a swing's is shorter)
        // Weapon stance laid over the locomotion clips (a SkeletalModel
        // stance name, empty = none) and how much of it shows - see easeStance().
        std::string stance;
        float stanceWeight = 0.0f;
        // Cinematic timing (docs/CINEMATIC.md): the pose is drawn at cineWarp(oneShotTime).
        bool cine = false;
        // The player's roll is drawn at rollWarp(oneShotTime): slow off the mark, quick through the middle, slow
        // getting up (set on the player's state only; the enemies' rolls keep the clip's own timing).
        bool rollEase = false;
        // Upper-body layering (GAMEPLAY_UPGRADE_1 step 2): a light move started on
        // the run plays on the chest and arms while clip/time keep walking the legs.
        bool layered = false;
        const SkeletalModel* cineSkel = nullptr;   // the rig it last played on (advanceAnimState)
    };
    // Cinematic timing for the sword clips (greatsword, short sword, twin blades):
    // the wind-up reaches its chamber fast and holds, snaps into the hit window,
    // whips through the follow-through and settles slowly. The hit window and the
    // clip's length are fixed points, so events, parries and chains keep their times.
    static bool cineClip(const std::string& clip);
    static int weaponWeight(const std::string& clip);
    float lastStick_ = 0.0f;   // the stick's throw this frame (for startMove's layering choice)
    static constexpr float kLayeredSpeed = 0.55f;   // (old rule) of walking speed, swinging on the move
    // Free movement in a fight (docs/CINEMATIC.md, F): every combo cut can swing on the
    // move over running legs, at a share of running speed by the weapon's weight; a
    // whole-body swing can be steered before its blow and drifts with the stick; a
    // cut whose target is just out of reach steps in to it; a dodge or roll cancels a
    // swing once its blow has landed.
    static float layeredRunShare(int weight) { return weight <= 1 ? 0.72f : weight == 2 ? 0.58f : 0.45f; }
    static constexpr float kSwingDrift = 0.28f;        // of running speed, steering a whole-body swing
    static constexpr float kSwingSteerDegPerSec = 420.0f;
    static constexpr float kStepInReach = 3.6f;        // a cut steps in to a target this close (out of reach)
    static constexpr float kStepInSpeed = 11.0f;       // metres a second
    Vector3 stepDir_{0, 0, 0};
    float stepLeft_ = 0.0f;                            // metres of step-in left
    bool freeMove_ = true;                             // debug: --es live "freemove off" compares the old locked swings
    static float swordWarp(const SkeletalModel* skel, const std::string& clip, float t);   // the starting sword: slow, quick at the blow, slow
    static float cineWarp(const SkeletalModel* skel, const std::string& clip, float t);
    static float rollWarp(const SkeletalModel* skel, float t);   // the roll: speed 1-kRollEase at the ends, 1+kRollEase in the middle
    static float poseTimeOf(const SkeletalModel* skel, const CharacterAnimState& st);
    // Eases st's stance toward `want` (empty = none): out while a one-shot
    // plays (attacks and rolls move the arms themselves), back in after, and
    // through zero when the weapon changes.
    static void easeStance(CharacterAnimState& st, const std::string& want, float deltaTime);

    // The weapon in the player's hand as drawn: the equipped one, or in the
    // creator the one being drawn or put away (NONE while it's away).
    WeaponType heldWeaponType() const;

    // Freezes st's currently displayed pose as the crossfade source; call
    // right before changing st's clip or one-shot.
    static void beginCrossfade(CharacterAnimState& st);
    // playbackRate scales how fast the locomotion clip advances (1 = the
    // clip's authored speed) - see updatePlayerMovement() for how it's
    // matched to actual ground speed so feet don't slide.
    void advanceAnimState(CharacterAnimState& st, const SkeletalModel* skel, bool moving, bool running, float deltaTime,
                          float playbackRate = 1.0f);
    // Joystick -> velocity -> position, facing, and dodge/roll bursts, run
    // once per frame on the render thread (see the movement block in
    // render()).
    void updatePlayerMovement(float deltaTime);
    void triggerOneShot(CharacterAnimState& st, const SkeletalModel* skel, const std::string& clipName);
    // How much of the pose being faded away from still shows: eased, so a blend neither jumps in nor stops dead.
    static float fadeWeightOf(const CharacterAnimState& st) {
        if (st.fadeRemaining <= 0.0f || st.fadeLen <= 0.0f) return 0.0f;
        float u = std::min(1.0f, st.fadeRemaining / st.fadeLen);
        return u * u * (3.0f - 2.0f * u);
    }

    StoryDirector story_;
    const Character* storyBoundTo_ = nullptr;
    int worldZone_ = -1;        // the zone whose ground is built (syncWorld)
    float gateTimer_ = 0.0f;    // next refresh of the settlements' story-gated pieces
    // (Renderer) builds the zone's ground and pieces when the zone changes.
    virtual void syncWorld() = 0;
    std::atomic<bool> storyRebind_{false};
    bool hordeMode_ = false;
    float fieldPackTimer_ = 0.0f;
    bool fieldPackActive_ = false;   // the fight on now is a roaming pack, not the story's

    bool inSilo_ = false;
    // In a dungeon's hall (DungeonHall.h): the stage is fought underground, room by room.
    bool inHall_ = false;
    bool indoors() const { return inSilo_ || inHall_; }
    void enterHall();
    void collectHallDrops();
    // The soul rule (docs/story/DIALOGUE_AND_STANDING.md §11): a soulless creature crumbles into a
    // pile of ash and black fragments holding whatever it carried. The action button loots it; it
    // lasts two minutes or until looted, then blows away. `delay`: the death clip plays first.
    // Anything else leaves a pouch. Neither can be touched until the fight is over: then the action button
    // opens the loot window (docs/LOOT.md), on everything lying within kLootGather. What lies in a
    // dungeon's hall (`hall`) is gathered up when the stage clears.
    struct AshPile { Vector3 pos; DropResult loot; float t = 0.0f, delay = 1.0f; int serial = 0; bool burst = false;
                     bool ash = true, hall = false; float waited = 0.0f; };
    static constexpr float kLootGather = 5.0f, kLootReach = 6.5f;
    std::mutex lootMutex_;               // ashPiles_: the render thread's, and the loot window's (UI thread)
    Vector3 lootAt_{0, 0, 0};            // where the window was opened
    bool lootOpen_ = false;
    // A fight is on: someone is left, a story fight has waves to come, or it ended a moment ago (so the
    // attack button, still being tapped, isn't LOOT the instant the last one falls).
    std::atomic<bool> battle_{false};
    float lootCalm_ = 99.0f;             // seconds since the last of it
    static constexpr float kLootCalm = 1.2f;
    bool battleOn();
    // How far along the way from `from` to `to` (0..1) is clear of anything solid: a close shot's camera.
    float clearTo(const Vector3& from, const Vector3& to);
    std::vector<AshPile> ashPiles_;
    int ashSerial_ = 0;
    static constexpr float kAshPileLife = 120.0f;
    static constexpr int kAshPileCap = 40;
    void updateAshPiles(float deltaTime);
    float outOfCombat_ = 0.0f;   // seconds since the last fight ended (health comes back)

    // Where the off (left) hand is in the world, for spells to leave from.
    // Written on the render thread, read by handleSpell() on the UI thread.
    std::atomic<float> offhandX_{0.0f}, offhandY_{1.0f}, offhandZ_{0.0f};
    Vector3 rightHandAt_{0, 1, 0};   // the right hand in the world, for spells thrown with it (render thread)
    // Where the cast in progress leaves from (its step's hand, both hands' middle, or the staff's head).
    Vector3 castPoint(int hand) const;
    // The middle of the magic circle in front of the caster that spells come out of: past the fist's
    // reach (or the staff's), higher for a bigger circle, drawn back from whatever it would stand in,
    // so nothing can be cast through a wall.
    Vector3 castCircleAt(int hand, int tier) const;
    std::atomic<bool> offhandValid_{false};

    struct SwipeSample { Vector3 base, tip; float age; };

    // How well the player handles the weapon of the current swing (0..1,
    // Character::weaponMastery) - faster, steadier swings and a brighter trail.
    float swingMastery_ = 0.0f;

    // What an enemy looks like and how big it is, by race and rank.
    struct EnemyKind {
        const SkeletalModel* skel = nullptr;
        const Model* weapon = nullptr;
        float drawScale = 1.0f;
        float size = 1.0f; // reach / attack distance / body, relative to an orc foot soldier
    };

    EnemyKind engagedKind() const;
    float engagedSize() const { return engagedKind().size; }
    const Model* engagedWeapon() const { return engagedKind().weapon; }

    GameState state_;
    int currentWave_;
    int currentStageIndex_;
    Zone currentZone_;
    // refreshGroundColor() does raw GL calls (glGenTextures/glTexImage2D),
    // which need the render thread's current EGL context - fine from
    // handlePlayerDeath()/handlePlayerFallDeath() (already run inside
    // render()), but enterStage() is also reachable directly from a JNI
    // call on Android's UI thread (onInitializeCharacter/onPortalClicked in
    // main.cpp), with no EGL context current there. Calling it from that
    // thread silently produced an invalid (id-0) texture - invisible while
    // MODEL_GROUND was a rarely-drawn fallback, but glaring now that it's
    // the always-on open-world floor (rendered solid black instead of the
    // zone's ground color). Every call site now just sets this flag;
    // render() does the actual refreshGroundColor() call itself once, on
    // the correct thread, same idea as the AttachCurrentThread pattern used
    // for JNI calls elsewhere in this file (see handleNPCTalk()).
    bool groundColorDirty_ = false;

    std::unique_ptr<Character> player_;
    std::unique_ptr<Monster> currentMonster_;

    // Every enemy in a fight thinks for itself (updateEnemyBrain()): it
    // notices the player, closes in, swings - damage lands on the swing's
    // impact frame - and recovers.
    enum class EnemyAI { Idle, Notice, Chase, Attack, Recover };
    // Cinematic combat B (docs/CINEMATIC.md): how an enemy's body takes a blow, laid over its
    // clips. A flinch tips it a few degrees; a stagger rocks it back and stops its swing; a
    // knockback drives it back skidding and leaning; a launch throws it up to tumble and slam
    // down, then it springs back up. Stepped by stepReaction(); the Renderer draws it as a
    // tilt and lift of the whole body (and whatever it holds).
    struct Reaction {
        enum Kind : uint8_t { NONE, FLINCH, STAGGER, KNOCKBACK, LAUNCH };
        Kind kind = NONE;
        float t = 0.0f;
        float dx = 0.0f, dz = 1.0f;  // the push (world, unit)
        float peak = 0.0f;           // the lean it reaches (degrees)
        float lean = 0.0f;           // now: degrees, its top tipped along the push
        float y = 0.0f, vy = 0.0f;   // a launch: height off the ground (m) and rising speed
        float air = 0.0f;            // 0 on its feet .. 1 tumbling: the tilt turns about the hips, not the feet
        float lie = 0.0f;            // 0..1 lying on the ground after a launch
        float down = -1.0f;          // seconds since it slammed down (-1: not yet)
        float puff = 0.0f;           // seconds to the next dust puff off its skidding feet
        float cool = 0.0f;           // poise: seconds before a light blow can stagger it again (kept across reactions)
        bool roll = false;           // four legs: it rolls onto its side instead of its back
        bool active() const { return kind != NONE; }
        bool holds() const { return kind >= STAGGER; }   // it can't act until it's over
    };
    struct EnemyBrain {
        Reaction reel;               // cinematic combat B: how its body is taking the last blow
        // Coming out of the dark (the close views): seconds left of it. Unseen at first, while the
        // dark gathers, then a black shape that lightens as it comes (emergeLight).
        float emerge = 0.0f;
        EnemyAI ai = EnemyAI::Idle;
        float timer = 0.0f;
        bool opened = false;         // by a perfect parry, while the stun lasts: the next blow kills, or bites deep
        float stun = 0.0f;           // seconds left stunned by a parry (stunFromParry)
        int attackVariant = 0;
        bool strikeDone = true;
        float disarmed = 0.0f;   // seconds its weapon is torn aside (zw_hook_pull): half damage
        // Getting round things (a fire pit, a boulder): the angle it's turned
        // off the straight line (radians), re-felt every `watch` quarter second.
        float watch = 0.0f, detour = 0.0f;
        int detourSide = 1;
        // Its own way of fighting (docs/ENEMY_AI.md), rolled when it first
        // thinks, weighted by its race.
        enum class Temper : uint8_t { Brute, Cautious, Opportunist, Coward };
        Temper temper = Temper::Brute;
        bool rolled = false;
        bool flanker = false;        // goes round to the player's side or back before it closes
        float speedMul = 1.0f;       // its own pace
        float react = 0.3f;          // seconds between second thoughts
        float ready = 3.5f;          // how far off it waits its turn
        // On its feet in the fight: waiting its turn (circling at `ready`),
        // closing to strike, or backing off.
        enum class Move : uint8_t { Hold, Engage, Retreat };
        Move move = Move::Hold;
        float think = 0.0f, urge = 0.0f, retreat = 0.0f;
        float orbit = 1.0f, orbitTimer = 0.0f, wobble = 0.0f;
        Vector3 vel{0, 0, 0};
        bool backing = false;        // stepping back (the walk played backwards)
        bool punish = false;         // closing on an opening the player left
        bool lunge = false, feint = false;
        bool fledOnce = false;
        bool raged = false;          // has roared into its berserk (docs/ENEMY_ROLES.md)
        float guardDown = 0.0f;      // a shield bearer's shield knocked aside: seconds left
        float slow = 0.0f, root = 0.0f, blind = 0.0f;   // hidden magic (HiddenMagic.h): ice, plant, sand; seconds left
        float hexPace() const { return root > 0.0f ? 0.0f : slow > 0.0f ? 0.5f : 1.0f; }
        float shootCool = 2.0f;      // an archer: seconds before it may draw again
        bool loosed = true;          // an archer: this draw's arrow has flown
        float lastHp = -1.0f, hurtTimer = 0.0f;
        int hurtCount = 0;
        float roarTimer = 10.0f;     // the leader: seconds to its next war cry
        int lastSwing = -1;
        int hitIndex = 0;            // which of its move's blows comes next (a combo has two)
        float defendCool = 0.0f;     // seconds before it may dodge or block again
        float pounceCool = 3.0f;     // seconds before it may leap at the player again
        // Its ward (claude/wards.md: "captains and mages raise wards too"): worn down like the player's, by element.
        float ward = 0.0f, wardMax = 0.0f, wardFlare = 0.0f; Element wardEl = Element::NONE; bool wardRaised = false;
        int seenSwing = -1;          // the player's swing it last weighed up
        float iq = 0.0f;             // how clever it fights, 0..1 (EnemySkills.h)
        int skill = 0;               // its race's skill, if it knows it (EnemySkills::Id)
        int casting = 0;             // the skill this swing carries
        float skillCool = 3.0f;      // seconds before it may use it again
        int chain = 0;               // blows it has followed straight on with
        int calls = 0;               // a commander's calls for more (Spotted Grin)
        float wardBack = 0.0f;       // a caster: seconds till its broken ward comes back (Red-Crest)
        // Root motion of a travelling move (a combo's steps, a kick, a roll).
        std::string rmClip;
        Vector3 rmPrev{0, 0, 0};
        float rmT = 0.0f, rmYaw = 0.0f;
    };
    bool guardTakes(float toFront, float cost, bool kick, bool& perfect);   // what the PC's guard does with a blow landing now
    float openedBlow(const Monster& m, EnemyBrain& brain, float damage);    // the blow on an enemy a perfect parry laid open
    void stunFromParry(EnemyBrain& brain);   // a parry stuns it kParryStunMin..kParryStunMax

    // Extra enemies alongside currentMonster_ for a wave - 4 concurrent
    // rigged orcs total (see spawnMonster()) - and for Horde Mode's
    // multi-entity stress test. Only currentMonster_ is the locked target,
    // but all of them fight at once and a sword's arc catches these too
    // (strikeCaught()) - see spawnMonster() for how a wave is rolled and the
    // isMonsterDying_ handling in render() for how the next squad member
    // gets promoted into currentMonster_ once it dies, instead of every
    // kill triggering a fresh spawnMonster() call.
    struct SquadMonster {
        std::unique_ptr<Monster> monster;
        MonsterRace race;
        Vector3 pos;
        // Own idle animation state so 4 concurrent rigged orcs don't all
        // share one CharacterAnimState and end up perfectly synchronized.
        CharacterAnimState anim;
        float yawDeg = 180.0f;
        float deathTimer = -1.0f;    // >= 0: cut down, falling; removed when it ends
        float hitFlash = 0.0f;
        Vector3 knock{0, 0, 0};
        EnemyBrain brain;
        bool falling() const { return deathTimer >= 0.0f; }
    };
    std::vector<SquadMonster> squadMonsters_;
    // squadMonsters_ is written from the native render thread (spawnMonster()
    // and the promotion/erase in render()) but also read from getMapEntities(),
    // which runs on the Android UI thread (Kotlin's periodic minimap-refresh
    // Handler calls it directly, not through the render loop) - erase()/
    // push_back() on one thread while the other iterates crashed with a
    // SIGSEGV in a live playtest. Guards every squadMonsters_ read/write that
    // isn't purely within a single call already holding it.
    std::mutex squadMutex_;


    std::vector<Projectile> activeProjectiles_;
    // Arrows the enemy archers loose (docs/ENEMY_ROLES.md): straight, quick, dodged by a roll,
    // stopped by a raised shield in front.
    struct EnemyArrow { Vector3 pos, vel; float damage = 0.0f, life = 0.0f; std::string by, race; int level = 0; const void* from = nullptr; };
    PlayerBlow lastBlow_;
    struct RecentBlow { float at, damage; const void* from; };
    std::vector<RecentBlow> recentBlows_;
    float blowClock_ = 0.0f, lastBlowAt_ = -100.0f;
    void noteBlow(PlayerBlow::Kind kind, const std::string& by, const std::string& race, int level, float damage, const void* from);
    std::vector<EnemyArrow> enemyArrows_;
    void updateEnemyArrows(float deltaTime);
    std::vector<DamageText> activeDamageTexts_;
    float monsterHitTimer_;
    float playerHitTimer_ = 0.0f;
    float playerLevelUpTimer_;
    int lastKnownPlayerLevel_;
    float dodgeTimer_;
    float rollTimer_;
    float monsterDeathTimer_;
    bool isMonsterDying_;

    float monsterAttackTimer_;
    float monsterAttackCooldown_;

    // The engaged enemy (Phase 2). All bodies are circles on the ground that
    // can't overlap.
    Vector3 enemyPos_{0.0f, 0.0f, -5.0f};
    float enemyYawDeg_ = 180.0f;
    EnemyBrain enemyBrain_;
    bool squadAlerted_ = false;
    // Seconds until any enemy may start a swing: the crowd all attack, but
    // their blows come one after another so each can be read and parried.
    float swingGap_ = 0.0f;
    // One enemy in the fight, whichever of the engaged slot or the squad it's in.
    struct EnemyFighter {
        Monster& monster;
        Vector3& pos;
        float& yawDeg;
        CharacterAnimState& anim;
        EnemyBrain& brain;
        float& hitFlash;
        const SkeletalModel* skel;
        float size;
        bool leader;            // the engaged one: it taunts when the fight starts
        bool moving = false;
        bool running = false;
        float locoRate = 1.0f;  // -: the walk played backwards (stepping back)
        float drawScale = 1.0f; // EnemyKind::drawScale (root motion's model units -> world)
    };
    void updateEnemyBrain(EnemyFighter& e, float deltaTime, bool& parryOpen);
    // Cinematic combat B: what the blow landing now does to `m`'s body (0 flinch, 1 stagger,
    // 2 knockback, 3 launch; -1 nothing), starting it; and one step of it (moves `pos`).
    int blowTier(const Monster& m, float size, bool blocked) const;
    // Cinematic combat C (docs/CINEMATIC.md): showpiece moves laid over the weapon's own clips.
    // A dash-strike closes the gap to a target 3.5-9 m off in a blur, into the first cut; a
    // leaping slam (the held move, enemies about or the target a few strides off) springs up and
    // comes down on them as the blow lands: the ground bursts and everyone near is thrown.
    struct Showpiece {
        enum Kind : uint8_t { NONE, DASH, LEAP, RISE, SPIN, STORM, SPLIT, MOON, RINGS,
                              RAIN, VAULT, HAIL, STARFALL, CHARGE, BULWARK, AEGIS, RAMPART };
        Kind kind = NONE;
        int phase = 0, hops = 0;
        float t = 0.0f, dur = 0.0f;  // dash: seconds; leap: clip time to its landing
        Vector3 from{0, 0, 0}, to{0, 0, 0}, dir{0, 0, 1}, target{0, 0, 0};
        float height = 0.0f, lift = 0.0f;
        float radius = 3.0f, strength = 1.6f;   // a landing's reach and burst
        bool held = false;                      // the clip's rate changed (held or slowed): `rate` is its own
        float rate = 1.0f;
        float turns = 0.0f, spin = 0.0f, nextTick = 0.0f;
        int waves = 0;              // a leap that lands in rings (Worldbreaker)
        float damageMul = 1.0f;     // a skill's blows, against the move's own
        Vector3 home{0, 0, 0};      // where Severing Moon comes back to
        std::string clip;
    };
    Showpiece show_;
    float dashCool_ = 0.0f, leapCool_ = 0.0f;
    // Legendaries that change moves (Legendary.h, docs/LEGENDARIES.md). The hooks queue what the
    // held weapon's effect does (strikeCaught holds the squad's lock, so nothing lands from inside
    // it); stepLegends plays the queue, and the burning ground Emberstep leaves.
public:
    int heldLegend() const;
    struct FirePatch { Vector3 pos; float life = 4.0f, tick = 0.0f; };
    const std::vector<FirePatch>& firePatches() const { return firePatches_; }
protected:
    void legendBlow(const Monster* who, const Vector3& pos);   // a blow landed on `who`
    void legendParry();
    void legendDodge();
    void legendKill(const Monster& monster, const Vector3& pos);
    void legendArrow(const Vector3& from, const Vector3& to);  // an arrow was loosed
    void stepLegends(float dt);
    void dropLegendary(const Monster& monster);
    void maybeRare(Monster& m);              // an enemy just made may be a rare one (LootSystem::rareChance)
    struct LegendEvent {
        enum Kind { HIT, AREA, WAVE, LINE, CHAIN, KNIFE } kind;
        float t = 0.0f;
        const Monster* who = nullptr;   // HIT: the foe; AREA, CHAIN: the one spared
        Vector3 pos{0, 0, 0}, dir{0, 0, 1};
        float damage = 0.0f, radius = 0.0f;
        int tier = -1;                  // the reaction it forces (-1 none)
        Element element = Element::NONE;
        bool guardBreak = false;        // Bellbreaker: shields knocked aside
    };
    std::vector<LegendEvent> legendQueue_;
public:
    std::atomic<bool> forceLegendDrop_{false};   // debug: the next captain or greater drops one
protected:
    std::vector<FirePatch> firePatches_;
    int legendSwings_ = 0, legendArrows_ = 0, emberCharges_ = 0;
    float emberTrail_ = 0.0f, emberDrop_ = 0.0f;
    float legendBase() const;   // what an effect's blows are measured from
    void startShowpiece(bool heavy, bool chained, const SkeletalModel* skel);
    void stepShowpiece(float dt);
    // The cinematic skills (CinematicSkills.h) on the skill buttons: handleSpell asks for one
    // (UI thread), the step plays it. A skill's own blows can force a reaction (forceTier_).
    std::atomic<int> cineRequest_{-1};
    float cineCool_[Cinematic::COUNT] = {};
    bool cineBusy_ = false;
    int forceTier_ = -1;
    // Critical hits (Character::getCritChance). Only they stagger: an enemy swings on through any other blow
    // (throughSwing), bar a skill's or a spell's own throw and a perfect parry.
    bool rollCrit(const std::string& skill);
    int throughSwing(const EnemyBrain& b, int tier, bool crit) const;   // the reaction a weapon's blow gets
    int critRolled_ = -1;        // this blow's roll, if strikeCaught has already made it
    bool forceFlinch_ = false;   // this blow throws it back whatever the roll
    static inline std::atomic<int> debugRare_{0};   // checks: every enemy that many ranks up (-1: none)
    static inline std::atomic<int> debugCrit_{-1};   // checks: the chance in percent (-1: the character's own)
    std::vector<const Monster*> visited_;   // Blade Storm: the foes already cut; Severing Moon: its marks
    // D, the ultimates' cut-in: seconds the world is held while the camera comes in close (Renderer),
    // and the cues for the HUD's overlay (CutIn.kt): a skill's name (its banner and a flash) or "!" (a flash).
    float cutIn_ = 0.0f, cutInShot_ = 0.0f;
    float cutSide_ = 1.0f;   // the cut-in camera's side of the player: +1 right, -1 left (the one with fewer foes)
    void pickCutSide();
    std::mutex cineCueMutex_;
    std::vector<std::string> cineCues_;
    void cineCue(const std::string& c) { std::lock_guard<std::mutex> l(cineCueMutex_); cineCues_.push_back(c); }
    bool posOf(const Monster* m, Vector3& at);   // a foe still standing, and where
    // A skill's own blow on one foe: the damage (through its defence) and the reaction it forces.
    void hitFoe(const Monster* m, float damage, int tier);
    // A skill's arrow: point first, as a model; piercing flies on through its line.
    void skillArrow(const Vector3& from, const Vector3& to, float damage, int tier, bool pierce, float speed, float area = 0.0f);
    float aegis_ = 0.0f;   // seconds the player can't be hurt (Aegis Break, Unbroken Rampart)
    void startCinematic(int id, const SkeletalModel* skel);
    void beginLeap(const Vector3& to, float openTime, float height, float radius, float strength);
    void endShow();
    const char* heldTree() const;   // the weapon in hand's skill tree, or null
    float blowTime(const SkeletalModel* skel, const std::string& clip) const;
public:
    // The skill card (UI thread): the cinematic skill a weapon rank opens, as
    // "name|onAttack 0/1|built 0/1|known 0/1|what it does", or "" for any other node.
    std::string cinematicFor(const std::string& node) const {
        for (const auto& d : Cinematic::kSkills) {
            const char* n = Character::rankNode(d.tree, d.rank);
            if (!n || node != n) continue;
            bool known = player_ && player_->knowsCinematic(d.id);
            return std::string(d.name) + "|" + (d.onAttack ? "1" : "0") + "|" + (d.built ? "1" : "0") + "|" + (known ? "1" : "0") + "|" + d.text;
        }
        return "";
    }
    std::vector<std::string> takeCineCues() { std::lock_guard<std::mutex> l(cineCueMutex_); std::vector<std::string> o; o.swap(cineCues_); return o; }
protected:
    bool canShow(Cinematic::Id id) const;
    std::vector<std::pair<const Monster*, Vector3>> foesNear(const Vector3& at, float r);
    void startReaction(EnemyBrain& b, const Monster& m, const Vector3& pos, int tier);
    void stepReaction(EnemyBrain& b, Vector3& pos, Vector3& knock, float dt, bool dead);
    // What the enemies read off the player this frame (updateEnemies()).
    struct PlayerRead {
        bool windingHeavy = false;   // a heavy blow is coming: the wary step back
        bool open = false;           // a swing's recovery or out of breath: an opening
        bool blocking = false;
        bool winding = false;        // any swing before it cuts
        int swing = 0;               // counts the player's swings
        bool drinking = false;       // a potion at the lips: the clever come for that
        bool rolling = false;        // nothing lands now: the clever wait for the end of it
    };
    PlayerRead playerRead_;
    PlayerRead readPlayer();
    std::string readClip_;
    float readT_ = 0.0f;
    int swingCounter_ = 0;
    // An enemy move (docs/ENEMY_AI.md): when its blows land - found from the clip
    // itself, the striking hand's or foot's fastest moments - and what they do.
    struct EnemyMoveInfo {
        float hits[3] = {0.5f, -1.0f, -1.0f};
        int nHits = 1;
        float reach = 1.0f, damage = 1.0f, shove = 2.5f;
        bool kick = false;           // gets past a raised guard
        bool aoe = false;            // lands all around it (a slam), not just in front
    };
    // Which way a footwork clip (strafe, back step) carries the body, in model space, and how fast.
    struct LocoClip { float x = 0.0f, z = 0.0f, speed = 0.0f; };
    static const LocoClip& locoClip(const SkeletalModel* skel, const std::string& clip);
    static const EnemyMoveInfo& enemyMove(const SkeletalModel* skel, const std::string& clip);
    // A fighter's own version of its move: Old Grey's lunging bite (Cameron, 18 Dec: "a strong attack that you have to
    // dodge. If you do not dodge, it'll take a huge chunk of life") - no guarding or parrying it, the red "!".
    // The Collar-Master's thrown collar on its chain ([placeholder] claude/placeholder-designs.md): a long reach, no
    // guarding or parrying it; caught, you're dragged in and his heaviest blow follows. Roll or dodge it.
    static bool isCollarMaster(const Monster& m) { return m.getName() == "The Collar-Master"; }
    static bool collarThrow(const Monster& m, const std::string& clip) { return isCollarMaster(m) && clip == "hook"; }
    bool collarFollow_ = false;   // he's just dragged you in: his next swing is his heaviest, straight away
    static bool greyLunge(const Monster& m, const std::string& clip) { return m.getName() == "Old Grey" && clip == "attack2"; }
    static EnemyMoveInfo moveOf(const Monster& m, const SkeletalModel* skel, const std::string& clip) {
        EnemyMoveInfo mv = enemyMove(skel, clip);
        if (collarThrow(m, clip)) { mv.damage = 0.4f; mv.kick = true; mv.reach *= 4.0f; mv.shove = 0.0f; }
        if (greyLunge(m, clip)) { mv.damage = 1.9f; mv.kick = true; mv.shove = 7.0f; mv.reach *= 1.25f; }
        return mv;
    }
    // 1: dodging (blows miss), 2: blocking (blows mostly turned), 0: open.
    static int enemyGuard(const CharacterAnimState& a);
    bool noFlinch_ = false;          // a blocked blow: the enemy doesn't play its hit clip
    void rollTemper(EnemyFighter& e);
    bool startEnemySwing(EnemyFighter& e, int pick);
    static float urgeFor(EnemyBrain::Temper t);
    static float feintChance(EnemyBrain::Temper t);
    std::vector<Vector3> crowd_;     // every enemy on its feet, for spacing
    int attackers_ = 0, attackersTally_ = 0;   // enemies closing or swinging (last frame's count)
    float rush_ = 0.0f;              // seconds the leader's war cry sends them all in
    // Every enemy fighting this frame, for the camera's aids (docs/CAMERA.md): the
    // telegraph on the ground while it winds up a swing, and the marker at the
    // screen's edge when it's out of view. Rebuilt by updateEnemies().
    struct Threat {
        Vector3 pos;
        float yawDeg = 0.0f;
        float reach = 0.0f;     // its swing lands inside this
        float windup = -1.0f;   // 0..1 through the wind-up to the impact; -1 not swinging
        bool ring = false;      // a slam: it lands all around, drawn as a ring
        bool heavy = false;     // a boss's heavy blow: it goes through a held guard
        bool unparry = false;   // no parrying it: a kick, a boss's heavy (a red "!" over it)
        float head = 2.6f;      // how high over its feet the "!" goes
        int skill = 0;          // the skill it carries (EnemySkills.h): the mark in its colour
    };
    std::vector<Threat> threats_;
    float skillGap_ = 0.0f;       // between two enemies' skills
    float parryHabit_ = 0.0f;     // how much the player parries of late: the clever feint more
    float harder() const;         // how hard the place is, for their wits (EnemySkills::iq)
    void landSkill(const EnemyFighter& e, bool guarded);
    int guardRating() const { int d = debugGuardRating_.load(); return d >= 0 ? d : player_ ? player_->guardRating() : 0; }
    std::atomic<int> debugSkills_{0}, debugGuardRating_{-1};
    float ratingSaid_ = 0.0f;     // seconds before it's said again that the guard is too weak
    void noteThreat(const EnemyFighter& e);
    void updateEnemies(float deltaTime);
    // Enemy cards on screen (EnemyCards.h).
    int movesetInHand() const;
    float playerBlowOn(float defense, int move) const;
    float blowOnPlayer(float damage) const;

    // Shove from the last hit taken (world units/s), decaying quickly.
    Vector3 enemyKnock_{0, 0, 0};

    // The player falls with the death clip before respawning (input and
    // enemy attacks stop meanwhile).
    bool playerDying_ = false;
    float playerDyingTimer_ = 0.0f;
    void resolveBodyCollisions();
    // Parry: the render thread opens the window for the last moments of
    // the engaged enemy's wind-up (in reach); an attack press inside it
    // (handleAttack(), UI thread) parries that swing - one press per swing,
    // a press outside it is an ordinary attack.
    std::atomic<bool> parryWindowOpen_{false};
    // The ultimates' charge (UltCharge.h) and the element ultimates' storms (docs/ULTIMATES.md).
    UltCharge ult_;
    std::atomic<bool> ultSpend_{false};                        // an ultimate spell was queued (UI thread)
    std::atomic<int> ultShown_{0};                             // per mille | streak << 10 | ready << 16
    static constexpr float kUltRadius = 11.0f;
    struct UltStorm {
        bool on = false, finished = false;
        Element element = Element::NONE;
        Vector3 at{0, 0, 0};
        float t = 0.0f;
        int beat = 0;
        Spell spell{};
        std::string skill;
        float scale = 1.0f;
        std::vector<const Monster*> struck;                   // by the wave going out
        struct Rock { Vector3 from, to; float t = 0.0f, life = 0.6f; };
        std::vector<Rock> rocks;
    } storm_;
    void beginUltimate(const std::string& name);              // the cut-in, and nothing can stop it
    void startUltStorm();
    void stepUltStorm(float dt);
    void stormHit(const Vector3& at, float from, float to, float share, int reel, bool once = false);
    void moveFoes(const Vector3& at, float r, float in, float round, float dt);
    void ultFinale();

    // The first fight's lessons (Tutorial.h): what's being taught, for the HUD ("step|hits|done|praise|managed").
    Tutorial tutorial_;
    bool tutorialWakeSaid_ = false;
    Tutorial::Step tutorialLogged_ = Tutorial::OFF;
    std::atomic<int> tutorialShown_{0};
    void updateTutorial(float dt);
    bool rankTrialActive_ = false;
    int trialScore_ = 0;
    int trialTarget_ = 0;
    std::string trialResult_;          // shown on the HUD for a while after a trial ends
    // A line over the objective for a moment (objectiveText): 1 no magic yet,
    // 2 the collar drinks a cast, 3 the collar's broken, 6 mineNotice_.
    std::atomic<int> hudFlash_{0};
    std::atomic<float> hudFlashTimer_{0.0f};
    float trialResultTimer_ = 0.0f;
    void addTrialScore(int points);
    void endRankTrial(bool earned);

    // The dungeon run on now (DungeonStages.h).
    struct DungeonRun {
        bool inside = false;      // in the arena (from the first stage until they leave or fall)
        bool on = false;          // a stage being fought
        bool stopPending = false; // a rank trial earned mid-fight: stop on the next step
        int dungeon = 0, stage = 1, tier = 0, extra = 0;   // extra: a trial's stages past 10
        bool band = false;
        Dungeons::Stage plan;
        int pull = 0;             // pulls sent so far
        float time = 0.0f, lowest = 1.0f, gap = 0.0f;
        int phase = 0;            // the boss's calls made (0..2)
        float damage = 0.0f, lastHp = -1.0f;   // health lost this stage (the score)
        Vector3 returnPos{0, 0, 0};
        int territory = -1;       // a territory battle (TerritorySystem.h): which one
        bool defend = false;
        float boost = 0.0f;       // a title's extra damage in it
        int roster = 1;           // fighters: the player and the allies
        int rift = 0;             // a rift run's level (0: a dungeon stage)
        uint16_t currents = 0;    // its currents (Rifts::Current)
        bool overTime = false;    // the clock ran out: it closes, but pushes nothing
    };
    struct DungeonAsk { bool start = false; int dungeon = 0, stage = 1, tier = 0; bool band = false, trial = false, leave = false;
                        int territory = -1; bool defend = false; float boost = 0.0f; int soldiers = 0, mages = 0; int rift = 0; };
    DungeonRun dungeon_;
    DungeonAsk dungeonAsk_;
    std::mutex dungeonMutex_;
    std::string stageResult_;
    void beginDungeonStage(int dungeon, int stage, int tier, bool band, bool trial);
    void updateDungeon(float deltaTime);
    void finishDungeonStage();
    Rifts::Plan riftPlan_;    // the rift run on now
    void finishRift();
    void leaveDungeon();
    void setStageResult(const std::string& r) { std::lock_guard<std::mutex> l(dungeonMutex_); stageResult_ = r; }

    // Allies (docs/TERRITORY_BRIEF.md step 5): the hired fighters beside the
    // player in a territory battle. They keep near the player, go for the
    // nearest enemy, strike it, and take the blows aimed at them (enemies go
    // for whoever is nearest, player or ally). Soldiers fight with the
    // longsword; mages cast from range. Render thread only.
    struct Ally {
        Vector3 pos{0, 0, 0};
        float yawDeg = 0.0f;
        CharacterAnimState anim;
        float hp = 100.0f, maxHp = 100.0f, damage = 10.0f;
        bool mage = false, female = false;
        int look = 0;             // which head
        float swing = 0.0f;       // seconds to the next blow
        float hitFlash = 0.0f;
        float watch = 0.0f, detour = 0.0f;   // steering round solid things (as EnemyBrain)
        int detourSide = 1;
        int guildmate = -1;       // an answered guild call's helper (kGuildmates), -1 a hired hand
        bool down() const { return hp <= 0.0f; }
    };
    // Guild calls, offline first (claude/economy-guild-pitch.md; Cameron 18 Dec): against a boss, call your guild
    // and up to eight guildmates who are "ready to help" join on autoplay with their real gear and skills. Loot
    // goes by the work done; a boss's first clear pays more, and its card says so. [placeholder] Until there are
    // real guilds, the guildmates are stand-ins (kGuildmates) built from the player's level; once per boss fight.
    struct Guildmate { const char* name; int levelOffset; bool mage; bool female; bool ready; };
    static const Guildmate kGuildmates[8];
    bool guildCallable() const;            // a boss is engaged and the guild hasn't been called on it
    std::string callGuild();               // brings in the ready ones; the line for the screen
    const Monster* guildCalledOn_ = nullptr;
    // Damage on the engaged boss: the player's own and the guild's (for the shares).
    const Monster* dealtOn_ = nullptr;
    float dealtPlayer_ = 0.0f, dealtGuild_ = 0.0f;
    bool guildBlow_ = false;
    std::vector<Ally> allies_;
    void spawnAllies(int soldiers, int mages);
    // Utility perks in a fight (UtilityPerks.h): Sneak's ambush, the Drinker Rune, Summoning's shades.
    float ambush(bool unseen);
    void drinkLife(float dealt);
    void updateShades(float deltaTime);
    bool shadeFight_ = false, shadesOut_ = false;
    bool allyBlow_ = false;
    // Hidden magic's signature effects (HiddenMagic.h): what a spell of it does to an enemy it
    // hits (reel may be raised: Blast knocks back), and what plays out after (lava, a chain).
    void hiddenEffect(Element el, EnemyBrain& b, const Vector3& pos, const Monster* m, float dealt, int& reel);
    void updateHiddenMagic(float deltaTime);
    struct LavaPool { Vector3 pos; float life, dps, tick; };
    std::vector<LavaPool> lavaPools_;
    struct Chain { Vector3 from; const Monster* skip; float damage; };
    std::vector<Chain> chains_;      // an ally's blow is landing (processHit/hurtSquadMember): the player's perks stay out
    int explorerZone_ = -1000;   // Cartographer's Born Explorer: the zone already drawn
    void updateAllies(float deltaTime);
    int alliesDown(bool mages) const { int n = 0; for (const auto& a : allies_) if (a.down() && a.mage == mages) n++; return n; }
    // The plan's horde for a roster (waves x hordePerFighter x roster), no pull over kMaxLivePull.
    static void scaleHorde(Dungeons::Stage& plan, int roster, float perFighter);
    static constexpr int kMaxLivePull = 6;   // (10 at once ran ~10 ms over budget on the test phone)
    // A squad enemy takes a blow (the player's or an ally's), and falls if it's the last.
    void hurtSquadMember(SquadMonster& m, float dealt, const std::string& skill, bool heavy);
    // A group that comes on together: the first is the locked target, the rest
    // fight beside it (`adds`: they join the fight already on).
    void spawnGroup(const std::vector<EncounterWave>& group, bool adds, int level);

    std::atomic<bool> parryPending_{false};


    Vector3 playerPos_;
    Vector3 subMapPos_;
    bool subMapActive_;
    bool inSubMap_;
    SubMapType currentSubMapType_;

    // The last EnvironmentType the player safely reached BASE in (town/stage
    // hub) - not the zone they were fighting in. Where handlePlayerDeath()
    // sends them back to on death, per-quest progress untouched since dying
    // never resets QuestManager state.
    EnvironmentType lastSafeZoneEnv_;

    // Latest joystick vector from the UI thread (handleMove()), read by
    // updatePlayerMovement() on the render thread - atomics so the two
    // threads never race on a half-written value. Unit-circle clamped, x =
    // screen right (+world X), y = screen down (+world Z).
    std::atomic<float> moveInputX_{0.0f};
    std::atomic<float> moveInputY_{0.0f};
    // Dodge/roll button presses, queued from the UI thread and started by
    // updatePlayerMovement() on the next frame.
    std::atomic<bool> dodgeRequested_{false};
    // The healing potion (kFlasks in SimShared.h; docs/TUTORIAL.md).
    std::atomic<bool> healRequested_{false};
    std::atomic<int> flasksShown_{0};
    int flasks_ = 3;
    float drinkWait_ = 0.0f, drinkT_ = -1.0f, drinkFrom_ = 0.0f, healOver_ = 0.0f;   // asked for; into a drink (-1: not); health at its start; still healing
    void updateFlasks(float dt);
    int flaskMost() const;
    float flaskHeals() const;
    static inline std::atomic<int> debugAutoHeal_{0};
    std::atomic<bool> switchTargetRequested_{false}, unlockTargetRequested_{false}, lockShown_{false};
    bool lockOn_ = false;       // locked on, by choice: the view, the body and every blow stay on the target till it's let go
    float lockIdle_ = 0.0f;     // seconds with nobody to be locked on to
    bool lockedOn() const { return lockOn_ && state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead() && !inSubMap_ && !unseen(enemyBrain_); }
    void updateLock(float dt);
    // A target picked with the TGT button stays the target (auto lock-on
    // won't steal it) until it dies or the player leaves lock range.
    bool targetPinned_ = false;
    // Camera yaw around the player (radians, 0 = the default view from +z);
    // it turns to look past the player at the target. The stick turns with it.
    float camYawRad_ = 0.0f;

    std::atomic<bool> rollRequested_{false};
    // Attack/parry animations requested by handleAttack() (UI thread) -
    // started on the render thread, which owns playerAnim_.
    std::atomic<bool> attackAnimRequested_{false};
    std::atomic<bool> attackHeavyRequested_{false};
    std::atomic<bool> parryAnimRequested_{false};
    // The swing in progress (see kOneHandedMoves in Renderer.cpp): which
    // move, damage/skill locked in when it started, whether its strike has
    // landed, and a tap buffered to chain into the next combo hit.
    int currentMove_ = -1;
    int currentMoveset_ = 0;   // which weapon's moves currentMove_/lastMove_ index (Moveset)
    float strikeDamage_ = 0.0f;
    std::string strikeSkill_;
    bool strikeHeavy_ = false;
    bool strikeDone_ = false;
    bool comboQueued_ = false;
    // After a combo hit ends, a tap within kComboGrace still continues the
    // chain (lastMove_ is the hit that ended).
    int lastMove_ = -1;
    float comboGraceTimer_ = 0.0f;
    void startMove(int move, const SkeletalModel* skel, const char* clipOverride = nullptr);

    // --- The greatsword's three styles (docs/WEAPON_STYLES_GREATSWORD.md).
    // Their clips come from tools/warden/gs_styles.py and carry their own
    // events (hit windows, cancel points, armour, knockback, grip switches,
    // the draw's grab...), which drive the moves here. ---
    enum class GsStyle { MONTANTE = 0, ZWEIHANDER = 1, SPADONE = 2 };
    GsStyle gsStyle() const;
    // A greatsword in hand, in play (not the creator), and the body has its clips.
    bool gsArmed() const;
    // Sword and shield: the shield carried picks the style (0 none, 1 buckler,
    // 2 scutum: the shield wall, 3 round shield).
    int shieldStyle() const;
    bool ssArmed() const;
    // The bow: its style (0 horse-archer, 1 longbow, 2 kyudo) and its state.
    int bowStyle() const;
    // The spear: its style (0 qiang, 1 Fiore, 2 spear and shield).
    int sprStyle() const;
    // The longsword: 0 Liechtenauer, 1 Fiore, 2 armoured half-sword.
    int lsStyle() const;
    bool lsArmed() const;
    // Twin blades: 0 double weave, 1 long and short. Daggers: 0 reverse grip,
    // 1 Fiore's dagger locks, 2 thrown knives.
    int tbStyle() const;
    bool tbArmed() const;
    int dgStyle() const;
    bool dgArmed() const;
    // Fist weapons: 0 caestus boxing, 1 pankration, 2 focus gauntlets.
    // The staff: 0 quarterstaff, 1 bojutsu, 2 the caster's staff.
    int fstStyle() const;
    bool fstArmed() const;
    // A mage's staff: every attack is a cast (a tap a spell, a hold the charged cast, a parry's answer
    // the ground cast); it never swings. Muted: the collar holds the magic, so it does nothing.
    static constexpr float kEmergeTime = 2.6f, kEmergeHidden = 0.8f;
    static bool unseen(const EnemyBrain& b) { return b.emerge > kEmergeTime - kEmergeHidden; }
    // How lit an enemy coming out of the dark is: 0 a black shape .. 1 itself.
    static float emergeLight(const EnemyBrain& b) {
        float t = std::clamp(1.0f - b.emerge / (kEmergeTime - kEmergeHidden), 0.0f, 1.0f);
        return t * t * (3.0f - 2.0f * t);
    }
    // In the close views a fresh group comes out of the dark, 15 to 18 m off to one side, instead of
    // standing up in front of the player: the engaged enemy (if `leader`) and the squad from
    // `firstSquad` on. Call with squadMutex_ held.
    void comeFromDark(size_t firstSquad, bool leader);
    Vector3 darkSpot(float sideDeg, float dist) const;
    virtual bool closeView() const { return false; }
    virtual bool firstPerson() const { return false; }
    // A spell striking one foe, its damage worked out against that foe (reel: the reaction, -1 none).
    void spellStrike(const Monster* m, const Spell& spell, float scale, const std::string& skill, int reel);
    bool creatorMage() const { return creatorMode_ && creatorHeld_ == WeaponType::TWO_HANDED && heldKind() == WeaponKind::MAGE_STAFF; }
    bool mageStaff() const;
    bool staffMuted() const;
    // The spell a tap casts: the quick attack's, or with a mage's staff and none set, bulletSpell().
    const Spell* tapSpell() const;
    inline static std::atomic<bool> debugNoMana_{false};   // debug: the mana held at nothing (it comes back too fast to test without)
    int stfStyle() const;
    bool stfArmed() const;
    float castCharge_ = 1.0f;       // a held cast's charge (fst_foc_cast_charged, stf_cast_channel)
    void weaponCast(const std::string& clip);   // a `cast` event: the first spell, or raw force
    void areaBlow();                // an `area` event: everyone round the blow
    // Axes: 0 Dane axe (a Dane Axe in hand), 1 bearded axe and shield, 2 thrown
    // (the bearded axe's two). Maces: the weapon decides - 0 mace and shield,
    // 1 pollaxe, 2 great hammer.
    int axStyle() const;
    bool axArmed() const;
    int mhStyle() const;
    bool mhArmed() const;
    bool twoHandedAxMh() const { return (axArmed() && axStyle() == 0) || (mhArmed() && mhStyle() != 0); }
    int throwingAxes_ = 3;
    // Debug builds' test aid (--ez tough true): enemies take 8x the beating, the player none.
    inline static std::atomic<bool> debugTough_{false};
    // Debug: the game plays itself, but for the talking ("live play 1" a beginner, 2 one who parries): goes where the story
    // points, does each lesson, fights, drinks when hurt. For going through the opening in one go (docs/TEST_MODES.md).
    inline static std::atomic<int> debugPlay_{0};
    float playWait_ = 0.0f, playSay_ = 0.0f;
    bool playDodged_ = false; bool playBehind_ = false;
    std::string playEnc_;   // (the masher comes to each story fight at full health, so the test is fair)
    void updatePlayItself(float dt);
    // The katana: 0 iaijutsu (fights from the scabbard), 1 kenjutsu. The chakram: 0 Nihang throws, 1 held.
    int katStyle() const;
    bool katArmed() const;
    int chkStyle() const;
    bool chkArmed() const;
    int ringsOut_ = 0;              // chakram in flight
    void throwRing(float curve);
    void updateRings(float deltaTime);
    int knives_ = 8;                // thrown knives on the belt
    float knifeRefill_ = 0.0f;
    bool parryWindow_ = false;      // parry_open..parry_close: a blow from the front is turned aside
    void throwKnife(float spreadDeg);
    int chain_ = 0;                 // Liechtenauer: hits chained without a gap
    bool grabbed_ = false;          // a grapple holds the engaged enemy
    bool sprArmed() const;
    WeaponKind heldKind() const;
    // A shield is in use with what's in the right hand (sword, or the spear's shield style).
    bool shieldUser() const;
    bool bowArmed() const;
    int arrows_ = 24;               // in the quiver
    bool bowAtFull_ = false;        // the held draw reached draw_full
    float bowCharge_ = 0.0f;        // seconds held at full draw
    float quiverRefill_ = 0.0f;
    void bowRelease(const std::string& clip);
    // A weapon with its own styled clips is out (the greatsword, sword and shield):
    // its code ("gs", "ss"), or empty.
    std::string styledCode() const;
    bool styled() const { return !styledCode().empty(); }
    bool blocking_ = false;          // the shield is raised (ATK held)
    bool guardUp_ = false;           // the guard is up this frame (not mid-swing, not broken)
    float guardAt_ = -10.0f, guardOut_ = 0.0f;   // when it was last pressed (blowClock_); seconds left broken
    bool guardFresh_ = false;        // that press can still be a perfect parry
    bool pcGuardWas_ = false;        // pcGuard_ last frame
    float guardGrip_ = 0.0f;         // 0 the sword held as usual .. 1 turned over in the hand for the guard (reverse grip)
public:
    // The PC's F key, held: the player guards, every blow cut to 1 point (Character::guarded). The phone never sets it.
    static inline std::atomic<bool> pcGuard_{false}, pcGuardTap_{false};   // held now; pressed since the last frame
    static void pressGuard(bool down) { if (down) pcGuardTap_.store(true); pcGuard_.store(down); }
    float evadeAt_ = -10.0f, evadePrev_ = -10.0f, evadeCost_ = 0.0f, evadePaid_ = -10.0f;   // (blowClock_) when the last two dodges or rolls began
    float sureCritUntil_ = -1.0f;   // a perfect dodge: the next blow before then is a critical
    float drinkSafeUntil_ = -1.0f;  // a perfect roll: a drink begun before then can't be knocked away
    inline static std::atomic<int> debugAutoEvade_{0};   // debug: 1 dodges, 2 rolls, just before each blow lands ("live autoevade N")
    void perfectEvade(bool roll);
    // Proctor Dunmore's fight: his plates, the stuck baton, his second stage.
    const Monster* proctor_ = nullptr;
    int proctorStage_ = 0, proctorPlates_ = 0;
    float proctorWear_ = 0.0f, proctorStuckUntil_ = -1.0f;
    bool proctorWasStuck_ = false;   // (the frame his baton comes free: the shove)
    bool proctorHeldBack_ = false;
    static bool isProctor(const Monster& m) { return m.getName() == "Proctor Dunmore"; }
    // Boss types (claude/boss-types.md): Skarn the agile one, Spotted Grin the commander, Red-Crest the caster.
    static bool agileBoss(const Monster& m) { return m.getName() == "Skarn Grey-Hide"; }
    static bool commanderBoss(const Monster& m) { return m.getName() == "Spotted Grin"; }
    static bool casterBoss(const Monster& m) { return m.getName() == "Red-Crest Lieutenant"; }
    void bossTypeTick(EnemyFighter& e, float deltaTime);
    int packCallLevel_ = 0;   // the commander's calls, the caster's ward coming back
    // A boss's card line (claude/boss-types.md: "a boss's card hints at the type, so a loss teaches something").
    // The Proctor's fills in after a first meeting, and names his back only once they've found it (three sure
    // crits from behind). [placeholder wording]
    std::string bossHint(const Monster& m) const;
    std::string bossCardLine(const Monster& m) const;   // bossHint + the first-clear reward
    bool proctorKnown_ = false;   // met before this fight (story flag proctor_fought)
    int proctorBackCrits_ = 0;
    void proctorMeet(const Monster& m);
    float proctorBlow(Monster& m, float damage, bool heavy, bool opened);
    void proctorRises();
    // His fight's own lessons (Cameron: "the first chance for perfect roll/dodge/parry slows down and gives the button"):
    // 1 parry (a plain swing), 2 dodge (a kick), 3 roll (his heavy). Once each, kept in story flags pl_parry, pl_dodge, pl_roll.
    int bossLessonSwing_ = 0, bossLessonNow_ = 0, bossLessonTries_[4] = {}, proctorSwings_ = 0, greySwings_ = 0;
    float greyLungeAt_ = -100.0f;   // (blowClock_) his last lunge: not again for kGreyLungeGap
    static constexpr float kGreyLungeGap = 6.0f;
    std::atomic<bool> bossLessonSlow_{false};
    static constexpr float kBossLessonSlow = 0.1f;   // the world's speed while the lesson's blow comes in
    static constexpr float kBossLessonFloor = 0.7f;
    static constexpr float kBossLessonHurts = 0.3f;  // the share of a lesson's blow that lands, if it does  // he can't go below this till they're done
    static const char* bossLessonFlag(int w) { static const char* k[4] = {"", "pl_parry", "pl_dodge", "pl_roll"}; return k[w & 3]; }
    bool bossLessonsPending() const;
    void bossLessonDone(int which, bool managed);
    float parryUntil_ = -1.0f;      // a blow up to then (blowClock_) is parried
    static inline std::atomic<int> debugAutoGuard_{0};   // checks: 1 presses the guard as each blow is about to land
protected:
    bool blockWindow_ = false;       // the current move keeps the shield up (block_open..block_close)
    bool blockActive() const { return blocking_ || blockWindow_; }
    // Friendly fighters within r of pos (the story's people standing with you).
    virtual int alliesNear(const Vector3& pos, float r) const { return 0; }
    // This style's clip for a role: "idle", "walk", "run", "dodge", "parry",
    // "hit_light", "hit_heavy", "stagger", "death".
    std::string gsClip(const char* role) const;
    void updateGreatsword(const SkeletalModel* skel, float deltaTime, float stick, const Vector3& stickDir, bool canMove);
    // Handles the current move's events between clip times t0 and t1.
    void gsEvents(const SkeletalModel* skel, const std::string& clip, float t0, float t1);
    void gsDisarm(const Monster* who);
    bool gsTrailOn() const;     // the move's blade trail is showing
    void gsReset();             // a move ended: its windows close
    std::atomic<int> gsStyle_{0};
    bool gsHalf_ = false;       // zweihander: the front hand on the ricasso (half-sword)
    bool gsIron_ = false;       // spadone: in porta di ferro alta (else guardia di testa)
    bool gsWindow_ = false;     // a hit window is open
    bool gsCancel_ = false;     // the move has reached cancel_open
    bool gsArmor_ = false;      // an armour window: big hits don't interrupt
    bool gsCycling_ = false;    // montante: the figure-eight, held
    bool gsPressCycled_ = false;
    bool gsHeavyQueued_ = false;   // a held press mid-swing: the grip/guard change waits for cancel_open   // this press already went into the cycle (its release isn't a tap)
    bool gsSheathed_ = true;    // the sword is on the back
    std::string gsSheath_;      // "gs_draw"/"gs_sheathe" playing over the arms, or empty
    float gsSheathT_ = 0.0f;
    bool gsDropped_ = false;    // dying: the sword has left the hands
    float gsDropT_ = 0.0f;
    float gsDropM_[16] = {};
    float gsGripM_[16] = {};    // the sword's matrix last frame (raw skin space)
    std::atomic<bool> attackHeld_{false};
    std::atomic<long long> attackDownMs_{0};
    // Auto lock-on: makes the nearest living enemy (within kLockOnRange) the
    // engaged one and turns the player to face it. Called on attack/cast.
    void lockOnNearest();
    void cycleTarget();
    void swapEngagedWith(int squadIndex);   // squadMutex_ must be held

    // Spells: handleSpell() (UI thread) validates and pays for a cast, then
    // queues it here; the render thread plays the off-hand cast and fires
    // the projectile at the release moment. Projectiles used to be pushed
    // straight from the UI thread while render() iterated them.
    // Its damage is worked out when the spell leaves the hand, against whoever is the target then.
    struct PendingCast {
        Spell spell{};
        Element element = Element::NONE;
        std::string skill;
        int tier = 0;
        float scale = 1.0f;   // the cast combo's share
        bool plain = false;   // thrown with the shared casts (this rig lacks the element's own)
        int hands = 0;        // CastHands (SimShared.h) as the cast began
        Element wardMove = Element::NONE;   // a ward: the element whose move raises it (wardCastFor)
    };
    // Pays for an attack spell and queues its cast; false if it can't go (one already waits, no mana,
    // or an ultimate with nobody to aim at).
    bool queueCast(const Spell& spell);
    // Pays for a ward and queues its cast (docs/CINEMATIC.md section N); raiseWard puts it up.
    bool queueWard(const Spell& spell);
    void raiseWard(Element element, int level = 1);
    void enemyRaisesWard(EnemyFighter& e);                                      // a captain, as the fight starts
    float enemyWardTakes(EnemyBrain& b, const Monster& m, float damage, const std::string& skill);   // what gets past it
    void updateBlockWard(bool guardUp);
    bool blockWardUp_ = false;
public:
    std::string blockWardName() const { return player_ ? player_->blockWard() : std::string(); }
    void setBlockWard(const std::string& spell) { if (player_) player_->setBlockWard(spell); }
    bool isWardSpell(const std::string& spell) const { const Spell* s = player_ ? player_->findSpellByName(spell) : nullptr; return s && s->isWard; }
protected:
    void wardRiposte(EnemyFighter& e);   // a perfect parry with a ward up: the attacker gets its element's effect
    void wardEvents();                   // shattered or faded: said once; and wardShown_
    std::atomic<int> wardShown_{0};      // the ward over the health bar: its share of full health (0..100) | element+1 << 8
public:
    int wardShown() const { return wardShown_.load(); }
protected:
    // Someone to aim a spell at: the engaged enemy, alive and within lock-on range.
    bool spellTarget() const;
    // A tap of the attack button as the quick attack's spell; false: the weapon swings instead.
    bool quickCast();
    std::mutex castMutex_;
    std::vector<PendingCast> castQueue_;   // at most one waiting
    PendingCast activeCast_;
    bool castReleased_ = true;
    int castStep_ = 0;   // which cast of the spell combo is playing (see kCastCombo)
    // Deals one sword strike to whatever is in the strike zone in front of
    // the player - see kStrikeOffset/kStrikeRadius.
    void performMeleeStrike();
    // Lands this swing on every enemy caught(ground position, body radius)
    // accepts, each once a swing - the locked target and the squad alike.
    void strikeCaught(const std::function<bool(const Vector3&, float)>& caught);
    void strikeSquadMember(SquadMonster& m);
    // The blade's sweep this frame (from the last sample to the newest).
    void strikeAlongBlade(const SwipeSample& was, const SwipeSample& now);
    std::vector<const Monster*> strikeHits_;   // who this swing has already hit
    void looseArrow();
    // Root-motion action in progress (roll/attack): the clip's travel so far
    // and the facing it's applied along (see updatePlayerMovement()).
    Vector3 rootMotionPrev_ = {0, 0, 0};
    float rootMotionYawDeg_ = 0.0f;

    Vector3 playerVelocity_ = {0, 0, 0};
    // Facing, in degrees about +Y; 0 = facing +Z (toward the camera), which
    // is how the Warden rig is authored.
    float playerYawDeg_ = 0.0f;
    // Active dodge/roll burst: direction (unit, XZ) and speed while
    // dodgeTimer_/rollTimer_ count down.
    Vector3 dashDir_ = {0, 0, 0};
    float dashSpeed_ = 0.0f;

    Vector3 monsterPos_ = {0, 0, -5};
    MonsterRace currentMonsterRace_ = MonsterRace::ORC;

    bool creatorMode_ = false;

    WeaponType creatorHeld_ = WeaponType::NONE;
    float creatorDraw_ = 0.0f;

    bool creatorGsDraw() const;
    float creatorGrabAt() const;     // where in the draw (0..1) the hand takes the weapon

    CharacterAnimState playerAnim_ = [] { CharacterAnimState s; s.cine = true; s.rollEase = true; return s; }();
    // Cinematic beats: hit freeze, slow motion on a kill, camera jolt (Renderer::cineScale).
    float hitStop_ = 0.0f, slowMo_ = 0.0f, camShake_ = 0.0f, camPunch_ = 0.0f;
    // A finishing blow's close-up (seconds left): the camera swings in beside the player.
    float killCam_ = 0.0f;
    int killCount_ = 0;
    // Hit reactions laid over any clip (GAMEPLAY_UPGRADE_1 step 2): the trunk
    // snaps away from where the blow came from (front, back or a side) and
    // springs back; a heavier blow bends it further.
    struct Flinch { float t = 10.0f; float dirX = 0.0f, dirZ = 0.0f; float deg = 0.0f; };
    Flinch flinch_;
    void flinchFrom(const Vector3& from, float share);
    int cineKill_ = 0;   // set by a kill this step: 1, 2 heavy
    CharacterAnimState enemyAnim_;

    // Void-fall physics: once the player wanders past the current stage's
    // terrain edge (isPlayerWithinMapBounds()), they stop being clamped to
    // groundHeight() and free-fall under gravity instead. Falling past
    // kVoidDeathY (see Renderer.cpp) triggers handlePlayerFallDeath().
    bool playerFalling_ = false;
    float playerFallVelocityY_ = 0.0f;
    float playerFallY_ = 0.0f;

    // Smoothed ground Y the player's rendered position eases toward each
    // frame, so uneven ground reads as a gentle slope instead of
    // snapping (a no-op on the flat plane; matters again with terrain).
    float playerGroundedY_ = 0.0f;
    bool playerGroundedYInitialized_ = false;

    // Where the player stands this step (ground height eased, or falling).
    Vector3 playerGroundedPos_{0, 0, 0};
    // The blade, traced from the player's own posed skeleton each step (not
    // from the drawn sword): its sweep is what a swing hits.
    SwipeSample bladeWas_{}, bladeNow_{};
    bool bladeValid_ = false;
    SwipeSample bladeWasL_{}, bladeNowL_{};   // the left hand's blade (twin blades)
    bool bladeValidL_ = false;
    Vector3 bladeVelocity_{0, 0, 0};
    void traceBlade(float deltaTime);
    void traceBladeLeft(float deltaTime);
    // The held weapon's grip matrix (raw skin space) for skel posed by
    // jointMatrices, st's per-clip wrist corrections applied.
    static bool heldMatrix(const SkeletalModel& skel, const std::vector<float>& jointMatrices,
                           const CharacterAnimState* st, const char* hand, float* out);

    // --- Hooks the drawing side provides ---
    virtual const SkeletalModel* currentPlayerSkeletal() const = 0;
    // The player's bodies, for allies (they wear them, as the story's people do).
    virtual const SkeletalModel* playerSkeletalFor(bool female) const { return currentPlayerSkeletal(); }
    virtual const SkeletalModel* currentEnemySkeletal() const = 0;
    virtual EnemyKind kindFor(MonsterRace race, MonsterClass cls) const = 0;
    // A named boss with a model of his own (the Collar-Master): his kind, else the race and rank's.
    virtual EnemyKind namedKind(const Monster& m, EnemyKind byRace) const { (void)m; return byRace; }
    virtual float groundHeight(float worldX, float worldZ) const = 0;
    virtual float playerBodyScale() const = 0;
    virtual void notifyPlayerDied() = 0;
    virtual void siloCollide(Vector3& pos, float radius) const = 0;
    // The held weapon's blade length (its model's reach along +Y), 0 = none.
    virtual float heldBladeLength() const = 0;
    virtual float leftBladeLength() const { return 0.0f; }   // a blade in the left hand too (twin blades)
    // Solid scenery (tree trunks, boulders) pushes bodies out.
    virtual void solidsCollide(Vector3& pos, float radius, float below = -1e9f) const = 0;   // (solids whose tops are under `below` don't count)
    // Where auto-track runs to: the tracked quest's waypoint (the compass's target).
    virtual bool autoTrackTarget(float& x, float& z) { return false; }
    virtual bool autoTrackPerson() const { return false; }   // it's someone to talk to: up to them, not just near
    // A territory battle ended: the owner updates the campaign and returns
    // "TITLE|line" for the result card.
    virtual std::string onTerritoryBattle(int territory, bool won, bool defend) { return "BATTLE OVER|"; }
    // A dungeon's boss beaten for the first time: the owner asks the player its fate (FateSystem.h).
    virtual void onBossDefeated(const std::string& id, const std::string& name) {}
    std::atomic<bool> autoTrack_{false}, autoArrived_{false};
    float autoSteerTimer_ = 0.0f, autoSteer_ = 0.0f;
    int autoSide_ = 1;
    // AUTO's detour is held until the straight way is clear for a while (it used to snap straight
    // back every 0.25 s and zig-zag along walls), and being stuck in place flips it round.
    float autoHold_ = 0.0f, autoStuckTimer_ = 0.0f;
    Vector3 autoStuckFrom_{0, 0, 0};
    // Whether a race's own rig is loaded (spawning falls back to orcs).
    virtual bool hasEnemyRig(MonsterRace race) const = 0;
    // Points spent on the character sheet but not yet committed (no autosave then).
    virtual bool pointsDraftOpen() const { return false; }
    // The target card's text (the HUD), refreshed as the fight moves.
    virtual void refreshTargetCard(float deltaTime) {}
    // After the player has moved (the story and the camp, still drawing-side).
    virtual void afterPlayerMoved(float deltaTime) {}
};

#endif // RIFTS_SIMULATION_H
