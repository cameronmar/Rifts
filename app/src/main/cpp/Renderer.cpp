#include <thread>
#include <sys/system_properties.h>
#include "Services.h"
#include "Renderer.h"
#include "TurnBlur.h"
#include "DungeonHall.h"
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
#include <array>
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
#include "WeaponTempering.h"
#include "SmithPerks.h"
#include "Counter.h"
#include "Materials.h"
#include "ModelLoader.h"
#include "GLBLoader.h"
#include "StageManager.h"
#include "ShopSystem.h"
#include "ManagementSystem.h"

#include "SimShared.h"

// The staff's own spell casts (14 Dec 2026) are cast from the staff in the right hand, the left hand
// free to gesture (as in mag_staff_bolt): it isn't held to the pole.
static bool staffOneHand(const std::string &clip) {
    for (const char *n : {"sweep", "rise", "circle", "cut", "spin", "flurry", "thrust", "leap"})
        if (clip == std::string("stf_cast_") + n || clip == std::string("mag_staff_") + n) return true;
    return false;
}

Renderer::Renderer(android_app *pApp) :
        app_(pApp),
        display_(EGL_NO_DISPLAY),
        surface_(EGL_NO_SURFACE),
        context_(EGL_NO_CONTEXT),
        width_(0),
        height_(0),
        shaderNeedsNewProjectionMatrix_(true),
        camera_(std::make_unique<Camera>()),
        env_(nullptr) {
#ifdef RIFTS_PC
    if (const char* e = getenv("RIFTS_LODNEAR")) {   // A/B: the distance the full pieces are drawn within
        kFigureFullNear = std::max(1.0f, (float) atof(e));
        kFigureFullDrop = kFigureFullNear + 4.0f;
    }
#endif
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
    if (float fixed = debugFixedDt_.load(); fixed > 0.0f) deltaTime = fixed;   // recording: an even step a frame
    const float wallDt = deltaTime;   // runs while the story holds the world (cutscene cameras, fades)
    if (worldPaused_.load()) deltaTime = 0.0f;
    if (story_.paused() && !creatorMode_) deltaTime = 0.0f;   // the world holds while the story is read
    wallFrameMs_ = hasLastFrame ? std::chrono::duration<double, std::milli>(frameStart - lastFrameStart).count() : 16.7;
    if (hasLastFrame) frameStats_.frameMs += wallFrameMs_;
    lastFrameStart = frameStart;
    hasLastFrame = true;
    // Cinematic beats (docs/CINEMATIC.md): the world all but stops for a moment
    // when a sword bites, and slows on a kill. The camera's jolt runs in real time.
    const float realDt = deltaTime;
    if (cutIn_ > 0.0f) { cutIn_ -= realDt; deltaTime *= 0.04f; }   // an ultimate's cut-in (D): the world all but held
    else if (hitStop_ > 0.0f) { hitStop_ -= realDt; deltaTime *= 0.03f; }
    else if (tutorial_.step == Tutorial::PARRY && parryWindowOpen_.load()) deltaTime *= Tutorial::kParrySlow;   // the parry lesson: time to see it
    else if (bossLessonSlow_.load()) deltaTime *= kBossLessonSlow;   // the Proctor's lessons: the blow comes in slowly, the button shown
    else if (slowMo_ > 0.0f) { slowMo_ -= realDt; deltaTime *= 0.3f + 0.7f * (1.0f - std::clamp(slowMo_ / 0.2f, 0.0f, 1.0f)); }   // eases back to speed
    hitStopCooldown_ = std::max(0.0f, hitStopCooldown_ - realDt);
    frameDeltaTime_ = deltaTime;
    spellFx_.update(deltaTime);
    applyCreatorRequests();

    if (!player_) {
        glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        if (beforeSwap_) beforeSwap_(*this);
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
        // The dialogue's questions about the player (docs/story/DIALOGUE_AND_STANDING.md §7, §10).
        Character* pc = player_.get();
        StoryDirector::Host host;
        host.tag = [pc](const std::string& tag) {
            if (tag == "Farmer") return true;   // every player is Earth-born (the levy's "Farmer")
            if (tag == Character::getOrderName(pc->getOrder())) return true;
            if (tag == Character::getOriginName(pc->getOrigin())) return true;
            // Resistance rank (TownSystem::rankForHall): Unchained, Runner, Fang, Packleader, Banner - at least.
            static const std::pair<const char*, MilitaryRank> kRanks[] = {
                {"Unchained", MilitaryRank::CORPORAL}, {"Runner", MilitaryRank::SERGEANT}, {"Fang", MilitaryRank::CAPTAIN},
                {"Packleader", MilitaryRank::MAJOR}, {"Banner", MilitaryRank::COLONEL}};
            for (const auto& [name, rank] : kRanks) if (tag == name) return (int) pc->getRank() >= (int) rank;
            return false;
        };
        host.giftCount = [pc](Standing::Gift g) { return pc->giftableCount((int) g); };
        host.takeGift = [pc](Standing::Gift g, int n) { return pc->giveAway((int) g, n); };
        host.day = [] { return Board::localDay(); };
        story_.setHost(std::move(host));
        storyBoundTo_ = player_.get();
        storyNpcsZone_ = -1;
    }
    if (storyBoundTo_ && skipLessonsFor_ == storyBoundTo_) {
        // Skipped lessons: dodge and roll are given at once; the magic still wakes in the first fight.
        story_.setFlag("skip_lessons");
        story_.setFlag("given_dodge");
        story_.setFlag("given_roll");
        skipLessonsFor_ = nullptr;
        aout << "TUTORIAL: lessons skipped (creator)" << std::endl;
    }
    if (storyBoundTo_) {
        int dz = debugZonePending_.exchange(-1);
        if (dz >= 0) story_.debugEnter(dz);
        applyTestStart();
    }
    {
        std::string skip;
        { std::lock_guard<std::mutex> lock(debugSkipMutex_); skip.swap(debugSkipTo_); }
        if (!skip.empty() && storyBoundTo_) story_.debugSkipTo(skip);
        std::string equip;
        { std::lock_guard<std::mutex> lock(debugSkipMutex_); equip.swap(debugEquip_); }
        if (equip == "templar set" && player_) {   // --es equip "templar set": the whole Templar set, worn
            static const struct { const char* name; Slot slot; } kSet[] = {
                {"Templar Tabard", Slot::CLOAK}, {"Templar Breastplate", Slot::TORSO},
                {"Templar Gauntlet (Left)", Slot::FOREARM_L}, {"Templar Gauntlet (Right)", Slot::FOREARM_R},
                {"Templar Greaves", Slot::LEG_L}, {"Templar Sabatons", Slot::FOOT_R}};
            for (const auto& p : kSet) {
                auto item = SmithingSystem::createGear(p.name, p.slot, MetalType::STEEL, 0, ManaStoneRank::COMMON, WeaponType::NONE);
                item->setArmorClass(ArmorClass::HEAVY);
                player_->addItemToInventory(item, "debug");
                const auto& inv = player_->getInventory();
                int idx = -1;
                for (int i = 0; i < (int) inv.size(); i++) if (inv[i] == item) idx = i;
                aout << "DEBUG: " << (idx >= 0 && equipInventoryItem(idx) ? "equipped " : "COULD NOT equip ") << p.name << std::endl;
            }
            equip.clear();
        }
        if (!equip.empty() && player_) {
            auto has =[&] { for (const auto& it : player_->getInventory()) if (it && it->getName() == equip) return true; return false; };
            if (!has()) player_->grantWeaponSamples();   // new characters only carry their kit's weapon
            const auto& inv = player_->getInventory();
            for (int i = 0; i < (int) inv.size(); i++)
                if (inv[i] && inv[i]->getName() == equip) {
                    bool ok = equipInventoryItem(i);
                    aout << "DEBUG: " << (ok ? "equipped " : "COULD NOT equip ") << equip << std::endl;
                    break;
                }
        }
    }
    if (player_ && debugGauntletPending_.exchange(false)) startHordeMode();   // endless waves to test on
    if (player_ && debugAwakenPending_.exchange(false)) { player_->awakenElement(Element::FIRE); aout << "DEBUG: fire awakened" << std::endl; }
    if (player_ && debugCinePending_.exchange(false)) {
        player_->debugCinematicRanks();
        // On the skill buttons, the first four the weapon in hand can use.
        int slot = 0;
        for (int pass = 0; pass < 2; pass++)   // a shield's first, when one is on the arm
            for (const auto& d : Cinematic::kSkills)
                if (!d.onAttack && canShow(d.id) && (pass == 0) == !strcmp(d.tree, "Shield")) {
                    if (d.rank == 4) player_->equipSpell(d.name);   // on an ultimate button
                    else if (slot < Character::kSkillSlots) player_->setSpellSlot(slot++, d.name);
                }
        aout << "DEBUG: cinematic skills learned, " << slot << " slotted" << std::endl;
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
    if (debugTownStartPending_.exchange(false)) player_->debugStartTown();
    if (debugTownFoundPending_.exchange(false)) player_->foundSettlement();
    if (debugTownKitPending_.exchange(false)) {
        DropResult parts{};
        parts.componentCount = 400;
        player_->addLoot(parts);
        for (int i = 0; i < 6 && player_->getRank() < MilitaryRank::COLONEL; i++) player_->promote();
        aout << "DEBUG: town kit - components " << player_->getComponentCount() << ", rank " << ManagementSystem::getRankName(player_->getRank()) << std::endl;
    }
    if (debugForgeKitPending_.exchange(false)) {
        // Test kit (debug builds): every metal and stone grade, gold, and
        // enough skill points to take every Smithing node to its cap. Rank
        // locks on metals are lifted for the rest of this session.
        for (int m = 0; m < (int) MetalType::NONE; m++) player_->addMetal((MetalType) m, 60);   // every bar, and coal
        for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; r++) player_->grantManaStone((ManaStoneRank) r, 25);
        DropResult gold{}; gold.gold = 20000; player_->addLoot(gold);
        int fill = 0;
        for (const auto& node : SkillTreeData::kSmithingTree)
            fill += std::max(0, SkillTreeData::capOf(node) - player_->getSkillLevel(node.name));
        player_->grantSkillPoints(fill);
        player_->grantFreeXp(5000.0f);
        forgeAnyMetal_ = true;
        debugPick_ = true;   // the town has a mine: let the test run dig without the pick's quest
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
            // Bring the town up to now first: a reloaded copy catches up as it loads, and with a test
            // run's fast clock the mine's output or a build would otherwise differ by the moments between.
            player_->updateTown();
            std::string sv = player_->saveData();
            size_t f = sv.find("|fog"), tr = sv.find("|track");
            {
                Character again;
                again.loadData(sv);
                const Town& a = player_->getTown();
                const Town& b = again.getTown();
                bool same = a.founded() == b.founded() && a.isBuilding(BuildingType::HOUSES) == b.isBuilding(BuildingType::HOUSES)
                            && a.population() == b.population();
                for (int j = 0; j < Town::JOB_COUNT; ++j) same = same && a.labour(j) == b.labour(j);
                for (int i = 0; i < Town::kBuildingCount; ++i) same = same && a.level((BuildingType) i) == b.level((BuildingType) i);
                for (int i = 0; i < Town::kMetalTiers; ++i)
                    same = same && player_->getMetalCount((MetalType) i) == again.getMetalCount((MetalType) i)
                                && player_->getOreCount((MetalType) i) == again.getOreCount((MetalType) i);
                for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; ++r)
                    same = same && player_->getManaStoneCount((ManaStoneRank) r) == again.getManaStoneCount((ManaStoneRank) r);
                auto weapon = player_->getEquippedItem(Slot::HAND_R), weaponAgain = again.getEquippedItem(Slot::HAND_R);
                if (weapon && weaponAgain)
                    same = same && weapon->getTemperTier() == weaponAgain->getTemperTier() && weapon->getTemperRank() == weaponAgain->getTemperRank()
                                && weapon->getTemperFails() == weaponAgain->getTemperFails() && weapon->getName() == weaponAgain->getName();
                aout << "DEBUG: town founded " << a.founded() << " hall " << a.level(BuildingType::HALL) << " houses " << a.level(BuildingType::HOUSES)
                     << " farm " << a.level(BuildingType::FARM) << " mine " << a.level(BuildingType::MINE_WORKS) << " smith " << a.level(BuildingType::BLACKSMITH)
                     << " people " << a.population() << "/" << a.populationLimit() << " jobs " << a.labour(Town::FARMERS) << "," << a.labour(Town::MINERS) << "," << a.labour(Town::BUILDERS)
                     << " food " << (int) a.food() << " coal " << player_->getMetalCount(MetalType::COAL)
                     << " iron ore " << player_->getOreCount(MetalType::IRON) << " near plot " << nearbyTownPlot();
                if (weapon) aout << " | weapon " << weapon->getName() << " tier " << weapon->getTemperTier() << " rank " << weapon->getTemperRank() << " fails " << weapon->getTemperFails();
                aout << " | save and reload " << (same ? "same" : "DIFFERENT") << std::endl;
                if (!same) {
                    // Name what came back different.
                    std::string diff;
                    if (a.founded() != b.founded()) diff += " founded";
                    if (a.population() != b.population()) diff += " people " + std::to_string(a.population()) + "/" + std::to_string(b.population());
                    for (int j = 0; j < Town::JOB_COUNT; ++j) if (a.labour(j) != b.labour(j)) diff += " job" + std::to_string(j);
                    for (int i = 0; i < Town::kBuildingCount; ++i) if (a.level((BuildingType) i) != b.level((BuildingType) i)) diff += " building" + std::to_string(i);
                    for (int i = 0; i < Town::kMetalTiers; ++i) {
                        if (player_->getMetalCount((MetalType) i) != again.getMetalCount((MetalType) i))
                            diff += " bars" + std::to_string(i) + " " + std::to_string(player_->getMetalCount((MetalType) i)) + "/" + std::to_string(again.getMetalCount((MetalType) i));
                        if (player_->getOreCount((MetalType) i) != again.getOreCount((MetalType) i)) diff += " ore" + std::to_string(i);
                    }
                    for (int r = 0; r <= (int) ManaStoneRank::LEGENDARY; ++r)
                        if (player_->getManaStoneCount((ManaStoneRank) r) != again.getManaStoneCount((ManaStoneRank) r))
                            diff += " stones" + std::to_string(r) + " " + std::to_string(player_->getManaStoneCount((ManaStoneRank) r)) + "/" + std::to_string(again.getManaStoneCount((ManaStoneRank) r));
                    if (weapon && weaponAgain && weapon->getName() != weaponAgain->getName()) diff += " weapon name";
                    aout << "DEBUG: save and reload differ in:" << diff << std::endl;
                }
            }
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
            // Mining: the skill, what's in the bag, each vein (x,z kind hits).
            std::string vl;
            const auto& vs = StoryData::veins(veinsZone_);
            for (int i = 0; i < (int) vs.size() && i < (int) veins_.size(); i++)
                vl += " " + std::to_string((int) vs[i].x) + "," + std::to_string((int) vs[i].z) + ":" + std::to_string((int) vs[i].kind) + ":" + std::to_string(veins_[i].hits);
            aout << "DEBUG: mining level " << player_->miningLevel() << " iron " << player_->getMetalCount(MetalType::IRON)
                 << " steel " << player_->getMetalCount(MetalType::STEEL) << " stones " << player_->getManaStoneCount(ManaStoneRank::COMMON)
                 << "/" << player_->getManaStoneCount(ManaStoneRank::UNCOMMON) << " near " << nearVein_.load() << " working " << mining_
                 << " veins" << vl << std::endl;
        }
        aout << "DEBUG: monsters " << (currentMonster_ ? 1 : 0) + (int) squadMonsters_.size() << " enemy at " << enemyPos_.x << "," << enemyPos_.z << " submap " << inSubMap_ << std::endl;
    }
    // (A debug zone goes first: its arrival would overwrite the spot.)
    if (player_ && !creatorMode_ && debugZonePending_.load() < 0 && debugTeleportPending_.exchange(false)) {
        playerPos_.x = debugTeleportX_.load();
        playerPos_.z = debugTeleportZ_.load();
        playerVelocity_ = {0, 0, 0};
        playerGroundedYInitialized_ = false;
    }
    syncWorld();
    step(deltaTime);
    // What the step wants shown.
    for (const FxEvent& e : takeFx()) {
        switch (e.kind) {
            case FxEvent::SLASH_HIT:
                spellFx_.slashHit(e.pos, e.dir, swipeColor(), e.heavy);
                if (gCineOn.load() && cineClip(playerAnim_.oneShot)) {
                    // One freeze per blow, however many it cuts through; a heavier weapon bites longer.
                    static const float kFreeze[3] = {0.045f, 0.065f, 0.085f};
                    if (hitStopCooldown_ <= 0.0f) { hitStop_ = e.heavy ? 0.11f : kFreeze[weaponWeight(playerAnim_.oneShot)]; hitStopCooldown_ = 0.2f; }
                    camShake_ = std::max(camShake_, e.heavy ? 0.75f : 0.45f);
                    camPunch_ = std::max(camPunch_, e.heavy ? 1.0f : 0.55f);
                    spellFx_.slashCrescent(e.pos, e.dir, swipeColor(), e.heavy);
                }
                break;
            case FxEvent::CAST_GLOW: spellFx_.castGlow(e.element, e.tier, e.pos, e.dir, e.dt); break;
            case FxEvent::DARK: spellFx_.dark(e.pos, e.heavy, e.dt); break;
            case FxEvent::CAST_CIRCLE: spellFx_.castCircle(e.element, e.tier, e.pos, e.dir, e.dt); break;
            case FxEvent::CAST_BURST:
                spellFx_.castBurst(e.element, e.tier, e.pos, e.dir, groundHeight(e.pos.x, e.pos.z));
                if (gCineOn.load()) {   // the bigger the spell, the harder the camera feels it leave
                    float k = std::clamp(e.tier / (float) SpellTier::ULTIMATE, 0.0f, 1.0f);
                    camShake_ = std::max(camShake_, 0.22f + 0.7f * k);
                    camPunch_ = std::max(camPunch_, 0.25f + 0.75f * k);
                }
                break;
            case FxEvent::SPELL_IMPACT: spellFx_.impact(e.element, e.tier, e.pos); break;
            case FxEvent::SPELL_TRAIL: {
                // The ground under it (funnels and walls run along it) and where it was cast from (the whip's
                // hand end; a storm's trails have none).
                bool hasFrom = e.from.x != 0.0f || e.from.y != 0.0f || e.from.z != 0.0f;
                spellFx_.projectile(e.element, e.tier, e.pos, e.dir, e.dt, groundHeight(e.pos.x, e.pos.z), hasFrom ? &e.from : nullptr);
                break;
            }
            case FxEvent::ARROW: spellFx_.arrow(e.pos, e.dir); break;
            case FxEvent::CHAKRAM: spellFx_.chakram(e.pos, e.dir); break;
            case FxEvent::DUST: spellFx_.puff(e.pos, e.dir, false); break;
            case FxEvent::ASH: spellFx_.puff(e.pos, e.dir, true); break;
            case FxEvent::SLAM: spellFx_.groundSlam(e.pos, e.dt); break;
            case FxEvent::SKID: spellFx_.skidDust(e.pos, e.dir); break;
            case FxEvent::DASH: spellFx_.dashTrail(e.pos, e.dir, swipeColor()); break;
            case FxEvent::LOOT_GOLD: case FxEvent::LOOT_STONE:
                activeLootParticles_.push_back({e.pos, e.dir, 2.6f, e.kind == FxEvent::LOOT_GOLD, 500.0f + (float) (rand() % 400)}); break;
        }
    }
    drawWardShield(deltaTime);
    if (cineKill_ > 0) {
        // The last of them falls in slow motion; a heavy blow's kill gets a shorter beat.
        bool left = currentMonster_ && !isMonsterDying_;
        { std::lock_guard<std::mutex> lock(squadMutex_);
          for (const auto& m : squadMonsters_) if (m.monster && !m.monster->isDead()) { left = true; break; } }
        if (gCineOn.load() && cineClip(playerAnim_.oneShot)) {
            if (!left) {
                slowMo_ = 0.7f; camPunch_ = 1.0f;
                // Now and then the camera swings in for the finishing blow: a heavy
                // blow's kill, the first fight's, and every third after.
                if (cineKill_ == 2 || killCount_++ % 3 == 0) { killCam_ = 1.15f; slowMo_ = 0.9f; }
            }
            else if (cineKill_ == 2) slowMo_ = std::max(slowMo_, 0.25f);
        }
        cineKill_ = 0;
    }
    refreshNav(deltaTime);
    updateRenderArea();


    if (float fb = smoothStep(fpBlend_); fabsf(fb - fpLens_) > 0.001f) { fpLens_ = fb; shaderNeedsNewProjectionMatrix_ = true; }
    if (bool close = thirdPerson(); close != lensClose_) { lensClose_ = close; shaderNeedsNewProjectionMatrix_ = true; }
    if (bool town = townViewOn(); town != lensTown_) { lensTown_ = town; shaderNeedsNewProjectionMatrix_ = true; }
    if (lensTown_ && fabsf(townZoom_ - lensTownZoom_) > 0.01f) shaderNeedsNewProjectionMatrix_ = true;
    if (shaderNeedsNewProjectionMatrix_) {
        // First person: a wider lens, and the near plane in close so the arms and weapon aren't cut away.
        // The close third-person view: 0.2 m (0.5 sliced open anyone the camera came near - pulled in
        // against a wall, or a foe stepping up to it - and the cut showed as a hole in the model).
        float fb = std::max(0.0f, fpLens_);
        float nearPlane = lensClose_ ? 0.2f - 0.14f * fb : 0.5f - 0.44f * fb;
        TurnBlur::nearPlane = nearPlane;
        // The town view looks down from up to 90 m: its far plane reaches past the edge of the town.
        if (lensTown_) {   // flat, Caesar III style: townZoom_ metres to the top edge, the eye kTownEyeDist off
            camera_->setOrthographic(townZoom_ * float(width_) / height_, townZoom_, 20.0f, kTownEyeDist + 260.0f);
            lensTownZoom_ = townZoom_;
        } else
            camera_->setPerspective((45.0f + 12.0f * fb) * (3.14159f / 180.0f), float(width_) / height_, nearPlane, 100.0f);
        shaderNeedsNewProjectionMatrix_ = false;
    }


    Vector3 playerGroundedPos = playerGroundedPos_;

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
    const bool third = thirdPerson();
    {
        // The lean comes in and goes out over ~0.4 s, and the point it leans toward glides from one enemy to the
        // next: it was all or nothing, so the camera lurched as a swing took up a target or the target changed
        // (15 Dec: "camera glitches when animations are being played").
        bool lean = state_ == GameState::COMBAT && currentMonster_ && !third &&
                    toEnemyX * toEnemyX + toEnemyZ * toEnemyZ <= kCombatFramingRange * kCombatFramingRange;
        float cdt = std::min(wallDt, 0.05f);
        camLeanW_ += ((lean ? 1.0f : 0.0f) - camLeanW_) * std::min(1.0f, cdt * 5.0f);
        if (lean) {
            if (camLeanW_ < 0.02f) camLeanAt_ = {toEnemyX, 0.0f, toEnemyZ};   // from nothing: start where it is
            float g = std::min(1.0f, cdt * 4.0f);
            camLeanAt_.x += (toEnemyX - camLeanAt_.x) * g;
            camLeanAt_.z += (toEnemyZ - camLeanAt_.z) * g;
        }
        camFocus.x += camLeanAt_.x * kCombatFramingLean * camLeanW_;
        camFocus.z += camLeanAt_.z * kCombatFramingLean * camLeanW_;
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
        // Drags on the open screen (handleInput) turn and tilt the close view.
        float odx = orbitDX_.exchange(0.0f), ody = orbitDY_.exchange(0.0f);
        // Switching to the close view, it starts behind the character (forward is (sin yaw, cos yaw)).
        if (third && viewBlend_ <= 0.0f && !creatorMode_)
            camYawRad_ = remainderf(playerYawDeg_ * (3.14159265f / 180.0f) + 3.14159265f, 6.2831853f);
        if (third && (odx != 0.0f || ody != 0.0f)) {
            // The world follows the finger: a drag right turns the view right, a drag down looks up.
            constexpr float kOrbitPerPixel = 0.004f;
            camYawRad_ = remainderf(camYawRad_ - odx * kOrbitPerPixel, 6.2831853f);
            camPitch_ = std::clamp(camPitch_ - ody * kOrbitPerPixel * 0.7f, 0.05f, 0.95f);
            if (firstPersonPicked()) fpPitch_ = std::clamp(fpPitch_ - ody * kOrbitPerPixel * 0.7f, -0.7f, 1.45f);
            orbitHold_ = lockedOn() ? 0.35f : 1.5f;   // the lock-on waits before it swings back (locked on by choice, hardly)
        }
        orbitHold_ = std::max(0.0f, orbitHold_ - deltaTime);
        float want = camYawRad_;
        bool engaged = state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !inSubMap_;
        float ex = playerGroundedPos.x - enemyPos_.x, ez = playerGroundedPos.z - enemyPos_.z;
        if (third && orbitHold_ > 0.0f) want = camYawRad_;
        else if (engaged && ex * ex + ez * ez <= kLockOnRange * kLockOnRange && ex * ex + ez * ez > 1.0f) want = atan2f(ex, ez);
        else if (state_ != GameState::COMBAT && !third) want = 0.0f;
        float diff = remainderf(want - camYawRad_, 6.2831853f);
        // The turn's speed eases in and out (it jumped to full the moment a target was taken up or changed);
        // a drag turns the view directly, as before.
        float yawDt = std::min(wallDt, 0.05f);
        float wantVel = diff * (lockedOn() ? kLockCameraTurnRate : kCameraTurnRate);
        if (third && orbitHold_ > 0.0f) camYawVel_ = 0.0f;
        else camYawVel_ += (wantVel - camYawVel_) * std::min(1.0f, yawDt * 6.0f);
        if (deltaTime <= 0.0f) camYawVel_ = 0.0f;   // the world held (a menu, the story): no drift
        float stepYaw = camYawVel_ * std::min(deltaTime, 0.05f);
        if (fabsf(stepYaw) > fabsf(diff)) stepYaw = diff;   // never past it
        camYawRad_ = remainderf(camYawRad_ + stepYaw, 6.2831853f);
    }
    if (float yaw = debugCamYaw_.exchange(-1000.0f); yaw > -999.0f) {
        camYawRad_ = remainderf(yaw * 3.14159265f / 180.0f, 6.2831853f);
        orbitHold_ = 30.0f;   // the lock-on leaves it be while it's looked at
    }
    if (float spin = debugSpin_.load(); spin != 0.0f && third) {
        camYawRad_ = remainderf(camYawRad_ + spin * 3.14159265f / 180.0f * std::min(wallDt, 0.1f), 6.2831853f);
        orbitHold_ = 1.5f;
    }
    float cy = cosf(camYawRad_), sy = sinf(camYawRad_);
    Vector3 camEye = {cameraFocus_.x + kCameraFollowOffset.x * cy + kCameraFollowOffset.z * sy,
                       cameraFocus_.y + kCameraFollowOffset.y,
                       cameraFocus_.z - kCameraFollowOffset.x * sy + kCameraFollowOffset.z * cy};
    if (float z = debugCamZoom_.load(); z < 0.999f && !creatorMode_ && !third) {
        // Debug close-up: the eye drawn in toward a point at chest height.
        Vector3 at = {cameraFocus_.x, cameraFocus_.y + 1.2f, cameraFocus_.z};
        camEye = {at.x + (camEye.x - at.x) * z, at.y + (camEye.y - at.y) * z, at.z + (camEye.z - at.z) * z};
        camera_->setTarget(at);
    }
    // Never inside a hill behind the player (the mountains at the edges).
    camEye.y = std::max(camEye.y, groundHeight(camEye.x, camEye.z) + 2.0f);
    // Close third person (docs/CAMERA.md): over the right shoulder, a few metres
    // back, orbiting with the player's drags; eased in and out of the top-down view.
    viewBlend_ = third ? std::min(1.0f, viewBlend_ + deltaTime * 2.5f) : std::max(0.0f, viewBlend_ - deltaTime * 2.5f);
    if (viewBlend_ <= 0.0f || creatorMode_) { camThrough_ = false; props_.cutAway(false, {}, {}, wallDt); }
    if (viewBlend_ > 0.0f && !creatorMode_) {
        constexpr float kShoulderDistance = 4.2f, kShoulderHeight = 1.55f, kShoulderSide = 0.85f;
        float b = smoothStep(viewBlend_);
        Vector3 right = {cy, 0.0f, -sy};
        // Over the right shoulder - unless that shoulder is against a wall (the pivot inside a
        // yurt or a house): then the side offset shrinks until the pivot is in the open.
        float side = kShoulderSide;
        for (; side > 0.0f; side -= 0.2125f) {
            Vector3 p = {cameraFocus_.x + right.x * side, cameraFocus_.y + kShoulderHeight, cameraFocus_.z + right.z * side}, q = p;
            solidsCollide(q, 0.2f, p.y);
            if (fabsf(q.x - p.x) + fabsf(q.z - p.z) <= 0.01f) break;
        }
        side = std::max(0.0f, side);
        Vector3 at = {cameraFocus_.x + right.x * side, cameraFocus_.y + kShoulderHeight, cameraFocus_.z + right.z * side};
        float cp = cosf(camPitch_), sp = sinf(camPitch_);
        Vector3 back = {sy * cp, sp, cy * cp};
        // Pulled in front of walls and trunks between the shoulder and the eye.
        float reach = kShoulderDistance;   // to the first thing in the way
        float hard = kShoulderDistance;    // ...to the first that can't be cut away (the ground, the silo)
        for (float d = 0.25f; d <= kShoulderDistance; d += 0.25f) {
            Vector3 p = {at.x + back.x * d, at.y + back.y * d, at.z + back.z * d}, q = p;
            float stop = std::max(0.5f, d - 0.3f);
            if (indoors()) siloCollide(q, 0.3f);
            // (the ground itself: a ravine wall or a hillside between the shoulder and the eye - the den)
            if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.01f || (!indoors() && p.y < groundHeight(p.x, p.z) + 0.35f)) {
                hard = stop; reach = std::min(reach, stop); break;
            }
            q = p;
            solidsCollide(q, 0.25f, p.y);
            if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.01f) reach = std::min(reach, stop);
        }
        // Backed against a building there is no room behind the player, and pulling in put the camera in
        // their back (29 Nov). Under 1.8 m it stays back instead and what's in the way is cut down to a
        // low wall, until there's 2.6 m again (the gap stops it flickering at the edge).
        if (indoors() || !third || !debugCamCut_.load()) camThrough_ = false;
        else if (reach < 1.8f && hard > reach + 0.5f) camThrough_ = true;
        else if (reach > 2.6f || hard <= reach) camThrough_ = false;
        const float room = reach;
        if (camThrough_) reach = std::min(hard, 3.4f);
        // In fast (never through a wall), back out slowly (no pumping as things pass).
        camReach_ = reach < camReach_ ? reach : std::min(reach, camReach_ + deltaTime * 2.0f);
        reach = camReach_;
        Vector3 eye3 = {at.x + back.x * reach, at.y + back.y * reach, at.z + back.z * reach};
        eye3.y = std::max(eye3.y, groundHeight(eye3.x, eye3.z) + 0.5f);
        props_.cutAway(camThrough_, at, eye3, wallDt);
        if (debugCamLog_.load() && (camLogTimer_ -= wallDt) <= 0.0f) {
            camLogTimer_ = 0.5f;
            aout << "CAM: room " << room << " hard " << hard << " reach " << camReach_ << " through " << camThrough_
                 << " cut " << props_.cutCount() << " yaw " << camYawRad_ * 57.29578f << " at " << playerPos_.x << "," << playerPos_.z << std::endl;
        }
        camEye = {camEye.x + (eye3.x - camEye.x) * b, camEye.y + (eye3.y - camEye.y) * b, camEye.z + (eye3.z - camEye.z) * b};
        Vector3 tgt = {cameraFocus_.x + (at.x - cameraFocus_.x) * b, cameraFocus_.y + (at.y - cameraFocus_.y) * b,
                       cameraFocus_.z + (at.z - cameraFocus_.z) * b};
        camera_->setTarget(tgt);
    }
    {
        // First person (docs/CAMERA.md): the eye in the head looking where the camera faces, the head's
        // bob and sway in the clips left out (fpHead_ is eased). Big moves step back out to the close view.
        bool fpWant = firstPersonPicked() && !fpBigMove();
        fpBlend_ = fpWant ? std::min(1.0f, fpBlend_ + realDt * 3.0f) : std::max(0.0f, fpBlend_ - realDt * 3.0f);
        if (!firstPersonPicked()) fpBlend_ = 0.0f;
        if (fpBlend_ > 0.0f) killCam_ = 0.0f;   // no kill close-up from the head
        if (fpBlend_ > 0.5f && lastStick_ < kStickDeadzone && currentMove_ < 0 && !playerDying_) {
            // Standing still, the body turns to where you look (so a swing goes where you're facing).
            float lookYaw = camYawRad_ * (180.0f / 3.14159265f) + 180.0f;
            float d = remainderf(lookYaw - playerYawDeg_, 360.0f);
            playerYawDeg_ = remainderf(playerYawDeg_ + d * std::min(1.0f, 6.0f * deltaTime), 360.0f);
        }
        if (fpBlend_ > 0.0f && !creatorMode_) {
            float b = smoothStep(fpBlend_);
            float cp = cosf(fpPitch_), sp = sinf(fpPitch_);
            Vector3 look = {-sy * cp, -sp, -cy * cp};
            // A little ahead of the head joint (the skull's middle), level with the eyes; looking down, further
            // out over the chest (the neck bends), so the body below comes into view.
            float ahead = 0.12f + 0.18f * std::max(0.0f, fpPitch_ - 0.5f);
            Vector3 eye = {playerGroundedPos.x + fpHead_.x - sy * ahead, playerGroundedPos.y + fpHead_.y + 0.06f - 0.06f * std::max(0.0f, fpPitch_ - 0.5f),
                           playerGroundedPos.z + fpHead_.z - cy * ahead};
            Vector3 at = {eye.x + look.x * 8.0f, eye.y + look.y * 8.0f, eye.z + look.z * 8.0f};
            Vector3 tgt = camera_->getTarget();
            camEye = {camEye.x + (eye.x - camEye.x) * b, camEye.y + (eye.y - camEye.y) * b, camEye.z + (eye.z - camEye.z) * b};
            camera_->setTarget({tgt.x + (at.x - tgt.x) * b, tgt.y + (at.y - tgt.y) * b, tgt.z + (at.z - tgt.z) * b});
        }
    }
    {
        // The close views' bob (Renderer.h, camBob_): very slight, up and down and side to side.
        float speed = hypotf(playerVelocity_.x, playerVelocity_.z);
        bool going = cameraBob_.load() && !creatorMode_ && !worldPaused_.load() && !playerDying_ && cineBars_.load() < 0.5f &&
                     show_.kind == Showpiece::NONE && (playerAnim_.oneShot.empty() || playerAnim_.layered);
        float want = going ? std::clamp((speed - 0.3f) / 2.5f, 0.0f, 1.0f) : 0.0f;
        bobOn_ += (want - bobOn_) * std::min(1.0f, realDt * 5.0f);
        float fp = smoothStep(fpBlend_), most = 0.02f + (0.012f - 0.02f) * fp;
        float side = std::clamp((headBob_.x * cy - headBob_.z * sy) * 0.25f, -most * 0.5f, most * 0.5f);
        Vector3 to = {cy * side * bobOn_, std::clamp(headBob_.y * 0.35f, -most, most) * bobOn_, -sy * side * bobOn_};
        float k = std::min(1.0f, realDt * 14.0f);
        camBob_ = {camBob_.x + (to.x - camBob_.x) * k, camBob_.y + (to.y - camBob_.y) * k, camBob_.z + (to.z - camBob_.z) * k};
        bobPeak_ = std::max(bobPeak_, fabsf(camBob_.y));
        float b = smoothStep(viewBlend_);
        if (b > 0.0f && !creatorMode_) {
            Vector3 tgt = camera_->getTarget();
            camEye = {camEye.x + camBob_.x * b, camEye.y + camBob_.y * b, camEye.z + camBob_.z * b};
            camera_->setTarget({tgt.x + camBob_.x * b * 0.7f, tgt.y + camBob_.y * b * 0.7f, tgt.z + camBob_.z * b * 0.7f});
        }
        if (debugCamLog_.load() && (bobLogTimer_ -= wallDt) <= 0.0f) {
            bobLogTimer_ = 1.0f;
            aout << "BOB: up to " << bobPeak_ * 100.0f << " cm in the last second, on " << bobOn_ << ", speed " << speed << ", first person " << fp << std::endl;
            bobPeak_ = 0.0f;
        }
    }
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
    if (!creatorMode_) cineCamera(worldPaused_.load() ? 0.0f : wallDt, camEye);
    camShake_ = std::max(0.0f, camShake_ - wallDt * 3.0f);
    camPunch_ = std::max(0.0f, camPunch_ - wallDt * 3.5f);
    if (killCam_ > 0.0f && !creatorMode_) {
        // The finishing blow's close-up: in beside the player's shoulder, 40 degrees
        // round and half the distance, easing in and back out.
        killCam_ = std::max(0.0f, killCam_ - wallDt);
        float u = 1.15f - killCam_, s = std::min({1.0f, u / 0.18f, killCam_ / 0.3f});
        s = s * s * (3.0f - 2.0f * s);
        Vector3 tgt = camera_->getTarget();
        float ox = camEye.x - tgt.x, oz = camEye.z - tgt.z;
        const float c = cosf(0.7f), sn = sinf(0.7f);
        Vector3 close = {tgt.x + (ox * c - oz * sn) * 0.5f, tgt.y + (camEye.y - tgt.y) * 0.45f + 0.15f, tgt.z + (ox * sn + oz * c) * 0.5f};
        camEye = {camEye.x + (close.x - camEye.x) * s, camEye.y + (close.y - camEye.y) * s, camEye.z + (close.z - camEye.z) * s};
    }
    // An ultimate's storm (docs/ULTIMATES.md): the camera draws back and up, the way it's already looking,
    // to take all of it in. (Not indoors: it would be behind a wall.)
    stormView_ += ((storm_.on && !indoors() ? 1.0f : 0.0f) - stormView_) * std::min(1.0f, wallDt * 4.5f);
    if (stormView_ > 0.01f && !creatorMode_) {
        Vector3 tgt = camera_->getTarget();
        float dx = tgt.x - camEye.x, dz = tgt.z - camEye.z, d = std::max(0.01f, sqrtf(dx * dx + dz * dz));
        Vector3 c = storm_.on ? storm_.at : playerPos_;
        Vector3 mid = {(playerPos_.x + c.x) * 0.5f, groundHeight(c.x, c.z) + 1.6f, (playerPos_.z + c.z) * 0.5f};
        Vector3 eye = {mid.x - dx / d * 13.5f, mid.y + 7.5f, mid.z - dz / d * 13.5f};
        eye.y = std::max(eye.y, groundHeight(eye.x, eye.z) + 2.0f);
        if (camEye.y - mid.y < 11.0f) {   // (the top-down view is already further out)
            float s = smoothStep(stormView_);
            camEye = {camEye.x + (eye.x - camEye.x) * s, camEye.y + (eye.y - camEye.y) * s, camEye.z + (eye.z - camEye.z) * s};
            camera_->setTarget({tgt.x + (mid.x - tgt.x) * s, tgt.y + (mid.y - tgt.y) * s, tgt.z + (mid.z - tgt.z) * s});
        }
    }
    if (cutInShot_ > 0.0f && !creatorMode_) {
        // The cut-in (D): in close on the player, easing in fast and back out as the move breaks;
        // the weapon burns.
        cutInShot_ = std::max(0.0f, cutInShot_ - wallDt);
        float u = 1.25f - cutInShot_, s = std::min({1.0f, u / 0.12f, cutInShot_ / 0.3f});
        s = s * s * (3.0f - 2.0f * s);
        float yr = playerYawDeg_ * (3.14159265f / 180.0f);
        float fx_ = sinf(yr), fz = cosf(yr), rx = -fz, rz = fx_;   // forward, right
        Vector3 p = playerGroundedPos_;
        // From the side and a little ahead (the foes in front would block a shot from the front), low,
        // the player and whoever stands before them both in profile.
        auto shotFrom = [&](float side) { return Vector3{p.x + rx * 3.1f * side + fx_ * 1.0f, p.y + 1.45f, p.z + rz * 3.1f * side + fz * 1.0f}; };
        const Vector3 chest = {p.x, p.y + 1.45f, p.z};
        Vector3 eye = shotFrom(cutSide_);
        float open = clearTo(chest, eye);
        if (u < 0.1f && open < 0.9f)   // something's in the way as it begins (a tent, a wall): the other side, if that's clearer
            if (float other = clearTo(chest, shotFrom(-cutSide_)); other > open + 0.1f) { cutSide_ = -cutSide_; eye = shotFrom(cutSide_); open = other; }
        eye = {chest.x + (eye.x - chest.x) * open, eye.y, chest.z + (eye.z - chest.z) * open};   // and in front of whatever is
        Vector3 at = {p.x + fx_ * 0.5f, p.y + 1.15f, p.z + fz * 0.5f};   // a little low, so the head sits high in the frame
        Vector3 tgt = camera_->getTarget();
        camEye = {camEye.x + (eye.x - camEye.x) * s, camEye.y + (eye.y - camEye.y) * s, camEye.z + (eye.z - camEye.z) * s};
        camera_->setTarget({tgt.x + (at.x - tgt.x) * s, tgt.y + (at.y - tgt.y) * s, tgt.z + (at.z - tgt.z) * s});
        if (bladeValid_ && cutIn_ > 0.0f) {
            spellFx_.castGlow(Element::LIGHT, 2, bladeNow_.tip, p, wallDt);
            spellFx_.castGlow(Element::LIGHT, 2, bladeNow_.base, p, wallDt);
        }
    }
    if (townViewOn()) {
        // The town view (Caesar III): a flat view down the diagonal, 30 degrees down, from far
        // off; panned and zoomed by touch (townTouch), turned a quarter at a time (ROTATE).
        // It starts over the Hall with the whole town in view.
        if (!townFocusSet_) {
            townFocus_ = {Town::kCentreX, 0.0f, Town::kCentreZ};
            townFocusSet_ = true;
            townTurns_.store(0);
        }
        if (int turns = townTurns_.exchange(0)) townYawTo_ += 90.0f * (float) turns;
        townYaw_ += (townYawTo_ - townYaw_) * std::min(1.0f, wallDt * 9.0f);
        if (fabsf(townYawTo_ - townYaw_) < 0.05f) townYaw_ = townYawTo_;
        Vector3 f = {townFocus_.x, groundHeight(townFocus_.x, townFocus_.z), townFocus_.z};
        TownAxes ax = townAxes();
        camEye = {f.x - ax.fwd.x * kTownEyeDist, f.y - ax.fwd.y * kTownEyeDist, f.z - ax.fwd.z * kTownEyeDist};
        camera_->setTarget(f);
        cameraFocus_ = f;
    } else {
        townFocusSet_ = false;
    }
    if (!creatorMode_ && !townViewOn() && (camShake_ > 0.0f || camPunch_ > 0.0f)) {
        // Jolt: a quick shake (strength squared, so it dies away cleanly) and a
        // punch in toward the player that eases back out.
        static float clock = 0.0f;
        clock += wallDt;
        Vector3 tgt = camera_->getTarget();
        const float felt = settingShake_.load();
        float punch = felt * camPunch_ * camPunch_ * 0.09f * (1.0f - 0.95f * smoothStep(fpBlend_));
        camEye = {camEye.x + (tgt.x - camEye.x) * punch, camEye.y + (tgt.y - camEye.y) * punch, camEye.z + (tgt.z - camEye.z) * punch};
        float a = felt * camShake_ * camShake_ * 0.14f;
        Vector3 jolt = {a * sinf(clock * 71.0f), a * sinf(clock * 59.0f + 1.3f), a * sinf(clock * 83.0f + 2.1f)};
        camEye = {camEye.x + jolt.x, camEye.y + jolt.y, camEye.z + jolt.z};
        camera_->setTarget({tgt.x + jolt.x * 0.6f, tgt.y + jolt.y * 0.6f, tgt.z + jolt.z * 0.6f});
    }
    camera_->setPosition(camEye);
    lastCamEye_ = camEye;
    {
        // Where the eye really looks: the close views look past the focus (from the head, the focus is at your
        // feet - every foe in front then counted as edge-on, and glowed all over).
        Vector3 at = creatorMode_ ? cameraFocus_ : camera_->getTarget();
        Vector3 f = {at.x - camEye.x, at.y - camEye.y, at.z - camEye.z};
        float len = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
        setRim(Rim::FRIEND);
        if (len > 1e-4f) gpuSkinner_.setViewDir({f.x / len, f.y / len, f.z / len});
        gpuSkinner_.setMaterialMaps(!(debugGfxOff_.load() & 2048));   // debug gfx 2048: no material maps (A/B)
        GpuSkinner::noCull = WheatField::noCull = (debugGfxOff_.load() & 1048576) != 0;   // (the scenery's bit too)
        GpuSkinner::debugNoNormal = (debugGfxOff_.load() & 131072) != 0;   // 131072: no normal maps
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
    if (indoors()) bg_color = {0.01f, 0.01f, 0.012f};   // nothing outside silo seven's (or a hall's) walls
    glClearColor(bg_color.x, bg_color.y, bg_color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Deferred from wherever currentZone_ last changed - see groundColorDirty_'s
    // declaration in Renderer.h for why this can't just run there directly.
    if (groundColorDirty_) {
        refreshGroundColor();
        groundColorDirty_ = false;
    }


    // Update Loot Particles
    for (auto& lp : activeLootParticles_) {
        lp.pos.x += lp.vel.x * deltaTime;
        lp.pos.y += lp.vel.y * deltaTime;
        lp.pos.z += lp.vel.z * deltaTime;
        lp.vel.y -= 9.8f * deltaTime; // Gravity
        float floorY = groundHeight(lp.pos.x, lp.pos.z);
        if (!lp.down) lp.turn += lp.spin * deltaTime;
        if (lp.pos.y < floorY) {   // a bounce or two, then it lies there
            lp.pos.y = floorY;
            lp.vel.x *= 0.5f; lp.vel.z *= 0.5f;
            if (lp.vel.y < -1.2f) { lp.vel.y *= -0.38f; spellFx_.glint(lp.pos, lp.isGold); }
            else { lp.vel = {0, 0, 0}; lp.down = true; }
        }
        lp.life -= deltaTime;
    }
    activeLootParticles_.erase(std::remove_if(activeLootParticles_.begin(), activeLootParticles_.end(), [](const LootParticle& lp){ return lp.life <= 0; }), activeLootParticles_.end());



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
        TurnBlur::track(settingTurnBlur_.load() && fpBlend_ > 0.99f && !creatorMode_ && !townViewOn() && !worldPaused_.load(),
                        viewProjection, wallDt, settingAutoRes_.load());
        // This frame's light (Lighting.h): the zone's look (silo seven's room
        // has its own), the camera, fog into the sky colour, the fires and
        // spells near the player.
        Lighting::gLook = indoors() ? Lighting::kSiloInside : Lighting::gWorldLook;
        {   // Crowd detail (Cameron, 29 Nov: "as the enemies flood in ... the player will be focused on
            // the first 2-3 metres around him"). Up to 3 figures near the player (them, a foe, a friend)
            // the scenery is drawn in full; by 8 its ranges are pulled in and the frame goes to the
            // fighters (29 Nov Horde, High: 54 -> 46 ms a frame at full crowd). Eased (in over ~1 s, back out over ~3 s) so nothing flickers as foes fall.
            crowdLast_ = crowdCount_;
            crowdCount_ = 0;
            float target = creatorMode_ || indoors() ? 0.0f : std::clamp((crowdLast_ - 3) / 5.0f, 0.0f, 1.0f);
            if (float forced = debugCrowd_.load(); forced >= 0.0f) target = std::min(forced, 1.0f);
            crowd_ += std::clamp(target - crowd_, -wallDt * 0.35f, wallDt * 1.0f);
            frameStats_.crowd += crowd_;
            // The fog comes in with it, so the scenery's nearer edge fades rather than ends.
            Lighting::gLook.fog[0] *= 1.0f - 0.35f * crowd_;
            Lighting::gLook.fog[1] *= 1.0f - 0.30f * crowd_;
        }
        if (townViewOn()) {
            // From above the eye hangs 220 m off the town: fog measured from the eye greyed the whole town
            // blue. It starts past the town instead, so only the land beyond fades.
            Lighting::gLook.fog[0] += kTownEyeDist + townZoom_;
            Lighting::gLook.fog[1] += kTownEyeDist + townZoom_ * 3.0f;
        }
        if (creatorMode_) {
            Lighting::gLook.sunDir[0] = creatorKey_.x; Lighting::gLook.sunDir[1] = creatorKey_.y; Lighting::gLook.sunDir[2] = creatorKey_.z;
        }
        // (the creator's: 0.12 let the neck shadow itself in steps under the chin; 0.25 keeps brows and nose)
        Lighting::gFrame.shadowOffset = creatorMode_ ? 0.25f : 1.0f;
        Lighting::gFrame.serial++;
        Lighting::invert(viewProjection, Lighting::gFrame.invViewProj);
        Lighting::gFrame.eye[0] = camEye.x; Lighting::gFrame.eye[1] = camEye.y; Lighting::gFrame.eye[2] = camEye.z;
        Lighting::gFrame.fogCol[0] = bg_color.x; Lighting::gFrame.fogCol[1] = bg_color.y; Lighting::gFrame.fogCol[2] = bg_color.z;
        Lighting::gFrame.fogScale = (creatorMode_ || indoors()) ? 0.0f : 1.0f;
        gatherLights(animClock(frameStart));
        {   // The zone's colour grade and the soft shadow edge, by the quality preset.
            int q = quality();
            const Lighting::Grade& g = creatorMode_ || indoors() ? Lighting::kGradeNeutral
                : worldZone_ == StoryData::kSiloLine ? Lighting::kGradeMidnight
                : worldZone_ == StoryData::kSteppe ? Lighting::kGradeSteppe : Lighting::kGradeNeutral;
            Lighting::setGrade(g, (debugGfxOff_.load() & 1024) || q == 0 ? 0.0f : 1.0f);
            Lighting::gFrame.softShadow = q >= 2 ? 1.0f : 0.0f;
        }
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
            if (!indoors() && !(debugGfxOff_.load() & 32768)) terrain_.draw(viewProjection);   // debug gfx 32768: no ground
            drawSiloInside(viewProjection);
            drawDungeonHall(viewProjection);
            if (!indoors() && !(debugGfxOff_.load() & 65536)) terrain_.drawWater(viewProjection, animClock(frameStart));   // 65536: no water
            drawFootShadows(viewProjection);
            drawTelegraphs(viewProjection);
            props_.hideFarm = (debugGfxOff_.load() & 64) != 0;
            terrain_.noCull = debugTerrainAll_.load();
            { static const float kFarmRange[4] = {32.0f, 42.0f, 75.0f, 90.0f}; props_.farmRange = kFarmRange[std::clamp(quality(), 0, 3)]; }
            Terrain::fineDetail = quality() >= 1 ? 1.0f : 0.0f;   // the ground's fine grain up close (not on Low)
            Terrain::fineRange = 18.0f - 11.0f * crowd_;               // 18 m; ~7 m (the fight's ring) in a crowd
            props_.rangeScale = 1.0f - 0.38f * crowd_;               // small props 42 -> 26 m, buildings 75 -> 46 m
            props_.noCutaway = townViewOn();
            props_.noCull = (debugGfxOff_.load() & 1048576) != 0;
            if (townViewOn())   // the town view: out to the screen's corners (its width, and the foreshortened depth)
                props_.rangeScale = std::max(1.0f, townZoom_ * float(width_) / height_ * 1.15f / 42.0f);
            { static const float kBias[4] = {0.0f, -0.35f, -0.6f, -0.6f}; props_.mipBias = kBias[std::clamp(quality(), 0, 3)]; }
            if (!indoors() && !(debugGfxOff_.load() & 262144)) props_.draw(viewProjection, cameraFocus_, camEye);   // debug gfx 262144: no scenery
            {   // Standing wheat: none on Low, a near ring on Medium, the field on High and Ultra.
                static const float kWheatRange[4] = {0.0f, 14.0f, 42.0f, 60.0f};
                float wr = kWheatRange[std::clamp(quality(), 0, 3)] * (1.0f - 0.55f * crowd_);   // (a crowd: less far)
                if (townViewOn() && wr > 0.0f) wr = std::max(wr, 60.0f);
                if (!indoors() && wheatReady_ && wr > 0.0f && !(debugGfxOff_.load() & 128))
                    wheat_.draw(viewProjection, cameraFocus_.x, cameraFocus_.z, animClock(frameStart), wr);
            }
            if (!indoors() && !(debugGfxOff_.load() & 256)) drawLamps(viewProjection, animClock(frameStart));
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
        setRim(fpBlend_ > 0.0f ? Rim::NONE : Rim::PLAYER);   // (from the head your own shoulders would glow across the screen)
        Vector3 playerRot = {0, playerYawDeg_, 0};
        Vector3 playerScale = {0.8f, 1.5f, 0.5f}; // only used by the no-rig fallback cubes below
        Vector3 playerRenderPos = playerGroundedPos; // computed above, also drives the camera follow

        // Status/hit tinting - hit-flash (white, brief) takes priority over
        // a standing status tint (bleed/burn) since it's the more urgent
        // signal; values above 1.0 blow the channel out toward white once
        // clamped at the framebuffer (see uTintColor in the fragment shader).
        Vector4 playerTint = {1.0f, 1.0f, 1.0f, 1.0f};
        if (cineBlend_ > 0.2f) {
            // A scene: you as you are. (The clock stands still in it, so the last blow's flash, or a bleed's red, stayed on.)
        } else if (playerHitTimer_ > 0.0f) {
            // (first person: hardly any - your own armour fills the screen, and went white with it; the red edges tell you)
            float flash = playerHitTimer_ / kHitFlashDuration * (1.0f - 0.9f * smoothStep(fpBlend_));
            playerTint = {1.0f + flash * 2.5f, 1.0f + flash * 2.5f, 1.0f + flash * 2.5f, 1.0f};
        } else if (player_ && player_->getEffects().hasEffect(EffectType::BURN)) {
            playerTint = {1.3f, 0.55f, 0.35f, 1.0f};
        } else if (player_ && player_->getEffects().hasEffect(EffectType::BLEED)) {
            playerTint = {1.3f, 0.4f, 0.4f, 1.0f};
        } else if (player_ && player_->getEffects().hasEffect(EffectType::POISON)) {
            playerTint = {0.8f, 1.2f, 0.7f, 1.0f};
        } else if (player_ && player_->slowed()) {
            playerTint = {0.8f, 0.95f, 1.25f, 1.0f};
        }

        ensurePlayerBody();   // a body type is loaded the first time it is worn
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
            // Layered (a light cut on the move): the legs' clip underneath, the swing in playerPose_.
            CharacterAnimState drawAnim = playerAnim_;
            if (drawAnim.layered && !drawAnim.oneShot.empty()) { drawAnim.oneShot.clear(); drawAnim.cine = false; }
            if (pSkel == playerSkeletalMale_.get() && playerCloak_.ready()) {
                // Cloth moves vertices after skinning, so this one is CPU-skinned.
                Model skinned = skinFor(*pSkel, drawAnim, &playerCloak_, &cloakFrame, &playerPose_);
                renderModel(skinned, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            } else {
                // A head preset replaces the body's own head (hidden by its cover bit).
                const HeadPreset* head = playerHeadPreset();
                // First person: the camera is in the head, so neither head is drawn.
                uint32_t hide = wornGearMask() | (head || fpHideHead() ? 1u << kHeadCoverBit : 0u);
                if (fpHideHead()) head = nullptr;
                prepareMuscle(*pSkel, look.muscle);   // swells the bones' matrices: the head and gear below reuse them
                muscleSkel_ = pSkel;
                drawSkinned(*pSkel, drawAnim, viewProjection, playerRenderPos, playerRot, drawScale, playerTint,
                            &skinJoints_, &skinJointMatrices_, hide, &recolor, &playerPose_);
                muscleSkel_ = nullptr;
                if (head) {
                    float modelMatrix[16], mvp[16];
                    Utility::buildModelMatrix(modelMatrix, playerRenderPos, playerRot, drawScale);
                    Utility::multiplyMatrices(mvp, viewProjection, modelMatrix);
                    GpuSkinner::Recolor headRecolor = playerRecolor(true);
                    gpuSkinner_.setGrain(1.0f);   // pores on the face in close-ups (not the body: its UVs span the figure)
                    // The bust's cut at the neck fades over its last 2.5 cm into the body's own neck.
                    auto hb = headBottom_.find(head->model.get());
                    if (hb == headBottom_.end()) {
                        float lo = 1e9f;
                        for (const auto& v : head->model->vertices()) lo = std::min(lo, v.position.y);
                        hb = headBottom_.emplace(head->model.get(), lo).first;
                    }
                    float bottom = hb->second;
                    gpuSkinner_.setFade(bottom, 0.025f);
                    glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
                    gpuSkinner_.draw(*head->model, gpuBones_, mvp, pSkel->normOrigin(), pSkel->normScale(), playerTint,
                                     0.0f, 0u, &headRecolor);
                    glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);
                    gpuSkinner_.setFade(0.0f, 0.0f);
                    gpuSkinner_.setGrain(0.0f);
                }
                drawPlayerGear(*pSkel, viewProjection, playerRenderPos, playerRot, drawScale, playerTint, cloakFrame);
            }
            Model weapon({}, std::vector<Index>{}, nullptr);
            bool bladeOut = false;
            if (const Model* shield = shieldModel(); shield && !story_.unarmed() && !creatorMode_) {
                // The shield on its centre grip in the left hand.
                Model held({}, std::vector<Index>{}, nullptr);
                if (buildHeldModel(*pSkel, skinJointMatrices_, *shield, held, nullptr, "LeftHand"))
                    renderModel(held, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            }
            if (katArmed() && sayaModel_) {
                // The scabbard: in the left hand through the iai draw and return, else on the hip.
                const std::string& now = playerAnim_.oneShot.empty() ? playerAnim_.clip : playerAnim_.oneShot;
                bool inHand = now == "kat_iai_ready" || now == "kat_iai_nukitsuke" || now == "kat_iai_noto";
                Model held({}, std::vector<Index>{}, nullptr);
                if (buildHeldModel(*pSkel, skinJointMatrices_, *sayaModel_, held, inHand ? &playerAnim_ : nullptr, inHand ? "LeftHand" : "KatSaya"))
                    renderModel(held, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            }
            if (chkArmed() && chkStyle() == 0 && chakramModel_ && ringsOut_ == 0 && !gsSheathed_) {
                // The Nihang's second ring, ready in the left hand.
                Model held({}, std::vector<Index>{}, nullptr);
                if (buildHeldModel(*pSkel, skinJointMatrices_, *chakramModel_, held, &playerAnim_, "LeftHand"))
                    renderModel(held, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            }
            if (const Model* lb = leftBladeModel(); lb && !story_.unarmed()) {
                // Twin blades: the second blade in the left hand (crossed on the back while put away).
                Model held({}, std::vector<Index>{}, nullptr);
                bool sheathed = gsSheathed_ && pSkel->socket("TbBackL");
                leftBladeOut_ = false;
                if (buildHeldModel(*pSkel, skinJointMatrices_, *lb, held, sheathed ? nullptr : &playerAnim_, sheathed ? "TbBackL" : "LeftHand",
                                   sheathed ? nullptr : playerBladeL_)) {
                    renderModel(held, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
                    leftBladeOut_ = !sheathed;
                }
            }
            if (carbineModel_ && !creatorMode_ && !bowArmed() && story_.hasFlag("has_carbine") && !story_.hasFlag("skarn_has_carbine"))
                drawCarbine(*pSkel, skinJointMatrices_, "BowBack", viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            if (bowArmed() && !gsSheathed_) drawBowString(*pSkel, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
            heldPlaced_.weapon = nullptr;
            deferHeld_ = true;
            bool weaponBuilt = !story_.unarmed() && buildWeaponModel(*pSkel, weapon);
            deferHeld_ = false;
            if (weaponBuilt) {
                if (heldPlaced_.weapon)
                    renderPlaced(*pSkel, heldPlaced_.m, *heldPlaced_.weapon, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
                else renderModel(weapon, viewProjection, playerRenderPos, playerRot, drawScale, playerTint);
                auto held = player_->getEquippedItem(Slot::HAND_R);
                bladeOut = held && held->getWeaponType() != WeaponType::RANGED;
            }
            // Swipe trail: the blade's last moments while a melee swing plays,
            // brighter and warmer the better the player knows the weapon.
            for (auto* trail : {&swipeTrail_, &swipeTrailL_}) {
                for (auto& sm : *trail) sm.age += frameDeltaTime_;
                trail->erase(std::remove_if(trail->begin(), trail->end(),
                             [](const SwipeSample& sm) { return sm.age > kSwipeTrailSeconds; }), trail->end());
            }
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
                    // (Sparks thrown off the tip every frame of the fast part were dropped 15 Dec 2026: the slash is one
                    // clean line now, SpellFx's swipe.)
                }
            }
            // Twin blades: the left blade leaves its own arc (docs/CINEMATIC.md).
            if (bladeOut && leftBladeOut_ && leftBladeModel() && currentMove_ >= 0 && !playerAnim_.oneShot.empty() && gsTrailOn()) {
                float mm[16];
                Utility::buildModelMatrix(mm, playerRenderPos, playerRot, drawScale);
                auto world = [&](const Vector3& p) {
                    return Vector3{mm[0] * p.x + mm[4] * p.y + mm[8] * p.z + mm[12],
                                   mm[1] * p.x + mm[5] * p.y + mm[9] * p.z + mm[13],
                                   mm[2] * p.x + mm[6] * p.y + mm[10] * p.z + mm[14]};
                };
                Vector3 b = world(playerBladeL_[0]), t = world(playerBladeL_[1]);
                float arc = 1.0f + player_->arcBonus();
                swipeTrailL_.push_back({b, {b.x + (t.x - b.x) * arc, b.y + (t.y - b.y) * arc, b.z + (t.z - b.z) * arc}, 0.0f});
            }
            for (const auto* trail : {&swipeTrail_, &swipeTrailL_}) {
                if (trail->size() < 2) continue;
                std::vector<Vector3> base, tip;
                for (const auto& sm : *trail) { base.push_back(sm.base); tip.push_back(sm.tip); }
                spellFx_.swipe(base, tip, swipeColor());
            }
            // The head, for first person's eye: eased, so the clips' bob doesn't shake the view.
            if (playerHeadJoint_ >= 0 && playerHeadJoint_ < (int) skinJoints_.size() && !creatorMode_) {
                Vector3 raw = skinJoints_[playerHeadJoint_];
                Vector3 o = pSkel->normOrigin();
                float s = pSkel->normScale() * bodyScale;
                float lx = (raw.x - o.x) * s * look.build, ly = (raw.y - o.y) * s * look.height, lz = (raw.z - o.z) * s * look.build;
                float c = cosf(cloakFrame.yawRad), sn = sinf(cloakFrame.yawRad);
                Vector3 off = {c * lx + sn * lz, ly, -sn * lx + c * lz};
                float k = fpHeadSeen_ ? std::min(1.0f, frameDeltaTime_ * 5.0f) : 1.0f;
                fpHead_ = {fpHead_.x + (off.x - fpHead_.x) * k, fpHead_.y + (off.y - fpHead_.y) * k, fpHead_.z + (off.z - fpHead_.z) * k};
                headBob_ = fpHeadSeen_ ? Vector3{off.x - fpHead_.x, off.y - fpHead_.y, off.z - fpHead_.z} : Vector3{0, 0, 0};
                fpHeadSeen_ = true;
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
                auto worldOf = [&](int joint) {
                    Vector3 j = skinJoints_[joint];
                    float x = (j.x - o.x) * s * look.build, y = (j.y - o.y) * s * look.height, z = (j.z - o.z) * s * look.build;
                    return Vector3{playerRenderPos.x + c * x + sn * z, playerRenderPos.y + y, playerRenderPos.z - sn * x + c * z};
                };
                if (playerRightHandJoint_ >= 0 && playerRightHandJoint_ < (int) skinJoints_.size()) rightHandAt_ = worldOf(playerRightHandJoint_);
                if (debugCamLog_.load() && isCastClip(playerAnim_.oneShot)) {   // where the feet really are (a far foot reads high on screen)
                    int lf = pSkel->jointIndex("LeftFoot"), rf = pSkel->jointIndex("RightFoot");
                    if (lf >= 0 && rf >= 0 && std::max(lf, rf) < (int) skinJoints_.size()) {
                        Vector3 a = worldOf(lf), b = worldOf(rf);
                        aout << "FEET: " << playerAnim_.oneShot << " t " << playerAnim_.oneShotTime << " layered " << playerAnim_.layered
                             << " left " << (a.y - groundHeight(a.x, a.z)) * 100.0f << " cm, right " << (b.y - groundHeight(b.x, b.z)) * 100.0f << " cm" << std::endl;
                    }
                }
                // The focus gauntlets' crystals and the caster's staff head glow with the mana held.
                bool focus = fstArmed() && fstStyle() == 2, casterStaff = stfArmed() && stfStyle() == 2 && !gsSheathed_;
                if ((focus || casterStaff) && player_->getMaxMana() > 0.0f) {
                    int pct = player_->getManaPercent();
                    int tier = pct > 80 ? 2 : pct > 40 ? 1 : 0;
                    Element el = Element::NONE;
                    std::string first = player_->firstSpell();
                    if (const Spell* sp = mageStaff() ? tapSpell() : first.empty() ? nullptr : player_->findSpellByName(first)) el = sp->element;
                    if (pct > 5 && focus) {
                        spellFx_.castGlow(el, tier, {offhandX_.load(), offhandY_.load(), offhandZ_.load()}, playerRenderPos, frameDeltaTime_);
                        if (playerRightHandJoint_ >= 0 && playerRightHandJoint_ < (int) skinJoints_.size()) {
                            Vector3 rr = skinJoints_[playerRightHandJoint_];
                            float rx = (rr.x - o.x) * s * look.build, ry = (rr.y - o.y) * s * look.height, rz = (rr.z - o.z) * s * look.build;
                            spellFx_.castGlow(el, tier, {playerRenderPos.x + c * rx + sn * rz, playerRenderPos.y + ry, playerRenderPos.z - sn * rx + c * rz},
                                              playerRenderPos, frameDeltaTime_);
                        }
                    }
                    if (pct > 5 && casterStaff && bladeValid_) spellFx_.castGlow(el, tier, bladeNow_.tip, playerRenderPos, frameDeltaTime_);
                }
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

        if (!creatorMode_) {
            drawPersistent_ = true;
            if (inHall_) { drawVeins(viewProjection); drawAshPiles(viewProjection); }   // underground: the hall's ore and loot only
            else { if (!(debugGfxOff_.load() & 524288)) { drawCamp(viewProjection); drawStory(viewProjection); } if (!(debugGfxOff_.load() & 16384)) drawRegalPieces(viewProjection); }   // debug gfx 524288: no camp or story figures, 16384: no beasts
            drawAshPiles(viewProjection);
            drawPersistent_ = false;
        }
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
            if (currentMonster_ && !cutInHides(enemyPos_) && !unseen(enemyBrain_)) {
                const SkeletalModel* eSkelDraw = currentEnemySkeletal();
                // Rigged enemies show hits and death with clips; only the
                // fallback meshes pulse and shrink.
                float pulse = (monsterHitTimer_ > 0 && !eSkelDraw) ? 1.2f : 1.0f;
                float deathShrink = (isMonsterDying_ && !eSkelDraw) ? monsterDeathTimer_ : 1.0f;

                Vector3 enemyBasePos = {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z), enemyPos_.z};
                Vector3 enemyRot = {0, enemyYawDeg_, 0};
                setRim(Rim::ENEMY);

                // Race recolor, boosted toward white while the hit-flash
                // timer is running - same priority order as playerTint.
                Vector4 enemyTint = roleTint(enemyRaceTint(currentMonsterRace_), *currentMonster_);
                if (enemyBrain_.opened) enemyTint = openTint(enemyTint);
                if (float lit = emergeLight(enemyBrain_); lit < 1.0f) enemyTint = {enemyTint.r * lit, enemyTint.g * lit, enemyTint.b * lit, enemyTint.a};
                if (monsterHitTimer_ > 0.0f) {
                    float flash = monsterHitTimer_ / kHitFlashDuration;
                    enemyTint = {enemyTint.r + flash * 2.5f, enemyTint.g + flash * 2.5f, enemyTint.b + flash * 2.5f, enemyTint.a};
                }

                const SkeletalModel* eSkel = currentEnemySkeletal();
                float s = (eSkel ? engagedKind().drawScale : 1.0f) * deathShrink * pulse;
                Vector3 enemyPulseScale = {s, s, s};
                if (eSkel) {
                    beginReaction(enemyBrain_.reel, enemyBasePos, enemyYawDeg_, reactHip(currentMonsterRace_, engagedKind()));
                    // The Proctor's fallen plates (forearms first, then a shoulder, the other, the breastplate).
                    GpuSkinner::Recolor plates;
                    const GpuSkinner::Recolor* enemyRecolor = nullptr;
                    if (proctorPlatesTex_ && eSkel == proctorSkeletalModel_.get() && isProctor(*currentMonster_)) {
                        const int fell = proctorStage_ >= 2 ? kProctorPlates : kProctorPlates - proctorPlates_;
                        if (fell > 0) {
                            plates.regionMap = plates.tattooMap = proctorPlatesTex_->getTextureID();
                            for (auto& col : plates.colors) col = {0, 0, 0, 0};   // (no skin/hair repaint: w = 0)
                            plates.plateGone = {fell >= 4 ? 1.0f : 0.0f, fell >= 2 ? 1.0f : 0.0f, fell >= 3 ? 1.0f : 0.0f, 1.0f};
                            enemyRecolor = &plates;
                        }
                    }
                    drawSkinned(*eSkel, enemyAnim_, viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint,
                                nullptr, &enemyJointMatrices_, 0u, enemyRecolor);
                    Model held({}, std::vector<Index>{}, nullptr);
                    if (currentMonster_->archer() && bowModel_ && eSkel->socket("LeftHand"))
                        drawHeld(*eSkel, enemyJointMatrices_, *bowModel_, nullptr, "LeftHand", viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint);
                    else if (engagedWeapon() && buildHeldModel(*eSkel, enemyJointMatrices_, *engagedWeapon(), held, &enemyAnim_))
                        renderModel(held, viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint);
                    if (currentMonster_->shielded()) drawEnemyShield(*eSkel, enemyAnim_, viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint);
                    if (currentMonster_->getName() == "Skarn Grey-Hide" && story_.hasFlag("skarn_has_carbine"))
                        drawCarbine(*eSkel, enemyJointMatrices_, "CarbineBack", viewProjection, enemyBasePos, enemyRot, enemyPulseScale, enemyTint);
                    endReaction();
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
            setRim(Rim::ENEMY);
            for (const auto& squadMember : squadMonsters_) {
                if (cutInHides(squadMember.pos) || unseen(squadMember.brain)) continue;   // in the cut-in's way, or still in the dark
                EnemyKind kind = kindFor(squadMember.race, MonsterClass::FOOT_SOLDIER);
                Vector4 squadTint = squadMember.monster ? roleTint(enemyRaceTint(squadMember.race), *squadMember.monster) : enemyRaceTint(squadMember.race);
                if (squadMember.brain.opened) squadTint = openTint(squadTint);
                if (float lit = emergeLight(squadMember.brain); lit < 1.0f) squadTint = {squadTint.r * lit, squadTint.g * lit, squadTint.b * lit, squadTint.a};
                if (squadMember.hitFlash > 0.0f) {
                    float flash = squadMember.hitFlash / kHitFlashDuration;
                    squadTint = {squadTint.r + flash * 2.5f, squadTint.g + flash * 2.5f, squadTint.b + flash * 2.5f, squadTint.a};
                }
                if (kind.skel) {
                    Vector3 rot = {0, squadMember.yawDeg, 0};
                    Vector3 scale = {kind.drawScale, kind.drawScale, kind.drawScale};
                    beginReaction(squadMember.brain.reel, squadMember.pos, squadMember.yawDeg, reactHip(squadMember.race, kind));
                    drawSkinned(*kind.skel, squadMember.anim, viewProjection, squadMember.pos, rot,
                                scale, squadTint, nullptr, &enemyJointMatrices_, 0u, nullptr, nullptr,
                                enemyLod(*kind.skel, squadMember.pos));
                    if (squadMember.monster && squadMember.monster->archer() && bowModel_ && kind.skel->socket("LeftHand"))
                        drawHeld(*kind.skel, enemyJointMatrices_, *bowModel_, nullptr, "LeftHand", viewProjection, squadMember.pos, rot, scale, squadTint);
                    else if (kind.weapon) drawHeld(*kind.skel, enemyJointMatrices_, *kind.weapon, &squadMember.anim, "RightHand",
                                              viewProjection, squadMember.pos, rot, scale, squadTint);
                    if (squadMember.monster && squadMember.monster->shielded())
                        drawEnemyShield(*kind.skel, squadMember.anim, viewProjection, squadMember.pos, rot, scale, squadTint);
                    endReaction();
                } else if (const Model* sMesh = orcModel_.get()) {
                    renderModel(*sMesh, viewProjection, squadMember.pos, {0, 0, 0}, {1.0f, 1.0f, 1.0f}, squadTint);
                }
            }

            drawCampGuards(viewProjection);   // the slavers round their fires (SlaverCamps.h)
            // Legendaries (Legendary.h): the held blade's glow, and Emberstep's burning ground.
            if (int lg = heldLegend(); lg && bladeValid_ && !creatorMode_)
                spellFx_.castGlow(Legend::def(lg).glow, 0, bladeNow_.tip, playerGroundedPos_, frameDeltaTime_);
            for (const auto& f : firePatches())
                spellFx_.castGlow(Element::FIRE, f.life > 1.0f ? 1 : 0, {f.pos.x, f.pos.y + 0.25f, f.pos.z}, f.pos, frameDeltaTime_);

            // Draw Sub-Map Entrance if active
            if (subMapActive_) {
                renderModel(models_[MODEL_SUBMAP], viewProjection, subMapPos_, {0,0,0}, {2.0f, 0.1f, 2.0f}); // Trapdoor look
            }
        }

        shadow_.setRecording(false);
        gpuSkinner_.setRecording(false);
        {
            // 4c. Allies (a territory battle), after the shadow recording: up to
            // seven more bodies in the shadow map cost more than they show.
            // Hired fighters in the player's
            // bodies, heads and the Vanguard's gear, soldiers with a longsword;
            // mages in plain clothes, a little violet.
            // (debug gfx bits for timing: 8 no ally weapons, 16 no ally gear or heads, 32 no allies)
            const int allyOff = debugGfxOff_.load();
            setRim(Rim::FRIEND);
            auto allyStart = std::chrono::steady_clock::now();
            // The three nearest the player in full dress; the rest in torso and
            // legs only (each piece is a draw, and seven fully dressed allies
            // cost ~10 ms on the test phone).
            float nearCut = 1e9f;
            {
                std::vector<float> d;
                for (const auto& a : allies_) d.push_back((a.pos.x - playerPos_.x) * (a.pos.x - playerPos_.x) + (a.pos.z - playerPos_.z) * (a.pos.z - playerPos_.z));
                if (d.size() > 3) { std::nth_element(d.begin(), d.begin() + 2, d.end()); nearCut = d[2]; }
            }
            for (const auto& a : allies_) {
                const bool fullDress = (a.pos.x - playerPos_.x) * (a.pos.x - playerPos_.x) + (a.pos.z - playerPos_.z) * (a.pos.z - playerPos_.z) <= nearCut;
                const SkeletalModel* skel = playerSkeletalFor(a.female);
                if (!skel || (allyOff & 32)) continue;
                Vector4 tint = a.mage ? Vector4{0.85f, 0.8f, 1.08f, 1.0f} : Vector4{1.0f, 1.0f, 1.0f, 1.0f};
                if (a.hitFlash > 0.0f) {
                    float f = a.hitFlash / kHitFlashDuration * 1.5f;
                    tint = {tint.r + f, tint.g + f * 0.4f, tint.b + f * 0.4f, tint.a};
                }
                const auto& heads = playerHeads_[a.female ? 1 : 0];
                const HeadPreset* head = heads.empty() ? nullptr : &heads[(size_t) a.look % heads.size()];
                if (head && !head->model) head = nullptr;
                const bool nearCam = figureNear(a.pos);   // close to the camera: the full pieces
                const std::string set = a.mage ? "under" : "vanguard";
                uint32_t hide = head ? 1u << kHeadCoverBit : 0u;
                const SkeletalModel* gear[8];
                int gearN = 0;
                for (const auto& g : playerGear_)
                    if (g.set == set && g.body == (a.female ? 1 : 0) && g.model && gearN < 7 &&
                        (fullDress || g.slot == Slot::TORSO || g.slot == Slot::LEG_L)) {
                        gear[gearN++] = g.lod && !nearCam ? g.lod.get() : g.model.get();
                        hide |= 1u << g.coverBit;
                    }
                if (head) gear[gearN++] = head->lod && !nearCam ? head->lod.get() : head->model.get();
                Vector3 rot = {0, a.yawDeg, 0};
                float bs = playerBodyScale();
                Vector3 scale = {bs, bs, bs};
                const SkeletalModel* lodBody = nearCam ? nullptr : a.female ? allyBodyFemale_.get() : allyBodyMale_.get();
                drawSkinned(*skel, a.anim, viewProjection, a.pos, rot, scale, tint, nullptr, &allyJointMatrices_, hide, nullptr, nullptr, lodBody);
                float modelMatrix[16], mvp[16];
                Utility::buildModelMatrix(modelMatrix, a.pos, rot, scale);
                Utility::multiplyMatrices(mvp, viewProjection, modelMatrix);
                for (int g = 0; g < gearN && !(allyOff & 16); ++g)
                    gpuSkinner_.draw(*gear[g], gpuBones_, mvp, skel->normOrigin(), skel->normScale(), tint, 0.0f, 0u, nullptr);
                if (!a.mage && !a.down() && longswordModel_ && !(allyOff & 8))
                    drawHeld(*skel, allyJointMatrices_, *longswordModel_, &a.anim, "RightHand", viewProjection, a.pos, rot, scale, tint);
            }
            frameStats_.allyMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - allyStart).count();
            if (!inHall_) { drawTownWorkers(viewProjection); drawTownsfolk(viewProjection); }

        }

        // 4. Draw Projectiles
        drawThrownWeapons(viewProjection);
        // Arrows are drawn by SpellFx below.
        // Spell effects: camera-facing, so they need the screen-plane axes.
        {
            Vector3 f = {cameraFocus_.x - camEye.x, cameraFocus_.y - camEye.y, cameraFocus_.z - camEye.z};
            float fl = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
            f = {f.x / fl, f.y / fl, f.z / fl};
            Vector3 right = {-f.z, 0.0f, f.x};   // forward x world up
            float rl = sqrtf(right.x * right.x + right.z * right.z);
            right = rl > 1e-5f ? Vector3{right.x / rl, 0.0f, right.z / rl} : Vector3{1, 0, 0};
            Vector3 up = {right.y * f.z - right.z * f.y, right.z * f.x - right.x * f.z, right.x * f.y - right.y * f.x};
            drawRiftTear(camEye);
            spellFx_.draw(viewProjection, right, up);
            drawThreatMarkers(viewProjection);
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
                float sx = (cx / cw * 0.5f + 0.5f) * width_ * surfaceToWindow();
                float sy = (1.0f - (cy / cw * 0.5f + 0.5f)) * height_ * surfaceToWindow();
                popups.insert(popups.end(), {sx, sy, dt.damage, 1.0f - std::max(0.0f, dt.timer), dt.onPlayer ? 1.0f : dt.crit ? 0.25f : 0.0f});   // (under a half: not the player's)
            }
            // A blow that can't be parried, winding up: a red "!" over the one swinging it, all through the wind-up (-9).
            for (const auto& t : threats_) {
                if (t.windup < 0.0f || !t.unparry) continue;
                const float* m = viewProjection;
                Vector3 at = {t.pos.x, t.pos.y + t.head, t.pos.z};
                float cx = m[0] * at.x + m[4] * at.y + m[8] * at.z + m[12];
                float cy = m[1] * at.x + m[5] * at.y + m[9] * at.z + m[13];
                float cw = m[3] * at.x + m[7] * at.y + m[11] * at.z + m[15];
                if (cw <= 0.01f) continue;
                popups.insert(popups.end(), {(cx / cw * 0.5f + 0.5f) * width_ * surfaceToWindow(), (1.0f - (cy / cw * 0.5f + 0.5f)) * height_ * surfaceToWindow(),
                                             -9.0f, 0.15f, 0.0f});
            }
            // The nameplate: the player's name and worn title over their head (TitleTree.h). Not in
            // first person, the creator, or with no name yet.
            std::string plate;
            if (player_ && !creatorMode_ && fpBlend_ < 0.5f && !player_->getName().empty()) {
                const float* m = viewProjection;
                Vector3 p = {playerGroundedPos.x, playerGroundedPos.y + 2.6f, playerGroundedPos.z};   // over the head, as the damage numbers sit
                float cx = m[0] * p.x + m[4] * p.y + m[8] * p.z + m[12];
                float cy = m[1] * p.x + m[5] * p.y + m[9] * p.z + m[13];
                float cw = m[3] * p.x + m[7] * p.y + m[11] * p.z + m[15];
                if (cw > 0.01f) {
                    float px = (cx / cw * 0.5f + 0.5f) * width_ * surfaceToWindow();
                    float py = (1.0f - (cy / cw * 0.5f + 0.5f)) * height_ * surfaceToWindow();
                    auto& tt = player_->titleTree();
                    std::string worn;
                    if (tt.worn >= 0 && tt.worn < (int) tt.circles.size())
                        worn = tt.title(tt.worn, [this](const std::string& n) { return player_->getSkillLevel(n); });
                    if (!worn.empty()) worn[0] = (char) toupper(worn[0]);
                    plate = std::to_string((int) px) + "|" + std::to_string((int) py) + "|" + player_->getName() + "|" + worn;
                }
            }
            std::string on;   // what's on you, for the phone: "Burning|seconds left|a second" and so on, by ";"
            if (player_) {
                const std::pair<EffectType, const char*> kinds[] = {{EffectType::BURN, "Burning"}, {EffectType::POISON, "Poisoned"}, {EffectType::BLEED, "Bleeding"}, {EffectType::SLOW, "Slowed"}};
                float left, dps;
                for (auto& k : kinds)
                    if (player_->getEffects().sum(k.first, left, dps))
                        on += (on.empty() ? "" : ";") + std::string(k.second) + "|" + std::to_string((int) std::ceil(left)) + "|" + std::to_string((int) std::lround(dps * player_->perks().dotMult()));
            }
            std::lock_guard<std::mutex> lock(popupMutex_);
            conditions_.swap(on);
            popupData_.swap(popups);
            nameplate_.swap(plate);
        }
        if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !unseen(enemyBrain_)) {
            drawLockOnRing(viewProjection, animClock(frameStart));
        }
        drawInteractHighlight(viewProjection, animClock(frameStart));

        // 6. What spills from the fallen: coins, and mana crystals
        for (const auto& lp : activeLootParticles_) {
            float s = kPlayerDrawScale / 1.8f * std::min(1.0f, lp.life * 2.5f);   // (gone small, not all at once)
            if (lp.isGold && coinModel_) renderModel(*coinModel_, viewProjection, {lp.pos.x, lp.pos.y + 0.02f, lp.pos.z}, {lp.down ? 0.0f : lp.turn, lp.turn, 0}, {s * 1.6f, s * 1.6f, s * 1.6f});
            else if (!lp.isGold && veinModels_[2]) renderModel(*veinModels_[2], viewProjection, lp.pos, {0, lp.turn, lp.down ? 70.0f : 0.0f}, {s * 0.16f, s * 0.16f, s * 0.16f}, {0.75f, 1.05f, 1.5f, 1.0f});
        }

        // 7. Level-up light burst and blast wave
        if (playerLevelUpTimer_ > 0 && cineBlend_ <= 0.2f) {   // (a scene holds the world, and the flash froze over you; it plays after)
            drawLevelUpEffect(viewProjection, playerGroundedPos, kLevelUpDuration - playerLevelUpTimer_);
        }
    }

    shadowPass(camEye);
    trimMeshCache();
    // The town view is a building screen: 30 fps is plenty, and the phone runs cooler for it. So is a
    // menu that holds the world (it's frozen behind the menu): the Dungeons list drew the den behind
    // it at full cost, 38 fps on the test phone (14 Dec perf pass).
    if (int want = townViewOn() || (worldPaused_.load() && !creatorMode_) ? 2 : settingSwapInterval_.load(); want != swapInterval_) {
        eglSwapInterval(display_, want);
        swapInterval_ = want;
    }
    // The test phone's driver ignores a swap interval of 2 (14 Dec: a menu asking for 30 fps still ran
    // at 39), so 30 fps is paced here too: the frame waits until ~30.5 ms after the last one went,
    // and the swap then lands on the vsync after it.
    if (swapInterval_ == 2 && lastSwapValid_) {
        auto due = lastSwapAt_ + std::chrono::microseconds(30500);
        if (auto now = PerfClock::now(); now < due) std::this_thread::sleep_for(due - now);
    }
    if (beforeSwap_) beforeSwap_(*this);
    PerfClock::time_point swapStart = PerfClock::now();
    eglSwapBuffers(display_, surface_);
    PerfClock::time_point swapEnd = PerfClock::now();
    lastSwapAt_ = swapEnd; lastSwapValid_ = true;
    updateUI();

    autoResolution(wallFrameMs_, std::chrono::duration<double, std::milli>(swapEnd - swapStart).count(), (float) std::min(wallFrameMs_, 100.0) / 1000.0f);
    frameStats_.drawMs += std::chrono::duration<double, std::milli>(swapStart - drawStart).count();
    frameStats_.swapMs += std::chrono::duration<double, std::milli>(swapEnd - swapStart).count();
    {
        double d = std::chrono::duration<double, std::milli>(swapStart - drawStart).count(), sw = std::chrono::duration<double, std::milli>(swapEnd - swapStart).count();
        if (wallFrameMs_ > 18.0) frameStats_.slow++;
        frameStats_.worstFrame = std::max(frameStats_.worstFrame, (double) wallFrameMs_);
        frameStats_.worstDraw = std::max(frameStats_.worstDraw, d);
        frameStats_.worstSwap = std::max(frameStats_.worstSwap, sw);
    }
    if (++frameStats_.frames >= 120) {
        double n = frameStats_.frames;
        aout << "PERF: avg frame " << frameStats_.frameMs / n << "ms (" << (1000.0 * n / frameStats_.frameMs)
             << " fps) | draw " << frameStats_.drawMs / n << "ms (skinning " << frameStats_.skinMs / n
             << "ms, allies " << frameStats_.allyMs / n << "ms x" << allies_.size() << ") | shadow " << frameStats_.shadowMs / n << "ms (" << (int) (frameStats_.casters / n) << " casters, " << (int) (frameStats_.casterVerts / n) << " static verts, props redrawn " << (int) frameStats_.staticRedraws << "x) | ground tiles " << terrain_.tilesDrawn << "/" << terrain_.tilesTotal << " | crowd " << crowdLast_ << " -> " << frameStats_.crowd / n << " | swap " << frameStats_.swapMs / n << "ms | scale " << appliedScale_ << (worldPaused_.load() ? " paused" : "") << " swapint " << swapInterval_ << " | out of view " << GpuSkinner::skipped / n << " figure draws " << WheatField::skipped / n << " wheat | turn " << TurnBlur::ramp << " | at " << (int) playerPos_.x << "," << (int) playerPos_.z
             << " | slow " << frameStats_.slow << " worst " << frameStats_.worstFrame << " (draw " << frameStats_.worstDraw << ", swap " << frameStats_.worstSwap << ")" << std::endl;
        frameStats_ = FrameStats{};
        GpuSkinner::skipped = WheatField::skipped = 0;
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
    if (mining_ >= 0 && pickaxeModel_)
        return buildHeldModel(skel, skinJointMatrices_, *pickaxeModel_, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    // A mage's staff stays on the back until there's magic to cast with it, and in the creator until
    // the hand takes it.
    if (mageStaffBackModel_ && skel.socket("StaffBack") &&
        (staffMuted() || (creatorMage() && creatorDraw_ < creatorGrabAt() && (creatorArmed_ || creatorDraw_ > 0.0f))))
        return buildHeldModel(skel, skinJointMatrices_, *mageStaffBackModel_, out, nullptr, "StaffBack");
    if (creatorMage() && creatorDraw_ >= creatorGrabAt() && mageStaffModel_)
        return buildHeldModel(skel, skinJointMatrices_, *mageStaffModel_, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
    // The creator's greatsword waits on the back until the hand takes it.
    if (creatorGsDraw() && !creatorMage() && creatorDraw_ < creatorGrabAt() && (creatorArmed_ || creatorDraw_ > 0.0f) &&
        greatswordModel_ && skel.socket("BackSheath"))
        return buildHeldModel(skel, skinJointMatrices_, *greatswordModel_, out, nullptr, "BackSheath");
    // The model follows the held weapon's type (placeholder until items carry a model id).
    switch (heldWeaponType()) {
        case WeaponType::TWO_HANDED:
            if (lsArmed() && longswordModel_) {
                if (gsSheathed_ && skel.socket("LsHipL"))
                    return buildHeldModel(skel, skinJointMatrices_, *longswordModel_, out, nullptr, "LsHipL");
                return buildHeldModel(skel, skinJointMatrices_, *longswordModel_, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
            }
            if (katArmed() && katanaModel_) {
                if (gsSheathed_ && skel.socket("KatHipL"))
                    return buildHeldModel(skel, skinJointMatrices_, *katanaModel_, out, nullptr, "KatHipL");
                return buildHeldModel(skel, skinJointMatrices_, *katanaModel_, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
            }
            if ((axArmed() || mhArmed()) && axMhModel()) {
                const char* back = axArmed() ? "AxBack" : "MhBack";
                if (gsSheathed_ && skel.socket(back))
                    return buildHeldModel(skel, skinJointMatrices_, *axMhModel(), out, nullptr, back);
                return buildHeldModel(skel, skinJointMatrices_, *axMhModel(), out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
            }
            if (const Model* staff = heldStaffModel(); stfArmed() && staff) {
                if (gsSheathed_ && skel.socket("StaffBack"))
                    return buildHeldModel(skel, skinJointMatrices_, heldKind() == WeaponKind::MAGE_STAFF && mageStaffBackModel_ ? *mageStaffBackModel_ : *staff,
                                          out, nullptr, "StaffBack");
                return buildHeldModel(skel, skinJointMatrices_, *staff, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
            }
            if (sprArmed() && spearModel_) {
                if (gsSheathed_ && skel.socket("SpearBack"))
                    return buildHeldModel(skel, skinJointMatrices_, *spearModel_, out, nullptr, "SpearBack");
                return buildHeldModel(skel, skinJointMatrices_, *spearModel_, out, &playerAnim_, "RightHand", playerBlade_, gsGripM_);
            }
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
        case WeaponType::RANGED:   // the bow sits in the left hand (across the back while put away)
            if (bowArmed() && gsSheathed_ && skel.socket("BowBack") && bowModel_)
                return buildHeldModel(skel, skinJointMatrices_, *bowModel_, out, nullptr, "BowBack");
            return bowModel_ && buildHeldModel(skel, skinJointMatrices_, *bowModel_, out, &playerAnim_, "LeftHand");
        case WeaponType::ONE_HANDED: break;
        default: return false;
    }
    if (fstArmed()) return false;   // worn on the hands (drawPlayerGear)
    if (chkArmed() && chakramModel_) {
        if (ringsOut_ >= kRings) return false;   // both in flight
        if (gsSheathed_ && skel.socket("ChkBelt"))
            return buildHeldModel(skel, skinJointMatrices_, *chakramModel_, out, nullptr, "ChkBelt");
        return buildHeldModel(skel, skinJointMatrices_, *chakramModel_, out, &playerAnim_, "RightHand", playerBlade_);
    }
    if ((axArmed() || mhArmed()) && axMhModel()) {   // the bearded axe, the mace
        const char* back = axArmed() ? "AxBack" : "MhBack";
        if (gsSheathed_ && skel.socket(back))
            return buildHeldModel(skel, skinJointMatrices_, *axMhModel(), out, nullptr, back);
        return buildHeldModel(skel, skinJointMatrices_, *axMhModel(), out, &playerAnim_, "RightHand", playerBlade_);
    }
    if (tbArmed()) {   // the right blade (the left is drawn beside it: leftBladeModel)
        if (gsSheathed_ && skel.socket("TbBack"))
            return buildHeldModel(skel, skinJointMatrices_, *swordModel_, out, nullptr, "TbBack");
        return buildHeldModel(skel, skinJointMatrices_, *swordModel_, out, &playerAnim_, "RightHand", playerBlade_);
    }
    if (dgArmed() && daggerModel_) {
        if (gsSheathed_ && skel.socket("DgHipR"))
            return buildHeldModel(skel, skinJointMatrices_, *daggerModel_, out, nullptr, "DgHipR");
        // Reverse grip: the blade leaves the fist on the little finger's side.
        const Model& d = dgStyle() == 0 && daggerRevModel_ ? *daggerRevModel_ : *daggerModel_;
        return buildHeldModel(skel, skinJointMatrices_, d, out, &playerAnim_, "RightHand", playerBlade_);
    }
    const Model* model = swordModel_.get();
    if (weapon && weapon->getName().find("Cleaver") != std::string::npos && orcWeaponModel_) model = orcWeaponModel_.get();
    if (ssArmed() && gsSheathed_ && skel.socket("HipSheathL"))
        return buildHeldModel(skel, skinJointMatrices_, *model, out, nullptr, "HipSheathL");
    return buildHeldModel(skel, skinJointMatrices_, *model, out, &playerAnim_, "RightHand", playerBlade_, nullptr, guardGrip_);
}

bool Renderer::buildHeldModel(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                              Model& out, const CharacterAnimState* st, const char* hand, Vector3* blade, float* placed, float flip) const {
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
    if (flip > 0.0f) {
        // Turned over in the hand about the edge axis (+Z): the grip (the origin) stays in the fist, the blade
        // swings round to point the other way, the end of the handle coming up to the thumb.
        float u = flip * flip * (3.0f - 2.0f * flip), a = 3.14159265f * u, c = cosf(a), sn = sinf(a);
        float rz[16] = {c, sn, 0, 0, -sn, c, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        float base[16];
        std::copy(m, m + 16, base);
        Utility::multiplyMatrices(m, base, rz);
    }
    if (placed) std::copy(m, m + 16, placed);
    buildPlacedModel(skel, m, weapon, out, blade);
    return true;
}

void Renderer::buildPlacedModel(const SkeletalModel& skel, const float* m, const Model& weapon, Model& out, Vector3* blade) const {
    Vector3 o = skel.normOrigin();
    float s = skel.normScale();
    if (deferHeld_) {
        // Only where it goes (renderPlaced draws it); the blade's line as below.
        auto& hp = const_cast<HeldPlacement&>(heldPlaced_);
        hp.weapon = &weapon;
        std::copy(m, m + 16, hp.m);
        if (blade) {
            static std::map<const Model*, float> lens;   // weapons point their blade up +Y: its length, once
            auto it = lens.find(&weapon);
            if (it == lens.end()) {
                float l = 0.0f;
                for (const auto& v : weapon.vertices()) l = std::max(l, v.position.y);
                it = lens.emplace(&weapon, l).first;
            }
            float bladeLen = it->second;
            for (int k = 0; k < 2; k++) {
                float y = bladeLen * (k ? 1.0f : 0.25f);
                Vector3 raw = {m[4] * y + m[12], m[5] * y + m[13], m[6] * y + m[14]};
                blade[k] = {(raw.x - o.x) * s, (raw.y - o.y) * s, (raw.z - o.z) * s};
            }
        }
        return;
    }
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

std::string Renderer::playerStanceName() const {
    if (styled()) return {};
    // The sword's own walk and run carry the blade themselves (trailing behind him, sw_walk.py): the held
    // one_handed arm pose over them put the sword back out in front (15 Dec). It eases back in when he stops.
    if (playerAnim_.oneShot.empty() && (playerAnim_.clip == "sw_walk" || playerAnim_.clip == "sw_run")) return {};
    switch (heldWeaponType()) {
        case WeaponType::ONE_HANDED: return "one_handed";
        case WeaponType::TWO_HANDED: return "two_handed";
        default: return {};
    }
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
    if (creatorGsDraw()) drawSeconds = currentPlayerSkeletal()->clipDuration(creatorMage() ? "stf_draw" : "gs_draw");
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
    float loose = clip == "run" || clip == "sw_run" || clip == "roll" || clip == "dodge" || clip == "hit" ? 1.0f
                : clip == "walk" || clip == "sw_walk" ? 0.4f : action.empty() ? 0.0f : 0.6f;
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
        } else if (ssArmed()) {
            // Sword and shield: the left hand always on the shield's grip; the
            // right on the sword unless it's at the hip.
            float on = h == 1 ? 1.0f : (gsSheathed_ ? 0.0f : 1.0f);
            if (h == 0 && !gsSheath_.empty()) {
                float d = std::max(0.001f, currentPlayerSkeletal() ? currentPlayerSkeletal()->clipDuration(gsSheath_) : 1.1f);
                float u = gsSheathT_ / d;
                on = gsSheath_ == "ss_draw" ? smoothStep((u - 0.25f) / 0.1f) : 1.0f - smoothStep((u - 0.62f) / 0.1f);
            }
            mix(kHandGrip, on);
            drift -= 0.8f * on;
        } else if (fstArmed()) {
            // Fists closed for the caestus and pankration; the focus gauntlets' hands open to shape the spell.
            if (fstStyle() == 2) mix(kHandOpen, 0.7f); else mix(kHandFist, 1.0f);
            drift = 0.3f;
        } else if (gsArmed() || sprArmed() || lsArmed() || stfArmed() || twoHandedAxMh() || katArmed()) {
            // The greatsword (and the spear, both hands on its shaft): the right hand holds it unless it's on the back
            // (or falling); the left joins it except in the shoulder carry
            // and the draw's first half.
            float on = 1.0f;
            if (gsSheathed_ || gsDropped_) on = 0.0f;
            if (h == 1 && (clip == "gs_walk" || clip == "gs_run" || clip == "spr_walk" || clip == "spr_run" || clip == "spr_idle_relaxed" ||
                           clip == "ls_walk" || clip == "ls_run" || clip == "ls_idle_relaxed" ||
                           clip == "stf_walk" || clip == "stf_run" || clip == "stf_idle_relaxed" || clip == "stf_cast_idle" ||
                           clip == "stf_cast_bolt" || clip == "mag_staff_bolt" || staffOneHand(clip) || clip == "ax_walk" || clip == "ax_run" || clip == "ax_idle_relaxed" ||
                           clip == "mh_walk" || clip == "mh_run" || clip == "mh_idle_relaxed" || clip.rfind("ax_throw", 0) == 0 ||
                           clip == "kat_idle_relaxed" || clip == "kat_run" || clip == "kat_iai_chiburi")) on = 0.0f;
            if (katArmed() && gsSheathed_ && clip != "kat_iai_ready" && clip != "kat_iai_noto") on = 0.0f;   // sheathed: the hands free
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
            else if (tbArmed() && !gsSheathed_) { mix(kHandGrip, 1.0f); drift = 0.2f; }   // the second blade
            else if ((axArmed() || mhArmed()) && shieldModel()) { mix(kHandGrip, 1.0f); drift = 0.2f; }   // the shield's grip
            else if (chkArmed() && chkStyle() == 0 && ringsOut_ == 0 && !gsSheathed_) { mix(kHandGrip, 0.8f); drift = 0.2f; }   // the second ring
            else if (held == WeaponType::TWO_HANDED) {
                // On the grip while the guard is held: the stance, or in the
                // creator's draw the last of its three swings (the guard).
                float on = creatorMode_ ? std::clamp(smoothStep((creatorDraw_ - kDrawGrab) / (1.0f - kDrawGrab)) * 3.0f - 2.0f, 0.0f, 1.0f)
                         : clip.rfind("2h", 0) == 0 ? 1.0f : playerAnim_.stanceWeight;
                mix(kHandGrip, on);
                drift -= 0.8f * on;
            }
            if (clip.rfind("mag_fire_", 0) == 0) mix(kHandFist, 1.0f);   // fire is punched
            else if (isCastClip(clip)) mix(kHandOpen, 1.0f);
        }
        // The sword's walk and run: the free hand relaxed and half closed, a little firmer on the run (the run's
        // loose hand splayed its fingers wide; Cameron, 15 Dec: "fix the hand form").
        if (h == 1 && (clip == "sw_walk" || clip == "sw_run")) mix(kHandFist, clip == "sw_run" ? 0.55f : 0.35f);
        if (h == 0 && heldWeaponType() == WeaponType::NONE && clip.rfind("mag_", 0) == 0)
            mix(clip.rfind("mag_fire_", 0) == 0 ? kHandFist : kHandOpen, 1.0f);   // (nothing in the right hand: it casts too)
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
        const char* draw = creatorMage() ? "stf_draw" : "gs_draw";
        float d = skel.clipDuration(draw);
        float w = smoothStep(creatorDraw_ / 0.08f);
        std::string guard = creatorMage() ? "stf_cast_idle" : gsClip("idle");
        if (!skel.hasClip(guard)) guard = "gs_mt_idle";
        float gt = fmodf(handClock_, std::max(0.1f, skel.clipDuration(guard)));
        static const char* kArms[] = {"RightShoulder", "RightArm", "RightForeArm", "RightHand",
                                      "LeftShoulder", "LeftArm", "LeftForeArm", "LeftHand"};
        for (const char* name : kArms) {
            int j = skel.jointIndex(name);
            if (j < 0 || j >= (int) n || w <= 0.0f) continue;
            Quaternion r = skel.clipRotation(draw, j, std::min(creatorDraw_, 0.999f) * d);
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
    if (playerAnim_.layered && !playerAnim_.oneShot.empty() && skel.hasClip(playerAnim_.oneShot)) {
        // Upper-body layering: the swing's chest and arms over the walking legs,
        // blended in down the spine (not a hard cut at the waist).
        static const std::pair<const char*, float> kUpper[] = {
            {"Spine", 0.45f}, {"Spine01", 0.8f}, {"Spine02", 1.0f}, {"neck", 1.0f}, {"Head", 1.0f},
            {"RightShoulder", 1.0f}, {"RightArm", 1.0f}, {"RightForeArm", 1.0f}, {"RightHand", 1.0f},
            {"LeftShoulder", 1.0f}, {"LeftArm", 1.0f}, {"LeftForeArm", 1.0f}, {"LeftHand", 1.0f}};
        float t = poseTimeOf(&skel, playerAnim_);
        for (const auto& [name, w] : kUpper) {
            int j = skel.jointIndex(name);
            if (j < 0 || j >= (int) n) continue;
            playerPose_.rotation[j] = skel.clipRotation(playerAnim_.oneShot, j, t);
            playerPose_.weight[j] = w;
        }
    }
    addHands(playerPose_, skel, playerHands_);
    playerAdditives(skel);
}

void Renderer::playerAdditives(const SkeletalModel& skel) {
    size_t n = skel.jointCount();
    playerPose_.add.assign(n, Quaternion{});
    if (creatorMode_ || skinJointMatrices_.size() < n * 16) return;
    const float* J = skinJointMatrices_.data();
    auto pos = [&](const char* name, Vector3& p) {
        int j = skel.jointIndex(name);
        if (j < 0 || j >= (int) n) return false;
        p = {J[j * 16 + 12], J[j * 16 + 13], J[j * 16 + 14]};
        return true;
    };
    // The character's frame in model space, from its shoulders (last frame's pose).
    Vector3 ls, rs;
    if (!pos("LeftArm", ls) || !pos("RightArm", rs)) return;
    float rx = rs.x - ls.x, rz = rs.z - ls.z, rl = sqrtf(rx * rx + rz * rz);
    if (rl < 1e-5f) return;
    rx /= rl; rz /= rl;
    const Vector3 R = {rx, 0.0f, rz}, F = {rz, 0.0f, -rx}, L = {-rx, 0.0f, -rz};   // right, forward (UP x RIGHT), left
    // A model-space rotation about `axis` laid on joint `name` (in its own frame).
    auto turn = [&](const char* name, Vector3 axis, float rad) {
        int j = skel.jointIndex(name);
        if (j < 0 || j >= (int) n || fabsf(rad) < 1e-4f) return;
        const float* m = J + j * 16;
        Vector3 c[3] = {{m[0], m[1], m[2]}, {m[4], m[5], m[6]}, {m[8], m[9], m[10]}};
        Vector3 a{};
        float* out[3] = {&a.x, &a.y, &a.z};
        for (int i = 0; i < 3; i++) {
            float cl = sqrtf(c[i].x * c[i].x + c[i].y * c[i].y + c[i].z * c[i].z);
            *out[i] = cl > 1e-8f ? (c[i].x * axis.x + c[i].y * axis.y + c[i].z * axis.z) / cl : 0.0f;
        }
        float al = sqrtf(a.x * a.x + a.y * a.y + a.z * a.z);
        if (al < 1e-6f) return;
        a = {a.x / al, a.y / al, a.z / al};
        playerPose_.add[j] = quatMul(playerPose_.add[j], quatAxisAngle(a, rad));
    };
    const float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    const float fwx = sinf(yaw), fwz = cosf(yaw), rtx = -cosf(yaw), rtz = sinf(yaw);   // world forward, right

    // The flinch: the chest snaps the way the blow pushes, then springs back.
    flinch_.t += frameDeltaTime_;
    if (flinch_.t < 0.7f && !playerDying_) {
        float t = flinch_.t, e;
        if (t < 0.07f) e = sinf(t / 0.07f * 1.5708f);
        else e = expf(-(t - 0.07f) * 7.0f) * cosf((t - 0.07f) * 9.0f);
        float f = flinch_.dirX * fwx + flinch_.dirZ * fwz, r = flinch_.dirX * rtx + flinch_.dirZ * rtz;
        Vector3 d = {F.x * f + R.x * r, 0.0f, F.z * f + R.z * r};   // the push, in model space
        Vector3 axis = {d.z, 0.0f, -d.x};                            // UP x d: tilts the top toward d
        float rad = flinch_.deg * e * (3.14159265f / 180.0f);
        turn("Spine", axis, rad * 0.25f);
        turn("Spine01", axis, rad * 0.35f);
        turn("Spine02", axis, rad * 0.30f);
        turn("neck", axis, rad * 0.25f);
        // A blow from the side also twists the shoulders away from it.
        turn("Spine02", {0.0f, 1.0f, 0.0f}, -r * rad * 0.6f);
    }

    // Look-at: the head turns to the enemy you fight, or the person you're about to talk to.
    float want = 0.0f;
    bool have = false;
    Vector3 tgt{};
    if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead()) {
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        if (dx * dx + dz * dz < 14.0f * 14.0f) { tgt = enemyPos_; have = true; }
    }
    if (!have && interactTarget_.source == Interact::Source::NPC) { tgt = {interactTarget_.x, 0.0f, interactTarget_.z}; have = true; }
    if (have && !playerDying_) {
        float dx = tgt.x - playerPos_.x, dz = tgt.z - playerPos_.z;
        float f = dx * fwx + dz * fwz, r = dx * rtx + dz * rtz;
        float a = atan2f(-r, f);   // + turns toward the character's left (UP x FORWARD)
        if (fabsf(a) < 1.75f) want = std::clamp(a, -1.0f, 1.0f);
    }
    if (!playerAnim_.oneShot.empty()) want *= 0.5f;   // a move already faces its target
    lookYaw_ += (want - lookYaw_) * std::min(1.0f, frameDeltaTime_ * 6.0f);
    if (fabsf(lookYaw_) > 1e-3f) {
        const Vector3 up = {0.0f, 1.0f, 0.0f};
        turn("neck", up, lookYaw_ * 0.4f);
        turn("Head", up, lookYaw_ * 0.6f);
    }
    (void) L;
}

Model Renderer::skinFor(const SkeletalModel& skel, const CharacterAnimState& st, ClothSim* cloth, const ClothFrame* frame,
                       const PoseOverlay* pose) {
    auto start = std::chrono::steady_clock::now();
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = poseTimeOf(&skel, st);
    float fadeWeight = fadeWeightOf(st);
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
                           uint32_t hideMask, const GpuSkinner::Recolor* recolor, const PoseOverlay* pose, const SkeletalModel* drawAs) {
    auto start = std::chrono::steady_clock::now();
    {   // the crowd round the player (crowd detail)
        float cx = pos.x - playerPos_.x, cz = pos.z - playerPos_.z;
        if (cx * cx + cz * cz < 25.0f * 25.0f) crowdCount_++;
    }
    const std::string& clip = st.oneShot.empty() ? st.clip : st.oneShot;
    float time = poseTimeOf(&skel, st);
    float fadeWeight = fadeWeightOf(st);
    const PoseOverlay* stance = pose ? pose : st.stance.empty() ? nullptr : skel.stance(st.stance);
    skel.poseSkinMatrices(clip, time, st.fadeClip, st.fadeTime, fadeWeight, gpuBones_, jointOrigins, jointMatrices,
                          stance, pose ? 1.0f : st.stanceWeight);
    if (&skel == muscleSkel_ && muscleK_.size() == gpuBones_.size()) {
        // The player's muscle: each bone's matrix takes its swell first (bind space).
        float out[16];
        for (size_t j = 0; j * 16 < gpuBones_.size(); j++) {
            Utility::multiplyMatrices(out, &gpuBones_[j * 16], &muscleK_[j * 16]);
            std::copy(out, out + 16, &gpuBones_[j * 16]);
        }
    }
    float modelMatrix[16], mvp[16], normalMat[9];
    placeModel(modelMatrix, pos, rot, scale);
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    normalMatrixOf(modelMatrix, normalMat);
    gpuSkinner_.setNormalMatrix(normalMat);   // gear and heads drawn next share it
    // `drawAs`: another mesh on the same rig (a low-detail body) posed by this one.
    bool drawn = gpuSkinner_.draw(drawAs ? *drawAs : skel, gpuBones_, mvp, skel.normOrigin(), skel.normScale(), tint, 0.0f, hideMask, recolor);
    frameStats_.skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    if (!drawn) renderModel(skinFor(skel, st, nullptr, nullptr, pose), viewProj, pos, rot, scale, tint);
}

// The HUD's card for the locked target, built here on the render thread
// (the UI thread can't safely follow currentMonster_).
void Renderer::refreshTargetCard(float deltaTime) {
    targetCardTimer_ -= deltaTime;
    if (targetCardTimer_ > 0.0f) return;
    targetCardTimer_ = 0.15f;
    std::string card;
    // Only a target that's about: a roaming pack's leader across the steppe
    // stayed on the card after a fight (in the den, behind the end dialog).
    float tdx = enemyPos_.x - playerPos_.x, tdz = enemyPos_.z - playerPos_.z;
    bool near = tdx * tdx + tdz * tdz < 25.0f * 25.0f;
    if (state_ == GameState::COMBAT && player_ && currentMonster_ && !isMonsterDying_ && near && !unseen(enemyBrain_)) {
        const Monster& m = *currentMonster_;
        char line[200];
        // Story enemies go by their own names; the rest by race and class. Elite modifiers come before the
        // name, and a berserker says so (docs/ENEMY_ROLES.md). (Naming a story enemy clears its modifiers, so
        // only a rift's named enemies show both.)
        std::string who = foeName(m);
        if (m.raging()) who += ", berserk";
        snprintf(line, sizeof line, "%s|%d|%d|%d|%d|%d|%d|%d|%d", who.c_str(), m.getLevel(),
                 (int) ceilf(100.0f * m.getHealth() / m.getMaxHealth()), (int) ceilf(m.getHealth()),
                 (int) roundf(playerBlowOn(m.getDefense(), 0)), (int) roundf(playerBlowOn(m.getDefense(), kHeavyMove)),
                 (int) roundf(blowOnPlayer(m.getDamage())), (int) m.rank(), lockedOn() ? 1 : 0);
        card = line;
        card += "|" + bossCardLine(m);   // [9] a boss's line (Simulation::bossHint), empty for the rest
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
#ifdef __ANDROID__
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
#endif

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
    // (A body type wears its own clothes: it has no "under" pieces, so an empty slot shows its own.)
    int body = playerBodyIndex();
    for (const auto& g : playerGear_) if (g.slot == slot && g.set == set && g.body == body) return &g;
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
    if (fstArmed()) {
        // The fist weapons: gloves on the hands (glove_fit.py), finger joints and all.
        auto w = player_->getEquippedItem(Slot::HAND_R);
        int focus = w && w->getName().find("Focus") != std::string::npos ? 1 : 0;
        for (int l = 0; l < 2; l++) {
            const auto& m = fistModels_[playerIsFemale() ? 1 : 0][focus][l];
            if (!m) continue;
            const std::vector<float>* bones = &gpuBones_;
            if (body.hands().firstJoint >= 0 && m->jointCount() == body.jointCount()) {
                gearBones_ = gpuBones_;
                m->reposeFrom(body.hands().firstJoint, skinJointMatrices_, &playerPose_, gearBones_);
                bones = &gearBones_;
            }
            if (!gpuSkinner_.draw(*m, *bones, mvp, body.normOrigin(), body.normScale(), tint)) {
                m->skinWith(*bones, gearPositions_, gearNormals_);
                renderModel(m->assembleModel(gearPositions_, gearNormals_, body.normOrigin(), body.normScale()),
                            viewProj, pos, rot, scale, tint);
            }
        }
    }
    const int gearDbg = debugGfxOff_.load();   // debug gfx 4096: armour drawn with its distance version; 8192: not drawn
    // A dye from the gem shop (gemShopBuy): the worn armour in its colourway [placeholder transmog].
    const Vector4 gearTint = dyed(tint);
    for (const auto& g0 : playerGear_) {
        if (!g0.model || wornPiece(g0.slot) != &g0) continue;
        if (g0.slot == Slot::HEAD && fpHideHead()) continue;   // first person: the eye is inside the helm
        if (gearDbg & 8192) continue;
        const GearPiece* gp = &g0;
        GearPiece gl;
        if ((gearDbg & 4096) && g0.lod && !g0.cloth) { gl = g0; gl.model = g0.lod; gp = &gl; }
        const GearPiece& g = *gp;
        if (g.cloth && g.cloth->ready()) {
            // Posed by the body, then the cloak sim swings it (CPU path).
            g.model->skinWith(gpuBones_, gearPositions_, gearNormals_);
            g.cloth->step(frameDeltaTime_, gearPositions_, gearNormals_, skinJoints_, cloakFrame);
            renderModel(g.model->assembleModel(gearPositions_, gearNormals_, body.normOrigin(), body.normScale()),
                        viewProj, pos, rot, scale, gearTint);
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
        if (!gpuSkinner_.draw(*g.model, *bones, mvp, body.normOrigin(), body.normScale(), gearTint)) {
            g.model->skinWith(*bones, gearPositions_, gearNormals_);
            renderModel(g.model->assembleModel(gearPositions_, gearNormals_, body.normOrigin(), body.normScale()),
                        viewProj, pos, rot, scale, gearTint);
        }
    }
    frameStats_.skinMs += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
}

void Renderer::loadGear(AAssetManager* assetManager, const std::string& manifestPath, bool female, int body) {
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
        g.body = body >= 0 ? body : female ? 1 : 0;
        g.file = p.value("file", std::string());
        g.model = SkeletalModel::load(assetManager, modelFile(assetManager, g.file), "", {});
        if (!g.model) continue;
        if (g.body != 0 && !g.model->hasOwnTexture()) {
            // Refitted pieces ship without images: they wear the male piece's.
            auto src = std::find_if(playerGear_.begin(), playerGear_.end(), [&](const GearPiece& m) {
                return m.body == 0 && m.set == g.set && m.name == g.name; });
            if (src == playerGear_.end()) continue;
            g.model->shareTextures(*src->model);
        }
        g.lod = loadLod(assetManager, modelFile(assetManager, p.value("file", std::string())), *g.model);
        if (g.slot == Slot::CLOAK) {
            g.cloth = std::make_shared<ClothSim>();
            g.cloth->init(*g.model);
        } else if (g.lod) gpuSkinner_.setShadowStandIn(*g.model, g.lod.get());   // (not a cloak: its shadow follows the cloth)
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
namespace { std::unique_ptr<Model> flatQuad(std::vector<uint8_t>& px, int size); }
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
    if (!creatorMode_) {   // the ash a fallen enemy leaves: a soft grey smear on the ground, under its heap (drawAshPiles)
        if (!ashSmear_) {
            constexpr int S = 128;
            std::vector<uint8_t> px(S * S * 4, 0);
            auto grit = [](int x, int y) { uint32_t h = (uint32_t) x * 374761393u + (uint32_t) y * 668265263u; h = (h ^ (h >> 13)) * 1274126177u; return ((h >> 16) & 255) / 255.0f; };
            for (int y = 0; y < S; y++)
                for (int x = 0; x < S; x++) {
                    float dx = (x + 0.5f) / S * 2.0f - 1.0f, dy = (y + 0.5f) / S * 2.0f - 1.0f, r = sqrtf(dx * dx + dy * dy), a = atan2f(dy, dx);
                    float out = 0.72f + 0.13f * sinf(a * 3.0f + 0.7f) + 0.08f * sinf(a * 7.0f + 2.1f);   // blown out in tongues
                    float k = std::clamp(1.0f - r / out, 0.0f, 1.0f);
                    float g = 0.75f * grit(x / 3, y / 3) + 0.25f * grit(x, y);
                    uint8_t* p = &px[(y * S + x) * 4];
                    float shade = 78.0f + 58.0f * g;
                    p[0] = (uint8_t) shade; p[1] = (uint8_t) (shade * 0.95f); p[2] = (uint8_t) (shade * 0.90f);
                    p[3] = (uint8_t) (std::clamp(k * 1.9f, 0.0f, 1.0f) * std::clamp(k * 2.4f + g * 0.6f - 0.15f, 0.0f, 1.0f) * 225.0f);
                }
            ashSmear_ = flatQuad(px, S);
        }
        std::lock_guard<std::mutex> lock(lootMutex_);
        for (const auto& p : ashPiles_) {
            if (!p.burst || !p.ash || p.hall != inHall_) continue;
            float thin = p.hall ? 1.0f : std::clamp((kAshPileLife - p.waited) / 6.0f, 0.0f, 1.0f);
            float grow = std::clamp((p.t - p.delay) / 0.35f, 0.0f, 1.0f), r = 1.45f * kPlayerDrawScale / 1.8f * (0.5f + 0.5f * grow);
            float model[16], mvp[16];
            Utility::buildModelMatrix(model, {p.pos.x, groundHeight(p.pos.x, p.pos.z), p.pos.z}, {0, (float) (p.serial * 47 % 360), 0}, {r, 1.0f, r});
            Utility::multiplyMatrices(mvp, viewProj, model);
            shader_->setProjectionMatrix(mvp);
            const float* l = Lighting::light();   // (unlit, so it takes the hour's light here)
            shader_->setTintColor(l[0], l[1], l[2], grow * thin);
            shader_->drawModel(*ashSmear_);
        }
    }
    if (player_) pool(playerPos_, kFootShadowPlayer, 1.0f);
    if (!creatorMode_ && state_ == GameState::COMBAT) {
        if (currentMonster_ && !unseen(enemyBrain_)) pool(enemyPos_, kFootShadowEnemy * engagedSize(), isMonsterDying_ ? std::clamp(monsterDeathTimer_, 0.0f, 1.0f) : 1.0f);
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& m : squadMonsters_) {
            if (!m.monster || unseen(m.brain)) continue;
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

namespace {
    // A flat quad (-1..1 in x and z, v along +z) carrying `px`.
    std::unique_ptr<Model> flatQuad(std::vector<uint8_t>& px, int size) {
        std::vector<Vertex> v = {{Vector3{-1, 0, -1}, Vector2{0, 0}, Vector3{0, 1, 0}}, {Vector3{1, 0, -1}, Vector2{1, 0}, Vector3{0, 1, 0}},
                                 {Vector3{-1, 0, 1}, Vector2{0, 1}, Vector3{0, 1, 0}}, {Vector3{1, 0, 1}, Vector2{1, 1}, Vector3{0, 1, 0}}};
        return std::make_unique<Model>(std::move(v), std::vector<Index>{0, 2, 1, 1, 2, 3}, TextureAsset::createFromPixels(px, size, size));
    }
    float smooth01(float a, float b, float x) { float t = std::clamp((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3 - 2 * t); }
}

void Renderer::setRim(Rim who) {
    if (!settingRim_.load() || creatorMode_) who = Rim::NONE;
    switch (who) {
        case Rim::PLAYER: gpuSkinner_.setRim({0.78f, 0.92f, 1.12f}); break;
        case Rim::FRIEND: gpuSkinner_.setRim({0.24f, 0.30f, 0.36f}); break;
        case Rim::ENEMY:
            if (settingColourBlind_.load()) gpuSkinner_.setRim({0.66f, 0.46f, 0.10f});
            else gpuSkinner_.setRim({0.66f, 0.30f, 0.12f});
            break;
        default: gpuSkinner_.setRim({0, 0, 0});
    }
}

void Renderer::drawTelegraphs(const float* viewProj) {
    if (creatorMode_ || state_ != GameState::COMBAT || threats_.empty()) return;
    const bool cb = settingColourBlind_.load();
    if (!telegraphQuad_ || telegraphCb_ != cb) {
        telegraphCb_ = cb;
        // A wedge 110 degrees wide along +z from the centre, with a bright rim.
        // Read on any ground: a dark line outside, a pale rim inside it, a red fill kept thin so two
        // overlapping swings still show their own edges.
        constexpr int S = 256;
        auto paint = [cb](uint8_t* p, float edge, float hub) {   // edge: how far inside the shape (radii)
            float cover = smooth01(0.0f, 0.012f, edge) * hub;
            float lit = smooth01(0.022f, 0.032f, edge) * (1.0f - smooth01(0.062f, 0.08f, edge));
            float fill = smooth01(0.062f, 0.08f, edge);
            float r = 30 + 225 * lit + 195 * fill, g = 6 + 214 * lit + 24 * fill, b = 4 + 166 * lit + 16 * fill;
            if (cb) { r = 14 + 241 * lit + 96 * fill; g = 6 + 239 * lit + 44 * fill; b = 30 + 225 * lit + 225 * fill; }   // violet on grass and earth
            p[0] = (uint8_t) std::min(255.0f, r); p[1] = (uint8_t) std::min(255.0f, g); p[2] = (uint8_t) std::min(255.0f, b);
            p[3] = (uint8_t) (cover * (1.0f - 0.52f * fill) * 255.0f);
        };
        constexpr float kHalfAngle = 55.0f * 3.14159265f / 180.0f;
        std::vector<uint8_t> px(S * S * 4, 0);
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++) {
                float dx = (x + 0.5f) / S * 2.0f - 1.0f, dz = (y + 0.5f) / S * 2.0f - 1.0f;
                float r = sqrtf(dx * dx + dz * dz), a = fabsf(atan2f(dx, dz));
                paint(&px[(y * S + x) * 4], std::min(1.0f - r, (kHalfAngle - a) * r), smooth01(0.08f, 0.16f, r));
            }
        telegraphQuad_ = flatQuad(px, S);
        // A slam's: a full disc with a bright rim.
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++) {
                float dx = (x + 0.5f) / S * 2.0f - 1.0f, dz = (y + 0.5f) / S * 2.0f - 1.0f;
                float r = sqrtf(dx * dx + dz * dz);
                paint(&px[(y * S + x) * 4], 1.0f - r, smooth01(0.08f, 0.16f, r));
            }
        telegraphRing_ = flatQuad(px, S);
    }
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    shader_->activate();
    shader_->setEmissive(1.0f);
    if (!skillQuad_) {   // a skill's: the same shapes in grey, for its own colour (EnemySkills.h)
        constexpr int S = 256;
        for (int ring = 0; ring < 2; ring++) {
            std::vector<uint8_t> px(S * S * 4, 0);
            for (int y = 0; y < S; y++)
                for (int x = 0; x < S; x++) {
                    float dx = (x + 0.5f) / S * 2.0f - 1.0f, dz = (y + 0.5f) / S * 2.0f - 1.0f;
                    float r = sqrtf(dx * dx + dz * dz), a = fabsf(atan2f(dx, dz));
                    float edge = ring ? 1.0f - r : std::min(1.0f - r, (0.95993f - a) * r);
                    float fill = smooth01(0.062f, 0.08f, edge), rim = smooth01(0.022f, 0.032f, edge) * (1.0f - fill);
                    uint8_t* p = &px[(y * S + x) * 4];
                    p[0] = p[1] = p[2] = (uint8_t) std::min(255.0f, 20.0f + 235.0f * rim + 185.0f * fill);
                    p[3] = (uint8_t) (smooth01(0.0f, 0.012f, edge) * smooth01(0.08f, 0.16f, r) * (1.0f - 0.45f * fill) * 255.0f);
                }
            (ring ? skillRing_ : skillQuad_) = flatQuad(px, S);
        }
    }
    auto wedge = [&](const Threat& t, float radius, float alpha) {
        float model[16], mvp[16];
        Utility::buildModelMatrix(model, {t.pos.x, groundHeight(t.pos.x, t.pos.z) + 0.04f, t.pos.z}, {0, t.yawDeg, 0}, {radius, 1.0f, radius});
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->setProjectionMatrix(mvp);
        if (t.skill) {
            const auto& s = EnemySkills::def(t.skill);
            shader_->setTintColor(s.r, s.g, s.b, std::min(1.0f, alpha * 1.5f));
            shader_->drawModel(t.ring ? *skillRing_ : *skillQuad_);
            return;
        }
        if (t.heavy || t.unparry) shader_->setTintColor(1.0f, 0.32f, 0.12f, std::min(1.0f, alpha * 1.6f));   // no parrying it (a boss's heavy, a kick): deeper red, and the "!"
        else shader_->setTintColor(1.0f, 1.0f, 1.0f, alpha);
        shader_->drawModel(t.ring ? *telegraphRing_ : *telegraphQuad_);
    };
    for (int skills = 0; skills < 2; skills++)   // (the skills' marks over the rest)
    for (const auto& t : threats_) {
        if (t.windup < 0.0f || (t.skill != 0) != (skills != 0)) continue;
        float dx = t.pos.x - playerPos_.x, dz = t.pos.z - playerPos_.z;
        if (dx * dx + dz * dz > 30.0f * 30.0f) continue;
        // The reach, faint; then the swing filling it, bright in its last moments (the parry).
        float late = smooth01(0.75f, 0.95f, t.windup);
        wedge(t, t.reach, 0.5f + 0.3f * late);
        wedge(t, t.reach * std::max(0.15f, t.windup), 0.55f + 0.45f * late);
    }
    shader_->setEmissive(0.0f);
    shader_->setTintColor(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
}

void Renderer::drawThreatMarkers(const float* viewProj) {
    if (cineBlend_ > 0.2f) return;   // (not over a scene's shots)
    if (creatorMode_ || state_ != GameState::COMBAT || threats_.empty() || !player_) return;
    if (!markerQuad_) {
        // An arrowhead pointing along +v, dark-edged so it reads on any ground.
        constexpr int S = 64;
        std::vector<uint8_t> px(S * S * 4, 0);
        for (int y = 0; y < S; y++)
            for (int x = 0; x < S; x++) {
                float dx = (x + 0.5f) / S * 2.0f - 1.0f, dz = (y + 0.5f) / S * 2.0f - 1.0f;
                // Triangle: tip at dz 0.85, base at dz -0.7 (with a notch), half-width 0.75 at the base.
                float half = 0.75f * (0.85f - dz) / 1.55f;
                float notch = -0.7f + 0.35f * (1.0f - fabsf(dx) / 0.75f);
                float edge = std::min({half - fabsf(dx), 0.85f - dz, dz - notch});
                float a = smooth01(-0.02f, 0.04f, edge);
                float core = smooth01(0.07f, 0.12f, edge);
                uint8_t* p = &px[(y * S + x) * 4];
                p[0] = (uint8_t) (40 + 200 * core); p[1] = (uint8_t) (20 + 40 * core); p[2] = (uint8_t) (18 + 22 * core);
                p[3] = (uint8_t) (a * 255.0f);
            }
        markerQuad_ = flatQuad(px, S);
    }
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    const float aspect = vp[3] > 0 ? (float) vp[2] / (float) vp[3] : 1.0f;
    const float pulse = 0.5f + 0.5f * sinf(fmodf(std::chrono::duration<float>(std::chrono::steady_clock::now().time_since_epoch()).count(), 1000.0f) * 9.0f);
    const GLboolean culling = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    shader_->activate();
    shader_->setEmissive(1.0f);
    // Transfiguration's Beast Sense: a third further.
    const float kMarkerRange = 35.0f * (player_ && player_->perks().has(UtilityPerks::TRF_BEAST_SENSE) ? 1.33f : 1.0f);
    for (const auto& t : threats_) {
        float dx = t.pos.x - playerPos_.x, dz = t.pos.z - playerPos_.z;
        float dist = sqrtf(dx * dx + dz * dz);
        if (dist > kMarkerRange) continue;
        // Where it is on screen (its chest); out of view: off the edges or behind the eye.
        const float p[4] = {t.pos.x, t.pos.y + 1.2f, t.pos.z, 1.0f};
        float c[4];
        for (int r = 0; r < 4; r++) c[r] = viewProj[r] * p[0] + viewProj[4 + r] * p[1] + viewProj[8 + r] * p[2] + viewProj[12 + r] * p[3];
        float nx, ny;
        if (c[3] > 0.05f) {
            nx = c[0] / c[3]; ny = c[1] / c[3];
            if (fabsf(nx) < 0.97f && fabsf(ny) < 0.95f) continue;   // in view
        } else {
            nx = -c[0]; ny = -c[1];   // behind: the other way
        }
        float len = sqrtf(nx * nx * aspect * aspect + ny * ny);
        if (len < 1e-4f) continue;
        float ux = nx * aspect / len, uy = ny / len;   // the direction on screen (square units)
        // On a box just inside the edges.
        const float bx = 0.92f * aspect, by = 0.86f;
        float k = std::min(bx / std::max(fabsf(ux), 1e-4f), by / std::max(fabsf(uy), 1e-4f));
        float cx = ux * k / aspect, cy = uy * k;
        // Nearer is bigger; a swing coming is bigger still and pulses.
        float near = 1.0f - std::clamp((dist - 4.0f) / (kMarkerRange - 4.0f), 0.0f, 1.0f);
        float s = 0.045f + 0.035f * near + (t.windup >= 0.0f ? 0.02f * pulse : 0.0f);
        float alpha = 0.55f + 0.35f * near + (t.windup >= 0.0f ? 0.1f : 0.0f);
        // Local +z along the direction: (sin, cos) of the screen angle.
        float sn = ux, cs = uy;
        float m[16] = {cs * s / aspect, -sn * s, 0, 0,   0, 0, 0, 0,   sn * s / aspect, cs * s, 0, 0,   cx, cy, 0, 1};
        shader_->setProjectionMatrix(m);
        shader_->setTintColor(1.0f, 1.0f, 1.0f, std::min(1.0f, alpha));
        shader_->drawModel(*markerQuad_);
    }
    shader_->setEmissive(0.0f);
    shader_->setTintColor(1.0f, 1.0f, 1.0f, 1.0f);
    glDepthMask(GL_TRUE);
    glEnable(GL_DEPTH_TEST);
    if (culling) glEnable(GL_CULL_FACE);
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
    else shader_->setTintColor(1.0f, 0.82f, 0.45f, lockedOn() ? 1.0f : 0.6f);
    shader_->setEmissive(1.0f);
    shader_->drawModel(*effectRing_);
    if (lockedOn()) {   // locked: a second ring round it, so it's plain at a glance
        float r2 = r * 1.28f;
        Utility::buildModelMatrix(model, {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z) + 0.03f, enemyPos_.z}, {0, 0, 0}, {r2, 1.0f, r2});
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->setProjectionMatrix(mvp);
        shader_->setTintColor(0.55f, 0.85f, 1.0f, 0.95f);
        shader_->drawModel(*effectRing_);
    }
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

// A thrown knife or axe tumbles end over end along its flight; a thrown
// spear flies point first. Each is its own model, placed in the world.
void Renderer::drawThrownWeapons(const float* viewProj) {
    // The enemy archers' arrows fly point first, drawn the way a thrown spear is (thrown == 3).
    std::vector<Projectile> flying;
    for (const auto& a : enemyArrows_) {
        Projectile p;
        p.pos = a.pos;
        p.target = {a.pos.x + a.vel.x, a.pos.y + a.vel.y, a.pos.z + a.vel.z};
        p.thrown = 4;
        flying.push_back(p);
    }
    for (const auto& p : activeProjectiles_) if (p.active && p.thrown) flying.push_back(p);
    for (const auto& p : flying) {
        const Model* m = p.thrown == 1 ? daggerModel_.get() : p.thrown == 2 ? beardedAxeModel_.get() : p.thrown == 4 ? arrowModel_.get() : spearModel_.get();
        if (p.thrown == 5) {   // Shield Toss: the round shield, spinning
            auto it = shieldModels_.find("round_shield.glb");
            m = it != shieldModels_.end() ? it->second.get() : nullptr;
        }
        if (!m || m->vertices().empty()) continue;
        float lo = 1e9f, hi = -1e9f;   // the weapon files are in metres, like the world
        for (const auto& v : m->vertices()) { lo = std::min(lo, v.position.y); hi = std::max(hi, v.position.y); }
        const float k = 1.0f;
        float mid = (lo + hi) * 0.5f;
        Vector3 f = {p.target.x - p.pos.x, p.target.y - p.pos.y, p.target.z - p.pos.z};
        float fl = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
        if (fl < 1e-4f) continue;
        f = {f.x / fl, f.y / fl, f.z / fl};
        Vector3 s = {f.z, 0.0f, -f.x};   // up x forward: the side, the axis it tumbles round
        float sl = sqrtf(s.x * s.x + s.z * s.z);
        s = sl > 1e-5f ? Vector3{s.x / sl, 0.0f, s.z / sl} : Vector3{1, 0, 0};
        Vector3 u = {f.y * s.z - f.z * s.y, f.z * s.x - f.x * s.z, f.x * s.y - f.y * s.x};
        // The blade's axis (+Y in the file): up and over for a tumbler, forward for a spear.
        float a = p.thrown == 5 ? p.spin : p.thrown >= 3 ? 1.5707963f : p.spin;
        Vector3 y = {u.x * cosf(a) + f.x * sinf(a), u.y * cosf(a) + f.y * sinf(a), u.z * cosf(a) + f.z * sinf(a)};
        Vector3 z = {s.y * y.z - s.z * y.y, s.z * y.x - s.x * y.z, s.x * y.y - s.y * y.x};   // x cross y
        std::vector<Vertex> verts;
        verts.reserve(m->vertices().size());
        for (const auto& v : m->vertices()) {
            Vector3 q = {v.position.x * k, (v.position.y - mid) * k, v.position.z * k};
            Vector3 w = {p.pos.x + s.x * q.x + y.x * q.y + z.x * q.z, p.pos.y + s.y * q.x + y.y * q.y + z.y * q.z,
                         p.pos.z + s.z * q.x + y.z * q.y + z.z * q.z};
            const Vector3& n = v.normal;
            Vector3 wn = {s.x * n.x + y.x * n.y + z.x * n.z, s.y * n.x + y.y * n.y + z.y * n.z, s.z * n.x + y.z * n.y + z.z * n.z};
            verts.emplace_back(w, v.uv, wn);
        }
        Model placed(std::move(verts), m->sharedIndices(), m->sharedTexture());
        renderModel(placed, viewProj, {0, 0, 0}, {0, 0, 0}, {1, 1, 1});
    }
}

void Renderer::drawEnemyShield(const SkeletalModel& skel, const CharacterAnimState& st, const float* viewProj,
                               Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    auto it = shieldModels_.find("round_shield.glb");
    if (it == shieldModels_.end() || !it->second || !skel.socket("LeftHand")) return;
    drawHeld(skel, enemyJointMatrices_, *it->second, nullptr, "LeftHand", viewProj, pos, rot, scale, tint);
}

// The muscle swell for each joint of `skel`: about the joint's bind position, across the bone's direction
// (to its first child), by a share that grows with `muscle`; along the bone, nothing, so no limb lengthens.
void Renderer::prepareMuscle(const SkeletalModel& skel, float muscle) {
    if (muscleBuiltFor_ == &skel && fabsf(muscleBuiltAt_ - muscle) < 1e-4f && !muscleK_.empty()) return;
    muscleBuiltFor_ = &skel;
    muscleBuiltAt_ = muscle;
    const auto& js = skel.joints();
    size_t n = js.size();
    muscleK_.assign(n * 16, 0.0f);
    for (size_t j = 0; j < n; j++) muscleK_[j * 16 + 0] = muscleK_[j * 16 + 5] = muscleK_[j * 16 + 10] = muscleK_[j * 16 + 15] = 1.0f;
    if (fabsf(muscle) < 1e-4f) return;
    // Girth per unit of muscle: upper arms most, then the chest and shoulders, the thighs, the forearms and calves.
    static const std::pair<const char*, float> kGirth[] = {
        {"LeftArm", 0.34f}, {"RightArm", 0.34f}, {"LeftForeArm", 0.20f}, {"RightForeArm", 0.20f},
        {"LeftShoulder", 0.20f}, {"RightShoulder", 0.20f}, {"Spine", 0.18f}, {"Spine01", 0.12f}, {"Spine02", 0.05f},
        {"neck", 0.14f}, {"LeftUpLeg", 0.16f}, {"RightUpLeg", 0.16f}, {"LeftLeg", 0.13f}, {"RightLeg", 0.13f}};
    auto bindPos = [&](int j, float* p) {
        const float* ib = skel.inverseBind(j);
        if (!ib) return false;
        // The inverse bind is affine (M x + t): the joint sits where M x + t = 0, x = -M^-1 t.
        const float a = ib[0], b = ib[4], c = ib[8], d = ib[1], e = ib[5], f = ib[9], g = ib[2], h = ib[6], i = ib[10];
        float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
        if (fabsf(det) < 1e-12f) return false;
        float m[9] = {(e * i - f * h) / det, (c * h - b * i) / det, (b * f - c * e) / det,
                      (f * g - d * i) / det, (a * i - c * g) / det, (c * d - a * f) / det,
                      (d * h - e * g) / det, (b * g - a * h) / det, (a * e - b * d) / det};   // row-major M^-1
        const float t[3] = {ib[12], ib[13], ib[14]};
        for (int r = 0; r < 3; r++) p[r] = -(m[r * 3] * t[0] + m[r * 3 + 1] * t[1] + m[r * 3 + 2] * t[2]);
        return true;
    };
    for (const auto& [name, per] : kGirth) {
        int j = skel.jointIndex(name);
        if (j < 0) continue;
        int child = -1;
        for (size_t c = 0; c < n; c++) if (js[c].parent == j) { child = (int) c; break; }
        float p[3], q[3];
        if (child < 0 || !bindPos(j, p) || !bindPos(child, q)) continue;
        float d[3] = {q[0] - p[0], q[1] - p[1], q[2] - p[2]};
        float dl = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (dl < 1e-6f) continue;
        for (float& v : d) v /= dl;
        float k = std::max(0.6f, 1.0f + per * muscle);
        // S = I + (k - 1)(I - d d^T), then about p: K = T(p) S T(-p). Column-major.
        float S[9];
        for (int r = 0; r < 3; r++)
            for (int c = 0; c < 3; c++) S[c * 3 + r] = (r == c ? 1.0f : 0.0f) + (k - 1.0f) * ((r == c ? 1.0f : 0.0f) - d[r] * d[c]);
        float* K = &muscleK_[j * 16];
        for (int c = 0; c < 3; c++)
            for (int r = 0; r < 3; r++) K[c * 4 + r] = S[c * 3 + r];
        for (int r = 0; r < 3; r++) K[12 + r] = p[r] - (S[0 * 3 + r] * p[0] + S[1 * 3 + r] * p[1] + S[2 * 3 + r] * p[2]);
        K[3] = K[7] = K[11] = 0.0f; K[15] = 1.0f;
    }
}

void Renderer::drawCarbine(const SkeletalModel& skel, const std::vector<float>& joints, const char* socket,
                           const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    if (!carbineModel_ || !skel.socket(socket)) return;
    Model held({}, std::vector<Index>{}, nullptr);
    if (buildHeldModel(skel, joints, *carbineModel_, held, nullptr, socket))
        renderModel(held, viewProj, pos, rot, scale, tint);
}

bool Renderer::drawHeld(const SkeletalModel& skel, const std::vector<float>& jointMatrices, const Model& weapon,
                        const CharacterAnimState* st, const char* hand, const float* viewProj,
                        Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    float m[16];
    if (!heldMatrix(skel, jointMatrices, st, hand, m)) return false;
    const MeshCache* mc = cachedMesh(weapon);
    if (!mc) return false;
    // The rig's normalisation (v' = s * (m * p - o)) folded into the hand's matrix,
    // then the figure's placement: world = placement * N.
    Vector3 o = skel.normOrigin();
    float s = skel.normScale();
    float n[16];
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 3; r++) n[c * 4 + r] = s * (m[c * 4 + r] - (c == 3 ? (r == 0 ? o.x : r == 1 ? o.y : o.z) : 0.0f));
    n[3] = n[7] = n[11] = 0.0f; n[15] = 1.0f;
    float place[16], world[16], mvp[16], normalMat[9];
    placeModel(place, pos, rot, scale);
    Utility::multiplyMatrices(world, place, n);
    Utility::multiplyMatrices(mvp, viewProj, world);
    normalMatrixOf(world, normalMat);
    if (shadow_.recording()) shadow_.recordBuffers(mc->vbo, mc->ibo, mc->indexCount, world);
    shader_->activate();
    Lighting::objectPoints(shader_->program(), true, pos.x, pos.y, pos.z);
    shader_->setProjectionMatrix(mvp);
    shader_->setNormalMatrix(normalMat);
    shader_->setTintColor(tint.r, tint.g, tint.b, tint.a);
    shader_->setEmissive(0.0f);
    shader_->drawBuffers(mc->vbo, mc->ibo, mc->indexCount, weapon.getTexture().getTextureID());
    Lighting::objectPoints(shader_->program(), false);
    return true;
}

void Renderer::placeModel(float* out, const Vector3& pos, const Vector3& rot, const Vector3& scale) const {
    Utility::buildModelMatrix(out, pos, rot, scale);
    if (!bodyPreOn_) return;
    float m[16];
    Utility::multiplyMatrices(m, bodyPre_, out);
    std::copy(m, m + 16, out);
}

void Renderer::beginReaction(const Reaction& r, const Vector3& base, float yawDeg, float hipH) {
    bodyPreOn_ = false;
    if (!r.active() || (fabsf(r.lean) < 0.05f && r.y <= 0.0f)) return;
    // The axis: tipping its top along the push (UP x push), or, on four legs, rolling it about
    // its own length onto the side the push is on.
    Vector3 ax = {r.dz, 0.0f, -r.dx};
    if (r.roll && r.kind == Reaction::LAUNCH) {
        float yr = yawDeg * (3.14159265f / 180.0f);
        float fx = sinf(yr), fz = cosf(yr);
        float side = -fz * r.dx + fx * r.dz;   // (facing x UP) . push
        ax = side >= 0.0f ? Vector3{fx, 0.0f, fz} : Vector3{-fx, 0.0f, -fz};
    }
    // Where it turns: about the feet on its feet; about the hips in the air; and coming down,
    // low enough that its back meets the ground as it lands.
    float lieH = 0.2f * hipH;
    float ph = hipH * r.air;
    if (r.down < 0.0f && r.vy < 0.0f) ph = lieH + (ph - lieH) * std::clamp(r.y / (0.6f * hipH), 0.0f, 1.0f);
    if (r.down >= 0.0f) ph = lieH * r.lie;   // on the ground; getting up, back to the feet
    float a = r.lean * (3.14159265f / 180.0f), c = cosf(a), sn = sinf(a), k = 1.0f - c;
    float x = ax.x, y = ax.y, z = ax.z;
    float R[16] = {c + x * x * k,     y * x * k + z * sn, z * x * k - y * sn, 0,
                   x * y * k - z * sn, c + y * y * k,     z * y * k + x * sn, 0,
                   x * z * k + y * sn, y * z * k - x * sn, c + z * z * k,     0,
                   0, 0, 0, 1};
    Vector3 piv = {base.x, base.y + ph, base.z};
    // M = T(piv + lift) * R * T(-piv)
    float tx = -(R[0] * piv.x + R[4] * piv.y + R[8] * piv.z) + piv.x;
    float ty = -(R[1] * piv.x + R[5] * piv.y + R[9] * piv.z) + piv.y + r.y;
    float tz = -(R[2] * piv.x + R[6] * piv.y + R[10] * piv.z) + piv.z;
    std::copy(R, R + 16, bodyPre_);
    bodyPre_[12] = tx; bodyPre_[13] = ty; bodyPre_[14] = tz;
    bodyPreOn_ = true;
}

void Renderer::renderPlaced(const SkeletalModel& skel, const float* m, const Model& weapon, const float* viewProj,
                            Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    // world = placement * (the body's normalisation: scale s about its origin o) * the hand's matrix m
    float place[16], norm[16], nm[16], modelMatrix[16];
    placeModel(place, pos, rot, scale);
    Vector3 o = skel.normOrigin();
    float s = skel.normScale();
    float n[16] = {s, 0, 0, 0, 0, s, 0, 0, 0, 0, s, 0, -o.x * s, -o.y * s, -o.z * s, 1};
    std::copy(n, n + 16, norm);
    Utility::multiplyMatrices(nm, norm, m);
    Utility::multiplyMatrices(modelMatrix, place, nm);
    bool was = drawPersistent_;
    drawPersistent_ = true;   // the weapon's own model lives on: its GPU copy is made once
    const MeshCache* mc = cachedMesh(weapon);
    drawPersistent_ = was;
    if (!mc) return;
    float mvp[16], normalMat[9];
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    normalMatrixOf(modelMatrix, normalMat);
    if (shadow_.recording()) shadow_.recordBuffers(mc->vbo, mc->ibo, mc->indexCount, modelMatrix);
    shader_->activate();
    Lighting::objectPoints(shader_->program(), true, pos.x, pos.y, pos.z);
    shader_->setProjectionMatrix(mvp);
    shader_->setNormalMatrix(normalMat);
    shader_->setTintColor(tint.r, tint.g, tint.b, tint.a);
    shader_->setEmissive(0.0f);
    shader_->drawBuffers(mc->vbo, mc->ibo, mc->indexCount, weapon.getTexture().getTextureID());
    Lighting::objectPoints(shader_->program(), false);
}

void Renderer::renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    float modelMatrix[16];
    placeModel(modelMatrix, pos, rot, scale);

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
#ifdef __ANDROID__
            JNIEnv *env;
            app_->activity->vm->AttachCurrentThread(&env, nullptr);
            jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
            jmethodID methodID = env->GetMethodID(clazz, "openShopUI", "()V");
            if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
#else
            pcHud_.openShop = true;
#endif
        } else if (npc.role == NPC::Role::BLACKSMITH) {
            aout << "NPC (" << npc.name << "): OPENING FORGE" << std::endl;
#ifdef __ANDROID__
            JNIEnv *env;
            app_->activity->vm->AttachCurrentThread(&env, nullptr);
            jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
            jmethodID methodID = env->GetMethodID(clazz, "openForgeUI", "()V");
            if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
#else
            pcHud_.openForge = true;
#endif
        } else if (npc.role == NPC::Role::HEALER) {
            aout << "NPC (" << npc.name << "): I have restored your vitality." << std::endl;
            player_->restoreAll();
        }
    }
}

// --- The greatsword's styles ---

std::vector<std::string> Renderer::getEquippedSpells() {
    if (!player_) return {};
    // No magic of your own until the collar breaks: the HUD's spell slots stay
    // empty (a tap still says why - Simulation::handleSpell); a cinematic skill
    // (swordplay, not magic) keeps its slot. An empty name is an empty slot.
    auto names = player_->getEquippedSpells();
    if (storyBoundTo_ && story_.magicHeld()) {
        for (auto& n : names) if (!Cinematic::byName(n)) n.clear();
        while (!names.empty() && names.back().empty()) names.pop_back();
    }
    return names;
}

// What the HUD may show (Tutorial.h): everything outside the story, and in the test modes that start part way through it.
int Renderer::hudUnlocks() const {
    if (!storyBoundTo_ || hordeMode_) return HudUnlock::ALL;
    if (testStage_.load() > 0) {
        std::lock_guard<std::mutex> lock(debugSkipMutex_);
        if (!testStart_.skip.empty()) return HudUnlock::ALL;
    }
    HudUnlock::Progress p;
    p.earth = story_.zone() == StoryData::kSiloLine;
    p.taught = story_.hasFlag("cleared_back_block") || story_.questDone("p_back_block");
    p.wolvesGiven = story_.questTaken("p_wolves");
    p.wolvesDone = story_.questDone("p_wolves");
    p.siloDone = story_.questDone("p_silo_seven");
    p.raidDone = story_.questDone("a1_raid");
    p.collarBroken = story_.hasFlag("collar_broken");
    p.freePlay = story_.hasFlag("free_play");
    p.step = (Tutorial::Step) (tutorialShown_.load() & 15);
    p.awake = story_.hasFlag("earth_magic");
    p.dodge = story_.hasFlag("given_dodge");
    p.roll = story_.hasFlag("given_roll");
    return (int) HudUnlock::mask(p);
}

// The story fight that's on ("": none).
std::string Renderer::storyFight() const { return storyBoundTo_ && !hordeMode_ && !dungeon_.inside ? story_.encounterId() : ""; }

// Why a spell just set won't cast yet ("": it will).
std::string Renderer::magicNote() const {
    if (!storyBoundTo_ || !story_.magicHeld()) return "";
    return story_.collared() ? "your collar holds your magic until it breaks" : "your magic hasn't woken yet";
}

std::string Renderer::getQuickSpell() const {
    if (!player_ || !player_->mageHands() || (storyBoundTo_ && story_.magicHeld())) return "";   // the weapon swings (the collar holds magic)
    return player_->getQuickSpell();
}

bool Renderer::areSpellSlotsFull(const std::string& name) {
    return player_ && player_->slotsFullFor(name);
}

bool Renderer::slotReady(int slot) const {
    if (!player_) return false;
    auto names = player_->getEquippedSpells();
    if (slot < 0 || slot >= (int) names.size() || names[slot].empty()) return false;
    if (const Cinematic::Def* c = Cinematic::byName(names[slot])) return canShow(c->id) && (c->rank == 4 ? (ultShown_.load() >> 16 & 1) != 0 : cineCool_[c->id] <= 0.0f);
    const Spell* s = player_->findSpellByName(names[slot]);
    return s && !(storyBoundTo_ && story_.magicHeld()) && player_->canCastSpell(*s);
}

Renderer::SlotWait Renderer::slotWait(int slot) const {
    SlotWait w;
    if (!player_) return w;
    auto names = player_->getEquippedSpells();
    if (slot < 0 || slot >= (int) names.size() || names[slot].empty()) return w;
    if (const Cinematic::Def* c = Cinematic::byName(names[slot])) {
        if (c->rank != 4) { w.left = cineCool_[c->id]; w.total = c->cooldown; }   // (an ultimate waits on kills)
        return w;
    }
    const Spell* s = player_->findSpellByName(names[slot]);
    w.noMana = s && s->tier != SpellTier::ULTIMATE && !player_->canCastSpell(*s);
    return w;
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

std::vector<std::string> Renderer::shopCompare(int kind, int index) {
    if (!player_) return {};
    auto stock = ShopSystem::stock((ShopKind) kind, *player_);
    if (index < 0 || index >= (int) stock.size()) return {};
    auto gear = ShopSystem::makeGear(stock[index]);
    if (!gear) return {};
    auto worn = player_->getEquippedItem(gear->getSlot());
    const ItemStats none{}, &n = gear->getStats();
    const ItemStats& w = worn ? worn->getStats() : none;
    std::vector<std::string> out = {worn ? worn->getName() : ""};
    auto row = [&](const char* label, float a, float b, bool pct = false) {
        if (fabsf(a) < 0.001f && fabsf(b) < 0.001f) return;
        char t[96];
        snprintf(t, sizeof t, "%s|%.3f|%.3f|%d", label, a, b, pct ? 1 : 0);
        out.push_back(t);
    };
    bool hand = gear->getSlot() == Slot::HAND_R || gear->getSlot() == Slot::HAND_L;
    if (hand) row("Damage", n.rawDamage, worn ? w.rawDamage : 0);   // (only what's in hand strikes)
    else row("Defence", n.defense, worn ? w.defense : 0);   // (a weapon's own isn't in the armour total)
    row("Attack", n.attack, worn ? w.attack : 0);
    row("Intelligence", n.intelligence, worn ? w.intelligence : 0);
    row("Constitution", n.constitution, worn ? w.constitution : 0);
    row("Block", n.blockChanceBonus, worn ? w.blockChanceBonus : 0, true);
    return out;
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
    // Elite modifiers go before the name: "Swift Ironhide Orc Raider" (docs/ENEMY_ROLES.md).
    std::string title = currentMonster_ ? currentMonster_->affixTitle() : "";
    if (currentMonster_ && !currentMonster_->getName().empty()) return title.empty() ? currentMonster_->getName() : title + " " + currentMonster_->getName();
    std::string base = monsterBaseName();
    return title.empty() ? base : title + " " + base;
}

std::string Renderer::monsterBaseName() const {
    switch (currentMonsterRace_) {
        case MonsterRace::ORC:        return "Orc Raider";
        case MonsterRace::LIZARD_MEN: return "Lizardkin Raider";
        case MonsterRace::FROST_TROLL: return "Frost Troll";
        case MonsterRace::BOG_LIZARD: return "Bog Lizardman";
        case MonsterRace::BOUDA:      return "Bouda Slaver";
        case MonsterRace::KOBOLD:     return "Kobold";
        case MonsterRace::WEREWOLF:   return "Werewolf";
        case MonsterRace::WOLF:       return "Wolf";
        case MonsterRace::BEAST_MEN:  return "Beastkin Skirmisher";
        case MonsterRace::DEMON:      return "Demon Enforcer";
        case MonsterRace::ANGELIC:    return "Celestial Guardian";
        case MonsterRace::FALLEN:
            return currentMonster_ && currentMonster_->getMonsterClass() >= MonsterClass::GENERAL && sythaelSkeletalModel_
                   ? "Sythael, General of the Fallen" : "Fallen";
        default: return "Rift Invader";
    }
}

// ---------------------------------------------------------------------------
// The player's settlement (docs/SETTLEMENT.md). The rules are in TownSystem.h
// and Character; this is the text for the Kotlin screen and the plots' gates.
// ---------------------------------------------------------------------------

namespace {
    std::string townDuration(long long seconds) {
        std::stringstream ss;
        if (seconds >= 3600) ss << seconds / 3600 << "h " << (seconds % 3600) / 60 << "m";
        else if (seconds >= 60) ss << seconds / 60 << "m " << seconds % 60 << "s";
        else ss << seconds << "s";
        return ss.str();
    }

    std::string townCostText(const BuildCost& c) {
        std::stringstream ss;
        ss << c.gold << " gold";
        if (c.metalCount > 0) ss << ", " << c.metalCount << " " << Town::metalName(c.metal) << " bars";
        if (c.components > 0) ss << ", " << c.components << " components";
        ss << ". " << townDuration(c.seconds) << " with " << c.people << " builders";
        return ss.str();
    }

    // What a building does at `level`. "(soon)" marks effects that are in
    // the design but not hooked up to their system yet.
    std::string townEffectText(BuildingType t, int level) {
        std::stringstream ss;
        switch (t) {
            case BuildingType::HALL:
                ss << "Room for " << level * Town::kHousesPerHallLevel << " houses and " << level * Town::kFarmsPerHallLevel
                   << " farms; other buildings up to level " << level;
                if (level >= 3) ss << "; 2 builds at once";
                ss << "; the Collar Room has " << level * Town::kCollarPegsPerHallLevel << " pegs";
                break;
            case BuildingType::HOUSES:        ss << "Room for " << level * Town::kPopulationPerHouseLevel << " more people"; break;
            case BuildingType::FARM:
                ss << "Work for " << level * Town::kFarmersPerFarm << " farmers, who feed "
                   << (int)(level * Town::kFarmersPerFarm * Town::kFoodPerFarmerHour / Town::kFoodPerPersonHour) << " people";
                break;
            case BuildingType::MINE_WORKS:
                ss << "Finds coal and iron" << (level > 1 ? std::string(", up to ") + Town::metalName(Town::rarestFoundAt(level)) : std::string()) << "; work for "
                   << level * Town::kMinersPerMineLevel << " miners, +" << level * 10 << "% output";
                break;
            case BuildingType::BLACKSMITH: {
                MetalType best = MetalType::STEEL;
                for (int i = 0; i < Town::kSmeltRecipeCount; ++i)
                    if (Town::smeltRecipe(i).blacksmithLevel <= level) best = Town::smeltRecipe(i).ingot;
                ss << "Smelter and forge. Smelts up to " << Town::metalName(best);
                if (level > 1) {
                    char b[96];
                    snprintf(b, sizeof b, ". Every craft +%.1f%% chance, +%d%% Smithing XP", Town::forgeChanceBonus(level) * 100.0f, (int) roundf((Town::forgeXpMult(level) - 1.0f) * 100.0f));
                    ss << b;
                }
                break;
            }
            case BuildingType::TRADER_HUT:    ss << "The market in town. Food sells at +" << level * 10 << "%"; break;
            case BuildingType::STOREHOUSE:    ss << "Holds " << level * (int)Town::kFoodCapPerStoreLevel << " more food. Stash (soon)"; break;
            case BuildingType::HEALER_TENT:   ss << "Free healing in town"; break;
            case BuildingType::WAR_ROOM:      ss << Town::missionSlots(level) << " squad missions out at once"; break;
            case BuildingType::TRAINING_YARD: ss << "+" << Town::rosterBonus(level) << (level == 1 ? " fighter" : " fighters") << " in a battle's roster"; break;
            case BuildingType::COLLAR_WALL:   ss << "A room of the Hall: +1% XP for each name on the wall, up to " << level * Town::kCollarPegsPerHallLevel << "%"; break;
            case BuildingType::RESEARCH_HALL: ss << "Researchers: " << Research::Lab::open(level, false, authority().config()) << " (a third with the permanent unlock)"; break;
            default: break;
        }
        return ss.str();
    }
}

bool Renderer::settlementUnlocked() {
    return player_ && story_.questDone("a1_break");
}

// "town:founded", "town:L:<building>:<level>", "town:B:<building>" (Settlement::detail::freeGround).
bool Renderer::townGate(const std::string& id) {
    if (!player_) return false;
    const Town& town = player_->getTown();
    if (id == "town:founded") return town.founded();
    if (id.size() < 8 || !town.founded()) return false;
    int building = atoi(id.c_str() + 7);
    if (building < 0 || building >= Town::kBuildingCount) return false;
    if (id[5] == 'B') return town.isBuilding((BuildingType) building);
    if (id[5] == 'R') {
        auto c = id.find(':', 7);
        return c != std::string::npos && town.isBuilding((BuildingType) building) &&
               town.level((BuildingType) building) + 1 == atoi(id.c_str() + c + 1);
    }
    auto colon = id.find(':', 7);
    return id[5] == 'L' && colon != std::string::npos && town.level((BuildingType) building) >= atoi(id.c_str() + colon + 1);
}

float Renderer::townRise(const std::string& id) {
    if (!player_ || id.size() < 8) return 1.0f;
    int building = atoi(id.c_str() + 7);
    if (building < 0 || building >= Town::kBuildingCount) return 1.0f;
    return player_->getTown().buildFraction((BuildingType) building);
}

void Renderer::drawTownWorkers(const float* viewProj) {
    if (!player_ || indoors() || story_.zone() != StoryData::kSteppe) return;
    const Town& town = player_->getTown();
    if (!town.founded()) return;
    int builds = 0;
    for (int b = 0; b < Town::kBuildingCount; ++b) builds += town.isBuilding((BuildingType) b) ? 1 : 0;
    if (builds == 0) return;
    workerClock_ += frameDeltaTime_;
    const int crew = std::min(3, town.labour(Town::BUILDERS) / builds + (town.labour(Town::BUILDERS) % builds ? 1 : 0));
    if (crew <= 0) return;   // no builders: the work stands still
    constexpr float kWorkerDrawDistance = 48.0f;
    const Vector4 tint = {1, 1, 1, 1};
    int k = 0;
    for (int b = 0; b < Town::kBuildingCount; ++b) {
        auto t = (BuildingType) b;
        if (!town.isBuilding(t)) continue;
        // The one going up: a counted building's n-th piece, or the plot.
        TownPlot o = Town::counted(t) ? Town::plotOf(t, town.level(t)) : Town::plot(t);
        float dx = o.x - playerPos_.x, dz = o.z - playerPos_.z;
        if (dx * dx + dz * dz > kWorkerDrawDistance * kWorkerDrawDistance) { k += crew; continue; }
        // At the plot's edge on the Hall's side (a cottage's or a field's half-plot nearer in).
        const float reach = Town::counted(t) ? 3.6f : 5.6f;
        const float toHall = atan2f(Town::kCentreX - o.x, Town::kCentreZ - o.z);
        const float base = b == (int) BuildingType::HALL ? 3.14159265f : toHall;
        for (int w = 0; w < crew; ++w, ++k) {
            bool female = k % 3 == 1;
            const SkeletalModel* skel = playerSkeletalFor(female);
            if (!skel) continue;
            float a = base + (w - (crew - 1) * 0.5f) * 0.7f;
            Vector3 pos = {o.x + reach * sinf(a), 0.0f, o.z + reach * cosf(a)};
            pos.y = groundHeight(pos.x, pos.z);
            Vector3 rot = {0, atan2f(o.x - pos.x, o.z - pos.z) * 57.2957795f, 0};
            CharacterAnimState st;
            st.clip = st.idleClip = "ax_beard_chop";   // the mining swing (Simulation::kMineClip)
            st.time = workerClock_ * (0.9f + 0.07f * (k % 4)) + 0.61f * k;
            const auto& heads = playerHeads_[female ? 1 : 0];
            const HeadPreset* head = heads.empty() ? nullptr : &heads[(size_t) (k + 2) % heads.size()];
            const bool nearCam = figureNear(pos);   // close to the camera: the full pieces
            if (head && !head->model) head = nullptr;
            uint32_t hide = head ? 1u << kHeadCoverBit : 0u;
            const SkeletalModel* gear[4];
            int gearN = 0;
            for (const auto& g : playerGear_)   // working clothes: shirt and trousers
                if (g.set == "under" && g.body == (female ? 1 : 0) && g.model && gearN < 3 && (g.slot == Slot::TORSO || g.slot == Slot::LEG_L)) {
                    gear[gearN++] = g.lod && !nearCam ? g.lod.get() : g.model.get();
                    hide |= 1u << g.coverBit;
                }
            if (head) gear[gearN++] = head->lod && !nearCam ? head->lod.get() : head->model.get();
            float bs = playerBodyScale();
            Vector3 scale = {bs, bs, bs};
            const SkeletalModel* lodBody = nearCam ? nullptr : female ? allyBodyFemale_.get() : allyBodyMale_.get();
            drawSkinned(*skel, st, viewProj, pos, rot, scale, tint, nullptr, &workerJointMatrices_, hide, nullptr, nullptr, lodBody);
            float modelMatrix[16], mvp[16];
            Utility::buildModelMatrix(modelMatrix, pos, rot, scale);
            Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
            for (int g = 0; g < gearN; ++g)
                gpuSkinner_.draw(*gear[g], gpuBones_, mvp, skel->normOrigin(), skel->normScale(), tint, 0.0f, 0u, nullptr);
            if (pickaxeModel_) drawHeld(*skel, workerJointMatrices_, *pickaxeModel_, &st, "RightHand", viewProj, pos, rot, scale, tint);
        }
    }
}

// ---- The town view and the town's streets and people (docs/SETTLEMENT.md, "The town view") ----

// The eye-of-god view is there on the settlement's ground, out of a fight and the story's scenes.
bool Renderer::townViewAvailable() {
    if (!player_ || inHall_ || indoors() || creatorMode_ || story_.zone() != StoryData::kSteppe) return false;
    // A fight is an enemy engaged: state_ is COMBAT whenever you're out in a zone, the town too, so it hid the
    // TOWN VIEW button everywhere (found 14 Dec 2026).
    if (story_.busy() || story_.inEncounter() || currentMonster_ || isMonsterDying_) return false;
    if (!player_->getTown().founded()) return false;
    float dx = playerPos_.x - Town::kCentreX, dz = playerPos_.z - Town::kCentreZ;
    float r = Town::kSanctuaryRadius + 10.0f;
    return dx * dx + dz * dz < r * r;
}

bool Renderer::townViewOn() { return townView_.load() && townViewAvailable(); }

// One finger pans the town, two pinch the height, a tap opens the plot under it.
bool Renderer::townTouch(int action, int id, float x, float y) {
    if (!townViewOn()) { townPtr_[0] = townPtr_[1] = -1; return false; }
    auto slotOf = [&](int pid) { return townPtr_[0] == pid ? 0 : townPtr_[1] == pid ? 1 : -1; };
    if (action == 0) {
        int s = townPtr_[0] < 0 ? 0 : townPtr_[1] < 0 ? 1 : -1;
        if (s < 0) return true;
        townPtr_[s] = id; townPtrX_[s] = x; townPtrY_[s] = y;
        if (s == 0) { townDownX_ = x; townDownY_ = y; townDragged_ = false; }
        if (townPtr_[0] >= 0 && townPtr_[1] >= 0) {
            townPinch0_ = std::max(1.0f, hypotf(townPtrX_[0] - townPtrX_[1], townPtrY_[0] - townPtrY_[1]));
            townZoom0_ = townZoom_;
            townDragged_ = true;   // two fingers never make a tap
        }
        return true;
    }
    if (action == 1) {
        int s = slotOf(id);
        if (s < 0) return true;
        float lx = townPtrX_[s], ly = townPtrY_[s];
        townPtrX_[s] = x; townPtrY_[s] = y;
        if (townPtr_[0] >= 0 && townPtr_[1] >= 0) {
            float d = std::max(1.0f, hypotf(townPtrX_[0] - townPtrX_[1], townPtrY_[0] - townPtrY_[1]));
            townZoom_ = std::clamp(townZoom0_ * townPinch0_ / d, 10.0f, 55.0f);
            return true;
        }
        if (fabsf(x - townDownX_) + fabsf(y - townDownY_) > 18.0f) townDragged_ = true;
        if (!townDragged_) return true;
        // The ground follows the finger. Flat view: every pixel is the same metres across; up the
        // screen the ground is foreshortened by the 30 degree tilt (1 / sin 30 = twice as far).
        float winH = std::max(1.0f, height_ * surfaceToWindow());
        float perPx = 2.0f * townZoom_ / winH;
        TownAxes ax = townAxes();
        float hl = std::max(1e-3f, sqrtf(ax.fwd.x * ax.fwd.x + ax.fwd.z * ax.fwd.z));
        float depth = perPx / sinf(kTownPitch * 3.14159f / 180.0f);
        townFocus_.x += -(x - lx) * perPx * ax.right.x + (y - ly) * depth * ax.fwd.x / hl;
        townFocus_.z += -(x - lx) * perPx * ax.right.z + (y - ly) * depth * ax.fwd.z / hl;
        float fx = townFocus_.x - Town::kCentreX, fz = townFocus_.z - Town::kCentreZ;
        float r = sqrtf(fx * fx + fz * fz), kMax = 110.0f;
        if (r > kMax) { townFocus_.x = Town::kCentreX + fx * kMax / r; townFocus_.z = Town::kCentreZ + fz * kMax / r; }
        return true;
    }
    if (id < 0) { townPtr_[0] = townPtr_[1] = -1; return true; }
    int s = slotOf(id);
    if (s < 0) return true;
    bool tap = s == 0 && townPtr_[1] < 0 && !townDragged_ && action == 2;
    townPtr_[s] = -1;
    if (s == 0 && townPtr_[1] >= 0) {   // the second finger carries on as the pan
        townPtr_[0] = townPtr_[1]; townPtrX_[0] = townPtrX_[1]; townPtrY_[0] = townPtrY_[1];
        townPtr_[1] = -1;
    }
    if (tap) {
        int plot = townPlotAt(townDownX_, townDownY_);
        if (plot >= 0) townPick_.store(plot);
    }
    return true;
}

// The view's axes: forward down the diagonal at kTownPitch, right along the ground, up on the screen.
Renderer::TownAxes Renderer::townAxes() const {
    float yaw = (45.0f + townYaw_) * 3.14159265f / 180.0f, p = kTownPitch * 3.14159265f / 180.0f;
    // Yaw 0 looks from the south-east (+x +z) to the north-west, Caesar's corner-on view.
    Vector3 fwd = {-sinf(yaw) * cosf(p), -sinf(p), -cosf(yaw) * cosf(p)};
    Vector3 right = {cosf(yaw), 0.0f, -sinf(yaw)};   // fwd x up, along the ground
    Vector3 up = {right.y * fwd.z - right.z * fwd.y, right.z * fwd.x - right.x * fwd.z, right.x * fwd.y - right.y * fwd.x};
    return {fwd, right, up};
}

// The plot under a point on the screen (window pixels). The view is flat: every pixel's ray
// runs the same way, from its own spot on the screen's plane.
int Renderer::townPlotAt(float wx, float wy) {
    float winW = std::max(1.0f, width_ * surfaceToWindow()), winH = std::max(1.0f, height_ * surfaceToWindow());
    float nx = 2.0f * wx / winW - 1.0f, ny = 1.0f - 2.0f * wy / winH;
    Vector3 eye = lastCamEye_, at = cameraFocus_;
    TownAxes ax = townAxes();
    float hh = townZoom_, hw = townZoom_ * winW / winH;
    Vector3 o = {eye.x + ax.right.x * nx * hw + ax.up.x * ny * hh,
                 eye.y + ax.right.y * nx * hw + ax.up.y * ny * hh,
                 eye.z + ax.right.z * nx * hw + ax.up.z * ny * hh};
    Vector3 dir = ax.fwd;
    if (dir.y > -1e-3f) return -1;
    // To the ground's height under the focus, then once more at the height there (a slope).
    float k = (at.y - o.y) / dir.y;
    float gx = o.x + dir.x * k, gz = o.z + dir.z * k;
    k = (groundHeight(gx, gz) - o.y) / dir.y;
    gx = o.x + dir.x * k; gz = o.z + dir.z * k;
    // The grid cell it lands in, and the building that has that cell.
    Town::Cell c = {(int) lroundf((gx - Town::kCentreX) / Town::kCell), (int) lroundf((gz - Town::kCentreZ) / Town::kCell)};
    TownPlot centre = Town::cellAt(c);
    if (fabsf(gx - centre.x) > Town::kCell * 0.5f || fabsf(gz - centre.z) > Town::kCell * 0.5f) return -1;
    for (auto h : Town::kHouseCells) if (h.x == c.x && h.z == c.z) return (int) BuildingType::HOUSES;
    for (auto f : Town::kFieldCells) if (f.x == c.x && f.z == c.z) return (int) BuildingType::FARM;
    for (int b = 0; b < Town::kBuildingCount; ++b) {
        if (b == (int) BuildingType::COLLAR_WALL) continue;   // a wing of the Hall: the Hall's cell
        TownPlot p = Town::plot((BuildingType) b);
        if (fabsf(p.x - centre.x) < 1.0f && fabsf(p.z - centre.z) < 1.0f) return b;
    }
    return -1;
}

namespace {
    // The cells with something standing on them: the Hall and every building up, the
    // cottages' and the barn's plots (not the open fields).
    std::vector<Town::Cell> builtCells(const Town& town) {
        std::vector<Town::Cell> cells;
        auto add = [&](TownPlot p) {
            Town::Cell c = {(int) lroundf((p.x - Town::kCentreX) / Town::kCell), (int) lroundf((p.z - Town::kCentreZ) / Town::kCell)};
            for (auto o : cells) if (o.x == c.x && o.z == c.z) return;
            cells.push_back(c);
        };
        for (int b = 0; b < Town::kBuildingCount; ++b) {
            auto t = (BuildingType) b;
            if (t == BuildingType::COLLAR_WALL || town.level(t) <= 0) continue;
            if (t == BuildingType::HOUSES) { for (int n = 0; n < town.level(t); ++n) add(Town::plotOf(t, n)); }
            else add(Town::plot(t));
        }
        return cells;
    }
}

// The streets: the grid lines round every built cell, from the Hall's second level a
// mud path, then cobbles at the third and paved city streets from the fourth.
// Painted into the ground (Terrain::setTownStreets); the ground is rebuilt when they change.
void Renderer::syncTownStreets() {
    std::vector<std::pair<Settlement::Spot, Settlement::Spot>> streets;
    int tier = 0;
    if (player_ && story_.zone() == StoryData::kSteppe && player_->getTown().founded()) {
        const Town& town = player_->getTown();
        tier = std::clamp(town.level(BuildingType::HALL) - 1, 0, 3);
        if (tier > 0) {
            std::vector<std::array<int, 4>> seen;   // edges in half-cells, so they dedupe exactly
            for (auto c : builtCells(town)) {
                int x0 = c.x * 2 - 1, x1 = c.x * 2 + 1, z0 = c.z * 2 - 1, z1 = c.z * 2 + 1;
                std::array<int, 4> edges[4] = {{x0, z0, x1, z0}, {x0, z1, x1, z1}, {x0, z0, x0, z1}, {x1, z0, x1, z1}};
                for (auto e : edges)
                    if (std::find(seen.begin(), seen.end(), e) == seen.end()) seen.push_back(e);
            }
            const float h = Town::kCell * 0.5f;
            for (auto e : seen)
                streets.push_back({{Town::kCentreX + e[0] * h, Town::kCentreZ + e[1] * h},
                                   {Town::kCentreX + e[2] * h, Town::kCentreZ + e[3] * h}});
        }
    }
    std::string key = std::to_string(tier);
    for (const auto& s : streets) key += "|" + std::to_string((int) s.first.x) + "," + std::to_string((int) s.first.z) +
                                         "," + std::to_string((int) s.second.x) + "," + std::to_string((int) s.second.z);
    if (key == townStreetKey_) return;
    bool first = townStreetKey_.empty();
    townStreetKey_ = key;
    Terrain::setTownStreets(streets, tier);
    if (!first && story_.zone() == StoryData::kSteppe && terrain_.ready()) {
        auto t0 = std::chrono::steady_clock::now();
        terrain_.release();
        if (!terrain_.init()) aout << "Terrain unavailable, using the flat ground" << std::endl;
        loadGroundDetail();
        aout << "Town streets (tier " << tier << ", " << streets.size() << " lengths) painted in "
             << std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
    }
}

// The people of the town: walkers going between the built plots by the streets, a
// crowd at the trader's (more with each level of the Trader's Hut). Their number follows
// the population. Drawn like the builders (drawTownWorkers): working clothes, a head.
void Renderer::drawTownsfolk(const float* viewProj) {
    if (!player_ || indoors() || story_.zone() != StoryData::kSteppe) return;
    const Town& town = player_->getTown();
    if (!town.founded()) { townWalkers_.clear(); return; }
    std::vector<Town::Cell> cells = builtCells(town);
    if (cells.empty()) return;
    const float dt = std::min(frameDeltaTime_, 0.1f);
    townClock_ += dt;
    constexpr float kWalkSpeed = 1.35f, kWait = 3.0f, kHalf = Town::kCell * 0.5f;
    const int want = cells.size() > 1 ? std::clamp(town.population() / 3, 2, 12) : 0;
    // The route from one plot's door to another's: out to the street south of the first,
    // along it to the second's west street, up that, and in to its door.
    auto route = [&](Town::Cell a, Town::Cell b) {
        TownPlot pa = Town::cellAt(a), pb = Town::cellAt(b);
        float sideX = pb.x - kHalf;
        std::vector<Vector3> p = {{pa.x, 0, pa.z + 7.0f}, {pa.x, 0, pa.z + kHalf}, {sideX, 0, pa.z + kHalf},
                                  {sideX, 0, pb.z + kHalf}, {pb.x, 0, pb.z + kHalf}, {pb.x, 0, pb.z + 7.0f}};
        for (auto& q : p) q.y = groundHeight(q.x, q.z);
        return p;
    };
    auto pick = [&](int from, int salt) {
        int n = (int) cells.size();
        int to = (int) (Settlement::detail::hash(from * 131 + salt, 77) % (uint32_t) n);
        return to == from ? (to + 1) % n : to;
    };
    while ((int) townWalkers_.size() > want) townWalkers_.pop_back();
    while ((int) townWalkers_.size() < want) {
        TownWalker w;
        int i = (int) townWalkers_.size();
        int from = i % (int) cells.size();
        int to = pick(from, i * 13 + 5);
        w.path = route(cells[(size_t) from], cells[(size_t) to]);
        w.at = to;
        w.leg = (size_t) (i % 4);   // spread along their way, not all at a door
        w.clip = 0.37f * i;
        townWalkers_.push_back(w);
    }
    for (size_t i = 0; i < townWalkers_.size(); ++i) {
        TownWalker& w = townWalkers_[i];
        w.clip += dt;
        if (w.at >= (int) cells.size()) w.at = 0;   // a plot gone (a load): start again from the first
        if (w.wait > 0.0f) {
            w.wait -= dt;
            if (w.wait <= 0.0f) {
                int to = pick(w.at, (int) (townClock_ * 7.0f) + (int) i * 31);
                w.path = route(cells[(size_t) w.at], cells[(size_t) to]);
                w.at = to; w.leg = 0; w.along = 0.0f;
            }
            continue;
        }
        float go = kWalkSpeed * dt;
        while (go > 0.0f && w.leg + 1 < w.path.size()) {
            const Vector3 &a = w.path[w.leg], &b = w.path[w.leg + 1];
            float len = hypotf(b.x - a.x, b.z - a.z);
            if (w.along + go < len) { w.along += go; go = 0.0f; }
            else { go -= len - w.along; w.along = 0.0f; ++w.leg; }
        }
        if (w.leg + 1 >= w.path.size()) w.wait = kWait + (float) (i % 3);
    }
    // Where each one stands this frame, and the crowd at the trader's.
    struct Figure { Vector3 pos; float yaw; bool walking; float clip; int k; };
    std::vector<Figure> figs;
    for (size_t i = 0; i < townWalkers_.size(); ++i) {
        const TownWalker& w = townWalkers_[i];
        if (w.path.empty()) continue;
        Figure f{w.path.back(), 180.0f, false, w.clip, (int) i};
        if (w.wait <= 0.0f && w.leg + 1 < w.path.size()) {
            const Vector3 &a = w.path[w.leg], &b = w.path[w.leg + 1];
            float len = std::max(0.01f, hypotf(b.x - a.x, b.z - a.z)), u = w.along / len;
            // Each keeps to their side of the street (a little right of its line).
            float side = 0.6f + 0.25f * (float) (i % 3);
            float rx = (b.z - a.z) / len, rz = -(b.x - a.x) / len;
            f.pos = {a.x + (b.x - a.x) * u + rx * side, 0.0f, a.z + (b.z - a.z) * u + rz * side};
            f.pos.y = groundHeight(f.pos.x, f.pos.z);
            f.yaw = atan2f(b.x - a.x, b.z - a.z) * 57.2957795f;
            f.walking = true;
        }
        figs.push_back(f);
    }
    if (int market = std::min(8, 2 * town.level(BuildingType::TRADER_HUT)); market > 0) {
        TownPlot tr = Town::plot(BuildingType::TRADER_HUT);
        for (int m = 0; m < market; ++m) {
            float a = 0.9f * m + 0.3f * sinf(townClock_ * 0.05f + m);
            Vector3 pos = {tr.x + 6.5f * sinf(a), 0.0f, tr.z + 8.5f + 2.0f * cosf(a)};
            pos.y = groundHeight(pos.x, pos.z);
            figs.push_back({pos, atan2f(tr.x - pos.x, tr.z - pos.z) * 57.2957795f, false, townClock_ + 1.3f * m, 40 + m});
        }
    }
    // Draw those near enough: by the player when walking, round the focus in the town view.
    const bool top = townViewOn();
    const Vector3 c = top ? cameraFocus_ : playerPos_;
    const float reach = top ? 90.0f : 50.0f;
    const Vector4 tint = {1, 1, 1, 1};
    for (const Figure& f : figs) {
        float dx = f.pos.x - c.x, dz = f.pos.z - c.z;
        if (dx * dx + dz * dz > reach * reach) continue;
        bool female = f.k % 2 == 1;
        const SkeletalModel* skel = playerSkeletalFor(female);
        if (!skel) continue;
        CharacterAnimState st;
        st.clip = f.walking ? "walk" : "idle";
        st.time = f.clip;
        const auto& heads = playerHeads_[female ? 1 : 0];
        const HeadPreset* head = heads.empty() ? nullptr : &heads[(size_t) (f.k * 5 + 1) % heads.size()];
#ifdef RIFTS_PC
        const bool nearCam = figureNear(f.pos);   // the PC's screen shows the light pieces' seams even from above
#else
        const bool nearCam = !top && figureNear(f.pos);   // from above: the light pieces always
#endif
        if (head && !head->model) head = nullptr;
        uint32_t hide = head ? 1u << kHeadCoverBit : 0u;
        const SkeletalModel* gear[4];
        int gearN = 0;
        for (const auto& g : playerGear_)   // everyday clothes: shirt and trousers
            if (g.set == "under" && g.body == (female ? 1 : 0) && g.model && gearN < 3 && (g.slot == Slot::TORSO || g.slot == Slot::LEG_L)) {
                gear[gearN++] = g.lod && !nearCam ? g.lod.get() : g.model.get();
                hide |= 1u << g.coverBit;
            }
        if (head) gear[gearN++] = head->lod && !nearCam ? head->lod.get() : head->model.get();
        float bs = playerBodyScale() * (0.94f + 0.03f * (float) (f.k % 4));
        Vector3 scale = {bs, bs, bs}, rot = {0, f.yaw, 0};
        const SkeletalModel* lodBody = nearCam ? nullptr : female ? allyBodyFemale_.get() : allyBodyMale_.get();
        drawSkinned(*skel, st, viewProj, f.pos, rot, scale, tint, nullptr, &workerJointMatrices_, hide, nullptr, nullptr, lodBody);
        float modelMatrix[16], mvp[16];
        Utility::buildModelMatrix(modelMatrix, f.pos, rot, scale);
        Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
        for (int g = 0; g < gearN; ++g)
            gpuSkinner_.draw(*gear[g], gpuBones_, mvp, skel->normOrigin(), skel->normScale(), tint, 0.0f, 0u, nullptr);
    }
}

// The plot in reach. Before the town is founded there is one: the Hall's,
// where the first stake goes in.
int Renderer::nearbyTownPlot() {
    if (!player_ || inHall_ || story_.zone() != StoryData::kSteppe || story_.busy()) return -1;
    const Town& town = player_->getTown();
    if (!town.founded()) {
        if (!settlementUnlocked()) return -1;
        float dx = playerPos_.x - Town::kCentreX, dz = playerPos_.z - Town::kCentreZ;
        return dx * dx + dz * dz < 7.0f * 7.0f ? (int) BuildingType::HALL : -1;
    }
    const float kReach = 7.0f;   // anywhere on the 12 m plot (the plots are 24 m apart)
    int best = -1;
    float bestDist = kReach * kReach;
    for (int i = 0; i < Town::kBuildingCount; ++i) {
        if (i == (int) BuildingType::COLLAR_WALL) continue;   // a room of the Hall, reached from the Hall
        TownPlot p = Town::plot((BuildingType) i);
        float dx = playerPos_.x - p.x, dz = playerPos_.z - p.z;
        float d = dx * dx + dz * dz;
        // The Hall is a big tent: it's in reach from further off (counted as nearer by its extra 3 m).
        if (i == (int) BuildingType::HALL) d = std::max(0.0f, sqrtf(d) - 3.0f) * std::max(0.0f, sqrtf(d) - 3.0f);
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return best;
}

// The exclusion zones of the zone the player is in (Renderer.h). The camp's
// own sanctuary is kept by updateCamp; a new safe town is one more line here.
std::vector<Renderer::SafeZone> Renderer::safeZones() {
    std::vector<SafeZone> zones;
    zones.push_back({Camp::x(), Camp::z(), Camp::kRadius});
    // The settlement's ground is safe from the day the collar breaks, founded or not:
    // the beasts keep the downs above their den.
    if (player_ && story_.zone() == StoryData::kSteppe && (player_->getTown().founded() || settlementUnlocked()))
        zones.push_back({Town::kCentreX, Town::kCentreZ, Town::kSanctuaryRadius});
    return zones;
}

bool Renderer::inSafeZone(float x, float z, float margin) {
    for (const SafeZone& zone : safeZones()) {
        float dx = x - zone.x, dz = z - zone.z, r = zone.radius + margin;
        if (dx * dx + dz * dz < r * r) return true;
    }
    return false;
}

std::string Renderer::nearbyTownPlotLabel() {
    int plot = nearbyTownPlot();
    if (plot < 0 || !player_) return "";
    if (!player_->getTown().founded()) return "Found a settlement";
    return Town::name((BuildingType) plot);
}

// The HQ's SETTLEMENT button. The town is a place: this takes you there
// (the same jump the debug `goto` makes), to stand just south of the Hall.
std::string Renderer::travelToSettlement() {
    if (!player_) return "No character";
    if (!settlementUnlocked()) return "Break your collar first. Then there's ground above the den to build on.";
    if (story_.zone() != StoryData::kSteppe) return "The settlement is on the Horizon Steppe.";
    if (story_.busy() || story_.inEncounter()) return "Not in the middle of this.";
    if (!inSafePlace()) return "Not while you're fighting.";
    debugTeleportX_.store(Town::kCentreX);
    debugTeleportZ_.store(Town::kCentreZ + 5.5f);
    debugTeleportPending_.store(true);
    return "";
}

std::string Renderer::getSettlementTitle(int plot) {
    if (!player_ || !player_->getTown().founded()) return "FREE GROUND";
    if (plot < 0 || plot >= Town::kBuildingCount) return "SETTLEMENT";
    std::string name = Town::name((BuildingType) plot);
    for (auto& ch : name) ch = (char) toupper(ch);
    return name;
}

std::string Renderer::getSettlementSummary(int plot) {
    if (!player_) return "";
    const Town& town = player_->getTown();
    std::stringstream ss;
    if (!town.founded()) {
        if (settlementUnlocked()) ss << "Good ground, on the downs above the den's head. Water in the ravine, a long view of the host.\n\nDrive the first stake here and it's yours to build.";
        else ss << "Break your collar first. Then there's ground above the den to build on.";
        return ss.str();
    }
    ss << "People: " << town.population() << " of " << town.populationLimit()
       << "\n(houses hold " << town.housing() << ", farms feed " << town.fedByFarms() << ")";
    ss << "\nFarmers " << town.labour(Town::FARMERS) << "  Miners " << town.labour(Town::MINERS)
       << "  Builders " << town.labour(Town::BUILDERS) << "  Idle " << town.idle();
    ss << "\nFood: " << (int)town.food() << "/" << (int)town.foodCap()
       << " (+" << (int)town.foodPerHour() << " / -" << (int)town.foodEatenPerHour() << " an hour)";
    ss << "\n\nGold " << player_->getGold() << "\nComponents " << player_->getComponentCount()
       << "   Coal " << player_->getMetalCount(MetalType::COAL);
    ss << "\nBars:";
    for (int i = 0; i < Town::kMetalTiers; ++i) {
        if ((MetalType)i == MetalType::COAL) continue;
        int count = player_->getMetalCount((MetalType)i);
        if (count > 0 || i == 0) ss << "  " << Town::metalName((MetalType)i) << " " << count;
    }
    ss << "\nOre:";
    for (int i = 0; i < Town::kMetalTiers; ++i) {
        int count = player_->getOreCount((MetalType)i);
        if (count > 0 || i == 0) ss << "  " << Town::metalName((MetalType)i) << " " << count;
    }
    // At the Hall: how the whole town stands. The work itself is done at each plot.
    if (plot == (int) BuildingType::HALL) {
        ss << "\n\nThe town:";
        for (int i = 0; i < Town::kBuildingCount; ++i) {
            BuildingType type = (BuildingType) i;
            if (type == BuildingType::COLLAR_WALL) continue;   // a room of the Hall, not a plot
            ss << "\n" << Town::name(type) << ": ";
            if (Town::counted(type)) ss << town.level(type) << " of " << town.allowed(type);
            else if (town.level(type) > 0) ss << "level " << town.level(type);
            else ss << "an empty plot";
            if (town.isBuilding(type)) {
                long long left = town.secondsLeft(type);
                ss << (left < 0 ? " (building, no builders on it)" : " (building, " + townDuration(left) + ")");
            }
        }
        ss << "\n\nWalk to a plot to build on it.";
    }
    return ss.str();
}

std::vector<std::string> Renderer::getBuildingCard(int plot) {
    std::vector<std::string> rows;
    if (!player_) return rows;
    static const char* kPicture[Town::kBuildingCount] = {"hall", "houses", "farm", "mine", "blacksmith", "trader", "storehouse",
                                                         "healer", "war_room", "training_yard", "collar_wall",
                                                         "war_room"};   // the Research Hall: the War Room's picture until it has its own
    player_->updateTown();
    const Town& town = player_->getTown();
    auto n = [](long long v) { return std::to_string(v); };
    rows.push_back("P|" + n(town.population()) + "|" + n(town.populationLimit()) + "|" + n(town.labour(Town::BUILDERS)) + "|" + n(town.labour(Town::FARMERS))
                   + "|" + n(town.labour(Town::MINERS)) + "|" + n(town.idle()) + "|" + n((int) town.food()) + "|" + n((int) town.foodCap()));
    if (!town.founded()) {
        rows.push_back("B|hall|FREE GROUND|0|1|0|0|0");
        rows.push_back(std::string("E|") + (settlementUnlocked()
            ? "Good ground, on the downs above the den's head. Water in the ravine, a long view of the host.|Drive the first stake here and it's yours to build. Founding is free and raises the Hall."
            : "Break your collar first. Then there's ground above the den to build on.|"));
        rows.push_back("T|0|0|0|0|");
        rows.push_back(std::string("A|") + n(TOWN_FOUND) + "|0|FOUND A SETTLEMENT|" + (settlementUnlocked() ? "1" : "0") + "|");
        return rows;
    }
    if (plot < 0 || plot >= Town::kBuildingCount) return rows;
    BuildingType type = (BuildingType) plot;
    int level = town.level(type);
    bool counted = Town::counted(type), full = level >= Town::maxLevelOf(type);
    std::string name = Town::name(type);
    for (auto& ch : name) ch = (char) toupper(ch);
    rows.push_back(std::string("B|") + kPicture[plot] + "|" + name + "|" + n(level) + "|" + n(Town::maxLevelOf(type)) + "|" + (counted ? "1" : "0")
                   + "|" + n(counted ? town.allowed(type) : 0) + "|1");
    std::string now = level > 0 ? townEffectText(type, level) : std::string("Staked out for the ") + Town::name(type) + ". Nothing stands here yet.";
    std::string next;
    if (!full) next = counted ? (type == BuildingType::HOUSES ? "One more house: room for 5 more people" : "One more farm: work for 2 more farmers")
                              : townEffectText(type, level + 1);
    if (!full && level > 0 && next == now) next = "Nothing new yet: this building's higher levels are still to be designed";
    rows.push_back("E|" + now + "|" + next);
    bool building = town.isBuilding(type);
    long long left = building ? town.secondsLeft(type) : 0;
    rows.push_back(std::string("T|") + (building ? "1" : "0") + "|" + n(left) + "|" + std::to_string(town.buildFraction(type)) + "|" + n(town.labour(Town::BUILDERS))
                   + "|" + (building ? (left < 0 ? std::string("Stopped: no builders. Send some from the Hall") : townDuration(left) + " left") : std::string("")));
    if (!full) {
        BuildCost c = Town::costFor(type, level + 1);
        rows.push_back("C|gold|Gold|" + n(c.gold) + "|" + n(player_->getGold()));
        if (c.metalCount > 0) {
            std::string metal = Town::metalName(c.metal);
            std::string label = metal; label[0] = (char) toupper(label[0]);
            rows.push_back("C|bar_" + metal + "|" + label + " bars|" + n(c.metalCount) + "|" + n(player_->getMetalCount(c.metal)));
        }
        if (c.components > 0) rows.push_back("C|components|Components|" + n(c.components) + "|" + n(player_->getComponentCount()));
        rows.push_back("C|people|Builders|" + n(c.people) + "|" + n(town.labour(Town::BUILDERS)));
        rows.push_back("C|time|Time|" + townDuration((long long) ceilf((float) c.seconds / Town::gTimeScale)) + "|with " + n(c.people) + " builders");
    }
    if (building) rows.push_back("A|" + n(TOWN_CANCEL) + "|" + n(plot) + "|CANCEL THE BUILD|1|");
    else if (full) rows.push_back("A|" + n(TOWN_BUILD) + "|" + n(plot) + "|" + (counted ? "NO ROOM FOR MORE" : "FULLY BUILT") + "|0|");
    else {
        std::string why = player_->whyCannotBuild(type);
        if (why.empty() && town.labour(Town::BUILDERS) == 0) why = "No builders yet: it won't start until the Hall sends some";
        bool ok = player_->whyCannotBuild(type).empty();
        rows.push_back("A|" + n(TOWN_BUILD) + "|" + n(plot) + "|" + (counted ? "BUILD ONE MORE" : level > 0 ? "UPGRADE" : "BUILD") + "|" + (ok ? "1" : "0") + "|" + why);
    }
    return rows;
}

std::vector<std::string> Renderer::getSettlementRows(int plot) {
    std::vector<std::string> rows;
    if (!player_) return rows;
    const Town& town = player_->getTown();
    auto row = [&rows](int action, int arg, const std::string& title, const std::string& body,
                       const std::string& button, bool enabled) {
        rows.push_back(std::to_string(action) + "|" + std::to_string(arg) + "|" + title + "|" + body + "|" + button + "|" + (enabled ? "1" : "0"));
    };

    if (!town.founded()) {
        if (settlementUnlocked()) row(TOWN_FOUND, 0, "Found a settlement", "Raises the Hall on this spot. Free.", "FOUND", true);
        return rows;
    }
    if (plot < 0 || plot >= Town::kBuildingCount) return rows;

    BuildingType type = (BuildingType) plot;
    int level = town.level(type);
    bool counted = Town::counted(type);

    // The building itself: what it does, and the next level (or the next house or farm).
    {
        std::string title, body;
        if (counted) {
            title = std::to_string(level) + " built, room for " + std::to_string(town.allowed(type));
            body = level > 0 ? townEffectText(type, level) : std::string("Staked out for the ") + Town::name(type) + ".";
        } else {
            title = level > 0 ? "Level " + std::to_string(level) : std::string("An empty plot");
            body = level > 0 ? townEffectText(type, level) : std::string("Staked out for the ") + Town::name(type) + ".";
        }
        if (town.isBuilding(type)) {
            long long left = town.secondsLeft(type);
            body += std::string("\n") + (counted ? "Building another: " : "Building level " + std::to_string(level + 1) + ": ");
            body += left < 0 ? std::string("stopped. No builders: send some from the Hall")
                             : townDuration(left) + " left with " + std::to_string(town.labour(Town::BUILDERS)) + " builders";
            row(TOWN_CANCEL, plot, title, body, "CANCEL", true);
        } else if (level >= Town::maxLevelOf(type)) {
            row(TOWN_BUILD, plot, title, body + (counted ? "\nNo room for more" : "\nFully built"), "", false);
        } else {
            std::string why = player_->whyCannotBuild(type);
            if (counted) body += std::string("\nOne more: ") + (type == BuildingType::HOUSES ? "room for 5 more people" : "work for 2 more farmers");
            else body += std::string("\nLevel ") + std::to_string(level + 1) + ": " + townEffectText(type, level + 1);
            body += "\nCost: " + townCostText(Town::costFor(type, level + 1));
            if (!why.empty()) body += "\n" + why;
            else if (town.labour(Town::BUILDERS) == 0) body += "\nNo builders yet: it won't start until the Hall sends some";
            row(TOWN_BUILD, plot, title, body, counted ? "BUILD ONE" : level > 0 ? "UPGRADE" : "BUILD", why.empty());
        }
    }

    // The Hall: where the people are put to work.
    if (type == BuildingType::HALL) {
        static const char* kWhat[Town::JOB_COUNT] = {
            "Grow the food. 2 to a farm; each feeds 3 people.",
            "Dig coal and ore. 4 to a Mine Works level.",
            "Raise the buildings. Without them nothing gets built."};
        for (int job = 0; job < Town::JOB_COUNT; ++job) {
            std::string body = std::string(kWhat[job]) + "\n" + std::to_string(town.labour(job)) + " at work";
            if (job != Town::BUILDERS) body += ", room for " + std::to_string(town.jobCap(job));
            body += ". " + std::to_string(town.idle()) + " idle";
            rows.push_back(std::to_string(TOWN_LABOUR) + "|" + std::to_string(job * 2 + 1) + "|" + Town::jobName(job) + "|" + body + "|+ 1|"
                           + (town.canAssign(job, 1) ? "1" : "0") + "|- 1|" + (town.canAssign(job, -1) ? "1" : "0") + "|" + std::to_string(job * 2));
        }
        // The Collar Room, a room of the Hall (CollarRoomScreen.kt).
        int names = (int) player_->fates().collarWall.size();
        int pct = (int) lroundf((town.collarXpMult(names) - 1.0f) * 100.0f);
        row(TOWN_USE, (int) BuildingType::COLLAR_WALL, "The Collar Room",
            std::to_string(names) + (names == 1 ? " name" : " names") + " on the wall: +" + std::to_string(pct) + "% XP", "ENTER", true);
    }
    if (level < 1) return rows;

    // What a finished building is for.
    if (type == BuildingType::MINE_WORKS) {
        // What the miners at work find an hour. Rarer finds come out
        // slower; rates under 10 an hour show one decimal.
        std::stringstream body;
        body << town.labour(Town::MINERS) << " miners at work, room for " << town.minerCap() << ". The Hall sends them.";
        if (town.labour(Town::MINERS) > 0) {
            body << "\nAn hour:";
            bool first = true;
            for (int i = 0; i < Town::kMineFindCount; ++i) {
                MetalType metal = Town::mineFind(i).metal;
                if (!town.mineOpen(metal)) continue;
                float rate = town.metalPerHour(metal);
                body << (first ? " " : ", ") << Town::metalName(metal) << (metal == MetalType::COAL ? " " : " ore ");
                if (rate >= 10.0f) body << (int)rate;
                else body << (int)rate << "." << (int)(rate * 10.0f) % 10;
                first = false;
            }
        }
        row(TOWN_HIRE_MINER, 0, "The mine", body.str(), "", false);
    }
    if (type == BuildingType::FARM)
        row(TOWN_HIRE_MINER, 0, "The fields", std::to_string(town.labour(Town::FARMERS)) + " farmers at work, room for "
            + std::to_string(town.jobCap(Town::FARMERS)) + ". The Hall sends them.\nFood: +" + std::to_string((int) town.foodPerHour())
            + " an hour, " + std::to_string((int) town.foodEatenPerHour()) + " eaten", "", false);
    if (type == BuildingType::HOUSES)
        row(TOWN_HIRE_MINER, 0, "The people", std::to_string(town.population()) + " live here. The houses hold " + std::to_string(town.housing())
            + " and the farms feed " + std::to_string(town.fedByFarms()) + ": the lower of the two is the limit.\nOne more comes (or goes) every 5 minutes.", "", false);
    if (type == BuildingType::BLACKSMITH) {
        // The smithy (SmithyScreen.kt): the smelter, the counter and the forge are inside.
        row(TOWN_USE, plot, "The smithy", "The smelter turns ore and coal into bars. The forge makes weapons and armour and ranks a weapon up. "
            "The counter buys and sells.", "ENTER", inSafePlace());
    }
    if (type == BuildingType::TRADER_HUT) {
        row(TOWN_USE, plot, "The market", "Buy and sell.", "TRADE", true);
        int food = (int)town.food();
        int gold = (int)(food * town.foodSellPrice());
        row(TOWN_SELL_FOOD, food / 2, "Sell food",
            "Half the town's food (" + std::to_string(food / 2) + ") for " + std::to_string(gold / 2) + " gold",
            "SELL", food >= 2);
    }
    if (type == BuildingType::HEALER_TENT)
        row(TOWN_USE, plot, "The healer", "Health, mana and stamina back to full.", "REST", inSafePlace());
    return rows;
}

// The Collar Room, a room of the Hall (CollarRoomScreen.kt; TownSystem.h's collarXpMult):
// "S|names|pegs|bonus %|hall level|max bonus %", then "N|name" for each name on the wall,
// oldest first.
std::vector<std::string> Renderer::getCollarRoom() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    const Town& town = player_->getTown();
    const auto& wall = player_->fates().collarWall;
    int names = (int) wall.size(), pegs = town.collarPegs();
    int pct = (int) lroundf((town.collarXpMult(names) - 1.0f) * 100.0f);
    int hall = town.founded() ? town.level(BuildingType::HALL) : 0;
    rows.push_back("S|" + std::to_string(names) + "|" + std::to_string(pegs) + "|" + std::to_string(pct) + "|" + std::to_string(hall) + "|" +
                   std::to_string((int) lroundf(Town::kCollarXpPerName * 100.0f * pegs)));
    for (const auto& n : wall) rows.push_back("N|" + n);
    return rows;
}

// The smelter in the smithy: one row per bar the settlement's Blacksmith
// can make, a batch a press. There's no smelter until the Blacksmith is built.
std::vector<std::string> Renderer::getSmelterRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    player_->updateTown();
    const Town& town = player_->getTown();
    int level = town.founded() ? town.level(BuildingType::BLACKSMITH) : 0;
    if (level < 1) {
        rows.push_back("N|There's no smelter here. Build the Blacksmith in your settlement and its smelter turns the mine's ore and coal into bars.");
        return rows;
    }
    int coal = player_->getMetalCount(MetalType::COAL);
    std::string stock = "Blacksmith level " + std::to_string(level) + "  -  Coal " + std::to_string(coal) + "  -  Ore:";
    bool any = false;
    for (int i = 0; i < Town::kMetalTiers; ++i) {
        int n = player_->getOreCount((MetalType) i);
        if (n <= 0) continue;
        stock += std::string(any ? ", " : " ") + Town::metalName((MetalType) i) + " " + std::to_string(n);
        any = true;
    }
    if (!any) stock += " none";
    rows.push_back("H|" + stock);
    for (int i = 0; i < Town::kSmeltRecipeCount; ++i) {
        const Town::SmeltRecipe& r = Town::smeltRecipe(i);
        int ore = player_->getOreCount(r.ore);
        bool open = level >= r.blacksmithLevel;
        int can = town.smeltable(r.ingot, ore, coal, Town::kSmeltBatch);
        std::string name = Town::metalName(r.ingot);
        name[0] = (char) toupper(name[0]);
        std::string body = std::string("1 ") + Town::metalName(r.ore) + " ore and " + std::to_string(r.coalPerIngot) + " coal a bar. You have "
            + std::to_string(ore) + " ore and " + std::to_string(player_->getMetalCount(r.ingot)) + " bars.";
        if (!open) body = "Needs Blacksmith level " + std::to_string(r.blacksmithLevel) + ".";
        rows.push_back("R|" + std::to_string((int) r.ingot) + "|" + name + " bars|" + body + "|"
                       + (can > 0 ? "SMELT " + std::to_string(can) : "SMELT") + "|" + (can > 0 ? "1" : "0"));
    }
    return rows;
}

bool Renderer::settlementAction(int action, int arg) {
    if (!player_) return false;
    bool done = false;
    switch (action) {
        case TOWN_FOUND:      done = settlementUnlocked() && player_->foundSettlement(); break;
        case TOWN_BUILD:      done = arg >= 0 && arg < Town::kBuildingCount && player_->startTownBuild((BuildingType)arg); break;
        case TOWN_CANCEL:     done = arg >= 0 && arg < Town::kBuildingCount && player_->cancelTownBuild((BuildingType)arg); break;
        case TOWN_SELL_FOOD:  done = player_->sellFood(arg) > 0; break;
        case TOWN_LABOUR:     done = arg >= 0 && arg < Town::JOB_COUNT * 2 && player_->assignTownLabour(arg / 2, (arg % 2) ? 1 : -1); break;
        case TOWN_SMELT:      done = arg >= 0 && arg < Town::kMetalTiers && player_->smeltBars((MetalType)arg, Town::kSmeltBatch) > 0; break;
        case TOWN_USE:
            // The forge and the market are Kotlin's screens; the healer is done here.
            if (arg == (int) BuildingType::HEALER_TENT && player_->getTown().level(BuildingType::HEALER_TENT) > 0 && inSafePlace()) {
                player_->restoreAll();
                done = true;
            }
            break;
        default: break;
    }
    if (done) requestAutosave();
    return done;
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
    const auto& active = player_->getActiveMissions();
    const int slots = player_->missionSlots();
    ss << "--- ACTIVE MISSIONS (" << active.size() << "/" << slots << ") ---\n";
    if (active.empty()) ss << "None dispatched.\n";
    for (const auto& am : active) ss << am.mission.name << ": in progress\n";
    ss << "\n--- AVAILABLE ---\n";
    for (const auto& m : ManagementSystem::getAvailableMissions()) {
        bool out = false;
        for (const auto& am : active) out = out || am.mission.name == m.name;
        if (!out) ss << m.name << ": " << m.durationHours << "hr, " << (int)(m.successChance * 100) << "% success\n";
    }
    if ((int) active.size() >= slots) ss << "\nEvery squad is out. Each War Room level sends one more at once.";
    else ss << "\n[TAP TO DISPATCH THE NEXT MISSION]";
    return ss.str();
}

void Renderer::hireIronMiner() {
    if (player_) player_->hireMiner(MetalType::IRON);
}

void Renderer::dispatchFirstMission() {
    if (!player_) return;
    for (int i = 0; i < (int) ManagementSystem::getAvailableMissions().size(); i++)
        if (player_->dispatchMission(i)) return;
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
        ss << "RANK TRIAL OPEN: score " << step->trialScore << " in a dungeon trial (stages back to back) to earn the rank.";
    else
        ss << "Meet every requirement to unlock the rank trial.";
    return ss.str();
}

std::vector<std::string> Renderer::getDungeonRows() {
    std::vector<std::string> out;
    if (!player_) return out;
    const auto* step = player_->nextRankStep();
    out.push_back("P|" + std::to_string(player_->getLevel()) + "|" + (player_->rankTrialUnlocked() ? "1" : "0") + "|" +
                  std::to_string(step ? step->trialScore : 0));
    for (int i = 0; i < Dungeons::count(); ++i) {
        const auto& d = Dungeons::all()[i];
        const auto& p = player_->dungeonProgress(i);
        std::string stars[2];
        for (int t = 0; t < Dungeons::kTiers; ++t)
            for (int s = 0; s < Dungeons::kStages; ++s) stars[t] += (char) ('0' + p.stars[t][s]);
        std::stringstream ss;
        ss << "D|" << i << "|" << d.name << "|" << d.where << "|" << d.about << "|" << d.unlockLevel << "|"
           << (player_->getLevel() >= d.unlockLevel ? 1 : 0) << "|" << p.best[0] << "|" << p.best[1] << "|" << stars[0] << "|" << stars[1]
           << "|" << d.lo << "|" << d.hi;
        out.push_back(ss.str());
    }
    // Rift runs (RiftRuns.h): "R|open?|level open|best|salvage|runs|time limit|why shut",
    // then "L|level|enemy level|current names|current texts (;)|lord|hall" for every open level.
    const Rifts::Progress& rp = player_->rifts();
    bool riftsOpen = riftsUnlocked();
    {
        std::stringstream ss;
        ss << "R|" << (riftsOpen ? 1 : 0) << "|" << rp.open << "|" << rp.best << "|" << rp.salvage << "|" << rp.runs << "|"
           << (int) Rifts::kTimeLimit << "|" << "Opens after the Pens (Act 1), or at level " << Rifts::kOpenAtLevel
           << "|" << Rifts::fuseCost(1) << "|" << Rifts::fuseCost(2);
        out.push_back(ss.str());
    }
    for (int lv = 1; riftsOpen && lv <= rp.open; ++lv) {
        Rifts::Plan pl = Rifts::plan(lv, rp.seed);
        std::string texts;
        for (int i = 0; i < Rifts::kCurrentCount; ++i)
            if (pl.currents & (1u << i)) texts += (texts.empty() ? "" : ";") + std::string(Rifts::current(i).name) + ": " + Rifts::current(i).text;
        std::stringstream ss;
        ss << "L|" << lv << "|" << pl.stage.level << "|" << Rifts::currentNames(pl.currents) << "|" << texts << "|" << pl.lord << "|"
           << (pl.hall == 0 ? "Silo Seven's concrete" : "the wagon vault's stone");
        out.push_back(ss.str());
    }
    return out;
}

// Rift runs open once Act 1's Pens are done (the resistance's work beyond the camp), or at level 10
// for a character outside the story (test modes).
bool Renderer::riftsUnlocked() const {
    if (!player_) return false;
    return story_.questDone("a1_pens") || player_->getLevel() >= Rifts::kOpenAtLevel || debugRiftsOpen_;
}

// Salvage fused into a mana stone (RiftRuns.h fuseCost): 1 Uncommon, 2 Rare.
std::string Renderer::fuseRiftSalvage(int rank) {
    if (!player_) return "";
    rank = std::clamp(rank, 1, 2);
    int cost = Rifts::fuseCost(rank);
    Rifts::Progress& rp = player_->rifts();
    if (rp.salvage < cost) return "Not enough salvage (" + std::to_string(rp.salvage) + " of " + std::to_string(cost) + ")";
    rp.salvage -= cost;
    player_->grantManaStone((ManaStoneRank) rank, 1);
    requestAutosave();
    aout << "RIFT: fused " << cost << " salvage into a " << (rank == 2 ? "Rare" : "Uncommon") << " mana stone" << std::endl;
    return std::string("Fused into a ") + (rank == 2 ? "Rare" : "Uncommon") + " mana stone";
}

std::vector<std::string> Renderer::getBoardRows() {
    std::vector<std::string> out;
    if (!player_) return out;
    player_->boardRoll();
    const Board::State& b = player_->board();
    std::stringstream h;
    h << "H|" << Board::secondsLeftToday() << "|" << Board::secondsLeftThisWeek() << "|" << b.streak << "|"
      << (b.dailyChest ? 1 : 0) << "|" << (b.weeklyChest ? 1 : 0);
    out.push_back(h.str());
    for (int g = 0; g < 2; ++g) {
        const Board::Slot (&slots)[3] = g == 0 ? b.daily : b.weekly;
        for (const auto& s : slots) {
            std::stringstream ss;
            ss << "T|" << g << "|" << Board::State::text(s, g == 1) << "|" << s.progress << "|" << s.target << "|" << (s.done ? 1 : 0) << "|" << s.task;
            out.push_back(ss.str());
        }
    }
    return out;
}

std::vector<std::string> Renderer::takeBoardCelebrations() {
    std::vector<std::string> out;
    if (!player_) return out;
    for (const auto& c : player_->takeBoardCelebrations()) out.push_back(std::to_string(c.kind) + "|" + c.title + "|" + c.rewards);
    return out;
}

std::string Renderer::objectiveText() const {
    if (!player_) return "";
    if (rankTrialActive_)
        return "RANK TRIAL - stage " + std::to_string(dungeon_.stage + dungeon_.extra) + " - score " + std::to_string(trialScore_) + " / " + std::to_string(trialTarget_);
    if (trialResultTimer_ > 0.0f) return trialResult_;
    if (hudFlashTimer_.load() > 0.0f && hudFlash_.load() == 7) return dungeon_.rift > 0 ? "The Tear-Lord calls through the rift!" : "The boss calls for help!";
    if (hudFlashTimer_.load() > 0.0f && hudFlash_.load() == 8) return "Out of time. The rift won't push - close it anyway";
    if (dungeon_.on) {
        const auto& d = Dungeons::all()[dungeon_.dungeon];
        int t = (int) dungeon_.time;
        char buf[160];
        if (dungeon_.rift > 0) {   // a rift run: the clock counts down, then the lord
            int left = (int) Rifts::kTimeLimit - t;
            if (left >= 0)
                snprintf(buf, sizeof(buf), "Rift %d - room %d/%d - %d:%02d left", dungeon_.rift, std::max(1, dungeon_.pull),
                         (int) dungeon_.plan.pulls.size(), left / 60, left % 60);
            else
                snprintf(buf, sizeof(buf), "Rift %d - out of time: close it anyway - room %d/%d", dungeon_.rift, std::max(1, dungeon_.pull),
                         (int) dungeon_.plan.pulls.size());
        } else if (dungeon_.territory >= 0 && dungeon_.territory < Territory::count())   // a territory battle
            snprintf(buf, sizeof(buf), "%s %s - wave %d/%d - %d:%02d", dungeon_.defend ? "Hold" : "Take",
                     Territory::all()[dungeon_.territory].name.c_str(), std::max(1, dungeon_.pull), (int) dungeon_.plan.pulls.size(), t / 60, t % 60);
        else
            snprintf(buf, sizeof(buf), "%s%s - stage %d - pull %d/%d - %d:%02d", d.name, dungeon_.tier ? " (Hard)" : "", dungeon_.stage,
                     std::max(1, dungeon_.pull), (int) dungeon_.plan.pulls.size(), t / 60, t % 60);
        return buf;
    }
    if (dungeon_.inside) return dungeon_.rift > 0 ? "The rift is closed. Leave, or open another" : "Stage over. Leave, or go on";
    if (hudFlashTimer_.load() > 0.0f) {
        switch (hudFlash_.load()) {
            case 1: return "No magic in you. Not yet";
            case 2: return "The collar drinks it";
            case 3: return "Your magic is awake";
            case 4: return "The beasts cover you";
            case 5: return "You fell back. Try again from the beacon";
            case 6: return mineNotice();
            case 9: return "Out of mana";
        }
    }
    if (std::string fight = story_.encounterName(); !fight.empty()) return fight;
    std::string quest = player_->getQuestManager().getActiveObjectiveText();
    if (!quest.empty()) return quest;
    if (std::string hint = story_.hint(); !hint.empty()) return hint;
    if (story_.bound() && story_.hasFlag("demo_end_seen")) return "Act 1 complete. Act 2 is coming";
    if (story_.bound()) return "Explore the steppe";   // the story's zones have no order contracts
    if (player_->rankTrialUnlocked()) return "Rank trial ready - Dungeon Stages";
    return player_->getContractText();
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
    // name|level|cap|branch|tier|prerequisite|xpProgressPercent|unlocked|tierName|why it's locked|the tree's mastery %|mastery it needs %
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
            bool unlocked = player->isSkillOpen(node);
            auto L = [&](const std::string& n) { return player->getSkillLevel(n); };
            int have = (int) (SkillTreeData::masteryOf(SkillTreeData::treeOf(node.name), L) * 100.0f + 0.05f), need = (int) lroundf(SkillTreeData::masteryNeeded(node) * 100.0f);
            std::string why;
            if (!unlocked && prereq) {
                int level5 = SkillTreeData::prerequisiteLevelOf(*prereq);
                if (node.utility) why = "Locked - master the rank before it";
                else {
                    bool low = player->getSkillLevel(prereq->name) < level5;
                    if (low) why = std::string("raise ") + prereq->name + " to " + std::to_string(level5);
                    if (have < need) why += (low ? " and reach " : "reach ") + std::to_string(need) + "% mastery of this tree (now " + std::to_string(have) + "%)";
                    why = "Locked - " + why;
                }
            }
            float xpProgress = 0.0f;
            if (player->getSkills().count(node.name)) xpProgress = player->getSkills().at(node.name)->getXPProgress();

            std::stringstream ss;
            ss << node.name << "|" << level << "|" << SkillTreeData::capOf(node)
               << "|" << (int)node.branch << "|" << node.tier << "|" << node.prerequisite
               << "|" << (int)(xpProgress * 100.0f) << "|" << (unlocked ? 1 : 0)
               << "|" << tierNames[node.tier] << "|" << why << "|" << have << "|" << need;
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
    if (const auto* c = HiddenMagic::comboNamed(treeId)) {   // hidden magic: shown once woken
        auto L = [this](const std::string& n) { return player_->getSkillLevel(n); };
        if (!HiddenMagic::awake(*c, L)) return {};
        return buildTreeInfoLines(player_.get(), HiddenMagic::nodes(c->element), TreeKind::ELEMENT);
    }
    if (treeId == "One-Handed") return buildTreeInfoLines(player_.get(), kOneHandedTree, TreeKind::WEAPON);
    if (treeId == "Two-Handed") return buildTreeInfoLines(player_.get(), kTwoHandedTree, TreeKind::WEAPON);
    if (treeId == "Ranged")     return buildTreeInfoLines(player_.get(), kRangedTree, TreeKind::WEAPON);
    if (treeId == "Shield")     return buildTreeInfoLines(player_.get(), kShieldTree, TreeKind::WEAPON);
    if (treeId == "Smithing")       return buildTreeInfoLines(player_.get(), kSmithingTree, TreeKind::UTILITY);
    if (treeId == "Mining")         return buildTreeInfoLines(player_.get(), kMiningTree, TreeKind::UTILITY);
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
    if (treeId == "Herbalism")      return buildTreeInfoLines(player_.get(), kHerbalismTree, TreeKind::UTILITY);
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

namespace {   // defined with the forge, below
    ForgeCraft::Smith smithOf(const Character& c, std::vector<std::string>& names);
    std::string smithNeeds(MetalType metal);
}

std::string Renderer::getForgeWeaponInfo() {
    if (!player_) return "No weapon equipped|0|0";
    auto weapon = player_->getEquippedItem(Slot::HAND_R);
    if (!weapon) return "No weapon equipped|0|0";
    std::stringstream ss;
    ss << weapon->getName() << "|" << (int)weapon->getStats().rawDamage << "|" << (int)weapon->getStats().defense;

    // 4th and 5th parts: the rank-up line for the forge screen, and its gold cost.
    int tier = weapon->getTemperTier(), rank = weapon->getTemperRank();
    std::string metal = Town::metalName(Tempering::tierMetal(tier));
    metal[0] = (char)toupper(metal[0]);
    ss << "|" << metal << " rank " << rank << " of " << Tempering::kMaxRank;
    if (Tempering::fullyTempered(tier, rank)) {
        ss << "  -  fully ranked|0";
        return ss.str();
    }
    std::vector<std::string> names;
    ForgeCraft::Smith forgeSmith = smithOf(*player_, names);
    int smith = Tempering::smithTen(forgeSmith.level);
    Tempering::AttemptCost cost = Tempering::attemptCost(tier);
    ss << "\nAttempt " << (weapon->getTemperFails() + 1) << " of " << Tempering::maxAttempts(rank);
    if (weapon->getTemperFails() + 1 >= Tempering::maxAttempts(rank)) ss << " (guaranteed)";
    else ss << ", about " << (int)(Tempering::successChance(smith, player_->getLuckLevel(), tier, rank, 0, player_->getTown().forgeChanceBonus()) * 100.0f + 0.5f) << "% (better stones help)\nStrike it yourself and your blows move that: up to +" << (int)(Tempering::kStrikeBonusMax * 100.0f + 0.5f) << "% for good ones, less for poor ones";
    ss << "\nEach attempt: " << cost.metalCount << " " << Town::metalName(cost.metal) << " bars";
    if (cost.ironCount > 0) ss << ", " << cost.ironCount << " iron";
    if (cost.coal > 0) ss << ", " << cost.coal << " coal";
    ss << ", " << cost.manaStones << " mana stone, " << cost.gold << " gold";
    if (!Tempering::smithCanWork(tier, forgeSmith.rank)) ss << "\n" << smithNeeds(cost.metal);
    ss << "|" << cost.gold;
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
    if (player_->getGold() < goldCost || !authority().requestCraft(1)) return false;   // (the daily craft cap)
    if (!player_->spendGold(goldCost, "forge")) return false;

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
        s.level = std::max(1, sum - ((int) s.nodeLevels.size() - 1));
        s.rank = SmithPerks::rankHeld(s.nodeLevels, SkillTreeData::kUtilityTierCaps);
        s.luck = c.getAttributeValue(Attribute::LUCK);
        SmithPerks::Set perks = SmithPerks::of(s.nodeLevels);
        s.spot = perks.spot(); s.cool = perks.cool(); s.critMult = perks.critMult();
        s.salvage = perks.has[SmithPerks::SALVAGE];
        // Enchanting's Fortune and Keen Runes (UtilityPerks.h) on what the smith forges.
        s.rangeMult = perks.rangeMult() * c.perks().enchantRange(); s.luckBonus = perks.luckBonus();
        s.durabilityMult = perks.durabilityMult() * c.perks().enchantDurability(); s.goldMult = perks.goldMult();
        s.forgeBonus = c.getTown().forgeChanceBonus();
        s.strength = c.getAttributeValue(Attribute::ATTACK);
        s.dexterity = c.getAttributeValue(Attribute::DEXTERITY);
        s.forgeLevel = c.getTown().founded() ? c.getTown().level(BuildingType::BLACKSMITH) : 0;
        return s;
    }
    // What the settlement's forge adds at its level, for the forge's screens ("" when nothing).
    std::string forgeLevelNote(const Character& c) {
        const Town& town = c.getTown();
        float chance = town.forgeChanceBonus(), xp = town.forgeXpMult() - 1.0f;
        if (chance <= 0.0f && xp <= 0.0f) return "";
        char b[96];
        snprintf(b, sizeof b, "Forge level %d: +%.1f%% chance, +%d%% Smithing XP", town.level(BuildingType::BLACKSMITH), chance * 100.0f, (int) roundf(xp * 100.0f));
        return b;
    }
    const char* smithTierName(const ForgeCraft::Smith& s) {
        return SkillTreeData::kUtilityTierNames[std::clamp(s.rank, 0, SkillTreeData::kUtilityTierCount - 1)];
    }
    // Why a smith can't work a metal: the lowest rank that can at least reach for it.
    std::string smithNeeds(MetalType metal) {
        std::string name = Materials::getProperties(metal).name;
        int rank = std::clamp((int) metal - 1, 0, SkillTreeData::kUtilityTierCount - 1);
        const char* r = SkillTreeData::kUtilityTierNames[rank];
        return name + " is beyond you: it takes " + (r[0] == 'A' ? "an " : "a ") + r + " blacksmith at least";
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
        {
            auto whole = [](float v) { return std::to_string((int) lroundf(v * 100.0f)) + "%"; };
            float base = it->baseCrit(), added = it->addedCrit();
            if (base + added >= 0.005f)
                traits = "Critical hits +" + whole(base + added) + (added < 0.005f ? " (this kind of weapon)" :
                         std::string(" (") + (base >= 0.005f ? "weapon " + whole(base) + ", smith's work " + whole(added) : std::string("smith's work")) + ")");
        }
        for (std::string a : it->getMagicAttributes()) {
            if (size_t at = a.find("hit chance"); at != std::string::npos) a.replace(at, 10, "critical hits");   // (a rank-up from before)
            traits += (traits.empty() ? "" : ";") + a;
        }
        if (int lg = it->getLegend()) {   // Legendary.h
            std::string line = std::string("Legendary: ") + Legend::def(lg).text;
            if (it->giftsLeft() == 1) line += " (can be given to another character once)";
            else if (it->giftsLeft() == 0) line += " (bound)";
            traits = line + (traits.empty() ? "" : ";") + traits;
        }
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
        for (std::string a : it->getMagicAttributes()) {
            if (size_t at = a.find("hit chance"); at != std::string::npos) a.replace(at, 10, "critical hits");
            traits.push_back(a + "  (" + it->getName() + ")");
        }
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

// The smithy's Keen Edge: a blacksmith works critical chance into a piece you own (Cameron, 17 Dec 2026: "you just need
// the blacksmith skill plus luck plus the same level of mana stone ... Luck bonus is always able to break material and
// skill limits"). The smith's skill and the stone each set a limit, and the work comes out at 60-100% of the lower one.
// Luck's bonus goes on top, past either. Nothing passes the piece's own cap (Item::critCap), and the better of the old
// work and the new is kept.
namespace {
    constexpr int kWornIndex = 1000;   // a worn piece's index: this and its slot; under it, its place in the pack
    constexpr float kEdgeStoneLimit[4] = {0.05f, 0.10f, 0.15f, 0.20f};   // Common .. Legendary
    constexpr int kEdgeGold[4] = {100, 300, 800, 2000};
    constexpr float kEdgeLuck = 0.005f;                                  // at most, a point of Luck; at least half that
    const char* const kEdgeStone[4] = {"Common", "Uncommon", "Rare", "Legendary"};
    float edgeSkillLimit(int level) { return 0.05f + 0.15f * (float) std::clamp(level - 1, 0, 99) / 99.0f; }   // Smithing 1 .. 100
    float edgeWhole(float v) { return roundf(v * 100.0f) / 100.0f; }     // (to whole percents, as it's shown)
    struct EdgeOdds { float lo, hi, cap; };   // what the work can come to, luck and all
    EdgeOdds edgeOdds(const ForgeCraft::Smith& s, int stone, bool mythical) {
        float cap = Item::critCap(mythical), scale = cap / Item::critCap(false);   // (a mythical takes all of it deeper)
        float limit = std::min(edgeSkillLimit(s.level), kEdgeStoneLimit[stone]) * scale, luck = kEdgeLuck * (float) s.luck;
        return {edgeWhole(std::min(cap, 0.6f * limit + 0.5f * luck)), edgeWhole(std::min(cap, limit + luck)), cap};
    }
    std::string wholePct(float v) { return std::to_string((int) lroundf(v * 100.0f)); }
}

std::shared_ptr<Item> Renderer::edgePiece(int index) const {
    if (!player_ || index < 0) return nullptr;
    if (index >= kWornIndex) return player_->getEquippedItem((Slot) (index - kWornIndex));
    const auto& inv = player_->getInventory();
    return index < (int) inv.size() ? inv[index] : nullptr;
}

// "Smithing level|the skill's limit %|Luck|Luck's bonus at most %", then each stone's "name|limit %|held|gold"
std::vector<std::string> Renderer::critEdgeSmith() {
    std::vector<std::string> out, names;
    if (!player_) return out;
    auto s = smithOf(*player_, names);
    out.push_back(std::to_string(s.level) + "|" + wholePct(edgeSkillLimit(s.level)) + "|" + std::to_string(s.luck) + "|" + wholePct(kEdgeLuck * (float) s.luck));
    for (int k = 0; k < 4; k++)
        out.push_back(std::string(kEdgeStone[k]) + "|" + wholePct(kEdgeStoneLimit[k]) + "|" + std::to_string(player_->getManaStoneCount((ManaStoneRank) k)) + "|" +
                      std::to_string((int) lroundf((float) kEdgeGold[k] * s.goldMult)));
    return out;
}

// "index|name|rank|added now %|its grade|the piece's cap %|this stone's least %|most %|can (1/0)|why not|worn (1/0)"
std::vector<std::string> Renderer::critEdgeRows(int stone) {
    std::vector<std::string> out, names;
    if (!player_) return out;
    stone = std::clamp(stone, 0, 3);
    auto s = smithOf(*player_, names);
    int gold = (int) lroundf((float) kEdgeGold[stone] * s.goldMult), held = player_->getManaStoneCount((ManaStoneRank) stone);
    bool safe = inSafePlace();
    auto row = [&](int index, const std::shared_ptr<Item>& it) {
        if (!it) return;
        float now = it->addedCrit();
        EdgeOdds odds = edgeOdds(s, stone, it->isMythical());
        std::string why;
        if (now >= odds.cap - 0.0005f) why = "As keen as it can be";
        else if (odds.hi <= now + 0.0005f) why = "Already better than this stone can do";
        else if (!safe) why = "Not while you're fighting";
        else if (held < 1) why = std::string("You have no ") + kEdgeStone[stone] + " mana stone";
        else if (player_->getGold() < gold) why = "Needs " + std::to_string(gold) + " gold";
        out.push_back(std::to_string(index) + "|" + it->getName() + "|" + std::to_string((int) it->getRank()) + "|" + wholePct(now) + "|" +
                      std::to_string(now > 0.0005f ? (int) Item::critGrade(now) : -1) + "|" + wholePct(odds.cap) + "|" + wholePct(odds.lo) + "|" + wholePct(odds.hi) + "|" +
                      (why.empty() ? "1" : "0") + "|" + why + "|" + (index >= kWornIndex ? "1" : "0"));
    };
    for (const auto& [slot, it] : player_->getEquipment()) row(kWornIndex + (int) slot, it);
    const auto& inv = player_->getInventory();
    for (int i = (int) inv.size() - 1; i >= 0; i--) row(i, inv[i]);
    return out;
}

// "grade|what came of it": the grade is -1 if nothing was tried, or the work was no better than what's there.
std::string Renderer::critEdgeAdd(int index, int stone) {
    auto it = edgePiece(index);
    if (!it) return "-1|That piece is gone.";
    stone = std::clamp(stone, 0, 3);
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    EdgeOdds odds = edgeOdds(s, stone, it->isMythical());
    float now = it->addedCrit();
    if (odds.hi <= now + 0.0005f) return "-1|" + it->getName() + ": that stone can't better it.";
    if (!inSafePlace()) return "-1|Not while you're fighting.";
    if (player_->getManaStoneCount((ManaStoneRank) stone) < 1) return "-1|You don't have the mana stone for that.";
    if (!player_->spendGold((int) lroundf((float) kEdgeGold[stone] * s.goldMult), "forge")) return "-1|You don't have the gold for that.";
    player_->grantManaStone((ManaStoneRank) stone, -1);
    auto rnd = [] { return (float) rand() / (float) RAND_MAX; };
    float limit = std::min(edgeSkillLimit(s.level), kEdgeStoneLimit[stone]) * odds.cap / Item::critCap(false);
    float work = limit * (0.6f + 0.4f * rnd()), luck = kEdgeLuck * (float) s.luck * (0.5f + 0.5f * rnd());
    float got = edgeWhole(std::min(odds.cap, work + luck));
    bool broke = got > edgeWhole(limit) + 0.0005f;
    aout << "SMITHING: keen edge on " << it->getName() << ", " << kEdgeStone[stone] << " stone, limit " << limit << ", work " << work << " + luck " << luck
         << " = " << got << " (was " << now << ")" << std::endl;
    if (got <= now + 0.0005f) return "-1|It came out at +" + wholePct(got) + "%, no better than the +" + wholePct(now) + "% it has. The old work stays.";
    it->getStats().critChance += got - now;
    player_->recalculateStats();
    return std::to_string((int) Item::critGrade(got)) + "|" + it->getName() + ": critical hits +" + wholePct(got) + "%." +
           (broke ? " Luck carried it past the limit!" : "");
}

std::vector<Renderer::PackMark> Renderer::packMarks() const {
    std::vector<PackMark> out;
    if (player_) for (const auto& it : player_->getInventory()) out.push_back({it.get(), it && it->isFresh()});
    return out;
}

int Renderer::freshInPack() const {
    int n = 0;
    if (player_) for (const auto& it : player_->getInventory()) n += it && it->isFresh();
    return n;
}

void Renderer::seenInPack(const void* id) {
    if (player_) for (const auto& it : player_->getInventory()) if (it.get() == id) it->setFresh(false);
}

bool Renderer::unequipSlot(int slot) {
    if (!player_ || slot < 0 || slot > (int) Slot::CLOAK) return false;
    return player_->unequipToInventory((Slot) slot);
}

std::vector<std::string> Renderer::derivedStats() {
    std::vector<std::string> out;
    if (!player_) return out;
    const Character& c = *player_;
    out = story_.standingRows();   // what people make of you, first
    auto n = [](float v) { return std::to_string((int) roundf(v)); };
    auto pc = [](float v) { return std::to_string((int) roundf(v * 100.0f)) + "%"; };
    out.push_back("Offence|Strike power|" + n(c.getStrikePower()));
    out.push_back("Offence|Attack|" + n(c.getTotalAttack()));
    out.push_back("Offence|Intelligence|" + n(c.getTotalInt()));
    {
        std::string from;
        auto part = [&](const char* what, float v) { if (v >= 0.005f) from += (from.empty() ? "" : ", ") + std::string(what) + " " + pc(v); };
        part("Luck", c.critFromLuck()); part("Dex", c.critFromDex()); part("weapon", c.critFromWeapon()); part("smith", c.critFromSmith());
        out.push_back("Offence|Crit chance|" + pc(c.getCritChance()) + (from.empty() ? "" : "  (" + from + ")"));
    }
    out.push_back("Offence|Spell damage|+" + pc(c.getMagicDamageMult() - 1.0f));
    out.push_back("Defence|Health|" + n(c.getMaxHealth()));
    out.push_back("Defence|Armour Defence|" + n(c.getArmourDefence()) + "  (blows " + pc(1.0f - c.armourDamageMult()) + " softer)");
    out.push_back("Defence|Armour rating|" + pc(c.getArmorNegation()));
    out.push_back("Defence|Block chance|" + pc(c.getBlockChance()));
    out.push_back("Defence|Guard rating|" + std::to_string(c.guardRating()));
    if (c.getDamageReduction() > 0.001f) out.push_back("Defence|Heavy armour|-" + pc(c.getDamageReduction()) + " damage");
    out.push_back("Resources|Mana|" + n(c.getMaxMana()));
    out.push_back("Resources|Stamina|" + n(c.getMaxStamina()));
    out.push_back("Progress|Experience|" + n(c.getExperience()) + " / " + n(Character::getXPRequiredForLevel(c.getLevel())));
    out.push_back("Progress|Skill points|" + std::to_string(c.getSkillPoints()));
    out.push_back("Progress|Enemies defeated|" + std::to_string(c.getMonsterKills()));
    return out;
}

std::vector<std::string> Renderer::forgeOptions() {
    std::vector<std::string> out;
    if (!player_) return out;
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    out.push_back("S|" + std::to_string(s.level) + "|" + smithTierName(s) + "|" + std::to_string(s.luck) + "|" +
                  std::to_string(player_->getGold()) + "|" + std::to_string(ForgeCraft::maxStones(s)) + "|" + forgeLevelNote(*player_));
    const auto& ts = ForgeCraft::techniques();
    for (int i = 0; i < (int) ts.size(); i++) {
        const auto& t = ts[i];
        std::string needs = t.needRank == 0 && t.needLevel <= 1 ? "" : names[t.needRank] + (t.needLevel > 1 ? " level " + std::to_string(t.needLevel) : "");
        out.push_back("T|" + std::to_string(i) + "|" + t.name + "|" + t.about + "|" + (ForgeCraft::unlocked(t, s) ? "1" : "0") +
                      "|" + needs + "|" + std::to_string(t.strikes) + "|" + fmt(t.spot * s.spot) + "|" + fmt(t.cool * s.cool) + "|" + std::to_string(t.extraProperties));
    }
    const auto& bs = ForgeCraft::blueprints();
    for (int i = 0; i < (int) bs.size(); i++) out.push_back("I|" + std::to_string(i) + "|" + bs[i].name + "|" + std::to_string(bs[i].metal) + "|" + (bs[i].armour() ? "1" : "0") + "|" + bs[i].group);
    for (int i = 0; i < ForgeCraft::kPropertyCount; i++) out.push_back("P|" + std::to_string(i) + "|" + ForgeCraft::propertyName(i));
    for (int i = 0; i <= (int) MetalType::MITHRIL; i++) {
        MetalType m = (MetalType) i;
        // A metal takes the Blacksmith rank for it (or the one below, at a risk) as well as the military rank.
        bool smith = ForgeCraft::canWork(s, i);
        int gap = Tempering::metalGap(m, s.rank);
        out.push_back("M|" + std::to_string(i) + "|" + Materials::getProperties(m).name + "|" + std::to_string(player_->getMetalCount(m)) +
                      "|" + (smith && (forgeAnyMetal_ || player_->getRank() >= ShopSystem::rankToForge(m)) ? "1" : "0") +
                      "|" + (!smith ? smithNeeds(m) : gap >= 1 ? "above your rank: a risk" : ""));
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
    int gold = ForgeCraft::goldCost(s, p);
    std::string why;
    MetalType m = (MetalType) p.metal;
    if (!ForgeCraft::unlocked(t, s)) why = "You haven't learned " + std::string(t.name) + " yet";
    else if (!ForgeCraft::canWork(s, p.metal)) why = smithNeeds(m);
    else if (!forgeAnyMetal_ && player_->getRank() < ShopSystem::rankToForge(m)) why = "Your rank is too low to work " + Materials::getProperties(m).name;
    else if (player_->getMetalCount(m) < bars) why = "Not enough " + Materials::getProperties(m).name + " (" + std::to_string(bars) + " bars)";
    else if (p.stones > 0 && player_->getManaStoneCount((ManaStoneRank) p.stone) < p.stones) why = "Not enough mana stones";
    else if (player_->getGold() < gold) why = "Not enough gold";
    else if (!inSafePlace()) why = "Not while you're fighting";
    out.push_back("C|" + std::to_string(gold) + "|" + std::to_string(bars) + "|" + std::to_string(maxProps) + "|" +
                  std::to_string(ForgeCraft::maxStones(s)) + "|" + std::to_string((int) roundf(ForgeCraft::overChance(s, 1.0f) * 100.0f)) +
                  "|" + (why.empty() ? "1" : "0") + "|" + why + "|" + std::to_string((int) roundf(ForgeCraft::flawChance(s, -1.0f, p.metal) * 100.0f)));
    out.push_back(ForgeCraft::anvilRow(ForgeCraft::anvil(s, t, p.metal), s));   // the anvil by hand, for this piece
    return out;
}

std::vector<std::string> Renderer::forgeMake(int technique, int blueprint, int metal, int stone, int stones, int mask,
                                             int weight, const std::vector<float>& strikes) {
    std::vector<std::string> out;
    if (!player_) return {"E|No smith"};
    auto check = forgePreview(technique, blueprint, metal, stone, stones, mask, weight);
    std::vector<std::string> c;   // the C row: gold|bars|props|stones|luck|ok|why|flaw %
    std::string cRow;   // the C row (not the last: the anvil's A row follows it)
    for (const auto& r : check) if (r.rfind("C|", 0) == 0) cRow = r;
    { std::stringstream ss(cRow); std::string f; while (std::getline(ss, f, '|')) c.push_back(f); }
    if (c.size() < 7 || c[6] != "1") return {"E|" + (c.size() > 7 ? c[7] : std::string("Can't forge that"))};
    // craft.dailyCap pieces a real day, crafted or forged (Authority.h).
    if (!authority().requestCraft(1)) return {"E|The forge is cold until tomorrow"};
    std::vector<std::string> names;
    auto s = smithOf(*player_, names);
    const auto& t = ForgeCraft::techniques()[std::clamp(technique, 0, (int) ForgeCraft::techniques().size() - 1)];
    auto p = planOf(technique, blueprint, metal, stone, std::min(stones, ForgeCraft::maxStones(s)), mask, ForgeCraft::maxProperties(s, t), weight);
    if (!player_->spendGold(ForgeCraft::goldCost(s, p), "forge")) return {"E|Not enough gold"};
    player_->addMetal((MetalType) p.metal, -p.bars());
    if (p.stones > 0) player_->grantManaStone((ManaStoneRank) p.stone, -p.stones);
    if (debugForgeFate_.load() == 1) s.critMult = 1000.0f;
    auto r = ForgeCraft::forge(s, p, strikes);
    player_->addItemToInventory(r.item, "forge");
    if (r.barsBack > 0) player_->addMetal((MetalType) p.metal, r.barsBack);   // Salvage
    r.xp *= player_->getTown().forgeXpMult();
    player_->addSkillExperience("Smithing", r.xp);
    player_->practise(UtilityPerks::ENCHANTING, r.xp * 0.25f);   // runes go on as it's forged
    player_->boardEvent(Board::Task::FORGE);
    requestAutosave();
    out.push_back("N|" + r.item->getName() + "|" + std::to_string((int) r.item->getRank()) + "|" + (r.flawed ? "1" : "0") + "|" + std::to_string(r.barsBack));
    for (const auto& st : r.stats)
        out.push_back("R|" + st.name + "|" + fmt(st.lo) + "|" + fmt(st.hi) + "|" + fmt(st.value) + "|" + (st.over ? "1" : "0"));
    out.push_back("X|" + fmt(r.xp) + "|" + fmt(r.accuracy));
    aout << "FORGE: " << r.item->getName() << " accuracy " << r.accuracy << " xp " << r.xp << (r.flawed ? " FLAWED" : "") << std::endl;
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
    if (player_->getGold() < goldCost || !authority().requestCraft(1)) return false;   // (the daily craft cap)
    if (!player_->spendGold(goldCost, "upgrade")) return false;

    player_->grantManaStone(rank, -kStoneCost);
    SmithingSystem::improveGear(weapon, 1, rank);
    player_->addSkillExperience("Smithing", 5.0f);
    aout << "SMITHING: Upgraded " << weapon->getName() << "!" << std::endl;
    return true;
}

// The rank-up screen's weapons: the one in hand (-1) or one in the inventory.
namespace {
    std::shared_ptr<Item> rankUpItem(const Character& c, int index) {
        if (index < 0) return c.getEquippedItem(Slot::HAND_R);
        const auto& inv = c.getInventory();
        if (index >= (int) inv.size() || !inv[index] || inv[index]->getSlot() != Slot::HAND_R) return nullptr;
        return inv[index];
    }
    // The picture for a weapon (assets/ui/icons/<name>.png, tools/ui/item_icons.py).
    const char* weaponIcon(const Item& w) {
        switch (w.getWeaponKind()) {
            case WeaponKind::GREATSWORD: return "greatsword";
            case WeaponKind::LONGSWORD: return "longsword";
            case WeaponKind::SPEAR: return "spear";
            case WeaponKind::KATANA: return "katana";
            case WeaponKind::TWIN_BLADES: return "twin_blades";
            case WeaponKind::DAGGERS: return "fighting_knife";
            case WeaponKind::FIST: return "caestus";
            case WeaponKind::CHAKRAM: return "chakram";
            case WeaponKind::AXE: return "dane_axe";
            case WeaponKind::MACE: return "flanged_mace";
            case WeaponKind::STAFF: case WeaponKind::MAGE_STAFF: return "shod_staff";
            case WeaponKind::BOW: return "longbow";
            case WeaponKind::SHIELD: return "shield";
            default: return "sword";
        }
    }
    std::string rankLine(const Item& w) {
        std::string metal = Town::metalName(Tempering::tierMetal(w.getTemperTier()));
        metal[0] = (char) toupper(metal[0]);
        if (Tempering::fullyTempered(w.getTemperTier(), w.getTemperRank())) return "Fully ranked";
        return metal + " rank " + std::to_string(w.getTemperRank()) + " of " + std::to_string(Tempering::kMaxRank);
    }
}

// --- The smithy's counter (Counter.h) ------------------------------------
namespace {
    int goodHeld(const Character& c, int good) {
        if (Counter::isBar(good)) return c.getMetalCount((MetalType) good);
        if (Counter::isStone(good)) return c.getManaStoneCount((ManaStoneRank) (good - Counter::kStoneBase));
        return 0;
    }
    void goodAdd(Character& c, int good, int n) {
        if (Counter::isBar(good)) c.addMetal((MetalType) good, n);
        else if (Counter::isStone(good)) c.grantManaStone((ManaStoneRank) (good - Counter::kStoneBase), n);
    }
    const char* gearIcon(const Item& it) {
        switch (it.getSlot()) {
            case Slot::HAND_R: return weaponIcon(it);
            case Slot::HAND_L: return "shield";
            case Slot::HEAD: return "helm";
            case Slot::TORSO: return "cuirass";
            case Slot::FOREARM_L: case Slot::FOREARM_R: return "bracers";
            case Slot::LEG_L: case Slot::LEG_R: return "greaves";
            case Slot::FOOT_L: case Slot::FOOT_R: return "boots";
            default: return "";
        }
    }
    const int kGoods[] = {0, 1, 2, 3, 4, 5, 6, Counter::kStoneBase, Counter::kStoneBase + 1, Counter::kStoneBase + 2, Counter::kStoneBase + 3};
}

std::vector<std::string> Renderer::getCounterSellRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    const auto& inv = player_->getInventory();
    for (int i = 0; i < (int) inv.size(); ++i) {
        if (!inv[i]) continue;
        auto& s = inv[i]->getStats();
        std::string detail = s.rawDamage > 0.5f ? "Damage " + std::to_string((int) s.rawDamage)
                           : s.defense > 0.5f ? "Defence " + std::to_string((int) s.defense) : "";
        rows.push_back("0|" + std::to_string(i) + "|" + inv[i]->getName() + "|1|" + std::to_string(appraised(Counter::gearSellPrice(*inv[i]))) + "|" + gearIcon(*inv[i]) + "|" + detail);
    }
    for (int g : kGoods) {
        int held = goodHeld(*player_, g);
        if (held > 0) rows.push_back("1|" + std::to_string(g) + "|" + Counter::goodName(g) + "|" + std::to_string(held) + "|" + std::to_string(appraised(Counter::sellPrice(g))) + "|" + Counter::goodIcon(g) + "|");
    }
    return rows;
}

// --- The title tree (TitleTree.h): the skill screen's title circles -----------------

std::vector<std::string> Renderer::getTitleTree() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    using namespace TitleTree;
    auto L = [this](const std::string& n) { return player_->getSkillLevel(n); };
    Tree& t = player_->titleTree();
    auto f1 = [](float v) { return std::to_string((int) roundf(v)); };
    rows.push_back("S|" + std::to_string(player_->getSkillPoints()) + "|" + std::to_string(t.worn));
    for (int i = 0; i < (int) t.circles.size(); ++i) {
        const Circle& c = t.circles[i];
        const Family* f = family(c.fam);
        int r = t.rank(i, L);
        rows.push_back("C|" + std::to_string(i) + "|" + c.fam + "|" + std::to_string(c.parent) + "|" + std::to_string(c.pslot) + "|" +
                       f1(c.x) + "|" + f1(c.y) + "|" + f1(c.ang) + "|" + t.name(i) + "|" + ranks()[r].name + "|" +
                       std::to_string(f ? (int) f->cat : 0) + "|" + std::to_string(r) + "|" + (t.hasChild(i) ? "1" : "0") + "|" +
                       (r + 1 < (int) ranks().size() ? ranks()[r + 1].name : std::string()) + "|" +
                       std::to_string((int) roundf(ranks()[r].boost * 100.0f)));
        if (!f) continue;
        for (int s = 0; s < 3; ++s) {
            const Track* tr = track(f->tracks[s]);
            if (!tr) continue;
            Progress p = progress(*tr, L);
            int need = r + 1 < (int) ranks().size() ? levelsFor(p, ranks()[r + 1].share) : -1;
            const SkillTreeData::SkillNode* next = nextNode(*tr, L);
            // Which family this placeholder's skill belongs to (its category colours it).
            std::string owner = tr->id.substr(0, tr->id.find('/'));
            const Family* of = family(owner);
            rows.push_back("T|" + std::to_string(i) + "|" + std::to_string(s) + "|" + tr->id + "|" + tr->label + "|" + std::to_string(p.have) + "|" +
                           std::to_string(need) + "|" + (next ? next->name : std::string()) + "|" + std::to_string(of ? (int) of->cat : (int) f->cat) + "|" +
                           (t.slotTaken(i, s) ? "1" : "0"));
        }
    }
    for (const auto& f : families()) {
        // Hidden magic's families (HiddenMagic.h) are offered once woken, kept if already grown.
        if (const auto* hc = HiddenMagic::comboNamed(f.id); hc && !HiddenMagic::awake(*hc, L) && t.find(f.id) < 0) continue;
        rows.push_back("F|" + f.id + "|" + f.name + "|" + std::to_string((int) f.cat) + "|" + std::to_string(t.find(f.id)));
    }
    for (const auto& e : t.earned) rows.push_back("E|" + e);
    return rows;
}

// One point into a track through circle `ci` (the node TitleTree::nextNode picks).
static bool titleSpend(Character& pc, TitleTree::Circle& c, const TitleTree::Track& tr, std::string& why) {
    auto L = [&pc](const std::string& n) { return pc.getSkillLevel(n); };
    if (pc.getSkillPoints() <= 0) { why = "No skill points. You earn them as you level up."; return false; }
    const SkillTreeData::SkillNode* n = TitleTree::nextNode(tr, L);
    if (!n) { why = tr.label + " is full, or its next skill isn't open yet: raise the tree's other skills."; return false; }
    int before = pc.getSkillLevel(n->name);
    pc.investPoint(n->name);
    if (pc.getSkillLevel(n->name) <= before) { why = "That point wouldn't go in."; return false; }
    c.spent[n->name]++;
    why = "+1 " + std::string(n->name);
    return true;
}

// A title ranking up: kept as earned, and said.
static bool titleRose(Character& pc, int i, std::string& msg) {
    TitleTree::Tree& t = pc.titleTree();
    auto L = [&pc](const std::string& n) { return pc.getSkillLevel(n); };
    int r = t.rank(i, L);
    if (r <= t.circles[i].rankHeld) return false;
    t.circles[i].rankHeld = r;
    std::string title = t.title(i, L);
    t.earned.push_back(title);
    msg = "Rank up: " + title;
    return true;
}

std::string Renderer::titleAdd(const std::string& fam, int parent, int slot, float x, float y, float ang) {
    if (!player_) return "no|-1|";
    using namespace TitleTree;
    Tree& t = player_->titleTree();
    const Family* f = family(fam);
    if (!f) return "no|-1|Unknown skill";
    if (const auto* hc = HiddenMagic::comboNamed(fam))
        if (!HiddenMagic::awake(*hc, [this](const std::string& n) { return player_->getSkillLevel(n); }))
            return std::string("no|-1|") + hc->name + " magic is still hidden. It wakes when " + HiddenMagic::treeOf(hc->a) +
                   " and " + HiddenMagic::treeOf(hc->b) + " are both Journeyman.";
    if (int at = t.find(fam); at >= 0) return "jump|" + std::to_string(at) + "|" + f->name + " is already on your tree, on this branch.";
    if (parent >= 0 && t.slotTaken(parent, slot)) return "no|-1|A branch already grows from this placeholder.";
    if (player_->getSkillPoints() <= 0) return "no|-1|A new title takes a skill point. You earn them as you level up.";
    int i = t.add(fam, parent, slot, x, y, ang);
    if (i < 0) return "no|-1|There's no room for that here.";
    std::string why;
    const Track* tr = track(f->tracks[0]);
    if (!tr || !titleSpend(*player_, t.circles[i], *tr, why)) { t.remove(i); return "no|-1|" + why; }
    auto L = [this](const std::string& n) { return player_->getSkillLevel(n); };
    t.circles[i].rankHeld = t.rank(i, L);
    std::string title = t.title(i, L);
    t.earned.push_back(title);
    if (t.worn < 0) t.wear(i);   // the first title goes on by itself
    requestAutosave();
    aout << "TITLE: new circle " << fam << " (" << title << ")" << std::endl;
    return "ok|" + std::to_string(i) + "|A new title: " + title;
}

std::string Renderer::titleTrain(int ci, int slot) {
    if (!player_) return "no|0|";
    using namespace TitleTree;
    Tree& t = player_->titleTree();
    if (ci < 0 || ci >= (int) t.circles.size() || slot < 0 || slot > 2) return "no|0|";
    const Family* f = family(t.circles[ci].fam);
    const Track* tr = f ? track(f->tracks[slot]) : nullptr;
    if (!tr) return "no|0|";
    std::string why;
    if (!titleSpend(*player_, t.circles[ci], *tr, why)) return "no|0|" + why;
    std::string msg = why;
    bool rose = titleRose(*player_, ci, msg);
    for (int k = 0; k < (int) t.circles.size(); ++k) if (k != ci) { std::string other; titleRose(*player_, k, other); }   // shared skills lift others too
    requestAutosave();
    return std::string("ok|") + (rose ? "1" : "0") + "|" + msg;
}

std::string Renderer::titleWear(int ci) {
    if (!player_) return "no|";
    TitleTree::Tree& t = player_->titleTree();
    if (ci == t.worn) ci = -1;   // wearing the worn one takes it off
    if (!t.wear(ci)) return "no|";
    player_->refreshPerks();
    requestAutosave();
    if (ci < 0) return "ok|You take off your title.";
    auto L = [this](const std::string& n) { return player_->getSkillLevel(n); };
    std::string title = t.title(ci, L);
    float b = TitleTree::ranks()[t.rank(ci, L)].boost;
    return "ok|You wear the title " + title + (b > 0.0f ? ": its three skills +" + std::to_string((int) roundf(b * 100.0f)) + "%." : ".");
}

std::string Renderer::titleUnlearn(int ci) {
    if (!player_) return "no|-1|";
    TitleTree::Tree& t = player_->titleTree();
    if (ci < 0 || ci >= (int) t.circles.size()) return "no|-1|";
    if (t.hasChild(ci)) return "no|-1|Unlearn the titles grown from this one first.";
    int parent = t.circles[ci].parent;
    std::string name = t.name(ci);
    auto spent = t.remove(ci);
    int back = 0, stuck = 0;
    for (const auto& [node, k] : spent)
        for (int n = 0; n < k; ++n) (player_->refundSkillPoint(node) ? back : stuck)++;
    bool paid = back > 0 && player_->paySkillPoint();
    requestAutosave();
    std::string msg = "Unlearnt " + name + ": " + std::to_string(back - (paid ? 1 : 0)) + " of " + std::to_string(back + stuck) + " points back";
    if (paid) msg += " (1 is the cost)";
    if (stuck) msg += ". " + std::to_string(stuck) + " stay: later skills stand on them";
    aout << "TITLE: " << msg << std::endl;
    return "ok|" + std::to_string(parent) + "|" + msg + ".";
}

// What the counter pays for something worth `gold`, after Appraisal's Fair Price and Bargainer.
int Renderer::appraised(int gold) const {
    return player_ ? std::max(1, (int) (gold * player_->perks().sellMult())) : gold;
}

int Renderer::counterSell(int kind, int id, int count) {
    if (!player_ || count <= 0 || !inSafePlace()) return 0;
    int gold = 0;
    if (kind == 0) {
        auto item = player_->takeFromInventory(id);
        if (!item) return 0;
        gold = appraised(Counter::gearSellPrice(*item));
        aout << "COUNTER: sold " << item->getName() << " for " << gold << std::endl;
    } else {
        if (!Counter::isGood(id)) return 0;
        count = std::min(count, goodHeld(*player_, id));
        if (count <= 0) return 0;
        goodAdd(*player_, id, -count);
        gold = appraised(Counter::sellPrice(id)) * count;
        aout << "COUNTER: sold " << count << " " << Counter::goodName(id) << " for " << gold << std::endl;
    }
    player_->addGold(gold, "counter sale");
    player_->practise(UtilityPerks::APPRAISAL, 2.0f);
    requestAutosave();
    return gold;
}

std::vector<std::string> Renderer::getCounterGoods() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    for (int g : kGoods)
        rows.push_back(std::to_string(g) + "|" + Counter::goodName(g) + "|" + std::to_string(goodHeld(*player_, g)) + "|" + Counter::goodIcon(g) + "|" + std::to_string(Counter::worth(g)));
    return rows;
}

// A trade with no gold in it: materials for materials, or for a piece off the
// shelves. Both sides become their worth in gold, the fee goes on what's
// asked, and the verdict says whether the offer is fair.
std::string Renderer::counterTrade(const std::string& offer, int wantKind, int wantId, int wantCount, bool commit) {
    auto out = [](const Counter::Quote& q, const std::string& verdict, bool done) {
        return std::string(q.fair() ? "1" : "0") + "|" + std::to_string(q.offered) + "|" + std::to_string(q.asked) + "|" + std::to_string(q.fee)
               + "|" + verdict + "|" + (done ? "1" : "0");
    };
    if (!player_) return out({}, "Nobody at the counter", false);

    // The offer: "good:count,..." - only what the player really holds counts.
    std::vector<std::pair<int, int>> given;
    int offered = 0;
    {
        std::stringstream ss(offer);
        std::string part;
        while (std::getline(ss, part, ',')) {
            auto colon = part.find(':');
            if (colon == std::string::npos) continue;
            int good = atoi(part.substr(0, colon).c_str()), n = atoi(part.substr(colon + 1).c_str());
            if (!Counter::isGood(good) || n <= 0) continue;
            n = std::min(n, goodHeld(*player_, good));
            if (n <= 0) continue;
            given.push_back({good, n});
            offered += Counter::worth(good) * n;
        }
    }

    // What's asked for.
    int asked = 0;
    std::string wantName;
    if (wantKind == 0) {
        if (Counter::isGood(wantId) && wantCount > 0) {
            asked = Counter::worth(wantId) * wantCount;
            wantName = std::to_string(wantCount) + " " + Counter::goodName(wantId);
            for (const auto& g : given) if (g.first == wantId) return out(Counter::quote(offered, asked), "You can't trade a thing for itself", false);
        }
    } else if (wantKind == 1) {
        auto stock = ShopSystem::stock(ShopKind::MARKET, *player_);
        if (wantId >= 0 && wantId < (int) stock.size()) {
            asked = ShopSystem::price(ShopKind::MARKET, stock[wantId], *player_);
            wantName = stock[wantId].name;
        }
    }
    Counter::Quote q = Counter::quote(offered, asked);
    if (asked <= 0) return out(q, "Choose what you want for it", false);
    if (given.empty()) return out(q, "Put something on the counter", false);
    if (!q.fair()) return out(q, "Not a fair trade: your offer is " + std::to_string(q.shortBy()) + " gold short", false);
    std::string verdict = q.generous() ? "More than fair: you're giving " + std::to_string(q.over()) + " gold too much" : "A fair trade";
    if (!commit) return out(q, verdict, false);
    if (!inSafePlace()) return out(q, "Not while you're fighting", false);

    if (wantKind == 1) {
        // The shelves hand it over as a sale does: the offer stands in for the gold.
        player_->addGold(asked, "counter trade");
        if (ShopSystem::buy(ShopKind::MARKET, wantId, *player_) != ShopSystem::BuyResult::OK) {
            player_->spendGold(asked, "counter trade undone");
            return out(q, "The smith won't part with that", false);
        }
    } else goodAdd(*player_, wantId, wantCount);
    for (const auto& g : given) goodAdd(*player_, g.first, -g.second);
    requestAutosave();
    aout << "COUNTER: traded goods worth " << q.offered << " for " << wantName << " (asked " << q.asked << " + fee " << q.fee << ")" << std::endl;
    return out(q, "Done: " + wantName + " is yours", true);
}

std::vector<std::string> Renderer::getRankUpWeapons() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    auto add = [&rows](int index, Item& w, bool inHand) {
        rows.push_back(std::to_string(index) + "|" + w.getName() + "|" + std::to_string((int) w.getStats().rawDamage) + "|" + rankLine(w) + "|" + (inHand ? "1" : "0") + "|" + weaponIcon(w));
    };
    if (auto held = player_->getEquippedItem(Slot::HAND_R)) add(-1, *held, true);
    const auto& inv = player_->getInventory();
    for (int i = 0; i < (int) inv.size(); ++i)
        if (inv[i] && inv[i]->getSlot() == Slot::HAND_R) add(i, *inv[i], false);
    return rows;
}

std::string Renderer::getRankUpInfo(int weaponIndex, int stoneRankIndex) {
    if (!player_) return "";
    auto weapon = rankUpItem(*player_, weaponIndex);
    if (!weapon) return "";
    int tier = weapon->getTemperTier(), rank = weapon->getTemperRank(), fails = weapon->getTemperFails();
    bool full = Tempering::fullyTempered(tier, rank);
    std::vector<std::string> names;
    ForgeCraft::Smith forgeSmith = smithOf(*player_, names);
    int smith = Tempering::smithTen(forgeSmith.level);
    SmithPerks::Set perks = SmithPerks::of(forgeSmith.nodeLevels);
    Tempering::AttemptCost cost = Tempering::attemptCost(tier);
    cost.gold = std::max(1, (int) (cost.gold * perks.goldMult()));
    bool stoneOk = stoneRankIndex >= 0 && stoneRankIndex <= (int) ManaStoneRank::LEGENDARY;
    float chance = Tempering::successChance(smith, player_->getLuckLevel(), tier, rank, stoneOk ? stoneRankIndex : 0, forgeSmith.forgeBonus + perks.chanceBonus());
    if (!full && fails + 1 >= Tempering::maxAttempts(rank)) chance = 1.0f;
    // A critical fail, as the chance an auto attempt ends in one.
    float crit = full || perks.safeTier(tier) ? 0.0f
        : (1.0f - chance) * Tempering::critFailChance(forgeSmith.rank, player_->getLuckLevel(), tier, rank, stoneOk ? stoneRankIndex : 0, -1.0f, perks.critMult());
    std::string why;
    if (full) why = "This weapon is fully ranked";
    else if (!Tempering::smithCanWork(tier, forgeSmith.rank)) why = smithNeeds(cost.metal);
    else if (!inSafePlace()) why = "Not while you're fighting";
    std::stringstream ss;
    ss << weapon->getName() << "|" << (int) weapon->getStats().rawDamage << "|" << (int) weapon->getStats().defense
       << "|" << tier << "|" << rank << "|" << Tempering::kMaxRank << "|" << Town::metalName(cost.metal)
       << "|" << fails << "|" << (full ? 0 : Tempering::maxAttempts(rank)) << "|" << (int) (chance * 100.0f + 0.5f)
       << "|" << cost.metalCount << "|" << player_->getMetalCount(cost.metal)
       << "|" << cost.ironCount << "|" << player_->getMetalCount(MetalType::IRON)
       << "|" << cost.gold << "|" << player_->getGold()
       << "|" << (stoneOk ? player_->getManaStoneCount((ManaStoneRank) stoneRankIndex) : 0)
       << "|" << (full ? 1 : 0) << "|" << why << "|" << (int) cost.metal << "|" << weaponIcon(*weapon)
       << "|" << (int) (crit * 1000.0f + 0.5f) << "|" << Tempering::safeRank(rank)
       << "|" << Tempering::metalGap(cost.metal, forgeSmith.rank);
    return ss.str();
}

std::string Renderer::getRankUpSmith() {
    if (!player_) return "0|0";
    std::vector<std::string> names;
    ForgeCraft::Smith s = smithOf(*player_, names);
    SmithPerks::Set perks = SmithPerks::of(s.nodeLevels);
    std::string held;
    for (int p = 0; p < SmithPerks::kPerkCount; ++p)
        if (perks.has[p]) held += (held.empty() ? "" : ";") + std::string(SmithPerks::def(p).name);
    return std::to_string(Tempering::smithTen(s.level)) + "|" + std::to_string(player_->getLuckLevel()) + "|" + fmt(perks.spot()) + "|" + fmt(perks.cool())
           + "|" + std::to_string((int) roundf(perks.critMult() * 100.0f)) + "|" + held + "|" + forgeLevelNote(*player_)
           + "|" + smithTierName(s) + "|" + Materials::getProperties((MetalType) std::clamp(s.rank, 0, (int) MetalType::MITHRIL)).name;
}

// The skill-web node of a utility skill's rank, for the perk rows.
static const char* utilityNodeName(UtilityPerks::Skill s, int rank) {
    using namespace SkillTreeData;
    if (rank < 0 || rank > 5) return nullptr;
    switch (s) {
        case UtilityPerks::MINING:          return kMiningTree[rank].name;
        case UtilityPerks::APPRAISAL:       return kAppraisalTree[rank].name;
        case UtilityPerks::ATHLETICISM:     return kAthleticismTree[rank].name;
        case UtilityPerks::CARTOGRAPHER:    return kCartographerTree[rank].name;
        case UtilityPerks::SNEAK:           return kSneakTree[rank].name;
        case UtilityPerks::LOCKPICKING:     return kLockpickingTree[rank].name;
        case UtilityPerks::SUPPORT:         return kSupportTree[rank].name;
        case UtilityPerks::SUMMONING:       return kSummoningTree[rank].name;
        case UtilityPerks::ENCHANTING:      return kEnchantingTree[rank].name;
        case UtilityPerks::ALTERATION:      return kAlterationTree[rank].name;
        case UtilityPerks::TRANSFIGURATION: return kTransfigurationTree[rank].name;
        case UtilityPerks::HERBALISM:       return kHerbalismTree[rank].name;
        default:                            return nullptr;
    }
}

std::vector<std::string> Renderer::getSmithPerks() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    std::vector<std::string> names;
    ForgeCraft::Smith s = smithOf(*player_, names);
    struct Row { int node, level; std::string name, about; };
    std::vector<Row> all;
    // Reaching a rank: its metal at 5% critical fails, the next one within reach.
    for (int r = 0; r < (int) names.size() && r <= (int) MetalType::MITHRIL; ++r) {
        std::string own = Materials::getProperties((MetalType) r).name;
        std::string about = "critical fails 5%";
        if (r < (int) MetalType::MITHRIL) about += ". " + Materials::getProperties((MetalType) (r + 1)).name + " can be tried at a risk (15%)";
        all.push_back({r, 1, own, about});
    }
    for (const auto& t : ForgeCraft::techniques()) {
        if (t.needRank == 0 && t.needLevel <= 1) continue;
        all.push_back({t.needRank, t.needLevel, t.name, std::string("Technique. ") + t.about});
    }
    for (int p = 0; p < SmithPerks::kPerkCount; ++p) {
        const auto& d = SmithPerks::def(p);
        all.push_back({d.node, d.level, d.name, d.about});
    }
    std::stable_sort(all.begin(), all.end(), [](const Row& a, const Row& b) { return a.node != b.node ? a.node < b.node : a.level < b.level; });
    for (const auto& r : all) {
        if (r.node >= (int) names.size()) continue;
        bool earned = s.rank > r.node || (s.rank == r.node && s.nodeLevels[r.node] >= r.level);
        rows.push_back(names[r.node] + "|" + std::to_string(r.level) + "|" + r.name + "|" + r.about + "|" + (earned ? "1" : "0"));
    }
    // Mining's, on the same card (MainActivity matches rows to the node by name).
    for (const auto& m : Character::miningPerks())
        rows.push_back(std::string(SkillTreeData::kMiningTree[m.rank].name) + "|" + std::to_string(m.level) + "|" + m.name + "|" + m.about + "|"
                       + (player_->miningPerk(m.rank, m.level) ? "1" : "0"));
    // Every other utility skill's (UtilityPerks.h), on its rank's card.
    for (const auto& d : UtilityPerks::all()) {
        const char* node = utilityNodeName(d.skill, d.rank);
        if (node) rows.push_back(std::string(node) + "|" + std::to_string(d.level) + "|" + d.name + "|" + d.about + "|" + (player_->perkHeld(d) ? "1" : "0"));
    }
    return rows;
}

// The bars the player holds, for the rank-up screen's material box: "metal|Name|count".
std::vector<std::string> Renderer::getRankUpBars() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    for (int i = 0; i < (int) MetalType::NONE; ++i) {
        if ((MetalType) i == MetalType::COAL) continue;
        std::string name = Town::metalName((MetalType) i);
        name[0] = (char) toupper(name[0]);
        rows.push_back(std::to_string(i) + "|" + name + "|" + std::to_string(player_->getMetalCount((MetalType) i)));
    }
    return rows;
}

// One attempt to rank a weapon up (WeaponTempering.h). The materials are
// spent whether it works or not; the smith's skill and luck decide, and the
// last allowed attempt always works.
std::string Renderer::temperWeapon(int weaponIndex, int stoneRankIndex, float accuracy) {
    if (!player_) return "0|No smith";
    if (!inSafePlace()) return "0|Not while you're fighting";
    if (stoneRankIndex < 0 || stoneRankIndex > (int)ManaStoneRank::LEGENDARY) return "0|Select a mana stone first";
    auto weapon = rankUpItem(*player_, weaponIndex);
    if (!weapon) return "0|No weapon chosen";

    int tier = weapon->getTemperTier(), rank = weapon->getTemperRank(), fails = weapon->getTemperFails();
    if (Tempering::fullyTempered(tier, rank)) return "0|This weapon is fully ranked";

    std::vector<std::string> names;
    ForgeCraft::Smith forgeSmith = smithOf(*player_, names);
    // -3: only the anvil's settings for striking it (plain forging's blows, in the rank's metal).
    if (accuracy < -2.5f) return ForgeCraft::anvilRow(ForgeCraft::anvil(forgeSmith, ForgeCraft::techniques()[0], (int) Tempering::tierMetal(tier)), forgeSmith);
    int smith = Tempering::smithTen(forgeSmith.level);
    SmithPerks::Set perks = SmithPerks::of(forgeSmith.nodeLevels);
    if (!Tempering::smithCanWork(tier, forgeSmith.rank)) return "0|" + smithNeeds(Tempering::tierMetal(tier));

    ManaStoneRank stone = (ManaStoneRank)stoneRankIndex;
    Tempering::AttemptCost cost = Tempering::attemptCost(tier);
    cost.gold = std::max(1, (int) (cost.gold * perks.goldMult()));
    if (player_->getMetalCount(cost.metal) < cost.metalCount) return std::string("0|Not enough ") + Town::metalName(cost.metal) + " bars";
    if (player_->getMetalCount(MetalType::IRON) < cost.ironCount) return "0|Not enough iron bars";
    if (player_->getMetalCount(MetalType::COAL) < cost.coal) return "0|Not enough coal";
    if (player_->getManaStoneCount(stone) < cost.manaStones) return "0|Not enough of that mana stone";
    if (player_->getGold() < cost.gold) return "0|Not enough gold";
    if (accuracy < -1.5f) return "1|";   // only asking: the attempt can be paid for
    if (!authority().requestCraft(1)) return "0|The forge is cold until tomorrow";
    player_->spendGold(cost.gold, "smithing");

    player_->addMetal(cost.metal, -cost.metalCount);
    player_->addMetal(MetalType::IRON, -cost.ironCount);
    player_->addMetal(MetalType::COAL, -cost.coal);
    player_->grantManaStone(stone, -cost.manaStones);
    requestAutosave();

    // Struck by hand, the blows count: good ones raise the chance, poor ones lower it.
    float chance = Tempering::struckChance(Tempering::successChance(smith, player_->getLuckLevel(), tier, rank, stoneRankIndex, forgeSmith.forgeBonus + perks.chanceBonus()), accuracy);
    float xpMult = player_->getTown().forgeXpMult();
    auto rnd = []() { return (float)rand() / ((float)RAND_MAX + 1.0f); };
    float roll = rnd();
    bool doomed = debugForgeFate_.load() == 1;
    if (doomed) roll = 1.0f;
    auto& stats = weapon->getStats();
    if (!Tempering::attemptSucceeds(roll, chance, fails, rank)) {
        player_->addSkillExperience("Smithing", Tempering::kXpPerFail * xpMult);
        // What the Blacksmith tree saves from a failed attempt.
        std::string saved;
        if (perks.has[SmithPerks::SALVAGE]) { player_->addMetal(cost.metal, 1); saved += " One bar salvaged."; }
        if (perks.has[SmithPerks::STONE_SENSE] && rnd() < SmithPerks::kStoneSenseChance) { player_->grantManaStone(stone, 1); saved += " The stone came through whole."; }
        // A critical fail: the steel cracks and the weapon drops a rank or two (never past a safe rank).
        float crit = perks.safeTier(tier) ? 0.0f
            : Tempering::critFailChance(forgeSmith.rank, player_->getLuckLevel(), tier, rank, stoneRankIndex, accuracy, perks.critMult());
        if (doomed || rnd() < crit) {
            if (perks.has[SmithPerks::HOLD_THE_LINE] && rnd() < SmithPerks::kHoldChance) {
                weapon->setTemper(tier, rank, fails + 1);
                return "0|The steel began to crack, and you caught it. Nothing lost." + saved;
            }
            int lost = Tempering::ranksLost(rnd(), rank, perks.has[SmithPerks::SURE_GRIP]);
            if (lost > 0) {
                stats.rawDamage = std::max(1.0f, stats.rawDamage - lost * Tempering::damagePerRank(tier));
                stats.defense = std::max(0.0f, stats.defense - lost * Tempering::defensePerRank(tier));
                rank -= lost;
                weapon->setTemper(tier, rank, 0);
                player_->recalculateStats();
                aout << "SMITHING: critical fail, " << weapon->getName() << " down " << lost << " to rank " << rank << std::endl;
                return "2|CRITICAL FAIL! The steel cracks: " + std::string(lost > 1 ? "two ranks" : "a rank") + " lost, back to rank " + std::to_string(rank) + "." + saved;
            }
        }
        weapon->setTemper(tier, rank, fails + 1);
        int left = Tempering::maxAttempts(rank) - (fails + 1);
        return std::string("0|") + (accuracy >= 0.0f && accuracy < 0.4f ? "Poor blows. " : "") + "The metal doesn't take. " + std::to_string(left) + (left == 1 ? " attempt left, and it can't fail." : " attempts left.") + saved;
    }

    player_->addSkillExperience("Smithing", Tempering::kXpPerSuccess * xpMult);
    stats.rawDamage += Tempering::damagePerRank(tier);
    stats.defense += Tempering::defensePerRank(tier);
    stats.durability = stats.maxDurability; // reforging also repairs it
    rank++;

    std::string message = "Rank " + std::to_string(rank) + " in " + Town::metalName(Tempering::tierMetal(tier)) + "!";
    // Perfect Strike: clean blows can carry it a second rank (not past the metal's last).
    if (perks.has[SmithPerks::PERFECT_STRIKE] && accuracy >= SmithPerks::kPerfectStrikeAccuracy && rank < Tempering::kMaxRank
        && rnd() < SmithPerks::kPerfectStrikeChance) {
        stats.rawDamage += Tempering::damagePerRank(tier);
        stats.defense += Tempering::defensePerRank(tier);
        rank++;
        message = "A perfect strike! Two ranks: rank " + std::to_string(rank) + " in " + Town::metalName(Tempering::tierMetal(tier)) + "!";
    }
    if (rank >= Tempering::kMaxRank) {
        // Finished this metal: a title, an attribute and an effect.
        std::string name = weapon->getName();
        for (int t = 0; t < Tempering::kTierCount; ++t) {
            std::string old = std::string(Tempering::tierTitle(t)) + " ";
            if (name.rfind(old, 0) == 0) { name = name.substr(old.size()); break; }
        }
        weapon->setName(std::string(Tempering::tierTitle(tier)) + " " + name);
        stats.attack += Tempering::attackForTier(tier);
        switch (tier) {
            case 0: stats.hitChanceBonus += 0.05f; break;
            case 1: stats.pierce += 5.0f; break;
            case 2: stats.hitChanceBonus += 0.10f; break;
            case 3: stats.maxDurability += 100.0f; stats.durability = stats.maxDurability; break;
            default: stats.rawDamage *= 1.25f; break;
        }
        weapon->getMagicAttributes().push_back(Tempering::tierEffect(tier));
        message = weapon->getName() + "! Gained +" + std::to_string((int)Tempering::attackForTier(tier)) + " attack and " + Tempering::tierEffect(tier);
        // The next rank-ups are in the next, rarer metal.
        if (tier < Tempering::kTierCount - 1) { tier++; rank = 1; }
    }
    weapon->setTemper(tier, rank, 0);
    player_->recalculateStats();
    aout << "SMITHING: " << message << std::endl;
    return "1|" + message;
}

bool Renderer::equipInventoryItem(int index) {
    if (!player_) return false;
    return player_->equipItemFromInventory(index);
}

#ifdef __ANDROID__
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
#endif

std::vector<uint8_t> Renderer::mapFog() {
    if (!player_) return {};
    return player_->getMap().currentFog();
}

bool Renderer::mapImage(std::vector<int32_t>& out, float& halfExtent, float& centreX, int& version) {
    if (!Terrain::copyMap(out, halfExtent, centreX, version)) return false;
    // The settlements: each piece a dark footprint (gone ones left off).
    constexpr int M = Terrain::kMapRes;
    float px = M / (2.0f * halfExtent);
    for (const auto& place : Terrain::world().places) {
        for (const auto& pc : place.pieces) {
            if (!pc.goneAfter.empty() && story_.bound() && story_.questDone(pc.goneAfter)) continue;
            if (!pc.shownAfter.empty() && (!story_.bound() || !story_.questDone(pc.shownAfter))) continue;
            int cx = (int) ((pc.x - centreX + halfExtent) * px), cz = (int) ((pc.z + halfExtent) * px);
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
    // Cartographer's War Charts: enemies show before they're seen.
    bool charts = player_->perks().has(UtilityPerks::MAP_CAMPS);
    if (currentMonster_ && !isMonsterDying_ && (charts || !unseen(enemyBrain_))) enemy(enemyPos_.x, enemyPos_.z);
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& sq : squadMonsters_) if (!sq.falling() && (charts || !unseen(sq.brain))) enemy(sq.pos.x, sq.pos.z);
    }
    // Ore veins (Mining's Prospector, Cartographer's Seam Charts), the nearest unworked one named
    // (Mining's Vein Sense); chests and caches (Cartographer's Secret Ways). Drawn as named places.
    {
        const auto& pk = player_->perks();
        if (pk.has(UtilityPerks::MINE_PROSPECTOR) || pk.has(UtilityPerks::MAP_VEINS) || pk.has(UtilityPerks::MINE_VEIN_SENSE)) {
            const auto& vs = StoryData::veins(veinsZone_);
            int nearest = -1; float nd = 1e9f;
            for (int i = 0; i < (int) vs.size() && i < (int) veins_.size(); ++i) {
                if (veins_[i].hits <= 0) continue;
                float dx = vs[i].x - playerPos_.x, dz = vs[i].z - playerPos_.z;
                if (dx * dx + dz * dz < nd) { nd = dx * dx + dz * dz; nearest = i; }
                if (pk.has(UtilityPerks::MINE_PROSPECTOR) || pk.has(UtilityPerks::MAP_VEINS))
                    m.push_back("L|" + f(vs[i].x) + "|" + f(vs[i].z) + "|" + std::string(oreName(vs[i].kind)) + " seam");
            }
            if (nearest >= 0 && pk.has(UtilityPerks::MINE_VEIN_SENSE))
                m.push_back("L|" + f(vs[nearest].x) + "|" + f(vs[nearest].z) + "|Nearest seam");
        }
        for (const auto& o : Interactables::forZone(storyBoundTo_ ? story_.zone() : -1)) {
            if (objectUsed(o)) continue;
            bool loot = o.gold || o.stones || o.components;
            if (pk.has(UtilityPerks::MAP_PRIZES) && (o.id == "secret_chest_silo" || o.id == "esc_cache"))
                m.push_back("L|" + f(o.x) + "|" + f(o.z) + "|Wanderer's gear");
            else if (loot && (pk.has(UtilityPerks::MAP_PRIZES) || (pk.has(UtilityPerks::MAP_SECRETS) && objectNeedsMet(o))))
                m.push_back("L|" + f(o.x) + "|" + f(o.z) + "|" + o.name);
            else if (!loot && !o.lore.empty() && pk.has(UtilityPerks::MAP_LORE))
                m.push_back("L|" + f(o.x) + "|" + f(o.z) + "|" + o.name);
        }
        if (pk.has(UtilityPerks::MAP_LORE) && storyBoundTo_ && story_.zone() == StoryData::kSiloLine && !story_.hasFlag("cauldron_done"))
            m.push_back("L|" + f(kCauldronX) + "|" + f(kCauldronZ) + "|Old camp");
        if (pk.has(UtilityPerks::MAP_HERBS) || pk.has(UtilityPerks::HRB_HERB_SENSE)) {
            const auto& hs = StoryData::herbs(herbsZone_);
            for (int i = 0; i < (int) hs.size() && i < (int) herbs_.size(); i++)
                if (herbs_[i].ready) m.push_back("L|" + f(hs[i].x) + "|" + f(hs[i].z) + "|" + std::string(herbName(hs[i].kind)));
        }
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
        if (campsOpen())   // the slaver camps still held (SlaverCamps.h)
            for (int i = 0; i < Slavers::count(); ++i)
                if (player_->camps().held(i)) m.push_back("B|" + f(Slavers::sites()[i].x) + "|" + f(Slavers::sites()[i].z));
        if (t.kind == StoryDirector::Target::POINT) { has = true; tx = t.x; tz = t.z; }
        if (t.kind == StoryDirector::Target::ENEMY && bestD < 1e8f) { has = true; tx = bestX; tz = bestZ; }
        if (has) m.push_back("Q|" + f(tx) + "|" + f(tz) + "|" + t.label);
    }
    std::lock_guard<std::mutex> l(navMutex_);
    navMarkers_.swap(m);
    navHasTarget_ = has;
    navPerson_.store(has && t.kind == StoryDirector::Target::NPC);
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

#ifdef __ANDROID__
jobjectArray Renderer::getMapEntities(JNIEnv* env) {
    // Same as getFogOfWar() above: this is polled before player_ exists too.
    if (!player_) return (jobjectArray) env->NewObjectArray(0, env->FindClass("java/lang/String"), env->NewStringUTF(""));

    // Return player pos and monster pos
    std::vector<std::string> entities;
    entities.push_back("PLAYER|" + std::to_string(playerPos_.x) + "|" + std::to_string(playerPos_.z));
    if (currentMonster_ && !unseen(enemyBrain_)) {
        entities.push_back("ENEMY|" + std::to_string(enemyPos_.x) + "|" + std::to_string(enemyPos_.z));
    }
    {
        // squadMonsters_ is written from the render thread (spawnMonster()/
        // render()) while this runs on the UI thread (Kotlin's minimap
        // refresh timer calls straight into this JNI method) - must lock
        // to read it safely. See squadMutex_'s declaration in Renderer.h.
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& squadMember : squadMonsters_) {
            if (squadMember.falling() || unseen(squadMember.brain)) continue;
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
#endif

bool Renderer::handleForgeRequest() {
    if (!inSafePlace()) {
        aout << "Cannot forge in combat!" << std::endl;
        return false;
    }
    auto newItem = SmithingSystem::createGear("Steel Sword", Slot::HAND_R, MetalType::STEEL, 3, ManaStoneRank::UNCOMMON);
    if (!player_->equipItem(newItem)) { player_->addItemToInventory(newItem); return true; }   // (a spell's on the quick attack)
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
    {   // The forge level is the account's: the best Smithing any character has reached.
        std::lock_guard<std::mutex> g(accountMutex());
        account().forgeLevel = std::max(account().forgeLevel, player_->getTreeEffectiveLevel(SkillTreeData::kSmithingTree));
    }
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
        c.skipLessons = skipLessonsNext_.exchange(false);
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
        if (testStage_.load() == 1) testFor_ = player_.get();   // a test run's character: set up as its story binds
        skipLessonsFor_ = c.skipLessons ? player_.get() : nullptr;
        enterStage(1);
    }
}

std::shared_ptr<SkeletalModel> Renderer::loadLod(AAssetManager* assetManager, const std::string& path,
                                                 const SkeletalModel& full) {
    // <name>_lod.glb ships without images and wears the full model's - unless it was baked with UVs of
    // its own (tools/warden/bake_down.py) and carries its own images.
    auto lod = SkeletalModel::load(assetManager, path.substr(0, path.size() - 4) + "_lod.glb", "", {});
    if (lod && !lod->hasOwnTexture()) lod->shareTextures(full);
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
                    if (p.lod) gpuSkinner_.setShadowStandIn(*p.model, p.lod.get());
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
    if (!player_ || playerBodyType()) return nullptr;   // a body type has its own face
    const auto& heads = playerHeads_[playerIsFemale() ? 1 : 0];
    int face = player_->getAppearance().face;
    if (face < 0 || face >= (int) heads.size() || !heads[face].model) return nullptr;
    return &heads[face];
}

GpuSkinner::Recolor Renderer::playerRecolor(bool forHead) const {
    GpuSkinner::Recolor r;
    const HeadPreset* head = forHead ? playerHeadPreset() : nullptr;
    const auto& body = bodyRecolor_[playerIsFemale() ? 1 : 0];
    const BodyType* type = playerBodyType();
    const auto& map = head ? head->regionMap : type ? type->regions : body.map;
    const float* kRegionRefLuma = head ? head->luma : type ? type->luma : body.luma;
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
    // Tattoos (a body type's): the chosen design's channel, drawn with the recolour pass.
    if (type && !forHead && type->tattoos && a.tattoo >= 1 && a.tattoo <= 3) {
        r.tattooMap = type->tattoos->getTextureID();
        r.tattooPick = {a.tattoo == 1 ? 1.0f : 0.0f, a.tattoo == 2 ? 1.0f : 0.0f, a.tattoo == 3 ? 1.0f : 0.0f};
        any = true;
    }
    if (any) r.regionMap = map->getTextureID();
    return r;
}

// Native->Java hook telling Kotlin to show the death screen (see
// onPlayerDied() in MainActivity.kt), shared by handlePlayerDeath() and
// handlePlayerFallDeath() - both have already finished respawning the
// player at their last safe zone by the time this runs. Mirrors the
// openShopUI/openForgeUI native->Java hooks used elsewhere for UI triggers
// driven from engine state.
void Renderer::notifyPlayerDied() {
#ifndef __ANDROID__
    pcHud_.died = true;   // the PC's HUD says so; the respawn has already happened
    return;
#else
    JNIEnv *env;
    app_->activity->vm->AttachCurrentThread(&env, nullptr);
    jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
    jmethodID methodID = env->GetMethodID(clazz, "onPlayerDied", "()V");
    if (methodID) env->CallVoidMethod(app_->activity->javaGameActivity, methodID);
#endif
}

void Renderer::updateUI() {
    if (!player_) return;
#ifndef __ANDROID__
    // The PC has no Kotlin HUD: the same values go to pcHud_ for pc_main's debug HUD.
    pcHud_.level = player_->getLevel();
    pcHud_.health = player_->getHealthPercent();
    pcHud_.mana = player_->getManaPercent();
    pcHud_.stamina = player_->getStaminaPercent();
    pcHud_.hpMax = (int) std::lround(player_->getMaxHealth());
    pcHud_.hp = std::clamp((int) std::ceil(player_->getHealth()), 0, pcHud_.hpMax);
    pcHud_.mpMax = (int) std::lround(player_->getMaxMana());
    pcHud_.mp = (int) std::lround(player_->getMaxMana() * pcHud_.mana / 100.0f);
    pcHud_.spMax = (int) std::lround(player_->getMaxStamina());
    pcHud_.sp = (int) std::lround(player_->getMaxStamina() * pcHud_.stamina / 100.0f);
    pcHud_.conditions.clear();
    {
        float left, dps;
        const auto& fx = player_->getEffects();
        if (fx.sum(EffectType::BURN, left, dps)) pcHud_.conditions.push_back({"Burning", "icons/skills/element_fire.png", true, left, dps * player_->perks().dotMult()});
        if (fx.sum(EffectType::POISON, left, dps)) pcHud_.conditions.push_back({"Poisoned", "ui_gem_green", true, left, dps * player_->perks().dotMult()});
        if (fx.sum(EffectType::SLOW, left, dps)) pcHud_.conditions.push_back({"Slowed", "ui_gem_blue", true, left, 0});
        if (fx.sum(EffectType::BLEED, left, dps)) pcHud_.conditions.push_back({"Bleeding", "ui_gem_red", true, left, dps * player_->perks().dotMult()});
        if (player_->isWardActive()) {
            const char* kWards[4] = {"fire", "water", "wind", "earth"};
            const char* kNames[4] = {"Fire ward", "Water ward", "Wind ward", "Earth ward"};
            int e = (int) player_->getCurrentWard();
            bool known = e >= 0 && e < 4;
            pcHud_.conditions.push_back({known ? kNames[e] : "Ward", known ? std::string("icons/skills/element_") + kWards[e] + ".png" : "ui_gem_blue", false, 0, player_->wardShield()});   // (its strength left, as the Aegis shows)
        }
        if (player_->getShield() >= 1.0f) pcHud_.conditions.push_back({"Aegis", "ui/icons/shield.png", false, 0, player_->getShield()});
    }
    pcHud_.objective = objectiveText();
    pcHud_.className = player_->getClassName();
    pcHud_.orderName = player_->getOrderName();
    pcHud_.rank = ManagementSystem::getRankName(player_->getRank());
    pcHud_.title = player_->getCurrentTitleName();
    pcHud_.canPortal = state_ == GameState::BASE;
    pcHud_.questStatus = 0;
    for (const auto& npc : currentZone_.settlementNPCs)
        if (npc.role == NPC::Role::QUEST_GIVER)
            pcHud_.questStatus = std::max(pcHud_.questStatus, player_->getQuestManager().markerFor(npc.name));
    return;
#else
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
#endif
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
    // (The PC sets msaaSamples_ from its settings before the window is made: 4x through ANGLE costs a
    // laptop GPU a third of its frame rate, 14 Dec.)
    const EGLint samples = std::clamp(msaaSamples_.load(), 0, 8);
    const EGLint msaaAttribs[] = {
            EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
            EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
            EGL_BLUE_SIZE, 8,
            EGL_GREEN_SIZE, 8,
            EGL_RED_SIZE, 8,
            EGL_DEPTH_SIZE, 24,
            EGL_SAMPLE_BUFFERS, 1,
            EGL_SAMPLES, samples,
            EGL_NONE
    };

    // The default display is probably what you want on Android
    auto display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    eglInitialize(display, nullptr, nullptr);

    // figure out how many configs there are
    EGLint numConfigs = 0;
    const EGLint *chosenAttribs = msaaAttribs;
    {   // timing: `adb shell setprop debug.rifts.nomsaa 1` (then restart) draws without MSAA
        char v[PROP_VALUE_MAX] = {0};
        if (__system_property_get("debug.rifts.nomsaa", v) > 0 && v[0] == '1') chosenAttribs = attribs;
        if (samples <= 1) chosenAttribs = attribs;
    }
    eglChooseConfig(display, chosenAttribs, nullptr, 0, &numConfigs);
    if (numConfigs <= 0) {
        chosenAttribs = attribs;
        eglChooseConfig(display, chosenAttribs, nullptr, 0, &numConfigs);
    }
    aout << "MSAA " << (chosenAttribs == msaaAttribs ? std::to_string(samples) + "x" : std::string("off")) << std::endl;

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
    nativeW_ = ANativeWindow_getWidth(app_->window);
    nativeH_ = ANativeWindow_getHeight(app_->window);
    appliedScale_ = 1.0f;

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
    TextureAsset::setAssetManager(app_->activity->assetManager);   // ASTC copies of model images (assets/texc)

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
    // The render scale: the window's buffers shrink and the compositor
    // stretches them back (the EGL surface follows after the next swap).
    float want = std::clamp(settingRenderScale_.load(), 0.5f, 1.0f);
    // Higher definition (graphics pass, 28 Nov): High and Ultra draw the scene above the screen's
    // resolution and the compositor scales it down (supersampling, as the creator does), on top
    // of 4x MSAA. "Lower resolution" still wins. `--ef superscale` tries others.
    if (want >= 0.99f) {
        static const float kSuper[4] = {1.0f, 1.0f, 1.2f, 1.5f};   // 28 Nov horde: 24 fps at 1x, 19 at 1.25x, 17 at 1.5x
        float forced = debugSuperScale_.load();
        want = forced > 0.0f ? std::clamp(forced, 1.0f, 2.0f) : kSuper[std::clamp(quality(), 0, 3)];
        // At the screen's own resolution the auto resolution may draw it smaller (autoResolution).
        if (want <= 1.01f && settingAutoRes_.load()) want = autoScale_;
    }
    // The character creator draws at 1.5x the screen's resolution and the compositor scales it down
    // (supersampling, 1.5x: 2x fell to 24 fps in the face close-up): its edges and skin come out finer
    // (Cameron, 22 Nov: "jagged edges, blurry skin"). `--ef creatorscale` tries others.
    if (creatorMode_) want = std::clamp(creatorScale_.load(), 1.0f, 2.0f);
    if (app_->window && nativeW_ > 0 && fabsf(want - appliedScale_) > 0.01f) {
        int w = std::max(1, (int) (nativeW_ * want)), h = std::max(1, (int) (nativeH_ * want));
        bool native = want >= 0.99f && want <= 1.01f;
        ANativeWindow_setBuffersGeometry(app_->window, native ? 0 : w, native ? 0 : h, 0);
        appliedScale_ = want;
        aout << "GFX: render scale " << want << " (" << w << "x" << h << " of " << nativeW_ << "x" << nativeH_ << ")" << std::endl;
    }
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
             // The one-handed sword's own moves (tools/warden/sw_styles.py).
             {"sw_cut", "sw_cut", true}, {"sw_back", "sw_back", true}, {"sw_lunge", "sw_lunge", true}, {"sw_heavy", "sw_heavy", true}, {"sw_slice", "sw_slice", true},
             {"sw_walk", "sw_walk"}, {"sw_run", "sw_run"},   // its walk and run (tools/warden/sw_walk.py)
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
             // Each element's own casts (tools/warden/mag_styles.py).
             {"mag_fire_jab", "mag_fire_jab", true}, {"mag_fire_hook", "mag_fire_hook", true}, {"mag_fire_drive", "mag_fire_drive", true},
             {"mag_fire_lash", "mag_fire_lash", true}, {"mag_fire_rise", "mag_fire_rise", true}, {"mag_fire_sweep", "mag_fire_sweep", true},
             {"mag_fire_cataclysm", "mag_fire_cataclysm", true},
             {"mag_fire_cross", "mag_fire_cross", true}, {"mag_fire_twin", "mag_fire_twin", true}, {"mag_fire_rise2", "mag_fire_rise2", true},
             {"mag_fire_sweep2", "mag_fire_sweep2", true}, {"mag_fire_cataclysm2", "mag_fire_cataclysm2", true},
             {"mag_water_a", "mag_water_a", true}, {"mag_water_b", "mag_water_b", true}, {"mag_water_c", "mag_water_c", true}, {"mag_water_wide", "mag_water_wide", true}, {"mag_water_ult", "mag_water_ult", true},
             {"mag_water_b2", "mag_water_b2", true}, {"mag_water_c2", "mag_water_c2", true}, {"mag_water_wide2", "mag_water_wide2", true}, {"mag_water_ult2", "mag_water_ult2", true},
             {"mag_wind_a", "mag_wind_a", true}, {"mag_wind_b", "mag_wind_b", true}, {"mag_wind_c", "mag_wind_c", true}, {"mag_wind_wide", "mag_wind_wide", true}, {"mag_wind_ult", "mag_wind_ult", true},
             {"mag_wind_b2", "mag_wind_b2", true}, {"mag_wind_c2", "mag_wind_c2", true}, {"mag_wind_wide2", "mag_wind_wide2", true}, {"mag_wind_ult2", "mag_wind_ult2", true},
             {"mag_earth_a", "mag_earth_a", true}, {"mag_earth_b", "mag_earth_b", true}, {"mag_earth_c", "mag_earth_c", true}, {"mag_earth_wide", "mag_earth_wide", true}, {"mag_earth_ult", "mag_earth_ult", true},
             {"mag_earth_b2", "mag_earth_b2", true}, {"mag_earth_c2", "mag_earth_c2", true}, {"mag_earth_wide2", "mag_earth_wide2", true}, {"mag_earth_ult2", "mag_earth_ult2", true},
             // Each spell its own move (Cameron, 14 Dec): the second spell (bolt) and the fourth (wave) no longer
             // borrow the first's last cast and the third's (tools/warden/moves.py).
             {"mag_water_bolt", "mag_water_bolt", true}, {"mag_water_bolt2", "mag_water_bolt2", true}, {"mag_water_wave", "mag_water_wave", true}, {"mag_water_wave2", "mag_water_wave2", true},
             {"mag_wind_bolt", "mag_wind_bolt", true}, {"mag_wind_bolt2", "mag_wind_bolt2", true}, {"mag_wind_wave", "mag_wind_wave", true}, {"mag_wind_wave2", "mag_wind_wave2", true},
             {"mag_earth_bolt", "mag_earth_bolt", true}, {"mag_earth_bolt2", "mag_earth_bolt2", true}, {"mag_earth_wave", "mag_earth_wave", true}, {"mag_earth_wave2", "mag_earth_wave2", true},
             // Any spell with a staff in hand: the caster's staff's clips, as casts and not its blows.
             {"mag_staff_bolt", "stf_cast_bolt", true}, {"mag_staff_push", "stf_cast_push", true},
             {"mag_staff_ground", "stf_cast_ground", true}, {"mag_staff_channel", "stf_cast_channel", true}, {"mag_staff_sweep", "stf_cast_sweep", true}, {"mag_staff_rise", "stf_cast_rise", true}, {"mag_staff_circle", "stf_cast_circle", true}, {"mag_staff_cut", "stf_cast_cut", true}, {"mag_staff_spin", "stf_cast_spin", true}, {"mag_staff_flurry", "stf_cast_flurry", true}, {"mag_staff_thrust", "stf_cast_thrust", true}, {"mag_staff_leap", "stf_cast_leap", true},
             {"hit", "Hit_Reaction_1"},
             {"parry", "Sword_Parry_Backward"},
             {"guard_x", "guard_x"},   // the PC's held guard: forearms crossed (tools/warden/guard_pose.py)
             {"death", "dying_backwards"},
             // The greatsword's styles (tools/warden/gs_styles.py), under their own names.
             {"gs_walk", "gs_walk"}, {"gs_run", "gs_run"}, {"gs_draw", "gs_draw"}, {"gs_sheathe", "gs_sheathe"},
             {"gs_dodge", "gs_dodge"}, {"gs_block", "gs_block"}, {"gs_hit_light", "gs_hit_light"},
             {"gs_hit_heavy", "gs_hit_heavy"}, {"gs_stagger", "gs_stagger"}, {"gs_death", "gs_death"},
             {"gs_mt_idle", "gs_mt_idle"}, {"gs_mt_talho", "gs_mt_talho", true}, {"gs_mt_reves", "gs_mt_reves", true},
             {"gs_mt_altibaxo", "gs_mt_altibaxo", true}, {"gs_mt_cycle", "gs_mt_cycle"},
             {"gs_mt_cycle_advance", "gs_mt_cycle_advance", true}, {"gs_mt_cycle_retreat", "gs_mt_cycle_retreat", true},
             {"gs_mt_spin_clear", "gs_mt_spin_clear", true},
             {"gs_zw_idle", "gs_zw_idle"}, {"gs_zw_overhead", "gs_zw_overhead", true}, {"gs_zw_sweep", "gs_zw_sweep", true},
             {"gs_zw_grip_switch", "gs_zw_grip_switch"}, {"gs_zw_half_idle", "gs_zw_half_idle"},
             {"gs_zw_half_thrust", "gs_zw_half_thrust", true}, {"gs_zw_pommel", "gs_zw_pommel", true},
             {"gs_zw_hook_pull", "gs_zw_hook_pull", true}, {"gs_zw_grip_return", "gs_zw_grip_return"},
             {"gs_sp_guard_head", "gs_sp_guard_head"}, {"gs_sp_guard_iron", "gs_sp_guard_iron"},
             {"gs_sp_guard_change", "gs_sp_guard_change"}, {"gs_sp_guard_change_back", "gs_sp_guard_change_back"},
             {"gs_sp_pass_cut", "gs_sp_pass_cut", true}, {"gs_sp_feint", "gs_sp_feint", true}, {"gs_sp_thrust", "gs_sp_thrust", true},
             {"gs_sp_parry_riposte", "gs_sp_parry_riposte", true},
             // Sword and shield (tools/warden/ss_styles.py).
             {"ss_idle_relaxed", "ss_idle_relaxed"}, {"ss_walk", "ss_walk"}, {"ss_run", "ss_run"},
             {"ss_draw", "ss_draw"}, {"ss_sheathe", "ss_sheathe"}, {"ss_dodge", "ss_dodge"},
             {"ss_hit_light", "ss_hit_light"}, {"ss_hit_heavy", "ss_hit_heavy"}, {"ss_stagger", "ss_stagger"},
             {"ss_death", "ss_death"}, {"ss_buck_idle", "ss_buck_idle"}, {"ss_buck_cut", "ss_buck_cut", true},
             {"ss_buck_bind", "ss_buck_bind"}, {"ss_buck_shield_strike", "ss_buck_shield_strike", true},
             {"ss_buck_thrust", "ss_buck_thrust", true}, {"ss_wall_idle", "ss_wall_idle"},
             {"ss_wall_stab", "ss_wall_stab", true}, {"ss_wall_boss_punch", "ss_wall_boss_punch", true},
             {"ss_wall_brace", "ss_wall_brace"}, {"ss_wall_advance", "ss_wall_advance", true},
             {"ss_round_idle", "ss_round_idle"}, {"ss_round_cut", "ss_round_cut", true},
             {"ss_round_rim_strike", "ss_round_rim_strike", true},
             {"ss_round_hook_pull", "ss_round_hook_pull", true}, {"ss_round_combo", "ss_round_combo", true},
             {"ss_shield_raise", "ss_shield_raise"}, {"ss_shield_cover_ally", "ss_shield_cover_ally", true},
             {"ss_shield_bash", "ss_shield_bash", true}, {"ss_shield_hold_ward", "ss_shield_hold_ward", true},
             // The bow (tools/warden/bow_styles.py).
             {"bow_idle_relaxed", "bow_idle_relaxed"}, {"bow_walk", "bow_walk"}, {"bow_run", "bow_run"},
             {"bow_draw", "bow_draw"}, {"bow_sheathe", "bow_sheathe"}, {"bow_dodge", "bow_dodge"},
             {"bow_hit_light", "bow_hit_light"}, {"bow_hit_heavy", "bow_hit_heavy"}, {"bow_stagger", "bow_stagger"},
             {"bow_death", "bow_death"}, {"bow_draw_arrow", "bow_draw_arrow"}, {"bow_aim_walk", "bow_aim_walk"},
             {"bow_melee_bash", "bow_melee_bash", true}, {"bow_horse_idle", "bow_horse_idle"},
             {"bow_horse_quick_shot", "bow_horse_quick_shot", true},
             {"bow_horse_run_shot", "bow_horse_run_shot", true},
             {"bow_horse_back_shot", "bow_horse_back_shot", true}, {"bow_horse_rapid", "bow_horse_rapid", true},
             {"bow_long_idle", "bow_long_idle"}, {"bow_long_draw_hold", "bow_long_draw_hold"},
             {"bow_long_release", "bow_long_release", true}, {"bow_long_volley", "bow_long_volley", true},
             {"bow_long_stake", "bow_long_stake", true}, {"bow_kyu_idle", "bow_kyu_idle"},
             {"bow_kyu_raise_draw", "bow_kyu_raise_draw"}, {"bow_kyu_release", "bow_kyu_release", true},
             {"bow_kyu_aimed_shot", "bow_kyu_aimed_shot", true},
             // The spear (tools/warden/spr_styles.py).
             {"spr_idle_relaxed", "spr_idle_relaxed"}, {"spr_walk", "spr_walk"}, {"spr_run", "spr_run"},
             {"spr_draw", "spr_draw"}, {"spr_sheathe", "spr_sheathe"}, {"spr_dodge", "spr_dodge"},
             {"spr_hit_light", "spr_hit_light"}, {"spr_hit_heavy", "spr_hit_heavy"}, {"spr_stagger", "spr_stagger"},
             {"spr_death", "spr_death"}, {"spr_throw", "spr_throw", true}, {"spr_vault", "spr_vault", true},
             {"spr_qiang_idle", "spr_qiang_idle"}, {"spr_qiang_thrust", "spr_qiang_thrust", true},
             {"spr_qiang_lan_na_zha", "spr_qiang_lan_na_zha", true}, {"spr_qiang_sweep", "spr_qiang_sweep", true},
             {"spr_qiang_spin", "spr_qiang_spin", true}, {"spr_fior_idle_high", "spr_fior_idle_high"},
             {"spr_fior_idle_low", "spr_fior_idle_low"}, {"spr_fior_cover_thrust", "spr_fior_cover_thrust", true},
             {"spr_fior_overhead_thrust", "spr_fior_overhead_thrust", true},
             {"spr_fior_butt_strike", "spr_fior_butt_strike", true}, {"spr_shld_idle", "spr_shld_idle"},
             {"spr_shld_overhand_stab", "spr_shld_overhand_stab", true},
             {"spr_shld_hook_stab", "spr_shld_hook_stab", true}, {"spr_shld_brace", "spr_shld_brace"},
             // The longsword (tools/warden/ls_styles.py).
             {"ls_idle_relaxed", "ls_idle_relaxed"}, {"ls_walk", "ls_walk"}, {"ls_run", "ls_run"},
             {"ls_draw", "ls_draw"}, {"ls_sheathe", "ls_sheathe"}, {"ls_dodge", "ls_dodge"},
             {"ls_hit_light", "ls_hit_light"}, {"ls_hit_heavy", "ls_hit_heavy"}, {"ls_stagger", "ls_stagger"},
             {"ls_death", "ls_death"}, {"ls_lich_idle", "ls_lich_idle"},
             {"ls_lich_zornhau", "ls_lich_zornhau", true}, {"ls_lich_zwerchhau", "ls_lich_zwerchhau", true},
             {"ls_lich_krumphau", "ls_lich_krumphau", true}, {"ls_lich_schielhau", "ls_lich_schielhau", true},
             {"ls_lich_scheitelhau", "ls_lich_scheitelhau", true}, {"ls_lich_combo", "ls_lich_combo", true},
             {"ls_fior_idle", "ls_fior_idle"}, {"ls_fior_guard_window", "ls_fior_guard_window"},
             {"ls_fior_fendente", "ls_fior_fendente", true}, {"ls_fior_boar_thrust", "ls_fior_boar_thrust", true},
             {"ls_fior_cross_disarm", "ls_fior_cross_disarm", true},
             {"ls_fior_pommel_throw", "ls_fior_pommel_throw", true}, {"ls_harn_grip_switch", "ls_harn_grip_switch"},
             {"ls_harn_idle", "ls_harn_idle"}, {"ls_harn_thrust", "ls_harn_thrust", true},
             {"ls_harn_mordhau", "ls_harn_mordhau", true}, {"ls_harn_bind_throw", "ls_harn_bind_throw", true},
             {"ls_harn_grip_return", "ls_harn_grip_return"},
             // Twin blades and daggers (tools/warden/tb_dg_styles.py).
             {"tb_idle_relaxed", "tb_idle_relaxed"}, {"tb_walk", "tb_walk"}, {"tb_run", "tb_run"},
             {"tb_draw", "tb_draw"}, {"tb_sheathe", "tb_sheathe"}, {"tb_dodge", "tb_dodge"},
             {"tb_hit_light", "tb_hit_light"}, {"tb_hit_heavy", "tb_hit_heavy"}, {"tb_stagger", "tb_stagger"},
             {"tb_death", "tb_death"}, {"tb_weave_idle", "tb_weave_idle"}, {"tb_weave_cycle", "tb_weave_cycle"},
             {"tb_weave_scissor", "tb_weave_scissor", true}, {"tb_weave_spin", "tb_weave_spin", true},
             {"tb_weave_lunge", "tb_weave_lunge", true}, {"tb_ls_idle", "tb_ls_idle"},
             {"tb_ls_parry_strike", "tb_ls_parry_strike", true}, {"tb_ls_thrust", "tb_ls_thrust", true},
             {"tb_ls_trap", "tb_ls_trap", true}, {"tb_ls_close_stab", "tb_ls_close_stab", true},
             {"dg_idle_relaxed", "dg_idle_relaxed"}, {"dg_walk", "dg_walk"}, {"dg_run", "dg_run"},
             {"dg_draw", "dg_draw"}, {"dg_sheathe", "dg_sheathe"}, {"dg_dodge", "dg_dodge"},
             {"dg_hit_light", "dg_hit_light"}, {"dg_hit_heavy", "dg_hit_heavy"}, {"dg_stagger", "dg_stagger"},
             {"dg_death", "dg_death"}, {"dg_rev_idle", "dg_rev_idle"}, {"dg_rev_slash_combo", "dg_rev_slash_combo", true},
             {"dg_rev_hook", "dg_rev_hook", true}, {"dg_rev_down_stab", "dg_rev_down_stab", true},
             {"dg_rev_backstab", "dg_rev_backstab", true}, {"dg_lock_idle", "dg_lock_idle"},
             {"dg_lock_catch_disarm", "dg_lock_catch_disarm", true}, {"dg_lock_arm_break", "dg_lock_arm_break", true},
             {"dg_lock_throw", "dg_lock_throw", true}, {"dg_throw_single", "dg_throw_single", true},
             {"dg_throw_fan", "dg_throw_fan", true}, {"dg_throw_draw", "dg_throw_draw", true},
             // Fist weapons and the staff (tools/warden/fst_styles.py, stf_styles.py).
             {"fst_idle_relaxed", "fst_idle_relaxed"}, {"fst_walk", "fst_walk"}, {"fst_run", "fst_run"},
             {"fst_dodge", "fst_dodge"}, {"fst_hit_light", "fst_hit_light"}, {"fst_hit_heavy", "fst_hit_heavy"},
             {"fst_stagger", "fst_stagger"}, {"fst_death", "fst_death"}, {"fst_cae_idle", "fst_cae_idle"},
             {"fst_cae_jab", "fst_cae_jab", true}, {"fst_cae_cross", "fst_cae_cross", true},
             {"fst_cae_overhand", "fst_cae_overhand", true}, {"fst_cae_ground_slam", "fst_cae_ground_slam", true},
             {"fst_pank_idle", "fst_pank_idle"}, {"fst_pank_strike_combo", "fst_pank_strike_combo", true},
             {"fst_pank_clinch", "fst_pank_clinch", true}, {"fst_pank_knee", "fst_pank_knee", true},
             {"fst_pank_hip_throw", "fst_pank_hip_throw", true}, {"fst_pank_ground_pound", "fst_pank_ground_pound", true},
             {"fst_foc_idle", "fst_foc_idle"}, {"fst_foc_cast_bolt", "fst_foc_cast_bolt", true},
             {"fst_foc_cast_charged", "fst_foc_cast_charged", true}, {"fst_foc_ward", "fst_foc_ward", true},
             {"fst_foc_palm_strike", "fst_foc_palm_strike", true},
             {"stf_idle_relaxed", "stf_idle_relaxed"}, {"stf_walk", "stf_walk"}, {"stf_run", "stf_run"},
             {"stf_draw", "stf_draw"}, {"stf_sheathe", "stf_sheathe"}, {"stf_dodge", "stf_dodge"},
             {"stf_hit_light", "stf_hit_light"}, {"stf_hit_heavy", "stf_hit_heavy"}, {"stf_stagger", "stf_stagger"},
             {"stf_death", "stf_death"}, {"stf_qs_idle", "stf_qs_idle"}, {"stf_qs_overhead", "stf_qs_overhead", true},
             {"stf_qs_thrust", "stf_qs_thrust", true}, {"stf_qs_back_end", "stf_qs_back_end", true},
             {"stf_qs_block", "stf_qs_block", true}, {"stf_bo_idle", "stf_bo_idle"}, {"stf_bo_spin", "stf_bo_spin"},
             {"stf_bo_sweep", "stf_bo_sweep", true}, {"stf_bo_combo", "stf_bo_combo", true},
             {"stf_bo_vault", "stf_bo_vault", true}, {"stf_cast_idle", "stf_cast_idle"},
             {"stf_cast_bolt", "stf_cast_bolt", true}, {"stf_cast_channel", "stf_cast_channel", true},
             {"stf_cast_ground", "stf_cast_ground", true}, {"stf_cast_push", "stf_cast_push", true},
             // Axes, maces and hammers (tools/warden/ax_styles.py, mh_styles.py).
             {"ax_idle_relaxed", "ax_idle_relaxed"}, {"ax_walk", "ax_walk"}, {"ax_run", "ax_run"}, {"ax_draw", "ax_draw"},
             {"ax_sheathe", "ax_sheathe"}, {"ax_dodge", "ax_dodge"}, {"ax_hit_light", "ax_hit_light"}, {"ax_hit_heavy", "ax_hit_heavy"},
             {"ax_stagger", "ax_stagger"}, {"ax_death", "ax_death"}, {"ax_dane_idle", "ax_dane_idle"},
             {"ax_dane_overhead", "ax_dane_overhead", true}, {"ax_dane_diagonal", "ax_dane_diagonal", true},
             {"ax_dane_hook_pull", "ax_dane_hook_pull", true}, {"ax_dane_spin", "ax_dane_spin", true},
             {"ax_dane_haft_jab", "ax_dane_haft_jab", true}, {"ax_beard_idle", "ax_beard_idle"},
             {"ax_beard_chop", "ax_beard_chop", true}, {"ax_beard_shield_hook", "ax_beard_shield_hook", true},
             {"ax_beard_hook_chop", "ax_beard_hook_chop", true}, {"ax_beard_combo", "ax_beard_combo", true},
             {"ax_throw", "ax_throw", true}, {"ax_throw_charge", "ax_throw_charge", true},
             {"mh_idle_relaxed", "mh_idle_relaxed"}, {"mh_walk", "mh_walk"}, {"mh_run", "mh_run"}, {"mh_draw", "mh_draw"},
             {"mh_sheathe", "mh_sheathe"}, {"mh_dodge", "mh_dodge"}, {"mh_hit_light", "mh_hit_light"}, {"mh_hit_heavy", "mh_hit_heavy"},
             {"mh_stagger", "mh_stagger"}, {"mh_death", "mh_death"}, {"mh_mace_idle", "mh_mace_idle"},
             {"mh_mace_strike", "mh_mace_strike", true}, {"mh_mace_backhand", "mh_mace_backhand", true},
             {"mh_mace_stun_blow", "mh_mace_stun_blow", true}, {"mh_poll_idle", "mh_poll_idle"},
             {"mh_poll_hammer", "mh_poll_hammer", true}, {"mh_poll_top_thrust", "mh_poll_top_thrust", true},
             {"mh_poll_hook", "mh_poll_hook", true}, {"mh_poll_butt_jab", "mh_poll_butt_jab", true},
             {"mh_poll_haft_block", "mh_poll_haft_block", true}, {"mh_great_idle", "mh_great_idle"},
             {"mh_great_swing", "mh_great_swing", true}, {"mh_great_slam", "mh_great_slam", true},
             {"mh_great_spin", "mh_great_spin", true},
             // The katana and the chakram (tools/warden/kat_styles.py, chk_styles.py).
             {"kat_idle_relaxed", "kat_idle_relaxed"}, {"kat_walk", "kat_walk"}, {"kat_run", "kat_run"}, {"kat_draw", "kat_draw"},
             {"kat_sheathe", "kat_sheathe"}, {"kat_dodge", "kat_dodge"}, {"kat_hit_light", "kat_hit_light"},
             {"kat_hit_heavy", "kat_hit_heavy"}, {"kat_stagger", "kat_stagger"}, {"kat_death", "kat_death"},
             {"kat_iai_ready", "kat_iai_ready"}, {"kat_iai_nukitsuke", "kat_iai_nukitsuke", true},
             {"kat_iai_kirioroshi", "kat_iai_kirioroshi", true}, {"kat_iai_chiburi", "kat_iai_chiburi", true},
             {"kat_iai_noto", "kat_iai_noto", true}, {"kat_ken_idle", "kat_ken_idle"},
             {"kat_ken_stance_jodan", "kat_ken_stance_jodan"}, {"kat_ken_kesa_giri", "kat_ken_kesa_giri", true},
             {"kat_ken_kiri_age", "kat_ken_kiri_age", true}, {"kat_ken_tsuki", "kat_ken_tsuki", true},
             {"kat_ken_combo", "kat_ken_combo", true},
             {"chk_idle_relaxed", "chk_idle_relaxed"}, {"chk_walk", "chk_walk"}, {"chk_run", "chk_run"}, {"chk_draw", "chk_draw"},
             {"chk_sheathe", "chk_sheathe"}, {"chk_dodge", "chk_dodge"}, {"chk_hit_light", "chk_hit_light"},
             {"chk_hit_heavy", "chk_hit_heavy"}, {"chk_stagger", "chk_stagger"}, {"chk_death", "chk_death"},
             {"chk_nih_idle", "chk_nih_idle"}, {"chk_nih_finger_spin", "chk_nih_finger_spin", true},
             {"chk_nih_flat_throw", "chk_nih_flat_throw", true}, {"chk_nih_double", "chk_nih_double", true},
             {"chk_nih_catch", "chk_nih_catch"}, {"chk_held_idle", "chk_held_idle"},
             {"chk_held_slash_combo", "chk_held_slash_combo", true}, {"chk_held_parry", "chk_held_parry", true},
             {"chk_held_throw_close", "chk_held_throw_close", true}};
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
    mirrorLeftHand(*body);
    return body;
}

// The left hand's grip (the bow, a shield) mirrors the right hand's across
// the rig's symmetric joint frames.
void Renderer::mirrorLeftHand(SkeletalModel& body) {
    if (const Socket* rh = body.socket("RightHand")) {
        int lj = body.jointIndex("LeftHand");
        if (lj >= 0 && !body.socket("LeftHand")) {
            Socket lh = *rh;
            lh.joint = lj;
            lh.clipAdjustDeg.clear();
            const float d[4] = {-1, 1, 1, 1};
            for (int c = 0; c < 4; c++)
                for (int r = 0; r < 4; r++) lh.matrix[c * 4 + r] = rh->matrix[c * 4 + r] * d[r] * d[c];
            body.setSocket("LeftHand", lh);
        }
    }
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
                if (p.body != 0 && !hero->hasOwnTexture()) {
                    // A refitted piece wears the male piece's images (as loadGear()).
                    auto src = std::find_if(playerGear_.begin(), playerGear_.end(), [&](const GearPiece& m) {
                        return m.body == 0 && m.set == p.set && m.name == p.name; });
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
        wheatReady_ = wheat_.init();
        if (!wheatReady_) aout << "Wheat unavailable" << std::endl;
        else if (worldZone_ >= 0) buildWheat(worldZone_);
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
    if (playerSkeletalMale_) allyBodyMale_ = loadLod(assetManager, modelFile(assetManager, "warden.glb"), *playerSkeletalMale_);
    if (playerSkeletalFemale_) allyBodyFemale_ = loadLod(assetManager, modelFile(assetManager, "warden_f.glb"), *playerSkeletalFemale_);
    if (playerSkeletalMale_ && allyBodyMale_) gpuSkinner_.setShadowStandIn(*playerSkeletalMale_, allyBodyMale_.get());
    if (playerSkeletalFemale_ && allyBodyFemale_) gpuSkinner_.setShadowStandIn(*playerSkeletalFemale_, allyBodyFemale_.get());
    loadHeads(assetManager);
    // The live systems' numbers (GameConfig.h), and the authority's log to logcat.
    localAuthority().log = [](const std::string& line) { aout << line << std::endl; };
    // The server stubs (Services.h): offline fakes. A store grant lands in the account's shards.
    Services::hub().store.grant = [](int n) { std::lock_guard<std::mutex> g(accountMutex()); account().shards += n; };
    Services::hub().integrity.log = [](const std::string& line) { aout << line << std::endl; };
    if (AAsset* cfg = AAssetManager_open(assetManager, "config/game_config.json", AASSET_MODE_BUFFER)) {
        bool ok = localAuthority().editConfig().load(std::string((const char*) AAsset_getBuffer(cfg), AAsset_getLength(cfg)));
        AAsset_close(cfg);
        aout << "CONFIG: game_config.json " << (ok ? "loaded" : "DIDN'T PARSE, defaults used") << ", roster cap "
             << localAuthority().config().rosterCap << ", craft cap " << localAuthority().config().craftDailyCap << std::endl;
    }
    if (AAsset* names = AAssetManager_open(assetManager, "config/titles.json", AASSET_MODE_BUFFER)) {   // the title tree's names
        bool ok = TitleTree::loadNames(std::string((const char*) AAsset_getBuffer(names), AAsset_getLength(names)));
        AAsset_close(names);
        aout << "CONFIG: titles.json " << (ok ? "loaded" : "DIDN'T PARSE, defaults used") << std::endl;
    }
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
        loadBodyTypes(assetManager);
        playerCloak_.init(*playerSkeletalMale_);
        playerRightHandJoint_ = playerSkeletalMale_->jointIndex("RightHand");
        playerLeftHandJoint_ = playerSkeletalMale_->jointIndex("LeftHand");
        playerHeadJoint_ = playerSkeletalMale_->jointIndex("Head");
    }
    // Weapons are separate resources now (see buildWeaponModel()), loaded
    // un-normalized because they're authored in the hand joint's space.
    swordModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "sword.glb"), 150, 150, 160, false);
    greatswordModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "greatsword.glb"), 160, 160, 170, false);
    // The shields (docs/weapon_styles/02_SWORD_AND_SHIELD.md; tools/warden/shield_convention.py).
    for (const char* f : {"buckler.glb", "scutum.glb", "round_shield.glb"})
        shieldModels_[f] = GLBLoader::load(assetManager, modelFile(assetManager, f), 160, 160, 170, false);
    bowModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "longbow.glb"), 110, 80, 50, false);
    arrowModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "arrow.glb"), 150, 130, 100, false);
    spearModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "spear.glb"), 150, 130, 100, false);
    longswordModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "longsword.glb"), 160, 160, 170, false);
    daggerModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "dagger.glb"), 160, 160, 170, false);
    daggerRevModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "dagger_rev.glb"), 160, 160, 170, false);
    staffModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "staff.glb"), 150, 120, 90, false);
    mageStaffBackModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "mage_staff_back.glb"), 90, 60, 40, false);
    mageStaffModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "mage_staff.glb"), 90, 60, 40, false);
    katanaModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "katana.glb"), 160, 160, 170, false);
    sayaModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "saya.glb"), 30, 25, 22, false);
    chakramModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "chakram.glb"), 170, 170, 180, false);
    pickaxeModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "pickaxe.glb"), 120, 110, 100, false);
    {
        const char* files[4] = {"ore_iron.glb", "ore_steel.glb", "ore_mana.glb", "ore_spent.glb"};
        for (int i = 0; i < 4; i++) veinModels_[i] = GLBLoader::load(assetManager, modelFile(assetManager, files[i]), 120, 115, 110);
        herbModels_[0] = GLBLoader::load(assetManager, modelFile(assetManager, "props/bush.glb"), 90, 120, 70);
        herbModels_[1] = GLBLoader::load(assetManager, modelFile(assetManager, "props/reeds.glb"), 120, 130, 80);
    }
    daneAxeModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "dane_axe.glb"), 160, 160, 170, false);
    beardedAxeModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "bearded_axe.glb"), 160, 160, 170, false);
    maceModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "mace.glb"), 160, 160, 170, false);
    pollaxeModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "pollaxe.glb"), 160, 160, 170, false);
    greatHammerModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "great_hammer.glb"), 160, 160, 170, false);
    for (int f = 0; f < 2; f++)
        for (int foc = 0; foc < 2; foc++)
            for (int l = 0; l < 2; l++) {
                std::string file = std::string(foc ? "fst_focus_" : "fst_cestus_") + (l ? "l" : "r") + (f ? "_f" : "") + ".glb";
                fistModels_[f][foc][l] = SkeletalModel::load(assetManager, modelFile(assetManager, file), "", {});
            }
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
            {"combo", "Double_Combo_Attack", true},
            {"charged", "Charged_Slash"},
            {"kick", "Roundhouse_Kick", true},
            {"hook", "Left_Hook_from_Guard"},
            {"dodge", "Stand_Dodge"},
            {"block", "Sword_Parry_Backward"},
            {"roll", "Roll_Dodge_1", true},
            {"bash", "Shield_Push_Left", false, 0.3f},
            {"upslash", "Charged_Upward_Slash", false, 0.0f, 2.3f},
            {"reap", "Reaping_Swing", false, 1.2f, 5.0f},
            {"triple", "Triple_Combo_Attack", true, 0.0f, 3.2f},
            {"slam", "Charged_Ground_Slam"},
            {"leapslam", "Jump_and_Slam_Back_Down", true},
            {"sweep", "Leg_Sweep", true},
            {"pounce", "Run_and_Leap", true},
            {"back", "Walk_Fight_Back", true},
            {"strafeL", "Cautious_Crouch_Walk_Left", true},
            {"strafeR", "Cautious_Crouch_Walk_Right", true},
            {"taunt", "Chest_Pound_Taunt"}};
    orcSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "orc_footsoldier.glb"), "", {}, 145, 55, 30, orcClips);
    if (orcSkeletalModel_) {
        orcSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "orc_sockets.json"));
        mirrorLeftHand(*orcSkeletalModel_);   // shield bearers (docs/ENEMY_ROLES.md)
    }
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
             {"combo", "Double_Combo_Attack", true},
             {"charged", "Charged_Slash"},
             {"kick", "Roundhouse_Kick", true},
             {"hook", "Left_Hook_from_Guard"},
             {"dodge", "Stand_Dodge"},
             {"block", "Sword_Parry_Backward"},
             {"roll", "Roll_Dodge_1", true},
             {"bash", "Shield_Push_Left", false, 0.3f},
             {"upslash", "Charged_Upward_Slash", false, 0.0f, 2.3f},
             {"reap", "Reaping_Swing", false, 1.2f, 5.0f},
             {"triple", "Triple_Combo_Attack", true, 0.0f, 3.2f},
             {"slam", "Charged_Ground_Slam"},
             {"leapslam", "Jump_and_Slam_Back_Down", true},
             {"sweep", "Leg_Sweep", true},
             {"pounce", "Run_and_Leap", true},
             {"back", "Walk_Fight_Back", true},
             {"strafeL", "Cautious_Crouch_Walk_Left", true},
             {"strafeR", "Cautious_Crouch_Walk_Right", true},
             {"taunt", "Zombie_Scream"},
             {"shoot", "Archery_Shot"}});
    if (lizardSkeletalModel_) {
        lizardSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "lizardman_sockets.json"));
        mirrorLeftHand(*lizardSkeletalModel_);   // archers hold the bow there (docs/ENEMY_ROLES.md)
    }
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
             {"combo", "Double_Combo_Attack", true},
             {"charged", "Charged_Slash"},
             {"kick", "Roundhouse_Kick", true},
             {"hook", "Left_Hook_from_Guard"},
             {"dodge", "Stand_Dodge"},
             {"block", "Sword_Parry_Backward"},
             {"roll", "Roll_Dodge_1", true},
             {"bash", "Shield_Push_Left", false, 0.3f},
             {"upslash", "Charged_Upward_Slash", false, 0.0f, 2.3f},
             {"reap", "Reaping_Swing", false, 1.2f, 5.0f},
             {"triple", "Triple_Combo_Attack", true, 0.0f, 3.2f},
             {"slam", "Charged_Ground_Slam"},
             {"leapslam", "Jump_and_Slam_Back_Down", true},
             {"sweep", "Leg_Sweep", true},
             {"pounce", "Run_and_Leap", true},
             {"back", "Walk_Fight_Back", true},
             {"strafeL", "Cautious_Crouch_Walk_Left", true},
             {"strafeR", "Cautious_Crouch_Walk_Right", true},
             {"taunt", "Zombie_Scream"},
             {"shoot", "Archery_Shot"}});
    if (bogLizardSkeletalModel_) {
        bogLizardSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "bog_lizard_sockets.json"));
        mirrorLeftHand(*bogLizardSkeletalModel_);
    }
    fallenSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "fallen.glb"), "", {}, 40, 35, 50,
            {{"idle", "Idle_02"},
             {"walk", "Monster_Walk"},
             {"run", "Run_03"},
             {"attack", "Right_Hand_Sword_Slash"},
             {"attack2", "Attack"},
             {"attack3", "Thrust_Slash"},
             {"hit", "Hit_Reaction_1"},
             {"death", "dying_backwards"},
             {"combo", "Double_Combo_Attack", true},
             {"charged", "Charged_Slash"},
             {"kick", "Roundhouse_Kick", true},
             {"hook", "Left_Hook_from_Guard"},
             {"dodge", "Stand_Dodge"},
             {"block", "Sword_Parry_Backward"},
             {"roll", "Roll_Dodge_1", true},
             {"bash", "Shield_Push_Left", false, 0.3f},
             {"upslash", "Charged_Upward_Slash", false, 0.0f, 2.3f},
             {"reap", "Reaping_Swing", false, 1.2f, 5.0f},
             {"triple", "Triple_Combo_Attack", true, 0.0f, 3.2f},
             {"slam", "Charged_Ground_Slam"},
             {"leapslam", "Jump_and_Slam_Back_Down", true},
             {"sweep", "Leg_Sweep", true},
             {"pounce", "Run_and_Leap", true},
             {"back", "Walk_Fight_Back", true},
             {"strafeL", "Cautious_Crouch_Walk_Left", true},
             {"strafeR", "Cautious_Crouch_Walk_Right", true},
             {"taunt", "Zombie_Scream"},
             {"shoot", "Archery_Shot"}});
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
             {"combo", "Double_Combo_Attack", true},
             {"charged", "Charged_Slash"},
             {"kick", "Roundhouse_Kick", true},
             {"hook", "Left_Hook_from_Guard"},
             {"dodge", "Stand_Dodge"},
             {"block", "Sword_Parry_Backward"},
             {"roll", "Roll_Dodge_1", true},
             {"bash", "Shield_Push_Left", false, 0.3f},
             {"upslash", "Charged_Upward_Slash", false, 0.0f, 2.3f},
             {"reap", "Reaping_Swing", false, 1.2f, 5.0f},
             {"triple", "Triple_Combo_Attack", true, 0.0f, 3.2f},
             {"slam", "Charged_Ground_Slam"},
             {"leapslam", "Jump_and_Slam_Back_Down", true},
             {"sweep", "Leg_Sweep", true},
             {"pounce", "Run_and_Leap", true},
             {"back", "Walk_Fight_Back", true},
             {"strafeL", "Cautious_Crouch_Walk_Left", true},
             {"strafeR", "Cautious_Crouch_Walk_Right", true},
             {"taunt", "Zombie_Scream"},
             {"shoot", "Archery_Shot"}});
    if (sythaelSkeletalModel_) sythaelSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "sythael_sockets.json"));
    sythaelWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "sythael_blade.glb"), 60, 55, 70, false);
    orcWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "orc_cleaver.glb"), 120, 110, 100, false);
    // The Bouda (People & Races): hyena slavers who keep the Horde's camps,
    // on the orc's clips. The detailed model (2026-12-06) has no club built in: it holds bouda_club.glb
    // through its grip socket, like the troll.
    boudaSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "bouda.glb"), "", {}, 150, 120, 80, orcClips);
    if (boudaSkeletalModel_) boudaSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "bouda_sockets.json"));
    boudaWeaponModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "bouda_club.glb"), 200, 190, 180, false);
    // Kobolds (dog-headed engine crews) and werewolves (the Horde's core), the same way.
    koboldSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "kobold.glb"), "", {}, 150, 120, 80, orcClips);
    werewolfSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "werewolf.glb"), "", {}, 110, 110, 110, orcClips);
    // The Collective's loyalists (the opening fight), the same way, with a steel baton.
    loyalistSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "loyalist.glb"), "", {}, 90, 90, 95, orcClips);
    if (loyalistSkeletalModel_) loyalistSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "loyalist_sockets.json"));
    // Proctor Dunmore: his own model (Meshy, tools/warden/build_enemy.sh, the loyalists' clips), breastplate and plates
    // modelled on; the steel baton through his grip socket. The loyalist body stands in if it is missing.
    proctorSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "proctor.glb"), "", {}, 95, 95, 100, orcClips);
    if (proctorSkeletalModel_)   // his plates, a channel each (tools/warden/plate_mask.py): a fallen one goes the coat's colour
        if (AAsset* probe = AAssetManager_open(assetManager, modelFile(assetManager, "proctor_plates.png").c_str(), AASSET_MODE_UNKNOWN)) {
            AAsset_close(probe);
            proctorPlatesTex_ = TextureAsset::loadAsset(assetManager, modelFile(assetManager, "proctor_plates.png"));
        }
    if (proctorSkeletalModel_) proctorSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "proctor_sockets.json"));
    // The Collar-Master: his own model (Meshy, build_enemy.sh, the orc captain's clips); the captain stands in if missing.
    collarMasterSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "collar_master.glb"), "", {}, 120, 105, 90, orcClips);
    if (collarMasterSkeletalModel_) collarMasterSkeletalModel_->loadSockets(assetManager, modelFile(assetManager, "collar_master_sockets.json"));
    // Skarn Grey-Hide: his own model, the carbine across his back (the werewolf's clips).
    skarnSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "skarn.glb"), "", {}, 110, 110, 110, orcClips);
    coinModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "coin.glb"), 232, 184, 78, false);
    pouchModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "pouch.glb"), 122, 82, 50, false);
    batonModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "baton.glb"), 48, 50, 55, false);
    // Wolves (the prologue's second fight): four-legged, rigged and keyed by tools/races/wolf_rig.py, in metres,
    // their clips under the engine's own names. They bite: the blow lands where the head moves fastest.
    wolfSkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "wolf.glb"), "", {}, 120, 120, 125,
            {{"idle", "idle"}, {"walk", "walk"}, {"run", "run"}, {"attack", "attack"}, {"attack2", "attack2"},
             {"hit", "hit"}, {"death", "death"}, {"taunt", "taunt"}, {"back", "back"},
             {"strafeL", "strafeL"}, {"strafeR", "strafeR"}});
    // Old Grey, the wolves' leader: his own model (Meshy detail model, rigged and keyed by wolf_rig.py, smoothed by
    // tools/rig/rig_fix.py), the same clip names. The plains wolf stands in if it is missing.
    oldGreySkeletalModel_ = SkeletalModel::load(assetManager, modelFile(assetManager, "old_grey.glb"), "", {}, 200, 200, 205,
            {{"idle", "idle"}, {"walk", "walk"}, {"run", "run"}, {"attack", "attack"}, {"attack2", "attack2"},
             {"hit", "hit"}, {"death", "death"}, {"taunt", "taunt"}, {"back", "back"},
             {"strafeL", "strafeL"}, {"strafeR", "strafeR"}});
    carbineModel_ = GLBLoader::load(assetManager, modelFile(assetManager, "carbine.glb"), 90, 70, 50, false);
    // Every race has its own few blows; the clever ones have learned the others' too (EnemySkills.h, startEnemySwing).
    {
        int taught = 0;
        const std::shared_ptr<SkeletalModel>* pupils[] = {&orcSkeletalModel_, &captainSkeletalModel_, &lizardSkeletalModel_, &trollSkeletalModel_,
            &bogLizardSkeletalModel_, &fallenSkeletalModel_, &sythaelSkeletalModel_, &boudaSkeletalModel_, &koboldSkeletalModel_,
            &werewolfSkeletalModel_, &loyalistSkeletalModel_, &proctorSkeletalModel_, &collarMasterSkeletalModel_, &skarnSkeletalModel_};
        const std::pair<const char*, const std::shared_ptr<SkeletalModel>*> lessons[] = {{"bash", &orcSkeletalModel_}, {"upslash", &orcSkeletalModel_},
            {"reap", &orcSkeletalModel_}, {"triple", &orcSkeletalModel_}, {"slam", &trollSkeletalModel_}, {"leapslam", &trollSkeletalModel_},
            {"sweep", &lizardSkeletalModel_}};
        for (auto* p : pupils)
            for (auto& l : lessons)
                if (*p && *l.second && p->get() != l.second->get()) taught += (*p)->learn(l.first, **l.second);
        // The Proctor's heavy overhead (the loyalists' rig has none): his perfect-roll lesson, and the blow his baton sticks from.
        if (loyalistSkeletalModel_ && orcSkeletalModel_) taught += loyalistSkeletalModel_->learn("charged", *orcSkeletalModel_);
        if (proctorSkeletalModel_ && orcSkeletalModel_) taught += proctorSkeletalModel_->learn("charged", *orcSkeletalModel_);
        // The player's footwork when locked on to a target (updatePlayerMovement).
        for (auto* p : {&playerSkeletalMale_, &playerSkeletalFemale_})
            for (const char* step : {"strafeL", "strafeR", "back"})
                if (*p && orcSkeletalModel_) taught += (*p)->learn(step, *orcSkeletalModel_);
        aout << "AI: the races have taught each other " << taught << " blows" << std::endl;
    }
    // Skarn wears the carbine the way the Warden wears a bow: the Warden's BowBack, moved out for the
    // werewolf's bigger, hunched frame (both Meshy rigs, same joint frames) and drawn a little smaller, since
    // the whole werewolf is drawn up from its rig.
    if (werewolfSkeletalModel_ && playerSkeletalMale_)
        if (const Socket* bb = playerSkeletalMale_->socket("BowBack")) {
            int j = werewolfSkeletalModel_->jointIndex("Spine02");
            if (j >= 0) {
                Socket cs = *bb;
                cs.joint = j;
                cs.clipAdjustDeg.clear();
                for (int i = 0; i < 12; i++) cs.matrix[i] *= 0.9f;
                // Its back is ~41 cm behind Spine02 (the Warden's 15); checked in a Blender render of the bind pose.
                cs.matrix[12] *= 1.3f; cs.matrix[13] = 28.0f; cs.matrix[14] = -45.0f;
                werewolfSkeletalModel_->setSocket("CarbineBack", cs);
            }
        }
    enemyLods_.clear();
    const std::pair<const std::shared_ptr<SkeletalModel>*, const char*> lods[] = {
        {&orcSkeletalModel_, "orc_footsoldier.glb"}, {&captainSkeletalModel_, "orc_captain.glb"},
        {&lizardSkeletalModel_, "lizardman.glb"}, {&trollSkeletalModel_, "frost_troll.glb"},
        {&bogLizardSkeletalModel_, "bog_lizard.glb"}, {&fallenSkeletalModel_, "fallen.glb"},
        {&sythaelSkeletalModel_, "sythael.glb"}, {&boudaSkeletalModel_, "bouda.glb"},
        {&koboldSkeletalModel_, "kobold.glb"}, {&werewolfSkeletalModel_, "werewolf.glb"}, {&loyalistSkeletalModel_, "loyalist.glb"}, {&proctorSkeletalModel_, "proctor.glb"}, {&collarMasterSkeletalModel_, "collar_master.glb"}, {&skarnSkeletalModel_, "skarn.glb"}};
    // (The wolf has no LOD: it is light already, about 9k triangles.)
    for (const auto& [model, file] : lods)
        if (*model)
            if (auto lod = loadLod(assetManager, modelFile(assetManager, file), **model)) {
                enemyLods_[model->get()] = lod;
                gpuSkinner_.setShadowStandIn(**model, lod.get());   // close up too, its shadow is the light body (19 Dec perf)
            }
}

// Beyond a few metres from the eye an enemy is drawn (and casts its shadow)
// with its low-detail body; close up (the near camera) it keeps the full one.
const SkeletalModel* Renderer::enemyLod(const SkeletalModel& full, Vector3 pos) const {
    const float kEnemyLodNear = kFigureFullNear;   // 9 m on the phone, further on the PC (Renderer.h)
    auto it = enemyLods_.find(&full);
    if (it == enemyLods_.end()) return nullptr;
    float dx = pos.x - lastCamEye_.x, dy = pos.y - lastCamEye_.y, dz = pos.z - lastCamEye_.z;
    return dx * dx + dy * dy + dz * dz > kEnemyLodNear * kEnemyLodNear ? it->second.get() : nullptr;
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
    if (const BodyType* t = playerBodyType()) return kPlayerDrawScale * t->height / 1.80f;
    return kPlayerDrawScale * (playerIsFemale() ? 1.70f / 1.80f : 1.0f);
}

const SkeletalModel* Renderer::currentPlayerSkeletal() const {
    if (const BodyType* t = playerBodyType()) return t->model.get();
    return playerIsFemale() ? playerSkeletalFemale_.get() : playerSkeletalMale_.get();
}

int Renderer::playerBodyIndex() const {
    if (player_) {
        const Appearance& a = player_->getAppearance();
        int g = a.gender == Gender::FEMALE ? 1 : 0;
        if (a.bodyType >= 0 && a.bodyType < 4 && bodyTypes_[g][a.bodyType].model) return kBodyTypeBase + g * 4 + a.bodyType;
    }
    return playerIsFemale() ? 1 : 0;
}

const Renderer::BodyType* Renderer::playerBodyType() const {
    int i = playerBodyIndex() - kBodyTypeBase;
    return i >= 0 ? &bodyTypes_[i / 4][i % 4] : nullptr;
}

// --- The gem shop (offline placeholder) -----------------------------------------------------------
namespace {
struct GemItem { const char* id; const char* name; int price; int kind; const char* about; float r, g, b; };   // kind 0 dye, 1 gold, 2 later
const GemItem kGemItems[] = {
    {"dye_none", "Plain armour", 0, 0, "Your armour as it was forged.", 1.0f, 1.0f, 1.0f},
    {"dye_dusk", "Dusk dye", 60, 0, "Every set you wear in a cold violet-grey. Looks only.", 0.78f, 0.74f, 0.98f},
    {"dye_ember", "Ember dye", 60, 0, "Every set you wear in a burnt red-gold. Looks only.", 1.0f, 0.74f, 0.58f},
    {"dye_bone", "Bone dye", 60, 0, "Every set you wear in pale bone. Looks only.", 1.12f, 1.06f, 0.92f},
    {"gold_50", "500 gold", 50, 1, "Deliberately poor value: a fight pays more. Gems never buy power.", 0, 0, 0},
    {"gold_200", "2,000 gold", 200, 1, "Deliberately poor value: a fight pays more. Gems never buy power.", 0, 0, 0},
    {"season_pass", "Season pass", 0, 2, "Comes with the seasons.", 0, 0, 0},
    {"comp_ticket", "Competition ticket", 0, 2, "Comes with the competitions (the tower, the arena).", 0, 0, 0},
    {"comp_pack", "Competition pack", 0, 2, "A few resources at a discount. Comes with the competitions.", 0, 0, 0}};
std::string wornDye() {   // (kept in the account's cosmetics as "worn:<id>", so every character shares it)
    std::lock_guard<std::mutex> g(accountMutex());
    for (const auto& c : account().cosmetics) if (c.rfind("worn:", 0) == 0) return c.substr(5);
    return "dye_none";
}
}

Vector4 Renderer::dyed(Vector4 tint) const {
    const std::string d = wornDye();
    for (const auto& it : kGemItems)
        if (it.kind == 0 && d == it.id) return {tint.x * it.r, tint.y * it.g, tint.z * it.b, tint.w};
    return tint;
}

// --- Brewing (claude/gathering-brewing.md) [placeholder recipes and costs] ---------------------------------
namespace {
struct Brew { const char* id; const char* name; int kind; int cost[kSteppeHerbKinds]; const char* about; };
// kind: 1-3 Thicker Draught I-III, 4 the Den's flask, 5 Bark tonic, 6 Quickfoot tonic, 7/8 drink them.
// Costs by HerbKind: sage, bloodroot, ironbark, windwhistle, heartglow.
const Brew kBrews[] = {
    {"draught1", "Thicker Draught I",   1, {6, 3, 0, 0, 0},   "Every healing potion heals 45% of your health, for good (from 40%)."},
    {"draught2", "Thicker Draught II",  2, {10, 6, 2, 0, 0},  "Every potion heals 50%, for good."},
    {"draught3", "Thicker Draught III", 3, {14, 10, 0, 0, 2}, "Every potion heals 55%, for good."},
    {"denflask", "A Den Flask",         4, {12, 6, 0, 0, 5},  "One more healing potion, for good."},
    {"bark",     "Bark tonic",          5, {2, 0, 2, 0, 0},   "Brew one. Drunk, you take 15% less damage for the next fight."},
    {"quick",    "Quickfoot tonic",     6, {0, 2, 0, 2, 0},   "Brew one. Drunk, dodges and rolls cost a third less stamina for the next fight."},
    {"drinkbark",  "Drink a Bark tonic",      7, {0, 0, 0, 0, 0}, "15% less damage taken, until the next fight ends."},
    {"drinkquick", "Drink a Quickfoot tonic", 8, {0, 0, 0, 0, 0}, "Cheaper dodges and rolls, until the next fight ends."},
};
int brewCost(const Character& c, const Brew& b, int k) {
    int n = b.cost[k];
    return c.perks().has(UtilityPerks::HRB_THRIFTY_BREW) ? (n * 3 + 3) / 4 : n;   // Thrifty Brewer: a quarter fewer
}
}  // namespace

bool Renderer::brewPotNear() const {
    if (!player_ || !storyBoundTo_ || inHall_ || story_.zone() != StoryData::kSteppe || !story_.questTaken("a1_deliberation")) return false;
    const auto& hub = Terrain::world().hub;
    float dx = playerPos_.x - (hub.x + 1.6f), dz = playerPos_.z - hub.z;
    return dx * dx + dz * dz < 3.0f * 3.0f;
}

std::vector<std::string> Renderer::brewRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    std::string h = "@herbs|";
    for (int k = 0; k < kSteppeHerbKinds; k++) h += (k ? "," : "") + std::to_string(player_->herbCount(k));
    rows.push_back(h);
    const Character& c = *player_;
    for (const auto& b : kBrews) {
        if (b.kind == 7 && c.tonics(0) == 0 && !(c.tonicsActive() & 1)) continue;   // (one at work still shows)
        if (b.kind == 8 && c.tonics(1) == 0 && !(c.tonicsActive() & 2)) continue;
        bool done = (b.kind >= 1 && b.kind <= 3 && c.draughtTier() >= b.kind) || (b.kind == 4 && c.denFlask())
                 || (b.kind == 7 && (c.tonicsActive() & 1)) || (b.kind == 8 && (c.tonicsActive() & 2));
        bool locked = b.kind >= 2 && b.kind <= 3 && c.draughtTier() < b.kind - 1;   // in order
        std::string cost;
        bool afford = true;
        for (int k = 0; k < kSteppeHerbKinds; k++) {
            int n = brewCost(c, b, k);
            if (!n) continue;
            if (!cost.empty()) cost += ", ";
            std::string nm = herbName((HerbKind) k);
            cost += std::to_string(n) + " " + nm + " (" + std::to_string(c.herbCount(k)) + ")";
            if (c.herbCount(k) < n) afford = false;
        }
        if (b.kind == 7 || b.kind == 8) cost = std::to_string(c.tonics(b.kind - 7)) + " held";
        if (locked) cost = "Brew the one before first";
        int state = done ? 2 : (afford && !locked) ? 0 : 1;
        rows.push_back(std::string(b.id) + "|" + b.name + "|" + std::to_string(state) + "|" + cost + "|" + b.about);
    }
    return rows;
}

std::string Renderer::brewDo(const std::string& id) {
    if (!player_) return "No character.";
    Character& c = *player_;
    for (const auto& b : kBrews) {
        if (id != b.id) continue;
        if (b.kind == 7 || b.kind == 8) {
            if (!c.drinkTonic(b.kind - 7)) return "Nothing to drink, or it's already working.";
            playSfx(SFX_SPELL);
            requestAutosave();
            return std::string("You drink the ") + (b.kind == 7 ? "Bark" : "Quickfoot") + " tonic. It lasts until your next fight ends.";
        }
        if ((b.kind >= 1 && b.kind <= 3 && c.draughtTier() >= b.kind) || (b.kind == 4 && c.denFlask())) return "Already brewed.";
        if (b.kind >= 2 && b.kind <= 3 && c.draughtTier() < b.kind - 1) return "Brew the one before first.";
        for (int k = 0; k < kSteppeHerbKinds; k++)
            if (c.herbCount(k) < brewCost(c, b, k)) return std::string("Not enough ") + herbName((HerbKind) k) + ".";
        for (int k = 0; k < kSteppeHerbKinds; k++) c.addHerb(k, -brewCost(c, b, k));
        if (b.kind >= 1 && b.kind <= 3) c.setDraughtTier(b.kind);
        else if (b.kind == 4) c.setDenFlask(true);
        else c.addTonic(b.kind - 5, 1);
        c.practise(UtilityPerks::HERBALISM, 40.0f);
        c.addOverallExperience(b.kind <= 4 ? 60.0f : 10.0f);
        playSfx(SFX_SPELL);
        requestAutosave();
        aout << "BREW: " << b.name << std::endl;
        return std::string("Brewed: ") + b.name + ".";
    }
    return "Unknown brew.";
}

std::vector<std::string> Renderer::gemShopRows() {
    std::vector<std::string> rows;
    const std::string worn = wornDye();
    for (const auto& it : kGemItems) {
        bool owned = false;
        if (it.kind == 0) { std::lock_guard<std::mutex> g(accountMutex()); owned = it.price == 0 || account().cosmetics.count(it.id) > 0; }
        int state = it.kind == 2 ? 3 : it.kind == 0 && worn == it.id ? 2 : owned ? 1 : 0;
        rows.push_back(std::string(it.id) + "|" + it.name + "|" + std::to_string(it.price) + "|" + std::to_string(state) + "|" + it.about);
    }
    return rows;
}

std::string Renderer::gemShopBuy(const std::string& id) {
    if (!player_) return "No character.";
    for (const auto& it : kGemItems) {
        if (id != it.id) continue;
        if (it.kind == 2) return std::string(it.name) + ": " + it.about;
        if (it.kind == 0) {
            bool owned;
            { std::lock_guard<std::mutex> g(accountMutex()); owned = it.price == 0 || account().cosmetics.count(it.id) > 0; }
            if (!owned) {
                if (!player_->spendShards(it.price, "gem shop")) return "Not enough gems: " + std::to_string(it.price) + " needed.";
                std::lock_guard<std::mutex> g(accountMutex()); account().cosmetics.insert(it.id);
            }
            {
                std::lock_guard<std::mutex> g(accountMutex());
                auto& c = account().cosmetics;
                for (auto i = c.begin(); i != c.end();) i = i->rfind("worn:", 0) == 0 ? c.erase(i) : std::next(i);
                c.insert(std::string("worn:") + it.id);
            }
            requestAutosave();
            return std::string(owned ? "Wearing: " : "Bought and wearing: ") + it.name + ".";
        }
        const int gold = id == "gold_50" ? 500 : 2000;
        if (!player_->spendShards(it.price, "gem shop gold")) return "Not enough gems: " + std::to_string(it.price) + " needed.";
        player_->addGold(gold, "gem shop");
        requestAutosave();
        return "+" + std::to_string(gold) + " gold for " + std::to_string(it.price) + " gems.";
    }
    return "Nothing called " + id + ".";
}

// The body types' files (tools/warden/build_body.sh). Names follow claude/body-types.md [placeholders].
// Only noted here: a body type (~13 MB, its clips, and four refitted armour sets) is loaded the first time the
// player wears it or the creator shows it (ensurePlayerBody), so the phone doesn't hold all eight.
static const char* kBodyDirs[2][4] = {{"m_lean", "m_athletic", "m_broad", "m_heavy"}, {"f2_agile", "f2_toned", "f2_warrior", "f2_amazon"}};
// (Cameron, 19 Dec: the women don't mirror the men - feminine, muscular, anime-inspired builds. The first four
// women, f_lean .. f_sturdy, stay in "3D Assets" but are no longer shipped.)

void Renderer::loadBodyTypes(AAssetManager* assetManager) {
    int n = 0;
    for (int g = 0; g < 2; g++)
        for (int t = 0; t < 4; t++) {
            std::string glb = modelFile(assetManager, std::string("body_") + kBodyDirs[g][t] + ".glb");
            if (AAsset* probe = AAssetManager_open(assetManager, glb.c_str(), AASSET_MODE_UNKNOWN)) AAsset_close(probe);
            else continue;   // not built yet: the Warden stands in
            bodyTypes_[g][t].available = true;
            n++;
        }
    aout << "Bodies: " << n << " body types built (loaded when worn)" << std::endl;
}

void Renderer::ensurePlayerBody() {
    if (!player_) return;
    const Appearance& a = player_->getAppearance();
    if (a.bodyType < 0 || a.bodyType > 3) return;
    int g = a.gender == Gender::FEMALE ? 1 : 0;
    BodyType& b = bodyTypes_[g][a.bodyType];
    if (!b.available || b.tried) return;
    b.tried = true;
    loadBodyType(app_->activity->assetManager, g, a.bodyType);
}

void Renderer::loadBodyType(AAssetManager* assetManager, int g, int t) {
    {
        {
            std::string name = std::string("body_") + kBodyDirs[g][t];
            BodyType& b = bodyTypes_[g][t];
            b.model = loadPlayerBody(assetManager, name, false);
            if (!b.model) return;
            b.shadow = loadLod(assetManager, modelFile(assetManager, name + ".glb"), *b.model);   // its shadow only
            if (b.shadow) gpuSkinner_.setShadowStandIn(*b.model, b.shadow.get());
            b.height = g ? 1.70f : 1.80f;
            std::string regions = modelFile(assetManager, name + "_regions.png");
            if (AAsset* probe = AAssetManager_open(assetManager, regions.c_str(), AASSET_MODE_UNKNOWN)) {
                AAsset_close(probe);
                b.regions = TextureAsset::loadAsset(assetManager, regions);   // (a missing one would load magenta)
            }
            std::string tattoos = modelFile(assetManager, name + "_tattoo.png");
            if (AAsset* probe = AAssetManager_open(assetManager, tattoos.c_str(), AASSET_MODE_UNKNOWN)) {
                AAsset_close(probe);
                b.tattoos = TextureAsset::loadAsset(assetManager, tattoos);
            }
            if (AAsset* a = AAssetManager_open(assetManager, modelFile(assetManager, name + "_look.json").c_str(), AASSET_MODE_BUFFER)) {
                auto doc = nlohmann::json::parse(std::string((const char*) AAsset_getBuffer(a), AAsset_getLength(a)), nullptr, false);
                AAsset_close(a);
                if (!doc.is_discarded()) {
                    b.height = doc.value("height", b.height);
                    if (doc.contains("luma") && doc["luma"].size() == 3)
                        for (int k = 0; k < 3; k++) b.luma[k] = doc["luma"][k].get<float>();
                }
            }
            int body = kBodyTypeBase + g * 4 + t;
            for (const char* set : {"warden", "vanguard", "sentinel", "templar"})
                loadGear(assetManager, modelFile(assetManager, std::string(set) + "_gear_" + kBodyDirs[g][t] + ".json"), g == 1, body);
            aout << "Bodies: loaded " << name << std::endl;
        }
    }
}

Renderer::EnemyKind Renderer::namedKind(const Monster& m, EnemyKind byRace) const {
    if (collarMasterSkeletalModel_ && isCollarMaster(m))   // 2.3 m, a head over the orc captain's crew
        return {collarMasterSkeletalModel_.get(), captainWeaponModel_.get(), kOrcDrawScale * 2.3f / 2.1f, 1.12f};
    if (skarnSkeletalModel_ && m.getName() == "Skarn Grey-Hide")   // the werewolf captain's size
        return {skarnSkeletalModel_.get(), nullptr, kOrcDrawScale * 2.4f / 2.1f * 1.12f, 1.25f};
    return byRace;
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
    // The only wolf captain is Old Grey.
    if (race == MonsterRace::WOLF && cls >= MonsterClass::CAPTAIN && oldGreySkeletalModel_)
        return {oldGreySkeletalModel_.get(), nullptr, 1.15f, 0.75f};
    if (race == MonsterRace::WOLF && wolfSkeletalModel_)
        return {wolfSkeletalModel_.get(), nullptr, cls >= MonsterClass::ELITE ? 1.15f : 1.0f, 0.75f};
    // The only human captain is the Proctor: his own model when it loaded.
    if (race == MonsterRace::HUMAN && cls >= MonsterClass::CAPTAIN && proctorSkeletalModel_)
        return {proctorSkeletalModel_.get(), batonModel_.get(), kOrcDrawScale * 2.08f / 2.1f, 1.14f};
    if (race == MonsterRace::HUMAN && loyalistSkeletalModel_)
        {
        bool boss = cls >= MonsterClass::CAPTAIN;   // the Proctor: a head taller
        return {loyalistSkeletalModel_.get(), batonModel_.get(), kOrcDrawScale * (boss ? 2.08f : 1.82f) / 2.1f, boss ? 1.14f : 1.0f};
    }
    if (race == MonsterRace::BOUDA && boudaSkeletalModel_)
        return {boudaSkeletalModel_.get(), boudaWeaponModel_.get(), kOrcDrawScale * 1.9f / 2.1f * (cls >= MonsterClass::CAPTAIN ? 1.1f : 1.0f), 0.9f};
    if (race == MonsterRace::BOG_LIZARD && bogLizardSkeletalModel_)
        return {bogLizardSkeletalModel_.get(), lizardWeaponModel_.get(), 1.0f, 0.82f};
    if (cls >= MonsterClass::CAPTAIN && captainSkeletalModel_)
        return {captainSkeletalModel_.get(), captainWeaponModel_.get(), kOrcDrawScale * 1.12f, 1.12f};
    return {orcSkeletalModel_.get(), orcWeaponModel_.get(), kOrcDrawScale, 1.0f};
}

// Elite modifiers show in the body's colour, and a berserker pulses red (docs/ENEMY_ROLES.md).
// Laid open by a perfect parry: it pulses gold until it's struck or comes round.
Vector4 Renderer::openTint(Vector4 t) const {
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    float p = 0.5f + 0.5f * sinf((float) std::fmod(secs, 100.0) * 12.0f);
    t.r = t.r * 1.3f + 0.5f + 0.7f * p; t.g = t.g * 1.15f + 0.35f + 0.5f * p; t.b *= 0.7f;
    return t;
}

Vector4 Renderer::roleTint(Vector4 t, const Monster& m) const {
    if (uint8_t a = m.affixes(); a && m.rareBy() == 0) {
        // The first modifier it has: Swift amber, Ironhide steel, Frenzied rust, Vampiric wine, Unstoppable gold.
        static const float kCol[AFFIX_COUNT][3] = {{1.15f, 1.0f, 0.75f}, {0.8f, 0.9f, 1.1f}, {1.15f, 0.8f, 0.7f},
                                                   {0.95f, 0.7f, 0.95f}, {1.2f, 1.1f, 0.7f}};
        int i = 0;
        while (i < AFFIX_COUNT - 1 && !(a & (1u << i))) ++i;
        t.r *= kCol[i][0]; t.g *= kCol[i][1]; t.b *= kCol[i][2];
    }
    if (int up = m.rareBy(); up > 0) {   // a rare one: a hint of its rank's colour, in place of its modifier's
        static const float kCol[6][3] = {{1, 1, 1}, {0.9f, 1.15f, 0.9f}, {0.85f, 0.97f, 1.25f}, {0.95f, 0.85f, 1.28f}, {1.2f, 1.14f, 0.72f}, {1.25f, 0.98f, 0.72f}};
        const float* c = kCol[std::clamp((int) m.rank(), 0, 5)];
        t.r *= c[0]; t.g *= c[1]; t.b *= c[2];
    }
    if (m.raging()) {
        double secs = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        float p = 0.5f + 0.5f * sinf((float) std::fmod(secs, 100.0) * 9.0f);
        t.r *= 1.2f + 0.35f * p; t.g *= 0.75f; t.b *= 0.7f;
    }
    return t;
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
        case MonsterRace::HUMAN:      return {1.0f, 1.0f, 1.0f, 1.0f};
        case MonsterRace::WEREWOLF:   return werewolfSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.6f, 0.6f, 0.65f, 1.0f};
        case MonsterRace::WOLF:       return {1.0f, 1.0f, 1.0f, 1.0f};
        case MonsterRace::BEAST_MEN:  return {0.8f, 0.65f, 0.5f, 1.0f};
        case MonsterRace::CAEL_HARAN: return {1.0f, 0.85f, 0.55f, 1.0f};
        case MonsterRace::DEMON:      return {1.0f, 0.35f, 0.3f, 1.0f};
        case MonsterRace::FALLEN:     return fallenSkeletalModel_ ? Vector4{1.0f, 1.0f, 1.0f, 1.0f} : Vector4{0.55f, 0.5f, 0.65f, 1.0f};
        case MonsterRace::ANGELIC:    return {1.0f, 1.0f, 0.75f, 1.0f};
        default: return {1.0f, 1.0f, 1.0f, 1.0f};
    }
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
    if (inHall_) {   // underground: no camp, town or people, though their places share the hall's coordinates
        playerInCamp_.store(false);
        playerInTown_.store(false);
        campNearbyNpc_.store(-1);
        return;
    }
    float dx = playerPos_.x - Camp::x(), dz = playerPos_.z - Camp::z();
    bool inCamp = dx * dx + dz * dz < Camp::kRadius * Camp::kRadius;
    if (!inCamp && playerInCamp_.load()) std::fill(std::begin(campSpoke_), std::end(campSpoke_), false);
    playerInCamp_.store(inCamp);
    // The player's own settlement, once founded, is a sanctuary the same way (TownSystem.h).
    bool townStands = player_ && story_.zone() == StoryData::kSteppe && (player_->getTown().founded() || settlementUnlocked());
    {
        float tx = playerPos_.x - Town::kCentreX, tz = playerPos_.z - Town::kCentreZ;
        playerInTown_.store(townStands && tx * tx + tz * tz < Town::kSanctuaryRadius * Town::kSanctuaryRadius);
    }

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
        // In a cutscene everyone near turns to you at once (the scene holds the world's clock still).
        bool cine = cineBars_.load() > 0.5f && d < 25.0f;
        float face = d < 6.0f || cine ? yawDegFromDirection(px, pz) : storyNpcRestYaw(k, at);
        storyNpcs_[k].yawDeg = cine ? face : turnToward(storyNpcs_[k].yawDeg, face, 120.0f * deltaTime);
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
    // The same for every other exclusion zone (the player's settlement).
    const std::vector<SafeZone> zones = safeZones();
    auto holdOutOfZones = [&](Vector3& p) {
        for (const SafeZone& zone : zones) {
            const float zoneEdge = zone.radius + 0.8f;
            float ex = p.x - zone.x, ez = p.z - zone.z;
            float d = sqrtf(ex * ex + ez * ez);
            if (d >= zoneEdge) continue;
            if (d < 0.01f) { ex = 1.0f; ez = 0.0f; d = 1.0f; }
            p.x = zone.x + ex / d * zoneEdge;
            p.z = zone.z + ez / d * zoneEdge;
        }
    };
    if (currentMonster_) { holdOut(enemyPos_); holdOutOfZones(enemyPos_); }
    std::lock_guard<std::mutex> lock(squadMutex_);
    for (auto& m : squadMonsters_) { holdOut(m.pos); holdOutOfZones(m.pos); }
}

void Renderer::poseCampNpc(int i) {
    const auto& n = Camp::kNpcs[i];
    poseFigure(campNpcs_[i], n.female, n.head, n.gearSet, i);
}

const std::vector<Model>& Renderer::figureModels(CampNpcState& st, Vector3 at, bool female, int head,
                                                const std::string& gearSet, int seed) {
    if (figureNear(at)) {
        if (st.posedFull.empty()) poseFigure(st, female, head, gearSet, seed, true);
        if (!st.posedFull.empty()) return st.posedFull;
    } else if (!st.posedFull.empty()) {
        float dx = at.x - lastCamEye_.x, dz = at.z - lastCamEye_.z;
        if (dx * dx + dz * dz > kFigureFullDrop * kFigureFullDrop) st.posedFull.clear();
    }
    if (st.posed.empty()) poseFigure(st, female, head, gearSet, seed);
    return st.posed;
}

void Renderer::poseFigure(CampNpcState& st, bool female, int headIndex, const std::string& gearSet, int i, bool full) {
    std::vector<Model>& posed = full ? st.posedFull : st.posed;
    posed.clear();
    const SkeletalModel* skel = female ? playerSkeletalFemale_.get() : playerSkeletalMale_.get();
    if (!skel) return;
    const auto& heads = playerHeads_[female ? 1 : 0];
    const HeadPreset* head = headIndex >= 0 && headIndex < (int) heads.size() && heads[headIndex].model ? &heads[headIndex] : nullptr;
    std::vector<const SkeletalModel*> gear;
    uint32_t hide = head ? 1u << kHeadCoverBit : 0u;
    for (const auto& g : playerGear_)
        if (g.set == gearSet && g.body == (female ? 1 : 0) && g.model) {
            gear.push_back(g.lod && !full ? g.lod.get() : g.model.get());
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
    posed.emplace_back(body.vertices(), std::move(kept), body.sharedTexture());
    if (head) gear.push_back(head->lod && !full ? head->lod.get() : head->model.get());
    for (const SkeletalModel* piece : gear) {
        std::vector<float> own = bones;
        if (skel->hands().firstJoint >= 0 && piece->jointCount() == skel->jointCount())
            piece->reposeFrom(skel->hands().firstJoint, joints, &pose, own);
        piece->skinWith(own, pos, nrm);
        posed.push_back(piece->assembleModel(pos, nrm, skel->normOrigin(), skel->normScale()));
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
                if (cineBlend_ <= 0.0f && dx * dx + dz * dz > kFigureDrawDistance * kFigureDrawDistance) continue;
                float s = kPlayerDrawScale * (f.female ? 1.70f / 1.80f : 1.0f) * f.scale;
                Vector3 pos = {f.x, groundHeight(f.x, f.z) + f.lift, f.z};
                float yaw = f.yaw * 57.2957795f;
                for (const Model& m : figureModels(st, pos, f.female, f.head, f.gear, 20 + (int) i)) renderModel(m, viewProj, pos, {0, yaw, 0}, {s, s, s}, plain);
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
        float s = kPlayerDrawScale * (n.female ? 1.70f / 1.80f : 1.0f);
        Vector3 pos = {x, groundHeight(x, z), z};
        Vector3 rot = {0, campNpcs_[i].yawDeg, 0};
        for (const Model& m : figureModels(campNpcs_[i], pos, n.female, n.head, n.gearSet, i)) renderModel(m, viewProj, pos, rot, {s, s, s}, tint);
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

// The rigs' height to the top of the head at rest, in their own units (wolf_rig.py prints it:
// "<L> m long, <H> m to the ear tips"): each is drawn at (its height in metres) / this.
static float kRegalRigHeight(const std::string& name) {
    if (name == "haska") return 0.92f;
    if (name == "ardan") return 0.88f;
    if (name == "vell") return 0.82f;
    if (name == "bear") return 0.81f;
    return 0.9f;
}

const SkeletalModel* Renderer::regalRig(const std::string& name) {
    auto it = regalRigs_.find(name);
    if (it == regalRigs_.end()) {
        AAssetManager* am = app_->activity->assetManager;
        auto rig = SkeletalModel::load(am, modelFile(am, name + "_rig.glb"), "", {}, 130, 120, 110,
                {{"idle", "idle"}, {"walk", "walk"}, {"run", "run"}, {"roar", "roar"}, {"land", "land"},
                 {"taunt", "taunt"}, {"hit", "hit"}, {"attack", "attack"}});
        aout << "STORY: " << name << (rig ? " rigged" : " has no rig: static") << std::endl;
        if (rig) {
            // Its shadow from a ~1.5k-triangle stand-in (make_lod.py --shadow), not the 10-13k body:
            // the four at the den cost ~2 ms a frame in the shadow map (14 Dec perf pass).
            auto shadow = SkeletalModel::load(am, modelFile(am, name + "_rig_shadow.glb"), "", {});
            if (shadow) {
                gpuSkinner_.setShadowStandIn(*rig, shadow.get());
                regalShadows_.push_back(std::move(shadow));
            }
        }
        it = regalRigs_.emplace(name, std::move(rig)).first;
    }
    return it->second.get();
}

void Renderer::animateBeast(BeastActor& a, const SkeletalModel* rig, bool roars, int seed, Vector3 at) {
    if (a.roarIn < 0.0f) {   // first sight: out of step with the others
        a.anim.time = fmodf(seed * 0.73f, 3.0f);
        a.roarIn = 4.0f + fmodf(seed * 2.9f, 6.0f);
    }
    if (roars && a.anim.oneShot.empty() && (a.roarIn -= frameDeltaTime_) <= 0.0f) {
        triggerOneShot(a.anim, rig, "roar");
        playSfxAt(SFX_BEAST, at, 0.8f, 70.0f);
        a.roarIn = 9.0f + fmodf(seed * 3.7f + beastClock_, 8.0f);
    }
    advanceAnimState(a.anim, rig, false, false, frameDeltaTime_);
}

void Renderer::drawRegalPieces(const float* viewProj) {
    const Vector4 tint = {1, 1, 1, 1};
    const auto& places = Terrain::world().places;
    for (int p = 0; p < (int) places.size(); p++) {
        for (int i = 0; i < (int) places[p].pieces.size(); i++) {
            const auto& pc = places[p].pieces[i];
            if (pc.piece < Settlement::BEAST_WOLF || pc.piece > Settlement::BEAST_BEAR) continue;
            if (!pc.goneAfter.empty() && story_.bound() && story_.questDone(pc.goneAfter)) continue;
            if (!pc.shownAfter.empty() && (!story_.bound() || !story_.questDone(pc.shownAfter))) continue;
            float dx = pc.x - playerPos_.x, dz = pc.z - playerPos_.z;
            if (dx * dx + dz * dz > 80.0f * 80.0f) continue;
            const auto& sp = Settlement::spec(pc.piece);
            std::string name(sp.file + 1);   // "@haska" -> "haska"
            Vector3 at{pc.x, Terrain::height(pc.x, pc.z) - 0.05f + pc.lift, pc.z};
            float yawDeg = pc.yaw * (180.0f / 3.14159265f), h = sp.height * pc.scale;
            bool raider = pc.shownAfter == "a1_wake";
            if (raider && raidStaged_) {
                // The raid's cutscene: hidden till its cue, then in from beyond the east wall to its place.
                const SkeletalModel* rig = regalRig(name);
                BeastEntry& e = raidEntry_[pc.piece - Settlement::BEAST_WOLF];
                if (!e.cued || !rig || (raidSolo_ && pc.piece != Settlement::BEAST_WOLF)) continue;
                BeastActor& a = beastActors_[p * 1000 + i];
                float dt = cineRealDt_;
                e.t += dt;
                // Where each comes from (east of its place), how long it takes, and whether it runs.
                static const float kFrom[4][2] = {{5.4f, -2.8f}, {16.0f, 1.0f}, {20.0f, -1.0f}, {24.0f, -0.6f}};
                static const float kDur[4] = {0.85f, 1.3f, 5.0f, 2.0f};
                int k = pc.piece - Settlement::BEAST_WOLF;
                float u = std::min(1.0f, e.t / kDur[k]);
                Vector3 from = {pc.x + kFrom[k][0], 0.0f, pc.z + kFrom[k][1]};
                from.y = Terrain::height(from.x, from.z) - 0.05f;
                // A steady pace, easing into its place over the last 15% (the wolf's leap is even).
                float ease = u;
                if (k != 0) { float v = (u - 0.85f) / 0.15f; ease = u < 0.85f ? u / 0.85f * 0.93f : 0.93f + 0.07f * (1.0f - (1.0f - v) * (1.0f - v)); }
                Vector3 pos = {from.x + (at.x - from.x) * ease, from.y + (at.y - from.y) * ease, from.z + (at.z - from.z) * ease};
                if (k == 0) pos.y += 2.2f * sinf(u * 3.14159f);   // the wolf's leap, up onto the cage roof
                float travelYaw = atan2f(at.x - from.x, at.z - from.z) * (180.0f / 3.14159265f);
                float yaw = u < 0.85f ? travelYaw : travelYaw + remainderf(yawDeg - travelYaw, 360.0f) * ((u - 0.85f) / 0.15f);
                bool moving = u < 1.0f && k != 0;
                if (k == 0 && u >= 1.0f && !e.landed) {
                    e.landed = true;
                    triggerOneShot(a.anim, rig, "land");
                    playSfxAt(SFX_THUD, at, 0.7f);
                    camShake_ = std::max(camShake_, 0.35f);
                } else if (k != 0 && u >= 1.0f && !e.landed) {
                    e.landed = true;
                    triggerOneShot(a.anim, rig, "roar");
                    playSfxAt(SFX_BEAST, at, 0.9f, 80.0f);
                }
                advanceAnimState(a.anim, rig, moving, moving && k != 2, dt);
                float rs = h / kRegalRigHeight(name);
                drawSkinned(*rig, a.anim, viewProj, pos, {0, yaw, 0}, {rs, rs, rs}, tint);
                continue;
            }
            if (const SkeletalModel* rig = regalRig(name)) {
                BeastActor& a = beastActors_[p * 1000 + i];
                // The raid's beasts (shown once you wake in the cage) roar now and then.
                animateBeast(a, rig, raider, p * 31 + i, at);
                float rs = h / kRegalRigHeight(name);
                drawSkinned(*rig, a.anim, viewProj, at, {0, yawDeg, 0}, {rs, rs, rs}, tint);
            } else if (const Model* m = storyBeast((name + ".glb").c_str())) {
                float s = h / 2.0f;   // the static models are 2 units tall
                renderModel(*m, viewProj, at, {0, yawDeg, 0}, {s, s, s}, tint);
            }
        }
    }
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

// --- Slaver camps (SlaverCamps.h, docs/SLAVER_CAMPS.md) ---------------------------

bool Renderer::campsOpen() const {
    return player_ && story_.bound() && story_.zone() == StoryData::kSteppe && story_.questDone("a1_pens");
}

// "camp:<i>:<k>": the k-th caged person at camp i is gone (the camp is free, or fewer are held this time).
bool Renderer::campGate(const std::string& id) const {
    if (!player_) return false;
    int i = -1, k = 0;
    const Slavers::Camps& c = player_->camps();
    if (sscanf(id.c_str(), "camp:den:%d", &k) == 1) return k >= c.waiting();   // waiting at the den
    if (sscanf(id.c_str(), "camp:%d:%d", &i, &k) < 1) return false;
    return !c.held(i) || k >= c.captives(i);
}

std::vector<Renderer::CampGuard> Renderer::campGuards(int i) const {
    std::vector<CampGuard> out;
    if (!player_) return out;
    auto waves = player_->camps().waves(i);
    for (int w = 0; w < (int) waves.size(); ++w)
        for (const auto& g : waves[w]) {
            MonsterRace race = MonsterRace::KOBOLD;
            MonsterClass cls = MonsterClass::FOOT_SOLDIER;
            switch (g.foe) {
                case Slavers::Foe::SLAVER: break;
                case Slavers::Foe::CATCHER: race = MonsterRace::BOUDA; break;
                case Slavers::Foe::ELITE_CATCHER: race = MonsterRace::BOUDA; cls = MonsterClass::ELITE; break;
                case Slavers::Foe::MASTER_WOLF: race = MonsterRace::WEREWOLF; cls = MonsterClass::CAPTAIN; break;
                case Slavers::Foe::MASTER_BOUDA: race = MonsterRace::BOUDA; cls = MonsterClass::CAPTAIN; break;
            }
            if (!hasEnemyRig(race)) race = MonsterRace::ORC;
            for (int n = 0; n < std::max(1, g.count); ++n) out.push_back({w, race, cls});
        }
    return out;
}

// The slavers round their fires, idle, at the camps still held near you; in a camp's fight,
// those of the waves still to come.
void Renderer::drawCampGuards(const float* viewProj) {
    if (!campsOpen()) return;
    setRim(Rim::ENEMY);
    struct Back { Renderer& r; ~Back() { r.setRim(Rim::FRIEND); } } back{*this};
    for (int i = 0; i < Slavers::count(); ++i) {
        if (!player_->camps().held(i)) continue;
        const Slavers::Site& s = Slavers::sites()[i];
        float dx = playerPos_.x - s.x, dz = playerPos_.z - s.z;
        if (dx * dx + dz * dz > 60.0f * 60.0f) continue;
        auto guards = campGuards(i);
        for (int k = 0; k < (int) guards.size(); ++k) {
            if (campFight_ == i && guards[k].wave < campWave_) continue;   // already in the fight
            EnemyKind kind = kindFor(guards[k].race, guards[k].cls);
            if (!kind.skel) continue;
            float x, z, yaw;
            Slavers::guardSpot(i, k, (int) guards.size(), x, z, yaw);
            Vector3 pos = {x, groundHeight(x, z), z};
            CharacterAnimState& a = campIdle_[i * 32 + k];
            if (a.time == 0.0f) a.time = 0.37f * (float) k;   // not all in step
            advanceAnimState(a, kind.skel, false, false, frameDeltaTime_);
            Vector3 rot = {0, yaw, 0}, scale = {kind.drawScale, kind.drawScale, kind.drawScale};
            Vector4 tint = enemyRaceTint(guards[k].race);
            drawSkinned(*kind.skel, a, viewProj, pos, rot, scale, tint, nullptr, &enemyJointMatrices_, 0u, nullptr, nullptr,
                        enemyLod(*kind.skel, pos));
            if (kind.weapon) drawHeld(*kind.skel, enemyJointMatrices_, *kind.weapon, &a, "RightHand", viewProj, pos, rot, scale, tint);
        }
    }
}

void Renderer::spawnCampWave(int i, int wave) {
    auto waves = player_->camps().waves(i);
    if (wave < 0 || wave >= (int) waves.size()) return;
    auto guards = campGuards(i);
    std::vector<EncounterWave> group;
    int first = -1;
    for (int k = 0; k < (int) guards.size(); ++k) if (guards[k].wave == wave && first < 0) first = k;
    // Each guard type as it stood round the fire (campGuards lists them in the same order).
    int k = first;
    for (const auto& g : waves[wave]) {
        group.push_back({guards[k].race, guards[k].cls, g.name, g.count});
        k += std::max(1, g.count);
    }
    spawnGroup(group, false, storyLevel() + player_->camps().tier(i));
    // They come at you from where they stood.
    {
        int n = (int) guards.size();
        float x, z, yaw;
        Slavers::guardSpot(i, first, n, x, z, yaw);
        enemyPos_ = {x, groundHeight(x, z), z};
        enemyYawDeg_ = atan2f(playerPos_.x - x, playerPos_.z - z) * (180.0f / 3.14159265f);
        enemyBrain_.emerge = 0.0f;   // (in plain sight all along)
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (auto& m : squadMonsters_) m.brain.emerge = 0.0f;
        for (size_t j = 0; j < squadMonsters_.size(); ++j) {
            Slavers::guardSpot(i, first + 1 + (int) j, n, x, z, yaw);
            squadMonsters_[j].pos = {x, groundHeight(x, z), z};
            squadMonsters_[j].yawDeg = atan2f(playerPos_.x - x, playerPos_.z - z) * (180.0f / 3.14159265f);
        }
    }
    aout << "CAMP: " << Slavers::sites()[i].name << " wave " << wave + 1 << " of " << waves.size() << std::endl;
}

void Renderer::breakOffCamp(const char* why) {
    if (campFight_ < 0) return;
    aout << "CAMP: " << why << " at " << Slavers::sites()[campFight_].name << std::endl;
    campFight_ = -1;
    campWave_ = 0;
    currentMonster_.reset();
    isMonsterDying_ = false;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    state_ = GameState::BASE;
}

bool Renderer::updateCamps() {
    if (!player_) return false;
    if (story_.zone() != StoryData::kSteppe) { breakOffCamp("left the steppe"); return false; }
    long long now = authority().nowSeconds();
    campRefresh_ -= frameDeltaTime_;
    if (campRefresh_ <= 0.0f) {
        campRefresh_ = 5.0f;
        for (int i : player_->camps().refresh(now)) aout << "CAMP: the slavers are back at " << Slavers::sites()[i].name << std::endl;
        if (int n = player_->settleCampWaiting(); n > 0) {
            aout << "CAMP: " << n << " freed go up from the den to the settlement" << std::endl;
            gateTimer_ = 0.0f;
        }
    }
    if (campFight_ >= 0) {
        const Slavers::Site& s = Slavers::sites()[campFight_];
        float dx = playerPos_.x - s.x, dz = playerPos_.z - s.z;
        if (playerDying_ || dx * dx + dz * dz > Slavers::kLeaveRadius * Slavers::kLeaveRadius) {
            breakOffCamp("broke off the fight");
            hudFlash_.store(5);
            hudFlashTimer_.store(3.0f);
            return false;
        }
        if (currentMonster_ || isMonsterDying_) return true;
        int waves = (int) player_->camps().waves(campFight_).size();
        if (campWave_ < waves) { spawnCampWave(campFight_, campWave_++); return true; }
        // The last of them down: the cages open.
        int i = campFight_;
        campFight_ = -1;
        campWave_ = 0;
        Slavers::Freed f = player_->freeCamp(i, now);
        if (f.fighters > 0) { std::lock_guard<std::mutex> l(territoryMutex_); player_->territory().hire(f.fighters, 0); }
        { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
        state_ = GameState::BASE;
        fieldPackTimer_ = 15.0f;
        gateTimer_ = 0.0f;   // the cages empty now
        playSfxAt(SFX_THUD, {s.x, groundHeight(s.x, s.z), s.z}, 0.6f);
        aout << "CAMP: freed " << s.name << ": " << f.captives << " captives (" << f.settlers << " settlers, " << f.waiting
             << " of them to wait at the den, " << f.fighters << " fighters), " << f.gold << " gold; " << player_->camps().totalFreed()
             << " freed in all" << std::endl;
        {
            using namespace story;
            // A freed camp's lines (approved by Cameron, 27 Nov 2026).
            std::vector<StoryBeat> lines = {
                tell("The cages open. The " + std::to_string(f.captives) + " inside come out slowly, as if the ground might not hold them."),
                say("A freed captive", Slavers::thanks(i, player_->camps().timesFreed(i)))};
            if (f.waiting > 0)
                lines.push_back(tell(std::to_string(f.waiting) + (f.waiting == 1 ? " of them sets" : " of them set") +
                    " off for the den, to wait there until you have a place for them. " +
                    (f.fighters == 1 ? "One stays" : std::to_string(f.fighters) + " stay") + " to fight beside the resistance."));
            else
                lines.push_back(tell(std::to_string(f.settlers) + (f.settlers == 1 ? " of them takes" : " of them take") +
                    " the road to your settlement. " + (f.fighters == 1 ? "One stays" : std::to_string(f.fighters) + " stay") +
                    " to fight beside the resistance."));
            story_.play(lines);
        }
        return false;
    }
    if (!campsOpen() || story_.inEncounter() || story_.busy() || currentMonster_ || isMonsterDying_ || dungeon_.inside) return false;
    int i = player_->camps().heldNear(playerPos_.x, playerPos_.z, Slavers::kEnterRadius);
    if (i < 0) return false;
    campFight_ = i;
    campWave_ = 0;
    aout << "CAMP: the slavers at " << Slavers::sites()[i].name << " come at you (" << player_->camps().captives(i)
         << " caged, tier " << player_->camps().tier(i) << ")" << std::endl;
    spawnCampWave(i, campWave_++);
    return true;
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
    spawnGroup(group, adds, storyLevel());
    // A boss that mustn't die in this fight: no blow takes it below its floor.
    if (const Encounter* e = StoryData::encounter(story_.zone(), story_.encounterId());
        e && !adds && currentMonster_ && story_.lastWave()) {
        storyBossLeft_ = false;
        float floor = e->endsAtPlayer > 0.0f ? 0.5f : e->bossEscapesAt > 0.0f ? 0.05f : 0.0f;
        currentMonster_->setHealthFloor(floor);
    }
}

void Renderer::storyBossLeaves(const char* why) {
    if (currentMonster_) {
        for (int i = 0; i < 30; ++i) {
            Vector3 vel = {(float) (rand() % 100 - 50) / 20.0f, (float) (rand() % 100) / 25.0f, (float) (rand() % 100 - 50) / 20.0f};
            fx({FxEvent::DUST, {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z) + 0.6f, enemyPos_.z}, vel});
        }
        aout << "STORY: " << currentMonster_->getName() << " " << why << std::endl;
    }
    currentMonster_.reset();
    isMonsterDying_ = false;
    { std::lock_guard<std::mutex> lock(squadMutex_); squadMonsters_.clear(); }
    state_ = GameState::BASE;
    storyBossLeft_ = true;
}

void Renderer::updateStory(float deltaTime) {
    // The First Beating: you can't fall in a fight that ends with you on your back.
    const Encounter* storyEnc = story_.bound() && !hordeMode_ && !dungeon_.inside && story_.inEncounter()
        ? StoryData::encounter(story_.zone(), story_.encounterId()) : nullptr;
    if (player_) player_->setHealthFloor(storyEnc && storyEnc->endsAtPlayer + storyEnc->losesAtPlayer > 0.0f ? std::max(storyEnc->endsAtPlayer, storyEnc->losesAtPlayer)
                                         : tutorial_.learning() ? Tutorial::kHealthFloor : 0.0f);
    // A placed fight whose opening lines are a cutscene (docs/CUTSCENES.md) has its first wave on the field
    // while they're read, so the shots can show it. (The world holds still till the lines are done.)
    if (story_.bound() && !hordeMode_ && !rankTrialActive_ && !dungeon_.inside && story_.paused() && storyEnc &&
        story_.waveIndex() == 0 && !currentMonster_ && !isMonsterDying_ && storyEnc->placed &&
        storyEnc->kind == EncounterKind::FIGHT && !storyEnc->enter.empty() && storyEnc->enter[0].shot.on) {
        EncounterWave wave;
        int index = 0;
        if (story_.nextWave(wave, index)) spawnStoryGroup({wave}, false);
        gateTimer_ = 0.0f;   // and whoever's there for it (Settlement::Figure::shownFrom): the clock is stopped while it's read
    }
    if (story_.paused() && storyEnc && story_.hasFlag("gave_up_boy") != boyGone_) { boyGone_ = !boyGone_; gateTimer_ = 0.0f; }   // he's led off while it's read
    if (!story_.bound() || hordeMode_ || rankTrialActive_ || dungeon_.inside || story_.paused()) return;
    updateSiloInside();
    story_.updateWorld(playerPos_.x, playerPos_.z, deltaTime);   // side quests' spots, escorts
    // A protect or hold fight is held where it is: walk away and it's lost
    // (tried again from its beacon).
    if (story_.inEncounter()) {
        if (const Encounter* e = StoryData::encounter(story_.zone(), story_.encounterId()); e && e->placed) {
            float dx = playerPos_.x - e->atX, dz = playerPos_.z - e->atZ;
            const float leash = tutorial_.on() ? 50.0f : 30.0f;   // (a few practice rolls shouldn't end the lesson)
            if (dx * dx + dz * dz > leash * leash) {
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
    if (updateCamps()) return;
    fieldPackTimer_ -= deltaTime;
    // A roaming pack can't follow into an exclusion zone (safeZones()): once
    // the player has been inside one for a few seconds it gives up and falls
    // back, and none comes on again for a while.
    if (fieldPackActive_ && !story_.inEncounter() && inSafeZone(playerPos_.x, playerPos_.z)) {
        safeZoneTimer_ += deltaTime;
        if (safeZoneTimer_ > 4.0f && currentMonster_ && !isMonsterDying_) {
            fieldPackActive_ = false;
            fieldPackTimer_ = 20.0f;
            safeZoneTimer_ = 0.0f;
            currentMonster_.reset();
            {
                std::lock_guard<std::mutex> lock(squadMutex_);
                squadMonsters_.clear();
            }
            state_ = GameState::BASE;
            aout << "WORLD: the roaming pack gives up at the edge of safe ground" << std::endl;
        }
    } else safeZoneTimer_ = 0.0f;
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
            float share = currentMonster_->getHealth() / std::max(1.0f, currentMonster_->getMaxHealth());
            auto adds = story_.bossHealth(share);
            if (!adds.empty()) spawnStoryGroup(adds, true);
            // Skarn at the Pens: after tearing off his mantle he breaks off and goes over the palisade.
            if (storyEnc && storyEnc->bossEscapesAt > 0.0f && story_.phase() >= 3 && share <= storyEnc->bossEscapesAt) {
                storyBossLeaves("breaks off and escapes");
                return;
            }
        }
        // The first boss, lost: you're down, and the others see him off (Encounter::losesAtPlayer).
        if (storyEnc && storyEnc->losesAtPlayer > 0.0f && player_ && currentMonster_ && !isMonsterDying_ && !bossLessonsPending() &&
            player_->getHealthPercent() / 100.0f <= storyEnc->losesAtPlayer + 0.005f) {
            playerVelocity_ = {0, 0, 0};
            story_.setFlag("fell_" + storyEnc->id);
            storyBossLeaves("has put you down; the fight's over");
            player_->heal(0.4f);
            requestAutosave();
            return;
        }
        // The First Beating ends when you're down to its share of your health.
        if (storyEnc && storyEnc->endsAtPlayer > 0.0f && player_ &&
            player_->getHealthPercent() / 100.0f <= storyEnc->endsAtPlayer + 0.005f) {
            playerVelocity_ = {0, 0, 0};
            storyBossLeaves("ends the fight; you're on your back");
            return;
        }
        return;
    }
    if (story_.inEncounter()) {
        EncounterWave wave;
        int index = 0;
        if (story_.nextWave(wave, index)) spawnStoryGroup({wave}, false);
        else {
            // A dungeon or raid boss that fell (not one that got away) awaits your verdict:
            // kill, trial or collar (FateSystem.h; STORYBOARD.md: after every boss).
            if (storyEnc && storyEnc->kind != EncounterKind::FIGHT && !storyBossLeft_ && !storyEnc->waves.empty())
                onBossDefeated(storyEnc->id, storyEnc->waves.back().name);
            storyBossLeft_ = false;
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
    // No pack starts on a player inside an exclusion zone, or just outside its edge.
    if (inSafeZone(playerPos_.x, playerPos_.z, 6.0f)) return;
    float dx = playerPos_.x - Camp::x(), dz = playerPos_.z - Camp::z();
    if (!z || z->field.empty() || fieldPackTimer_ > 0.0f || dx * dx + dz * dz < (Camp::kRadius + 6.0f) * (Camp::kRadius + 6.0f)) return;
    spawnStoryGroup(z->field, false);
    fieldPackActive_ = true;
    fieldPackTimer_ = 25.0f;   // a pack, then a long quiet: the field is crossed, not held
}

void Renderer::drawVeins(const float* viewProj) {
    const auto& vs = StoryData::veins(veinsZone_);
    if (vs.size() != veins_.size()) return;
    const Vector4 tint = {1, 1, 1, 1};
    for (int i = 0; i < (int) vs.size(); i++) {
        const OreVein& v = vs[i];
        float dx = playerPos_.x - v.x, dz = playerPos_.z - v.z;
        if (dx * dx + dz * dz > 32.0f * 32.0f) continue;   // seen from across the downs
        bool ready = veins_[i].hits > 0;
        const Model* m = (ready ? veinModels_[(int) v.kind] : veinModels_[3]).get();
        if (!m) continue;
        // Metres tall (the models are 2 units; the player's 1.8 m draws at kPlayerDrawScale).
        float h = !ready ? 0.55f : v.kind == OreKind::MANA ? 1.5f : 1.15f;
        float s = kPlayerDrawScale * h / 1.8f;
        float yaw = (float) ((i * 137) % 360);
        float y = groundHeight(v.x, v.z) - 0.08f;
        renderModel(*m, viewProj, {v.x, y, v.z}, {0, yaw}, {s, s, s}, tint);
        // The mana crystal's light, faint, so it can be found at dusk.
        if (ready && v.kind == OreKind::MANA)
            spellFx_.castGlow(Element::WATER, 0, {v.x, y + 1.1f, v.z}, {v.x, y, v.z}, frameDeltaTime_);
    }
}

// Herb patches [placeholder look]: a small tinted bush (the reeds for windwhistle); gathered, a low stub till it
// grows back. Heartglow moss glows faintly, so it can be found at dusk.
void Renderer::drawHerbs(const float* viewProj) {
    const auto& hs = StoryData::herbs(herbsZone_);
    if (hs.size() != herbs_.size()) return;
    static const Vector4 kTint[] = {{0.72f, 0.86f, 0.70f, 1}, {0.95f, 0.45f, 0.40f, 1}, {0.80f, 0.62f, 0.38f, 1},
                                    {0.88f, 0.86f, 0.62f, 1}, {0.55f, 1.05f, 0.95f, 1},
                                    // Earth (the prologue): kawakawa, manuka, horopito, yarrow, thyme
                                    {0.60f, 0.95f, 0.55f, 1}, {0.95f, 0.92f, 0.80f, 1}, {0.95f, 0.55f, 0.50f, 1},
                                    {0.98f, 0.96f, 0.85f, 1}, {0.75f, 0.70f, 0.95f, 1}};
    for (int i = 0; i < (int) hs.size(); i++) {
        const HerbPatch& p = hs[i];
        float dx = playerPos_.x - p.x, dz = playerPos_.z - p.z;
        if (dx * dx + dz * dz > 30.0f * 30.0f) continue;
        bool reed = p.kind == HerbKind::WINDWHISTLE;
        const Model* m = herbModels_[reed ? 1 : 0] ? herbModels_[reed ? 1 : 0].get() : herbModels_[0].get();
        if (!m) continue;
        bool ready = herbs_[i].ready;
        float s = (ready ? 0.55f : 0.22f) * (reed ? 1.2f : 1.0f);
        Vector4 t = kTint[(int) p.kind];
        if (!ready) t = {t.x * 0.55f, t.y * 0.55f, t.z * 0.5f, 1};
        float y = groundHeight(p.x, p.z) - 0.04f;
        renderModel(*m, viewProj, {p.x, y, p.z}, {0, (float) ((i * 97) % 360)}, {s, s, s}, t);
        if (ready && p.kind == HerbKind::HEARTGLOW)
            spellFx_.castGlow(Element::EARTH, 0, {p.x, y + 0.5f, p.z}, {p.x, y, p.z}, frameDeltaTime_);
    }
}

void Renderer::drawStory(const float* viewProj) {
    if (!player_ || !story_.bound()) return;
    drawVeins(viewProj);
    drawHerbs(viewProj);
    // Entrances the quests are waiting on: a beacon of light at the clearing (not in a cutscene's
    // shot: one at your feet filled the close-ups).
    if (cineBlend_ <= 0.0f)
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
        // (In a scene the camera goes to whoever speaks, however far off you are: Hale's lines were over an empty field.)
        if (cineBlend_ <= 0.0f && dx * dx + dz * dz > kCampDrawDistance * kCampDrawDistance) continue;
        StoryLook look = storyLook(z->npcs[k]);
        auto& st = storyNpcs_[k];
        if (!st.placed) { st.yawDeg = storyNpcRestYaw(k, at); st.placed = true; }
        const Model* beast = look.beast ? storyBeast(look.beast) : nullptr;
        // Models are 2 units tall; the player's 1.8 m draws at kPlayerDrawScale.
        float s = beast ? kPlayerDrawScale * look.heightM / 1.8f
                        : kPlayerDrawScale * (look.female ? 1.70f / 1.80f : 1.0f);
        if (beast) {
            std::string name(look.beast);
            name = name.substr(0, name.size() - 4);   // "haska.glb" -> "haska"
            if (const SkeletalModel* rig = regalRig(name)) {
                // Rigged: it breathes, looks round and shifts its weight (the idle clip).
                BeastActor& a = beastActors_[kBeastNpc + k];
                animateBeast(a, rig, false, k, at);
                float rs = look.heightM / kRegalRigHeight(name);
                drawSkinned(*rig, a.anim, viewProj, at, {0, st.yawDeg, 0}, {rs, rs, rs}, tint);
            } else {
                // Breathing: the static model's chest rises and falls a little.
                float breath = 1.0f + 0.012f * sinf(beastClock_ * 1.7f + 1.3f * k);
                renderModel(*beast, viewProj, at, {0, st.yawDeg + 2.0f * sinf(beastClock_ * 0.4f + k)}, {s, s * breath, s}, tint);
            }
        }
        if (!beast)
            for (const Model& m : figureModels(st, at, look.female, look.head, look.gearSet, 7 + k))
                renderModel(m, viewProj, at, {0, st.yawDeg, 0}, {s, s, s}, tint);
        // Over their heads: gold for new work (!), blue for work to hand in (?).
        if (int mark = story_.marker(k))
            spellFx_.castGlow(mark == 2 ? Element::WATER : Element::FIRE, 1, {at.x, at.y + 2.0f * s + 0.35f, at.z}, at, frameDeltaTime_);
    }
}

std::vector<std::string> Renderer::campDialogue(int npc, int option) {
    enum Act { TRADE, FORGE, HEAL, ERRAND_ASK, ERRAND_TURN_IN, ERRAND_STATUS, KIND, HARD, LEAVE };
    if (npc >= kObjectBase) return option < 0 ? useObject(npc - kObjectBase) : std::vector<std::string>{"@close"};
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
    if (inHall_) return 0.0f;                 // a dungeon's hall has a flat floor (DungeonHall.h)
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
        townStreetKey_.clear();
        syncTownStreets();   // painted into this build, not a second one after it
        const auto& w = Terrain::world();
        Camp::moveTo(w.hub.x, w.hub.z);
        auto t0 = std::chrono::steady_clock::now();
        if (terrain_.ready()) {
            terrain_.release();
            if (!terrain_.init()) aout << "Terrain unavailable, using the flat ground" << std::endl;
        loadGroundDetail();
        }
        props_.setWorld(zone);
        buildWheat(zone);
        placeFigures_.clear();
        placeFiguresGone_.clear();
        gateTimer_ = 0.0f;
        townWalkers_.clear();
        aout << "World for zone " << zone << " built in "
             << std::chrono::duration<float>(std::chrono::steady_clock::now() - t0).count() << " s" << std::endl;
    }
    syncTownStreets();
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
    // The collar broken: the element's ultimate comes with it (docs/ULTIMATES.md). Each time a save loads,
    // as it's the story's to give and not the save's to keep.
    if (storyBoundTo_ && story_.hasFlag("collar_broken") && story_.hasFlag("awakened"))
        for (const auto& a : {std::make_pair("affinity_fire", Element::FIRE), std::make_pair("affinity_water", Element::WATER),
                              std::make_pair("affinity_earth", Element::EARTH), std::make_pair("affinity_wind", Element::WIND)})
            if (story_.hasFlag(a.first)) { player_->giveUltimate(a.second); break; }
    // It woke on Earth (the opening fight), and the collar that has held it since is broken: it's back.
    if (storyBoundTo_ && story_.hasFlag("earth_magic") && story_.hasFlag("collar_broken") && !story_.hasFlag("magic_back")) {
        story_.setFlag("magic_back");
        hudFlash_.store(3);
        hudFlashTimer_.store(4.0f);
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
        // (The Proctor's truck stays for his last scene: the quest's done as the fight ends.)
        auto gateQuestDone = [this](const std::string& id) { return story_.questDone(id) && !(id == "p_proctor" && story_.busy()); };
        // ("town:" gates are the player's settlement: Settlement::detail::freeGround.)
        props_.refreshGates([this, &gateQuestDone](const std::string& id) {
            if (id.rfind("camp:", 0) == 0) return campGate(id);   // a slaver camp's (SlaverCamps.h)
            if (id.rfind("flag:obj:", 0) == 0) {   // a world object's state (Interactables.h)
                for (const auto& o : Interactables::forZone(storyBoundTo_ ? story_.zone() : -1))
                    if (o.id == id.substr(9)) return objectUsed(o);
                return false;
            }
            if (id.rfind("flag:", 0) == 0) return story_.hasFlag(id.substr(5));
            return id.rfind("town:", 0) == 0 ? townGate(id) : gateQuestDone(id);
        });
        props_.refreshRise([this](const std::string& id) { return townRise(id); });
        // The places' people go the same way (Hale's cage rolled off, the cages emptied).
        placeFiguresGone_.clear();
        for (const auto& place : Terrain::world().places)
            for (const auto& f : place.people)
                placeFiguresGone_.push_back((!f.goneAfter.empty() &&
                                             (f.goneAfter.rfind("camp:", 0) == 0 ? campGate(f.goneAfter) : gateQuestDone(f.goneAfter))) ||
                                            (f.shownFrom[0] && story_.encounterId() != f.shownFrom &&
                                             !story_.hasFlag(std::string("cleared_") + f.shownFrom)) ||
                                            (f.name && std::string(f.name) == "The Boy" &&   // the opening's fork: given up, he's in the Proctor's truck, if you can win him back
                                             (std::string(f.shownFrom) == "proctor" ? !(story_.hasFlag("gave_up_boy") && story_.hasFlag("beat_proctor")) : story_.hasFlag("gave_up_boy"))));
    }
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
// ---------------------------------------------------------------------------
// Cutscenes (Cameron, 22 Nov: "we also need to add some in-game cutscenes"). A story line can carry a
// camera shot (StoryBeat::shot, written in StoryData with story::cam): while its scene is read the
// camera leaves the player for the shot, cutting from shot to shot as the lines go by, and eases back
// to the player when the last line closes. The Android side letterboxes the screen and hides the HUD
// (cinematicState), and draws the fades.
// ---------------------------------------------------------------------------

// Where a shot's anchor is, and its frame (right, forward; up is world up).
bool Renderer::cineAnchor(const std::string& anchor, Vector3& at, Vector3& right, Vector3& fwd) {
    auto facing = [&](float yawDeg) {
        float a = yawDeg * 3.14159265f / 180.0f;
        fwd = {sinf(a), 0.0f, cosf(a)};
        right = {-fwd.z, 0.0f, fwd.x};
    };
    auto person = [&](const std::string& who, Vector3& p, float& yaw) {
        if (who == "player") { p = {playerPos_.x, groundHeight(playerPos_.x, playerPos_.z), playerPos_.z}; yaw = playerYawDeg_; return true; }
        if (who == "enemy") { p = {enemyPos_.x, groundHeight(enemyPos_.x, enemyPos_.z), enemyPos_.z}; yaw = enemyYawDeg_; return true; }
        if (const StoryZone* z = story_.zoneData())
            for (int k = 0; k < (int) z->npcs.size(); k++)
                if (z->npcs[k] == who) {
                    p = storyNpcPos(k);
                    yaw = k < (int) storyNpcs_.size() ? storyNpcs_[k].yawDeg : storyNpcRestYaw(k, p);
                    return true;
                }
        // A place's named figure (Hale in his cage, the broker): only while it's there.
        size_t i = 0;
        for (const auto& place : Terrain::world().places)
            for (const auto& f : place.people) {
                bool gone = i < placeFiguresGone_.size() && placeFiguresGone_[i];
                i++;
                if (gone || !f.name || who != f.name) continue;
                p = {f.x, groundHeight(f.x, f.z) + f.lift, f.z};
                yaw = f.yaw * 57.2957795f;
                return true;
            }
        return false;
    };
    float yaw = 0.0f;
    if (anchor.rfind("pair:", 0) == 0) {
        // On them, looking from your side: forward runs from them toward you, however far apart you stand.
        Vector3 a, b; float ya, yb;
        if (!person("player", a, ya) || !person(anchor.substr(5), b, yb)) return false;
        at = b;
        float dx = a.x - b.x, dz = a.z - b.z, l = sqrtf(dx * dx + dz * dz);
        fwd = l > 0.01f ? Vector3{dx / l, 0.0f, dz / l} : Vector3{0, 0, 1};
        right = {-fwd.z, 0.0f, fwd.x};
        return true;
    }
    if (anchor.rfind("rpair:", 0) == 0) {
        // The reverse: on you, looking from their side (forward runs from you toward them).
        Vector3 a, b; float ya, yb;
        if (!person("player", a, ya) || !person(anchor.substr(6), b, yb)) return false;
        at = a;
        float dx = b.x - a.x, dz = b.z - a.z, l = sqrtf(dx * dx + dz * dz);
        fwd = l > 0.01f ? Vector3{dx / l, 0.0f, dz / l} : Vector3{0, 0, 1};
        right = {-fwd.z, 0.0f, fwd.x};
        return true;
    }
    if (anchor == "world" || anchor == "ground" || anchor.empty()) { at = {0, 0, 0}; right = {1, 0, 0}; fwd = {0, 0, 1}; return true; }
    if (anchor == "hub") {
        const auto& w = Terrain::world();
        at = {w.hub.x, groundHeight(w.hub.x, w.hub.z), w.hub.z}; right = {1, 0, 0}; fwd = {0, 0, 1};
        return true;
    }
    if (!person(anchor, at, yaw)) return false;
    facing(yaw);
    return true;
}

// A framed shot (CamShot::frame): the person's upper body, from the waist up, a three-quarter view
// a little above the eyes' line, pushing in slowly. Sized from their height (the camera's 45 degrees
// with the film bars on leave about 1.3 m of a 1.8 m man in view at 1.57 m), so the Regal Beasts
// fill the frame the same way. "rpair" (your lines) sits on the other side of you so both
// shots keep to one side of the line between you (the 180-degree rule).
void Renderer::frameShot(CamShot& shot) {
    bool reverse = shot.anchor.rfind("rpair:", 0) == 0;
    std::string who = shot.anchor.substr(shot.anchor.find(':') + 1);
    float h = 1.8f;
    if (reverse) h = playerIsFemale() ? 1.70f : 1.80f;
    else {
        StoryLook look = storyLook(who);
        h = look.beast ? look.heightM : look.female ? 1.70f : 1.80f;
    }
    float side = (reverse ? -0.25f : 0.25f) * h, along = 0.87f * h, look = 0.79f * h, eye = 0.85f * h;
    float e0[3] = {side, eye, along}, a[3] = {0, look, 0}, e1[3] = {side * 0.9f, eye - 0.01f * h, along * 0.88f};
    std::copy(e0, e0 + 3, shot.eye0); std::copy(e1, e1 + 3, shot.eye1);
    std::copy(a, a + 3, shot.at0); std::copy(a, a + 3, shot.at1);
}

// A framed shot with something standing between the eye and whoever it's on (Rewi behind the ammo locker, from out on the
// stubble) goes round them to the nearest side that's clear.
void Renderer::clearShot(CamShot& shot) {
    Vector3 at, right, fwd;
    if (!cineAnchor(shot.anchor, at, right, fwd)) return;
    auto turned = [](const float e[3], float a, float out[3]) { out[0] = e[0] * cosf(a) + e[2] * sinf(a); out[1] = e[1]; out[2] = -e[0] * sinf(a) + e[2] * cosf(a); };
    auto clear = [&](float a) {
        float e[3];
        turned(shot.eye0, a, e);
        Vector3 eye{at.x + right.x * e[0] + fwd.x * e[2], at.y, at.z + right.z * e[0] + fwd.z * e[2]};
        for (float k = 0.35f; k <= 1.25f; k += 0.15f) {   // (and a little behind the eye)
            Vector3 p{at.x + (eye.x - at.x) * k, at.y, at.z + (eye.z - at.z) * k}, q = p;
            solidsCollide(q, 0.3f);
            siloCollide(q, 0.3f);
            if (fabsf(q.x - p.x) + fabsf(q.z - p.z) > 0.02f) return false;
        }
        return true;
    };
    for (float deg : {0.0f, 35.0f, -35.0f, 70.0f, -70.0f, 105.0f, -105.0f, 140.0f, -140.0f, 180.0f}) {
        float a = deg * 0.0174533f;
        if (!clear(a)) continue;
        if (deg != 0.0f) {
            float e0[3], e1[3];
            turned(shot.eye0, a, e0); turned(shot.eye1, a, e1);
            std::copy(e0, e0 + 3, shot.eye0); std::copy(e1, e1 + 3, shot.eye1);
            aout << "CINE: round " << deg << " degrees, clear of what's in the way" << std::endl;
        }
        return;
    }
}

void Renderer::cineCue(const std::string& cue, float seconds) {
    if (cue.empty()) return;
    if (cue == "black_in" || cue == "white_in") { fadeWhite_ = cue == "white_in"; fadeAmt_ = 1.0f; fadeTarget_ = 0.0f; fadeRate_ = 1.0f / 2.2f; }
    else if (cue == "black_out" || cue == "white_out") {
        fadeWhite_ = cue == "white_out"; fadeTarget_ = 1.0f; fadeRate_ = 1.0f / std::max(0.5f, seconds * 0.8f);
    } else if (cue == "rift_open") { riftCued_ = true; camShake_ = std::max(camShake_, 0.5f); playSfx(SFX_RIFT_OPEN); }
    else if (cue == "rift_close") { riftClosing_ = true; camShake_ = std::max(camShake_, 0.7f); playSfx(SFX_RIFT_CLOSE); }
    else if (cue == "header_stop") headerStopped_ = true;
    else if (cue == "dogs") { dogsCued_ = true; dogTimer_ = 0.0f; }
    else if (cue == "shake") camShake_ = std::max(camShake_, 1.0f);
    else if (cue == "raid_hush") {
        // The raid: the beasts aren't here yet.
        raidStaged_ = true;
        raidSolo_ = false;
        for (auto& e : raidEntry_) e = BeastEntry{};
    } else if (cue == "raid_breach") {
        raidStaged_ = true;
        Vector3 gap = {76.5f, groundHeight(76.5f, -10.0f), -10.0f};
        fx({FxEvent::SLAM, gap, {0, 0, 0}, Element::NONE, 0, false, 2.2f});
        for (int i = 0; i < 24; ++i) {
            float a = 6.2832f * i / 24.0f, sp = 2.5f + 2.5f * (float) (i % 5) / 4.0f;
            fx({FxEvent::DUST, {gap.x + sinf(a) * 0.8f, gap.y + 0.6f, gap.z + cosf(a) * 1.8f}, {sinf(a) * sp - 2.0f, 1.5f + (i % 3), cosf(a) * sp}});
        }
        playSfxAt(SFX_BEAST, gap, 1.0f, 90.0f);
        playSfxAt(SFX_THUD, gap, 1.0f, 90.0f);
        camShake_ = std::max(camShake_, 1.0f);
    } else if (cue.rfind("beast:", 0) == 0) {
        raidStaged_ = true;
        std::string who = cue.substr(6);
        int k = who == "wolf" ? 0 : who == "lion" ? 1 : who == "vell" ? 2 : who == "bear" ? 3 : -1;
        if (k >= 0) { raidEntry_[k] = BeastEntry{}; raidEntry_[k].cued = true; }
        raidSolo_ = k == 0;
    }
    aout << "CINE: cue " << cue << std::endl;
}

void Renderer::cineCamera(float realDt, Vector3& camEye) {
    CamShot shot;
    int serial = 0;
    bool on = story_.bound() && story_.cinematic(shot, serial) && !inSubMap_;
    cineRealDt_ = realDt;
    if (!on && raidStaged_) { raidStaged_ = raidSolo_ = false; aout << "CINE: the raid's beasts in their places" << std::endl; }
    if (on && serial != cineSerial_) {
        cineSerial_ = serial;
        Vector3 o, r, f;
        if (shot.frame && !cineAnchor(shot.anchor, o, r, f)) {
            // Framing someone who isn't standing here (a voice off, or a speaker with no figure): hold the shot.
            aout << "CINE: shot " << serial << " holds (no " << shot.anchor << ")" << std::endl;
        } else {
            cineShot_ = shot;
            if (shot.frame) { frameShot(cineShot_); clearShot(cineShot_); }
            cineTime_ = 0.0f;
            cineCue(shot.cue, shot.seconds);
            aout << "CINE: shot " << serial << " on " << shot.anchor << std::endl;
        }
    }
    if (on) cineTime_ += realDt;
    cineIdle_ = on ? 0.0f : cineIdle_ + realDt;
    cineBlend_ = on ? std::min(1.0f, cineBlend_ + realDt * 3.0f) : std::max(0.0f, cineBlend_ - realDt * 1.4f);
    // Fades: a fade down holds until the next shot's cue (a scene that ends in white wakes in the next
    // zone's), or for a few seconds once the scenes are over.
    if (!on && cineIdle_ > 4.0f && fadeTarget_ > 0.0f) { fadeTarget_ = 0.0f; fadeRate_ = 1.0f / 1.5f; }
    if (fadeAmt_ < fadeTarget_) fadeAmt_ = std::min(fadeTarget_, fadeAmt_ + realDt * fadeRate_);
    else fadeAmt_ = std::max(fadeTarget_, fadeAmt_ - realDt * fadeRate_);
    cineBars_.store(on ? 1.0f : 0.0f);
    cineFade_.store(fadeAmt_);
    cineWhite_.store(fadeWhite_ ? 1.0f : 0.0f);

    // The tear over silo seven: open from Harvest Week's end until Nobody Gets Left closes it; in a
    // scene it waits for its cue (it draws itself down the sky on "rift_open", burns shut on "rift_close").
    if (story_.zone() != riftZone_) { riftZone_ = story_.zone(); riftCued_ = riftClosing_ = false; }
    // (questDone means a quest's lines have been read: during the scene that opens the tear it isn't yet,
    // so the cue opens it; the cue that closes it closes it before Nobody Gets Left's lines are done.)
    bool want = (story_.zone() == StoryData::kSiloLine && story_.questDone("p_harvest") && !story_.questDone("p_left")) ||
                (riftCued_ && story_.zone() == StoryData::kSiloLine);
    if (riftClosing_) want = false;
    riftAmt_ = want ? std::min(1.0f, riftAmt_ + realDt / 3.0f) : std::max(0.0f, riftAmt_ - realDt / 9.0f);   // it burns shut slowly, through the pull

    if (cineBlend_ <= 0.0f) return;
    Vector3 o, right, fwd;
    if (!cineAnchor(cineShot_.anchor, o, right, fwd)) return;
    float u = smoothStep(std::clamp(cineTime_ / std::max(0.1f, cineShot_.seconds), 0.0f, 1.0f));
    auto local = [&](const float* a, const float* b) {
        float x = a[0] + (b[0] - a[0]) * u, y = a[1] + (b[1] - a[1]) * u, z = a[2] + (b[2] - a[2]) * u;
        return Vector3{o.x + right.x * x + fwd.x * z, o.y + y, o.z + right.z * x + fwd.z * z};
    };
    Vector3 eye = local(cineShot_.eye0, cineShot_.eye1), at = local(cineShot_.at0, cineShot_.at1);
    if (cineShot_.anchor == "world" || cineShot_.anchor == "ground") {   // world offsets are positions
        eye = {cineShot_.eye0[0] + (cineShot_.eye1[0] - cineShot_.eye0[0]) * u, cineShot_.eye0[1] + (cineShot_.eye1[1] - cineShot_.eye0[1]) * u,
               cineShot_.eye0[2] + (cineShot_.eye1[2] - cineShot_.eye0[2]) * u};
        at = {cineShot_.at0[0] + (cineShot_.at1[0] - cineShot_.at0[0]) * u, cineShot_.at0[1] + (cineShot_.at1[1] - cineShot_.at0[1]) * u,
              cineShot_.at0[2] + (cineShot_.at1[2] - cineShot_.at0[2]) * u};
        if (cineShot_.anchor == "ground") {   // heights above the ground under each point
            eye.y += groundHeight(eye.x, eye.z);
            at.y += groundHeight(at.x, at.z);
        }
    }
    eye.y = std::max(eye.y, groundHeight(eye.x, eye.z) + 0.3f);
    float b = smoothStep(cineBlend_);
    Vector3 tgt = camera_->getTarget();
    camEye = {camEye.x + (eye.x - camEye.x) * b, camEye.y + (eye.y - camEye.y) * b, camEye.z + (eye.z - camEye.z) * b};
    camera_->setTarget({tgt.x + (at.x - tgt.x) * b, tgt.y + (at.y - tgt.y) * b, tgt.z + (at.z - tgt.z) * b});
    // What's in the shot is drawn round where it looks (props and shadows are kept near the focus).
    if (b > 0.5f) cameraFocus_ = {at.x, groundHeight(at.x, at.z), at.z};
}

// The rift over silo seven (STORYBOARD.md P1: "a line of light drawn down the sky"): a jagged slit of
// light, drawn with the blade-trail ribbons, widening as it opens, burning shut from below like a fuse.
void Renderer::drawRiftTear(Vector3 camEye) {
    if (riftAmt_ <= 0.001f || story_.zone() != StoryData::kSiloLine || indoors()) return;
    constexpr float kX = 33.0f, kZ = -21.0f, kTop = 50.0f, kLen = 34.0f;   // over silo seven
    float a = riftAmt_;
    float len = kLen * std::min(1.0f, a * 1.6f);
    float width = 0.12f + 1.3f * std::clamp((a - 0.35f) / 0.65f, 0.0f, 1.0f);
    float top = kTop, bottom = kTop - len;
    if (riftClosing_) { bottom = kTop - kLen * a; width = 0.12f + 1.3f * a * a; }
    float vx = kX - camEye.x, vz = kZ - camEye.z, vl = sqrtf(vx * vx + vz * vz);
    Vector3 side = vl > 0.01f ? Vector3{-vz / vl, 0.0f, vx / vl} : Vector3{1, 0, 0};
    static float clock = 0.0f;
    clock += 1.0f / 30.0f;
    auto centre = [&](float y) {
        float j = 0.7f * sinf(y * 0.55f + 1.3f) + 0.35f * sinf(y * 1.7f + clock * 0.6f);
        return Vector3{kX + side.x * j, y, kZ + side.z * j};
    };
    const Vector4 col = {0.55f, 0.85f, 1.0f, 1.0f};
    constexpr int kRows = 14;
    for (int s = -1; s <= 1; s += 2)
        for (int half = 0; half < 2; half++) {
            // Each half runs from an end (faint) to the middle (bright).
            std::vector<Vector3> base, tip;
            float mid = (top + bottom) * 0.5f;
            for (int r = 0; r <= kRows; r++) {
                float f = (float) r / kRows;
                float y = half == 0 ? top + (mid - top) * f : bottom + (mid - bottom) * f;
                Vector3 c = centre(y);
                float w = width * (0.35f + 0.65f * sinf(3.14159265f * 0.5f * f)) * (0.85f + 0.15f * sinf(y * 3.1f + clock * 7.0f));
                base.push_back(c);
                tip.push_back({c.x + side.x * w * s, c.y, c.z + side.z * w * s});
            }
            spellFx_.swipe(base, tip, col);
        }
    // Crackle along its edges.
    float y = bottom + (top - bottom) * (0.5f + 0.5f * sinf(clock * 2.3f));
    spellFx_.swipeSparks(centre(y), {side.x * 4.0f, -1.0f, side.z * 4.0f}, col, 1.0f / 30.0f);
}

void Renderer::shadowPass(Vector3 camEye) {
    auto t0 = std::chrono::steady_clock::now();
    if (!shadow_.ready() || (!creatorMode_ && !terrain_.ready()) || (debugGfxOff_.load() & 1) || !settingShadows_.load() || townViewOn()) {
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
    bool props = !indoors() && !creatorMode_ && !(off & 8);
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
    {   // The soft edge's ring: round the player, 12 m, pulled in to 5 m by a crowd.
        const float* m = Lighting::gFrame.shadowMat;
        auto uv = [&](float x, float y, float z, float* o) {
            o[0] = m[0] * x + m[4] * y + m[8] * z + m[12];
            o[1] = m[1] * x + m[5] * y + m[9] * z + m[13];
        };
        float c[2], a[2], b[2], y = playerPos_.y + 0.5f;
        uv(playerPos_.x, y, playerPos_.z, c);
        uv(playerPos_.x + 1.0f, y, playerPos_.z, a);
        uv(playerPos_.x, y, playerPos_.z + 1.0f, b);
        float perMetre = std::max(hypotf(a[0] - c[0], a[1] - c[1]), hypotf(b[0] - c[0], b[1] - c[1]));
        Lighting::gFrame.softRing[0] = c[0];
        Lighting::gFrame.softRing[1] = c[1];
        Lighting::gFrame.softRing[2] = creatorMode_ ? 2.0f : std::max(1e-4f, perMetre * (debugSoftRing_.load() > 0.0f ? debugSoftRing_.load() : 12.0f - 7.0f * crowd_));
    }
    Lighting::gFrame.shadowTexel = shadow_.texel();
    Lighting::gFrame.shadowOn = indoors() ? 0.0f : 1.0f;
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
    if (!creatorMode_ && inHall_) {
        // The hall's torches, two to a room (build_hall.py), flickering; Lighting keeps the nearest.
        static const float kTorchZ[] = {37.15f, 50.85f, 15.15f, 28.85f, -6.85f, 6.85f, -28.85f, -15.15f, -56.85f, -35.15f};
        for (int t = 0; t < 10; t++) {
            if (!within(0.0f, kTorchZ[t], 30.0f)) continue;
            float i = 1.6f * flick((float) t * 3.1f);
            if (dungeon_.rift > 0)   // a rift's hall: the tear's violet light in the torches
                Lighting::offer(0.0f, 2.6f, kTorchZ[t], 11.0f, 0.62f * i, 0.30f * i, 1.0f * i);
            else
            Lighting::offer(0.0f, 2.6f, kTorchZ[t] + (kTorchZ[t] > 0 ? 0.0f : 0.0f), 11.0f, 1.0f * i, 0.58f * i, 0.24f * i);
        }
    }
    if (!creatorMode_ && !inHall_) {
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
        // Standing lamps: only the two nearest within 20 m light the scene (each point
        // light is paid at every vertex on a vertex-bound GPU); the rest show as pools.
        if (!(debugGfxOff_.load() & 512)) {
            const auto& lamps = Terrain::world().lamps;
            int best[2] = {-1, -1};
            float bd[2] = {20.0f * 20.0f, 20.0f * 20.0f};
            for (int i = 0; i < (int) lamps.size(); i++) {
                float dx = lamps[i].x - playerPos_.x, dz = lamps[i].z - playerPos_.z, d = dx * dx + dz * dz;
                if (d < bd[0]) { bd[1] = bd[0]; best[1] = best[0]; bd[0] = d; best[0] = i; }
                else if (d < bd[1]) { bd[1] = d; best[1] = i; }
            }
            for (int b : best)
                if (b >= 0) {
                    const auto& l = lamps[b];
                    Lighting::offer(l.x, groundHeight(l.x, l.z) + l.y, l.z, l.radius, l.r * 1.3f, l.g * 1.3f, l.b * 1.3f);
                }
        }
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
    if (playerLevelUpTimer_ > 0.0f && cineBlend_ <= 0.2f) {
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
    if (inHall_) { DungeonHall::collide(pos, radius, 0.0f, 0.0f); return; }   // the hall's walls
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

// A dungeon's hall (DungeonHall.h; tools/dungeons/build_hall.py): Silo Seven's concrete under the silo,
// the Arms Wagons' stone vault. Drawn like silo seven's inside: a cut-away, a little self-lit.
void Renderer::drawDungeonHall(const float* viewProj) {
    if (!inHall_) return;
    int theme = dungeon_.dungeon == 0 ? 0 : 1;
    if (!hallModels_[theme] && !hallTried_[theme]) {
        hallTried_[theme] = true;
        hallModels_[theme] = GLBLoader::load(app_->activity->assetManager,
            theme == 0 ? "models/game/settlements/dungeon_silo.glb" : "models/game/settlements/dungeon_vault.glb", 120, 120, 120, false);
        if (!hallModels_[theme]) aout << "DUNGEON: no hall model" << std::endl;
    }
    if (!hallModels_[theme]) return;
    float modelMatrix[16], mvp[16], normalMat[9];
    Utility::buildModelMatrix(modelMatrix, {0, 0, 0}, {0, 0, 0}, {1, 1, 1});
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);
    normalMatrixOf(modelMatrix, normalMat);
    shader_->activate();
    shader_->setProjectionMatrix(mvp);
    shader_->setNormalMatrix(normalMat);
    shader_->setTintColor(1, 1, 1, 1);
    shader_->setEmissive(0.22f);
    glEnable(GL_CULL_FACE);
    glCullFace(GL_BACK);
    shader_->drawModel(*hallModels_[theme]);
    glDisable(GL_CULL_FACE);
    shader_->setEmissive(0.0f);
}

// What the fallen leave: a low heap of ash where a soulless creature fell (DIALOGUE_AND_STANDING §11), a
// leather pouch from anyone else, with its coins and a mana crystal on show. It glints once the fight is
// over and it can be opened.
void Renderer::drawAshPiles(const float* viewProj) {
    const Model* heap = (veinModels_[3] ? veinModels_[3] : veinModels_[0]).get();   // (the spent rock: pale, no ore in it)
    const Model* gem = veinModels_[2].get();
    const float unit = kPlayerDrawScale / 1.8f;
    const bool open = !battle_.load();
    std::lock_guard<std::mutex> lock(lootMutex_);
    for (const auto& p : ashPiles_) {
        if (!p.burst || p.hall != inHall_) continue;
        float shrink = p.hall ? 1.0f : std::clamp((kAshPileLife - p.waited) / 6.0f, 0.0f, 1.0f);   // the last seconds: blown thin
        float grow = std::clamp((p.t - p.delay) / 0.35f, 0.0f, 1.0f);
        float yaw = (float) (p.serial * 47 % 360);
        float top = p.pos.y;
        if (p.ash && heap) {
            float s = unit * 0.42f * grow;
            // (a low grey heap in the middle of its smear: it was a black cut-out, the whole width of it)
            renderModel(*heap, viewProj, {p.pos.x, p.pos.y - 0.04f, p.pos.z}, {0, yaw, 0}, {s * 0.36f, s * 0.20f * shrink, s * 0.36f}, {0.82f, 0.78f, 0.74f, 1.0f});
            top += 0.10f;
        } else if (pouchModel_) {
            float s = unit * 1.5f * grow * shrink;
            renderModel(*pouchModel_, viewProj, p.pos, {0, yaw, 0}, {s, s, s});
            top += 0.04f;
        }
        for (int k = 0; k < 3 && p.loot.gold > 0 && coinModel_; k++) {
            float a = (yaw + 130.0f * k) * 0.0174533f, r = 0.26f + 0.05f * k;
            renderModel(*coinModel_, viewProj, {p.pos.x + sinf(a) * r, p.pos.y + 0.03f, p.pos.z + cosf(a) * r}, {12.0f * k, yaw + 70.0f * k, 8.0f},
                        {unit * 1.6f * grow, unit * 1.6f * grow, unit * 1.6f * grow});
        }
        if (p.loot.stoneCount > 0 && gem) {
            float s = unit * 0.2f * grow * shrink;
            float bob = open ? 0.05f * sinf(p.t * 2.5f) : 0.0f;
            renderModel(*gem, viewProj, {p.pos.x, top + 0.02f + (open ? 0.14f + bob : 0.0f), p.pos.z}, {0, open ? p.t * 70.0f : yaw, 0}, {s, s, s}, {0.8f, 1.1f, 1.5f, 1.0f});
        }
        if (open) spellFx_.castGlow(p.loot.gear.empty() ? Element::WATER : Element::LIGHT, 0, {p.pos.x, top + 0.2f, p.pos.z}, {p.pos.x, p.pos.y, p.pos.z}, frameDeltaTime_ * 0.35f);
    }
}

void Renderer::handleTap(float x, float y) {
    // Basic Raycast Approximation
    // Map screen x,y to normalized device coordinates (-1 to 1)
    float nx = (2.0f * x) / (width_ * surfaceToWindow()) - 1.0f;   // x, y: window pixels
    float ny = 1.0f - (2.0f * y) / (height_ * surfaceToWindow());

    aout << "INPUT: Tap at " << nx << ", " << ny << std::endl;

    // A tap on the open screen never moves the character or swings (Cameron, 29 Nov: movement from
    // the stick only). It used to attack in a fight (a short camera drag counted as a tap and the
    // swing stepped the player) and guess at NPCs from a fixed camera out of one; TALK and the
    // action button do those now.
    if (state_ != GameState::BASE) {
        // Check for Sub-Map Entrance tap
        if (subMapActive_ && !inSubMap_) {
             float portalScreenX = (subMapPos_.x / 10.0f);
             if (fabs(nx - portalScreenX) < 0.2f && ny < 0.0f) {
                 enterSubMap();
             }
        }
    }
}

// Close third person when picked, except in band battles (top-down only) and the creator. A summoner's
// own bound shades aren't a band: with one out, every fight was thrown back to top-down (16 Dec).
bool Renderer::thirdPerson() const {
    int v = cameraView_.load();
    return (v == 1 || v == 2) && (allies_.empty() || shadesOut_) && !creatorMode_;
}

bool Renderer::firstPersonPicked() const {
    return cameraView_.load() == 2 && (allies_.empty() || shadesOut_) && !creatorMode_;
}

bool Renderer::fpBigMove() const {
    if (show_.kind != Showpiece::NONE || cutInShot_ > 0.0f || cineBusy_) return true;
    const std::string& c = playerAnim_.oneShot;
    if (c.empty()) return false;
    for (const char* k : {"spin", "slam", "whirl", "hip_throw", "bind_throw", "pommel_throw", "clinch", "grapple", "gs_mt_cycle"})
        if (c.find(k) != std::string::npos) return true;
    return false;
}

// The close view's look drag: the first finger down on the open screen turns the camera
// (each later one is ignored until it lifts); one that never moves is a tap.
void Renderer::lookDown(int id, float x, float y) {
    if (townTouch(0, id, x, y)) return;
    if (!thirdPerson()) { handleTap(x, y); return; }
    if (orbitPointer_ >= 0) return;
    orbitPointer_ = id;
    orbitLastX_ = orbitDownX_ = x; orbitLastY_ = orbitDownY_ = y;
    orbitDragged_ = false;
}

void Renderer::lookMove(int id, float x, float y) {
    if (townTouch(1, id, x, y)) return;
    if (id != orbitPointer_) return;
    if (fabsf(x - orbitDownX_) + fabsf(y - orbitDownY_) > 14.0f) orbitDragged_ = true;
    if (orbitDragged_) {
        orbitDX_.store(orbitDX_.load() + (x - orbitLastX_));
        orbitDY_.store(orbitDY_.load() + (y - orbitLastY_));
    }
    orbitLastX_ = x; orbitLastY_ = y;
}

void Renderer::lookUp(int id, bool cancel) {
    if (townTouch(cancel ? 3 : 2, id, 0, 0)) return;
    if (orbitPointer_ < 0 || (id != orbitPointer_ && id >= 0)) return;
    if (!orbitDragged_ && !cancel) handleTap(orbitDownX_, orbitDownY_);
    orbitPointer_ = -1;
}

void Renderer::handleInput() {
    // Fingers the HUD passed on (a drag beside the held stick): same as the surface's own.
    {
        std::vector<LookEvent> looks;
        { std::lock_guard<std::mutex> lock(lookMutex_); looks.swap(lookQueue_); }
        for (const auto& e : looks) {
            if (e.action == 0) lookDown(e.id, e.x, e.y);
            else if (e.action == 1) lookMove(e.id, e.x, e.y);
            else lookUp(e.id, e.action == 3);
        }
    }
#ifdef __ANDROID__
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
                lookDown(motionEvent.pointers[pointerIndex].id,
                         GameActivityPointerAxes_getX(&motionEvent.pointers[pointerIndex]),
                         GameActivityPointerAxes_getY(&motionEvent.pointers[pointerIndex]));
                break;
            case AMOTION_EVENT_ACTION_MOVE:
                for (uint32_t p = 0; p < motionEvent.pointerCount; p++)
                    lookMove(motionEvent.pointers[p].id, GameActivityPointerAxes_getX(&motionEvent.pointers[p]),
                             GameActivityPointerAxes_getY(&motionEvent.pointers[p]));
                break;
            case AMOTION_EVENT_ACTION_UP:
            case AMOTION_EVENT_ACTION_POINTER_UP:
                lookUp(motionEvent.pointers[pointerIndex].id, false);
                break;
            case AMOTION_EVENT_ACTION_CANCEL:
                lookUp(-1, true);
                break;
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
#endif
}


// --- Hooks the Simulation calls ---

// The held weapon's reach along +Y (its model's highest point), for the
// step's blade trace; 0 when nothing bladed is in hand.
float Renderer::heldBladeLength() const {
    const Model* model = nullptr;
    switch (heldWeaponType()) {
        case WeaponType::TWO_HANDED:
            model = heldKind() == WeaponKind::SPEAR ? spearModel_.get() : heldKind() == WeaponKind::LONGSWORD ? longswordModel_.get()
                  : heldKind() == WeaponKind::STAFF || heldKind() == WeaponKind::MAGE_STAFF ? heldStaffModel() : (axArmed() || mhArmed()) ? axMhModel()
                  : katArmed() ? katanaModel_.get() : greatswordModel_.get();
            break;
        case WeaponType::ONE_HANDED: {
            if (dgArmed() && daggerModel_) { model = daggerModel_.get(); break; }
            if (fstArmed()) return 0.0f;   // the fists strike through the strike zone
            if ((axArmed() || mhArmed()) && axMhModel()) { model = axMhModel(); break; }
            if (chkArmed() && chakramModel_) { model = chakramModel_.get(); break; }
            auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
            model = (w && w->getName().find("Cleaver") != std::string::npos && orcWeaponModel_) ? orcWeaponModel_.get() : swordModel_.get();
            break;
        }
        default: return 0.0f;
    }
    if (!model) return 0.0f;
    static std::map<const Model*, float> reach;
    auto it = reach.find(model);
    if (it != reach.end()) return it->second;
    float top = 0.0f;
    for (const auto& v : model->vertices()) top = std::max(top, v.position.y);
    reach[model] = top;
    return top;
}

const Model* Renderer::axMhModel() const {
    auto w = player_ ? player_->getEquippedItem(Slot::HAND_R) : nullptr;
    if (!w) return nullptr;
    if (axArmed()) return (w->getWeaponType() == WeaponType::TWO_HANDED ? daneAxeModel_ : beardedAxeModel_).get();
    if (mhArmed()) return (mhStyle() == 1 ? pollaxeModel_ : mhStyle() == 2 ? greatHammerModel_ : maceModel_).get();
    return nullptr;
}

const Model* Renderer::leftBladeModel() const {
    if (!tbArmed()) return nullptr;
    return tbStyle() == 1 && daggerModel_ ? daggerModel_.get() : swordModel_.get();   // long and short: a dagger
}

float Renderer::leftBladeLength() const {
    const Model* model = leftBladeModel();
    if (!model) return 0.0f;
    float top = 0.0f;
    for (const auto& v : model->vertices()) top = std::max(top, v.position.y);
    return top;
}

void Renderer::afterPlayerMoved(float deltaTime) {
    if (creatorMode_) return;
    updateCamp(deltaTime);
    updateStory(deltaTime);
    updateInteract(deltaTime);
    updateSoundWorld(deltaTime);
}

void Renderer::updateSoundWorld(float deltaTime) {
    auto level = [&](float x, float z, float ref, float far, float& g, float& pan) {
        float dx = x - playerPos_.x, dz = z - playerPos_.z, d = sqrtf(dx * dx + dz * dz);
        g = d >= far ? 0.0f : (d <= ref ? 1.0f : ref / d) * std::min(1.0f, (far - d) / (far * 0.3f));
        float rx = cosf(camYawRad_), rz = -sinf(camYawRad_);
        pan = d > 0.01f ? (dx * rx + dz * rz) / d * std::min(1.0f, d / 3.0f) : 0.0f;
    };
    std::vector<float> L(7, 0.0f);
    int zone = storyBoundTo_ ? story_.zone() : -1;
    bool scene = story_.paused();
    // The nearest lit fire.
    float best = 1e9f, fx = 0, fz = 0;
    auto fire = [&](float x, float z) {
        float dx = x - playerPos_.x, dz = z - playerPos_.z, d = dx * dx + dz * dz;
        if (d < best) { best = d; fx = x; fz = z; }
    };
    for (const auto& p : Terrain::world().places) {
        for (const auto& f : p.fires) fire(f.x, f.z);
        for (const auto& pc : p.pieces) if (pc.piece == Settlement::FIREPIT) fire(pc.x, pc.z);
    }
    if (best < 1e8f) level(fx, fz, 2.5f, 22.0f, L[0], L[1]);
    if (zone == StoryData::kSiloLine && !inHall_) {
        if (!headerStopped_ && story_.questDone("p_harvest")) headerStopped_ = true;
        if (!headerStopped_) level(40.0f, 32.0f, 7.0f, 75.0f, L[2], L[3]);       // the Petersens' header
        level(33.0f, -21.0f, 3.0f, 30.0f, L[4], L[5]);                             // silo seven's grain chute
        L[6] = 0.6f;                                                                // midnight: insects over the night air
        // The dogs at the farmstead, going spare (until the wolves are dealt with, and again on the cue).
        bool dogs = !story_.questDone("p_wolves") || dogsCued_;
        if (dogs && (dogTimer_ -= deltaTime) <= 0.0f) {
            dogTimer_ = 7.0f + (float) (rand() % 900) / 100.0f;
            playSfxAt(SFX_DOGS, {48.0f, 0.0f, 44.0f}, 1.6f, 110.0f);   // dogs at night carry across the paddocks
        }
    } else if (zone == StoryData::kSteppe) {
        L[6] = 0.35f;
    }
    if (scene) { L[2] *= 0.7f; L[4] *= 0.7f; }
    // A pack of wolves comes on with a howl.
    const Monster* m = currentMonster_.get();
    if (m && m != howled_ && !m->isDead() && m->getRace() == MonsterRace::WOLF) {
        howled_ = m;
        playSfxAt(SFX_WOLF_HOWL, enemyPos_, 1.8f);
    }
    std::lock_guard<std::mutex> lock(loopMutex_);
    loopLevels_ = L;
}

void Renderer::solidsCollide(Vector3& pos, float radius, float below) const {
    if (inHall_) return;   // the trees and buildings of the land above share the hall's coordinates
    props_.collide(pos, radius, below);
}

bool Renderer::hasEnemyRig(MonsterRace race) const {
    switch (race) {
        case MonsterRace::LIZARD_MEN: return (bool) lizardSkeletalModel_;
        case MonsterRace::FROST_TROLL: return (bool) trollSkeletalModel_;
        case MonsterRace::BOG_LIZARD: return (bool) bogLizardSkeletalModel_;
        case MonsterRace::FALLEN: return (bool) fallenSkeletalModel_;
        default: return true;
    }
}

bool Renderer::pointsDraftOpen() const { return !draft_.empty() && draftOwner_ == player_.get(); }

// The equipped shield's model, while it's in use (a one-handed weapon or none in the right hand).
const Model* Renderer::shieldModel() const {
    int st = shieldStyle();
    if (!st || tbArmed() || dgArmed() || fstArmed()) return nullptr;
    WeaponType held = heldWeaponType();
    bool spearShield = sprArmed() && sprStyle() == 2;
    if ((held == WeaponType::TWO_HANDED && !spearShield) || held == WeaponType::RANGED) return nullptr;
    const char* f = st == 1 ? "buckler.glb" : st == 2 ? "scutum.glb" : "round_shield.glb";
    auto it = shieldModels_.find(f);
    return it != shieldModels_.end() ? it->second.get() : nullptr;
}

// The story's people standing within r of pos fight alongside you.
int Renderer::alliesNear(const Vector3& pos, float r) const {
    const StoryZone* z = story_.zoneData();
    if (!z) return 0;
    int n = 0;
    for (int k = 0; k < (int) z->npcs.size(); k++) {
        if (!story_.npcPresent(k)) continue;
        Vector3 p = storyNpcPos(k);
        float dx = p.x - pos.x, dz = p.z - pos.z;
        if (dx * dx + dz * dz <= r * r) n++;
    }
    return n;
}

// The bow's string, drawn live (longbow.glb has none of its own): from each tip
// to the drawing hand while an arrow is on the string, else straight between
// them; and the nocked arrow in the drawing hand.
void Renderer::drawBowString(const SkeletalModel& skel, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale, Vector4 tint) {
    float bm[16], hm[16];
    if (!heldMatrix(skel, skinJointMatrices_, nullptr, "LeftHand", bm)) return;
    // Tips in the bow's space (tools: longbow_sockets.json).
    const float top[3] = {0.145f, 0.725f, 0.0f}, bot[3] = {0.148f, -0.725f, 0.0f};
    auto xf = [](const float* m, const float* p) {
        return Vector3{m[0] * p[0] + m[4] * p[1] + m[8] * p[2] + m[12], m[1] * p[0] + m[5] * p[1] + m[9] * p[2] + m[13],
                       m[2] * p[0] + m[6] * p[1] + m[10] * p[2] + m[14]};
    };
    Vector3 a = xf(bm, top), b = xf(bm, bot);
    // Nocked: a shot's clip before its release (or its held draw), the longbow's and kyudo's ready stance.
    const std::string& c = playerAnim_.oneShot.empty() ? playerAnim_.clip : playerAnim_.oneShot;
    const SkeletalModel* sk = &skel;
    float rel = sk->clipEvent(c, "release");
    bool shot = c.rfind("bow_", 0) == 0 && c != "bow_walk" && c != "bow_run" && c != "bow_idle_relaxed" && c != "bow_dodge" &&
                c != "bow_draw" && c != "bow_sheathe" && c != "bow_melee_bash" && c.find("hit") == std::string::npos &&
                c != "bow_stagger" && c != "bow_death" && c != "bow_horse_idle";
    bool nocked = shot && (rel < 0.0f || playerAnim_.oneShotTime < rel || playerAnim_.oneShot.empty());
    bool drawn = nocked && heldMatrix(skel, skinJointMatrices_, nullptr, "RightHand", hm);
    Vector3 o = skel.normOrigin();
    float s = skel.normScale();
    auto norm = [&](Vector3 v) { return Vector3{(v.x - o.x) * s, (v.y - o.y) * s, (v.z - o.z) * s}; };
    Vector3 mid = drawn ? Vector3{hm[12], hm[13], hm[14]} : Vector3{(a.x + b.x) / 2, (a.y + b.y) / 2, (a.z + b.z) / 2};
    // Two thin strands (a narrow quad each, both faces), in the body's model space.
    std::vector<Vertex> verts;
    std::vector<Index> idx;
    auto strand = [&](Vector3 p, Vector3 q) {
        p = norm(p); q = norm(q);
        Vector3 d = {q.x - p.x, q.y - p.y, q.z - p.z};
        Vector3 side = {d.z, 0.0f, -d.x};
        float l = sqrtf(side.x * side.x + side.z * side.z);
        float w = 0.006f;
        side = l > 1e-6f ? Vector3{side.x / l * w, 0.0f, side.z / l * w} : Vector3{w, 0, 0};
        Index base = (Index) verts.size();
        Vector3 n = {0, 0, 1};
        verts.emplace_back(Vector3{p.x - side.x, p.y, p.z - side.z}, Vector2{0.02f, 0.02f}, n);
        verts.emplace_back(Vector3{p.x + side.x, p.y, p.z + side.z}, Vector2{0.02f, 0.02f}, n);
        verts.emplace_back(Vector3{q.x + side.x, q.y, q.z + side.z}, Vector2{0.02f, 0.02f}, n);
        verts.emplace_back(Vector3{q.x - side.x, q.y, q.z - side.z}, Vector2{0.02f, 0.02f}, n);
        for (Index k : {0, 1, 2, 0, 2, 3, 0, 2, 1, 0, 3, 2}) idx.push_back(base + k);
    };
    strand(a, mid);
    strand(mid, b);
    if (bowModel_) {
        Model string(std::move(verts), std::make_shared<std::vector<Index>>(std::move(idx)), bowModel_->sharedTexture());
        renderModel(string, viewProj, pos, rot, scale, {0.35f, 0.32f, 0.28f, 1.0f});
    }
    if (drawn && arrowModel_) {
        Model arrow({}, std::vector<Index>{}, nullptr);
        // The arrow from the hand to the bow: its nock in the hand, its head past the grip.
        float m[16];
        Vector3 g = {bm[12], bm[13], bm[14]};
        Vector3 y = {g.x - hm[12], g.y - hm[13], g.z - hm[14]};
        float yl = sqrtf(y.x * y.x + y.y * y.y + y.z * y.z);
        if (yl < 1e-5f) return;
        float k = 1.0f / yl;
        // Keep the hand matrix's scale (the joints' units): match its column length.
        float sc = sqrtf(hm[0] * hm[0] + hm[1] * hm[1] + hm[2] * hm[2]);
        Vector3 yy = {y.x * k, y.y * k, y.z * k};
        Vector3 xx = {0.0f, -yy.z, yy.y};
        float xl = sqrtf(xx.y * xx.y + xx.z * xx.z);
        if (xl < 1e-5f) xx = {1, 0, 0}; else xx = {0, xx.y / xl, xx.z / xl};
        Vector3 zz = {xx.y * yy.z - xx.z * yy.y, xx.z * yy.x - xx.x * yy.z, xx.x * yy.y - xx.y * yy.x};
        float cols[3][3] = {{xx.x, xx.y, xx.z}, {yy.x, yy.y, yy.z}, {zz.x, zz.y, zz.z}};
        for (int cc = 0; cc < 3; cc++) { m[cc * 4] = cols[cc][0] * sc; m[cc * 4 + 1] = cols[cc][1] * sc; m[cc * 4 + 2] = cols[cc][2] * sc; m[cc * 4 + 3] = 0; }
        m[12] = hm[12]; m[13] = hm[13]; m[14] = hm[14]; m[15] = 1;
        buildPlacedModel(skel, m, *arrowModel_, arrow, nullptr);
        renderModel(arrow, viewProj, pos, rot, scale, tint);
    }
}

// The debug panel (docs/TERRITORY_BRIEF.md section 11): fast-forward the
// authority's clock, grant gold or shards through it, and dump the live
// systems to logcat. Each later step adds its own commands here.
// Test runs (Renderer.h, TestStart): called each frame once the story is bound. The bind and the skip
// fall in the same frame, so the prologue's world is never built and its opening never plays; the
// player is placed a frame later, after the skip's arrival has moved them (Simulation::step's TRAVEL).
void Renderer::applyTestStart() {
    int stage = testStage_.load();
    if (stage != 1 && stage != 2) return;
    if (!player_ || creatorMode_ || storyBoundTo_ != player_.get() || testFor_ != player_.get()) return;
    TestStart t{};
    { std::lock_guard<std::mutex> lock(debugSkipMutex_); t = testStart_; }
    if (stage == 1) {
        if (!t.skip.empty()) story_.debugSkipTo(t.skip);
        if (!t.quest.empty() && !story_.startQuest(t.quest)) aout << "TEST: couldn't start " << t.quest << std::endl;
        testStage_.store(2);
        return;
    }
    float x = playerPos_.x, z = playerPos_.z;
    float lookX = 0.0f, lookZ = 0.0f;   // something to face (the camp, the vein), or none
    bool look = false;
    switch (t.place) {
        case 1: x = t.x; z = t.z; break;
        case 2: x = story_.world().raid.x; z = story_.world().raid.z; break;
        case 3: x = Camp::x(); z = Camp::z() - 4.0f; break;
        case 4: {   // 20 m short of the first camp, on the hub's side: its slavers in sight, not yet roused
            const auto& s = Slavers::sites()[0];
            float dx = Camp::x() - s.x, dz = Camp::z() - s.z, d = std::max(1.0f, std::sqrt(dx * dx + dz * dz));
            x = s.x + dx / d * 20.0f; z = s.z + dz / d * 20.0f;
            lookX = s.x; lookZ = s.z; look = true;
            break;
        }
        case 5: {
            const auto& vs = StoryData::veins(story_.zone());
            if (!vs.empty()) { x = vs[0].x + 2.5f; z = vs[0].z; lookX = vs[0].x; lookZ = vs[0].z; look = true; }
            break;
        }
        default: break;
    }
    playerPos_.x = x; playerPos_.z = z;
    if (look && (lookX != x || lookZ != z)) {   // facing it, the camera behind
        playerYawDeg_ = yawDegFromDirection(lookX - x, lookZ - z);
        camYawRad_ = remainderf(playerYawDeg_ * (3.14159265f / 180.0f) + 3.14159265f, 6.2831853f);
    }
    playerVelocity_ = {0, 0, 0};
    playerGroundedYInitialized_ = false;
    player_->restoreAll();
    aout << "TEST: ready - skip " << (t.skip.empty() ? "-" : t.skip) << ", quest " << (t.quest.empty() ? "-" : t.quest)
         << ", place " << t.place << " at " << x << "," << z << ", zone " << story_.zone() << std::endl;
    testStage_.store(3);
}

std::string Renderer::debugLive(const std::string& cmd) {
    LocalAuthority& a = localAuthority();
    if (cmd == "hour") { a.debugAdvance(3600); return "Clock +1 hour"; }
    if (cmd == "day") { a.debugAdvance(86400); return "Clock +1 day"; }
    if (cmd == "gold") { if (player_) player_->addGold(1000, "debug"); return "+1000 gold"; }
    if (cmd == "callguild") return callGuild();
    if (cmd == "gemshop") { std::string s; for (const auto& r : gemShopRows()) s += (s.empty() ? "" : ";") + r; return s; }   // (the phone's gem shop)
    if (cmd.rfind("gembuy ", 0) == 0) return gemShopBuy(cmd.substr(7));
    if (cmd == "gems?") return std::to_string(gemCount());
    if (cmd.rfind("fight ", 0) == 0 && player_) {   // "fight <boss name>": that boss (with its usual company) before you, to test it
        const std::string who = cmd.substr(6);
        struct B { const char* name; MonsterRace race; MonsterClass cls; const char* adds; MonsterRace addRace; int n; };
        static const B kBosses[] = {
            {"Skarn Grey-Hide", MonsterRace::WEREWOLF, MonsterClass::CAPTAIN, "Pen Guard", MonsterRace::BOUDA, 2},
            {"Spotted Grin", MonsterRace::BOUDA, MonsterClass::CAPTAIN, "Tracker's Hound", MonsterRace::BOUDA, 1},
            {"Red-Crest Lieutenant", MonsterRace::LIZARD_MEN, MonsterClass::CAPTAIN, "Kobold Grain-Thief", MonsterRace::KOBOLD, 3},
            {"The Collar-Master", MonsterRace::ORC, MonsterClass::CAPTAIN, "", MonsterRace::ORC, 0},
            {"Old Grey", MonsterRace::WOLF, MonsterClass::CAPTAIN, "", MonsterRace::WOLF, 0}};
        for (const auto& b : kBosses)
            if (who == b.name) {
                std::vector<EncounterWave> g = {{b.race, b.cls, b.name, 1}};
                if (b.n > 0) g.push_back({b.addRace, MonsterClass::FOOT_SOLDIER, b.adds, b.n});
                spawnGroup(g, false, std::max(1, player_->getLevel()));
                return std::string("Fight: ") + b.name;
            }
        return "No boss called " + who;
    }
    if (cmd == "guild?") return guildCallable() ? "1" : "0";
    if (cmd == "fillroom" && player_) {   // a full Collar Room for the medium bosses (two stand-in generals), to test making room
        std::lock_guard<std::mutex> lock(territoryMutex_);
        auto& g = player_->fates().generals;
        g.push_back("m:Grisk the Tally"); g.push_back("m:Old Mother Vane");
        player_->fates().await("boss_test", "The Collar-Master", -1, false);   // a medium boss awaiting your verdict
        return "Collar Room: " + std::to_string(g.size()) + " generals";
    }
    if (cmd.rfind("body ", 0) == 0 && player_) {   // "body <gender 0|1> <type 0-3|-1> [tattoo 0-3] [skin hex] [hair hex]"
        std::stringstream bs(cmd.substr(5));
        int g = 0, t = -1, k = 0; std::string skin, hair;
        bs >> g >> t >> k >> skin >> hair;
        Appearance look = player_->getAppearance();
        look.gender = g == 1 ? Gender::FEMALE : Gender::MALE;
        look.bodyType = std::clamp(t, -1, 3); look.tattoo = std::clamp(k, 0, 3);
        if (!skin.empty()) look.skin = (uint32_t) std::stoul(skin, nullptr, 16);
        if (!hair.empty()) look.hair = (uint32_t) std::stoul(hair, nullptr, 16);
        player_->setAppearance(look);
        playerGender_ = look.gender;
        return "Body index " + std::to_string(playerBodyIndex()) + ", tattoo " + std::to_string(look.tattoo);
    }
    if (cmd == "shards") { if (player_) player_->addShards(10, "debug"); return "+10 Creation Shards"; }
    if (cmd.rfind("herbs", 0) == 0 && player_) {   // "herbs N": N of every herb (test kit); "herbs" alone: what's held
        int n = cmd.size() > 6 ? atoi(cmd.c_str() + 6) : 0;
        std::string out = "Herbs:";
        for (int k = 0; k < Character::kHerbKinds; k++) { player_->addHerb(k, n); out += " " + std::to_string(player_->herbCount(k)); }
        return out + " | draught " + std::to_string(player_->draughtTier()) + " denflask " + (player_->denFlask() ? "1" : "0")
             + " tonics " + std::to_string(player_->tonics(0)) + "," + std::to_string(player_->tonics(1)) + " active " + std::to_string(player_->tonicsActive())
             + " | flasks most " + std::to_string(flaskMost()) + " heal " + std::to_string((int) (flaskHeals() * 100)) + "% | Herbalism " + std::to_string(player_->herbalismLevel());
    }
    if (cmd.rfind("brew ", 0) == 0) return brewDo(cmd.substr(5));
    if (cmd == "cauldronrows") { std::string o; for (const auto& r : cauldronRows()) o += (o.empty() ? "" : ";") + r; return o; }
    if (cmd.rfind("cauldron ", 0) == 0) return cauldronBrew(cmd.substr(9));
    if (cmd == "title") return player_ ? "Title: " + player_->cycleTitle() : "";
    if (cmd == "titlename") return player_ ? player_->getCurrentTitleName() : "";
    if (cmd == "brewrows") { std::string o; for (const auto& r : brewRows()) o += (o.empty() ? "" : ";") + r; return o; }
    if (cmd == "terraincull off" || cmd == "terraincull on") { debugTerrainAll_.store(cmd == "terraincull off"); return cmd; }
    if (cmd.rfind("goto ", 0) == 0) {   // "goto <x> <z>": stand there
        float x = 0, z = 0;
        if (sscanf(cmd.c_str() + 5, "%f %f", &x, &z) != 2) return "goto <x> <z>";
        playerPos_.x = x; playerPos_.z = z; playerPos_.y = groundHeight(x, z);
        return cmd;
    }
    if (cmd.rfind("quick ", 0) == 0 && player_) {   // "quick <spell>", "quick none"
        std::string n = cmd.substr(6);
        bool ok = player_->setQuickSpell(n == "none" ? "" : n);
        aout << "QUICK: " << n << (ok ? " set" : " REFUSED") << ", now [" << player_->getQuickSpell() << "]" << std::endl;
        return ok ? "Quick attack: " + n : "Can't go on the quick attack: " + n;
    }
    if (cmd == "hands" && player_) {
        auto name = [&](Slot s) { auto it = player_->getEquippedItem(s); return it ? it->getName() : std::string("empty"); };
        std::string o = "right [" + name(Slot::HAND_R) + "] left [" + name(Slot::HAND_L) + "] quick [" + player_->getQuickSpell() + "]";
        aout << "HANDS: " << o << std::endl;
        return o;
    }
    if (cmd == "quicksave" && player_) {   // a save from before the rule: a quick spell beside a sword. The sword must stay.
        Character old(Order::WARDEN, Gender::MALE);   // (a new character holds the Warden's Blade)
        std::string data = old.saveData(), key = "|spells";
        size_t at = data.find(key);
        if (at != std::string::npos) data.insert(at, "|quickEmber Spark");
        Character back(Order::WARDEN, Gender::MALE);
        back.loadData(data);
        auto held = back.getEquippedItem(Slot::HAND_R);
        std::string o = "old save with a sword and a quick spell: right [" + (held ? held->getName() : std::string("empty")) + "] quick [" + back.getQuickSpell() + "]";
        back.setQuickSpell("Ember Spark");
        held = back.getEquippedItem(Slot::HAND_R);
        Character again(Order::WARDEN, Gender::MALE);
        again.loadData(back.saveData());
        auto kept = again.getEquippedItem(Slot::HAND_R);
        o += " | set it: right [" + (held ? held->getName() : std::string("empty")) + "] | saved and loaded: right [" +
             (kept ? kept->getName() : std::string("empty")) + "] quick [" + again.getQuickSpell() + "] pack " +
             std::to_string(back.getInventory().size()) + " -> " + std::to_string(again.getInventory().size());
        aout << "QUICKSAVE: " << o << std::endl;
        return o;
    }
    if (cmd.rfind("hp ", 0) == 0 && player_) {   // "hp 20": health at that percent, to see the HUD's warnings
        player_->restoreAll();
        player_->takeDamage(player_->getMaxHealth() * (1.0f - std::clamp(atoi(cmd.c_str() + 3), 1, 100) / 100.0f));
        return "Health " + std::to_string(player_->getHealthPercent()) + "%";
    }
    if (cmd == "captain" && currentMonster_ && !isMonsterDying_) {   // the engaged enemy becomes a captain of its race
        currentMonster_ = std::make_unique<Monster>(currentMonster_->getRace(), MonsterClass::CAPTAIN, currentMonster_->getLevel());
        return "A captain";
    }
    if (cmd.rfind("foe ", 0) == 0 && currentMonster_ && !isMonsterDying_) {   // "foe RACE LEVEL CLASS": the engaged enemy becomes that one
        int race = 0, level = 1, cls = 0;
        sscanf(cmd.c_str() + 4, "%d %d %d", &race, &level, &cls);
        race = std::clamp(race, 0, (int) MonsterRace::WOLF);
        currentMonster_ = std::make_unique<Monster>((MonsterRace) race, (MonsterClass) std::clamp(cls, 0, 4), std::max(1, level));
        currentMonsterRace_ = (MonsterRace) race;
        enemyBrain_ = EnemyBrain();
        enemyBrain_.ai = EnemyAI::Chase;
        enemyAnim_.oneShot.clear();
        return foeName(*currentMonster_);
    }
    if (cmd.rfind("tough ", 0) == 0) { debugTough_.store(atoi(cmd.c_str() + 6) != 0); return cmd; }   // enemies 8x health, blows don't hurt you (what their skills leave still does)
    if (cmd == "lockinfo") {   // how squarely you and the camera face the target, and what the legs play
        float dx = enemyPos_.x - playerPos_.x, dz = enemyPos_.z - playerPos_.z;
        float to = yawDegFromDirection(dx, dz), body = std::fmod(to - playerYawDeg_ + 540.0f, 360.0f) - 180.0f;
        float cam = remainderf(atan2f(-dx, -dz) - camYawRad_, 6.2831853f) * 57.29578f;
        char s[220];
        snprintf(s, sizeof s, "%s %s, %.1f m, body off %.0f, camera off %.0f, speed %.2f, %s at %.2f", lockedOn() ? "locked on" : "not locked", currentMonster_ ? foeName(*currentMonster_).c_str() : "-",
                 sqrtf(dx * dx + dz * dz), body, cam, sqrtf(playerVelocity_.x * playerVelocity_.x + playerVelocity_.z * playerVelocity_.z),
                 playerAnim_.oneShot.empty() ? playerAnim_.clip.c_str() : playerAnim_.oneShot.c_str(), fpBlend_);
        return s;
    }
    if (cmd == "unlock") { handleUnlockTarget(); return cmd; }
    if (cmd.rfind("foemove ", 0) == 0 && currentMonster_) {   // "foemove slam": the engaged enemy plays that clip where it stands
        const SkeletalModel* s = currentEnemySkeletal();
        std::string c = cmd.substr(8);
        if (!s || !s->hasClip(c)) return "It has no " + c;
        triggerOneShot(enemyAnim_, s, c);
        enemyBrain_.ai = EnemyAI::Notice;
        return c + (s->learned(c) ? " (learned)" : " (its own)");
    }
    if (cmd == "stuck" && currentMonster_ && isProctor(*currentMonster_) && proctorStage_ == 1) {   // the Proctor's baton in the ground now (to test from behind)
        proctorStuckUntil_ = blowClock_ + kBatonStuck; enemyBrain_.ai = EnemyAI::Recover; enemyBrain_.stun = enemyBrain_.timer = kBatonStuck; enemyBrain_.strikeDone = true;
        return cmd;
    }
    if (cmd.rfind("autoevade ", 0) == 0) { debugAutoEvade_.store(atoi(cmd.c_str() + 10)); return cmd; }   // 1 dodges, 2 rolls, just before each blow
    if (cmd.rfind("play ", 0) == 0) { debugPlay_.store(atoi(cmd.c_str() + 5)); if (debugPlay_.load() == 0) debugAutoGuard_.store(false); return cmd; }   // the game plays itself (Simulation::updatePlayItself)
    if (cmd.rfind("skills ", 0) == 0) { debugSkills_.store(atoi(cmd.c_str() + 7)); return cmd; }   // 1: every enemy uses its skill whenever it can; 2: and swings nothing else
    if (cmd.rfind("guardrating ", 0) == 0) { debugGuardRating_.store(atoi(cmd.c_str() + 12)); return cmd; }   // -1: your own
    if (cmd.rfind("rare ", 0) == 0) { debugRare_.store(atoi(cmd.c_str() + 5)); return cmd; }   // every enemy from now that many ranks up; 0 as usual, -1 never
    if (cmd.rfind("drops ", 0) == 0 && player_) {   // "drops LUCK": a thousand kills of each class, what they left
        int luck = atoi(cmd.c_str() + 6);
        std::string o;
        for (int c = 0; c < 5; c++) for (int rare : {0, 1}) {
            if (rare && c > 0) continue;
            Monster m(MonsterRace::ORC, (MonsterClass) c, 10);
            if (rare) m.makeRare(3);
            long gold = 0; int stones = 0, parts = 0, bars = 0, gear = 0, by[7] = {}, weapons = 0, low = 99;
            const int N = 1000;
            for (int k = 0; k < N; k++) {
                auto d = LootSystem::generateLoot(m, 10, luck);
                gold += d.gold; stones += d.stoneCount > 0; parts += d.componentCount > 0; bars += d.metalCount > 0;
                for (auto& g : d.gear) { gear++; by[(int) g->getRank()]++; weapons += g->getStats().rawDamage > 0; low = std::min(low, (int) g->getRank()); }
            }
            o += "\nDROPS luck " + std::to_string(luck) + " class " + std::to_string(c) + (rare ? " rare+3" : "") + ": gold " + std::to_string(gold / N) + ", stones " +
                 std::to_string(stones / 10) + "%, materials " + std::to_string(parts / 10) + "%, bars " + std::to_string(bars / 10) + "%, gear " + std::to_string(gear / 10) + "% (weapons " +
                 std::to_string(weapons) + ") ranks";
            for (int r = 0; r < 7; r++) o += " " + std::to_string(by[r]);
        }
        aout << o << std::endl;
        return o;
    }
    if (cmd == "lootpile" && player_) {   // a piece of every rank on the ground where you stand
        AshPile p; p.pos = playerPos_; p.delay = 0.0f; p.loot = DropResult{};
        p.loot.gold = 120; p.loot.stoneRank = ManaStoneRank::RARE; p.loot.stoneCount = 1; p.loot.componentCount = 4; p.loot.metal = MetalType::ORICHALCUM; p.loot.metalCount = 2;
        for (int r = 5; r >= 0; r--) p.loot.gear.push_back(LootSystem::gear((EquipmentRank) r, player_->getLevel()));
        std::lock_guard<std::mutex> lock(lootMutex_);
        ashPiles_.push_back(p);
        return "A pile";
    }
    if (cmd == "ranks" && player_) {   // a sword of every rank in the pack, to see the colours
        static const char* kNames[] = {"Standard Sword", "Good Sword", "Fine Sword", "Epic Sword", "Unique Sword", "Legendary Sword", "Mythical Sword"};
        for (int r = 0; r < 7; r++) {
            auto it = std::make_shared<Item>(kNames[r], Slot::HAND_R, (EquipmentRank) r);
            it->setWeaponType(WeaponType::ONE_HANDED); it->setWeaponKind(WeaponKind::SWORD);
            it->getStats().rawDamage = 10.0f + 10.0f * (float) r;
            player_->addItemToInventory(it, "debug");
        }
        return "A sword of every rank";
    }
    if (cmd == "mythical" && player_) {   // a mythical sword in the pack, offered twice: only one is kept
        for (int k = 0; k < 2; k++) {
            auto it = std::make_shared<Item>("Dawnbreaker", Slot::HAND_R, EquipmentRank::MYTHICAL);
            it->setWeaponType(WeaponType::ONE_HANDED); it->setWeaponKind(WeaponKind::SWORD);
            it->getStats().rawDamage = 90.0f;
            player_->addItemToInventory(it, "debug");
        }
        int n = 0;
        for (const auto& it : player_->getInventory()) n += it && it->isMythical();
        aout << "MYTHICAL: " << n << " in the pack" << std::endl;
        return std::to_string(n) + " mythical";
    }
    if (cmd.rfind("edge ", 0) == 0 && player_) {   // "edge N K S": the smith's edge on row N, K times, with stone S (0 .. 3)
        int row = 0, times = 1, stone = 0; std::string o;
        sscanf(cmd.c_str(), "edge %d %d %d", &row, &times, &stone);
        for (int k = 0; k < times; k++) {
            auto rows = critEdgeRows(stone);
            if (row < 0 || row >= (int) rows.size()) break;
            o = critEdgeAdd(atoi(rows[row].c_str()), stone);
        }
        aout << "EDGE: " << o << " | crit " << player_->getCritChance() << " smith " << player_->critFromSmith() << std::endl;
        return o;
    }
    if (cmd == "critforge" && player_) {   // each weapon forged with Critical, saved and loaded; and a save from before it
        std::vector<std::string> names;
        auto s = smithOf(*player_, names);
        std::string o;
        for (int metal : {0, 4}) for (int i = 0; i < (int) ForgeCraft::blueprints().size(); i += 4) {
            auto p = planOf(0, i, metal, 0, 1, 1 << ForgeCraft::CRITICAL, 1, 1);
            auto made = ForgeCraft::forge(s, p, {}).item;
            std::string text = made->serialize();
            auto back = Item::deserialize(text);
            o += made->getName() + " " + std::to_string(made->addedCrit()) + (back && fabsf(back->addedCrit() - made->addedCrit()) < 0.001f ? " kept; " : " LOST; ");
        }
        auto old = Item::deserialize("Old Blade#10#0#1#1,2,3,4,0,0,50,1,0.1,0,0,0.05,1,0.2,0.2,90,100#Empty##0#1#0,1,0#0#0,-1");
        o += old ? "old save: damage " + std::to_string(old->getStats().rawDamage) + " durability " + std::to_string(old->getStats().durability) + " crit " + std::to_string(old->addedCrit()) : "old save: FAILED";
        o += " | old ranks:";
        for (int r = 0; r < 7; r++) {
            auto was = Item::deserialize("Old#10#" + std::to_string(r) + "#1#1,2,3,4,0,0,50,1,0.1,0,0,0,1,0.2,0.2,90,100#Empty##0#1#0,1,0#0#0,-1");
            auto again = was ? Item::deserialize(was->serialize()) : nullptr;
            o += " " + std::to_string(r) + ">" + (was ? std::to_string((int) was->getRank()) : "?") + ">" + (again ? std::to_string((int) again->getRank()) : "?");
        }
        aout << "CRITFORGE: " << o << std::endl;
        return o;
    }
    if (cmd == "oldskills") {   // a save from before the mastery rule: the last Fire skill open and slotted, but not begun; then begun
        std::string o;
        for (int begun : {1, 6}) {
            Character c(Order::WARDEN, Gender::MALE);
            c.debugFireSpells();
            std::string data = c.saveData();
            const std::string was = "Inferno Cataclysm:5";
            if (size_t at = data.find(was); at != std::string::npos) data.replace(at, was.size(), "Inferno Cataclysm:" + std::to_string(begun));
            Character back(Order::WARDEN, Gender::MALE);
            back.loadData(data);
            o += "level " + std::to_string(begun) + ": " + (back.findSpellByName("Inferno Cataclysm") ? "open" : "locked") + (back.isSpellEquipped("Inferno Cataclysm") ? ", on the bar; " : ", off the bar; ");
        }
        aout << "OLDSKILLS: " << o << std::endl;
        return o;
    }
    if (cmd.rfind("points ", 0) == 0 && player_) {   // "points Fire 60": that many skill points into a tree, broadly; says what opened
        char id[32] = {}; int n = 0;
        if (sscanf(cmd.c_str(), "points %31s %d", id, &n) != 2) return "points TREE N";
        player_->debugSkillPoints(n);
        std::string o;
        auto openCount = [&] { int k = 0; for (auto& l : getTreeInfo(id)) { std::stringstream ss(l); std::string f; for (int i = 0; i < 8; i++) std::getline(ss, f, '|'); k += f == "1"; } return k; };
        int open = openCount();
        for (int p = 1; p <= n; p++) {   // each point to the lowest open skill, as a player spreading out would
            std::string pick; int low = 999;
            for (auto& l : getTreeInfo(id)) {
                std::vector<std::string> f; std::stringstream ss(l); std::string x;
                while (std::getline(ss, x, '|')) f.push_back(x);
                if (f.size() > 8 && f[7] == "1" && atoi(f[1].c_str()) < atoi(f[2].c_str()) && atoi(f[1].c_str()) < low) { low = atoi(f[1].c_str()); pick = f[0]; }
            }
            if (pick.empty()) break;
            player_->investPoint(pick);
            int now = openCount();
            if (now > open) { o += " | " + std::to_string(p) + " points: " + std::to_string(now) + " open"; open = now; }
        }
        aout << "POINTS: " << id << o << std::endl;
        return o;
    }
    if (cmd.rfind("crit ", 0) == 0) { debugCrit_.store(atoi(cmd.c_str() + 5)); return cmd; }   // the chance in percent; -1 the character's own
    if (cmd.rfind("autoheal ", 0) == 0) { debugAutoHeal_.store(atoi(cmd.c_str() + 9)); return cmd; }   // 1: drinks when under half health
    if (cmd.rfind("autoguard ", 0) == 0) { debugAutoGuard_.store(atoi(cmd.c_str() + 10)); return cmd; }   // 1: the guard pressed in time for every blow
    if (cmd.rfind("felled ", 0) == 0 && player_) {   // the death screen for each kind of blow: strike, heavy, kick, slam, arrow, fall
        static const char* kKinds[] = {"", "strike", "heavy", "kick", "slam", "arrow", "fall"};
        PlayerBlow b;
        for (int k = 1; k < 7; k++) if (cmd.substr(7) == kKinds[k]) b.kind = (PlayerBlow::Kind) k;
        if (b.kind == PlayerBlow::FALL) lastBlow_ = b;
        else {
            b.by = "Unyielding Frost Troll Captain"; b.race = "Frost Troll"; b.level = player_->getLevel();
            b.damage = b.total = 0.3f * player_->getMaxHealth(); b.share = 0.3f; b.blows = b.foes = 1;
            lastBlow_ = b;
        }
        if (b.kind == PlayerBlow::NOTHING) { lastBlow_.kind = PlayerBlow::HEAVY; setStageResult("lost|0|3|0|2|5"); return "A stage lost"; }   // "felled stage"
        notifyPlayerDied();
        return "The death screen: " + cmd.substr(7);
    }
    if (cmd == "conditions" && player_) {   // one of each, to see the HUD's row
        player_->getEffects().addEffect(EffectType::BURN, 8.0f, 4.0f, "Burning");
        player_->getEffects().addEffect(EffectType::BLEED, 12.0f, 2.0f, "Bleeding");
        player_->debugShield(140.0f);
        return "Burning, bleeding, an Aegis";
    }
    if (cmd == "nomana on" || cmd == "nomana off") { debugNoMana_.store(cmd == "nomana on"); return cmd; }
    if (cmd == "ultsave" && player_) {   // a save from before the ultimate buttons: an ultimate on a skill button moves to one
        auto show = [](const Character& c) { std::string o; for (const auto& n : c.getEquippedSpells()) o += "[" + n + "]"; return o; };
        Character c(Order::WARDEN, Gender::MALE);
        c.debugFireSpells();
        std::string data = c.saveData();
        size_t at = data.find("|spells"), end = data.find('|', at + 1);
        data.replace(at, end - at, "|spellsFlame Lash,Inferno Cataclysm,,Pyroclasm");
        Character old(Order::WARDEN, Gender::MALE);
        old.loadData(data);
        Character again(Order::WARDEN, Gender::MALE);
        again.loadData(old.saveData());
        std::string o = "old save [Flame Lash][Inferno Cataclysm][][Pyroclasm] loads as " + show(old) + " | saved and loaded " + show(again) +
                        (show(old) == show(again) ? " SAME" : " DIFFERENT");
        bool wrong1 = old.setSpellSlot(0, "Inferno Cataclysm"), wrong2 = old.setSpellSlot(4, "Flame Lash"), right = old.setSpellSlot(5, "Inferno Cataclysm");
        o += std::string(" | ultimate on button 1 ") + (wrong1 ? "ALLOWED" : "refused") + ", Flame Lash on an ultimate button " + (wrong2 ? "ALLOWED" : "refused") +
             ", ultimate on the second one " + (right ? "allowed " : "REFUSED ") + show(old);
        aout << "ULTSAVE: " << o << std::endl;
        return o;
    }
    if (cmd == "kits") {   // each weapon the creator offers: in hand, alone, and the same after a save
        static const char* kNames[(int) StartingKit::COUNT] = {"one-handed", "two-handed", "bow", "unarmed", "mage's staff"};
        std::string all;
        for (int k = 0; k < (int) StartingKit::COUNT; k++) {
            auto show = [](Character& c) {
                auto it = c.getEquippedItem(Slot::HAND_R);
                std::string o = it ? it->getName() + " (kind " + std::to_string((int) it->getWeaponKind()) + ")" : "empty hands";
                int weapons = 0;
                for (const auto& i : c.getInventory()) if (i && i->getSlot() == Slot::HAND_R) weapons++;
                return o + ", " + std::to_string(weapons) + " more in the pack";
            };
            Character c(Order::WARDEN, Gender::FEMALE);
            CreationChoices choice;
            choice.kit = (StartingKit) k;
            c.applyCreation(choice);
            Character again(Order::WARDEN, Gender::FEMALE);
            again.loadData(c.saveData());
            std::string first = show(c), second = show(again);
            std::string o = std::string(kNames[k]) + ": " + first + (first == second ? " | saved and loaded SAME" : " | saved and loaded DIFFERENT: " + second);
            aout << "KITS: " << o << std::endl;
            all += o + "\n";
        }
        return all;
    }
    if (cmd == "townview") {   // why the TOWN VIEW button is or isn't offered
        std::string o;
        if (!player_) o += "no player; ";
        else {
            if (inHall_) o += "in the Hall; ";
            if (indoors()) o += "indoors; ";
            if (creatorMode_) o += "creator; ";
            if (story_.zone() != StoryData::kSteppe) o += "zone " + std::to_string(story_.zone()) + "; ";
            if (story_.busy()) o += "story busy; ";
            if (story_.inEncounter()) o += "in an encounter; ";
            if (currentMonster_ || isMonsterDying_) o += "an enemy engaged; ";
            if (!player_->getTown().founded()) o += "no town; ";
            float dx = playerPos_.x - Town::kCentreX, dz = playerPos_.z - Town::kCentreZ;
            o += "from the Hall " + std::to_string((int) sqrtf(dx * dx + dz * dz)) + " m (" + std::to_string((int) (Town::kSanctuaryRadius + 10.0f)) + " allowed)";
        }
        o = (townViewAvailable() ? "OFFERED: " : "NOT OFFERED: ") + o;
        aout << "TOWNVIEW: " << o << std::endl;
        return o;
    }
    if (cmd == "movecheck") {   // each spell and starting-sword move: its clip there, its moment inside the clip's blow
        const SkeletalModel* skel = currentPlayerSkeletal();
        int checked = 0, wrong = 0;
        auto check = [&](const char* clip, float at, float cancel, bool needsBlow) {
            checked++;
            std::string bad;
            if (!skel || !skel->hasClip(clip)) bad = "no clip";
            else {
                float open = skel->clipEvent(clip, "hit_open"), close = skel->clipEvent(clip, "hit_close"), end = skel->clipDuration(clip);
                float off = skel->clipEvent(clip, "cancel_open");
                if (open < 0.0f && needsBlow) bad = "no blow marked";
                else if (needsBlow && (at < open || at > close)) bad = "at " + std::to_string(at) + ", the blow is " + std::to_string(open) + " to " + std::to_string(close);
                else if (needsBlow && off >= 0.0f && fabsf(off - cancel) > 0.02f) bad = "cancels at " + std::to_string(cancel) + ", the clip at " + std::to_string(off);
                else if (at > end || cancel > end) bad = "past the clip's end";
            }
            if (!bad.empty()) { wrong++; aout << "MOVECHECK: " << clip << " WRONG - " << bad << std::endl; }
        };
        for (const AttackMove& m : kOneHandedMoves) check(m.clip, m.impact, m.cancelAt, true);
        for (Element el : {Element::FIRE, Element::WATER, Element::WIND, Element::EARTH})
            for (SpellTier tier : {SpellTier::BULLET, SpellTier::BOLT, SpellTier::SPIKES, SpellTier::WAVE, SpellTier::ULTIMATE})
                for (int hands : {CAST_ARMED, CAST_BARE, CAST_STAFF}) {
                    CastSet set = castSetFor(el, (int) tier, hands);
                    for (int i = 0; i < set.count; i++) check(set.steps[i].clip, set.steps[i].release, set.steps[i].cancelAt, hands != CAST_STAFF);
                }
        std::string o = std::to_string(checked) + " moves checked, " + std::to_string(wrong) + " wrong";
        aout << "MOVECHECK: " << o << std::endl;
        return o;
    }
    if ((cmd == "firespells" || cmd == "waterspells" || cmd == "windspells" || cmd == "earthspells") && player_) {
        // Every attack spell of one element: the first on the quick attack, the rest on the buttons.
        player_->debugSpells(cmd[0] == 'f' ? Element::FIRE : cmd == "waterspells" ? Element::WATER : cmd[0] == 'w' ? Element::WIND : Element::EARTH);
        std::string o;
        for (const auto& n : player_->getEquippedSpells()) o += "[" + n + "]";
        aout << "SPELLS: quick [" << player_->getQuickSpell() << "] " << o << std::endl;
        return o;
    }
    if (cmd == "spellsave" && player_) {   // the slots and the quick spell through a save and a load
        auto show = [](const Character& c) { std::string o; for (const auto& n : c.getEquippedSpells()) o += "[" + n + "]"; return o + " quick [" + c.getQuickSpell() + "]"; };
        std::string data = player_->saveData();
        Character copy(Order::WARDEN, Gender::MALE);
        copy.loadData(data);
        std::string old = data;   // a save from before these fields
        for (const char* key : {"|spells", "|quick"})
            if (size_t at = old.find(key); at != std::string::npos) old.erase(at, old.find('|', at + 1) - at);
        Character before(Order::WARDEN, Gender::MALE);
        before.loadData(old);
        std::string out = "live " + show(*player_) + " | loaded " + show(copy) + (show(copy) == show(*player_) ? " SAME" : " DIFFERENT") + " | old save " + show(before);
        aout << "SPELLSAVE: " << out << std::endl;
        return out;
    }
    if (cmd == "spelltest" && player_) {
        // The HUD slots by position: unequip the 2nd, slot a spell into the 4th, equip one into the gap.
        auto show = [&] { std::string o; for (const auto& n : player_->getEquippedSpells()) o += "[" + n + "]"; return o; };
        std::string out = "start " + show();
        auto names = player_->getEquippedSpells();
        if (names.size() > 1) { std::string second = names[1]; player_->unequipSpell(second);
            out += " | unequip 2nd " + show();
            player_->setSpellSlot(3, second); out += " | " + second + " -> slot 4 " + show(); }
        auto known = player_->getKnownSpellNames();
        for (const auto& k : known) if (!player_->isSpellEquipped(k)) { player_->equipSpell(k); out += " | equip " + k + " " + show(); break; }
        aout << "SPELLTEST: " << out << std::endl;
        return out;
    }
    if (cmd == "camcut on" || cmd == "camcut off") { debugCamCut_.store(cmd == "camcut on"); return cmd; }
    if (cmd == "camlog on" || cmd == "camlog off") { debugCamLog_.store(cmd == "camlog on"); return cmd; }
    if (cmd.rfind("camyaw ", 0) == 0) { debugCamYaw_.store(std::stof(cmd.substr(7))); return cmd; }
    if (cmd.rfind("softring ", 0) == 0) { debugSoftRing_.store(std::stof(cmd.substr(9))); return "Soft shadow ring " + cmd.substr(9) + " m (0 = by crowd)"; }
    if (cmd.rfind("crowd ", 0) == 0) { debugCrowd_.store(std::stof(cmd.substr(6))); return "Crowd level " + cmd.substr(6) + " (-1 = counted)"; }
    if (cmd.rfind("superscale ", 0) == 0) { debugSuperScale_.store(std::stof(cmd.substr(11))); return "Supersampling " + cmd.substr(11) + " (0 = by quality)"; }
    if (cmd == "freemove off" || cmd == "freemove on") { freeMove_ = cmd == "freemove on"; return std::string("Free movement in fights ") + (freeMove_ ? "on" : "off"); }
    if (cmd == "ult") { debugFillUlt(); return "The ultimate is charged"; }
    if ((cmd.rfind("ward ", 0) == 0 || cmd.rfind("wardup ", 0) == 0) && player_) {
        // "ward fire": that element's ward on the first spell button, to cast. "wardup lava": any
        // element's shield straight up, hidden magic included (docs/CINEMATIC.md section N).
        std::string name = cmd.substr(cmd.find(' ') + 1);
        static const std::pair<const char*, Element> kNames[] = {
                {"fire", Element::FIRE}, {"water", Element::WATER}, {"wind", Element::WIND}, {"earth", Element::EARTH},
                {"lightning", Element::LIGHTNING}, {"ice", Element::ICE}, {"plant", Element::PLANT}, {"blast", Element::BLAST},
                {"lava", Element::LAVA}, {"sand", Element::SAND}, {"light", Element::LIGHT}, {"none", Element::NONE}};
        Element el = Element::NONE; bool found = false;
        for (const auto& [n, e] : kNames) if (name == n) { el = e; found = true; }
        if (!found) return "No such element: " + name;
        if (cmd[4] == 'u') { raiseWard(el); return "Ward up: " + name; }
        const auto& tree = el == Element::WATER ? SkillTreeData::kWaterTree : el == Element::WIND ? SkillTreeData::kWindTree
                         : el == Element::EARTH ? SkillTreeData::kEarthTree : SkillTreeData::kFireTree;
        for (const auto& node : tree)
            if (node.branch == SkillTreeData::Branch::DEFENSIVE && node.tier == 0) {
                player_->syncTreeSpells();
                player_->setSpellSlot(0, node.name);
                player_->restoreAll();
                aout << "WARD: " << node.name << " on the first button" << std::endl;
                return std::string(node.name) + " on the first button";
            }
        return "No ward found";
    }
    if (cmd == "blockward" && player_) {   // the first ward known on the block (to test it)
        const Spell* s = player_->firstWard();
        if (!s) return "No ward known";
        player_->setBlockWard(s->name);
        return "On the block: " + s->name;
    }
    if (cmd == "wardinfo" && player_) return "ward " + std::string(player_->isWardActive() ? "up " : "down ") + std::to_string((int) player_->wardShield()) + " of " + std::to_string((int) player_->wardShieldMax()) + ", mana " + std::to_string(player_->getManaPercent()) + "%" + ", broken for " + std::to_string(player_->wardBrokenFor());
    if (cmd == "wardhit" && player_) { player_->noteWardHit(); return "The ward takes a blow"; }
    if (cmd == "mastersmith" && player_) {   // Forge: master smith (TEST MODES)
        player_->debugMasterSmith(60);
        std::vector<std::string> names;
        auto s = smithOf(*player_, names);
        return "Master smith: Smithing " + std::to_string(s.level) + ", Str " + std::to_string(s.strength) + ", Dex " +
               std::to_string(s.dexterity) + ", forge " + std::to_string(s.forgeLevel);
    }
    if (cmd == "dump") {
        Account acc;
        { std::lock_guard<std::mutex> g(accountMutex()); acc = account(); }
        aout << "LIVE: clock +" << a.debugOffset() << "s, audit #" << a.auditCount() << ", crafted today " << a.craftedToday()
             << "/" << a.config().craftDailyCap << ", purchase flags " << a.purchaseFlags() << std::endl;
        aout << "LIVE: account shards " << acc.shards << ", forge " << acc.forgeLevel << ", titles " << acc.titles.size()
             << ", slot3 " << acc.slot3Unlocked << ", gold " << (player_ ? player_->getGold() : -1) << std::endl;
        for (const auto& e : a.recent(12)) aout << "LIVE: audit #" << e.seq << " @" << e.when << " " << e.what << std::endl;
        return "Audit log: " + std::to_string(a.auditCount()) + " entries. Shards " + std::to_string(acc.shards) +
               ", clock +" + std::to_string(a.debugOffset() / 3600) + " h (logcat LIVE:)";
    }
    // Dialogue standing (docs/story/DIALOGUE_AND_STANDING.md): "standing" prints the ledger,
    // "standing Haska=-60" / "standing council=30" / "standing mercy=40" sets a score.
    if (cmd.rfind("legend", 0) == 0) {   // legendaries (Legendary.h, docs/LEGENDARIES.md)
        if (!player_) return "No character";
        if (cmd == "legend drop") { forceLegendDrop_.store(true); return "The next captain or greater drops a legendary"; }
        auto held = player_->getEquippedItem(Slot::HAND_R);
        float dmg = held ? held->getStats().rawDamage : 0.0f;
        if (cmd == "legend all") {
            for (int i = 1; i < Legend::COUNT; ++i)
                player_->addItemToInventory(LegendaryItems::named(Legend::def(i).kind, player_->getLevel(), dmg), "debug");
            return "All " + std::to_string(Legend::COUNT - 1) + " legendaries in the pack";
        }
        WeaponKind kind = held ? held->getWeaponKind() : WeaponKind::SWORD;
        if (cmd.size() > 7) {   // "legend 2": by id
            int id = atoi(cmd.c_str() + 7);
            if (id > 0 && id < Legend::COUNT) kind = Legend::def(id).kind;
        }
        auto item = LegendaryItems::named(kind, player_->getLevel(), dmg);
        if (!item) return "No legendary for that weapon";
        if (player_->quickSpellBars(*item)) player_->setQuickSpell("");   // the test wants the weapon
        player_->equipItem(item);
        aout << "LEGEND: debug equipped " << item->getName() << std::endl;
        return "Equipped " + item->getName();
    }
    if (cmd.rfind("rift", 0) == 0) {   // rift runs (RiftRuns.h): "rift", "rift open N", "rift salvage N", "rift seed N"
        if (!player_) return "No character";
        Rifts::Progress& rp = player_->rifts();
        int n = 0;
        if (sscanf(cmd.c_str(), "rift open %d", &n) == 1) { rp.open = std::clamp(n, 1, Rifts::kMaxLevel); debugRiftsOpen_ = true; }
        else if (sscanf(cmd.c_str(), "rift salvage %d", &n) == 1) rp.salvage += std::max(0, n);
        else if (sscanf(cmd.c_str(), "rift seed %d", &n) == 1) rp.seed = (uint32_t) std::max(1, n);
        Rifts::Plan pl = Rifts::plan(rp.open, rp.seed);
        std::string out = std::string(riftsUnlocked() ? "open" : "shut") + ", level " + std::to_string(rp.open) + " open, best " +
                          std::to_string(rp.best) + ", salvage " + std::to_string(rp.salvage) + ", seed " + std::to_string(rp.seed) +
                          " | level " + std::to_string(rp.open) + ": " + Rifts::currentNames(pl.currents) + ", " + pl.lord;
        aout << "RIFT: " << out << std::endl;
        return out;
    }
    if (cmd == "camps" || cmd.rfind("camp ", 0) == 0) {   // the slaver camps (SlaverCamps.h)
        if (!player_) return "No character";
        long long now = authority().nowSeconds();
        int i = -1;
        char what[16] = {};
        if (sscanf(cmd.c_str(), "camp %15s %d", what, &i) == 2 && i >= 0 && i < Slavers::count()) {
            player_->camps().debugSet(i, std::string(what) == "free", now);
            gateTimer_ = 0.0f;
        }
        std::string out = std::string(campsOpen() ? "open" : "closed (Pens not done)") + ", freed " + std::to_string(player_->camps().totalFreed()) +
                          ", waiting at the den " + std::to_string(player_->camps().waiting());
        for (int k = 0; k < Slavers::count(); ++k) {
            const auto& c = player_->camps();
            out += " | " + std::to_string(k) + " " + Slavers::sites()[k].name + (c.held(k) ? " held " + std::to_string(c.captives(k)) : " free")
                 + " x" + std::to_string(c.timesFreed(k));
        }
        aout << "CAMP: " << out << std::endl;
        return out;
    }
    if (cmd.rfind("standing", 0) == 0) {
        if (cmd.size() > 9) story_.debugStanding(cmd.substr(9));
        std::string line = story_.standingDebug();
        aout << "STANDING: " << line << std::endl;
        return line;
    }
    if (cmd == "giftkit" && player_) {   // something to give: iron, steel, mana stones, parts
        player_->addMetal(MetalType::IRON, 5); player_->addMetal(MetalType::STEEL, 5);
        player_->grantManaStone(ManaStoneRank::COMMON, 3);
        DropResult parts{}; parts.componentCount = 5; player_->addLoot(parts);
        return "Gift kit: 5 iron, 5 steel, 3 mana stones, 5 parts";
    }
    if (cmd == "buy100") return Services::hub().store.purchase("shards_100") ? "Store (fake): +100 Creation Shards" : "Store refused";
    if (cmd == "craft49") { a.debugSetCrafted(a.config().craftDailyCap - 1); return "Crafted today: " + std::to_string(a.craftedToday()) + " (one left)"; }
    if (cmd == "quests") {
        // The unseating quests under way, pushed on through the real events: kills and ore.
        for (int i = 0; i < 40; ++i) story_.onKill((int) MonsterRace::HUMAN, "");
        story_.onGather(0, 5);
        return "Unseating quests advanced (40 kills, 5 ore)";
    }
    if (cmd == "roundtrip" && player_) {
        // Save to text, load into a spare character, compare: save and reload without touching a slot.
        std::string saved = player_->saveData();
        Character copy(Order::WARDEN, Gender::MALE);
        copy.loadData(saved);
        std::string a, b;
        { std::lock_guard<std::mutex> lock(territoryMutex_); a = player_->territory().serialize(); }
        b = copy.territory().serialize();
        bool same = a == b;   // (the spare has no story bound, so its quests don't round-trip: only the territory is compared)
        aout << "LIVE: roundtrip territory " << (a == b ? "same" : "DIFFERENT") << ", whole save " << (copy.saveData() == saved ? "same" : "DIFFERENT")
             << " (" << saved.size() << " chars)" << std::endl;
        if (a != b) aout << "LIVE: before " << a << std::endl << "LIVE: after  " << b << std::endl;
        std::string back = copy.saveData();
        size_t at = 0;
        while (at < saved.size() && at < back.size() && saved[at] == back[at]) at++;
        if (back != saved) aout << "LIVE: whole save first differs at " << at << ": [" << saved.substr(at >= 30 ? at - 30 : 0, 80)
                                << "] vs [" << back.substr(at >= 30 ? at - 30 : 0, 80) << "]" << std::endl;
        return same ? "Round trip: identical" : "Round trip: DIFFERENT (see logcat)";
    }
    return "Unknown command " + cmd;
}

// --- The territory map (TerritorySystem.h, docs/TERRITORY_BRIEF.md section 3) ---

// Pledges from the story, then the clock: reports, quests done, counters that
// landed unanswered. Caller holds territoryMutex_.
void Renderer::territoryNewsLocked(const std::string& line) {
    aout << "TERRITORY: " << line << std::endl;
    territoryNews_.push_back(line);
    while (territoryNews_.size() > 6) territoryNews_.pop_front();
    territoryFresh_.push_back(line);
    if (territoryFresh_.size() > 8) territoryFresh_.erase(territoryFresh_.begin());
}

// What a villain step asks for: quests started, titles granted, news.
static void applyVillainAsk(const Villain::Ask& a, StoryDirector& story, const std::function<void(const std::string&)>& news) {
    for (const auto& q : a.startQuests) story.startQuest(q);
    for (const auto& t : a.titles) if (Titles::grant(t)) news(std::string("Title earned: ") + Titles::name(t));
    for (const auto& n : a.news) news(n);
}

void Renderer::territoryTickLocked() {
    if (!player_) return;
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    auto flags = story_.flagsSnapshot();
    auto& sys = player_->territory();
    auto news = [this](const std::string& s) { territoryNewsLocked(s); };
    if (sys.notePledges(flags, c)) news("Freed captives pledge themselves to you");
    auto& book = player_->fates();
    sys.setPledgeMult(book.pledgeMult(c, player_->knowsOrder(Order::TEMPLAR)));
    player_->villain().setBribeResist(book.bribeResist(c));
    for (const auto& who : book.resolveTrials(authority().nowSeconds())) news("The trial of " + who + " is over. Justice was seen to be done.");
    for (const auto& line : player_->lab().update(authority().nowSeconds())) news(line);
    float intel = (Titles::has("fast_intel") ? 1.0f - c.fastIntel : 1.0f) * player_->lab().intelMult();
    for (const auto& line : sys.update(now, c, flags, intel)) news(line);
    applyVillainAsk(player_->villain().update(now, sys, c, flags), story_, news);
}

std::vector<std::string> Renderer::territoryPoll() {
    std::vector<std::string> out;
    if (!player_ || creatorMode_) return out;
    std::lock_guard<std::mutex> lock(territoryMutex_);
    territoryTickLocked();
    out.swap(territoryFresh_);
    return out;
}

std::vector<std::string> Renderer::getTerritoryRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    std::lock_guard<std::mutex> lock(territoryMutex_);
    territoryTickLocked();
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    auto& sys = player_->territory();
    auto flags = story_.flagsSnapshot();
    using namespace Territory;
    Force pw = sys.playerWorld(c), bw = sys.brokerWorld(), free = sys.playerFree(c);
    std::stringstream w;
    const auto& book = player_->fates();
    w << "W|" << pw.soldiers << "|" << pw.mages << "|" << (int) sys.playerEffective(c, book.collarCount, flags.count("player_heart") > 0) << "|" << bw.soldiers << "|" << bw.mages
      << "|" << (int) bw.effective(c) << "|" << sys.heldCount() << "|" << sys.heldShare() << "|" << free.soldiers << "|" << free.mages
      << "|" << player_->getGold() << "|" << c.minFinaleShare << "|" << c.marshalShare;
    rows.push_back(w.str());
    rows.push_back("K|" + std::to_string(c.tradeRouteGold) + "|" + std::to_string((int) (c.tradePostGold * player_->lab().postCostMult())) + "|" + std::to_string(c.fortifyGold) + "|" +
                   std::to_string(c.hireSoldierGold) + "|" + std::to_string(c.hireMageGold) + "|" + std::to_string(c.intelReportsToScout));
    for (const auto& r : regions()) rows.push_back(std::string("R|") + r.id + "|" + r.name + "|" + r.lieutenant);
    for (int i = 0; i < count(); ++i) {
        const Def& d = all()[i];
        const Run& r = sys.run(i);
        // Scouted or past it: the fort, the garrison, the sub-lieutenant. Before: name and region (and trader reports).
        bool seen = r.state != State::UNSCOUTED && r.state != State::INTEL;
        int done = 0;
        for (int n = 0; n < kUnseatQuests; ++n) if (flags.count(questId(d, n))) done++;
        bool reach = d.regionId == "steppe";
        for (const auto& a : d.adjacent) {
            int j = indexOf(a);
            if (j >= 0 && (sys.run(j).post || sys.run(j).state == State::HELD || sys.run(j).state == State::UNDER_COUNTER)) reach = true;
        }
        std::stringstream t;
        t << "T|" << i << "|" << d.id << "|" << d.name << "|" << d.regionId << "|" << stateName(r.state) << "|" << (sys.contested(i) ? 1 : 0)
          << "|" << d.mapX << "|" << d.mapY << "|" << sys.timerLeft(i, now) << "|" << r.reports << "|" << done << "|" << kUnseatQuests
          << "|" << r.player.soldiers << "|" << r.player.mages << "|" << (seen ? r.broker.soldiers : -1) << "|" << (seen ? r.broker.mages : -1)
          << "|" << (int) sys.localEffective(i, c) << "|" << (seen ? (int) r.broker.effective(c) : -1) << "|" << (int) d.threshold
          << "|" << (seen ? d.baseGarrison : -1) << "|" << r.lastReported << "|" << (seen ? d.subLieutenant : std::string())
          << "|" << (d.handWritten ? 1 : 0) << "|" << (d.final ? 1 : 0) << "|" << r.fortify << "|" << (reach ? 1 : 0);
        rows.push_back(t.str());
        for (const auto& a : d.adjacent) { int j = indexOf(a); if (j > i) rows.push_back("E|" + std::to_string(i) + "|" + std::to_string(j)); }
    }
    // V|seconds to the Broker's next move|tobin revealed|player heart|titles (names, ;-joined)
    auto& vd = player_->villain();
    std::string titles;
    for (const auto& t : Titles::all()) if (Titles::has(t.id)) titles += (titles.empty() ? "" : ";") + std::string(t.name);
    rows.push_back("V|" + std::to_string(std::max(0LL, vd.nextMoveAt() - now)) + "|" + (flags.count("tobin_revealed") ? "1" : "0") + "|" +
                   (flags.count("player_heart") ? "1" : "0") + "|" + titles);
    // L|id|move|target|other|via|usual|reported|seconds left|inside|skull|striking
    for (const auto& l : vd.leads()) {
        if (!l.open) continue;
        rows.push_back("L|" + std::to_string(l.id) + "|" + Villain::moveName(l.move) + "|" + std::to_string(l.target) + "|" + std::to_string(l.other) +
                       "|" + std::to_string(l.via) + "|" + std::to_string(l.usual) + "|" + std::to_string(l.reported) + "|" +
                       std::to_string(l.move == Villain::Move::BANDITS ? -1LL : std::max(0LL, l.expires - now)) + "|" + (l.inside ? "1" : "0") + "|" +
                       (Villain::Director::skull(l, sys, c) ? "1" : "0") + "|" + (vd.striking() == l.id ? "1" : "0"));
    }
    // F|feared|just|likeHim|collars|trust|collar wall (;)|trials (name@seconds;)
    {
        std::string wall, trials;
        for (const auto& n : book.collarWall) wall += (wall.empty() ? "" : ";") + n;
        for (const auto& t : book.trials) trials += (trials.empty() ? "" : ";") + t.name + "@" + std::to_string(std::max(0LL, t.resolveAt - now));
        rows.push_back("F|" + std::to_string(book.feared) + "|" + std::to_string(book.just) + "|" + std::to_string(book.likeHim) + "|" +
                       std::to_string(book.collarCount) + "|" + std::to_string(book.trust) + "|" + wall + "|" + trials);
    }
    for (const auto& n : territoryNews_) rows.push_back("N|" + n);
    return rows;
}

std::string Renderer::territoryAction(int i, const std::string& action, int a, int b) {
    using namespace Territory;
    if (!player_ || i < 0 || i >= count()) return "0|No such place";
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    Outcome o;
    {
        std::lock_guard<std::mutex> lock(territoryMutex_);
        territoryTickLocked();
        auto& sys = player_->territory();
        auto pay = [&](int gold, const char* why) { return player_->getGold() >= gold && player_->spendGold(gold, why); };
        auto needGold = [&](int gold) { return Outcome{false, "Need " + std::to_string(gold) + " gold"}; };
        if (action == "route") {
            if (player_->getGold() < c.tradeRouteGold) o = needGold(c.tradeRouteGold);
            else if ((o = sys.openRoute(i, now, c)).ok) pay(c.tradeRouteGold, "trade route");
        } else if (action == "post") {
            int cost = (int) (c.tradePostGold * player_->lab().postCostMult());   // Front Companies
            if (player_->getGold() < cost) o = needGold(cost);
            else if ((o = sys.buildPost(i, c)).ok) pay(cost, "trade post");
        } else if (action == "unseat") {
            o = sys.startUnseating(i);
            for (const auto& q : o.startQuests) story_.startQuest(q);
            territoryTickLocked();   // quests already done (a second try) count at once
        } else if (action == "take") {
            o = sys.takeIt(i);
        } else if (action == "defend") {
            o = sys.defend(i, now);
        } else if (action == "station") {
            o = sys.station(i, a, b, c);
        } else if (action == "fortify") {
            if (player_->getGold() < c.fortifyGold) o = needGold(c.fortifyGold);
            else if ((o = sys.fortifyIt(i)).ok) pay(c.fortifyGold, "fortify");
        } else if (action == "hire") {
            a = std::max(0, a); b = std::max(0, b);
            int cost = a * c.hireSoldierGold + b * c.hireMageGold;
            if (a + b == 0) o = {false, "Hire whom?"};
            else if (!pay(cost, "hire")) o = needGold(cost);
            else { sys.hire(a, b); o = {true, "Hired " + std::to_string(a) + " soldiers, " + std::to_string(b) + " mages"}; }
        } else if (action == "reenter") {
            o = sys.reenter(i, now, c);
        } else if (action == "skip") {
            o = {true, "Debug: " + sys.skipTimer(i, now)};
            territoryTickLocked();
        } else if (action == "counter") {
            o = sys.announceCounter(i, now, c, true);
        } else if ((action == "win" || action == "lose")) {
            bool defend = sys.run(i).state == State::UNDER_COUNTER;
            sys.battleResult(i, action == "win", defend, now, c);
            BattleResult br; br.territoryId = all()[i].id; br.won = action == "win";
            authority().recordBattleResult(br);
            o = {true, std::string("Debug: battle ") + (br.won ? "won" : "lost")};
        } else if (action == "lead") {
            // a = the lead's id, b = the fork's choice (0 attack, 1 reinforce, 2 split)
            auto va = player_->villain().act(a, b, now, sys, c);
            applyVillainAsk(va, story_, [this](const std::string& s) { territoryNewsLocked(s); });
            o = {va.ok, va.message};
            if (va.ok && va.battle >= 0) {
                int stage = std::clamp(1 + (int) (va.battleStrength / 45.0f), 1, 9);
                Force from = sys.playerFree(c);
                int room = std::max(0, c.rosterCap - 1 + player_->rosterBonus());   // the Training Yard adds to it
                int m = std::min(from.mages, std::max(from.mages > 0 ? 1 : 0, room / 3)), s = std::min(from.soldiers, room - m);   // up to a third mages
                requestTerritoryBattle(va.battle, false, 0, stage, va.boost, s, m);
                o.message = va.message + (va.boost > 0 ? " (Against All Odds)" : "");
                o.battle = -1;   // started here
                leadBattle_ = true;
            }
        } else if (action == "fire") {   // debug: the Broker makes move `a` now
            auto va = player_->villain().fire((Villain::Move) std::clamp(a, 0, (int) Villain::Move::COUNT - 1), now, sys, c, story_.flagsSnapshot());
            applyVillainAsk(va, story_, [this](const std::string& s) { territoryNewsLocked(s); });
            o = {va.ok, va.ok ? std::string("Debug: ") + Villain::moveName((Villain::Move) a) : va.message};
        } else if (action == "fate") {   // debug: this territory's sub-lieutenant awaits a verdict
            player_->fates().await(all()[i].id, all()[i].subLieutenant, i);
            o = {true, "Debug: " + all()[i].subLieutenant + " awaits your verdict"};
        } else if (action == "quickhold") {   // debug: this territory taken and garrisoned at once (20 soldiers hired for it)
            sys.hire(20, 1);
            Run& r = sys.editRun(i);
            r.route = true; r.post = true; r.state = State::BATTLE_READY;
            sys.battleResult(i, true, false, now, c);
            o = {true, "Debug: " + all()[i].name + " held"};
        } else if (action == "movenow") {   // debug: his next scheduled move is due
            player_->villain().debugMoveNow(now);
            territoryTickLocked();
            o = {true, "Debug: the Broker moved"};
        } else if (action == "tobin" || action == "heart") {   // debug: the story flags these wait on
            std::string f = action == "tobin" ? "tobin_revealed" : "player_heart";
            bool on = story_.toggleFlag(f);
            o = {true, "Debug: " + f + (on ? " set" : " cleared")};
        } else {
            o = {false, "Unknown action " + action};
        }
        aout << "TERRITORY: " << all()[i].name << " " << action << " -> " << (o.ok ? "" : "refused: ") << o.message
             << " (now " << stateName(sys.run(i).state) << ")" << std::endl;
    }
    if (o.battle > 0) {
        // The arena, a Silo Seven stage sized to the garrison; the roster from the
        // free troops (a takeover) or the garrison there (a defence).
        const Run& r = player_->territory().run(i);
        float strength = o.battle == 2 ? r.broker.effective(c) : (float) all()[i].baseGarrison;
        int stage = std::clamp(1 + (int) (strength / 45.0f), 1, 9);
        Force from = o.battle == 2 ? r.player : player_->territory().playerFree(c);
        int room = std::max(0, c.rosterCap - 1 + player_->rosterBonus());   // the Training Yard adds to it
        int m = std::min(from.mages, std::max(from.mages > 0 ? 1 : 0, room / 3)), s = std::min(from.soldiers, room - m);   // up to a third mages
        requestTerritoryBattle(i, o.battle == 2, 0, stage, 0.0f, s, m);
    }
    if (o.ok) requestAutosave();
    return std::string(o.ok ? "1|" : "0|") + o.message;
}

std::string Renderer::onTerritoryBattle(int t, bool won, bool defend) {
    using namespace Territory;
    if (!player_ || t < 0 || t >= count()) return "BATTLE OVER|";
    const GameConfig& c = authority().config();
    std::string name = all()[t].name;
    int gold = 0;
    if (leadBattle_) {
        leadBattle_ = false;
        std::string out;
        {
            std::lock_guard<std::mutex> lock(territoryMutex_);
            auto& sys = player_->territory();
            float mine = sys.playerFree(c).effective(c);
            auto va = player_->villain().strikeResult(won, authority().nowSeconds(), sys, c, mine);
            std::vector<std::string> fresh;
            for (const auto& ti : va.titles) if (!Titles::has(ti)) fresh.push_back(ti);
            applyVillainAsk(va, story_, [this](const std::string& s) { territoryNewsLocked(s); });
            va.titles = fresh;   // the card names only titles earned just now
            BattleResult br;
            br.battleId = (int) localAuthority().auditCount() + 1;
            br.territoryId = all()[t].id; br.won = won;
            br.rosterSize = dungeon_.roster;
            authority().recordBattleResult(br);
            sys.casualties(t, alliesDown(false), alliesDown(true), false, c);
            if (won) gold = (int) ((100 + all()[t].baseGarrison * 2) * c.rewardPerFighter * dungeon_.roster);
            if (won) player_->fates().await(all()[t].id, all()[t].subLieutenant, t);
            for (const auto& ti : va.titles) out += std::string("\nTitle: ") + Titles::name(ti);
        }
        if (gold > 0) player_->addGold(gold, "territory battle");
        requestAutosave();
        if (won) return "TAKEN|" + name + " fell to your strike." + out + "\n+" + std::to_string(gold) + " gold";
        return "DEFEATED|" + name + " was held more strongly than the lead said. Men were lost.";
    }
    {
        std::lock_guard<std::mutex> lock(territoryMutex_);
        auto& sys = player_->territory();
        float before = sys.playerWorld(c).effective(c);
        float enemy = sys.run(t).broker.effective(c);
        sys.casualties(t, alliesDown(false), alliesDown(true), defend, c);   // the allies who fell
        sys.battleResult(t, won, defend, authority().nowSeconds(), c);
        if (won) sys.editRun(t).shoreUntil += (long long) (player_->lab().shoreUpBonusHours() * 3600.0f);   // Safe Houses
        BattleResult br;
        br.battleId = (int) localAuthority().auditCount() + 1;
        br.territoryId = all()[t].id; br.won = won; br.rosterSize = dungeon_.roster;
        br.playerStrengthLost = before - sys.playerWorld(c).effective(c);
        br.enemyStrengthLost = won ? enemy : 0;
        authority().recordBattleResult(br);
        if (won) gold = (int) ((100 + all()[t].baseGarrison * 2) * c.rewardPerFighter * br.rosterSize);
        if (won && !defend) player_->fates().await(all()[t].id, all()[t].subLieutenant, t);   // kill, trial or collar
        territoryNews_.push_back(name + (won ? (defend ? " held" : " taken") : (defend ? ": the defence failed" : ": the attack failed")));
        while (territoryNews_.size() > 6) territoryNews_.pop_front();
    }
    if (gold > 0) player_->addGold(gold, "territory battle");
    requestAutosave();
    std::string state = Territory::stateName(player_->territory().run(t).state);
    aout << "TERRITORY: battle for " << name << (won ? " won" : " lost") << ", now " << state << std::endl;
    if (won) return std::string(defend ? "HELD" : "TAKEN") + "|" + name + (defend ? " holds against the Broker." : " is yours. Shore it up before he answers.") +
                    "\n+" + std::to_string(gold) + " gold";
    return std::string("DEFEATED|") + name + ": you lost a share of the men pledged there." +
           (state == std::string("ENEMY") ? " The Broker holds it again." : "");
}

// --- Kill, trial or collar (FateSystem.h, docs/TERRITORY_BRIEF.md section 7) ---

void Renderer::onBossDefeated(const std::string& id, const std::string& name) {
    if (!player_) return;
    std::lock_guard<std::mutex> lock(territoryMutex_);
    // A raid's boss is a main boss, a dungeon's a medium one (the Collar Room holds so many of each: FateSystem.h).
    const Encounter* e = StoryData::encounter(story_.zone(), id);
    player_->fates().await("boss_" + id, name, -1, e && e->kind == EncounterKind::RAID);
}

std::string Renderer::pendingFate() {
    if (!player_) return "";
    std::lock_guard<std::mutex> lock(territoryMutex_);
    const auto& book = player_->fates();
    if (!book.pending.active) return "";
    std::string opts;
    for (auto ch : book.options(player_->knowsOrder(Order::TEMPLAR), player_->knowsOrder(Order::WARDEN), player_->knowsOrder(Order::SENTINEL)))
        opts += (opts.empty() ? "" : ",") + std::string(Fate::choiceName(ch));
    const GameConfig& c = authority().config();
    bool sentinel = player_->knowsOrder(Order::SENTINEL);
    return book.pending.name + "|" + opts + "|" + std::to_string(Fate::Book::trialGold(c, sentinel)) + "|" +
           std::to_string((int) Fate::Book::trialHours(c, sentinel));
}

std::string Renderer::chooseFate(const std::string& choice) {
    using namespace Territory;
    if (!player_) return "0|No character";
    // A full Collar Room (Cameron's limits, docs/COLLARS.md): "room?" asks whether collaring the one awaiting
    // judgement needs a place made, and who could make it ("full|name,name" or "ok|"); "free:<name>" and
    // "kill:<name>" let one of those generals go. The PC and the phone ask the same way.
    if (choice == "room?" || choice.rfind("free:", 0) == 0 || choice.rfind("kill:", 0) == 0) {
        std::lock_guard<std::mutex> lock(territoryMutex_);
        auto& book = player_->fates();
        const int hall = player_->getTown().founded() ? player_->getTown().level(BuildingType::HALL) : 0;
        if (choice == "room?") {
            if (!book.pending.active || !book.pendingIsBoss() || book.roomFor(book.pending.main, hall)) return "ok|";
            std::string names;
            for (const auto& g : book.generals)
                if ((g[0] == 'M') == book.pending.main) names += (names.empty() ? "" : ",") + g.substr(2);
            return "full|" + names;
        }
        std::string msg = book.letGo(choice.substr(5), choice[0] == 'k');
        return msg.empty() ? "0|No such general" : "1|" + msg;
    }
    Fate::Choice ch;
    if (!Fate::parse(choice, ch)) return "0|Unknown choice";
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    std::string message, flag;
    {
        std::lock_guard<std::mutex> lock(territoryMutex_);
        auto& book = player_->fates();
        bool sentinel = player_->knowsOrder(Order::SENTINEL);
        if (ch == Fate::Choice::TRIAL && player_->getGold() < Fate::Book::trialGold(c, sentinel))
            return "0|A trial needs " + std::to_string(Fate::Book::trialGold(c, sentinel)) + " gold";
        int t = book.pending.territory;
        const int hall = player_->getTown().founded() ? player_->getTown().level(BuildingType::HALL) : 0;
        auto o = book.choose(ch, now, c, player_->getOrder(), player_->knowsOrder(Order::TEMPLAR), player_->knowsOrder(Order::WARDEN), sentinel, hall);
        if (!o.ok) return "0|" + o.message;
        if (o.goldCost > 0) player_->spendGold(o.goldCost, "trial");
        auto& sys = player_->territory();
        if (o.collarSoldiers > 0) sys.hire(o.collarSoldiers, 0);   // the collared work for you
        if (o.fortify > 0 && t >= 0) sys.editRun(t).fortify += o.fortify;
        if (o.exposeRegion && t >= 0)
            for (int i = 0; i < count(); ++i)
                if (all()[i].regionId == all()[t].regionId) sys.editRun(i).broker.soldiers = (int) (sys.run(i).broker.soldiers * 0.9f);
        flag = o.flag;
        message = o.message;
        territoryNewsLocked(message);
        aout << "FATE: " << choice << " -> " << message << " (feared " << book.feared << ", just " << book.just << ", like " << book.likeHim
             << ", collars " << book.collarCount << ")" << std::endl;
    }
    if (!flag.empty()) story_.setFlag(flag);
    // The verdict on the reputation ledger (Mercy, Iron, collars) and the Free Cities' three [placeholder amounts]:
    // a trial is the Watch's law and good for trade; a collar pleases the Underground and not the Watch; a kill
    // is a little vigilante for the Watch; exposing them is the Guild's kind of justice and bad for fences.
    {
        using V = Standing::Ledger::Verdict;
        if (ch == Fate::Choice::KILL) { story_.bossVerdict(V::Kill); story_.factionShift("fc_watch", -2); }
        else if (ch == Fate::Choice::TRIAL) { story_.bossVerdict(V::Trial); story_.factionShift("fc_watch", 10); story_.factionShift("fc_guild", 5); }
        else if (ch == Fate::Choice::COLLAR) { story_.bossVerdict(V::Collar); story_.factionShift("fc_underground", 5); story_.factionShift("fc_watch", -5); }
        else if (ch == Fate::Choice::EXPOSE) { story_.factionShift("fc_guild", 5); story_.factionShift("fc_underground", -10); }
        else if (ch == Fate::Choice::RELEASE) story_.factionShift("fc_underground", 3);
    }
    requestAutosave();
    return "1|" + message;
}

// --- Research (ResearchSystem.h, docs/TERRITORY_BRIEF.md section 8) ---

std::vector<std::string> Renderer::getResearchRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    bool slot3;
    { std::lock_guard<std::mutex> g(accountMutex()); slot3 = account().slot3Unlocked; }
    std::lock_guard<std::mutex> lock(territoryMutex_);
    territoryTickLocked();
    auto& lab = player_->lab();
    int hall = player_->getTown().founded() ? player_->getTown().level(BuildingType::RESEARCH_HALL) : 0;
    int open = Research::Lab::open(hall, slot3, c);
    rows.push_back("S|" + std::to_string(open) + "|" + std::to_string(Research::kMaxSlots) + "|" + std::to_string(hall) + "|" +
                   std::to_string(c.researchSlot2BuildingLevel) + "|" + (slot3 ? "1" : "0") + "|" + std::to_string(c.researchDailyWage) + "|" +
                   std::to_string(player_->getGold()));
    for (int i = 0; i < Research::kMaxSlots; ++i) {
        const auto& s = lab.slots[i];
        const Research::Node* n = Research::find(s.node);
        rows.push_back("R|" + std::to_string(i) + "|" + s.node + "|" + (n ? n->name : "") + "|" + std::to_string(lab.progress(s)) + "|" +
                       (s.paused(now) ? "1" : "0") + "|" + std::to_string(std::max(0LL, s.paidThrough - now)));
    }
    for (const auto& n : Research::nodes()) {
        const char* state = lab.done.count(n.id) ? "done" : lab.researching(n.id) ? "busy" : lab.available(n) ? "open" : "locked";
        const Research::Node* need = *n.needs ? Research::find(n.needs) : nullptr;
        rows.push_back(std::string("N|") + n.id + "|" + std::to_string((int) n.tree) + "|" + n.name + "|" + n.about + "|" +
                       std::to_string(n.gold) + "|" + std::to_string((int) n.hours) + "|" + state + "|" + (need ? need->name : ""));
    }
    return rows;
}

std::string Renderer::researchAction(const std::string& action, const std::string& id, int slot) {
    if (!player_) return "0|No character";
    const GameConfig& c = authority().config();
    long long now = authority().nowSeconds();
    if (action == "slot3") {   // debug: the permanent third slot (sold later)
        std::lock_guard<std::mutex> g(accountMutex());
        account().slot3Unlocked = !account().slot3Unlocked;
        return std::string("1|Debug: third research slot ") + (account().slot3Unlocked ? "unlocked" : "locked");
    }
    bool slot3;
    { std::lock_guard<std::mutex> g(accountMutex()); slot3 = account().slot3Unlocked; }
    Research::Outcome o;
    {
        std::lock_guard<std::mutex> lock(territoryMutex_);
        auto& lab = player_->lab();
        int hall = player_->getTown().founded() ? player_->getTown().level(BuildingType::RESEARCH_HALL) : 0;
        if (action == "start") {
            const Research::Node* n = Research::find(id);
            int cost = n ? n->gold + c.researchDailyWage : 0;
            if (n && player_->getGold() < cost) return "0|Need " + std::to_string(cost) + " gold (the study and a day's wage)";
            o = lab.start(id, now, Research::Lab::open(hall, slot3, c), c);
            if (o.ok) player_->spendGold(o.gold, "research");
        } else if (action == "pay") {
            if (player_->getGold() < c.researchDailyWage) return "0|Need " + std::to_string(c.researchDailyWage) + " gold";
            o = lab.pay(slot, now, c);
            if (o.ok) player_->spendGold(o.gold, "research wage");
        } else {
            return "0|Unknown action";
        }
        aout << "RESEARCH: " << action << " " << id << slot << " -> " << o.message << std::endl;
    }
    if (o.ok) requestAutosave();
    return std::string(o.ok ? "1|" : "0|") + o.message;
}

// The prologue's standing wheat: the Petersens' paddock east of the boundary fence,
// less the ewes' grazing by the fence, the farmstead's yard and the swath the header
// has cut behind it (docs/PROLOGUE_LAYOUT.md section 2).
void Renderer::buildWheat(int zone) {
    if (!wheatReady_) return;
    wheat_.clear();
    if (zone != StoryData::kSiloLine) return;
    auto grows = [](float x, float z) {
        if (x < 23.0f || z < 15.0f || x > 55.5f || z > 53.5f) return false;
        if (x < 34.0f && z < 33.0f) return false;                       // the ewes' grazing
        if (x > 36.0f && z > 35.0f) return false;                       // the farmstead
        float dx = x - 40.0f, dz = z - 32.0f;                           // the header and its cut swath (east-north-east)
        float along = dx * 0.78f - dz * 0.62f, across = dx * 0.62f + dz * 0.78f;
        if (along > -3.0f && fabsf(across) < 3.6f) return false;
        if (fabsf(x - 42.2f) < 1.2f && fabsf(z - 31.0f) < 1.2f) return false;   // the toolbox
        return true;
    };
    wheat_.build(22.0f, 56.0f, 14.0f, 54.0f, grows, [](float x, float z) { return Terrain::height(x, z); });
}

void Renderer::drawLamps(const float* viewProj, float timeSeconds) {
    const auto& lamps = Terrain::world().lamps;
    if (lamps.empty()) return;
    if (!lampPool_) {
        // A soft disc: a radial falloff baked into a texture (bright core, long soft edge).
        const int N = 128;
        std::vector<uint8_t> px(N * N * 4);
        for (int y = 0; y < N; y++)
            for (int x = 0; x < N; x++) {
                float dx = (x + 0.5f) / N * 2.0f - 1.0f, dy = (y + 0.5f) / N * 2.0f - 1.0f;
                float r = sqrtf(dx * dx + dy * dy), a = std::clamp(1.0f - r, 0.0f, 1.0f);
                a = a * a * (3.0f - 2.0f * a);
                uint8_t* p = &px[(y * N + x) * 4];
                p[0] = p[1] = p[2] = 255; p[3] = (uint8_t) (a * 255.0f);
            }
        auto tex = TextureAsset::createFromPixels(px, N, N, false);
        std::vector<Vertex> v = {{Vector3{-1, 0, -1}, Vector2{0, 0}, Vector3{0, 1, 0}}, {Vector3{1, 0, -1}, Vector2{1, 0}, Vector3{0, 1, 0}},
                                 {Vector3{1, 0, 1}, Vector2{1, 1}, Vector3{0, 1, 0}}, {Vector3{-1, 0, 1}, Vector2{0, 1}, Vector3{0, 1, 0}}};
        std::vector<Index> idx = {0, 2, 1, 0, 3, 2};
        lampPool_ = std::make_unique<Model>(std::move(v), std::move(idx), tex);
    }
    if (!effectSphere_) {
        auto white = TextureAsset::createSolidColor(255, 255, 255);
        effectRing_ = std::make_unique<Model>(buildRingModel(0.82f, 48, white));
        effectColumn_ = std::make_unique<Model>(buildColumnModel(24, white));
        effectSphere_ = std::make_unique<Model>(buildSphereModel(8, 16, white));
    }
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    shader_->activate();
    shader_->setEmissive(1.0f);
    float model[16], mvp[16];
    for (const auto& l : lamps) {
        float dx = l.x - cameraFocus_.x, dz = l.z - cameraFocus_.z;
        if (dx * dx + dz * dz > 60.0f * 60.0f) continue;
        float gy = groundHeight(l.x, l.z);
        if (l.pool && false) {   // (painted into the ground instead: Terrain's lamp pools)
            // The pool on the ground: wide and faint, a brighter core under the lamp.
            float r = l.radius * 0.62f;
            Utility::buildModelMatrix(model, {l.x, gy + 0.06f, l.z}, {0, 0, 0}, {r, 1.0f, r});
            Utility::multiplyMatrices(mvp, viewProj, model);
            shader_->setProjectionMatrix(mvp);
            shader_->setTintColor(l.r, l.g, l.b, 0.22f);
            shader_->drawModel(*lampPool_);
            Utility::buildModelMatrix(model, {l.x, gy + 0.07f, l.z}, {0, 0, 0}, {r * 0.45f, 1.0f, r * 0.45f});
            Utility::multiplyMatrices(mvp, viewProj, model);
            shader_->setProjectionMatrix(mvp);
            shader_->setTintColor(l.r, l.g, l.b, 0.18f);
            shader_->drawModel(*lampPool_);
        }
        // The lamp itself: a small hot glow (moths would dance here).
        float flick = 0.92f + 0.08f * sinf(timeSeconds * 23.0f + l.x);
        float s = l.pool ? 0.32f : 0.22f;
        Utility::buildModelMatrix(model, {l.x, gy + l.y, l.z}, {0, 0, 0}, {s, s, s});
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->setProjectionMatrix(mvp);
        shader_->setTintColor(l.r, l.g, l.b, 0.9f * flick);
        shader_->drawModel(*effectSphere_);
        if (dx * dx + dz * dz > 25.0f * 25.0f) continue;   // the halo only up close
        Utility::buildModelMatrix(model, {l.x, gy + l.y, l.z}, {0, 0, 0}, {s * 3.0f, s * 3.0f, s * 3.0f});
        Utility::multiplyMatrices(mvp, viewProj, model);
        shader_->setProjectionMatrix(mvp);
        shader_->setTintColor(l.r, l.g, l.b, 0.12f * flick);
        shader_->drawModel(*effectSphere_);
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
}

// --- World objects (Interactables.h) ---------------------------------------------------

long Renderer::today() const { return Interactables::dayNumber((long long) time(nullptr)); }

bool Renderer::cauldronNear() const {
    if (!player_ || !storyBoundTo_ || inHall_ || story_.zone() != StoryData::kSiloLine) return false;
    float dx = playerPos_.x - kCauldronX, dz = playerPos_.z - kCauldronZ;
    return dx * dx + dz * dz < 2.6f * 2.6f;
}

std::vector<std::string> Renderer::cauldronRows() {
    std::vector<std::string> rows;
    if (!player_) return rows;
    int used = 0;
    for (int t = 1; t <= 3; t++) if (story_.hasFlag("cauldron_try_" + std::to_string(t))) used = t;
    rows.push_back("@" + std::to_string(3 - used) + "|" + (story_.hasFlag("cauldron_done") ? "1" : "0") + "|" + (story_.hasFlag("gran_recipe") ? "1" : "0"));
    for (int k = kSteppeHerbKinds; k < (int) HerbKind::COUNT; k++) {
        std::string nm = herbName((HerbKind) k); nm[0] = (char) toupper(nm[0]);
        rows.push_back(std::to_string(k) + "|" + nm + "|" + std::to_string(player_->herbCount(k)));
    }
    return rows;
}

// "5,6,7": the herbs put in. Gran's cure [placeholder recipe] is kawakawa, manuka and horopito; yarrow or thyme spoils it.
std::string Renderer::cauldronBrew(const std::string& kinds) {
    if (!player_) return "No character.";
    if (story_.hasFlag("cauldron_done")) return "The cure's brewed. The old pot has nothing more to give.";
    int used = 0;
    for (int t = 1; t <= 3; t++) if (story_.hasFlag("cauldron_try_" + std::to_string(t))) used = t;
    if (used >= 3) return "The old pot's cracked through. Whatever Gran knew, it's gone with it.";
    std::set<int> in;
    std::string p;
    for (char c : kinds + ",") { if (c == ',') { if (!p.empty()) in.insert(atoi(p.c_str())); p.clear(); } else p += c; }
    if (in.size() != 3) return "Gran's pot takes three herbs, no more, no fewer.";
    for (int k : in) {
        if (k < kSteppeHerbKinds || k >= (int) HerbKind::COUNT) return "That doesn't belong in this pot.";
        if (player_->herbCount(k) < 1) return std::string("You've no ") + herbName((HerbKind) k) + " left.";
    }
    for (int k : in) player_->addHerb(k, -1);
    playSfx(SFX_SPELL);
    const std::set<int> cure = {(int) HerbKind::KAWAKAWA, (int) HerbKind::MANUKA, (int) HerbKind::HOROPITO};
    if (in == cure) {
        story_.setFlag("cauldron_done");
        player_->earnTitle("first_brew");
        player_->wearTitleId("first_brew");
        player_->addOverallExperience(120.0f, "cauldron");
        requestAutosave();
        aout << "CAULDRON: Gran's cure brewed" << std::endl;
        return "It comes up clear and green, and smells like Gran's kitchen. You've earned a title: Hedge Brewer (+5% XP). "
               "It's worn now; change it on the Character screen.";
    }
    story_.setFlag("cauldron_try_" + std::to_string(used + 1));
    requestAutosave();
    int left = 2 - used;
    bool spoiled = in.count((int) HerbKind::YARROW) || in.count((int) HerbKind::THYME);
    aout << "CAULDRON: wrong (" << kinds << "), " << left << " tries left" << std::endl;
    std::string why = spoiled ? "It curdles and stinks: something in there fights the rest." : "It boils grey and thin. Not that.";
    return why + (left > 0 ? " The pot will stand " + std::to_string(left) + (left == 1 ? " more try." : " more tries.")
                           : " The old pot cracks clean through.");
}

bool Renderer::objectNeedsMet(const Interactables::Object& o) const {
    if (o.needs.empty()) return true;
    std::string f;
    for (char c : o.needs + ",") { if (c == ',') { if (!f.empty() && !story_.hasFlag(f)) return false; f.clear(); } else f += c; }
    return true;
}

// The secrets' rewards past gold and stones (claude/gathering-brewing.md): the Wanderer's pieces (and the secret quest
// line they start), a better stone, tonics; and each set of notes, read through, says what it adds up to.
std::string Renderer::secretReward(const Interactables::Object& o) {
    std::string out;
    auto pieceFound = [&](const char* piece) {
        if (auto it = LegendaryItems::wanderer(piece, player_->getLevel())) {
            player_->addItemToInventory(it);
            out += "\n\n(" + it->getName() + ", legendary)";
        }
        if (story_.startQuest("secret_wanderer")) out += "\n\nA new road opens in your journal: The Wanderer's Road.";
        story_.onGather(kWandererQuestKind, 1);
    };
    if (o.id == "secret_chest_silo") pieceFound("Boots");
    else if (o.id == "esc_cache") {
        pieceFound("Cloak");
        player_->addTonic(0, 1); player_->addTonic(1, 1);
        out += "\n\n(a Bark tonic and a Quickfoot tonic, wrapped in grass)";
    }
    else if (o.id == "secret_chest_steppe") { player_->grantManaStone(ManaStoneRank::RARE, 1); out += "\n\n(and a rare mana stone)"; }
    auto allRead = [&](std::initializer_list<const char*> ids) { for (const char* id : ids) if (!story_.hasFlag(std::string("obj:") + id) && o.id != id) return false; return true; };
    if (o.id.rfind("gran_note", 0) == 0 && allRead({"gran_note_1", "gran_note_2", "gran_note_3"}) && !story_.hasFlag("gran_recipe")) {
        story_.setFlag("gran_recipe");
        out += "\n\nThree pages: the whole cure. Kawakawa, manuka, horopito, boiled at the old camp in the western trees.";
    }
    if (o.id.rfind("esc_note", 0) == 0 && allRead({"esc_note_1", "esc_note_2", "esc_note_3"}) && !story_.hasFlag("esc_notes")) {
        story_.setFlag("esc_notes");
        out += "\n\nThree scraps. The far south-east corner of the steppe, under a flat stone.";
    }
    return out;
}

bool Renderer::objectUsed(const Interactables::Object& o) const {
    if (o.respawn == Interactables::Respawn::ALWAYS) return false;
    return story_.hasFlag(Interactables::stateFlag(o, today()));
}

// Runs a world object (the action button, through the dialogue panel): what it gives,
// its sound, its state flag. Returns the panel's lines {title, text, "Close"}, or a
// notice and "@close" for the quick ones (the gate).
std::vector<std::string> Renderer::useObject(int index) {
    const auto& objs = Interactables::forZone(storyBoundTo_ ? story_.zone() : -1);
    if (!player_ || index < 0 || index >= (int) objs.size()) return {"@close"};
    const auto& o = objs[index];
    using R = Interactables::Respawn;
    const std::string flag = Interactables::stateFlag(o, today());
    auto sfxFor = [&]() {
        if (o.id.find("gate") != std::string::npos) return (int) SFX_GATE;
        if (o.id.find("door") != std::string::npos) return (int) SFX_DOOR;
        switch (o.kind) {
            case Interact::Kind::OPEN: return (int) SFX_CHEST;
            case Interact::Kind::SEARCH: return (int) SFX_HARVEST;
            case Interact::Kind::READ: return (int) SFX_BLIP;
            default: return (int) SFX_PICKUP;
        }
    };
    if (o.respawn == R::TOGGLE) {
        bool open = story_.hasFlag(flag);
        if (open) story_.clearFlag(flag); else story_.setFlag(flag);
        playSfxAt(sfxFor(), {o.x, 0.0f, o.z});
        gateTimer_ = 0.0f;   // the piece swaps now
        flashNotice(open ? "You shut the " + o.name + "." : "You open the " + o.name + ".");
        aout << "OBJECT: " << o.id << (open ? " shut" : " opened") << std::endl;
        return {"@close"};
    }
    if (objectUsed(o)) return {o.name, o.usedText.empty() ? "Nothing more here." : o.usedText, "Close"};
    // A lock (Lock picking): open to the skill's tier, a try one past it (a failure jams it till tomorrow).
    const int lock = Interactables::lockOf(o);
    const auto& pk = player_->perks();
    if (lock > 0) {
        const std::string jam = flag + ":jam";
        int tier = pk.lockTier();
        static const char* kRanks[] = {"Novice", "Apprentice", "Journeyman", "Master", "Grand Master", "Legendary"};
        if (story_.hasFlag(jam)) return {o.name, "The lock's jammed. It'll take fresh eyes tomorrow.", "Close"};
        if (lock > tier + 1)
            return {o.name, std::string("A ") + Interactables::lockName(lock) + " lock. It needs a " + kRanks[std::min(5, lock - 1)] + " Locksmith.", "Close"};
        if (lock == tier + 1 && rand() % 100 >= Interactables::kLockTryChance) {
            story_.setFlag(jam);
            player_->practise(UtilityPerks::LOCKPICKING, 4.0f * (float) lock);
            playSfx(SFX_BLIP);
            requestAutosave();
            return {o.name, std::string("The ") + Interactables::lockName(lock) + " lock fights you, and the pick jams it. Tomorrow, maybe.", "Close"};
        }
        player_->practise(UtilityPerks::LOCKPICKING, 10.0f * (float) lock);
    }
    playSfxAt(sfxFor(), {o.x, 0.0f, o.z});
    std::string line = o.text;
    if (lock > 0) line = std::string("You pick the ") + Interactables::lockName(lock) + " lock. " + line;
    if (o.gold || o.stones || o.components) {
        DropResult d{};
        d.gold = o.gold + (o.respawn == R::DAILY ? rand() % (o.gold + 1) : 0);
        d.stoneRank = ManaStoneRank::COMMON;
        d.stoneCount = o.stones;
        d.componentCount = o.components;
        if (lock > 0) {   // Deep Pockets, Light Fingers, Cracksman
            d.gold = (int) (d.gold * pk.chestMult() + 0.5f);
            if (pk.has(UtilityPerks::LCK_LIGHT_FINGERS)) d.stoneCount += 1;
            if (pk.has(UtilityPerks::LCK_CRACKSMAN)) d.componentCount *= 2;
        }
        player_->addLoot(d);
        std::string got = d.gold ? "+" + std::to_string(d.gold) + " gold" : "";
        if (d.stoneCount) got += (got.empty() ? "" : ", ") + std::string("a mana stone");
        if (d.componentCount) got += (got.empty() ? "" : ", ") + std::to_string(d.componentCount) + " components";
        if (!got.empty()) line += "\n\n(" + got + ")";
        playSfx(SFX_PICKUP);
    }
    if (o.xp) player_->addOverallExperience((float) o.xp, "object");
    if (Interactables::isSecret(o.id)) line += secretReward(o);
    if (!o.lore.empty() && !story_.hasFlag("lore:" + o.id)) {
        story_.setFlag("lore:" + o.id);
        line += "\n\nAdded to Mary's ledger: " + o.lore + ".";
    }
    if (o.respawn != R::ALWAYS) story_.setFlag(flag);
    gateTimer_ = 0.0f;
    requestAutosave();
    aout << "OBJECT: " << o.id << " used (" << flag << ")" << std::endl;
    return {o.name, line, "Close"};
}

// --- One button (Interact.h) -----------------------------------------------------

// A fight is on or about to be: any living enemy within kHostileRange, or the
// engaged one has noticed you and is coming (within twice that).
bool Renderer::hostileClose() const {
    auto near = [&](const Vector3& p, float r) {
        float dx = p.x - playerPos_.x, dz = p.z - playerPos_.z;
        return dx * dx + dz * dz < r * r;
    };
    if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_ && !currentMonster_->isDead()) {
        if (near(enemyPos_, Interact::kHostileRange)) return true;
        if (enemyBrain_.ai != EnemyAI::Idle && near(enemyPos_, 2.0f * Interact::kHostileRange)) return true;
    }
    for (const auto& s : squadMonsters_)
        if (s.monster && !s.falling() && !s.monster->isDead() && near(s.pos, Interact::kHostileRange)) return true;
    return false;
}

void Renderer::updateInteract(float deltaTime) {
    interactCands_.clear();
    // Who is close enough to keep a conversation going (CampDialogue's poll).
    {
        const float keep = Camp::kTalkRange + 0.6f;
        auto inReach = [&](float x, float z) { float dx = x - playerPos_.x, dz = z - playerPos_.z; return dx * dx + dz * dz < keep * keep; };
        for (int i = 0; i < Camp::kNpcCount && i < kNpcRangeSlots; i++)
            npcRange_[i].store(campNpcShown(Camp::kNpcs[i]) && inReach(Camp::x() + Camp::kNpcs[i].x, Camp::z() + Camp::kNpcs[i].z));
        {
            const auto& objs = Interactables::forZone(storyBoundTo_ ? story_.zone() : -1);
            for (int i = 0; kObjectBase + i < kNpcRangeSlots; i++)
                npcRange_[kObjectBase + i].store(i < (int) objs.size() && inReach(objs[i].x, objs[i].z));
        }
        for (int k = 0; StoryDirector::kNpcBase + k < kNpcRangeSlots && StoryDirector::kNpcBase + k < kObjectBase; k++) {
            bool in = false;
            if (k < (int) storyNpcs_.size() && story_.npcPresent(k)) { Vector3 at = storyNpcPos(k); in = inReach(at.x, at.z); }
            npcRange_[StoryDirector::kNpcBase + k].store(in);
        }
    }
    bool blocked = !player_ || playerDying_ || story_.sceneWaiting() || mining_ >= 0 || cineBars_.load() > 0.5f;
    bool hostile = !blocked && hostileClose();
    if (!blocked && !hostile) {
        using Interact::Candidate;
        using Interact::Kind;
        using Interact::Source;
        // People (the same numbering as campNearbyNpc: camp first, then the story's).
        for (int i = 0; i < Camp::kNpcCount && !inHall_; i++) {
            const auto& n = Camp::kNpcs[i];
            if (!campNpcShown(n)) continue;
            interactCands_.push_back({Kind::TALK, Source::NPC, i, Camp::x() + n.x, Camp::z() + n.z, Camp::kTalkRange, false, n.name});
        }
        for (int k = 0; k < (int) storyNpcs_.size() && !inHall_; k++) {
            if (!story_.npcPresent(k)) continue;
            Vector3 at = storyNpcPos(k);
            interactCands_.push_back({Kind::TALK, Source::NPC, StoryDirector::kNpcBase + k, at.x, at.z, Camp::kTalkRange, false, story_.npcName(k), story_.marker(k) != 0});
        }
        // Ore veins with ore left in them, when mining would start (Simulation::updateMining
        // says so through nearVein_: not in a story fight, nothing coming at you).
        const auto& vs = StoryData::veins(veinsZone_);
        for (int i = 0; i < (int) vs.size() && i < (int) veins_.size(); i++)
            if (veins_[i].hits > 0 && nearVein_.load() >= 0) interactCands_.push_back({Kind::MINE, Source::VEIN, i, vs[i].x, vs[i].z, 2.6f, false, "Ore vein"});
        // Gran's cauldron, at the old swaggers' camp (the prologue's secret).
        if (cauldronNear() && !story_.hasFlag("cauldron_done"))
            interactCands_.push_back({Kind::USE, Source::CAULDRON, 0, kCauldronX, kCauldronZ, 2.6f, false, "Old cauldron"});
        // The Den's brewing pot, by the fire (claude/gathering-brewing.md).
        if (brewPotNear()) {
            const auto& hub = Terrain::world().hub;
            interactCands_.push_back({Kind::USE, Source::BREW, 0, hub.x + 1.6f, hub.z, 3.0f, false, "Brewing pot"});
        }
        // A herb patch that's ready, when gathering would work (Simulation::updateHerbs through nearHerb_).
        {
            const auto& hs = StoryData::herbs(herbsZone_);
            int nh = nearHerb_.load();
            if (nh >= 0 && nh < (int) hs.size() && nh < (int) herbs_.size() && herbs_[nh].ready) {
                std::string nm = herbName(hs[nh].kind);
                nm[0] = (char) toupper(nm[0]);
                interactCands_.push_back({Kind::HARVEST, Source::HERB, nh, hs[nh].x, hs[nh].z, 2.2f, false, nm});
            }
        }
        // Things to use: chests, sacks, doors, the gate, notices (Interactables.h).
        if (storyBoundTo_ && !inHall_) {
            const auto& objs = Interactables::forZone(story_.zone());
            for (int i = 0; i < (int) objs.size(); i++) {
                const auto& o = objs[i];
                if (objectUsed(o) && o.usedText.empty() && o.respawn != Interactables::Respawn::TOGGLE) continue;
                if (!objectNeedsMet(o)) continue;   // a secret's cache waits on its notes
                interactCands_.push_back({o.kind, Source::OBJECT, i, o.x, o.z, o.reach, false, o.name});
            }
        }
        // Ash piles: what a soulless creature carried (DIALOGUE_AND_STANDING §11).
        // (Only once the fight is over, however far off the last of them is.)
        if (!battle_.load()) {
            std::lock_guard<std::mutex> lock(lootMutex_);
            for (const auto& p : ashPiles_)
                if (p.burst && p.hall == inHall_) interactCands_.push_back({Kind::LOOT, Source::PILE, p.serial, p.pos.x, p.pos.z, 2.0f, false, p.ash ? "Ash" : "Pouch"});
        }
        // The settlement plot you stand on (an area: only when nothing nearer is in reach).
        int plot = nearbyTownPlot();
        if (plot >= 0) interactCands_.push_back({Kind::BUILD, Source::PLOT, plot, playerPos_.x, playerPos_.z, 1.0f, true, nearbyTownPlotLabel()});
    }
    Interact::Target t = interactCands_.empty() ? Interact::Target{}
        : Interact::pick(interactCands_, playerPos_.x, playerPos_.z, playerYawDeg_, interactTarget_);
    interactHighlight_ = t.kind == Interact::Kind::NONE ? 0.0f
        : t == interactTarget_ ? std::min(1.0f, interactHighlight_ + deltaTime * 4.0f) : 0.0f;
    interactTarget_ = t;
    std::lock_guard<std::mutex> lock(interactMutex_);
    interactShown_ = t;
}

std::string Renderer::interactTarget() const {
    std::lock_guard<std::mutex> lock(interactMutex_);
    return std::to_string((int) interactShown_.kind) + "|" + std::to_string((int) interactShown_.source) + "|" +
           std::to_string(interactShown_.id) + "|" + interactShown_.name;
}

// The target: a soft pale-gold ring on the ground round it, breathing, and a
// small glowing mote above (an NPC's head height, a chest's lid) so it's clear
// what the tap will reach. Town plots are areas you stand in: no ring.
void Renderer::drawInteractHighlight(const float* viewProj, float timeSeconds) {
    const Interact::Target& t = interactTarget_;
    if (t.kind == Interact::Kind::NONE || t.source == Interact::Source::PLOT || interactHighlight_ <= 0.01f) return;
    if (!effectRing_) {
        auto white = TextureAsset::createSolidColor(255, 255, 255);
        effectRing_ = std::make_unique<Model>(buildRingModel(0.82f, 48, white));
        effectColumn_ = std::make_unique<Model>(buildColumnModel(24, white));
        effectSphere_ = std::make_unique<Model>(buildSphereModel(8, 16, white));
    }
    float a = interactHighlight_;
    float pulse = 1.0f + 0.05f * sinf(timeSeconds * 3.0f);
    float r = (t.source == Interact::Source::NPC ? 0.55f : 0.75f) * pulse;
    float gy = groundHeight(t.x, t.z);
    float model[16], mvp[16];
    glDepthMask(GL_FALSE);
    shader_->activate();
    Utility::buildModelMatrix(model, {t.x, gy + 0.04f, t.z}, {0, 0, 0}, {r, 1.0f, r});
    Utility::multiplyMatrices(mvp, viewProj, model);
    shader_->setProjectionMatrix(mvp);
    shader_->setTintColor(0.95f, 0.9f, 0.7f, 0.45f * a);
    shader_->setEmissive(1.0f);
    shader_->drawModel(*effectRing_);
    float h = t.source == Interact::Source::NPC ? 2.25f : 1.35f;
    float bob = 0.06f * sinf(timeSeconds * 2.2f);
    float s = 0.07f;
    Utility::buildModelMatrix(model, {t.x, gy + h + bob, t.z}, {0, 0, 0}, {s, s, s});
    Utility::multiplyMatrices(mvp, viewProj, model);
    shader_->setProjectionMatrix(mvp);
    shader_->setTintColor(1.0f, 0.93f, 0.7f, 0.85f * a);
    shader_->drawModel(*effectSphere_);
    glDepthMask(GL_TRUE);
}

void Renderer::drawWardShield(float dt) {
    if (!player_) return;
    // Enemies' wards: the same shield, in front of them, facing you.
    auto enemyWard = [&](const EnemyBrain& b, const Vector3& p, float size) {
        if (b.ward <= 0.0f) return;
        float dx = playerPos_.x - p.x, dz = playerPos_.z - p.z, l = std::max(0.01f, sqrtf(dx * dx + dz * dz));
        Vector3 f = {dx / l, 0.0f, dz / l};
        float g = groundHeight(p.x, p.z);
        spellFx_.wardShield(b.wardEl, {p.x + f.x * 0.8f * size, g + 1.2f * size, p.z + f.z * 0.8f * size}, f, g, 0.35f + 0.65f * b.ward / std::max(1.0f, b.wardMax), 1.0f, b.wardFlare, dt);
    };
    if (currentMonster_ && !isMonsterDying_) enemyWard(enemyBrain_, enemyPos_, engagedSize());
    {
        std::lock_guard<std::mutex> lock(squadMutex_);
        for (const auto& s : squadMonsters_) if (!s.falling()) enemyWard(s.brain, s.pos, kindFor(s.race, MonsterClass::FOOT_SOLDIER).size);
    }
    float yaw = playerYawDeg_ * (3.14159265f / 180.0f);
    Vector3 face = {sinf(yaw), 0.0f, cosf(yaw)};
    float ground = playerGroundedPos_.y;
    Vector3 centre = {playerGroundedPos_.x + face.x * 0.78f, ground + 1.18f, playerGroundedPos_.z + face.z * 0.78f};
    if (int w = wardFxElement_.exchange(-1); w >= 0) {   // just raised: it forms where the circle stood
        wardAge_ = 0.0f;
        wardShow_ = std::max(wardShow_, 0.6f);
        spellFx_.wardRaise((Element) w, centre, face, ground);
        if (gCineOn.load()) { camShake_ = std::max(camShake_, 0.35f); camPunch_ = std::max(camPunch_, 0.3f); }
    }
    if (!player_->isWardActive()) { wardShow_ = 0.0f; player_->takeWardHits(); return; }
    Element element = player_->getCurrentWard();
    wardAge_ = std::min(wardAge_ + dt, 99.0f);
    // It stands while a fight is on, and for a moment after it's raised; scenes, the creator and
    // the town view put it away. In first person it's fainter, so it doesn't hide the fight.
    bool fight = state_ == GameState::COMBAT || battle_.load();
    float want = (fight || wardAge_ < 2.5f) && !creatorMode_ && !story_.paused() && !townView_.load() ? 1.0f : 0.0f;
    if (firstPersonPicked()) want *= 0.45f;
    wardShow_ += (want - wardShow_) * std::min(1.0f, dt * (want > wardShow_ ? 6.0f : 2.5f));
    if (int hits = player_->takeWardHits(); hits > 0 && wardShow_ > 0.05f) {
        wardFlare_ = 1.0f;
        spellFx_.wardHit(element, centre, face);
        if (gCineOn.load()) camShake_ = std::max(camShake_, 0.3f);
    }
    wardFlare_ = std::max(0.0f, wardFlare_ - dt * 2.5f);
    spellFx_.wardShield(element, centre, face, ground, wardShow_, std::clamp(wardAge_ / 0.6f, 0.0f, 1.0f), wardFlare_, dt);
}


// --- Auto resolution (14 Dec perf pass) --------------------------------------------------------
// Fed each frame's time and its swap's wait. A long wait at the swap means the GPU is behind (fill-bound:
// the test phone's Mali-G52 at the den), and drawing fewer pixels is what helps; a slow frame with a short
// wait is the CPU's, and a smaller picture wouldn't help. (A GPU timer query was tried first: on the Mali
// it read twice the frame's time and slowed the frame by itself.)
void Renderer::autoResolution(double frameMs, double swapMs, float dt) {
    autoHeld_ += dt;
    bool applies = settingAutoRes_.load() && !creatorMode_ && !townViewOn() && settingSwapInterval_.load() == 1
                   && settingRenderScale_.load() >= 0.99f && debugSuperScale_.load() <= 0.0f && quality() <= 1;
    if (!applies) {
        if (autoScale_ != 1.0f) aout << "GFX: auto resolution off -> 1" << std::endl;
        autoScale_ = 1.0f; autoFrames_ = 0; autoFrameMs_ = autoSwapMs_ = 0.0; autoProbing_ = false;
        return;
    }
    if (swapInterval_ != 1) { autoFrames_ = 0; autoFrameMs_ = autoSwapMs_ = 0.0; return; }   // 30 fps for now (a menu): hold
    if (TurnBlur::sceneScale < 0.99f) return;   // a fast turn draws fewer pixels already: its times aren't the scene's
    if (frameMs > 50.0) return;   // a hitch (loading, a GC pause) says nothing about the scene's cost
    autoFrameMs_ += frameMs; autoSwapMs_ += swapMs;
    if (++autoFrames_ < 40) return;   // about two thirds of a second
    double ms = autoFrameMs_ / autoFrames_, wait = autoSwapMs_ / autoFrames_;
    autoFrames_ = 0; autoFrameMs_ = autoSwapMs_ = 0.0;
    autoLastMs_ = ms;
    float s = autoScale_, next = s;
    bool slow = ms > 17.8, gpuBound = wait > 4.0;
    if (slow && gpuBound && s > 0.751f && autoHeld_ > 0.6f) {
        // A pixel's cost goes with the area: the scale that fits is s * sqrt(budget / ms) (a little
        // optimistic, as the vertex work doesn't shrink). At least one step.
        float fit = s * sqrtf(15.5f / (float) ms);
        next = std::max(0.75f, std::min(s - 0.05f, floorf(fit * 20.0f) / 20.0f));
        if (autoProbing_) autoProbeWait_ = std::min(autoProbeWait_ * 2.0f, 60.0f);   // the try up failed
        autoProbing_ = false;
    } else if (!slow && s < 0.999f && autoHeld_ > autoProbeWait_) {
        next = std::min(1.0f, s + 0.05f);   // room, perhaps: try the next step up
        autoProbing_ = true;
    } else if (!slow && autoProbing_ && autoHeld_ > 2.0f) {
        autoProbing_ = false;               // the try up held
        autoProbeWait_ = 6.0f;
    }
    if (fabsf(next - s) > 0.001f) {
        aout << "GFX: auto resolution " << s << " -> " << next << " (" << ms << " ms a frame, swap " << wait << ")" << std::endl;
        autoScale_ = next;
        autoHeld_ = 0.0f;
    }
}
