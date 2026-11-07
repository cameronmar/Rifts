#ifndef ANDROIDGLINVESTIGATIONS_RENDERER_H
#define ANDROIDGLINVESTIGATIONS_RENDERER_H

#include "Shadows.h"
#include <EGL/egl.h>
#include <jni.h>
#include <memory>
#include <vector>
#include <string>
#include <map>
#include <mutex>
#include <atomic>
#include <functional>

#include "Model.h"
#include "Shader.h"
#include "GpuSkinning.h"
#include "SpellFx.h"
#include "Terrain.h"
#include "Props.h"
#include "Camera.h"
#include "Transform.h"
#include "WorldSystem.h"
#include "GameEnums.h"
#include "Monster.h"
#include "SkeletalModel.h"
#include "Item.h"
#include "ClothSim.h"
#include "Character.h"
#include "Camp.h"
#include "StoryDirector.h"
#include "TextureAsset.h"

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

// A character-creator request from the UI thread (see Renderer::beginCreator).
struct CreatorRequest {
    bool begin = false, cancel = false, update = false, finish = false;
    int order = 1, kit = 0;
    Appearance look;
    bool bareBody = false;
    bool armed = false;
    CreationChoices choices;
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
    // The attack button going down (true) or up: the montante keeps its
    // figure-eight going while it's held.
    void handleAttackHold(bool down);
    // The greatsword's fighting style (GsStyle), from the pause menu.
    void setGreatswordStyle(int style);
    int greatswordStyle() const;
    bool handleForgeRequest();
    void handleChoiceRequest(int choice);
    void handleNPCTalk(int npcIndex);
    std::vector<std::string> getPlayerInventoryNames();
    std::string getGuildName();
    std::string getGuildTitleName();
    void joinTestGuild();

    std::string getSerializedCharacterData();
    std::string getSaveSummary();
    void loadSerializedCharacterData(const std::string& data);

    void initializeCharacter(int order, int gender);

    // Character creator: a preview character stands in front of a close
    // camera while the creator screen is up. Called from the UI thread; each
    // request is applied on the GL thread at the start of the next frame.
    // Static: the creator can open while the renderer is still loading, and
    // its requests wait for it.
    static void beginCreator();
    static void cancelCreator();
    // order/kit rebuild the preview (its armour and weapon); looks are live.
    // bareBody: show the base body without armour (the Look tab).
    // armed: the kit's weapon is drawn (the Kit tab and after); before, the
    // character stands unarmed.
    static void updateCreator(int order, int kit, const Appearance& look, bool bareBody, bool armed);
    static void rotateCreator(float degrees);
    // closeUp: the camera moves in on the face (picking face, hair, skin, eyes).
    static void setCreatorCloseUp(bool closeUp);
    // Turns the preview into the player's character and starts the game.
    static void finishCreator(const CreationChoices& choices);
    // Device tests (debuggable builds only, see MainActivity): put the player
    // at x,z once a character is in the world.
    static void debugTeleport(float x, float z) {
        debugTeleportX_.store(x); debugTeleportZ_.store(z); debugTeleportPending_.store(true);
    }
    inline static std::atomic<float> debugTeleportX_{0}, debugTeleportZ_{0};
    inline static std::atomic<bool> debugTeleportPending_{false};
    static void debugZone(int zone) { debugZonePending_.store(zone); }
    inline static std::atomic<int> debugZonePending_{-1};
    // Logs "DEBUG:" lines: position, story state, where the story's people and entrances are.
    static void debugDump() { debugDumpPending_.store(true); }
    // Autosave: the game asks for a save at good moments (a quest handed in,
    // a journey, a forging, a level) and every kAutosaveSeconds; the UI
    // thread polls pollAutosave(), which says yes once it's also safe (no
    // fight on, no scene playing, alive) and clears the request.
    static constexpr float kAutosaveSeconds = 180.0f;
    void requestAutosave() { autosaveWanted_.store(true); }
    int worldZone() const { return worldZone_; }   // the ground that's built (ambience follows it)
    // Sound: the render thread queues effects (Sfx ids, Kotlin's Sfx.kt has
    // the same list); the UI thread drains them and plays them.
    enum Sfx { SFX_SWING, SFX_SWING_HEAVY, SFX_HIT, SFX_HIT_HEAVY, SFX_ENEMY_DIE, SFX_HURT, SFX_BLOCK, SFX_PARRY,
               SFX_DODGE, SFX_SPELL, SFX_LEVEL_UP, SFX_QUEST, SFX_COIN };
    void playSfx(int id) { std::lock_guard<std::mutex> l(sfxMutex_); if (sfxQueue_.size() < 16) sfxQueue_.push_back(id); }
    std::vector<int> takeSfx() { std::lock_guard<std::mutex> l(sfxMutex_); std::vector<int> o; o.swap(sfxQueue_); return o; }
    std::mutex sfxMutex_;
    std::vector<int> sfxQueue_;
    bool pollAutosave();
    std::atomic<bool> autosaveWanted_{false};
    float autosaveTimer_ = 0.0f;
    // Device tests: metals, stones and gold for the forge (applied next frame).
    static void debugForgeKit() { debugForgeKitPending_.store(true); }
    // Balance runs (debug builds): spends every attribute point evenly over
    // Attack, Constitution and Dexterity, and skill points down the
    // One-Handed line, as a fighter would.
    static void debugSpend() { debugSpendPending_.store(true); }
    inline static std::atomic<bool> debugSpendPending_{false};
    // Device timing only: graphics turned off by bit (1 shadows, 2 fire light, 4 fog).
    inline static std::atomic<int> debugGfxOff_{0};
    // The player's graphics settings (MainActivity's Graphics dialog).
    inline static std::atomic<bool> settingShadows_{true};
    inline static std::atomic<int> settingSwapInterval_{1};   // 1 = 60 fps, 2 = 30
    int swapInterval_ = 0;
    inline static std::atomic<bool> debugForgeKitPending_{false};
    bool forgeAnyMetal_ = false;   // test kit: rank locks on metals lifted this session
    static void debugSkip(const std::string& quest) {
        std::lock_guard<std::mutex> lock(debugSkipMutex_);
        debugSkipTo_ = quest;
    }
    inline static std::mutex debugSkipMutex_;
    inline static std::string debugSkipTo_;
    inline static std::atomic<bool> debugDumpPending_{false};

    void setJNIEnv(JNIEnv* env) { env_ = env; }

    void enterStage(int stageIndex = 1);
    void startHordeMode();
    // Rank trial (see OrderSystem.h): a Quell the Horde run that earns the
    // next rank once its score reaches the target; dying ends it.
    bool isRankTrialUnlocked() const;
    void startRankTrial();
    void returnToBase();

    void handleMove(float dx, float dy);
    void handleSpell(int index);
    void handleDodge();
    // TGT button (UI thread): the next enemy clockwise becomes the target.
    void handleSwitchTarget() { switchTargetRequested_.store(true); }
    void handleRoll();
    void toggleSpellEquip(const std::string& skillName);
    bool setSpellSlot(int slot, const std::string& spellName);
    void buyMap();

    jbooleanArray getFogOfWar(JNIEnv* env);
    jobjectArray getMapEntities(JNIEnv* env);

    // --- The map, the compass and the quest journal (UI thread) ----------
    // The ground's colour map (Terrain::copyMap) with the settlements'
    // pieces stamped on; false until the terrain exists.
    bool mapImage(std::vector<int32_t>& out, float& halfExtent, int& version);
    std::vector<uint8_t> mapFog();
    // Markers, refreshed by the render thread a few times a second:
    //   "P|x|z|yawDeg" you, "E|x|z" a monster, "N|x|z|name|marker(0 1 ! 2 ?)"
    //   a person, "B|x|z" a quest beacon, "Q|x|z|label" the tracked objective,
    //   "L|x|z|name" a place's name, "C|x|z" the camp fire.
    std::vector<std::string> mapMarkers() { std::lock_guard<std::mutex> l(navMutex_); return navMarkers_; }
    // {has a target 0/1, bearing in degrees clockwise from the top of the
    //  screen, distance in metres, target kind (StoryDirector::Target::Kind),
    //  where north is on screen in degrees}
    std::vector<float> compass();
    std::vector<std::string> questJournal() { return story_.bound() ? story_.journal() : std::vector<std::string>{}; }
    void trackQuest(const std::string& id) { story_.setTracked(id); navTimer_ = 0.0f; }
    std::string targetCard();
    jobjectArray enemyCardRows(JNIEnv* env, int level, int enemyClass);

    std::vector<std::string> getKnownSpellNames();

    // kind: ShopKind (0 quartermaster, 1 market). Rows: "name|price|locked 0/1|description".
    std::vector<std::string> getShopItems(int kind);
    // 0 bought, 1 not enough gold, 2 rank too low, 3 bad index
    int buyShopItem(int kind, int index);
    // e.g. "Quartermaster of the Wardens - 10% off (Sergeant)"
    std::string getShopHeader(int kind);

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
    // Points spent since the last COMMIT can be taken back one at a time;
    // COMMIT locks them in, UNDO ALL hands them all back. (Load and the
    // creator spend points directly, so they never land in the draft.)
    bool refundAttributePoint(const std::string& attrName);
    bool refundSkillPoint(const std::string& skillName);
    void commitPoints();
    void revertPoints();
    int draftPoints();
    int draftCount(const std::string& name);
    bool spendFreeXp(const std::string& skillName);
    int freeXp() { return player_ ? (int) player_->getFreeXp() : 0; }
    struct DraftSpend { bool first; std::string second; bool freeXp = false; Character::FreeXpSpend fx{}; };   // {attribute?, name}
    std::vector<DraftSpend> draft_;   // newest last
    const Character* draftOwner_ = nullptr;
    void draftCheck() { if (draftOwner_ != player_.get()) { draft_.clear(); draftOwner_ = player_.get(); } }
    std::vector<std::string> getEquipmentSlotsInfo();
    std::string getClassSummaryText();

    // --- Forge: real material-backed crafting/upgrading ---
    std::vector<std::string> getForgeMaterialsInfo();
    std::vector<std::string> getForgeStonesInfo();
    std::string getForgeWeaponInfo();
    bool craftWeapon(int metalIndex, int stoneRankIndex, int weaponTypeIndex);
    // The forge (ForgeCraft.h), UI thread. Rows split by '|':
    //   options: "S|smith level|tier|luck|gold|max stones", "T|i|name|about|unlocked|needs|strikes|spot|cool|extra",
    //            "I|i|name|metal bars|armour 0/1", "P|i|name", "M|i|name|bars|forgeable", "G|i|name|count"
    //   preview: "R|name|lo|hi" per stat, then "C|gold|bars|max properties|max stones|luck chance %|ok|why"
    //   make:    "N|name|rank", "R|name|lo|hi|value|past the limit 0/1", "X|xp|accuracy (-1 skipped)", or "E|why"
    // The inventory and character screens (UI thread). Gear rows, '|' split:
    //   "E|slot|name|rank|armour class|weapon type|damage|defence|attack|int|con|block|durability|max|sockets used|sockets|traits;..."
    //   "I|pack index|slot|..." the same for what's in the pack.
    std::vector<std::string> gearRows();
    bool unequipSlot(int slot);
    // Derived stats for the character sheet: "group|label|value".
    std::vector<std::string> derivedStats();
    std::vector<std::string> forgeOptions();
    std::vector<std::string> forgePreview(int technique, int blueprint, int metal, int stone, int stones, int propertyMask, int weight);
    std::vector<std::string> forgeMake(int technique, int blueprint, int metal, int stone, int stones, int propertyMask,
                                       int weight, const std::vector<float>& strikes);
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
        int tier = 0;   // spell tier (SpellTier order) - scales its effect
    };

    void testMagicSystem();
    void spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic = false, const std::string& specialEffect = "", Element element = Element::NONE, const std::string& skillName = "", bool isHeavy = false, int tier = 0);
    // What spells look like (see SpellFx.h).
    SpellFx spellFx_;
    std::atomic<int> wardFxElement_{-1};   // a ward was raised (UI thread) - its burst plays next frame
    void processHit(float damage, const std::string& specialEffect = "", const std::string& skillName = "", bool isHeavy = false);
    void handleTap(float x, float y);

    struct DamageText {
        float damage;       // -1: a dodge ("Dodged"), -2: a parry ("Parried")
        Vector3 pos;
        float timer;
        bool active = true;
        bool onPlayer = false;
    };

    std::string monsterDisplayName() const;
    const Model *currentPlayerModel() const;
    const Model *currentEnemyModel() const;


private:
    void updateRenderArea();
    void createModels();
    void refreshGroundColor();
    void applyMonsterAttack();
    void grantKillRewards(const Monster& monster, const Vector3& pos, const std::string& skillName = "", bool isHeavy = false);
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
    // Level-up light burst + blast wave around `at`, t seconds in.
    void drawLevelUpEffect(const float* viewProj, const Vector3& at, float t);
    std::unique_ptr<Model> effectRing_, effectColumn_, effectSphere_, footShadow_;
    // The world's ground (Terrain.h) - built at model creation.
    Terrain::Mesh terrain_;
    Props props_;   // trees, bushes, boulders, reeds (Props.h)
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
        // Weapon stance laid over the locomotion clips (a SkeletalModel
        // stance name, empty = none) and how much of it shows - see easeStance().
        std::string stance;
        float stanceWeight = 0.0f;
    };
    // Eases st's stance toward `want` (empty = none): out while a one-shot
    // plays (attacks and rolls move the arms themselves), back in after, and
    // through zero when the weapon changes.
    static void easeStance(CharacterAnimState& st, const std::string& want, float deltaTime);
    // The stance for the player's held weapon ("one_handed", "two_handed" or none).
    std::string playerStanceName() const;
    // The weapon in the player's hand as drawn: the equipped one, or in the
    // creator the one being drawn or put away (NONE while it's away).
    WeaponType heldWeaponType() const;

    // --- Hands (the finger joints of tools/warden/finger_rig.py) ---
    // Each digit's two joint curls in degrees, per hand (0 right, 1 left).
    struct HandPose { float deg[HandRig::kDigits][2] = {}; };
    HandPose playerHands_[2];
    float handClock_ = 0.0f;
    // Picks each hand's grip for what it's doing (a weapon's handle, fists
    // for punches, an open casting hand, loose while running...), eases
    // toward it and adds a slow uneven drift so a resting hand never freezes.
    void updatePlayerHands(float deltaTime);
    // The finger joints of hands[0..1] as overlay rotations (weight 1).
    static void addHands(PoseOverlay& pose, const SkeletalModel& skel, const HandPose* hands);
    // What's laid over the player's clip this frame: the weapon stance (or
    // the creator's draw), and the fingers.
    PoseOverlay playerPose_;
    void buildPlayerPose(const SkeletalModel& skel);
    std::vector<float> gearBones_;   // a glove's bones (its own finger joints)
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
    const SkeletalModel* currentPlayerSkeletal() const;
    const SkeletalModel* currentEnemySkeletal() const;
    // Multiply-tint for a race sharing the Orc placeholder body/rig - see
    // the .cpp for the color table. The active target passes
    // currentMonsterRace_; squad members pass their own race.
    Vector4 enemyRaceTint(MonsterRace race) const;

    // Frame-time profiling, accumulated in render() and logged as a "PERF:"
    // line every 120 frames (frame/draw/skinning/swap averages).
    struct FrameStats {
        double frameMs = 0, drawMs = 0, skinMs = 0, swapMs = 0;
        int frames = 0;
        double shadowMs = 0, casters = 0, casterVerts = 0, staticRedraws = 0;
    };
    FrameStats frameStats_;
    // CPU-skins skel in st's current pose (clip or one-shot, crossfaded
    // from the previous pose), timing it into frameStats_.skinMs.
    // With cloth/frame, the posed mesh runs through that ClothSim before
    // it's assembled (see ClothSim.h).
    // pose: laid over the clip instead of st's stance (the player's playerPose_).
    Model skinFor(const SkeletalModel& skel, const CharacterAnimState& st,
                  ClothSim* cloth = nullptr, const ClothFrame* frame = nullptr, const PoseOverlay* pose = nullptr);
    // Draws skel in st's pose, skinned on the GPU when it can be (bone
    // matrices only - see GpuSkinner), else through skinFor()'s CPU path.
    // jointOrigins/jointMatrices: same optional outputs as skinRaw().
    // hideMask: body triangles covered by worn gear pieces (see GpuSkinner).
    void drawSkinned(const SkeletalModel& skel, const CharacterAnimState& st, const float* viewProj,
                     Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint,
                     std::vector<Vector3>* jointOrigins = nullptr, std::vector<float>* jointMatrices = nullptr,
                     uint32_t hideMask = 0, const GpuSkinner::Recolor* recolor = nullptr,
                     const PoseOverlay* pose = nullptr);

    // Equippable gear drawn on the player's body: one skinned mesh per piece,
    // sharing the body's skeleton, shown while an item is worn in its slot
    // (tools/warden/gear_fit.py builds them and models/<name>_gear.json).
    struct GearPiece {
        std::string name;
        std::string set;            // which gear set (manifest "set"); worn items pick theirs by name
        Slot slot = Slot::TORSO;
        uint32_t coverBit = 0;      // bit in the body's per-vertex coverMask
        bool female = false;        // fitted to the female body (manifests *_gear_f.json)
        std::string file;           // its .glb (models/<tier>/<file>)
        std::shared_ptr<SkeletalModel> model;
        std::shared_ptr<SkeletalModel> lod;   // low-detail copy for small figures (tools/warden/make_lod.py)
        std::shared_ptr<ClothSim> cloth;   // the cloak: CPU-skinned and swung by its own sim
    };
    std::vector<GearPiece> playerGear_;
    // The gear set an equipped item belongs to (its name says which).
    static std::string gearSetOf(const Item& item);
    // The piece drawn for slot's worn item, or null.
    const GearPiece* wornPiece(Slot slot) const;
    std::vector<Vector3> gearPositions_, gearNormals_;
    // A female manifest's pieces ship without images and borrow the textures
    // of the male piece they were refitted from (loaded first).
    void loadGear(AAssetManager* assetManager, const std::string& manifestPath, bool female = false);
    bool playerIsFemale() const;

    // --- The camp (Camp.h): its people, the sanctuary and their dialogue ---
    // Camp people stand posed, not animated: each is skinned once on the CPU
    // (body with covered skin dropped, gear, head) and drawn as static
    // meshes - GPU-skinning half a dozen dressed figures costs more than the
    // whole fight on a phone.
    struct CampNpcState { float yawDeg = 0.0f; bool placed = false; std::vector<Model> posed; };
    void poseCampNpc(int i);
    bool campNpcShown(const Camp::Npc& n) const;
    void poseFigure(CampNpcState& st, bool female, int head, const std::string& gearSet, int seed);
    CampNpcState campNpcs_[Camp::kNpcCount];
    bool campSpoke_[Camp::kNpcCount] = {};   // a kind/hard word already said this visit
    std::vector<int> campOptions_;           // actions behind the open dialogue's buttons
    std::atomic<int> campNearbyNpc_{-1};
    std::atomic<bool> playerInCamp_{false};
    void updateCamp(float deltaTime);
    void drawCamp(const float* viewProj);
public:
    // Nearest camp NPC in talking range, or -1 (polled by the HUD).
    int campNearbyNpc() const { return campNearbyNpc_.load(); }
    // Talks to a camp NPC: option -1 opens, otherwise picks one of the last
    // reply's buttons. Returns {title, line, button labels...}, or a single
    // command: "@shop", "@forge", "@close".
    std::vector<std::string> campDialogue(int npc, int option);
    // A story scene is waiting to be read (the panel opens it by itself).
    bool storySceneWaiting() const { return story_.sceneWaiting(); }
    // The demo's end: the Pens raided and the smith's last line read. True
    // once (the "demo_end_seen" flag is set and saved with the story).
    bool takeDemoEnded() {
        if (!storyBoundTo_ || story_.hasFlag("demo_end_seen") || !story_.questDone("a1_pens")) return false;
        story_.setFlag("demo_end_seen");
        return true;
    }
    void storyPanelClosed() { story_.panelClosed(); }
private:
    // --- The story (StoryDirector.h, StoryData.h) ---
    // The zone's story people stand round the camp fire; story fights spawn
    // through the same waves as the horde. Quell the Horde and rank trials
    // (hordeMode_) keep the endless waves.
    StoryDirector story_;
    const Character* storyBoundTo_ = nullptr;
    int worldZone_ = -1;        // the zone whose ground is built (syncWorld)
    float gateTimer_ = 0.0f;    // next refresh of the settlements' story-gated pieces
    void syncWorld();
    std::atomic<bool> storyRebind_{false};
    bool hordeMode_ = false;
    float fieldPackTimer_ = 0.0f;
    bool fieldPackActive_ = false;   // the fight on now is a roaming pack, not the story's
    int storyLevel() const;
    std::vector<CampNpcState> storyNpcs_;      // posed per zone
    // The story's beasts (the Regal Beasts' models/game/<file>.glb: four-legged,
    // unrigged, standing as built), loaded on first sight.
    std::map<std::string, std::shared_ptr<Model>> storyBeasts_;
    const Model* storyBeast(const char* file);
    float beastClock_ = 0.0f;   // the beasts' breathing
    int storyNpcsZone_ = -1;
    Vector3 storyNpcPos(int k) const;
    const Settlement::Stand* storyStand(int k) const;
    float storyNpcRestYaw(int k, Vector3 at) const;
    std::vector<CampNpcState> placeFigures_;   // the places' posed people (Settlement::Figure)
    Vector3 jumpAnchor_ = {0, 0, 0};           // last frame's position, to spot teleports
    std::vector<char> placeFiguresGone_;       // ...whose goneAfter quest is done (syncWorld)
    void updateStory(float deltaTime);
    // Inside silo seven (the prologue's dungeon): a room off in the silo
    // line's empty south-west corner, drawn only while its fight is on.
    // Stepping onto seven's door beacon takes you in; the fight's end brings
    // you back out to the door.
    void updateSiloInside();
    void gatherLights(float clock);
    // The sun's shadow map (Shadows.h): casters recorded while the scene's
    // characters are drawn, the map drawn at the end of the frame.
    ShadowMap shadow_;
    bool drawPersistent_ = false;   // renderModel's models outlive the frame (posed NPCs)
    // GPU buffers for models posed once and drawn every frame (the NPCs):
    // drawn from client memory they'd be copied to the GPU every draw.
    // Keyed by the Model; re-uploaded if its vertices moved or changed
    // (a few vertices are compared); dropped when unused for a while.
    struct MeshCache {
        GLuint vbo = 0, ibo = 0;
        GLsizei indexCount = 0;
        const void* data = nullptr;
        size_t verts = 0;
        float probe[6] = {};
        int lastFrame = 0;
    };
    std::unordered_map<const Model*, MeshCache> meshCache_;
    int meshFrame_ = 0;
    const MeshCache* cachedMesh(const Model& model);
    void trimMeshCache();
    void shadowPass(Vector3 camEye);
    // The character creator stands the character in front of a rendered
    // hall (tools/creator/hall.py) instead of the world: drawn first, behind
    // everything, eased in toward the face with the camera's close-up.
    std::shared_ptr<TextureAsset> creatorHall_;
    std::shared_ptr<TextureAsset> groundDetail_;   // tools/terrain/ground_detail.py
    bool creatorHallTried_ = false;
    std::unique_ptr<Model> backdropQuad_;
    bool drawCreatorBackdrop();
    void loadGroundDetail();
    // The portrait key light's direction (world), for its shadow map in the creator.
    Vector3 creatorKey_ = {-0.45f, 0.55f, 0.70f};
    void drawSiloInside(const float* viewProj);
    void siloCollide(Vector3& pos, float radius) const;
    bool inSilo_ = false;
    float outOfCombat_ = 0.0f;   // seconds since the last fight ended (health comes back)
    std::shared_ptr<Model> siloInside_;
    bool siloInsideTried_ = false;
    // A story group: the first is the locked target, the rest its squad;
    // adds (a raid's phases) join the squad without touching the target.
    void spawnStoryGroup(const std::vector<EncounterWave>& group, bool adds);
    void drawStory(const float* viewProj);
    // In the base or the camp: where forging and peaceful business happen.
    bool inSafePlace() const { return state_ == GameState::BASE || playerInCamp_.load(); }
    // Draw scale of the player's body: each rig is normalized to the same
    // height, so the female body (1.70 m against 1.80 m) is drawn smaller.
    float playerBodyScale() const;
    // Worn pieces drawn after the body (whose pose is in gpuBones_).
    void drawPlayerGear(const SkeletalModel& body, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale,
                        Vector4 tint, const ClothFrame& cloakFrame);
    uint32_t wornGearMask() const;
    GpuSkinner gpuSkinner_;
    std::vector<float> gpuBones_; // reused per draw
    // The Warden's cloak (built from warden.glb's cloth-flagged vertices).
    ClothSim playerCloak_;
    // This frame's delta, for simulations stepped from the draw code.
    float frameDeltaTime_ = 0.0f;
    // Reused every frame by skinFor()'s cloth path (no per-frame allocations).
    std::vector<Vector3> skinPositions_, skinNormals_, skinJoints_;
    std::vector<float> skinJointMatrices_; // joint world matrices from the player's last skinning

    // Weapon attachments: meshes authored in a joint's local space, drawn
    // following that joint every frame. sword.glb = one-handed weapons.
    std::shared_ptr<Model> swordModel_;
    std::shared_ptr<Model> greatswordModel_, bowModel_;   // two-handed (right hand), bow (left hand)
    int playerRightHandJoint_ = -1;
    int playerLeftHandJoint_ = -1;
    // Where the off (left) hand is in the world, for spells to leave from.
    // Written on the render thread, read by handleSpell() on the UI thread.
    std::atomic<float> offhandX_{0.0f}, offhandY_{1.0f}, offhandZ_{0.0f};
    std::atomic<bool> offhandValid_{false};
    // Builds the attachment for the equipped right-hand weapon in the
    // player's normalized model space (drawn with the player's transform).
    bool buildWeaponModel(const SkeletalModel& skel, Model& out);
    // Any weapon (shared weapon convention) in skel's right-hand socket,
    // posed by jointMatrices from that character's skinning this frame.
    // st: the wielder's animation, for the socket's per-clip wrist corrections.
    bool buildHeldModel(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                        Model& out, const CharacterAnimState* st = nullptr, const char* hand = "RightHand",
                        Vector3* blade = nullptr, float* placed = nullptr) const;
    // A weapon at an explicit raw-skin-space matrix (the dropped greatsword).
    void buildPlacedModel(const SkeletalModel& skel, const float* m, const Model& weapon, Model& out, Vector3* blade) const;
    // The player's blade this frame (base, tip) in the body's model space,
    // from buildWeaponModel(); and the swipe trail drawn behind it in swings.
    Vector3 playerBlade_[2] = {};
    struct SwipeSample { Vector3 base, tip; float age; };
    std::vector<SwipeSample> swipeTrail_;
    Vector3 swipeVelocity_{0, 0, 0};   // the blade tip's, last swing frame (units/s)
    // Cool steel, warming to gold as the player masters the weapon.
    Vector4 swipeColor() const {
        float k = swingMastery_;
        return {0.75f + 0.25f * k, 0.82f + 0.03f * k, 1.0f - 0.55f * k, 0.6f + 0.4f * k};
    }
    // How well the player handles the weapon of the current swing (0..1,
    // Character::weaponMastery) - faster, steadier swings and a brighter trail.
    float swingMastery_ = 0.0f;
    std::shared_ptr<Model> orcWeaponModel_;
    // Orc Captain (MonsterClass CAPTAIN and above): taller rig, war axe.
    std::shared_ptr<SkeletalModel> captainSkeletalModel_;
    std::shared_ptr<Model> captainWeaponModel_;
    // Lizardman: lean, human-sized, a serrated bone blade.
    std::shared_ptr<SkeletalModel> lizardSkeletalModel_;
    std::shared_ptr<Model> lizardWeaponModel_;
    // Biome enemies: the tundra's Frost Troll (ice club), the swamp's Bog
    // Lizardmen (they carry the lizardman's bone blade).
    std::shared_ptr<SkeletalModel> trollSkeletalModel_;
    std::shared_ptr<Model> trollWeaponModel_;
    std::shared_ptr<SkeletalModel> bogLizardSkeletalModel_;
    std::shared_ptr<SkeletalModel> boudaSkeletalModel_;
    std::shared_ptr<SkeletalModel> koboldSkeletalModel_;
    std::shared_ptr<SkeletalModel> werewolfSkeletalModel_;
    // The Fallen: 12 ft corrupted angels, wings folded behind, a broken greatsword.
    std::shared_ptr<SkeletalModel> fallenSkeletalModel_;
    std::shared_ptr<Model> fallenWeaponModel_;
    // Sythael, general of the Fallen (13 ft): leads General waves.
    std::shared_ptr<SkeletalModel> sythaelSkeletalModel_;
    std::shared_ptr<Model> sythaelWeaponModel_;
    // What an enemy looks like and how big it is, by race and rank.
    struct EnemyKind {
        const SkeletalModel* skel = nullptr;
        const Model* weapon = nullptr;
        float drawScale = 1.0f;
        float size = 1.0f; // reach / attack distance / body, relative to an orc foot soldier
    };
    EnemyKind kindFor(MonsterRace race, MonsterClass cls) const;
    EnemyKind engagedKind() const;
    float engagedSize() const { return engagedKind().size; }
    const Model* engagedWeapon() const { return engagedKind().weapon; }
    std::vector<float> enemyJointMatrices_; // reused per enemy draw

    // Ground-surface Y for a world (x,z) position - the single place
    // characters, loot, and the camera get their ground level from.
    float groundHeight(float worldX, float worldZ) const;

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

    // Every enemy in a fight thinks for itself (updateEnemyBrain()): it
    // notices the player, closes in, swings - damage lands on the swing's
    // impact frame - and recovers.
    enum class EnemyAI { Idle, Notice, Chase, Attack, Recover };
    struct EnemyBrain {
        EnemyAI ai = EnemyAI::Idle;
        float timer = 0.0f;
        int attackVariant = 0;
        bool strikeDone = true;
        float disarmed = 0.0f;   // seconds its weapon is torn aside (zw_hook_pull): half damage
    };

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
    };
    void updateEnemyBrain(EnemyFighter& e, float deltaTime, bool& parryOpen);
    void updateEnemies(float deltaTime);
    // Enemy cards on screen (EnemyCards.h).
    int movesetInHand() const;
    float playerBlowOn(float defense, int move) const;
    float blowOnPlayer(float damage) const;
    void refreshTargetCard(float deltaTime);
    std::mutex targetCardMutex_;
    std::string targetCard_;
    float targetCardTimer_ = 0.0f;
    // Shove from the last hit taken (world units/s), decaying quickly.
    Vector3 enemyKnock_{0, 0, 0};
    // Damage popups projected to the screen each frame for the Android
    // overlay: (x px, y px, damage, age 0..1, onPlayer) per popup.
    std::mutex popupMutex_;
    std::vector<float> popupData_;
    void drawLockOnRing(const float* viewProj, float timeSeconds);
    void drawFootShadows(const float* viewProj);
public:
    std::vector<float> getDamagePopups() {
        std::lock_guard<std::mutex> lock(popupMutex_);
        return popupData_;
    }
private:
    // Full-screen menus pause the world (set from the UI thread): the
    // simulation runs with zero elapsed time, drawing carries on.
    std::atomic<bool> worldPaused_{false};
public:
    void setWorldPaused(bool paused) { worldPaused_.store(paused); }
private:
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
    bool rankTrialActive_ = false;
    int trialScore_ = 0;
    int trialTarget_ = 0;
    std::string trialResult_;          // shown on the HUD for a while after a trial ends
    // A line over the objective for a moment (objectiveText): 1 no magic yet,
    // 2 the collar drinks a cast, 3 the collar's broken.
    std::atomic<int> hudFlash_{0};
    std::atomic<float> hudFlashTimer_{0.0f};
    float trialResultTimer_ = 0.0f;
    void addTrialScore(int points);
    void endRankTrial(bool earned);
    std::string objectiveText() const;
    std::atomic<bool> parryPending_{false};
    // When attack was last pressed (UI thread): mashing doesn't parry.
    long long lastAttackPressMs_ = 0;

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
    std::atomic<bool> switchTargetRequested_{false};
    // A target picked with the TGT button stays the target (auto lock-on
    // won't steal it) until it dies or the player leaves lock range.
    bool targetPinned_ = false;
    // Camera yaw around the player (radians, 0 = the default view from +z);
    // it turns to look past the player at the target. The stick turns with it.
    float camYawRad_ = 0.0f;
    // The map and compass (refreshNav(), render thread; read under navMutex_).
    void refreshNav(float deltaTime);
    std::mutex navMutex_;
    std::vector<std::string> navMarkers_;
    bool navHasTarget_ = false;
    float navTargetX_ = 0, navTargetZ_ = 0;
    int navTargetKind_ = 0;
    float navPlayerX_ = 0, navPlayerZ_ = 0, navCamYaw_ = 0;
    float navTimer_ = 0.0f;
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
    struct PendingCast {
        float damage = 0.0f;
        std::string effect;
        Element element = Element::NONE;
        std::string skill;
        int tier = 0;
    };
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
    // Smoothed camera focus point (see render()); snaps on the first frame.
    Vector3 cameraFocus_ = {0, 0, 0};
    bool cameraFocusInitialized_ = false;
    Vector3 monsterPos_ = {0, 0, -5};
    MonsterRace currentMonsterRace_ = MonsterRace::ORC;

    Gender playerGender_ = Gender::MALE;
    std::shared_ptr<Model> playerModelMale_;
    std::shared_ptr<Model> playerModelFemale_;
    std::shared_ptr<Model> orcModel_;
    std::shared_ptr<Model> guardianModel_;
    std::shared_ptr<Model> weaponModel_;

    // The player's rigged bodies. The female body carries the male's clips
    // retargeted onto her rig (tools/warden/retarget_clips.py) and every
    // gear set refitted to her (refit_gear.py) - see currentPlayerSkeletal().
    std::shared_ptr<SkeletalModel> playerSkeletalMale_;
    std::shared_ptr<SkeletalModel> playerSkeletalFemale_;
    // Head presets per body (models/heads.json; tools/warden/head_fit.py),
    // picked by Appearance::face. Entry 0 is the body's own head (no model);
    // the others are drawn on the body's skeleton with the body's own head
    // hidden (cover bit kHeadCoverBit). Each texture has its skin/hair/iris
    // regions (regionMap) and their mean luminance (the recolour reference).
    struct HeadPreset {
        std::string name;
        std::shared_ptr<SkeletalModel> model;
        std::shared_ptr<SkeletalModel> lod;
        std::shared_ptr<TextureAsset> regionMap;
        std::string file, mask;   // (none: the body's own head, masked by the body's region map)
        float luma[3] = {0.7f, 0.4f, 0.35f};
        // Its natural skin colour: the body's neck and hands wear it while
        // the skin swatch is Natural, so they match the face (0: no entry).
        float skin[3] = {0.0f, 0.0f, 0.0f};
    };
    static constexpr uint32_t kHeadCoverBit = 6;
    std::vector<HeadPreset> playerHeads_[2];   // [0] male, [1] female
    // The body's own recolour reference (its region map and the first
    // preset's "luma"), used whichever head is worn.
    struct { std::shared_ptr<TextureAsset> map; float luma[3] = {0.7f, 0.4f, 0.35f}; } bodyRecolor_[2];
    // The player's body ("warden" or "warden_f") with its sockets, stances
    // and fingers; hero: the detailed file where there is one.
    std::shared_ptr<SkeletalModel> loadPlayerBody(AAssetManager* assetManager, const std::string& name, bool hero);
    // Close-up scenes (the character creator) show the hero models: on swaps
    // in the bodies, gear pieces and heads that have a models/hero/ file,
    // keeping the game ones aside; off puts them back and frees the hero ones.
    void useHeroModels(bool on);
    struct HeroSwap {
        bool active = false;
        std::shared_ptr<SkeletalModel> body[2];
        struct Gear { size_t i; std::shared_ptr<SkeletalModel> model; std::shared_ptr<ClothSim> cloth; };
        std::vector<Gear> gear;   // (a cloak's sim is bound to its own mesh's vertices)
        struct Head { int g, k; std::shared_ptr<SkeletalModel> model; std::shared_ptr<TextureAsset> regionMap; };
        std::vector<Head> heads;
    } heroSwap_;
    void loadHeads(AAssetManager* assetManager);
    std::shared_ptr<SkeletalModel> loadLod(AAssetManager* assetManager, const std::string& path, const SkeletalModel& full);
    // The worn head preset, or null for the body's own head.
    const HeadPreset* playerHeadPreset() const;
    // The player's chosen colours for the skinned shader (null map = none):
    // for the body, or for the worn head preset.
    GpuSkinner::Recolor playerRecolor(bool forHead = false) const;

    // Character creator (see beginCreator()). creatorRequest_ is written by
    // the UI thread under creatorMutex_ and taken by applyCreatorRequests().
    inline static std::mutex creatorMutex_;
    inline static CreatorRequest creatorRequest_;
    inline static std::atomic<float> creatorYawDeg_{0.0f};
    inline static std::atomic<bool> creatorCloseUp_{false};
    float creatorZoom_ = 0.0f;   // eases 0 (whole figure) to 1 (face)
    bool creatorMode_ = false;
    bool creatorBareBody_ = false;
    int creatorOrder_ = -1, creatorKit_ = -1;
    // The kit's weapon in the creator: away until the Kit tab (armed), then
    // drawn - a reach to where it's carried, then out into its stance - and
    // put away the same way (before a new kit's is drawn). creatorHeld_ is
    // the weapon in or headed for the hand; creatorDraw_ runs 0 (away) to 1.
    bool creatorArmed_ = false;
    WeaponType creatorHeld_ = WeaponType::NONE;
    float creatorDraw_ = 0.0f;
    // The greatsword in the creator: drawn off the back with the game's own
    // draw (gs_draw), then held in the style's guard (gs_styles.py's idles).
    bool creatorGsDraw() const;
    float creatorGrabAt() const;     // where in the draw (0..1) the hand takes the weapon
    float creatorGsHold_ = 0.0f;     // 0 the draw's last pose .. 1 the style's guard
    void updateCreatorDraw(float deltaTime);
    void applyCreatorRequests();
    std::shared_ptr<SkeletalModel> orcSkeletalModel_;
    CharacterAnimState playerAnim_;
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

    std::map<Element, std::unique_ptr<Model>> elementProjectileModels_;
};

#endif //ANDROIDGLINVESTIGATIONS_RENDERER_H
