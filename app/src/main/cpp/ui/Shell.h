#pragma once
// The in-engine game shell (BUILD_ORDER step 15): what MainActivity.kt does on the phone, in C++, so a
// platform with no Kotlin (the PC) has the whole game: the title screen and save slots, the creator, the
// HUD, the menus over the world (a stack of Screens), the story's dialogue, what E does in the world,
// autosave, the settings, and the test modes.
//
// Screens are immediate mode (UiKit.h): each frame the top one's draw() lays itself out and acts on
// clicks. They call the Renderer directly, as the Kotlin screens call it through main.cpp's JNI functions
// (a JNI function's body is the call to make). New screens: a class in ui/screens/, a make...() in
// Screens.h.
//
// What only the platform can do (files, quitting, the window) comes through Platform.
#include "Bindings.h"
#include "UiKit.h"
#include "Sound.h"
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

class Renderer;

namespace ui {

class Shell;

class Screen {
public:
    virtual ~Screen() = default;
    virtual const char* name() const = 0;
    virtual void draw(Ui& ui, Shell& sh) = 0;
    // Menus freeze the battle behind them (MainActivity.switchUI: only the HUD, dialogue and the creator run it).
    virtual bool pausesWorld() const { return true; }
    // The HUD stays drawn under it (a small window over the game) or not (a full menu).
    virtual bool showsHud() const { return false; }
    // Esc / the pad's B: true closes it (the default); false if it dealt with the key itself.
    virtual bool onBack(Shell&) { return true; }
    // Called each frame before draw() even when not on top (rarely needed).
    virtual void tick(Shell&, float) {}
};

// What the platform does for the shell.
class Platform {
public:
    virtual ~Platform() = default;
    // Small files kept between runs (the PC: %APPDATA%\Rifts\<key>.txt). "" if none.
    virtual std::string load(const std::string& key) = 0;
    virtual void store(const std::string& key, const std::string& value) = 0;
    virtual bool has(const std::string& key) = 0;
    virtual long long storedAt(const std::string& key) = 0;   // seconds since 1970, 0 if never
    virtual void quit() = 0;
    // A fresh copy of the game with these arguments, this one closing (test modes run once per launch).
    virtual void relaunch(const std::string& args) = 0;
    virtual void setFullscreen(bool on) = 0;
    virtual bool fullscreen() = 0;
    // The PC's own graphics settings (the world's framebuffer): MSAA samples, render scale, vsync, frame cap.
    virtual void applyDisplay(int msaa, float scale, int vsync, int fpsCap) = 0;
    virtual std::string platformName() { return "PC"; }
    // The engine's screen positions (damage numbers, nameplates) are in its framebuffer's pixels: this
    // many window pixels to one of them (the render scale's inverse).
    virtual float sceneToWindow() { return 1.0f; }
    // The mixer (Sound.h); null: silent.
    virtual AudioOut* audio() { return nullptr; }
};

// Keys the platform passes on as actions (keyboard and pad), for screens that want them.
enum class Key { NONE, BACK, MENU, INVENTORY, CHARACTER, SKILLS, JOURNAL, MAP, CONFIRM, USE };

struct TestMode {
    std::string name, about;
    std::string skip = "mary_thread", quest;   // TestMode.ACT1_DONE
    int place = 3; float x = 0, z = 0; int town = 0;
    std::string hint;
    std::function<void(Shell&)> then;
};
struct TestGroup { std::string name, about; std::vector<TestMode> modes; };
std::vector<TestGroup> testGroups();   // TestModes.cpp (MainActivity.testGroups)

class Shell {
public:
    Shell(Renderer& r, Platform& p, AAssetManager* am);
    ~Shell();
    Renderer& r;
    Platform& plat;
    Ui ui;

    // Each frame, after the world is drawn: the HUD, the screens, dialogue, toasts. dt in seconds.
    void frame(int w, int h, float dt, const Input& in);
    double time = 0;   // seconds since start
    float dt = 0;

    // --- the screens over the world
    void push(std::unique_ptr<Screen> s);
    void pop();                 // the top one closes
    void replace(std::unique_ptr<Screen> s);
    void closeAll();            // back to the game (or the title, before a game)
    Screen* top() const { return stack_.empty() ? nullptr : stack_.back().get(); }
    bool screenOpen(const char* name) const;
    // A key the platform passes on (Esc, I, C, K, J, M...). True if the shell used it.
    bool key(Key k);

    // --- where the game is
    enum class Phase { TITLE, CREATOR, GAME } phase = Phase::TITLE;
    bool inGame() const { return phase == Phase::GAME; }
    // The world takes the keyboard and mouse (moving, attacking): in a game, no menu, no talk, no modal.
    bool worldInput() const;
    bool engineReady() const;

    // --- the story's dialogue (CampDialogue.kt)
    void openTalk(int npc);
    void choose(int option);
    bool talking() const { return talkingTo_ >= 0; }
    void closeTalk();
    // E in the world (ActionButton.kt): talk, mine, build, loot... what's in reach.
    void interact();
    std::string interactLabel() const;   // "" when nothing's in reach

    // --- saves (SaveSlots.kt): three slots and the account, as files through Platform
    static constexpr int kSlots = 3;
    int activeSlot = 1;
    bool savesOff = false;   // test runs save nothing
    bool slotUsed(int slot);
    std::string slotDescribe(int slot);
    void saveGame(bool quiet);
    void continueGame(int slot);
    void newGame(int slot);     // the creator, for this slot
    void creatorDone(const std::string& name);   // the creator's BEGIN
    void creatorCancelled();
    void quitToTitle();

    // --- settings ("rifts_settings" on the phone; a settings file here)
    int setting(const std::string& key, int def) const;
    void setSetting(const std::string& key, int v);
    void applySettings();       // to the engine and the platform
    void saveSettings();
    Bindings keys;              // what each key and button does
    void saveBindings();        // after the controls page changed one

    // --- test modes (MainActivity.startTestMode)
    std::vector<TestGroup> groups;
    void startTest(const TestMode& m);
    const TestMode* findTest(const std::string& name) const;
    const TestMode* currentTest() const { return test_; }
    bool testReadyNow() const { return testRun_ == TestRun::IN; }
    double testInAt() const { return testInAt_; }
    std::string relaunchArgs;   // what a relaunch for another test keeps (assets, gender)
    int testGender = 0;

    // --- small things
    void toast(const std::string& msg, float secs = 3.0f) { ui.toast(msg, secs); }
    // A named sound effect (Sfx.play): "blip", "coin", "menu_open", ...
    void sfx(const std::string& name) { if (sound_) sound_->play(name); }
    bool showFps = false;
    float fps = 0;
    bool hudHidden = false;   // F2 / photo mode
    bool hudBoxes = false;    // F4: the HUD's containers outlined (Hud.cpp)

    // Asset icons for items / skills (ui/icons/<slug>.png): "" when there is none.
    std::string itemIcon(const std::string& itemName);

private:
    void drawHud();
    void drawDialogue();
    void pollEngine();
    void stepTest();
    void syncPause();
    std::vector<std::unique_ptr<Screen>> stack_;
    std::unique_ptr<Sound> sound_;
    // CutIn.kt: an ultimate's white flash and its name swept across on the plaque (Simulation::cineCue).
    void drawCutIn(float W, float H);
    // Cinematic.kt: film bars while a scene with camera shots is read, the HUD giving way, the engine's fades.
    void drawFilm(float W, float H);
    bool townOn_ = false, townPending_ = false; double townPendingUntil_ = 0;
    // RewardBanner (QuestRewards.kt): a finished daily or weekly task, a chest, a freed camp, a legendary;
    // queued, one at a time (Banner.cpp). Rows "kind|title|reward;reward".
    struct Banner { int kind = 0; std::string title; std::vector<std::string> pays; };
    std::vector<Banner> banners_;
    double bannerAt_ = -100; float bannerSpin_ = 0;
    struct Spark { float x, y, vx, vy, life, size; };
    std::vector<Spark> sparks_;
    Texture glowTex_, rayTex_;
    const Texture& glowTexture();
    int freshShown_ = 0; double freshAt_ = -1;   // new pieces in the pack (the same)
    int draftShown_ = 0; double draftAt_ = -1;   // points spent but not committed (polled twice a second)
    void drawBanner(float W, float H);
    // TutorialView.kt (Lesson.cpp): the lesson panel, the tips as controls are given, the beat on what to use.
    struct Tip { std::string title, line, icon; };
    std::vector<Tip> tips_;
    Tip tip_;
    double tipUntil_ = 0, lessonPopAt_ = -100;
    double fateNext_ = 0;   // when to look for a boss awaiting your verdict (Renderer::pendingFate)
    std::string fateFull_;  // generals who could make room in a full Collar Room ("a,b"), asked next frame
    void showFate(const std::string& pending);
    int lessonShown_ = -1, pulseWhat_ = 0;
    void introduce(int gained);
    void drawLesson(Rect box, bool visible);
    float pulseScale(int what) const;
public:
    void addBanner(const std::string& row);   // (public for the scripts' banner verb)
    int lessonDebug = -1;                     // scripts: a lesson word shown in place of the engine's (-1: the engine's)
    void introduceForTest(int bits) { introduce(bits); }
private:
public:
    // The town view (MainActivity.setTownViewShown): the settlement from above, Caesar III's corner-on view.
    // Click a plot to build; left-drag pans, the wheel zooms, ROTATE turns a quarter. Off by itself in a
    // fight or a scene, or off the town's ground.
    bool townView() const { return townOn_; }
    void setTownView(bool on);
    void openTownView();   // from the HQ's SETTLEMENT: up now if on the town's ground, else the trip first
private:
    float bars_ = 0.0f;
    std::string cutName_; double cutAt_ = -100, flashAt_ = -100; float flashA_ = 0, flashDur_ = 0.4f;
    bool menuUp_ = false;   // a screen over the game (menu_open / menu_close)
    std::vector<std::unique_ptr<Screen>> dead_;   // closed this frame (deleted at its end: a screen may close itself)
    std::map<std::string, int> settings_;
    int talkingTo_ = -1;
    std::vector<std::string> reply_;
public:
    void drawApprovals(float dt);
    std::vector<std::pair<std::string, std::string>> approvals_;   // who made what of your last answer, and its colour's letter
    float approvalsT_ = 0.0f;                                       // seconds left of it
    const std::vector<std::string>& saying() const { return reply_; }
    void answer(const std::string& with);   // a script's: the answer with that in it, else the first
private:
    enum class TestRun { NONE, WAIT_READY, SETTLE, IN } testRun_ = TestRun::NONE;
    const TestMode* test_ = nullptr;
    double testClock_ = 0, testInAt_ = 0;
    bool slowSaid_ = false;
    double fpsT0_ = 0; int fpsFrames_ = 0;
    double savedMarkAt_ = -10;
    bool lastPaused_ = false;
    int unlocked_ = -1;
    bool potionAsked_ = false;              // the first potion's prompt has come up
    std::string fightWas_;                  // the story fight last frame
    std::map<std::string, std::string> iconCache_;
};

}  // namespace ui
