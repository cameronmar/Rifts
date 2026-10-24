#ifndef ANDROIDGLINVESTIGATIONS_RENDERER_H
#define ANDROIDGLINVESTIGATIONS_RENDERER_H

#include <EGL/egl.h>
#include <jni.h>
#include <memory>
#include <vector>
#include <string>
#include <map>
#include <mutex>

#include "Model.h"
#include "Shader.h"
#include "Camera.h"
#include "Transform.h"
#include "WorldSystem.h"
#include "GameEnums.h"
#include "Monster.h"
#include "SkeletalModel.h"

struct android_app;
class Character;

enum class GameState { BASE, COMBAT };

enum ModelIndex {
    MODEL_GROUND = 0,
    MODEL_PLAYER_SPRITE,
    MODEL_ENEMY_SPRITE,
    MODEL_TREE_SPRITE,
    MODEL_PLAYER_BODY,
    MODEL_PLAYER_HEAD,
    MODEL_PLAYER_LIMB,
    MODEL_NPC_BODY,
    MODEL_PROP, // Used in 1007-line version
    MODEL_PROP_TRUNK,
    MODEL_PROP_LEAVES,
    MODEL_ENEMY_BODY,
    MODEL_ENEMY_HEAD,
    MODEL_PROJECTILE,
    MODEL_MAGIC_PROJECTILE,
    MODEL_DUST,
    MODEL_LOOT_GOLD,
    MODEL_LOOT_STONE,
    MODEL_DAMAGE_TEXT,
    MODEL_SUBMAP,
    MODEL_BEAM,
    MODEL_COUNT
};

class Renderer {
public:
    Renderer(android_app *pApp);
    virtual ~Renderer();

    // Window/EGL surface lifecycle, driven by main.cpp's handle_cmd() on
    // APP_CMD_INIT_WINDOW/APP_CMD_TERM_WINDOW. These used to be handled by
    // destroying and reconstructing the *entire* Renderer - which wiped all
    // game state (player_, currentMonster_, quest progress, everything) on
    // every window recreate, including the harmless ones Android does
    // during normal startup/insets/IME churn that have nothing to do with
    // the player backgrounding the app. onSurfaceCreated()/
    // onSurfaceDestroyed() instead rebuild/tear down only the EGL surface,
    // context, shader and GPU-resident models (which genuinely cannot
    // survive a context loss and must reload) while every other member -
    // all actual game state - stays untouched. See main.cpp's handle_cmd().
    void onSurfaceCreated();
    void onSurfaceDestroyed();
    bool hasValidSurface() const { return display_ != EGL_NO_DISPLAY; }

    void handleInput();
    void render();
    void updateUI();

    void spawnMonster();
    void handleAttack(bool isHeavy, long long durationMs);
    bool handleForgeRequest();
    void handleChoiceRequest(int choice);
    void handleNPCTalk(int npcIndex);
    std::vector<std::string> getPlayerInventoryNames();
    std::string getGuildName();
    std::string getGuildTitleName();
    void joinTestGuild();

    std::string getSerializedCharacterData();
    void loadSerializedCharacterData(const std::string& data);

    void initializeCharacter(int order, int gender);

    void setJNIEnv(JNIEnv* env) { env_ = env; }

    void enterStage(int stageIndex = 1);
    void startHordeMode();
    void returnToBase();

    void handleMove(float dx, float dy);
    void handleSpell(int index);
    void handleDodge();
    void handleRoll();
    void toggleSpellEquip(const std::string& skillName);
    void buyMap();

    jbooleanArray getFogOfWar(JNIEnv* env);
    jobjectArray getMapEntities(JNIEnv* env);

    std::vector<std::string> getKnownSpellNames();

    std::vector<std::string> getShopItems();
    bool buyShopItem(int index);

    std::string getMinesInfoText();
    std::string getMissionsInfoText();
    void hireIronMiner();
    void dispatchFirstMission();

    int getPlayerGold();
    std::string getRankInfoText();
    std::string getSquadInfoText();
    void recruitTestSquadMember();

    std::string getSkillTreeHeaderText();
    std::vector<std::string> getSkillsInfo();
    std::vector<std::string> getTreeInfo(const std::string& treeId);
    void investSkillPoint(const std::string& skillName);

    // --- Character Sheet: primary attributes + equipment summary ---
    int getAttributePoints();
    std::vector<std::string> getAttributesInfo();
    void investAttributePoint(const std::string& attrName);
    std::vector<std::string> getEquipmentSlotsInfo();
    std::string getClassSummaryText();

    // --- Forge: real material-backed crafting/upgrading ---
    std::vector<std::string> getForgeMaterialsInfo();
    std::vector<std::string> getForgeStonesInfo();
    std::string getForgeWeaponInfo();
    bool craftWeapon(int metalIndex, int stoneRankIndex, int weaponTypeIndex);
    bool upgradeEquippedWeapon(int stoneRankIndex);

    // --- Inventory: equip gear that was crafted/looted rather than worn immediately ---
    bool equipInventoryItem(int index);

    std::vector<std::string> getEquippedSpells();
    bool areSpellSlotsFull();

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
    };

    void testMagicSystem();
    void spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic = false, const std::string& specialEffect = "", Element element = Element::NONE, const std::string& skillName = "", bool isHeavy = false);
    void processHit(float damage, const std::string& specialEffect = "", const std::string& skillName = "", bool isHeavy = false);
    void handleTap(float x, float y);

    struct DamageText {
        float damage;
        Vector3 pos;
        float timer;
        bool active = true;
    };

    std::string monsterDisplayName() const;
    const Model *currentPlayerModel() const;
    const Model *currentEnemyModel() const;

    // Ground-surface height grid for a terrain mesh that has no hand-baked
    // grid like forest's kForestHeightGrid - built from the mesh's own
    // triangles at load time (buildTerrainHeightField() in Renderer.cpp), in
    // the model's GLBLoader-normalized local space. Public only so that
    // file-local builder can name it.
    struct TerrainHeightField {
        int size = 0;
        float minX = 0, maxX = 0, minZ = 0, maxZ = 0;
        std::vector<float> heights; // size*size, row-major [z][x]
        bool sample(float localX, float localZ, float& outY) const;
    };

private:
    void updateRenderArea();
    void createModels();
    void refreshGroundColor();
    void applyMonsterAttack();
    void grantKillRewards(const std::string& skillName = "", bool isHeavy = false);
    void enterSubMap();
    void exitSubMap();
    void handlePlayerDeath();
    void handlePlayerFallDeath();
    void notifyPlayerDied();
    bool isPlayerWithinMapBounds(float worldX, float worldZ) const;
    void clampToMapBounds(Vector3& pos) const;
    // tint multiplies onto the model's sampled texture color (see uTintColor
    // in the fragment shader); defaults to {1,1,1,1}, a no-op.
    void renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint = {1.0f, 1.0f, 1.0f, 1.0f});

    // --- Skeletal animation: idle/walk/run locomotion plus attack/hit-react
    // one-shots, driven off real gameplay state (frame-to-frame player
    // displacement for locomotion; combat events for one-shots). See
    // SkeletalModel.h for how the clips themselves are loaded/blended.
    struct CharacterAnimState {
        std::string clip = "idle";
        float time = 0.0f;
        std::string oneShot;   // "attack"/"hit" while playing, empty otherwise
        float oneShotTime = 0.0f;
    };
    void advanceAnimState(CharacterAnimState& st, const SkeletalModel* skel, bool moving, bool running, float deltaTime);
    void triggerOneShot(CharacterAnimState& st, const SkeletalModel* skel, const std::string& clipName);
    const SkeletalModel* currentPlayerSkeletal() const;
    const SkeletalModel* currentEnemySkeletal() const;
    // Multiply-tint for a race sharing the Orc placeholder body/rig - see
    // the .cpp for the color table. The active target passes
    // currentMonsterRace_; squad members pass their own race.
    Vector4 enemyRaceTint(MonsterRace race) const;

    // Ground-surface Y for a world (x,z) position anywhere in the open world:
    // forest's precomputed grid, tundra/swamp's load-time TerrainHeightFields,
    // or the base world floor's top surface everywhere else (the walkable
    // gaps between regions).
    float groundHeight(float worldX, float worldZ) const;

    TerrainHeightField tundraHeightField_;
    TerrainHeightField swampHeightField_;

    android_app *app_;
    EGLDisplay display_;
    EGLSurface surface_;
    EGLContext context_;
    EGLint width_;
    EGLint height_;

    bool shaderNeedsNewProjectionMatrix_;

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

    std::unique_ptr<Camera> camera_;
    std::unique_ptr<Shader> shader_;
    std::vector<Model> models_;
    std::unique_ptr<Character> player_;
    std::unique_ptr<Monster> currentMonster_;

    // Extra enemies visible alongside currentMonster_ for a wave - 4
    // concurrent rigged orcs total (see spawnMonster()) - and for Horde
    // Mode's multi-entity stress test. Only currentMonster_ is the interactive
    // target - see spawnMonster() for how a wave is rolled and the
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

    JNIEnv* env_;

    std::vector<Projectile> activeProjectiles_;
    std::vector<DamageText> activeDamageTexts_;
    float monsterHitTimer_;
    float playerHitTimer_ = 0.0f;
    float playerLevelUpTimer_;
    int lastKnownPlayerLevel_;
    float dodgeTimer_;
    float rollTimer_;
    float monsterDeathTimer_;
    bool isMonsterDying_;

    struct DustParticle {
        Vector3 pos;
        Vector3 vel;
        float life;
    };
    std::vector<DustParticle> activeDust_;

    struct LootParticle {
        Vector3 pos;
        Vector3 vel;
        float life;
        bool isGold;
    };
    std::vector<LootParticle> activeLootParticles_;

    float monsterAttackTimer_;
    float monsterAttackCooldown_;
    long long lastMonsterAttackTimeMs_;
    // Set false each time a new monster attack lands (see the timer update
    // in render()) and true the first time handleAttack() parries it - a
    // guard so spamming the attack button during the parry window can't
    // trigger the stagger over and over for what's really one attack.
    bool monsterAttackParried_ = false;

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

    Vector2 moveInput_ = {0, 0};
    Vector3 monsterPos_ = {0, 0, -5};
    MonsterRace currentMonsterRace_ = MonsterRace::ORC;

    Gender playerGender_ = Gender::MALE;
    std::shared_ptr<Model> playerModelMale_;
    std::shared_ptr<Model> playerModelFemale_;
    std::shared_ptr<Model> orcModel_;
    std::shared_ptr<Model> guardianModel_;
    std::shared_ptr<Model> weaponModel_;
    std::shared_ptr<Model> medievalPropModel_; // stage-1 (Orc Forest) ruin/landmark dressing
    std::shared_ptr<Model> forestStageModel_;  // stage-1 (Orc Forest) terrain backdrop
    std::shared_ptr<Model> tundraStageModel_;  // stage-2 (Frozen Tundra) terrain backdrop
    std::shared_ptr<Model> swampStageModel_;   // stage-3 (Swamplands) terrain backdrop

    // Rigged/animated Warden + Orc, driven by the per-clip GLBs supplied in
    // 3D Assets/Characters/Warden and 3D Assets/Races/Orc. No separate
    // animated female rig exists yet, so both genders currently share the
    // Warden skeletal model - see currentPlayerSkeletal().
    std::shared_ptr<SkeletalModel> playerSkeletalMale_;
    std::shared_ptr<SkeletalModel> orcSkeletalModel_;
    CharacterAnimState playerAnim_;
    CharacterAnimState enemyAnim_;
    Vector3 lastFramePlayerPos_ = {0, 0, 0};

    // Void-fall physics: once the player wanders past the current stage's
    // terrain edge (isPlayerWithinMapBounds()), they stop being clamped to
    // groundHeight() and free-fall under gravity instead. Falling past
    // kVoidDeathY (see Renderer.cpp) triggers handlePlayerFallDeath().
    bool playerFalling_ = false;
    float playerFallVelocityY_ = 0.0f;
    float playerFallY_ = 0.0f;

    // The forest's ground height field (kForestHeightGrid in Renderer.cpp)
    // is a coarse 14x14 grid with real jumps between adjacent cells (tree/
    // rock geometry baked into the same merged surface the grid samples).
    // Snapping the player's rendered Y straight to groundHeight()
    // every frame reads as sudden dips/pops as they cross cells - this
    // holds the smoothed value render() eases toward that raw sample
    // instead, so the same underlying grid noise reads as a gentle slope.
    float playerGroundedY_ = 0.0f;
    bool playerGroundedYInitialized_ = false;

    std::vector<Vector3> treePositions_;
    std::map<Element, std::unique_ptr<Model>> elementProjectileModels_;
};

#endif //ANDROIDGLINVESTIGATIONS_RENDERER_H
