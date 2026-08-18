#include "Renderer.h"

#include <game-activity/native_app_glue/android_native_app_glue.h>
#include <GLES3/gl3.h>
#include <memory>
#include <vector>
#include <sstream>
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
#include "StageManager.h"
#include "ShopSystem.h"
#include "ManagementSystem.h"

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
        playerPos_({0, 0, 5}),
        subMapActive_(false) {
    initRenderer();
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

out vec2 fragUV;

uniform mat4 uMVP;

void main() {
    fragUV = inUV;
    gl_Position = uMVP * vec4(inPosition, 1.0);
}
)vertex";

// Fragment shader, you'd typically load this from assets
static const char *fragment = R"fragment(#version 300 es
precision mediump float;

in vec2 fragUV;

uniform sampler2D uTexture;

out vec4 outColor;

void main() {
    outColor = texture(uTexture, fragUV);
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
    camera_->updateViewMatrix();

    // 1. Day/Night Background Color based on Real Time
    time_t t_now = time(0);
    struct tm * now_tm = localtime(&t_now);
    int hour = (now_tm) ? now_tm->tm_hour : 12;

    Vector3 bg_color = {0.4f, 0.6f, 0.9f};
    if (hour >= 17 && hour < 20) bg_color = {0.8f, 0.4f, 0.2f};
    else if (hour >= 20 || hour < 5) bg_color = {0.05f, 0.05f, 0.1f};
    else if (hour >= 5 && hour < 7) bg_color = {0.6f, 0.5f, 0.7f};

    glClearColor(bg_color.x, bg_color.y, bg_color.z, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Update Timers & Logic
    if (monsterHitTimer_ > 0) monsterHitTimer_ -= deltaTime;
    if (playerLevelUpTimer_ > 0) playerLevelUpTimer_ -= deltaTime;
    if (dodgeTimer_ > 0) dodgeTimer_ -= deltaTime;
    if (rollTimer_ > 0) rollTimer_ -= deltaTime;

    if (isMonsterDying_) {
        monsterDeathTimer_ -= deltaTime;
        if (monsterDeathTimer_ <= 0) {
            isMonsterDying_ = false;
            currentMonster_ = nullptr;
            currentWave_++;
            if (currentWave_ > 3) returnToBase();
            else spawnMonster();
        }
    }

    if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
        monsterAttackTimer_ += deltaTime;
        if (monsterAttackTimer_ >= monsterAttackCooldown_) {
            lastMonsterAttackTimeMs_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();
            monsterAttackTimer_ = 0;

            auto result = CombatSystem::calculateMonsterAttack(*currentMonster_, *player_);
            if (result.damage > 0) {
                player_->takeDamage(result.damage);
                aout << "!!! MONSTER ATTACK! Dealt " << result.damage << " damage. Player HP: "
                     << player_->getHealthPercent() << "% !!!" << std::endl;
            } else {
                aout << "!!! MONSTER ATTACK " << result.specialEffect << " !!!" << std::endl;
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
        if (lp.pos.y < -1.0f) { lp.pos.y = -1.0f; lp.vel.x *= 0.5f; lp.vel.z *= 0.5f; lp.vel.y = 0; }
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
            processHit(p.damage, p.specialEffect);
        } else {
            p.pos.x += (dir.x / dist) * p.speed * deltaTime;
            p.pos.y += (dir.y / dist) * p.speed * deltaTime;
            p.pos.z += (dir.z / dist) * p.speed * deltaTime;
        }
    }

    if (!models_.empty()) {
        float viewProjection[16];
        Utility::multiplyMatrices(viewProjection, camera_->getProjectionMatrix(), camera_->getViewMatrix());

        // 1. Draw Ground (tinted per-Zone by refreshGroundColor)
        renderModel(models_[MODEL_GROUND], viewProjection, {0, -1, 0}, {0, 0, 0}, {50, 0.1f, 50});

        // 1b. Draw Props
        for (const auto& prop : currentZone_.props) {
            renderModel(models_[MODEL_PROP], viewProjection, prop.pos, {0,0,0}, prop.scale);
        }

        // 2. Draw Player (Always visible in both states) as a blocky two-part figure
        Vector3 playerRot = {0, 0, 0};
        Vector3 playerScale = {0.8f, 1.5f, 0.5f};
        Vector3 playerRenderPos = playerPos_;

        if (dodgeTimer_ > 0) {
            playerRenderPos.z -= 1.0f;
            playerScale.y = 1.0f;
        } else if (rollTimer_ > 0) {
            playerRot.x = rollTimer_ * 720.0f;
            playerScale = {0.8f, 0.8f, 0.8f};
        }
        renderModel(models_[MODEL_PLAYER_BODY], viewProjection, playerRenderPos, playerRot, playerScale);

        Vector3 playerHeadPos = playerRenderPos;
        playerHeadPos.y += (playerScale.y * 0.5f) + 0.25f;
        renderModel(models_[MODEL_PLAYER_HEAD], viewProjection, playerHeadPos, playerRot, {0.5f, 0.5f, 0.5f});

        if (state_ == GameState::BASE) {
            // 3. Draw Settlement NPCs
            float xOffset = -4.0f;
            for (const auto& npc : currentZone_.settlementNPCs) {
                renderModel(models_[MODEL_NPC], viewProjection, {xOffset, 0, -2}, {0, 0, 0}, {0.5f, 1.2f, 0.5f});
                xOffset += 2.0f;
            }
        } else {
            // 4. Draw Enemy (Combat Mode) as a blocky two-part figure
            if (currentMonster_) {
                float pulse = (monsterHitTimer_ > 0) ? 1.2f : 1.0f;
                float deathShrink = isMonsterDying_ ? monsterDeathTimer_ : 1.0f;
                // Bigger classes render bigger, so Commander/General are visibly distinct from a Foot Soldier.
                float classSize = 1.0f;
                switch (currentMonster_->getMonsterClass()) {
                    case MonsterClass::ELITE: classSize = 1.15f; break;
                    case MonsterClass::CAPTAIN: classSize = 1.3f; break;
                    case MonsterClass::COMMANDER: classSize = 1.5f; break;
                    case MonsterClass::GENERAL: classSize = 1.75f; break;
                    default: break;
                }
                Vector3 enemyScale = {1.5f * pulse * deathShrink * classSize, 2.0f * pulse * deathShrink * classSize, 1.5f * pulse * deathShrink * classSize};
                Vector3 enemyPos = {0, 0, -5};
                renderModel(models_[MODEL_ENEMY_BODY], viewProjection, enemyPos, {0, 0, 0}, enemyScale);

                Vector3 enemyHeadPos = enemyPos;
                enemyHeadPos.y += (enemyScale.y * 0.5f) + 0.4f * deathShrink;
                renderModel(models_[MODEL_ENEMY_HEAD], viewProjection, enemyHeadPos, {0, 0, 0}, {0.8f * pulse * deathShrink, 0.8f * pulse * deathShrink, 0.8f * pulse * deathShrink});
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

void Renderer::renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale) {
    float modelMatrix[16];
    Utility::buildModelMatrix(modelMatrix, pos, rot, scale);

    float mvp[16];
    Utility::multiplyMatrices(mvp, viewProj, modelMatrix);

    shader_->activate();
    shader_->setProjectionMatrix(mvp);
    shader_->drawModel(model);
}

void Renderer::spawnMonster() {
    if (state_ != GameState::COMBAT) return;

    // Escalating class rotation - Commander/General only start showing up on longer
    // Gauntlet runs, since horde mode's wave count climbs indefinitely.
    MonsterClass mc = MonsterClass::FOOT_SOLDIER;
    if (currentWave_ % 20 == 0) mc = MonsterClass::GENERAL;
    else if (currentWave_ % 10 == 0) mc = MonsterClass::COMMANDER;
    else if (currentWave_ % 5 == 0) mc = MonsterClass::CAPTAIN;
    else if (currentWave_ % 3 == 0) mc = MonsterClass::ELITE;

    MonsterRace race = MonsterRace::BEAST_MEN;
    if (currentZone_.env == EnvironmentType::SANDY_DESERT) race = MonsterRace::CAEL_HARAN;
    else if (currentZone_.env == EnvironmentType::FIERY_CITADEL) race = MonsterRace::DEMON;
    else if (currentZone_.env == EnvironmentType::GREEN_FOREST) race = MonsterRace::HREN_DAR;
    else if (currentStageIndex_ == 4) race = MonsterRace::FALLEN;

    currentMonster_ = std::make_unique<Monster>(race, mc, currentWave_, *player_);

    static const char* kRaceNames[] = {"Beast-Men", "Cael-Haran", "Hren-Dar", "Demon", "Fallen", "Angelic", "Human"};
    static const char* kClassNames[] = {"Foot Soldier", "Elite", "Captain", "Commander", "General"};
    aout << "--- WAVE " << currentWave_ << ": " << kClassNames[(int)mc] << " " << kRaceNames[(int)race]
         << " appeared! (HP: " << currentMonster_->getHealth() << ", XP: " << currentMonster_->getXPReward()
         << ") ---" << std::endl;
}


void Renderer::spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic, const std::string& specialEffect) {
    activeProjectiles_.push_back({start, target, 20.0f, damage, true, isMagic, specialEffect});
}

void Renderer::processHit(float damage, const std::string& specialEffect) {
    if (!currentMonster_) return;

    currentMonster_->takeDamage(damage);
    monsterHitTimer_ = 0.2f; // Flash red for 0.2 seconds

    // Add "Damage Text" proxy (a small cube that floats up)
    activeDamageTexts_.push_back({damage, {0.0f, 2.5f, -5.0f}, 1.0f, true});

    if (!specialEffect.empty()) aout << "COMBAT: " << specialEffect << std::endl;
    aout << "COMBAT: HIT! Damage: " << damage << " Monster HP: " << currentMonster_->getHealth() << std::endl;

    if (currentMonster_->isDead()) {
        aout << "--- MONSTER DEFEATED! ---" << std::endl;
        isMonsterDying_ = true;
        monsterDeathTimer_ = 1.0f;

        // Spawn Dust Particles
        for (int i = 0; i < 30; ++i) {
            Vector3 vel = { (float)(rand()%100-50)/20.0f, (float)(rand()%100)/20.0f, (float)(rand()%100-50)/20.0f };
            activeDust_.push_back({ {0, 1, -5}, vel, 1.0f });
        }

        auto drops = LootSystem::generateLoot(*currentMonster_, player_->getLuckLevel(), player_->getAppraisalLevel());
        player_->addLoot(drops);
        player_->incrementKills();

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
            activeLootParticles_.push_back({ {0, 0.5f, -5}, vel, 2.0f, (i < 5) });
        }

        // Note: currentMonster_ will be cleared after death animation in render()
    }
}

void Renderer::handleNPCTalk(int npcIndex) {
    if (npcIndex >= 0 && npcIndex < currentZone_.settlementNPCs.size()) {
        const auto& npc = currentZone_.settlementNPCs[npcIndex];
        if (npc.role == NPC::Role::QUEST_GIVER) {
            std::string text = player_->getQuestManager().getNPCDialogue(npc.questId);
            aout << "NPC DIALOGUE (" << npc.name << "): " << text << std::endl;
            player_->getQuestManager().advanceQuest(npc.questId);
        } else if (npc.role == NPC::Role::SHOP) {
            aout << "NPC (" << npc.name << "): OPENING SHOP" << std::endl;
            // Trigger JNI call to open shop UI
            jclass clazz = env_->GetObjectClass(app_->activity->javaGameActivity);
            jmethodID methodID = env_->GetMethodID(clazz, "openShopUI", "()V");
            if (methodID) env_->CallVoidMethod(app_->activity->javaGameActivity, methodID);
        } else if (npc.role == NPC::Role::BLACKSMITH) {
            aout << "NPC (" << npc.name << "): OPENING FORGE" << std::endl;
             jclass clazz = env_->GetObjectClass(app_->activity->javaGameActivity);
             jmethodID methodID = env_->GetMethodID(clazz, "openForgeUI", "()V");
             if (methodID) env_->CallVoidMethod(app_->activity->javaGameActivity, methodID);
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
    }
}

void Renderer::handleAttack(bool isHeavy, long long durationMs) {
    if (state_ != GameState::COMBAT || !currentMonster_) return;

    long long now = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::system_clock::now().time_since_epoch()).count();

    // Parry Logic: 500ms window around monster attack (5ms was unhittable by human input)
    long long diff = std::abs(now - lastMonsterAttackTimeMs_);
    if (diff <= 500) {
        aout << "!!! PERFECT PARRY !!! Monster Staggered!" << std::endl;
        monsterHitTimer_ = 1.0f; // Stagger effect
        return;
    }

    float baseDmg = player_->getTotalAttack();
    float finalDmg = isHeavy ? baseDmg * 2.5f : baseDmg;

    spawnProjectile(playerPos_, {0, 0, -5}, finalDmg);
    aout << "COMBAT: " << (isHeavy ? "Heavy" : "Fast") << " Attack! Damage: " << finalDmg << std::endl;
}

void Renderer::handleSpell(int index) {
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

        if (state_ == GameState::COMBAT && currentMonster_ && !isMonsterDying_) {
            auto result = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, *spell);
            spawnProjectile(playerPos_, {0, 0, -5}, result.damage, true, result.specialEffect);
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
    aout << "INPUT: Executing Dodge!" << std::endl;
    dodgeTimer_ = 0.3f; // 0.3s dash
}

void Renderer::handleRoll() {
    aout << "INPUT: Executing Roll!" << std::endl;
    rollTimer_ = 0.5f; // 0.5s roll
}

void Renderer::toggleSpellEquip(const std::string& skillName) {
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
        std::stringstream ss;
        ss << name << "|" << skill->getPoints() << "|" << skill->getMasteryLimit();
        lines.push_back(ss.str());
    }
    return lines;
}

void Renderer::investSkillPoint(const std::string& skillName) {
    if (player_) player_->investPoint(skillName);
}

jbooleanArray Renderer::getFogOfWar(JNIEnv* env) {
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
    // Return player pos and monster pos
    std::vector<std::string> entities;
    entities.push_back("PLAYER|" + std::to_string(playerPos_.x) + "|" + std::to_string(playerPos_.z));
    if (currentMonster_) {
        entities.push_back("ENEMY|0|-5");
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
    return player_->saveData();
}

void Renderer::loadSerializedCharacterData(const std::string& data) {
    player_->loadData(data);
    // Sync so a restored high level doesn't look like a level-up that just happened.
    lastKnownPlayerLevel_ = player_->getLevel();
}

void Renderer::initializeCharacter(int order, int gender) {
    Order chosenOrder = (Order)order;
    Gender chosenGender = (Gender)gender;
    player_ = std::make_unique<Character>(chosenOrder, chosenGender);
    lastKnownPlayerLevel_ = player_->getLevel();
    aout << "INITIALIZE: Character created with Order " << order << " and Gender " << gender << std::endl;
}

void Renderer::enterStage(int stageIndex) {
    state_ = GameState::COMBAT;
    currentStageIndex_ = stageIndex;
    currentWave_ = 1;

    // Switch Environment Visuals
    EnvironmentType env = EnvironmentType::LUSH_PLAINS;
    if (stageIndex == 1) env = EnvironmentType::GREEN_FOREST;
    else if (stageIndex == 2) env = EnvironmentType::SANDY_DESERT;
    else if (stageIndex == 3) env = EnvironmentType::FIERY_CITADEL;

    currentZone_ = WorldSystem::getZone(env);
    refreshGroundColor();

    // Sub-Map Entrance Chance
    subMapActive_ = ((float)rand() / RAND_MAX < currentZone_.subMapChance);
    if (subMapActive_) {
        subMapPos_ = { (float)(rand()%10 - 5), 0, (float)(rand()%5 - 8) };
        aout << "WORLD: A sub-map entrance (Cave/Cellar) has appeared in the distance!" << std::endl;
    }

    Stage stage = StageManager::getStage(stageIndex);
    spawnMonster();
    aout << "--- ENTERING " << stage.name << " ---" << std::endl;
}

void Renderer::startHordeMode() {
    state_ = GameState::COMBAT;
    currentWave_ = 1;
    spawnMonster();
    aout << "--- THE GAUNTLET HAS BEGUN (Horde Mode) ---" << std::endl;
}

void Renderer::returnToBase() {
    state_ = GameState::BASE;
    currentMonster_ = nullptr;
    aout << "--- RETURNING TO BASE ---" << std::endl;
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

void Renderer::initRenderer() {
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

    PRINT_GL_STRING(GL_VENDOR);
    PRINT_GL_STRING(GL_RENDERER);
    PRINT_GL_STRING(GL_VERSION);
    PRINT_GL_STRING_AS_LIST(GL_EXTENSIONS);

    shader_ = std::unique_ptr<Shader>(
            Shader::loadShader(vertex, fragment, "inPosition", "inUV", "uMVP"));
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

    addCube(60, 140, 60);      // MODEL_GROUND (grass green, retinted per-zone in refreshGroundColor)
    addCube(60, 110, 210);     // MODEL_PLAYER_BODY (Roblox-style blue torso)
    addCube(240, 200, 150);    // MODEL_PLAYER_HEAD (skin tone)
    addCube(150, 110, 70);     // MODEL_NPC (brown villager block)
    addCube(90, 100, 90);      // MODEL_PROP (gray-green rock/tree, distinct from NPCs)
    addCube(190, 40, 40);      // MODEL_ENEMY_BODY (hostile red)
    addCube(90, 15, 15);       // MODEL_ENEMY_HEAD (dark red)
    addCube(230, 230, 230);    // MODEL_PROJECTILE (physical hit, white/steel)
    addCube(120, 200, 255);    // MODEL_MAGIC_PROJECTILE (spell bolt, cyan)
    addCube(120, 100, 80);     // MODEL_DUST (debris brown-gray)
    addCube(255, 215, 0);      // MODEL_LOOT_GOLD (gold)
    addCube(140, 140, 180);    // MODEL_LOOT_STONE (mana stone blue-gray)
    addCube(255, 255, 255);    // MODEL_DAMAGE_TEXT (white)
    addCube(40, 30, 20);       // MODEL_SUBMAP (dark trapdoor wood)
    addCube(255, 250, 200);    // MODEL_BEAM (level-up light)

    refreshGroundColor();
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
        if (subMapActive_) {
             float portalScreenX = (subMapPos_.x / 10.0f);
             if (fabs(nx - portalScreenX) < 0.2f && ny < 0.0f) {
                 aout << "WORLD: Entered Sub-Map!" << std::endl;
                 // Logic to enter cellar/cave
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
