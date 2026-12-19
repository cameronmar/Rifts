// Rifts on the PC (BUILD_ORDER steps 14 and 15): the same engine as the phone, in an SDL3 window, with the
// in-engine UI (app/src/main/cpp/ui: the title screen, saves, the HUD, the menus) where the phone has its
// Kotlin screens. This file is the platform: the window, the keyboard / mouse / controller, files, the
// frame's pacing, and a script runner for unattended checks.
//
//   rifts_pc.exe                         the title screen (PLAY, CONTINUE, SETTINGS, TEST MODES)
//   rifts_pc.exe --test "Magic: fire"    straight into a test
//   rifts_pc.exe --list                  prints the tests
//   --assets DIR  --size 1600x900  --fullscreen  --gender 1
//   --msaa N  --scale F  --vsync 0|1|-1  --fps N     (override the settings, for measuring)
//   --script "6:spell 1;8:shot a.bmp;9:quit"   (seconds after the test is in: spell N, attack, heavy,
//        move dx dy, stop, dodge, roll, view N, live CMD, shot FILE, choose N, use, open SCREEN,
//        click FX FY, key NAME, gfx N, msaa N, scale F, vsync N, quit)
#include <set>
#include <climits>
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>   // WinMain for a windowed program
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/stat.h>
#include <vector>

#include <game-activity/native_app_glue/android_native_app_glue.h>
#include "Renderer.h"
#include "SkeletalModel.h"
#include "AndroidOut.h"
#include "ui/Shell.h"
#include "pc_audio.h"
#include "ui/Screens.h"

// pc_platform.cpp (Win32, kept out of this file so <windows.h> stays away from the engine's headers)
bool pcStartProcess(const std::string& commandLine);
unsigned long pcProcessId();
void pcWaitForProcess(unsigned long pid, int ms);
bool pcIsDir(const std::string& path);
std::string pcExePath();
void pcRaisePriority();
// pc_gl_native.cpp or pc_gl_angle.cpp
void pcGlNativeSetup(int msaaSamples);
void pcGlNativeSetWindow(SDL_Window* w);
void pcSetMsaa(int samples);
void pcSetRenderScale(float scale);
float pcRenderScale();
float pcSceneScale();
void pcBeginFrame();
void pcEndScene();
void pcSetVsync(int mode);
int pcVsync();
const char* pcGlBackend();

namespace {

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}

// ---------------------------------------------------------------- what the shell asks of the PC
struct App;

class PcPlatform : public ui::Platform {
public:
    App* app = nullptr;
    std::string dir;   // %APPDATA%\Rifts
    // Command-line overrides of the display settings (-1/-2: none), for measuring.
    int msaaArg = -1, vsyncArg = -2, fpsArg = -2; float scaleArg = -1;

    std::string path(const std::string& key) const { return dir + "/" + key + ".txt"; }
    std::string load(const std::string& key) override {
        std::ifstream f(path(key), std::ios::binary);
        if (!f) return "";
        std::stringstream ss; ss << f.rdbuf();
        return ss.str();
    }
    void store(const std::string& key, const std::string& value) override {
        // Written beside, then moved over: a crash mid-write never leaves half a save.
        std::string tmp = path(key) + ".new";
        { std::ofstream f(tmp, std::ios::binary | std::ios::trunc); if (!f) { aout << "SAVE: can't write " << tmp << std::endl; return; } f << value; }
        std::error_code ec;
        std::filesystem::rename(tmp, path(key), ec);
        if (ec) aout << "SAVE: can't replace " << path(key) << ": " << ec.message() << std::endl;
    }
    bool has(const std::string& key) override { std::error_code ec; return std::filesystem::exists(path(key), ec); }
    long long storedAt(const std::string& key) override {
        struct _stat64 st{};
        return _stat64(path(key).c_str(), &st) == 0 ? (long long) st.st_mtime : 0;
    }
    void quit() override { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }
    void relaunch(const std::string& args) override;
    void setFullscreen(bool on) override;
    bool fullscreen() override;
    void applyDisplay(int msaa, float scale, int vsync, int fpsCap) override;
    float sceneToWindow() override { return 1.0f / pcSceneScale(); }
    ui::AudioOut* audio() override { return pcaudio::out(); }
};

// ---------------------------------------------------------------- the app
struct App {
    SDL_Window* window = nullptr;
    Renderer* renderer = nullptr;
    ui::Shell* shell = nullptr;
    PcPlatform platform;
    android_app glue{};
    ANativeActivity activity{};
    float density = 1.0f;
    std::string exePath, assetsArg, startTestName;
    int gender = 0;

    // Vsync off, frames paced here to the screen's rate (or --fps): the GPU still works ahead, which
    // vsync on this driver stops (CPU and GPU took turns: ~45 fps where 60 fits).
    int fpsCap = -1;   // -1: the screen's refresh rate; 0: none
    double nextFrame = 0;
    void paceFrame() {
        int cap = fpsCap;
        if (cap < 0) {
            const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window));
            cap = dm && dm->refresh_rate > 1 ? (int) (dm->refresh_rate + 0.5f) : 60;
        }
        if (cap <= 0 || pcVsync() != 0) { nextFrame = 0; return; }
        double period = 1.0 / cap, t = SDL_GetTicksNS() / 1e9;
        if (nextFrame > t) { SDL_DelayPrecise((Uint64) ((nextFrame - t) * 1e9)); t = nextFrame; }
        nextFrame = (nextFrame > 0 && t - nextFrame < period) ? nextFrame + period : t + period;
    }

    // input
    std::set<int> held;                // the keys and buttons down now (ui::code)
    int swallow = 0;                   // just given to the controls page: its letting go isn't a press's end
    bool heavyUp = false;              // the heavy button was let go before the blow was ready
    float wheelRest = 0;
    float lastMoveX = 0, lastMoveY = 0;
    double attackDownAt = -1;
    bool lookDragging = false, townDragging = false;
    // The look drag the engine is given: the mouse's (or the stick's) moves at the player's speed, and up and
    // down turned over - the engine's is a finger's (down looks up), a mouse's down looks down. Not in the
    // character creator, where the drag turns the figure.
    float lookX = 0, lookY = 0;
    void lookBy(const char* speedKey, float dx, float dy, float& x, float& y) {
        bool game = shell->phase != ui::Shell::Phase::CREATOR;
        float k = game ? std::clamp(shell->setting(speedKey, 100), 20, 300) / 100.0f : 1.0f;
        x += dx * k;
        y += dy * k * (game && !shell->setting("invertlook", 0) ? -1.0f : 1.0f);
    }
    SDL_Gamepad* pad = nullptr;
    bool padLook = false; float padLookX = 0, padLookY = 0;
    ui::Input in;            // for the UI, gathered between frames
    float mouseX = -1, mouseY = -1;
    bool mouseDown = false;
    std::vector<std::pair<float, float>> fakeClicks;   // script: click at (window px)

    // script
    struct Step { double at; std::string what; bool done = false; };
    std::vector<Step> script;
    std::string pendingShot;
    int recLeft = 0, recIdx = 0; std::string recDir;   // "rec SECONDS DIR": every frame saved, the world at 30 fps

    double now() const { return SDL_GetTicks() / 1000.0; }
    bool world() const { return shell && shell->worldInput(); }

    std::vector<std::string> talkWith;
    double talkNext = 0, playShot = 0, usedAt = 0;
    int talkShots = 0;
    std::string lastLine;
    void runTalk() {
        if (talkWith.empty() || !shell) return;
        char name[16];
        auto snap = [&] { snprintf(name, sizeof name, "y%03d.bmp", talkShots++); pendingShot = name; aout << "PLAY: picture " << name << std::endl; };
        if (shell->talking() && shell->saying().size() > 1) {
            if (shell->saying()[1] != lastLine) { lastLine = shell->saying()[1]; talkNext = shell->time + 1.3; }
            if (shell->time > talkNext - 0.4 && playShot < talkNext) { playShot = talkNext; snap(); }
            if (shell->time < talkNext) return;
            std::string with;
            for (auto& a : talkWith) for (size_t i = 2; i < shell->saying().size(); i++) if (a.size() > 1 && shell->saying()[i].find(a) != std::string::npos) with = a;
            lastLine.clear();
            playShot = 0;
            shell->answer(with);
            return;
        }
        if (shell->time > playShot + 4) { playShot = shell->time; snap(); }
        auto f = split(renderer->interactTarget(), '|');
        if (f.size() >= 4 && f[0] != "0" && f[1] == "1" && shell->time > usedAt + 3 &&
            (renderer->pcHud_.objective.find("Talk to") == 0 || renderer->pcHud_.objective.find("Return to") == 0)) { usedAt = shell->time; shell->interact(); }
    }
    double scriptBase = -1;   // no test: the script's clock starts with the title screen
    void runScript() {
        if (!shell) return;
        runTalk();
        double t;
        if (shell->testReadyNow()) t = shell->time - shell->testInAt();
        else if (startTestName.empty() && scriptBase >= 0) t = shell->time - scriptBase;
        else return;
        for (auto& s : script) {
            if (s.done || t < s.at) continue;
            s.done = true;
            auto w = split(s.what, ' ');
            const std::string& verb = w[0];
            aout << "SCRIPT: " << s.what << std::endl;
            if (verb == "spell" && w.size() > 1) renderer->handleSpell(std::max(0, atoi(w[1].c_str()) - 1));
            else if (verb == "attack") { renderer->handleAttackHold(true); renderer->handleAttackHold(false); renderer->handleAttack(false, 120); }
            else if (verb == "heavy") { renderer->handleAttackHold(true); renderer->handleAttackHold(false); renderer->handleAttack(true, 800); }
            else if (verb == "move" && w.size() > 2) renderer->handleMove((float) atof(w[1].c_str()), (float) atof(w[2].c_str()));
            else if (verb == "stop") renderer->handleMove(0, 0);
            else if (verb == "zoom" && w.size() > 1) Renderer::debugCamZoom_.store(std::clamp((float) atof(w[1].c_str()), 0.1f, 1.0f));   // as the wheel: 0.1 close .. 1 far
            else if (verb == "guard" && w.size() > 1) Renderer::pcGuard_.store(w[1] != "0");   // F held / let go
            else if (verb == "dodge") renderer->handleDodge();
            else if (verb == "hudboxes" && w.size() > 1 && shell) shell->hudBoxes = w[1] != "0";
            else if (verb == "town" && w.size() > 1 && shell) shell->setTownView(w[1] != "0");   // TOWN VIEW / WALK
            else if (verb == "rotate") Renderer::townTurns_.fetch_add(1);
            else if (verb == "lesson" && w.size() > 1 && shell) shell->lessonDebug = atoi(w[1].c_str());   // a tutorialShown word, -1 off
            else if (verb == "tip" && w.size() > 1 && shell) shell->introduceForTest(atoi(w[1].c_str()));    // HudUnlock bits
            else if (verb == "banner" && shell) {   // banner kind|title|reward,reward (commas: the script splits on ;)
                std::string row = s.what.substr(7);
                for (auto& c : row) if (c == ',') c = ';';
                shell->addBanner(row);
            }
            else if (verb == "roll") renderer->handleRoll();
            else if (verb == "heal") renderer->handleHeal();
            else if (verb == "look" && w.size() > 2) {   // look DX DY: the right button held, the mouse moved by that much
                int ww, wh; SDL_GetWindowSizeInPixels(window, &ww, &wh);
                float x = ww * 0.5f, y = wh * 0.5f;
                renderer->queueLook(0, 1, x, y);
                for (int i = 0; i < 10; i++) { lookBy("lookspeed", (float) atof(w[1].c_str()) / 10, (float) atof(w[2].c_str()) / 10, x, y); renderer->queueLook(1, 1, x, y); }
                renderer->queueLook(2, 1, x, y);
            }
            else if ((verb == "mdown" || verb == "mup") && w.size() > 1) onMouseButton(atoi(w[1].c_str()), verb == "mdown", mouseX, mouseY);   // a mouse button (4, 5: the side ones)
            else if ((verb == "pdown" || verb == "pup") && w.size() > 1) onPadButton((SDL_GamepadButton) atoi(w[1].c_str()), verb == "pdown");   // a controller's
            else if ((verb == "tdown" || verb == "tup") && w.size() > 1) onTrigger(atoi(w[1].c_str()), verb == "tdown");   // a trigger (0 left, 1 right)
            else if (verb == "wheel" && w.size() > 1) onWheel((float) atof(w[1].c_str()));
            else if (verb == "spin" && w.size() > 1) Renderer::debugSpin_.store((float) atof(w[1].c_str()));   // the close views turn, degrees a second
            else if (verb == "view" && w.size() > 1) Renderer::cameraView_.store(std::clamp(atoi(w[1].c_str()), 0, 2));
            else if (verb == "live") aout << "TEST: live -> " << renderer->debugLive(s.what.substr(5)) << std::endl;
            else if (verb == "shot" && w.size() > 1) pendingShot = w[1];
            else if (verb == "rec" && w.size() > 2) { recLeft = (int) (atof(w[1].c_str()) * 30); recIdx = 0; recDir = w[2]; Renderer::debugFixedDt_.store(1.0f / 30.0f); aout << "PC: recording " << recLeft << " frames to " << recDir << std::endl; }
            else if (verb == "choose" && w.size() > 1) shell->choose(atoi(w[1].c_str()) - 1);
            else if (verb == "talk") {   // "talk a|b|c": from now on the talking goes by itself, with those answers where they're offered, a picture of each line and one every 4 s
                talkWith = split(s.what.substr(4) + "|", '|'); talkNext = shell->time + 1.3;
            }
            else if (verb == "answer") shell->answer(s.what.size() > 7 ? s.what.substr(7) : "");   // the answer with that in it if it's offered, else the first
            else if (verb == "use") shell->interact();
            else if (verb == "continue") { shell->savesOff = true; shell->continueGame(w.size() > 1 ? atoi(w[1].c_str()) : 1); }   // a save, never written back
            else if (verb == "newgame") { shell->savesOff = true; shell->newGame(w.size() > 1 ? atoi(w[1].c_str()) : 3); }   // (checks: never saved)
            else if (verb == "open" && w.size() > 1) open(w[1]);
            else if (verb == "key" && w.size() > 1) namedKey(w[1]);
            else if ((verb == "keydown" || verb == "keyup") && w.size() > 1) {   // a real key, through onKey (keydown f, keyup f)
                SDL_Scancode sc = SDL_GetScancodeFromName(w[1].c_str());
                if (sc != SDL_SCANCODE_UNKNOWN) onKey(sc, verb == "keydown", false);
            }
            else if (verb == "click" && w.size() > 2) {
                int ww, wh; SDL_GetWindowSizeInPixels(window, &ww, &wh);
                fakeClicks.emplace_back((float) atof(w[1].c_str()) * ww, (float) atof(w[2].c_str()) * wh);
            }
            else if (verb == "vsync" && w.size() > 1) pcSetVsync(atoi(w[1].c_str()));
            else if (verb == "msaa" && w.size() > 1) pcSetMsaa(atoi(w[1].c_str()));
            else if (verb == "set" && w.size() > 2) { shell->setSetting(w[1], atoi(w[2].c_str())); shell->applySettings(); }   // a setting, this run only
            else if (verb == "scale" && w.size() > 1) pcSetRenderScale((float) atof(w[1].c_str()));
            else if (verb == "gfx" && w.size() > 1) Renderer::debugGfxOff_.store(atoi(w[1].c_str()));   // the phone's --ei gfx bits
            else if (verb == "quit") platform.quit();
        }
    }
    // script: a screen by name, for pictures of it
    void open(const std::string& n) {
        using namespace ui;
        std::unique_ptr<Screen> s;
        if (n == "pause") s = makePause(); else if (n == "controls") s = makeControls(); else if (n == "settings") s = makeSettings(); else if (n == "inventory") s = makeInventory();
        else if (n == "character") s = makeCharacter(); else if (n == "skills") s = makeSkills(); else if (n == "journal") s = makeJournal();
        else if (n == "map") s = makeMap(); else if (n == "smithy") s = makeSmithy(); else if (n == "forge") s = makeForge();
        else if (n == "rankup") s = makeRankUp(); else if (n == "counter") s = makeCounter(); else if (n == "hq") s = makeHq();
        else if (n == "territory") s = makeTerritory(); else if (n == "research") s = makeResearch(); else if (n == "board") s = makeBoard();
        else if (n == "dungeons") s = makeDungeons(false); else if (n == "rifts") s = makeDungeons(true); else if (n == "shop") s = makeShop(1); else if (n == "gems") s = makeGemShop(); else if (n == "brew") s = makeBrew();
        else if (n == "cards") s = makeEnemyCards(1, 0); else if (n == "style") s = makeFightingStyle(); else if (n == "death") s = makeDeath();
        else if (n == "loot") s = makeLoot(); else if (n == "building") s = makeBuilding(std::max(0, renderer->nearbyTownPlot()));
        else if (n == "close") { shell->closeAll(); return; }
        if (s) shell->push(std::move(s)); else aout << "SCRIPT: no screen " << n << std::endl;
    }
    void namedKey(const std::string& k) {
        using ui::Key;
        if (k == "esc") shell->key(Key::MENU); else if (k == "i") shell->key(Key::INVENTORY); else if (k == "c") shell->key(Key::CHARACTER);
        else if (k == "k") shell->key(Key::SKILLS); else if (k == "j") shell->key(Key::JOURNAL); else if (k == "m") shell->key(Key::MAP);
        else if (k == "e") shell->key(Key::USE);
    }

    // ------------------------------------------------ input
    void updateMove() {
        // (the town view hides the phone's stick: no walking while up there)
        if (!world() || shell->townView()) { if (lastMoveX != 0 || lastMoveY != 0) { renderer->handleMove(0, 0); lastMoveX = lastMoveY = 0; } return; }
        float x = 0, y = 0;
        using ui::Act;
        if (heldAct(Act::MOVE_UP)) y -= 1;
        if (heldAct(Act::MOVE_DOWN)) y += 1;
        if (heldAct(Act::MOVE_LEFT)) x -= 1;
        if (heldAct(Act::MOVE_RIGHT)) x += 1;
        if (x != 0 && y != 0) { x *= 0.7071f; y *= 0.7071f; }
        if (pad) {
            float px = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, py = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
            float len = std::sqrt(px * px + py * py);
            if (len > 0.2f) { float k = std::min(1.0f, (len - 0.2f) / 0.8f) / len; x = px * k; y = py * k; }
        }
        if (x != lastMoveX || y != lastMoveY) { renderer->handleMove(x, y); lastMoveX = x; lastMoveY = y; }
    }
    // In the menus the left stick steps the focus too: a push, then a step every 0.22 s while held.
    double padNavAt = 0; int padNavDir = 0;
    void padMenuStep() {
        if (!pad || world()) { padNavDir = 0; return; }
        float px = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, py = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
        int dir = 0;
        if (std::fabs(px) > 0.6f || std::fabs(py) > 0.6f) dir = std::fabs(px) > std::fabs(py) ? (px > 0 ? 2 : 4) : (py > 0 ? 3 : 1);
        bool step = false;
        if (dir && dir != padNavDir) { step = true; padNavAt = now() + 0.35; }        // a push: one step, then a wait
        else if (dir && now() >= padNavAt) { step = true; padNavAt = now() + 0.18; }  // held: it repeats
        if (step) { if (dir == 1) in.up = true; else if (dir == 3) in.downKey = true; else if (dir == 2) in.right = true; else in.left = true; }
        padNavDir = dir;
    }
    void padLookStep(float dt) {
        if (!pad) return;
        float rx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f, ry = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
        bool active = (std::fabs(rx) > 0.2f || std::fabs(ry) > 0.2f) && (world() || (shell && shell->talking()));
        int w, h; SDL_GetWindowSizeInPixels(window, &w, &h);
        // The right stick drags a finger the phone way (queueLook), from the middle of the screen.
        if (active && !padLook) { padLook = true; padLookX = w * 0.6f; padLookY = h * 0.5f; renderer->queueLook(0, 9, padLookX, padLookY); }
        if (active) { lookBy("padspeed", rx * 900.0f * dt * density, ry * 600.0f * dt * density, padLookX, padLookY); renderer->queueLook(1, 9, padLookX, padLookY); }
        if (!active && padLook) { padLook = false; renderer->queueLook(2, 9, padLookX, padLookY); }
    }
    void attackDown() { heavyUp = false; renderer->handleAttackHold(true); attackDownAt = now(); }
    void attackUp() {
        heavyUp = false;
        if (attackDownAt < 0) return;
        long long ms = (long long) ((now() - attackDownAt) * 1000.0);
        renderer->handleAttackHold(false); renderer->handleAttack(ms > 500, ms);
        attackDownAt = -1;
    }
    void spell(int i) { if (world()) renderer->handleSpell(i); }
    // --- what a key or button does (Bindings.h)
    bool heldAct(ui::Act a) const {
        for (int s = 0; s < ui::Bindings::kSlots; s++) if (held.count(shell->keys.get(a, s))) return true;
        return false;
    }
    void zoomBy(float steps) {   // + closer
        if (!world()) return;
        if (shell->townView()) renderer->townZoomBy(std::pow(0.88f, steps));   // the phone's pinch
        else Renderer::debugCamZoom_.store(std::clamp(Renderer::debugCamZoom_.load() - steps * 0.08f, 0.1f, 1.0f));
    }
    void press(ui::Act a, int c) {
        using ui::Act; using ui::Key;
        switch (a) {   // the menus' keys work over a menu too (the same one closes it)
            case Act::INVENTORY: if (shell->key(Key::INVENTORY)) return; break;
            case Act::CHARACTER: if (shell->key(Key::CHARACTER)) return; break;
            case Act::SKILLS: if (shell->key(Key::SKILLS)) return; break;
            case Act::JOURNAL: if (shell->key(Key::JOURNAL)) return; break;
            case Act::MAP: if (shell->key(Key::MAP)) return; break;
            default: break;
        }
        if (a == Act::LOOK) {
            if ((world() || shell->talking()) && !lookDragging) startLook();
            return;
        }
        if (shell->talking() && !shell->top()) {
            if (a == Act::USE) in.enter = true;   // the first answer / Continue
            return;
        }
        if (!world()) return;
        const bool overHud = ui::code::mouse(c) && shell->ui.overWidget;
        switch (a) {
            case Act::ATTACK: if (!overHud && !shell->townView()) attackDown(); break;
            case Act::HEAVY: if (!overHud && !shell->townView() && attackDownAt < 0) attackDown(); break;
            case Act::GUARD: Renderer::pressGuard(true); break;   // pressed in time, a perfect parry; held, a guard (Simulation::guardTakes)
            case Act::ROLL: renderer->handleRoll(); break;
            case Act::DODGE: renderer->handleDodge(); break;
            case Act::TARGET: targetDownAt = now(); break;   // (on the lift: held, it lets go of the lock)
            case Act::HEAL: renderer->handleHeal(); break;
            case Act::SKILL1: case Act::SKILL2: case Act::SKILL3: case Act::SKILL4: spell((int) a - (int) Act::SKILL1); break;
            case Act::ULT1: spell(4); break;
            case Act::ULT2: spell(5); break;
            case Act::USE: shell->interact(); break;
            case Act::ZOOM_IN: zoomBy(1); break;
            case Act::ZOOM_OUT: zoomBy(-1); break;
            case Act::VIEW: {
                int v = (Renderer::cameraView_.load() + 1) % 3;
                Renderer::cameraView_.store(v); shell->setSetting("camview", v); shell->saveSettings();
                break;
            }
            default: break;
        }
    }
    void release(ui::Act a) {
        using ui::Act;
        if (a == Act::ATTACK) attackUp();
        else if (a == Act::HEAVY) { if (attackDownAt >= 0) { if (now() - attackDownAt >= kHeavy) attackUp(); else heavyUp = true; } }
        else if (a == Act::GUARD) Renderer::pcGuard_.store(false);
        else if (a == Act::TARGET && targetDownAt >= 0) { if (now() - targetDownAt < 0.4) renderer->handleSwitchTarget(); else renderer->handleUnlockTarget(); targetDownAt = -1; }
        else if (a == Act::LOOK) stopLook();
    }
    // The heavy button tapped: the wind-up still takes as long as holding the attack does.
    static constexpr double kHeavy = 0.55;
    double targetDownAt = -1;   // the target button's press
    void heavyStep() { if (heavyUp && attackDownAt >= 0 && now() - attackDownAt >= kHeavy) attackUp(); }
    void startLook() { renderer->queueLook(0, 1, mouseX, mouseY); lookDragging = true; lookX = mouseX; lookY = mouseY; }
    void stopLook() { if (lookDragging) { renderer->queueLook(2, 1, lookX, lookY); lookDragging = false; } }
    void act(int c, bool down) {
        if (down) held.insert(c); else held.erase(c);
        for (int a = 0; a < (int) ui::Act::COUNT; a++) {
            if (!shell->keys.has((ui::Act) a, c)) continue;
            if (down) press((ui::Act) a, c);
            else if (!heldAct((ui::Act) a)) release((ui::Act) a);
            break;
        }
    }
    // The controls page is waiting for a button: this one is it. True: used up.
    bool taken(int c, bool down) {
        if (!down) { if (c != swallow) return false; swallow = 0; return true; }
        auto& b = shell->keys;
        if (!b.isWaiting()) return false;
        if (!shell->top() || std::string(shell->top()->name()) != "controls") { b.cancel(); return false; }
        swallow = c;
        if (b.take(c)) shell->saveBindings();
        return true;
    }
    void releaseAll() { auto was = held; for (int c : was) act(c, false); }   // the window lost the keyboard, or the pad went

    void onMouseButton(int button, bool down, float x, float y) {
        mouseX = x; mouseY = y;
        const int c = ui::code::MOUSE + button;
        if (taken(c, down)) return;
        shell->keys.onPad = false;
        if (button == SDL_BUTTON_LEFT) {
            mouseDown = down;
            if (down) in.pressed = true; else in.released = true;
            if (shell->townView() || townDragging) {
                // The town view: the left button is the phone's finger (drag pans, a click picks a plot).
                if (down && world() && !shell->ui.overWidget) { renderer->queueLook(0, 0, x, y); townDragging = true; }
                if (!down && townDragging) { renderer->queueLook(2, 0, x, y); townDragging = false; }
                return;
            }
        } else if (button == SDL_BUTTON_RIGHT) {
            if (down) in.rightPressed = true;
            if (shell->phase == ui::Shell::Phase::CREATOR) { if (down) startLook(); else stopLook(); return; }   // it turns the figure
        }
        act(c, down);
    }
    void onWheel(float y) {
        if (y == 0) return;
        const int c = y > 0 ? ui::code::WHEEL_UP : ui::code::WHEEL_DOWN;
        if (shell->keys.isWaiting() && taken(c, true)) { swallow = 0; return; }
        if (!world()) { in.wheel += y; return; }
        if (shell->keys.has(ui::Act::ZOOM_IN, c)) { zoomBy(std::fabs(y)); return; }
        if (shell->keys.has(ui::Act::ZOOM_OUT, c)) { zoomBy(-std::fabs(y)); return; }
        wheelRest += y;   // (a smooth wheel's small turns add up to a click)
        while (std::fabs(wheelRest) >= 1.0f) { wheelRest -= wheelRest > 0 ? 1.0f : -1.0f; act(c, true); act(c, false); }
    }
    // The triggers are axes: past half is a press, back under a third lets go.
    bool trigger[2] = {};
    void onTrigger(int i, bool down) { trigger[i] = down; onPadCode(i ? ui::code::PAD_RT : ui::code::PAD_LT, down); }
    void padTriggerStep() {
        if (!pad) return;
        const SDL_GamepadAxis ax[2] = {SDL_GAMEPAD_AXIS_LEFT_TRIGGER, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER};
        for (int i = 0; i < 2; i++) {
            float v = SDL_GetGamepadAxis(pad, ax[i]) / 32767.0f;
            if (!trigger[i] && v > 0.5f) onTrigger(i, true); else if (trigger[i] && v < 0.33f) onTrigger(i, false);
        }
    }
    void onPadCode(int c, bool down) {
        if (taken(c, down)) return;
        shell->keys.onPad = true;
        if (down && !world()) return;   // the menus have their own (onPadButton)
        act(c, down);
    }
    void toggleFullscreen() { platform.setFullscreen(!platform.fullscreen()); }

    void onKey(SDL_Scancode sc, bool down, bool repeat) {
        if (repeat && shell->keys.isWaiting()) return;
        if (taken(sc, down)) return;
        shell->keys.onPad = false;
        if (!down) { act(sc, false); return; }
        // The UI's own keys (text fields take everything typed; Enter, Esc, Tab, Backspace, arrows).
        switch (sc) {
            case SDL_SCANCODE_BACKSPACE: in.backspace = true; break;
            case SDL_SCANCODE_RETURN: case SDL_SCANCODE_KP_ENTER: in.enter = true; break;
            case SDL_SCANCODE_UP: in.up = true; break;
            case SDL_SCANCODE_DOWN: in.downKey = true; break;
            case SDL_SCANCODE_LEFT: in.left = true; break;
            case SDL_SCANCODE_RIGHT: in.right = true; break;
            default: break;
        }
        if (repeat) return;
        if (sc == SDL_SCANCODE_F1) {   // the controls, to look up; F1 again closes them
            if (shell->top() && std::string(shell->top()->name()) == "controls") shell->pop();
            else if (shell->inGame() && !shell->ui.modalOpen() && shell->ui.focus.empty()) shell->push(ui::makeControls());
            return;
        }
        if (sc == SDL_SCANCODE_F11) { toggleFullscreen(); return; }
        if (sc == SDL_SCANCODE_F12) { pendingShot = "rifts_shot_" + std::to_string((long long) SDL_GetTicks()) + ".bmp"; return; }
        if (sc == SDL_SCANCODE_F2) { shell->hudHidden = !shell->hudHidden; return; }
        if (sc == SDL_SCANCODE_F3) { shell->showFps = !shell->showFps; return; }
        if (sc == SDL_SCANCODE_F4) { shell->hudBoxes = !shell->hudBoxes; return; }
        if (!shell->ui.focus.empty()) { if (sc == SDL_SCANCODE_ESCAPE) shell->ui.focus.clear(); return; }   // typing a name
        if (sc == SDL_SCANCODE_ESCAPE) {
            if (shell->inGame() && !shell->top() && !shell->ui.modalOpen()) shell->key(ui::Key::MENU);
            else in.escape = true;
            return;
        }
        if (sc == SDL_SCANCODE_TAB && !world()) { in.tab = true; return; }
        if (sc == SDL_SCANCODE_SPACE && shell->talking() && !shell->top()) { in.enter = true; return; }
        act(sc, true);
    }

    void onPadButton(SDL_GamepadButton b, bool down) {
        using ui::Key;
        if (taken(ui::code::PAD + b, down)) return;
        shell->keys.onPad = true;
        if (down && b == SDL_GAMEPAD_BUTTON_START) { if (shell->inGame() && !shell->top()) shell->key(Key::MENU); else in.escape = true; return; }
        if (!world()) {
            if (!down) { act(ui::code::PAD + b, false); return; }   // (let go over a menu: the guard still drops)
            if (b == SDL_GAMEPAD_BUTTON_EAST) in.escape = true;
            if (b == SDL_GAMEPAD_BUTTON_SOUTH) in.enter = true;
            // the D-pad moves the menus' focus (Ui::navStep), as the arrow keys do
            if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) in.up = true;
            if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) in.downKey = true;
            if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT) in.left = true;
            if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT) in.right = true;
            if (shell->talking()) {
                if (b == SDL_GAMEPAD_BUTTON_WEST) in.typed += '2';
                if (b == SDL_GAMEPAD_BUTTON_NORTH) in.typed += '3';
            }
            return;
        }
        act(ui::code::PAD + b, down);
    }

    // ------------------------------------------------ a picture of the window (F12, script shot)
    void takeShot(int w, int h) {
        std::vector<uint8_t> px((size_t) w * h * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        FILE* f = fopen(pendingShot.c_str(), "wb");
        if (!f) { shell->toast("Couldn't write " + pendingShot); pendingShot.clear(); return; }
        int row = (w * 3 + 3) & ~3; uint32_t size = 54 + row * h;
        uint8_t hdr[54] = {'B', 'M'};
        auto put32 = [&](int at, uint32_t v) { memcpy(hdr + at, &v, 4); };
        put32(2, size); put32(10, 54); put32(14, 40); put32(18, (uint32_t) w); put32(22, (uint32_t) h);
        hdr[26] = 1; hdr[28] = 24; put32(34, row * h);
        fwrite(hdr, 1, 54, f);
        std::vector<uint8_t> line(row, 0);
        for (int y = 0; y < h; y++) {   // GL's rows are bottom-up, as a BMP's are
            for (int x = 0; x < w; x++) {
                const uint8_t* p = &px[((size_t) y * w + x) * 4];
                line[x * 3] = p[2]; line[x * 3 + 1] = p[1]; line[x * 3 + 2] = p[0];
            }
            fwrite(line.data(), 1, row, f);
        }
        fclose(f);
        aout << "PC: screenshot " << pendingShot << std::endl;
        pendingShot.clear();
    }

    double lastUi = 0;
};

App* gApp = nullptr;

void PcPlatform::relaunch(const std::string& args) {
    // The new copy waits for this one to close before it loads anything (--after), and opens where this window is.
    std::string cmd = "\"" + app->exePath + "\" " + args + " --after " + std::to_string(pcProcessId());
    if (!fullscreen() && !(SDL_GetWindowFlags(app->window) & SDL_WINDOW_MAXIMIZED)) {   // (maximized: the new one maximizes too)
        int w, h, x, y;
        SDL_GetWindowSize(app->window, &w, &h); SDL_GetWindowPosition(app->window, &x, &y);
        cmd += " --size " + std::to_string(w) + "x" + std::to_string(h) + " --pos " + std::to_string(x) + "," + std::to_string(y);
    }
    if (pcStartProcess(cmd)) quit();
    else if (app->shell) app->shell->toast("Couldn't start a new copy of the game.");
}
void PcPlatform::setFullscreen(bool on) { SDL_SetWindowFullscreen(app->window, on); }
bool PcPlatform::fullscreen() { return (SDL_GetWindowFlags(app->window) & SDL_WINDOW_FULLSCREEN) != 0; }
void PcPlatform::applyDisplay(int msaa, float scale, int vsync, int fpsCap) {
    pcSetMsaa(msaaArg >= 0 ? msaaArg : msaa);
    pcSetRenderScale(scaleArg > 0 ? scaleArg : scale);
    pcSetVsync(vsyncArg > -2 ? vsyncArg : vsync);
    app->fpsCap = fpsArg > -2 ? fpsArg : fpsCap;
}

// After the engine's frame, before the swap: the world onto the window, then the UI over it.
void beforeSwap(Renderer&) {
    App& a = *gApp;
    pcEndScene();
    int w, h; SDL_GetWindowSizeInPixels(a.window, &w, &h);
    double t = a.now();
    float dt = (float) std::clamp(t - a.lastUi, 0.0, 0.1); a.lastUi = t;
    a.in.mx = a.mouseX; a.in.my = a.mouseY; a.in.down = a.mouseDown;
    if (!a.fakeClicks.empty()) {   // script clicks: down this frame, up the next
        static int phase = 0;
        a.in.mx = a.fakeClicks.front().first; a.in.my = a.fakeClicks.front().second;
        float fx = a.in.mx, fy = a.in.my;
        // (in the town view a click is the world's too, as the real button's: a tap on the plot under it)
        bool town = a.shell->townView() && a.world() && !a.shell->ui.overWidget;
        if (phase == 0) { a.in.pressed = true; a.in.down = true; phase = 1; if (town) a.renderer->queueLook(0, 0, fx, fy); }
        else { a.in.released = true; a.in.down = false; phase = 0; a.fakeClicks.erase(a.fakeClicks.begin()); if (town) a.renderer->queueLook(2, 0, fx, fy); }
    }
    a.shell->frame(w, h, dt, a.in);
    a.in = ui::Input{};
    if (!a.pendingShot.empty()) a.takeShot(w, h);
}

std::string findAssets(const std::string& exeDir) {
    // The packaged game (tools/package_pc.ps1): assets\ and res\raw\ beside the exe.
    if (pcIsDir(exeDir + "/assets/models")) return exeDir + "/assets";
    std::string d = exeDir;
    for (int i = 0; i < 6; i++) {
        std::string c = d + "/app/src/main/assets";
        if (pcIsDir(c + "/models")) return c;
        auto cut = d.find_last_of("/\\");
        if (cut == std::string::npos) break;
        d = d.substr(0, cut);
    }
    return "";
}

}  // namespace

int main(int argc, char** argv) {
    App app; gApp = &app;
    pcRaisePriority();
    app.platform.app = &app;
    Renderer::msaaSamples_.store(0);   // the window has none: the world's MSAA is the PC's own (pc_gl_native.cpp)
    app.exePath = pcExePath();
    std::string exeDir = app.exePath.substr(0, app.exePath.find_last_of("\\/"));
    int winW = 1600, winH = 900, winX = INT_MIN, winY = INT_MIN; bool fullscreen = false, list = false, sizeGiven = false;
    std::string scriptArg, menuShot, relaunchArgs;
    bool noSave = false, mute = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--test") app.startTestName = next();
        else if (a == "--assets") { app.assetsArg = next(); relaunchArgs += " --assets \"" + app.assetsArg + "\""; }
        else if (a == "--fps") app.platform.fpsArg = atoi(next().c_str());   // with vsync off: 0 uncapped
        else if (a == "--vsync") app.platform.vsyncArg = atoi(next().c_str());   // 0 off, 1 on, -1 adaptive
        else if (a == "--scale") app.platform.scaleArg = (float) atof(next().c_str());
        else if (a == "--msaa") app.platform.msaaArg = atoi(next().c_str());
        else if (a == "--size") { auto s = next(); sscanf(s.c_str(), "%dx%d", &winW, &winH); sizeGiven = true; }
        else if (a == "--pos") { auto s = next(); sscanf(s.c_str(), "%d,%d", &winX, &winY); }
        else if (a == "--after") pcWaitForProcess(strtoul(next().c_str(), nullptr, 10), 20000);   // a relaunch: the old copy closes first
        else if (a == "--fullscreen") fullscreen = true;
        else if (a == "--gender") { app.gender = atoi(next().c_str()); relaunchArgs += " --gender " + std::to_string(app.gender); }
        else if (a == "--script") scriptArg = next();
        else if (a == "--list") list = true;
        else if (a == "--menushot") menuShot = next();   // (checks) a picture of the title screen, then quit
        else if (a == "--nosave") { noSave = true; relaunchArgs += " --nosave"; }   // (checks) nothing written
        else if (a == "--mute") { mute = true; relaunchArgs += " --mute"; }         // (checks) no sound device
    }
    if (list) {
        for (auto& g : ui::testGroups()) for (auto& m : g.modes) printf("%s / %s\n", g.name.c_str(), m.name.c_str());
        return 0;
    }
    for (auto& part : split(scriptArg, ';')) {
        auto colon = part.find(':');
        if (colon == std::string::npos) continue;
        app.script.push_back({atof(part.substr(0, colon).c_str()), part.substr(colon + 1)});
    }

    pc_logFile() = fopen((exeDir + "/rifts_log.txt").c_str(), "w");
    std::string assets = app.assetsArg.empty() ? findAssets(exeDir) : app.assetsArg;
    if (assets.empty()) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Rifts", "Couldn't find app/src/main/assets above the game. Use --assets DIR.", nullptr);
        return 1;
    }
    pc_assetRoot() = assets;
    aout << "PC: assets " << assets << std::endl;
    // Saves and settings: %APPDATA%\Rifts
    const char* appdata = getenv("APPDATA");
    app.platform.dir = std::string(appdata ? appdata : exeDir.c_str()) + "/Rifts";
    { std::error_code ec; std::filesystem::create_directories(app.platform.dir, ec); }
    aout << "PC: saves in " << app.platform.dir << std::endl;

    // The biggest models start parsing on worker threads now, as the phone does at launch.
    SkeletalModel::prefetch(pc_assetManager(), SkeletalModel::startupModels(), 3);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { aout << "SDL_Init failed: " << SDL_GetError() << std::endl; return 1; }
#ifdef RIFTS_GL_NATIVE
    pcGlNativeSetup(0);
    const SDL_WindowFlags glFlag = SDL_WINDOW_OPENGL;
#else
    const SDL_WindowFlags glFlag = 0;
#endif
    // No --size: the screen's own size. The window opens maximized over the usable area (the taskbar stays),
    // so it never hangs off a smaller or scaled screen (a fixed 1600x900 did, 15 Dec).
    bool maximize = false;
    if (!sizeGiven) {
        SDL_Rect ub;
        if (SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &ub) && ub.w > 0 && ub.h > 0) {
            winW = ub.w; winH = ub.h;
            maximize = true;
        }
    }
    app.window = SDL_CreateWindow("Rifts", winW, winH,
                                  glFlag | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0)
                                  | (maximize && !fullscreen ? SDL_WINDOW_MAXIMIZED : 0));
    if (!app.window) { aout << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl; return 1; }
    if (winX != INT_MIN && !fullscreen) SDL_SetWindowPosition(app.window, winX, winY);
    {
        SDL_Rect db{}; SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &db);
        int pw, ph; SDL_GetWindowSizeInPixels(app.window, &pw, &ph);
        aout << "PC: display " << db.w << "x" << db.h << " scale " << SDL_GetDisplayContentScale(SDL_GetPrimaryDisplay())
             << ", window " << pw << "x" << ph << " px (density " << SDL_GetWindowPixelDensity(app.window) << ")" << std::endl;
    }
    pcGlNativeSetWindow(app.window);
    app.density = SDL_GetWindowPixelDensity(app.window);
    void* hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(app.window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);

    // The engine, on the window (Renderer::initRenderer, unchanged).
    app.activity.assetManager = pc_assetManager();
    app.glue.window = (ANativeWindow*) hwnd;
    app.glue.activity = &app.activity;
    auto t0 = std::chrono::steady_clock::now();
    app.renderer = new Renderer(&app.glue);
    app.glue.userData = app.renderer;
    SkeletalModel::endPrefetch();
    aout << "PC: graphics " << pcGlBackend() << "; engine up in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s ("
         << (const char*) glGetString(GL_RENDERER) << ")" << std::endl;

    // The sound (pc_audio.cpp): the phone's res/raw beside the assets. (The mixer lives until the process ends:
    // SDL_Quit closes its device, and the shell's sounds may still let go of their voices after it.)
    if (!mute) pcaudio::start(assets + "/../res/raw");
    ui::Shell shell(*app.renderer, app.platform, pc_assetManager());
    app.shell = &shell;
    ui::Bindings::keyName = [](int sc) {   // by the player's own keyboard: what's printed on the key
        SDL_Keycode k = SDL_GetKeyFromScancode((SDL_Scancode) sc, SDL_KMOD_NONE, false);
        const char* n = k != SDLK_UNKNOWN ? SDL_GetKeyName(k) : SDL_GetScancodeName((SDL_Scancode) sc);
        return std::string(n ? n : "");
    };
    shell.relaunchArgs = relaunchArgs;
    shell.testGender = app.gender;
    shell.savesOff = noSave;
    app.scriptBase = shell.time;
    if (fullscreen || shell.setting("fullscreen", 0)) app.platform.setFullscreen(true);
    Renderer::beforeSwap_ = beforeSwap;
    SDL_StartTextInput(app.window);
    app.lastUi = app.now();

    if (!app.startTestName.empty()) {
        if (const ui::TestMode* m = shell.findTest(app.startTestName)) shell.startTest(*m);
        else shell.toast("No test called \"" + app.startTestName + "\" (--list shows them).", 6);
    }

    double started = app.now();
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
                    app.onKey(e.key.scancode, e.type == SDL_EVENT_KEY_DOWN, e.key.repeat); break;
                case SDL_EVENT_TEXT_INPUT:
                    if (e.text.text) app.in.typed += e.text.text;
                    break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
                    app.onMouseButton(e.button.button, e.type == SDL_EVENT_MOUSE_BUTTON_DOWN, e.button.x * app.density, e.button.y * app.density);
                    break;
                }
                case SDL_EVENT_MOUSE_MOTION:
                    if (app.lookDragging) {
                        app.lookBy("lookspeed", e.motion.x * app.density - app.mouseX, e.motion.y * app.density - app.mouseY, app.lookX, app.lookY);
                        app.renderer->queueLook(1, 1, app.lookX, app.lookY);
                    }
                    app.mouseX = e.motion.x * app.density; app.mouseY = e.motion.y * app.density;
                    if (app.townDragging) app.renderer->queueLook(1, 0, app.mouseX, app.mouseY);
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    app.onWheel(e.wheel.y);
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (!app.pad) { app.pad = SDL_OpenGamepad(e.gdevice.which); if (app.pad) { SDL_GamepadType ty = SDL_GetGamepadType(app.pad); shell.keys.playStation = ty == SDL_GAMEPAD_TYPE_PS3 || ty == SDL_GAMEPAD_TYPE_PS4 || ty == SDL_GAMEPAD_TYPE_PS5; }
                        if (app.pad) shell.toast(std::string("Controller: ") + SDL_GetGamepadName(app.pad), 3); }
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (app.pad && SDL_GetGamepadID(app.pad) == e.gdevice.which) { SDL_CloseGamepad(app.pad); app.pad = nullptr; app.trigger[0] = app.trigger[1] = false; app.releaseAll(); shell.keys.onPad = false; }
                    break;
                case SDL_EVENT_WINDOW_FOCUS_LOST: app.releaseAll(); break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    app.onPadButton((SDL_GamepadButton) e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN); break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    app.density = SDL_GetWindowPixelDensity(app.window);
                    break;
                case SDL_EVENT_WINDOW_ENTER_FULLSCREEN: case SDL_EVENT_WINDOW_LEAVE_FULLSCREEN:
                    shell.setSetting("fullscreen", e.type == SDL_EVENT_WINDOW_ENTER_FULLSCREEN ? 1 : 0); shell.saveSettings();
                    break;
                default: break;
            }
        }
        double t = app.now();
        if (!menuShot.empty() && t - started > 2.0) {
            static bool asked = false;
            if (!asked) { app.pendingShot = menuShot; asked = true; }
            else if (app.pendingShot.empty()) running = false;
        }
        app.runScript();
        if (app.recLeft > 0 && app.pendingShot.empty()) {   // the next frame of a recording
            char nm[64]; snprintf(nm, sizeof nm, "/f%05d.bmp", app.recIdx++);
            app.pendingShot = app.recDir + nm;
            if (--app.recLeft == 0) { Renderer::debugFixedDt_.store(0.0f); aout << "PC: recording done, " << app.recIdx << " frames" << std::endl; }
        }
        app.padTriggerStep();
        app.heavyStep();
        app.updateMove();
        app.padLookStep(1.0f / 60.0f);
        app.padMenuStep();
        if (app.renderer->hasValidSurface()) {
            app.renderer->handleInput();
            app.paceFrame();
            pcBeginFrame();
            app.renderer->render();
        }
    }
    Renderer::beforeSwap_ = nullptr;
    app.shell = nullptr;
    delete app.renderer;
    if (app.pad) SDL_CloseGamepad(app.pad);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    if (pc_logFile()) fclose(pc_logFile());
    return 0;
}
