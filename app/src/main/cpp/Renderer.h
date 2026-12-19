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
#include "Simulation.h"
#include "Interact.h"
#include "Wheat.h"
#include "Interactables.h"

struct android_app;
class Character;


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

class Renderer : public Simulation {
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
    // Called just before each frame is shown, with the frame still bound: the PC build draws its HUD here
    // (on the phone the HUD is Kotlin views over the surface, and this stays null).
    inline static void (*beforeSwap_)(Renderer&) = nullptr;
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
    // The creator's lessons choice, read when its Begin is applied (CreationChoices::skipLessons).
    static void setSkipLessons(bool skip) { skipLessonsNext_.store(skip); }
    inline static std::atomic<bool> skipLessonsNext_{false};
    inline static std::atomic<int> debugZonePending_{-1};
    // Logs "DEBUG:" lines: position, story state, where the story's people and entrances are.
    static void debugDump() { debugDumpPending_.store(true); }
    // The debug panel's live-systems commands (main.cpp debugLive).
    std::string debugLive(const std::string& cmd);
    // Guild calls (Simulation::callGuild): the HUD's button while a boss is engaged.
    bool canCallGuild() const { return guildCallable(); }
    // The gem shop, offline (claude/placeholder-designs.md section 9) [placeholder]: gems are the account's
    // Creation Shards, earned in play only (a boss's first clear) until there's a store. Rows "id|name|price|state|about"
    // (state 0 buy, 1 owned, 2 worn, 3 comes later); a buy or a choice returns the line for the screen.
    // Brewing at the Den's pot (claude/gathering-brewing.md): rows "id|name|state|cost|about" (state 0 can, 1 short
    // of herbs, 2 done), the first row "@herbs|<count per HerbKind, comma-separated>"; brewDo makes or drinks it.
    bool objectNeedsMet(const Interactables::Object& o) const;
    // The character sheet's TITLE: the next earned title, then none; returns the worn one's name ("" none).
    std::string cycleTitleName() { if (!player_) return ""; return player_->cycleTitle().empty() ? "" : player_->getCurrentTitleName(); }
    // Gran's cauldron at the old swaggers' camp (the prologue's secret; claude/gathering-brewing.md): pick three of the
    // Earth herbs; three tries. cauldronRows: "@<tries left>|<done 0/1>|<recipe known 0/1>" then "kind|name|held".
    static constexpr float kCauldronX = -44.0f, kCauldronZ = 18.0f;
    bool cauldronNear() const;
    std::vector<std::string> cauldronRows();
    std::string cauldronBrew(const std::string& kinds);
    std::string secretReward(const Interactables::Object& o);
    std::vector<std::string> brewRows();
    std::string brewDo(const std::string& id);
    bool brewPotNear() const;
    std::vector<std::string> gemShopRows();
    std::string gemShopBuy(const std::string& id);
    Vector4 dyed(Vector4 tint) const;   // the worn armour's dye
    int gemCount() const { return player_ ? player_->getShards() : 0; }
    std::string callGuildNow() { return callGuild(); }
    // The territory map (TerritorySystem.h; TerritoryMapScreen.kt). Rows:
    //   W|player soldiers|mages|effective|broker soldiers|mages|effective|held|share|free soldiers|free mages|gold|finale share|marshal share
    //   K|route gold|post gold|fortify gold|hire soldier gold|hire mage gold|reports to scout
    //   R|region id|name|lieutenant
    //   T|index|id|name|region|state|contested|x|y|timer s|reports|quests done|quests|pS|pM|bS|bM|local eff|broker eff|threshold|usual garrison|reported|sub-lieutenant|handwritten|final|fortify|reachable
    //   E|index|index (roads between territories)    N|news line
    std::vector<std::string> getTerritoryRows();
    // route, post, unseat, take, defend, station (a soldiers, b mages), fortify, hire (a, b), reenter,
    // and debug: skip, counter, win, lose. Returns "1|message" or "0|message".
    std::string territoryAction(int index, const std::string& action, int a, int b);
    std::string onTerritoryBattle(int territory, bool won, bool defend) override;
    // What's happened on the map since last asked (the Broker's moves, reports): the HUD shows it.
    std::vector<std::string> territoryPoll();
    // Kill / trial / collar (FateSystem.h): "name|option,option,..." while a verdict waits, else "".
    std::string pendingFate();
    // Research (ResearchSystem.h). Rows:
    //   S|open slots|max|hall level|slot 2 at hall level|slot3 unlocked|wage|gold
    //   R|slot|node id|name|progress 0..1|paused|paid seconds left
    //   N|id|tree|name|about|gold|hours|state (done, busy, open, locked)|needs
    std::vector<std::string> getResearchRows();
    // start (id), pay (slot), slot3 (debug toggle). "1|message" or "0|why".
    std::string researchAction(const std::string& action, const std::string& id, int slot);
    // The player's verdict: "1|message" or "0|why not".
    std::string chooseFate(const std::string& choice);
    void onBossDefeated(const std::string& id, const std::string& name) override;
    // Device tests: metals, stones and gold for the forge (applied next frame).
    static void debugForgeKit() { debugForgeKitPending_.store(true); }
    // Test runs: what a town needs that the forge kit doesn't give (components,
    // and the rank the Hall's upper levels ask for).
    static void debugTownKit() { debugTownKitPending_.store(true); }
    inline static std::atomic<bool> debugTownKitPending_{false};
    static void debugTownStart() { debugTownStartPending_.store(true); }   // a town already standing
    inline static std::atomic<bool> debugTownStartPending_{false};
    static void debugTownFound() { debugTownFoundPending_.store(true); }   // the town founded, nothing built yet
    inline static std::atomic<bool> debugTownFoundPending_{false};
    // Balance runs (debug builds): spends every attribute point evenly over
    // Attack, Constitution and Dexterity, and skill points down the
    // One-Handed line, as a fighter would.
    static void debugSpend() { debugSpendPending_.store(true); }
    static void debugCineSkills() { debugCinePending_.store(true); }   // --ez cineskills true: every built cinematic skill learned
    inline static std::atomic<bool> debugCinePending_{false};
    static void debugGauntlet() { debugGauntletPending_.store(true); }
    static void debugAwaken() { debugAwakenPending_.store(true); }
    static void debugTough(bool on) { debugTough_.store(on); }
    inline static std::atomic<bool> debugAwakenPending_{false};
    inline static std::atomic<bool> debugGauntletPending_{false};
    inline static std::atomic<bool> debugSpendPending_{false};
    // Device timing only: graphics turned off by bit (1 shadows, 2 fire light, 4 fog).
    inline static std::atomic<int> debugGfxOff_{0};
    // Recording (the PC script's "rec"): every frame steps the world this many seconds, whatever the wall clock.
    inline static std::atomic<float> debugFixedDt_{0.0f};
    // The graphics quality preset (Settings > Graphics > Quality; GAMEPLAY_UPGRADE_1 step 5):
    // 0 Low, 1 Medium (the default), 2 High, 3 Ultra. The heavier features scale with it.
    inline static std::atomic<int> settingQuality_{1};
    inline static std::atomic<int> msaaSamples_{4};   // read when the surface is made (0 or 1: none)
    static int quality() { return settingQuality_.load(); }
    inline static std::atomic<bool> settingRim_{false};          // a lit edge round fighters (PC Settings; the phone leaves it off)
    inline static std::atomic<float> settingShake_{1.0f};        // how much of the camera's shake and punch is felt (PC Settings)
    inline static std::atomic<bool> settingTurnBlur_{false};     // first person: fast turns blur (TurnBlur.h; PC Settings)
    inline static std::atomic<float> debugSpin_{0.0f};           // debug: the close views turn by themselves, degrees a second
    inline static std::atomic<bool> settingColourBlind_{false};  // telegraphs and enemies' edges in colours that don't lean on red
    inline static std::atomic<float> debugCamZoom_{1.0f};   // debug: < 1 brings the camera in (close looks at gear)
    // The view (docs/CAMERA.md): 0 top-down, 1 close third person (Settings). Band
    // battles are top-down whatever is picked. Drags on the open screen orbit it.
    inline static std::atomic<int> cameraView_{0};
    inline static std::atomic<bool> cameraBob_{true};   // the close views' slight bob on the move (Settings, Camera view)
    inline static std::atomic<float> orbitDX_{0.0f}, orbitDY_{0.0f};   // window pixels dragged since the last frame
    // The player's graphics settings (MainActivity's Graphics dialog).
    inline static std::atomic<bool> settingShadows_{true};
    inline static std::atomic<int> settingSwapInterval_{1};   // 1 = 60 fps, 2 = 30
    // The 3D scene's resolution against the screen's (the HUD is Android views,
    // always sharp). Settings' "Lower resolution" draws at 0.75. (On the test phone, a Mali-G52, Eden
    // is fill-bound since the detailed models: the den ran 35 fps at 1.0 and 60 at 0.5, 14 Dec.)
    inline static std::atomic<float> settingRenderScale_{1.0f};
    // Auto resolution (14 Dec perf pass): when a scene can't hold 60 fps because the GPU is behind (the
    // swap waits), the 3D scene is drawn a little smaller (5% steps, down to 0.75), and a step back up is
    // tried now and then. Off: the screen's own resolution always (Settings, Graphics).
    inline static std::atomic<bool> settingAutoRes_{true};
    float autoScale_ = 1.0f;          // the auto resolution's scale (1 = the screen's)
    float autoHeld_ = 0.0f;           // seconds since it last changed
    float autoProbeWait_ = 6.0f;      // seconds at a scale before trying the next one up (doubles on a failed try)
    bool autoProbing_ = false;        // the last change was a try upwards
    double autoFrameMs_ = 0.0, autoSwapMs_ = 0.0, autoLastMs_ = 0.0;
    int autoFrames_ = 0;
    double wallFrameMs_ = 16.7;       // the last frame's real length (no slow motion or pause in it)
    void autoResolution(double frameMs, double swapMs, float dt);
    inline static std::atomic<float> debugSuperScale_{0.0f};   // debug: the scene's supersampling (0 = by quality)
    inline static std::atomic<bool> debugTerrainAll_{false};   // debug: draw every ground tile ("terraincull off")
    inline static std::atomic<float> debugSoftRing_{0.0f};     // debug: the soft shadow ring's radius, m (0 = by crowd)
    inline static std::atomic<float> debugCrowd_{-1.0f};       // debug: force the crowd level 0..1 (-1 = counted)
    // Crowd detail (29 Nov): the fighters drawn near the player last frame, and the eased level
    // 0..1 that pulls the scenery's detail in as they gather (the characters keep theirs).
    int crowdCount_ = 0, crowdLast_ = 0;
    float crowd_ = 0.0f;
    inline static std::atomic<float> creatorScale_{1.5f};   // the creator's supersampling (updateRenderArea): 2400x1080 on a 1600x720 screen
    int nativeW_ = 0, nativeH_ = 0;   // the window's own size
    float appliedScale_ = 1.0f;
    // Surface pixels to window pixels (taps in, popups out).
    float surfaceToWindow() const { return width_ > 0 && nativeW_ > 0 ? (float) nativeW_ / width_ : 1.0f; }
    int swapInterval_ = 0;
    std::chrono::steady_clock::time_point lastSwapAt_{};   // when the last frame was handed over (30 fps pacing)
    bool lastSwapValid_ = false;
    inline static std::atomic<bool> debugForgeKitPending_{false};
    // Test runs: 1 = every rank-up attempt that can fails critically and every auto forging comes out flawed.
    inline static std::atomic<int> debugForgeFate_{0};
    static void debugForgeFate(int fate) { debugForgeFate_.store(fate); }
    bool forgeAnyMetal_ = false;   // test kit: rank locks on metals lifted this session
    static void debugSkip(const std::string& quest) {
        std::lock_guard<std::mutex> lock(debugSkipMutex_);
        debugSkipTo_ = quest;
    }
    inline static std::mutex debugSkipMutex_;
public:
    // A finger the HUD passes on (MainActivity's HudRoot): a touch on the open screen while another
    // finger holds the stick or a button never reaches the surface. action: 0 down, 1 move, 2 up, 3 cancel.
    // Called on the UI thread; handleInput() plays them on the game thread.
    void queueLook(int action, int id, float x, float y) {
        std::lock_guard<std::mutex> lock(lookMutex_);
        lookQueue_.push_back({action, id, x, y});
    }
    struct LookEvent { int action, id; float x, y; };
    std::mutex lookMutex_;
    std::vector<LookEvent> lookQueue_;
    void lookDown(int id, float x, float y);
    void lookMove(int id, float x, float y);
    void lookUp(int id, bool cancel);
    // Device tests: equip the first pack item with this name (applied next frame).
    static void debugEquip(const std::string& name) { std::lock_guard<std::mutex> lock(debugSkipMutex_); debugEquip_ = name; }
    inline static std::string debugEquip_;
    inline static std::string debugSkipTo_;
    inline static std::atomic<bool> debugDumpPending_{false};
    // Test runs (the title screen's TEST MODES, docs/TEST_MODES.md): the story set and the player placed
    // the moment the test character's story binds, before a frame of the prologue plays. `skip`: every
    // quest before it done (empty: the very start). `quest`: then started (the Pens raid). `place`:
    // 0 where the story puts you, 1 at x,z, 2 the raid gate, 3 the hub, 4 beside the first slaver camp,
    // 5 beside the first ore vein. testStage_: 1 waiting for the bind, 2 placing, 3 ready (Kotlin polls).
    struct TestStart { std::string skip, quest; int place; float x, z; };   // (no member defaults: a nested type of the class; make with {})
    static void testStart(const TestStart& t) { std::lock_guard<std::mutex> lock(debugSkipMutex_); testStart_ = t; testStage_.store(1); }
    int hudUnlocks() const;          // HudUnlock bits (Tutorial.h)
    std::string storyFight() const;
    int playerLevel() const { return player_ ? player_->getLevel() : 1; }
    std::string magicNote() const;
    int tutorialShown() const { return tutorialShown_.load(); }
    static bool testReady() { return testStage_.load() == 3; }
    inline static TestStart testStart_{};
    inline static std::atomic<int> testStage_{0};
    void applyTestStart();
    const Character* testFor_ = nullptr;   // the character the test start waits for (made after testStart)
    const Character* skipLessonsFor_ = nullptr;   // a new character who chose to skip the lessons, till its story binds

    void setJNIEnv(JNIEnv* env) { env_ = env; }

    void buyMap();

    jbooleanArray getFogOfWar(JNIEnv* env);
    jobjectArray getMapEntities(JNIEnv* env);

    // --- The map, the compass and the quest journal (UI thread) ----------
    // The ground's colour map (Terrain::copyMap) with the settlements'
    // pieces stamped on; false until the terrain exists.
    bool mapImage(std::vector<int32_t>& out, float& halfExtent, float& centreX, int& version);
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
    // The smithy's counter (CounterScreen.kt, Counter.h).
    //   getCounterSellRows: what the player can sell, "kind|id|name|held|price each|icon|detail":
    //                       kind 0 a piece of gear in the pack (id its place there), 1 a good (Counter.h's ids).
    //   counterSell:        sells `count` of it; the gold paid (0: nothing sold).
    //   getCounterGoods:    the materials that can be traded, "id|name|held|icon|worth each".
    //   counterTrade:       weighs a trade up, and makes it when `commit` and it's fair.
    //                       offer: "good:count,good:count". wantKind 0: `wantCount` of good `wantId`;
    //                       1: the market's item `wantId` (getShopItems(1)'s place).
    //                       "fair 1/0|offered worth|asked worth|fee|verdict|done 1/0".
    std::vector<std::string> getCounterSellRows();
    int counterSell(int kind, int id, int count);
    int appraised(int gold) const;   // the counter's price after Appraisal (UtilityPerks.h)
    // The title tree (TitleTree.h), for TitleTreeView. Rows: "S|points", "C|..." a circle,
    // "T|..." one of its placeholders, "F|..." a family to choose, "E|title" one earned.
    std::vector<std::string> getTitleTree();
    // A new title circle grown from a placeholder (parent -1: the first). "ok|index|message",
    // "jump|index|message" (the family is already on the tree), or "no|-1|message".
    std::string titleAdd(const std::string& fam, int parent, int slot, float x, float y, float ang);
    // A point into a placeholder's skill: "ok|rose|message" (rose 1 when the title ranks up), or "no|0|message".
    std::string titleTrain(int circle, int slot);
    // Unlearns a title circle: its points back, less one. "ok|parent|message" or "no|-1|message".
    std::string titleUnlearn(int circle);
    // Wears a title circle's title (-1: none). Only the worn title boosts its skills, and it
    // shows over the character with their name.
    std::string titleWear(int circle);
    // The nameplate over the player, projected for the overlay: "x|y|name|title", or "" when hidden.
    std::string conditionsShown() { std::lock_guard<std::mutex> lock(popupMutex_); return conditions_; }
    std::string getNameplate() { std::lock_guard<std::mutex> lock(popupMutex_); return nameplate_; }
    std::vector<std::string> getCounterGoods();

    // Dungeon stages (DungeonScreen.kt). Rows:
    //   "P|level|trial open|trial score"
    //   "D|index|name|where|about|unlock level|open|best normal|best hard|stars normal (10 digits)|stars hard|lo|hi"
    std::vector<std::string> getDungeonRows();
    // The daily and weekly board (BoardScreen.kt). Rows:
    //   "H|seconds left today|seconds left this week|streak|day's chest|week's chest"
    //   "T|0 daily, 1 weekly|text|progress|target|done|task kind"
    std::vector<std::string> getBoardRows();
    // Finished tasks and chests for the banner, once: "kind|title|reward;reward;..."
    std::vector<std::string> takeBoardCelebrations();
    std::string counterTrade(const std::string& offer, int wantKind, int wantId, int wantCount, bool commit);
    // 0 bought, 1 not enough gold, 2 rank too low, 3 bad index
    int buyShopItem(int kind, int index);
    // e.g. "Quartermaster of the Wardens - 10% off (Sergeant)"
    std::string getShopHeader(int kind);
    // A shop row against what's worn in its place: the worn piece's name ("" nothing), then "label|new|worn|percent" a
    // line. Empty when the row isn't gear.
    std::vector<std::string> shopCompare(int kind, int index);

    std::string getMinesInfoText();

    // --- The player's settlement (rules: TownSystem.h / Character; docs/SETTLEMENT.md) ---
    enum SettlementAction { TOWN_FOUND = 0, TOWN_BUILD = 1, TOWN_CANCEL = 2, TOWN_SELL_FOOD = 3, TOWN_HIRE_MINER = 4, TOWN_SMELT = 5,
                            TOWN_USE = 6,      // the forge, the market or the healer: Kotlin opens it (arg = the building)
                            TOWN_LABOUR = 7 }; // arg = Town::Job * 2 + (1 to add a person, 0 to take one off)
    bool settlementUnlocked();           // the collar is broken (a1_break)
    // The settlement is built on the ground, not from a menu: the player
    // walks up to a plot and works on that building. `plot` is the
    // BuildingType the screen is open at.
    // The building screen (BuildingScreen.kt), for the plot the player is at:
    //   "B|picture|NAME|level|max level|counted 1/0|allowed|founded 1/0"
    //   "E|what it does now|what the next level does"
    //   "T|building 1/0|seconds left (-1: no builders)|done 0..1|builders at work|time left in words"
    //   "C|icon|label|needed|held"            one for each thing the next level costs (and the crew and the time)
    //   "A|action|arg|button|enabled 1/0|why not"   the build button (a SettlementAction)
    //   "P|people|limit|builders|farmers|miners|idle|food|food cap"
    std::vector<std::string> getBuildingCard(int plot);
    std::string getSettlementTitle(int plot);
    std::string getSettlementSummary(int plot);  // the town's state; at the Hall, every building too
    // One row per thing the player can do at that plot: "action|arg|title|body|button|enabled",
    // and for a row with a second button, "|button2|enabled2|arg2" after it.
    std::vector<std::string> getSettlementRows(int plot);
    std::vector<std::string> getCollarRoom();
    // The smithy's smelter (SmithyScreen.kt): "H|stock line", then "R|bar|title|body|button|enabled"
    // a recipe, or "N|why there is no smelter here". A row's button sends settlementAction(TOWN_SMELT, bar).
    std::vector<std::string> getSmelterRows();
    // The HQ's SETTLEMENT button: puts the player at the settlement's ground.
    // "" when they're on their way, or why not.
    std::string travelToSettlement();
    std::string nearbyTownPlotLabel();   // the HUD button's text by a plot ("Farm"), "" when none is in reach
    bool settlementAction(int action, int arg);
    int nearbyTownPlot();                // BuildingType index of the plot in reach, or -1 (the HUD's TOWN button)
    bool townGate(const std::string& id);   // Settlement.h's "town:" piece gates
    float townRise(const std::string& id);  // a rising piece's build progress ("town:R:b:n")
    // The builders at work on every level going up near the player (swinging a
    // pick at the plot's edge), as many as the build's share of the crew, up to three.
    void drawTownWorkers(const float* viewProj);
    // The town's people (docs/SETTLEMENT.md, "The town view"): townsfolk walking the streets
    // between the buildings, more as the population grows, and a crowd at the market.
    void drawTownsfolk(const float* viewProj);
public:
    // The town view (Cameron, 30 Nov): the settlement from above, Clash of Clans style, to
    // build in; walking it stays third person. Drag pans, two fingers zoom, a tap on a plot
    // opens its building. Lighter to draw: no shadows.
    inline static std::atomic<bool> townView_{false};
    inline static std::atomic<int> townTurns_{0};   // quarter turns asked for (the ROTATE button), taken by the next frame
    bool townViewAvailable();                    // on the settlement's ground, founded, no fight or scene
    bool townViewOn();                           // asked for, and available
    int takeTownPick() { return townPick_.exchange(-1); }   // a plot tapped in the town view (-1: none)
    // The PC's wheel in the town view (the phone pinches): the height, times k. Call on the render thread.
    void townZoomBy(float k) { townZoom_ = std::clamp(townZoom_ * k, 10.0f, 55.0f); }
private:
    Vector3 townFocus_{0, 0, 0};
    bool townFocusSet_ = false;
    // The town view is Caesar III's: a flat (orthographic) view down the diagonal from far off, turned
    // in quarter turns. townZoom_ is the metres from the middle of the screen to its top edge
    // (Cameron 12-14: the 75 m perspective eye was still too close in).
    float townZoom_ = 30.0f;
    float townYaw_ = 0.0f, townYawTo_ = 0.0f;   // the view's compass turn (degrees), easing to the asked one
    float lensTownZoom_ = 0.0f;                  // the zoom the projection was last built for
    static constexpr float kTownPitch = 30.0f, kTownEyeDist = 220.0f;
    struct TownAxes { Vector3 fwd, right, up; };
    TownAxes townAxes() const;
    std::atomic<int> townPick_{-1};
    int townPtr_[2] = {-1, -1};
    float townPtrX_[2] = {0, 0}, townPtrY_[2] = {0, 0};
    float townDownX_ = 0, townDownY_ = 0, townPinch0_ = 0, townZoom0_ = 0;
    bool townDragged_ = false;
    bool townTouch(int action, int id, float x, float y);   // 0 down, 1 move, 2 up, 3 cancel; true when it took it
    int townPlotAt(float wx, float wy);                     // the plot under a window point
    std::string townStreetKey_;                             // the streets the ground was last painted with
    void syncTownStreets();
    bool lensTown_ = false;                                  // the projection was last set for the town view
    // The townsfolk: each walks from one built plot's door to another's along the
    // streets, waits a little, and goes on (drawTownsfolk).
    struct TownWalker { std::vector<Vector3> path; size_t leg = 0; float along = 0, wait = 0, clip = 0; int at = 0; };
    std::vector<TownWalker> townWalkers_;
    float townClock_ = 0.0f;
public:
    std::vector<float> workerJointMatrices_;
    float workerClock_ = 0.0f;
    // One rank-up attempt on the equipped weapon (WeaponTempering.h).
    // "1|message" on a rank-up, "0|message" on a failed attempt or a refusal,
    // "2|message" on a critical fail (ranks lost).
    // accuracy: the average of the anvil's blows (0..1), or below 0 when ranked up without the anvil.
    std::string temperEquippedWeapon(int stoneRankIndex, float accuracy) { return temperWeapon(-1, stoneRankIndex, accuracy); }
    // The rank-up screen (RankUpScreen.kt). A weapon is -1 (the one in hand) or its place in the inventory.
    //   getRankUpWeapons: "index|name|damage|Steel rank 2 of 10|in hand 1/0" for every weapon the player has.
    //   getRankUpInfo:    "name|damage|defence|tier|rank|max rank|metal|fails|max attempts|chance %|bars needed|bars held|
    //                      iron needed|iron held|gold needed|gold held|stones held|fully ranked 1/0|why it can't be worked|metal index|
    //                      icon|critical fail per auto attempt, in tenths of a percent|safe rank"
    //   getRankUpBars:    "metal index|Name|count" for every bar.
    //   temperWeapon:     one attempt, "1|message" or "0|message" (see temperEquippedWeapon's accuracy).
    std::vector<std::string> getRankUpWeapons();
    std::vector<std::string> getRankUpBars();
    // "smithing 0..10|luck|hot spot x|stays hot x|critical fails x, percent|perks held, ';' between|what the forge's level adds|
    //  Blacksmith rank held|that rank's metal"
    std::string getRankUpSmith();
    // The Blacksmith tree's perks and techniques, for the skill card:
    // "node name|node level needed|name|what it does|earned 1/0".
    std::vector<std::string> getSmithPerks();
    std::string getRankUpInfo(int weaponIndex, int stoneRankIndex);
    std::string temperWeapon(int weaponIndex, int stoneRankIndex, float accuracy);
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
    // The pack's pieces in gearRows' order (by pack index): which piece it is, and whether it's yet to be looked at.
    struct PackMark { const void* id; bool fresh; };
    std::vector<PackMark> packMarks() const;
    int freshInPack() const;
    void seenInPack(const void* id);
    // The smithy's Keen Edge: critical chance a blacksmith adds to a piece you own.
    std::vector<std::string> critEdgeSmith();            // the skill, the luck and the stones
    std::vector<std::string> critEdgeRows(int stone);
    std::string critEdgeAdd(int index, int stone);       // what came of it
    std::shared_ptr<Item> edgePiece(int index) const;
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
    std::string getQuickSpell() const;   // what the attack button's tap casts now ("": the weapon)
    bool quickSpellBars(int index) const {   // the pack item can't be worn while a spell's on the quick attack
        if (!player_ || index < 0 || index >= (int) player_->getInventory().size()) return false;
        auto it = player_->getInventory()[index];
        return it && player_->quickSpellBars(*it);
    }
    std::string getQuickChoice() const { return player_ ? player_->getQuickSpell() : ""; }   // as picked, collar or not
    bool setQuickSpell(const std::string& name) { return player_ && player_->setQuickSpell(name); }
    bool areSpellSlotsFull(const std::string& name);   // no slot of its sort left (ultimates have their own two)
    bool isUltimate(const std::string& name) const { return player_ && player_->isUltimate(name); }
    // Why a button waits: seconds of cooldown left (and its whole length), or too little mana.
    struct SlotWait { float left = 0, total = 0; bool noMana = false; };
    SlotWait slotWait(int slot) const;
    bool slotReady(int slot) const;   // what's on a button could be used now (its cooldown, mana, weapon; not whether there's a foe)


    void testMagicSystem();
    // What spells look like (see SpellFx.h).
    SpellFx spellFx_;
    void handleTap(float x, float y);
    // Close third person: pitch above the horizon, the eased switch between views,
    // and a pause on the lock-on's swing after the player turns the camera by hand.
    float camPitch_ = 0.32f, viewBlend_ = 0.0f, orbitHold_ = 0.0f;
    bool camThrough_ = false;   // backed into a prop: the camera stays back and the prop is cut down (Props::cutAway)
    float camLogTimer_ = 0.0f;
    inline static std::atomic<bool> debugCamCut_{true};       // debug: "camcut on|off"
    inline static std::atomic<bool> debugCamLog_{false};      // debug: "camlog on|off"
    inline static std::atomic<float> debugCamYaw_{-1000.0f};  // debug: "camyaw <degrees>", once
    float camReach_ = 4.2f;   // the close view's eased pull-in in front of walls
    int orbitPointer_ = -1;
    float orbitLastX_ = 0, orbitLastY_ = 0, orbitDownX_ = 0, orbitDownY_ = 0;
    bool orbitDragged_ = false;
    bool thirdPerson() const;
    // (Not while a scene is read: the shots show who's there, and the world holds still.)
    bool firstPerson() const override { return cameraView_.load() == 2; }
    bool closeView() const override { return thirdPerson() && !story_.paused(); }
    // First person (docs/CAMERA.md, step 8): the camera in the character's head, the head not drawn.
    // It rides on the close view: picked, the close view is on too, and first person blends in over it.
    bool firstPersonPicked() const;
    // The ward's shield in front of the player (docs/CINEMATIC.md section N): formed as it's raised,
    // standing through fights, flaring when it takes a blow, put away out of them.
    void drawWardShield(float dt);
    float wardAge_ = 99.0f;    // seconds since the ward went up
    float wardShow_ = 0.0f;    // how much of the shield shows, eased
    float wardFlare_ = 0.0f;   // after a blow it turned, fading
    // A big move steps first person back out to the close view until it ends: a cinematic skill,
    // a spin, a slam, a grapple or throw, the montante's loop.
    bool fpBigMove() const;
    float fpBlend_ = 0.0f;           // 0 the close view, 1 in the head
    float fpPitch_ = 0.1f;           // looking down (+) or up (-), radians
    // The close views' bob: the head's own rise and sway in the walk and run clips (so it keeps time with
    // the feet), a share of it, eased in on the move and out standing or in a move.
    Vector3 headBob_{0, 0, 0};       // the head joint now, against its eased place (fpHead_)
    Vector3 camBob_{0, 0, 0};
    float bobOn_ = 0.0f, bobPeak_ = 0.0f, bobLogTimer_ = 0.0f;
    Vector3 fpHead_{0, 1.6f, 0};     // the head joint from the feet, eased: the clips' bob and sway left out
    bool fpHeadSeen_ = false;
    float fpLens_ = -1.0f;           // the blend the projection was last built for
    bool lensClose_ = false;   // the close view's near plane (0.2 m) is in the projection
    int playerHeadJoint_ = -1;
    bool fpHideHead() const { return fpBlend_ > 0.5f; }


    std::string monsterDisplayName() const;
    std::string monsterBaseName() const;
    Vector4 roleTint(Vector4 t, const Monster& m) const;
    Vector4 openTint(Vector4 t) const;
    const Model *currentPlayerModel() const;
    const Model *currentEnemyModel() const;


private:
    std::mutex territoryMutex_;
    std::deque<std::string> territoryNews_;
    std::vector<std::string> territoryFresh_;   // news not yet shown on the HUD
    std::atomic<bool> leadBattle_{false};       // the arena fight on is a lead's strike (VillainDirector)
    void territoryNewsLocked(const std::string& line);
    void territoryTickLocked();

    void updateRenderArea();
    void createModels();
    void refreshGroundColor();
    void handlePlayerFallDeath();
    void notifyPlayerDied();
    // tint multiplies onto the model's sampled texture color (see uTintColor
    // in the fragment shader); defaults to {1,1,1,1}, a no-op.
    void drawThrownWeapons(const float* viewProj);   // knives, axes and spears in flight
    void renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint = {1.0f, 1.0f, 1.0f, 1.0f});
    // Cinematic combat B: while an enemy reels (Simulation::Reaction) its body and all it holds are
    // tipped and lifted together - every model matrix built meanwhile goes through bodyPre_ first.
    float bodyPre_[16];
    bool bodyPreOn_ = false;
    void placeModel(float* out, const Vector3& pos, const Vector3& rot, const Vector3& scale) const;
    // `base`: the enemy's feet; hipH: its hip height (m), the turn's centre while it tumbles.
    void beginReaction(const Reaction& r, const Vector3& base, float yawDeg, float hipH);
    void endReaction() { bodyPreOn_ = false; }
    // The Act 1 raid's cutscene (STORYBOARD A1.2, StoryData "a1_raid"): the Regal Beasts hidden until each
    // one's cue, then coming in from beyond the east wall to its place; the grey wolf leaps onto your cage.
    // Runs on real time: the world holds while the story's lines are read.
    struct BeastEntry { bool cued = false; float t = 0.0f; bool landed = false; };
    bool raidStaged_ = false;
    bool raidSolo_ = false;     // the wolf's shots: the others (behind it, in frame) aren't drawn till the scene ends
    BeastEntry raidEntry_[4];   // BEAST_WOLF, BEAST_LION, BEAST_ELEPHANT, BEAST_BEAR
    float cineRealDt_ = 0.0f;
    // An ultimate's cut-in (D): a foe standing between the close camera and the player isn't drawn.
    bool cutInHides(const Vector3& p) const {
        if (cutInShot_ <= 0.2f) return false;
        Vector3 a = lastCamEye_, b = playerGroundedPos_;
        float ex = b.x - a.x, ez = b.z - a.z, l2 = ex * ex + ez * ez;
        if (l2 < 1e-4f) return false;
        float t = std::clamp(((p.x - a.x) * ex + (p.z - a.z) * ez) / l2, 0.0f, 1.0f);
        float dx = a.x + ex * t - p.x, dz = a.z + ez * t - p.z;
        return t < 0.85f && dx * dx + dz * dz < 1.1f * 1.1f;
    }
    float reactHip(MonsterRace race, const EnemyKind& k) const { return race == MonsterRace::WOLF ? 0.45f * k.drawScale : 1.0f * k.size; }
    // A weapon in a figure's hand, drawn from its cached mesh with a transform
    // (buildHeldModel rebuilds and uploads the mesh each frame: fine for one
    // player, too slow for a crowd). False if the rig has no such hand.
    bool drawHeld(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                  const CharacterAnimState* st, const char* hand, const float* viewProj,
                  Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint);
    // Level-up light burst + blast wave around `at`, t seconds in.
    void drawLevelUpEffect(const float* viewProj, const Vector3& at, float t);
    std::unique_ptr<Model> effectRing_, effectColumn_, effectSphere_, footShadow_;
    // The world's ground (Terrain.h) - built at model creation.
    Terrain::Mesh terrain_;
    Props props_;   // trees, bushes, boulders, reeds (Props.h)

    // The stance for the player's held weapon ("one_handed", "two_handed" or none).
    std::string playerStanceName() const;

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
    // The additive layer over the player's pose: the hit flinch (Simulation::flinch_)
    // and the head turning to what you fight or talk to (GAMEPLAY_UPGRADE_1 step 2).
    float lookYaw_ = 0.0f;
    void playerAdditives(const SkeletalModel& skel);
    void buildPlayerPose(const SkeletalModel& skel);
    std::vector<float> gearBones_;   // a glove's bones (its own finger joints)
    const SkeletalModel* currentPlayerSkeletal() const;
    const SkeletalModel* playerSkeletalFor(bool female) const override { return female ? playerSkeletalFemale_.get() : playerSkeletalMale_.get(); }
    const SkeletalModel* currentEnemySkeletal() const;
    // Multiply-tint for a race sharing the Orc placeholder body/rig - see
    // the .cpp for the color table. The active target passes
    // currentMonsterRace_; squad members pass their own race.
    Vector4 enemyRaceTint(MonsterRace race) const;

    // Frame-time profiling, accumulated in render() and logged as a "PERF:"
    // line every 120 frames (frame/draw/skinning/swap averages).
    struct FrameStats {
        double frameMs = 0, drawMs = 0, skinMs = 0, swapMs = 0, allyMs = 0;   // allyMs: CPU time drawing allies
        int frames = 0;
        double shadowMs = 0, casters = 0, casterVerts = 0, staticRedraws = 0, crowd = 0;
        int slow = 0;                    // frames over 18 ms (a missed refresh at 60 Hz)
        double worstFrame = 0, worstDraw = 0, worstSwap = 0;
    };
    FrameStats frameStats_;
    // The player's weapon drawn from its own GPU copy, moved by a matrix, instead of a copy of its vertices
    // built on the CPU every frame (15 Dec perf: ~1 ms a frame for the sword). buildPlacedModel only records
    // the placement while deferHeld_ is set; renderPlaced draws it.
    float camYawVel_ = 0.0f;                // the camera's turn, radians a second, eased
    float camLeanW_ = 0.0f;                 // the camera's lean toward the engaged enemy, eased (0..1)
    Vector3 camLeanAt_ = {0, 0, 0};          // where it leans toward, from the player, gliding between targets
    bool deferHeld_ = false;
    struct HeldPlacement { const Model* weapon = nullptr; float m[16]; } heldPlaced_;
    void renderPlaced(const SkeletalModel& skel, const float* m, const Model& weapon, const float* viewProj,
                      Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint);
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
                     const PoseOverlay* pose = nullptr, const SkeletalModel* drawAs = nullptr);

    // Equippable gear drawn on the player's body: one skinned mesh per piece,
    // sharing the body's skeleton, shown while an item is worn in its slot
    // (tools/warden/gear_fit.py builds them and models/<name>_gear.json).
    struct GearPiece {
        std::string name;
        std::string set;            // which gear set (manifest "set"); worn items pick theirs by name
        Slot slot = Slot::TORSO;
        uint32_t coverBit = 0;      // bit in the body's per-vertex coverMask
        bool female = false;        // fitted to the female body (manifests *_gear_f.json)
        int body = 0;               // which body it fits: 0 the male Warden, 1 the female, kBodyTypeBase + ... a body type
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
    void loadGear(AAssetManager* assetManager, const std::string& manifestPath, bool female = false, int body = -1);
    bool playerIsFemale() const;
    // The player's body types (Appearance::bodyType; tools/warden/build_body.sh): [gender][type]. A type whose files
    // aren't there is left empty and the player wears the Warden body of that gender instead. Other people (allies,
    // the camp, story figures) keep the two Warden bodies and their face presets.
    static constexpr int kBodyTypeBase = 2;
    struct BodyType {
        std::shared_ptr<SkeletalModel> model;
        std::shared_ptr<SkeletalModel> shadow;     // its _lod, drawn into the shadow map in its place
        std::shared_ptr<TextureAsset> regions;     // skin / hair / eyes recolour map
        std::shared_ptr<TextureAsset> tattoos;     // a design per channel (tools/warden/tattoo_bake.py)
        float luma[3] = {0.7f, 0.4f, 0.35f};       // the regions' mean luminance (<name>_look.json)
        float height = 1.80f;                      // metres (drawn against the Warden's 1.80)
        bool available = false, tried = false;     // its files are there / loading was attempted
    };
    BodyType bodyTypes_[2][4];
    void loadBodyTypes(AAssetManager* assetManager);
    void loadBodyType(AAssetManager* assetManager, int gender, int type);
    void ensurePlayerBody();
    // The body the player wears: 0 / 1 the Warden bodies, kBodyTypeBase + gender * 4 + type a body type.
    int playerBodyIndex() const;
    const BodyType* playerBodyType() const;

    // --- The camp (Camp.h): its people, the sanctuary and their dialogue ---
    // Camp people stand posed, not animated: each is skinned once on the CPU
    // (body with covered skin dropped, gear, head) and drawn as static
    // meshes - GPU-skinning half a dozen dressed figures costs more than the
    // whole fight on a phone.
    // posed: on the low-detail pieces (the _lod files); posedFull: on the full pieces, for when the
    // camera is close (a framed shot, or walking past) - posed the first time it's needed, dropped
    // again once the camera is well away.
    struct CampNpcState { float yawDeg = 0.0f; bool placed = false; std::vector<Model> posed, posedFull; };
    // Within this of the camera's eye, people are drawn with the full pieces (beyond it the
    // low-detail ones); the full pose is let go past kFigureFullDrop.
    // (5 m until 29 Nov: the close camera puts people 5-9 m off big on screen, and the LODs' pinholes showed.)
    // The PC (14 Dec 2026) draws the full pieces much further out: its big screen showed the low-detail pieces'
    // pinholes and seams from the usual camera, 15-25 m off, and its GPU has room. Enemies follow the same rule.
    // RIFTS_LODNEAR=<metres> overrides it on the PC (for A/B looks and timings).
#ifdef RIFTS_PC
    static constexpr float kFigureFullNearDefault = 32.0f;
#else
    static constexpr float kFigureFullNearDefault = 9.0f;
#endif
    static inline float kFigureFullNear = kFigureFullNearDefault, kFigureFullDrop = kFigureFullNearDefault + 4.0f;
    bool figureNear(Vector3 p) const {
        float dx = p.x - lastCamEye_.x, dy = p.y + 1.2f - lastCamEye_.y, dz = p.z - lastCamEye_.z;
        return dx * dx + dy * dy + dz * dz < kFigureFullNear * kFigureFullNear;
    }
    // A posed figure, the full or the low-detail set by how near the camera is.
    const std::vector<Model>& figureModels(CampNpcState& st, Vector3 at, bool female, int head, const std::string& gearSet, int seed);
    void poseCampNpc(int i);
    bool campNpcShown(const Camp::Npc& n) const;
    void poseFigure(CampNpcState& st, bool female, int head, const std::string& gearSet, int seed, bool full = false);
    CampNpcState campNpcs_[Camp::kNpcCount];
    bool campSpoke_[Camp::kNpcCount] = {};   // a kind/hard word already said this visit
    std::vector<int> campOptions_;           // actions behind the open dialogue's buttons
    std::atomic<int> campNearbyNpc_{-1};
    std::atomic<bool> playerInCamp_{false};
    std::atomic<bool> playerInTown_{false};   // inside the player's own settlement (a sanctuary, as the camp is)
    // Exclusion zones: the safe places of the zone the player is in (the
    // camp's fire, the player's own settlement; a new safe town is one more
    // line in safeZones()). No enemy can enter one, no roaming pack starts
    // on a player inside one, and a pack that has chased the player in
    // gives up. Story fights are the exception: they happen where they happen.
    struct SafeZone { float x, z, radius; };
    std::vector<SafeZone> safeZones();
    bool inSafeZone(float x, float z, float margin = 0.0f);
    float safeZoneTimer_ = 0.0f;              // seconds the player has sat in one with a pack outside
    void updateCamp(float deltaTime);
    void drawCamp(const float* viewProj);
    // One button (Interact.h): what a tap on the attack button does now. Gathered
    // each frame after the camp's people have turned; read by the HUD.
    std::vector<Interact::Candidate> interactCands_;
    Interact::Target interactTarget_;            // render thread
    mutable std::mutex interactMutex_;
    Interact::Target interactShown_;             // the copy the UI thread reads
    float interactHighlight_ = 0.0f;             // the target ring's fade in (0..1)
    void updateInteract(float deltaTime);
    // Sound in the world (GAMEPLAY_UPGRADE_1 step 3): the loops' levels, the farm dogs,
    // the wolves' howl when a pack comes on.
    void updateSoundWorld(float deltaTime);
    bool headerStopped_ = false, dogsCued_ = false;
    float dogTimer_ = 4.0f;
    const Monster* howled_ = nullptr;
    bool hostileClose() const;
    void drawInteractHighlight(const float* viewProj, float timeSeconds);
public:
    // "kind|source|id|name" of the action button's target; kind 0 (Attack) when a
    // hostile is close, a fight is on, or nothing is in reach.
    std::string interactTarget() const;
    // World objects (Interactables.h): their conversation ids start here (CampDialogue
    // opens them like a person; Renderer::campDialogue runs them).
    static constexpr int kObjectBase = 200;
    bool objectUsed(const Interactables::Object& o) const;   // looted / used up (or, for the gate, open)
    std::vector<std::string> useObject(int index);
    long today() const;
    // The action button on a world object (Interactables.h): runs on the render thread.
    void requestUseObject(int id) { useObjectRequest_.store(id); }
    // The action button's LOOT on an ash pile (DIALOGUE_AND_STANDING §11), by its serial.
    void drawAshPiles(const float* viewProj);
    std::atomic<int> useObjectRequest_{-1};
    // A conversation stays open while its person is this close (a little past talking range).
    bool npcInRange(int npc) const { return npcRange_[std::max(0, std::min(npc, kNpcRangeSlots - 1))].load() && npc >= 0 && npc < kNpcRangeSlots; }
    static constexpr int kNpcRangeSlots = 256;
    std::atomic<bool> npcRange_[kNpcRangeSlots] = {};
    // Nearest camp NPC in talking range, or -1 (polled by the HUD).
    int campNearbyNpc() const { return campNearbyNpc_.load(); }
    // Talks to a camp NPC: option -1 opens, otherwise picks one of the last
    // reply's buttons. Returns {title, line, button labels...}, or a single
    // command: "@shop", "@forge", "@close".
    std::vector<std::string> campDialogue(int npc, int option);
    // A story scene is waiting to be read (the panel opens it by itself).
    bool storySceneWaiting() const { return story_.sceneWaiting(); }
    // Cutscenes (StoryBeat::shot) for the Android overlay: {letterbox 0/1, fade 0..1, fade is white 0/1}.
    void cinematicState(float out[3]) const { out[0] = cineBars_.load(); out[1] = cineFade_.load(); out[2] = cineWhite_.load(); }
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
    int storyLevel() const;
    // Slaver camps (SlaverCamps.h, BUILD_ORDER step 9): open once the Pens are done. Stepping
    // into a held camp starts its fight; the camp being fought and its next wave; the gates
    // ("camp:<i>:<k>") that empty its cages.
    bool campsOpen() const;
    // Rift runs (RiftRuns.h): open after the Pens or at level 10; salvage fused into mana stones.
    bool riftsUnlocked() const;
    bool debugRiftsOpen_ = false;
public:
    std::string fuseRiftSalvage(int rank);
private:
    bool updateCamps();                // in updateStory: true while a camp's fight has the field
    void spawnCampWave(int i, int wave);
    void breakOffCamp(const char* why);
    bool campGate(const std::string& id) const;
    int campFight_ = -1, campWave_ = 0;
    float campRefresh_ = 0.0f;
    // The slavers standing round their fires till you walk in (a fight's later waves wait there too).
    struct CampGuard { int wave; MonsterRace race; MonsterClass cls; };
    std::vector<CampGuard> campGuards(int i) const;
    void drawCampGuards(const float* viewProj);
    std::map<int, CharacterAnimState> campIdle_;
    std::vector<CampNpcState> storyNpcs_;      // posed per zone
    // Cutscenes: the story line's shot (CamShot) frames the camera; cues fade the screen, open and close
    // the tear over silo seven, shake the view.
    CamShot cineShot_;
    int cineSerial_ = -1;
    float cineTime_ = 0.0f, cineBlend_ = 0.0f, cineIdle_ = 0.0f;
    float fadeAmt_ = 0.0f, fadeTarget_ = 0.0f, fadeRate_ = 1.0f;
    bool fadeWhite_ = false;
    float riftAmt_ = 0.0f;
    bool riftCued_ = false, riftClosing_ = false;
    int riftZone_ = -1;
    std::atomic<float> cineBars_{0.0f}, cineFade_{0.0f}, cineWhite_{0.0f};
    void cineCamera(float realDt, Vector3& camEye);
    void clearShot(CamShot& shot);
    void frameShot(CamShot& shot);   // a framed shot's eye and look, from the person's height
    void cineCue(const std::string& cue, float seconds);
    bool cineAnchor(const std::string& anchor, Vector3& at, Vector3& right, Vector3& fwd);
    void drawRiftTear(Vector3 camEye);
    // The story's beasts (the Regal Beasts' models/game/<file>.glb: four-legged,
    // unrigged, standing as built), loaded on first sight.
    std::map<std::string, std::shared_ptr<Model>> storyBeasts_;
    const Model* storyBeast(const char* file);
    float beastClock_ = 0.0f;   // the beasts' breathing
    // The Regal Beasts rigged and keyed (BUILD_ORDER step 7; tools/races/rig_regal.sh):
    // models/game/<name>_rig.glb, rigged at wolf size and drawn up to their own heights.
    // regalRig() is null when a beast has no rig shipped: its static model stands in.
    std::map<std::string, std::shared_ptr<SkeletalModel>> regalRigs_;
    std::vector<std::shared_ptr<SkeletalModel>> regalShadows_;   // their shadow stand-ins
    const SkeletalModel* regalRig(const std::string& name);   // "haska", "ardan", "vell", "bear"
    struct BeastActor { CharacterAnimState anim; float roarIn = -1.0f; };
    std::map<int, BeastActor> beastActors_;   // story people (kBeastNpc + index), placed pieces (place * 1000 + piece)
    static constexpr int kBeastNpc = 1000000;
    // Idles, and now and then roars (the raid's beasts).
    void animateBeast(BeastActor& a, const SkeletalModel* rig, bool roars, int seed, Vector3 at);
    // The settlements' beast pieces (Settlement::BEAST_*): the raid, the bear at the den.
    void drawRegalPieces(const float* viewProj);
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
    std::shared_ptr<Model> siloInside_;
    bool siloInsideTried_ = false;
    // A story group: the first is the locked target, the rest its squad;
    // adds (a raid's phases) join the squad without touching the target.
    void spawnStoryGroup(const std::vector<EncounterWave>& group, bool adds);
    // A story boss leaves the fight alive (Encounter::bossEscapesAt / endsAtPlayer): it and its
    // pack are gone, and the fight counts as won without the kill (no verdict to give).
    void storyBossLeaves(const char* why);
    bool storyBossLeft_ = false;
    void drawStory(const float* viewProj);
    // In the base or the camp: where forging and peaceful business happen.
    bool inSafePlace() const { return state_ == GameState::BASE || playerInCamp_.load() || playerInTown_.load(); }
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
    std::shared_ptr<Model> greatswordModel_, bowModel_, arrowModel_, spearModel_, longswordModel_, daggerModel_, daggerRevModel_;
    const Model* leftBladeModel() const;   // the left hand's blade (twin blades), or null
    std::shared_ptr<Model> katanaModel_, sayaModel_, chakramModel_;
    std::shared_ptr<Model> mageStaffModel_, mageStaffBackModel_;   // tools/props/mage_staff.py (the second as it hangs on the back, crystal up)
    const Model* heldStaffModel() const { return heldKind() == WeaponKind::MAGE_STAFF && mageStaffModel_ ? mageStaffModel_.get() : staffModel_.get(); }
    std::shared_ptr<Model> staffModel_, daneAxeModel_, beardedAxeModel_, maceModel_, pollaxeModel_, greatHammerModel_;
    // Mining: the pick (in hand while a vein is worked, tools/props/pickaxe.py) and the
    // veins (StoryData::veins; tools/props/ore_veins.py): iron, steel, mana, and a spent one.
    std::shared_ptr<Model> pickaxeModel_, veinModels_[4];
    void drawVeins(const float* viewProj);
    std::shared_ptr<Model> herbModels_[2];   // [placeholder] the bush and the reeds props, tinted by herb
    void drawHerbs(const float* viewProj);
    const Model* axMhModel() const;   // the axe or mace in hand
    // The fist weapons, skinned to the hands like gloves: [female][focus][left].
    std::shared_ptr<SkeletalModel> fistModels_[2][2][2];
    void drawBowString(const SkeletalModel& skel, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint);   // two-handed (right hand), bow (left hand)
    int playerRightHandJoint_ = -1;
    int playerLeftHandJoint_ = -1;
    // Builds the attachment for the equipped right-hand weapon in the
    // player's normalized model space (drawn with the player's transform).
    bool buildWeaponModel(const SkeletalModel& skel, Model& out);
    // Any weapon (shared weapon convention) in skel's right-hand socket,
    // posed by jointMatrices from that character's skinning this frame.
    // st: the wielder's animation, for the socket's per-clip wrist corrections.
    // flip: 0..1, the weapon turned over in the hand (180 degrees about its edge axis, the grip staying in the fist)
    // for the PC's guard's reverse grip.
    bool buildHeldModel(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                        Model& out, const CharacterAnimState* st = nullptr, const char* hand = "RightHand",
                        Vector3* blade = nullptr, float* placed = nullptr, float flip = 0.0f) const;
    // A weapon at an explicit raw-skin-space matrix (the dropped greatsword).
    void buildPlacedModel(const SkeletalModel& skel, const float* m, const Model& weapon, Model& out, Vector3* blade) const;
    // The player's blade this frame (base, tip) in the body's model space,
    // from buildWeaponModel(); and the swipe trail drawn behind it in swings.
    Vector3 playerBlade_[2] = {};
    std::vector<SwipeSample> swipeTrail_;
    Vector3 playerBladeL_[2] = {};       // the twin blades' left blade (base, tip), model space
    bool leftBladeOut_ = false;
    std::vector<SwipeSample> swipeTrailL_;
    float hitStopCooldown_ = 0.0f;   // one hit freeze per blow
    Vector3 swipeVelocity_{0, 0, 0};   // the blade tip's, last swing frame (units/s)
    // Cool steel, warming to gold as the player masters the weapon.
    Vector4 swipeColor() const {
        float k = swingMastery_;
        return {0.75f + 0.25f * k, 0.82f + 0.03f * k, 1.0f - 0.55f * k, 0.8f + 0.2f * k};
    }
    std::shared_ptr<Model> orcWeaponModel_;
    // The levy carbine (STORYBOARD.md A1.3b/A1.4b): on the player's back once recovered
    // (has_carbine), then on Skarn's (skarn_has_carbine). Bow convention, BowBack/CarbineBack.
    std::shared_ptr<Model> carbineModel_;
    // Muscle (Appearance::muscle): per joint, a bind-space swell across the bone, multiplied into the
    // skin matrices of the next drawSkinned of muscleSkel_ (the player's body; its head and gear reuse them).
    const SkeletalModel* muscleSkel_ = nullptr;
    const SkeletalModel* muscleBuiltFor_ = nullptr;
    float muscleBuiltAt_ = 0.0f;
    std::vector<float> muscleK_;
    void prepareMuscle(const SkeletalModel& skel, float muscle);
    std::shared_ptr<Model> hallModels_[2];
    bool hallTried_[2] = {false, false};
    void drawDungeonHall(const float* viewProj);
    static void mirrorLeftHand(SkeletalModel& body);
    void drawEnemyShield(const SkeletalModel& skel, const CharacterAnimState& st, const float* viewProj,
                         Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint);
    void drawCarbine(const SkeletalModel& skel, const std::vector<float>& joints, const char* socket,
                     const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint);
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
    std::shared_ptr<Model> boudaWeaponModel_;   // bouda_club.glb (2026-12-06)
    std::shared_ptr<SkeletalModel> bogLizardSkeletalModel_;
    std::shared_ptr<SkeletalModel> boudaSkeletalModel_;
    std::shared_ptr<SkeletalModel> koboldSkeletalModel_;
    std::shared_ptr<SkeletalModel> wolfSkeletalModel_;
    std::shared_ptr<SkeletalModel> oldGreySkeletalModel_;   // the wolves' leader, his own model (2026-12-18)
    std::shared_ptr<SkeletalModel> loyalistSkeletalModel_;
    std::shared_ptr<SkeletalModel> proctorSkeletalModel_;
    std::shared_ptr<SkeletalModel> collarMasterSkeletalModel_;
    std::shared_ptr<SkeletalModel> skarnSkeletalModel_;   // Skarn Grey-Hide (Meshy); the werewolf stands in   // his own model (Meshy); the orc captain stands in
    std::shared_ptr<TextureAsset> proctorPlatesTex_;   // proctor_plates.png   // Proctor Dunmore, his own Meshy model (2026-12-18)
    std::shared_ptr<Model> batonModel_, coinModel_, pouchModel_;
    std::shared_ptr<SkeletalModel> werewolfSkeletalModel_;
    // The Fallen: 12 ft corrupted angels, wings folded behind, a broken greatsword.
    std::shared_ptr<SkeletalModel> fallenSkeletalModel_;
    std::shared_ptr<Model> fallenWeaponModel_;
    // Sythael, general of the Fallen (13 ft): leads General waves.
    std::shared_ptr<SkeletalModel> sythaelSkeletalModel_;
    std::shared_ptr<Model> sythaelWeaponModel_;
    EnemyKind kindFor(MonsterRace race, MonsterClass cls) const;
    EnemyKind namedKind(const Monster& m, EnemyKind byRace) const override;
    std::vector<float> enemyJointMatrices_; // reused per enemy draw
    std::vector<float> allyJointMatrices_;  // reused per ally draw (territory battles)
    // Low-detail bodies for allies (tools/warden/make_lod.py 0.12: ~2k vertices), posed by the full ones.
    std::shared_ptr<SkeletalModel> allyBodyMale_, allyBodyFemale_;
    // Low-detail enemy bodies (tools/warden/make_lod.py 0.15: ~2.5k vertices, from ~15k),
    // posed by the full rig. A battle is vertex-bound on the phone's GPU.
    std::map<const SkeletalModel*, std::shared_ptr<SkeletalModel>> enemyLods_;
    Vector3 lastCamEye_ = {0, 0, 0};
    const SkeletalModel* enemyLod(const SkeletalModel& full, Vector3 pos) const;

    // Ground-surface Y for a world (x,z) position - the single place
    // characters, loot, and the camera get their ground level from.
    float groundHeight(float worldX, float worldZ) const override;
    void syncWorld() override;
    int alliesNear(const Vector3& pos, float r) const override;
    std::map<std::string, std::shared_ptr<Model>> shieldModels_;
    const Model* shieldModel() const;
    void solidsCollide(Vector3& pos, float radius, float below = -1e9f) const override;
    bool autoTrackTarget(float& x, float& z) override {
        std::lock_guard<std::mutex> l(navMutex_);
        if (!navHasTarget_) return false;
        x = navTargetX_; z = navTargetZ_;
        return true;
    }
    bool autoTrackPerson() const override { return navPerson_.load(); }
    std::atomic<bool> navPerson_{false};
    bool hasEnemyRig(MonsterRace race) const override;
    bool pointsDraftOpen() const override;
    float heldBladeLength() const override;
    float leftBladeLength() const override;
    void afterPlayerMoved(float deltaTime) override;
    JNIEnv* env_;
public:
#ifndef __ANDROID__
    // The PC build's HUD values (updateUI fills them in place of the Kotlin HUD's updateHUD call).
    // What updateUI() sends the Kotlin HUD, and the engine's calls to open Kotlin screens, for the PC's in-engine UI.
    struct PcHud {
        int level = 0, health = 0, mana = 0, stamina = 0, questStatus = 0;
        int hp = 0, hpMax = 0, mp = 0, mpMax = 0, sp = 0, spMax = 0;   // the bars' numbers
        bool died = false, canPortal = false, openShop = false, openForge = false;
        std::string objective, className, orderName, rank, title;
        // What's on you: harm (bad) and what protects you. value: health a second, or the points a shield has left.
        struct Condition { std::string name, icon; bool bad; float left, value; };
        std::vector<Condition> conditions;
    };
    PcHud pcHud_;
#endif
private:
    android_app *app_;
    EGLDisplay display_;
    EGLSurface surface_;
    EGLContext context_;
    EGLint width_;
    EGLint height_;

    bool shaderNeedsNewProjectionMatrix_;


    std::unique_ptr<Camera> camera_;
    std::unique_ptr<Shader> shader_;
    std::vector<Model> models_;

    float stormView_ = 0.0f;   // 0..1: the camera drawn back to see an ultimate

    struct LootParticle {
        Vector3 pos;
        Vector3 vel;
        float life;
        bool isGold;
        float spin = 0.0f;   // degrees a second, while it's in the air
        float turn = 0.0f;
        bool down = false;
    };
    std::vector<LootParticle> activeLootParticles_;

    void refreshTargetCard(float deltaTime);
    std::mutex targetCardMutex_;
    std::string targetCard_;
    float targetCardTimer_ = 0.0f;
    // Damage popups projected to the screen each frame for the Android
    // overlay: (x px, y px, damage, age 0..1, onPlayer) per popup.
    std::mutex popupMutex_;
    std::vector<float> popupData_;
    std::string nameplate_;   // getNameplate()
    bool boyGone_ = false;   // the opening's fork: the boy was given up (who's shown is gone over again)
    std::string conditions_;  // conditionsShown()
    void drawLockOnRing(const float* viewProj, float timeSeconds);
    // The zone's standing lamps (ZoneWorld::lamps): a pool of light on the ground
    // under each and a glow at the lamp (GAMEPLAY_UPGRADE_1 step 4).
    void drawLamps(const float* viewProj, float timeSeconds);
    WheatField wheat_;          // the prologue's standing wheat (built per zone)
    bool wheatReady_ = false;
    void buildWheat(int zone);
    std::unique_ptr<Model> lampPool_;
    void drawFootShadows(const float* viewProj);
    // The camera's aids (docs/CAMERA.md), from threats_: a red wedge on the ground
    // in front of an enemy winding up a swing, filling out to its reach and flaring
    // at the parry moment; and red arrows at the screen's edge toward enemies out of view.
    void drawTelegraphs(const float* viewProj);
    void drawThreatMarkers(const float* viewProj);
    std::unique_ptr<Model> telegraphQuad_, telegraphRing_, skillQuad_, skillRing_, markerQuad_, ashSmear_;
    bool telegraphCb_ = false;   // the colours they were painted in
    enum class Rim { NONE, PLAYER, FRIEND, ENEMY };
    void setRim(Rim who);   // the lit edge on the figures drawn next
public:
    std::vector<float> getDamagePopups() {
        std::lock_guard<std::mutex> lock(popupMutex_);
        return popupData_;
    }
private:
    // Full-screen menus pause the world (set from the UI thread): the
    // simulation runs with zero elapsed time, drawing carries on.
public:
private:
    std::string objectiveText() const;
    // The map and compass (refreshNav(), render thread; read under navMutex_).
    void refreshNav(float deltaTime);
    std::mutex navMutex_;
    std::vector<std::string> navMarkers_;
    bool navHasTarget_ = false;
    float navTargetX_ = 0, navTargetZ_ = 0;
    int navTargetKind_ = 0;
    float navPlayerX_ = 0, navPlayerZ_ = 0, navCamYaw_ = 0;
    float navTimer_ = 0.0f;
    // Smoothed camera focus point (see render()); snaps on the first frame.
    Vector3 cameraFocus_ = {0, 0, 0};
    bool cameraFocusInitialized_ = false;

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
    std::map<const SkeletalModel*, float> headBottom_;   // each face preset's lowest modelled point (its neck cut)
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
    bool creatorBareBody_ = false;
    int creatorOrder_ = -1, creatorKit_ = -1;
    // The kit's weapon in the creator: away until the Kit tab (armed), then
    // drawn - a reach to where it's carried, then out into its stance - and
    // put away the same way (before a new kit's is drawn). creatorHeld_ is
    // the weapon in or headed for the hand; creatorDraw_ runs 0 (away) to 1.
    bool creatorArmed_ = false;
    // The greatsword in the creator: drawn off the back with the game's own
    // draw (gs_draw), then held in the style's guard (gs_styles.py's idles).
    float creatorGsHold_ = 0.0f;     // 0 the draw's last pose .. 1 the style's guard
    void updateCreatorDraw(float deltaTime);
    void applyCreatorRequests();
    std::shared_ptr<SkeletalModel> orcSkeletalModel_;


    std::map<Element, std::unique_ptr<Model>> elementProjectileModels_;
};

#endif //ANDROIDGLINVESTIGATIONS_RENDERER_H
