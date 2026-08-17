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

class Renderer {
public:
    /*!
     * @param pApp the android_app this Renderer belongs to, needed to configure GL
     */
    Renderer(android_app *pApp);

    virtual ~Renderer();

    /*!
     * Handles input from the android_app.
     *
     * Note: this will clear the input queue
     */
    void handleInput();

    /*!
     * Renders all the models in the renderer
     */
    void render();

    /**
     * Updates the Android HUD via JNI
     */
    void updateUI();

    void spawnMonster();
    void handleAttack();
    void handleForgeRequest();
    void handleChoiceRequest(int choice);
    void handleNPCTalk(int npcIndex);
    std::vector<std::string> getPlayerInventoryNames();
    std::string getGuildName();
    std::string getGuildTitleName();
    void joinTestGuild();

    std::string getSerializedCharacterData();
    void loadSerializedCharacterData(const std::string& data);

    void setJNIEnv(JNIEnv* env) { env_ = env; }

    void enterStage(int stageIndex = 1);
    void startHordeMode();
    void returnToBase();

    void handleMove(float dx, float dy);
    void handleAttack(bool isHeavy, long long durationMs);
    void handleSpell(int index);
    void handleDodge();
    void handleRoll();
    void toggleSpellEquip(const std::string& skillName);

    std::vector<std::string> getEquippedSpells();
    bool areSpellSlotsFull();

    struct Projectile {
        Vector3 pos;
        Vector3 target;
        float speed;
        float damage;
        bool active = true;
    };

    void testMagicSystem();
    void spawnProjectile(Vector3 start, Vector3 target, float damage);
    void processHit(float damage);
    void handleTap(float x, float y);

    struct DamageText {
        float damage;
        Vector3 pos;
        float timer;
        bool active = true;
    };

private:
    /*!
     * Performs necessary OpenGL initialization. Customize this if you want to change your EGL
     * context or application-wide settings.
     */
    void initRenderer();

    /*!
     * @brief we have to check every frame to see if the framebuffer has changed in size. If it has,
     * update the viewport accordingly
     */
    void updateRenderArea();

    /*!
     * Creates the models for this sample. You'd likely load a scene configuration from a file or
     * use some other setup logic in your full game.
     */
    void createModels();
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
    float dodgeTimer_;
    float rollTimer_;
    float monsterAttackTimer_;
    float monsterAttackCooldown_;
    long long lastMonsterAttackTimeMs_;

    Vector3 playerPos_;
    Vector3 subMapPos_;
    bool subMapActive_;
};

#endif //ANDROIDGLINVESTIGATIONS_RENDERER_H
