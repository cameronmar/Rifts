#include "Renderer.h"

#include <game-activity/native_app_glue/android_native_app_glue.h>
#include <GLES3/gl3.h>
#include <memory>
#include <vector>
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
        player_(std::make_unique<Character>(Order::WARDEN)) {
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

uniform mat4 uProjection;

void main() {
    fragUV = inUV;
    gl_Position = uProjection * vec4(inPosition, 1.0);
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
    // Check to see if the surface has changed size. This is _necessary_ to do every frame when
    // using immersive mode as you'll get no other notification that your renderable area has
    // changed.
    updateRenderArea();

    // When the renderable area changes, the projection matrix has to also be updated. This is true
    // even if you change from the sample orthographic projection matrix as your aspect ratio has
    // likely changed.
    if (shaderNeedsNewProjectionMatrix_) {
        // a placeholder projection matrix allocated on the stack. Column-major memory layout
        float projectionMatrix[16] = {0};

        // build an orthographic projection matrix for 2d rendering
        Utility::buildOrthographicMatrix(
                projectionMatrix,
                kProjectionHalfHeight,
                float(width_) / height_,
                kProjectionNearPlane,
                kProjectionFarPlane);

        // send the matrix to the shader
        // Note: the shader must be active for this to work. Since we only have one shader for this
        // demo, we can assume that it's active.
        shader_->setProjectionMatrix(projectionMatrix);

        // make sure the matrix isn't generated every frame
        shaderNeedsNewProjectionMatrix_ = false;
    }

    // clear the color buffer
    glClear(GL_COLOR_BUFFER_BIT);

    // Render all the models. There's no depth testing in this sample so they're accepted in the
    // order provided. But the sample EGL setup requests a 24 bit depth buffer so you could
    // configure it at the end of initRenderer
    if (!models_.empty()) {
        for (const auto &model: models_) {
            shader_->drawModel(model);
        }
    }

    // Present the rendered image. This is an implicit glFlush.
    auto swapResult = eglSwapBuffers(display_, surface_);
    assert(swapResult == EGL_TRUE);

    // Update the Android UI HUD
    updateUI();
}

void Renderer::spawnMonster() {
    if (state_ != GameState::COMBAT) return;

    MonsterClass mc = MonsterClass::FOOT_SOLDIER;
    if (currentWave_ % 5 == 0) mc = MonsterClass::CAPTAIN;
    else if (currentWave_ % 3 == 0) mc = MonsterClass::ELITE;

    currentMonster_ = std::make_unique<Monster>(MonsterRace::BEAST_MEN, mc, currentWave_, *player_);
    aout << "--- WAVE " << currentWave_ << ": Orc appeared! (HP: " << currentMonster_->getHealth() << ") ---" << std::endl;
}

void Renderer::handleAttack() {
    if (state_ != GameState::COMBAT) {
        aout << "You are in Base. Use the Portal to fight!" << std::endl;
        return;
    }

    if (!currentMonster_) {
        spawnMonster();
        return;
    }

    // Create a simple Fire Bullet spell for the attack
    Spell fireBullet;
    fireBullet.name = "Fire Bullet";
    fireBullet.element = Element::FIRE;
    fireBullet.tier = SpellTier::BULLET;
    fireBullet.level = 1;

    // Calculate damage
    auto result = CombatSystem::calculateDamageToMonster(*player_, *currentMonster_, fireBullet);

    currentMonster_->takeDamage(result.damage);
    aout << "Player hits for " << result.damage << " damage! Monster HP: " << currentMonster_->getHealth() << std::endl;

    if (currentMonster_->isDead()) {
        aout << "--- WAVE " << currentWave_ << " CLEARED! ---" << std::endl;

        // Generate Loot
        auto drops = LootSystem::generateLoot(*currentMonster_, player_->getLuckLevel(), player_->getAppraisalLevel());
        player_->addLoot(drops);

        aout << "LOOT DROPPED: " << drops.gold << " Gold, " << drops.stoneCount << " Mana Stones." << std::endl;

        currentMonster_ = nullptr;
        currentWave_++;

        if (currentWave_ > 3) {
            aout << "--- STAGE CLEAR! Returning to Base ---" << std::endl;
            player_->getQuestManager().completeObjective(QuestObjective::CLEAR_ORC_FOREST_WAVE_1);
            returnToBase();
        } else {
            spawnMonster();
        }
    }
}

void Renderer::handleForgeRequest() {
    if (state_ != GameState::BASE) {
        aout << "Cannot forge in combat!" << std::endl;
        return;
    }
    aout << "SMITHING: Forge request received from UI!" << std::endl;
    // Simulate creating a Steel Sword
    auto newItem = SmithingSystem::createGear("Steel Sword", Slot::HAND_R, MetalType::STEEL, 3, ManaStoneRank::UNCOMMON);
    player_->equipItem(newItem);
    player_->getQuestManager().completeObjective(QuestObjective::FORGE_SWORD);
    aout << "SMITHING: Equipped new forged item! Portal Unlocked." << std::endl;
}

void Renderer::handleChoiceRequest(int choice) {
    ResponseType type = ResponseType::NONE;
    if (choice == 0) type = ResponseType::FRIENDLY;
    else if (choice == 1) type = ResponseType::AGGRESSIVE;
    else if (choice == 2) type = ResponseType::APATHETIC;

    player_->getPersonality().addPoint(type);
    aout << "PERSONALITY: " << (int)type << " point added." << std::endl;
}

std::vector<std::string> Renderer::getPlayerInventoryNames() {
    return player_->getInventoryItemNames();
}

void Renderer::enterStage() {
    state_ = GameState::COMBAT;
    currentWave_ = 1;
    spawnMonster();
    aout << "--- ENTERING ORC FOREST ---" << std::endl;
}

void Renderer::returnToBase() {
    state_ = GameState::BASE;
    currentMonster_ = nullptr;
    aout << "--- RETURNING TO BASE ---" << std::endl;
}

void Renderer::updateUI() {
    JNIEnv *env;
    app_->activity->vm->AttachCurrentThread(&env, nullptr);

    jclass clazz = env->GetObjectClass(app_->activity->javaGameActivity);
    jmethodID methodID = env->GetMethodID(clazz, "updateHUD", "(ILjava/lang/String;Ljava/lang/String;IIIIZLjava/lang/String;)V");

    if (methodID) {
        jstring orderName = env->NewStringUTF(player_->getOrderName().c_str());
        jstring className = env->NewStringUTF(player_->getClassName().c_str());
        jstring questText = env->NewStringUTF(player_->getQuestManager().getActiveObjectiveText().c_str());

        bool canPortal = player_->getQuestManager().isObjectiveComplete(QuestObjective::FORGE_SWORD);

        env->CallVoidMethod(app_->activity->javaGameActivity, methodID,
                            player_->getLevel(),
                            orderName,
                            className,
                            player_->getHealthPercent(),
                            player_->getManaPercent(),
                            player_->getStaminaPercent(),
                            player_->getReputation().getReputation(),
                            canPortal,
                            questText);

        env->DeleteLocalRef(orderName);
        env->DeleteLocalRef(className);
        env->DeleteLocalRef(questText);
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
            Shader::loadShader(vertex, fragment, "inPosition", "inUV", "uProjection"));
    assert(shader_);

    // Note: there's only one shader in this demo, so I'll activate it here. For a more complex game
    // you'll want to track the active shader and activate/deactivate it as necessary
    shader_->activate();

    // setup any other gl related global states
    glClearColor(CORNFLOWER_BLUE);

    // enable alpha globally for now, you probably don't want to do this in a game
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    // get some demo models into memory
    createModels();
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
 * @brief Create any demo models we want for this demo.
 */
void Renderer::createModels() {
    /*
     * This is a square:
     * 0 --- 1
     * | \   |
     * |  \  |
     * |   \ |
     * 3 --- 2
     */
    std::vector<Vertex> vertices = {
            Vertex(Vector3{1, 1, 0}, Vector2{0, 0}), // 0
            Vertex(Vector3{-1, 1, 0}, Vector2{1, 0}), // 1
            Vertex(Vector3{-1, -1, 0}, Vector2{1, 1}), // 2
            Vertex(Vector3{1, -1, 0}, Vector2{0, 1}) // 3
    };
    std::vector<Index> indices = {
            0, 1, 2, 0, 2, 3
    };

    // loads an image and assigns it to the square.
    //
    // Note: there is no texture management in this sample, so if you reuse an image be careful not
    // to load it repeatedly. Since you get a shared_ptr you can safely reuse it in many models.
    auto assetManager = app_->activity->assetManager;
    auto spAndroidRobotTexture = TextureAsset::loadAsset(assetManager, "android_robot.png");

    // Create a model and put it in the back of the render list.
    models_.emplace_back(vertices, indices, spAndroidRobotTexture);
}

void Renderer::handleInput() {
    // handle all queued inputs
    auto *inputBuffer = android_app_swap_input_buffers(app_);
    if (!inputBuffer) {
        // no inputs yet.
        return;
    }

    // handle motion events (motionEventsCounts can be 0).
    for (auto i = 0; i < inputBuffer->motionEventsCount; i++) {
        auto &motionEvent = inputBuffer->motionEvents[i];
        auto action = motionEvent.action;

        // Find the pointer index, mask and bitshift to turn it into a readable value.
        auto pointerIndex = (action & AMOTION_EVENT_ACTION_POINTER_INDEX_MASK)
                >> AMOTION_EVENT_ACTION_POINTER_INDEX_SHIFT;

        // determine the action type and process the event accordingly.
        switch (action & AMOTION_EVENT_ACTION_MASK) {
            case AMOTION_EVENT_ACTION_DOWN:
            case AMOTION_EVENT_ACTION_POINTER_DOWN:
                handleAttack();
                break;
            default:
                break;
        }
    }
    // clear the motion input count in this buffer for main thread to re-use.
    android_app_clear_motion_events(inputBuffer);

    // handle input key events.
    for (auto i = 0; i < inputBuffer->keyEventsCount; i++) {
        auto &keyEvent = inputBuffer->keyEvents[i];
        if (keyEvent.action == AKEY_EVENT_ACTION_DOWN) {
            aout << "Key Down - Equipping Legendary Gear!" << std::endl;
            player_->equipItem(LegendaryItems::createCreatorsBlessing());
            player_->equipItem(LegendaryItems::createHeavenBastion());
        }
    }
    // clear the key input count too.
    android_app_clear_key_events(inputBuffer);
}
