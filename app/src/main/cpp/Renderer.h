#ifndef ANDROIDGLINVESTIGATIONS_RENDERER_H
#define ANDROIDGLINVESTIGATIONS_RENDERER_H

#include <EGL/egl.h>
#include <jni.h>
#include <memory>
#include <vector>

#include "Model.h"
#include "Shader.h"
#include "Camera.h"
#include "Transform.h"
#include "WorldSystem.h"

struct android_app;
class Character;
class Monster;

enum class GameState { BASE, COMBAT };

// Indices into models_, one flat-colored unit cube per "low-poly" placeholder part.
enum ModelIndex {
    MODEL_GROUND = 0,
    MODEL_PLAYER_BODY,
    MODEL_PLAYER_HEAD,
    MODEL_NPC,
    MODEL_PROP,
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
    void investSkillPoint(const std::string& skillName);

    std::vector<std::string> getEquippedSpells();
    bool areSpellSlotsFull();

    struct Projectile {
        Vector3 pos;
        Vector3 target;
        float speed;
        float damage;
        bool active = true;
        bool isMagic = false;
        std::string specialEffect;
    };

    void testMagicSystem();
    void spawnProjectile(Vector3 start, Vector3 target, float damage, bool isMagic = false, const std::string& specialEffect = "");
    void processHit(float damage, const std::string& specialEffect = "");
    void handleTap(float x, float y);

    struct DamageText {
        float damage;
        Vector3 pos;
        float timer;
        bool active = true;
    };

private:
    void initRenderer();
    void updateRenderArea();
    void createModels();
    void refreshGroundColor();

    void renderModel(const Model& model, const float* viewProj, Vector3 pos, Vector3 rot, Vector3 scale);
    void renderDamageText(const float* viewProj);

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

    std::unique_ptr<Camera> camera_;
    std::unique_ptr<Shader> shader_;
    std::vector<Model> models_;
    std::unique_ptr<Character> player_;
    std::unique_ptr<Monster> currentMonster_;

    JNIEnv* env_;

    std::vector<Projectile> activeProjectiles_;
    std::vector<DamageText> activeDamageTexts_;
    float monsterHitTimer_;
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

    Vector3 playerPos_;
    Vector3 subMapPos_;
    bool subMapActive_;
};

#endif //ANDROIDGLINVESTIGATIONS_RENDERER_H
