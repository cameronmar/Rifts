// Rifts on the PC (BUILD_ORDER step 14, first cut): the same engine as the phone, in an SDL3 window,
// drawn through ANGLE (OpenGL ES 3 on Direct3D 11) so every shader is the phone's own.
//
// The Android menus are Kotlin views and don't exist here yet (step 15: the in-engine UI). What
// this build has instead: the test modes picked from a list, keyboard / mouse / controller through
// the same Renderer calls the phone's HUD makes, a plain text HUD (health, spells, objective, the
// story's dialogue) and a script runner for unattended checks.
//
//   rifts_pc.exe                         the test list
//   rifts_pc.exe --test "Magic: fire"    straight into a test
//   rifts_pc.exe --list                  prints the tests
//   --assets DIR  --size 1600x900  --fullscreen  --gender 1
//   --script "6:spell 1;8:shot a.bmp;9:quit"   (seconds after the test is in: spell N, attack,
//                                               heavy, move dx dy, stop, live CMD, shot FILE, quit)
#include <SDL3/SDL.h>
#include <GLES3/gl3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include <game-activity/native_app_glue/android_native_app_glue.h>
#include "Renderer.h"
#include "SkeletalModel.h"
#include "TownSystem.h"
#include "AndroidOut.h"

#include "stb_easy_font.h"

// pc_platform.cpp (Win32, kept out of this file so <windows.h> stays away from the engine's headers)
bool pcStartProcess(const std::string& commandLine);
bool pcIsDir(const std::string& path);
std::string pcExePath();

namespace {

// ---------------------------------------------------------------- test modes (MainActivity.testGroups)
constexpr const char* kAct1Done = "mary_thread";   // TestMode.ACT1_DONE

struct TestMode {
    std::string name, about;
    std::string skip = kAct1Done, quest;
    int place = 3; float x = 0, z = 0; int town = 0;
    std::string hint;
    std::function<void(Renderer&)> then;
    bool needsMenus = false;   // opens a Kotlin screen: waits for step 15 on the PC
};
struct TestGroup { std::string name; std::vector<TestMode> modes; };

void live(Renderer& r, const std::string& c) { aout << "TEST: live " << c << " -> " << r.debugLive(c) << std::endl; }

std::vector<TestGroup> testGroups() {
    auto mode = [](std::string name, std::string about) { TestMode m; m.name = std::move(name); m.about = std::move(about); return m; };
    std::vector<TestGroup> g;
    {
        TestGroup t{"Town", {}};
        TestMode m = mode("Settlement: new", "Your town just founded, on the Hall square. (Building needs the menus.)");
        m.place = 1; m.x = -140; m.z = -17; m.town = 1; m.hint = "Your new town. Walk round it."; t.modes.push_back(m);
        m = mode("Settlement: built up", "A working town: Hall 2, houses, farms, mine, smithy, trader, Research Hall.");
        m.place = 1; m.x = -140; m.z = -17; m.town = 2; m.hint = "A built-up town. Walk round it."; t.modes.push_back(m);
        for (const char* n : {"Headquarters", "Territory", "Research"}) {
            m = mode(n, "Needs the in-engine menus (step 15)."); m.needsMenus = true; t.modes.push_back(m);
        }
        g.push_back(t);
    }
    {
        TestGroup t{"Crafting", {}};
        for (const char* n : {"Forge", "Forge: master smith"}) {
            TestMode m = mode(n, "Needs the in-engine menus (step 15)."); m.needsMenus = true; t.modes.push_back(m);
        }
        TestMode m = mode("Legendaries", "Every legendary in the pack, the sword's in hand, then waves.");
        m.hint = "Legendaries: waves keep coming."; m.then = [](Renderer& r) { live(r, "legend all"); live(r, "legend"); Renderer::debugGauntlet(); };
        t.modes.push_back(m);
        m = mode("Legendary drop", "The next captain or greater drops a legendary: the first slaver camp is ahead.");
        m.place = 4; m.hint = "The slaver camp is ahead. Its leader drops a legendary."; m.then = [](Renderer& r) { live(r, "legend drop"); };
        t.modes.push_back(m);
        m = mode("Mining", "Beside an ore vein, with the pick."); m.place = 5; m.hint = "Press E at the vein."; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Battle", {}};
        for (const char* n : {"Dungeons", "Rift runs"}) {
            TestMode m = mode(n, "Needs the in-engine menus (step 15)."); m.needsMenus = true; t.modes.push_back(m);
        }
        TestMode m = mode("The Pens raid", "The Act 1 raid, started, with you at the Pens' gate.");
        m.skip = "a1_pens"; m.quest = "a1_pens"; m.place = 2; m.hint = "The raid on the Pens."; t.modes.push_back(m);
        m = mode("The camp raid", "The night the beasts break the camp: the cutscene, then the fight.");
        m.skip = "a1_raid"; m.place = 0; m.hint = "The raid on the Horizon Camp."; t.modes.push_back(m);
        m = mode("Slaver camps", "The four camps on the steppe are held. The first is just ahead.");
        m.place = 4; m.hint = "The slaver camp is ahead. Free the captives."; t.modes.push_back(m);
        m = mode("Band battle", "A territory battle with a full band of hired fighters (5 soldiers, 2 mages).");
        m.hint = "A band battle."; m.then = [](Renderer& r) { r.requestTerritoryBattle(0, false, 0, 1, 0.0f, 5, 2); }; t.modes.push_back(m);
        m = mode("Horde", "Endless waves on the steppe, to test fights and frame rate.");
        m.hint = "The horde: waves keep coming."; m.then = [](Renderer&) { Renderer::debugGauntlet(); }; t.modes.push_back(m);
        for (const char* el : {"fire", "water", "wind", "earth"}) {
            std::string e = el;
            m = mode("Ultimates: " + e, "The " + e + " ultimate charged, then waves. Each kill fills the ring again.");
            m.hint = "The ring is full: R casts the ultimate.";
            m.then = [e](Renderer& r) { live(r, e + "spells"); live(r, "ult"); Renderer::debugGauntlet(); };
            t.modes.push_back(m);
        }
        m = mode("Cinematic skills", "Every built cinematic skill learned, four slotted, then waves.");
        m.hint = "1-4 hold cinematic skills."; m.then = [](Renderer& r) { Renderer::debugCineSkills(); live(r, "ult"); Renderer::debugGauntlet(); };
        t.modes.push_back(m);
        for (const char* el : {"fire", "water", "wind", "earth"}) {
            std::string e = el;
            m = mode("Magic: " + e, "Every " + e + " spell with empty hands: the basic on the attack, the other four on 1-4. Then waves.");
            m.hint = "Click to cast the basic spell, 1-4 for the others, R for the ultimate.";
            m.then = [e](Renderer& r) { live(r, e + "spells"); Renderer::debugGauntlet(); };
            t.modes.push_back(m);
        }
        m = mode("Magic: staff", "Fire spells cast from a mage's staff. Then waves.");
        m.hint = "Click to cast, hold to charge."; m.then = [](Renderer& r) { live(r, "firespells"); Renderer::debugEquip("Mage Staff"); Renderer::debugGauntlet(); };
        t.modes.push_back(m);
        m = mode("Magic: quick attack", "A spell on the attack button, which empties your hands. Then waves.");
        m.hint = "Click to cast."; m.then = [](Renderer& r) { live(r, "quick Ember Spark"); Renderer::debugGauntlet(); };
        t.modes.push_back(m);
        m = mode("Magic: staff, collared", "Still collared, with a mage's staff and no magic yet. Then waves.");
        m.skip = "a1_break"; m.hint = "The staff is on your back. Click to punch.";
        m.then = [](Renderer&) { Renderer::debugEquip("Mage Staff"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Sword: the starting blade", "The one-handed sword with no shield: click for the combo, hold for the heavy. Then waves.");
        m.hint = "Click three times for the combo, hold for the heavy.";
        m.then = [](Renderer&) { Renderer::debugEquip("Warden's Blade"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Out of the dark", "Waves in the close third-person view: they come out of the dark off to one side.");
        m.hint = "Watch to either side."; m.then = [](Renderer&) { Renderer::cameraView_.store(1); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        m = mode("Weapons and styles", "A greatsword in hand, then waves.");
        m.hint = "A greatsword."; m.then = [](Renderer&) { Renderer::debugEquip("Steel Greatsword"); Renderer::debugGauntlet(); }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"Story", {}};
        auto story = [&](const char* n, const char* about, const char* skip) {
            TestMode m = mode(n, about); m.skip = skip; m.place = 0; t.modes.push_back(m);
        };
        story("Prologue: the very start", "Earth: the opening, its lessons and the controls appearing one by one.", "");
        story("Six Rounds", "The silo gantry fight.", "p_six_rounds");
        story("Silo Seven", "The prologue's dungeon.", "p_silo_seven");
        story("Act 1: The Collar", "Waking in the cage on the steppe.", "a1_wake");
        story("The Deliberation", "The beasts' council after the raid.", "a1_deliberation");
        story("The Arms Tribute", "Haska's tribute at the arms wagons.", "a1_tribute");
        story("The Collar-Smith", "The Act 1 dungeon.", "a1_smith");
        story("Break Your Collar", "Ennis and the collar.", "a1_break");
        story("The Pens (offered)", "Mother Vell's raid, before you take it.", "a1_pens");
        TestMode m = mode("Act 1 done", "Free roam at the den with Act 1 finished, and a gift kit for the camp's people.");
        m.hint = "Act 1 done. Talk to anyone (E)."; m.then = [](Renderer& r) { live(r, "giftkit"); }; t.modes.push_back(m);
        g.push_back(t);
    }
    {
        TestGroup t{"World", {}};
        TestMode m = mode("Free roam", "The steppe with Act 1 done, at the den."); m.hint = "Free roam."; t.modes.push_back(m);
        m = mode("First person", "The camera in your eyes."); m.hint = "First person (V changes the view).";
        m.then = [](Renderer&) { Renderer::cameraView_.store(2); }; t.modes.push_back(m);
        m = mode("Close third person", "The over-the-shoulder camera."); m.hint = "Close third person (V changes the view).";
        m.then = [](Renderer&) { Renderer::cameraView_.store(1); }; t.modes.push_back(m);
        g.push_back(t);
    }
    return g;
}

// ---------------------------------------------------------------- the HUD: coloured quads and stb_easy_font text
struct Rgba { uint8_t r, g, b, a; };
constexpr Rgba kWhite{235, 230, 215, 255}, kGold{230, 190, 100, 255}, kGrey{150, 145, 135, 255}, kDim{0, 0, 0, 150},
               kRed{200, 60, 50, 255}, kBlue{70, 120, 220, 255}, kGreen{90, 180, 90, 255}, kBlack{0, 0, 0, 255};

class Hud {
public:
    void init() {
        const char* vs = "#version 300 es\nlayout(location=0) in vec2 aPos; layout(location=1) in vec4 aCol;\n"
                         "uniform vec2 uScreen; out vec4 vCol;\n"
                         "void main(){ vCol = aCol; gl_Position = vec4(aPos.x / uScreen.x * 2.0 - 1.0, 1.0 - aPos.y / uScreen.y * 2.0, 0.0, 1.0); }\n";
        const char* fs = "#version 300 es\nprecision mediump float; in vec4 vCol; out vec4 o; void main(){ o = vCol; }\n";
        auto compile = [](GLenum type, const char* src) {
            GLuint s = glCreateShader(type); glShaderSource(s, 1, &src, nullptr); glCompileShader(s); return s;
        };
        prog_ = glCreateProgram();
        glAttachShader(prog_, compile(GL_VERTEX_SHADER, vs));
        glAttachShader(prog_, compile(GL_FRAGMENT_SHADER, fs));
        glLinkProgram(prog_);
        uScreen_ = glGetUniformLocation(prog_, "uScreen");
        glGenVertexArrays(1, &vao_); glGenBuffers(1, &vbo_);
        glBindVertexArray(vao_); glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glEnableVertexAttribArray(0); glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(V), (void*) 0);
        glEnableVertexAttribArray(1); glVertexAttribPointer(1, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(V), (void*) 8);
        glBindVertexArray(0);
    }
    float scale = 2.0f;   // text size: stb_easy_font is about 7 px tall at 1
    void rect(float x, float y, float w, float h, Rgba c) {
        V a{x, y, c}, b{x + w, y, c}, d{x + w, y + h, c}, e{x, y + h, c};
        verts_.insert(verts_.end(), {a, b, d, a, d, e});
    }
    float textWidth(const std::string& s, float k = 1.0f) { return stb_easy_font_width((char*) s.c_str()) * scale * k; }
    float lineH(float k = 1.0f) const { return 12.0f * scale * k; }
    void text(float x, float y, const std::string& s, Rgba c, float k = 1.0f, bool shadow = true) {
        if (shadow) textRaw(x + scale * k * 0.6f, y + scale * k * 0.6f, s, kBlack, k);
        textRaw(x, y, s, c, k);
    }
    void draw(int w, int h) {
        if (verts_.empty()) return;
        // Leave the engine's GL state as it was.
        GLint prog, vao, buf, fbo, vp[4], src, dst;
        glGetIntegerv(GL_CURRENT_PROGRAM, &prog); glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buf); glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &fbo);
        glGetIntegerv(GL_VIEWPORT, vp); glGetIntegerv(GL_BLEND_SRC_RGB, &src); glGetIntegerv(GL_BLEND_DST_RGB, &dst);
        GLboolean depth = glIsEnabled(GL_DEPTH_TEST), blend = glIsEnabled(GL_BLEND), cull = glIsEnabled(GL_CULL_FACE), scissor = glIsEnabled(GL_SCISSOR_TEST);
        GLboolean mask; glGetBooleanv(GL_DEPTH_WRITEMASK, &mask);

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, w, h);
        glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE); glDisable(GL_SCISSOR_TEST); glDepthMask(GL_FALSE);
        glEnable(GL_BLEND); glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glUseProgram(prog_); glUniform2f(uScreen_, (float) w, (float) h);
        glBindVertexArray(vao_); glBindBuffer(GL_ARRAY_BUFFER, vbo_);
        glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr) (verts_.size() * sizeof(V)), verts_.data(), GL_STREAM_DRAW);
        glDrawArrays(GL_TRIANGLES, 0, (GLsizei) verts_.size());
        verts_.clear();

        glUseProgram(prog); glBindVertexArray(vao); glBindBuffer(GL_ARRAY_BUFFER, buf);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo); glViewport(vp[0], vp[1], vp[2], vp[3]);
        glBlendFunc(src, dst); glDepthMask(mask);
        if (depth) glEnable(GL_DEPTH_TEST);
        if (!blend) glDisable(GL_BLEND);
        if (cull) glEnable(GL_CULL_FACE);
        if (scissor) glEnable(GL_SCISSOR_TEST);
    }
private:
    struct V { float x, y; Rgba c; };
    void textRaw(float x, float y, const std::string& s, Rgba c, float k) {
        static char buf[200000];
        int quads = stb_easy_font_print(0, 0, (char*) s.c_str(), nullptr, buf, sizeof(buf));
        float sc = scale * k;
        for (int q = 0; q < quads; q++) {
            const float* p = (const float*) (buf + q * 64);   // 4 vertices of x, y, z, colour
            float x0 = x + p[0] * sc, y0 = y + p[1] * sc, x1 = x + p[8] * sc, y1 = y + p[9] * sc;
            rect(x0, y0, x1 - x0, y1 - y0, c);
        }
    }
    GLuint prog_ = 0, vao_ = 0, vbo_ = 0; GLint uScreen_ = -1;
    std::vector<V> verts_;
};

// Word-wraps to a width in pixels.
std::vector<std::string> wrap(Hud& hud, const std::string& s, float width, float k = 1.0f) {
    std::vector<std::string> out; std::string line, word;
    auto flushWord = [&] {
        if (word.empty()) return;
        std::string t = line.empty() ? word : line + " " + word;
        if (!line.empty() && hud.textWidth(t, k) > width) { out.push_back(line); line = word; } else line = t;
        word.clear();
    };
    for (char c : s) {
        if (c == '\n') { flushWord(); out.push_back(line); line.clear(); }
        else if (c == ' ') flushWord();
        else word += c;
    }
    flushWord();
    if (!line.empty()) out.push_back(line);
    return out;
}

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}

// ---------------------------------------------------------------- the app
struct App {
    SDL_Window* window = nullptr;
    Renderer* renderer = nullptr;
    android_app glue{};
    ANativeActivity activity{};
    Hud hud;
    float density = 1.0f, uiScale = 1.0f;
    std::vector<TestGroup> groups = testGroups();
    std::vector<std::pair<int, int>> rows;   // the menu's selectable rows (group, mode)
    int menuSel = 0, menuTop = 0;
    bool menuOpen = true, helpOpen = false, perfOpen = false;
    std::string exePath, assetsArg, startTestName;
    int gender = 0;

    // the test run
    enum class Run { NONE, WAIT_READY, SETTLE, IN } run = Run::NONE;
    const TestMode* current = nullptr;
    double runClock = 0, inAt = 0; bool slowSaid = false;

    // input
    bool keys[SDL_SCANCODE_COUNT] = {};
    float lastMoveX = 0, lastMoveY = 0;
    double attackDownAt = -1;
    bool lookDragging = false;
    SDL_Gamepad* pad = nullptr;
    bool padLook = false; float padLookX = 0, padLookY = 0;
    bool padAttack = false; double padAttackAt = 0;

    // dialogue (CampDialogue.kt): reply[0] "Name\x1ffields", reply[1] the line, reply[2..] the options
    int talkingTo = -1;
    std::vector<std::string> reply;

    // messages, script
    std::string toast; double toastUntil = 0;
    struct Step { double at; std::string what; bool done = false; };
    std::vector<Step> script;
    std::string pendingShot;

    double now() const { return SDL_GetTicks() / 1000.0; }
    void say(const std::string& s, double secs = 6) { toast = s; toastUntil = now() + secs; aout << "PC: " << s << std::endl; }

    void buildRows() {
        rows.clear();
        for (int g = 0; g < (int) groups.size(); g++)
            for (int m = 0; m < (int) groups[g].modes.size(); m++) rows.emplace_back(g, m);
    }
    const TestMode* findTest(const std::string& name) {
        for (auto& g : groups) for (auto& m : g.modes) if (m.name == name) return &m;
        return nullptr;
    }

    // A test runs once per launch (as on the phone, where the app is restarted between tests): picking
    // another starts a new copy of the game on it and closes this one.
    void relaunch(const std::string& test) {
        std::string cmd = "\"" + exePath + "\" --test \"" + test + "\"";
        if (!assetsArg.empty()) cmd += " --assets \"" + assetsArg + "\"";
        if (gender) cmd += " --gender " + std::to_string(gender);
        if (pcStartProcess(cmd)) {
            SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q);
        } else say("Couldn't start a new copy of the game.");
    }

    void startTest(const TestMode& m) {
        if (m.needsMenus) { say(m.name + " needs the in-engine menus (BUILD_ORDER step 15)."); return; }
        if (run != Run::NONE) { relaunch(m.name); return; }
        current = &m;
        menuOpen = false;
        aout << "TEST: start " << m.name << std::endl;
        // MainActivity.startTestMode, step for step.
        Renderer::TestStart t{};
        t.skip = m.skip; t.quest = m.quest; t.place = m.place; t.x = m.x; t.z = m.z;
        Renderer::testStart(t);
        Renderer::beginCreator();
        Appearance a;
        a.gender = gender == 1 ? Gender::FEMALE : Gender::MALE;
        a.skin = 0; a.hair = 0; a.eyes = 0; a.face = 0; a.hairStyle = 0;
        a.height = 1.0f; a.build = 1.0f; a.muscle = 0.0f;
        Renderer::updateCreator(1, 0, a, false, true);
        CreationChoices c; c.name = "Tester"; c.origin = (Origin) 0;
        Renderer::finishCreator(c);
        run = Run::WAIT_READY; runClock = now();
    }

    void stepRun() {
        if (run == Run::WAIT_READY) {
            if (Renderer::testReady()) {
                Renderer::debugForgeKit();
                Renderer::debugTownKit();
                for (int i = 0; i < 5; i++) renderer->debugLive("shards");
                if (current->town != 0) {
                    Town::gFreeBuilds = true;
                    Town::gTimeScale = 600.0f;   // an hour's build in six seconds
                    if (current->town == 2) Renderer::debugTownStart(); else Renderer::debugTownFound();
                }
                aout << "TEST: ready after " << now() - runClock << " s" << std::endl;
                run = Run::SETTLE; runClock = now();
            } else if (now() - runClock > 60 && !slowSaid) { say("The test still isn't ready (see rifts_log.txt, TEST:)."); slowSaid = true; }
        } else if (run == Run::SETTLE && now() - runClock > 0.4) {   // a few frames for the kits and the town to land
            if (current->then) current->then(*renderer);
            say((current->hint.empty() ? current->name + "." : current->hint) + " Nothing is saved. F1: keys.", 8);
            run = Run::IN; inAt = now();
        }
        if (run == Run::IN) runScript();
    }

    void runScript() {
        double t = now() - inAt;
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
            else if (verb == "dodge") renderer->handleDodge();
            else if (verb == "roll") renderer->handleRoll();
            else if (verb == "view" && w.size() > 1) Renderer::cameraView_.store(std::clamp(atoi(w[1].c_str()), 0, 2));
            else if (verb == "live") live(*renderer, s.what.substr(5));
            else if (verb == "shot" && w.size() > 1) pendingShot = w[1];
            else if (verb == "choose" && w.size() > 1) choose(atoi(w[1].c_str()) - 1);
            else if (verb == "use") interact();
            else if (verb == "quit") { SDL_Event q{}; q.type = SDL_EVENT_QUIT; SDL_PushEvent(&q); }
        }
    }

    // ------------------------------------------------ dialogue
    void showReply(std::vector<std::string> r) {
        const std::string first = r.empty() ? "@close" : r[0];
        if (first == "@close" || first == "@shop" || first == "@forge") {
            if (first != "@close") say("That opens a menu (step 15).");
            talkingTo = -1; reply.clear();
            renderer->storyPanelClosed();
            return;
        }
        reply = std::move(r);
    }
    void openTalk(int npc) { if (npc < 0) return; talkingTo = npc; showReply(renderer->campDialogue(npc, -1)); }
    void choose(int option) {
        if (talkingTo < 0 || option < 0 || option + 2 >= (int) reply.size()) return;
        auto f = split(reply[option + 2], '\x1f');
        for (size_t i = 1; i < f.size(); i++) if (f[i].rfind("lock=", 0) == 0) { say("Locked: " + f[i].substr(5)); return; }
        showReply(renderer->campDialogue(talkingTo, option));
    }
    void pollDialogue() {
        if (run != Run::IN) return;
        if (talkingTo < 0 && renderer->storySceneWaiting()) openTalk(99);   // StoryDirector::kScene
    }

    // ------------------------------------------------ interaction (ActionButton.kt): "kind|source|id|name"
    void interact() {
        auto f = split(renderer->interactTarget(), '|');
        if (f.size() < 4) return;
        int source = atoi(f[1].c_str()), id = atoi(f[2].c_str());
        switch (source) {
            case 1: openTalk(id); break;
            case 2: renderer->requestMine(); break;
            case 4: openTalk(200 + id); break;   // Renderer::kObjectBase
            case 3: say("Building needs the menus (step 15)."); break;
            case 5: say("The loot window needs the menus (step 15)."); break;
            default: break;
        }
    }

    // ------------------------------------------------ input
    void updateMove() {
        if (talkingTo >= 0 || menuOpen) { if (lastMoveX != 0 || lastMoveY != 0) { renderer->handleMove(0, 0); lastMoveX = lastMoveY = 0; } return; }
        float x = 0, y = 0;
        if (keys[SDL_SCANCODE_W] || keys[SDL_SCANCODE_UP]) y -= 1;
        if (keys[SDL_SCANCODE_S] || keys[SDL_SCANCODE_DOWN]) y += 1;
        if (keys[SDL_SCANCODE_A] || keys[SDL_SCANCODE_LEFT]) x -= 1;
        if (keys[SDL_SCANCODE_D] || keys[SDL_SCANCODE_RIGHT]) x += 1;
        if (x != 0 && y != 0) { x *= 0.7071f; y *= 0.7071f; }
        if (pad) {
            float px = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f, py = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
            float len = std::sqrt(px * px + py * py);
            if (len > 0.2f) { float k = std::min(1.0f, (len - 0.2f) / 0.8f) / len; x = px * k; y = py * k; }
        }
        if (x != lastMoveX || y != lastMoveY) { renderer->handleMove(x, y); lastMoveX = x; lastMoveY = y; }
    }
    void padLookStep(float dt) {
        if (!pad) return;
        float rx = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f, ry = SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
        bool active = std::fabs(rx) > 0.2f || std::fabs(ry) > 0.2f;
        int w, h; SDL_GetWindowSizeInPixels(window, &w, &h);
        // The right stick drags a finger the phone way (queueLook), from the middle of the screen.
        if (active && !padLook) { padLook = true; padLookX = w * 0.6f; padLookY = h * 0.5f; renderer->queueLook(0, 9, padLookX, padLookY); }
        if (active) { padLookX += rx * 900.0f * dt * density; padLookY += ry * 600.0f * dt * density; renderer->queueLook(1, 9, padLookX, padLookY); }
        if (!active && padLook) { padLook = false; renderer->queueLook(2, 9, padLookX, padLookY); }
    }
    void attackDown() { renderer->handleAttackHold(true); attackDownAt = now(); }
    void attackUp() {
        if (attackDownAt < 0) return;
        long long ms = (long long) ((now() - attackDownAt) * 1000.0);
        renderer->handleAttackHold(false); renderer->handleAttack(ms > 500, ms);
        attackDownAt = -1;
    }
    void spell(int i) { if (run == Run::IN) renderer->handleSpell(i); }

    void onKey(SDL_Scancode sc, bool down, bool repeat) {
        keys[sc] = down;
        if (!down || repeat) {
            if (!down && sc == SDL_SCANCODE_F && run == Run::IN) attackUp();
            return;
        }
        if (sc == SDL_SCANCODE_F11) { SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN)); return; }
        if (sc == SDL_SCANCODE_F1) { helpOpen = !helpOpen; return; }
        if (sc == SDL_SCANCODE_F3) { perfOpen = !perfOpen; return; }
        if (sc == SDL_SCANCODE_F12) { pendingShot = "rifts_shot_" + std::to_string((long long) SDL_GetTicks()) + ".bmp"; return; }
        if (menuOpen) {
            if (sc == SDL_SCANCODE_ESCAPE) { if (run != Run::NONE) { menuOpen = false; renderer->setWorldPaused(false); } return; }
            if (sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_W) menuSel = std::max(0, menuSel - 1);
            if (sc == SDL_SCANCODE_DOWN || sc == SDL_SCANCODE_S) menuSel = std::min((int) rows.size() - 1, menuSel + 1);
            if (sc == SDL_SCANCODE_PAGEUP) menuSel = std::max(0, menuSel - 10);
            if (sc == SDL_SCANCODE_PAGEDOWN) menuSel = std::min((int) rows.size() - 1, menuSel + 10);
            if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER) startTest(groups[rows[menuSel].first].modes[rows[menuSel].second]);
            return;
        }
        if (talkingTo >= 0) {
            if (sc >= SDL_SCANCODE_1 && sc <= SDL_SCANCODE_9) choose(sc - SDL_SCANCODE_1);
            if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_SPACE || sc == SDL_SCANCODE_E) choose(0);
            if (sc == SDL_SCANCODE_ESCAPE && talkingTo != 99) { talkingTo = -1; reply.clear(); renderer->storyPanelClosed(); }
            return;
        }
        if (sc == SDL_SCANCODE_ESCAPE) { menuOpen = true; renderer->setWorldPaused(true); return; }
        if (run != Run::IN) return;
        switch (sc) {
            case SDL_SCANCODE_1: case SDL_SCANCODE_2: case SDL_SCANCODE_3: case SDL_SCANCODE_4: spell(sc - SDL_SCANCODE_1); break;
            case SDL_SCANCODE_R: spell(4); break;            // the first ultimate button
            case SDL_SCANCODE_T: spell(5); break;            // the second
            case SDL_SCANCODE_SPACE: renderer->handleRoll(); break;
            case SDL_SCANCODE_LSHIFT: case SDL_SCANCODE_RSHIFT: renderer->handleDodge(); break;
            case SDL_SCANCODE_TAB: renderer->handleSwitchTarget(); break;
            case SDL_SCANCODE_E: interact(); break;
            case SDL_SCANCODE_F: attackDown(); break;
            case SDL_SCANCODE_V: Renderer::cameraView_.store((Renderer::cameraView_.load() + 1) % 3); break;
            case SDL_SCANCODE_P: renderer->setWorldPaused(!renderer->worldPaused_.load()); say(renderer->worldPaused_.load() ? "Paused." : "Unpaused.", 2); break;
            default: break;
        }
    }

    void onPadButton(SDL_GamepadButton b, bool down) {
        if (menuOpen) {
            if (!down) return;
            if (b == SDL_GAMEPAD_BUTTON_DPAD_UP) menuSel = std::max(0, menuSel - 1);
            if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN) menuSel = std::min((int) rows.size() - 1, menuSel + 1);
            if (b == SDL_GAMEPAD_BUTTON_SOUTH) startTest(groups[rows[menuSel].first].modes[rows[menuSel].second]);
            if (b == SDL_GAMEPAD_BUTTON_START && run != Run::NONE) { menuOpen = false; renderer->setWorldPaused(false); }
            return;
        }
        if (talkingTo >= 0) {
            if (!down) return;
            if (b == SDL_GAMEPAD_BUTTON_SOUTH) choose(0);
            if (b == SDL_GAMEPAD_BUTTON_EAST) choose(1);
            if (b == SDL_GAMEPAD_BUTTON_WEST) choose(2);
            if (b == SDL_GAMEPAD_BUTTON_NORTH) choose(3);
            return;
        }
        if (b == SDL_GAMEPAD_BUTTON_START && down) { menuOpen = true; renderer->setWorldPaused(true); return; }
        if (run != Run::IN) return;
        if (b == SDL_GAMEPAD_BUTTON_SOUTH) { if (down) attackDown(); else attackUp(); return; }
        if (!down) return;
        switch (b) {
            case SDL_GAMEPAD_BUTTON_EAST: renderer->handleRoll(); break;
            case SDL_GAMEPAD_BUTTON_WEST: spell(0); break;
            case SDL_GAMEPAD_BUTTON_NORTH: spell(1); break;
            case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: spell(2); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: spell(3); break;
            case SDL_GAMEPAD_BUTTON_DPAD_UP: interact(); break;
            case SDL_GAMEPAD_BUTTON_DPAD_LEFT: renderer->handleDodge(); break;
            case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: renderer->handleSwitchTarget(); break;
            case SDL_GAMEPAD_BUTTON_BACK: Renderer::cameraView_.store((Renderer::cameraView_.load() + 1) % 3); break;
            case SDL_GAMEPAD_BUTTON_RIGHT_STICK: spell(4); break;
            case SDL_GAMEPAD_BUTTON_LEFT_STICK: spell(5); break;
            default: break;
        }
    }

    // ------------------------------------------------ drawing
    double fpsT0 = 0; int fpsFrames = 0; float fps = 0;

    void bar(float x, float y, float w, float h, int pct, Rgba c, const char* label) {
        hud.rect(x - 2, y - 2, w + 4, h + 4, kDim);
        hud.rect(x, y, w * std::clamp(pct, 0, 100) / 100.0f, h, c);
        hud.text(x + 6, y + (h - hud.lineH(0.8f)) * 0.5f + 2, std::string(label) + " " + std::to_string(pct) + "%", kWhite, 0.8f);
    }

    void drawHud(int w, int h) {
        hud.scale = 2.0f * uiScale;
        float pad = 14 * uiScale, lh = hud.lineH();
        if (++fpsFrames, now() - fpsT0 >= 0.5) { fps = (float) (fpsFrames / (now() - fpsT0)); fpsFrames = 0; fpsT0 = now(); }

        if (menuOpen) { drawMenu(w, h); hud.draw(w, h); return; }

        // Top left: who you are, the bars, the objective.
        auto& p = renderer->pcHud_;
        hud.text(pad, pad, "Level " + std::to_string(p.level) + "  " + p.className, kGold);
        float by = pad + lh * 1.2f, bw = 260 * uiScale, bh = 16 * uiScale;
        bar(pad, by, bw, bh, p.health, kRed, "HP");
        bar(pad, by + bh + 6 * uiScale, bw, bh, p.mana, kBlue, "MP");
        bar(pad, by + 2 * (bh + 6 * uiScale), bw, bh, p.stamina, kGreen, "ST");
        float oy = by + 3 * (bh + 6 * uiScale) + 6 * uiScale;
        for (auto& l : wrap(hud, p.objective, w * 0.35f, 0.85f)) { hud.text(pad, oy, l, kWhite, 0.85f); oy += hud.lineH(0.85f); }

        // Top right: the frame rate, the test.
        std::string fr = std::to_string((int) std::lround(fps)) + " fps";
        hud.text(w - pad - hud.textWidth(fr), pad, fr, fps >= 55 ? kGreen : fps >= 30 ? kGold : kRed);
        if (current) hud.text(w - pad - hud.textWidth(current->name, 0.8f), pad + lh, current->name, kGrey, 0.8f);
        if (perfOpen) hud.text(w - pad - hud.textWidth("F3: perf in rifts_log.txt (PERF lines)", 0.7f), pad + lh * 2, "F3: perf in rifts_log.txt (PERF lines)", kGrey, 0.7f);

        // Bottom: the skill buttons, then what's in reach.
        if (run == Run::IN) {
            auto spells = renderer->getEquippedSpells();
            static const char* kKeys[6] = {"1", "2", "3", "4", "R", "T"};
            std::string line;
            for (int i = 0; i < 6; i++) {
                std::string n = i < (int) spells.size() && !spells[i].empty() ? spells[i] : "-";
                line += std::string(kKeys[i]) + " " + n + (i < 5 ? "    " : "");
            }
            float k = std::min(1.0f, (w - 2 * pad) / std::max(1.0f, hud.textWidth(line)));   // fits the width
            float sy = h - pad - hud.lineH(k);
            hud.rect(0, sy - 8 * uiScale, (float) w, hud.lineH(k) + 16 * uiScale, kDim);
            hud.text((w - hud.textWidth(line, k)) * 0.5f, sy, line, kWhite, k);
            auto f = split(renderer->interactTarget(), '|');
            if (f.size() >= 4 && atoi(f[0].c_str()) != 0 && talkingTo < 0) {
                std::string what = "E: " + (f[3].empty() ? std::string("use") : f[3]);
                hud.text((w - hud.textWidth(what)) * 0.5f, sy - lh * 1.6f, what, kGold);
            }
        } else if (run == Run::WAIT_READY || run == Run::SETTLE) {
            std::string s = "Setting up " + (current ? current->name : std::string()) + "...";
            hud.text((w - hud.textWidth(s, 1.2f)) * 0.5f, h * 0.45f, s, kGold, 1.2f);
        }

        if (p.died) { say("You fell, and woke at the last safe place.", 4); p.died = false; }
        if (talkingTo >= 0 && !reply.empty()) drawDialogue(w, h);
        if (!toast.empty() && now() < toastUntil) {
            float tw = hud.textWidth(toast, 0.9f);
            float ty = h * 0.3f;
            hud.rect((w - tw) * 0.5f - 12, ty - 8, tw + 24, hud.lineH(0.9f) + 12, kDim);
            hud.text((w - tw) * 0.5f, ty, toast, kWhite, 0.9f);
        }
        if (helpOpen) drawHelp(w, h);
        hud.draw(w, h);
    }

    void drawDialogue(int w, int h) {
        auto head = split(reply[0], '\x1f');
        float pw = std::min(w * 0.7f, 1100 * uiScale), px = (w - pw) * 0.5f, k = 0.95f;
        auto lines = wrap(hud, reply.size() > 1 ? reply[1] : "", pw - 40 * uiScale, k);
        int opts = std::max(0, (int) reply.size() - 2);
        float lh = hud.lineH(k), ph = lh * (2.2f + lines.size() + opts * 1.15f) + 24 * uiScale;
        float py = h - ph - 90 * uiScale;
        hud.rect(px, py, pw, ph, Rgba{10, 8, 6, 215});
        hud.rect(px, py, pw, 3 * uiScale, kGold);
        float y = py + 14 * uiScale;
        hud.text(px + 20 * uiScale, y, head[0], kGold, k); y += lh * 1.3f;
        for (auto& l : lines) { hud.text(px + 20 * uiScale, y, l, kWhite, k); y += lh; }
        y += lh * 0.4f;
        for (int i = 0; i < opts; i++) {
            auto f = split(reply[i + 2], '\x1f');
            std::string tag, lock; Rgba c = kWhite;
            for (size_t j = 1; j < f.size(); j++) {
                if (f[j].rfind("tag=", 0) == 0) tag = "[" + f[j].substr(4) + "] ";
                if (f[j].rfind("lock=", 0) == 0) lock = "   (" + f[j].substr(5) + ")";
                if (f[j] == "t=M") c = Rgba{120, 170, 240, 255};
                if (f[j] == "t=I") c = Rgba{230, 110, 90, 255};
            }
            if (!lock.empty()) c = kGrey;
            std::string label = (opts == 1 && tag.empty() && lock.empty()) ? "[Enter] " + f[0] : std::to_string(i + 1) + ". " + tag + f[0] + lock;
            hud.text(px + 30 * uiScale, y, label, c, k); y += lh * 1.15f;
        }
    }

    void drawMenu(int w, int h) {
        hud.rect(0, 0, (float) w, (float) h, Rgba{8, 6, 5, run == Run::NONE ? (uint8_t) 160 : (uint8_t) 200});
        float pad = 30 * uiScale, lh = hud.lineH(0.9f);
        hud.text(pad, pad, "RIFTS  -  PC test build", kGold, 1.4f);
        bool loading = !renderer;
        std::string sub = run == Run::NONE ? "Pick a test: arrows / mouse wheel, Enter or click. F1 keys, F11 full screen."
                                           : "Esc: back to the game. Picking another test restarts the game on it.";
        hud.text(pad, pad + hud.lineH(1.4f) + 4, loading ? "Loading the world..." : sub, kGrey, 0.8f);
        float top = pad + hud.lineH(1.4f) + hud.lineH(0.8f) + 24 * uiScale;
        int visible = std::max(5, (int) ((h - top - pad - lh * 3) / lh));
        if (menuSel < menuTop) menuTop = menuSel;
        if (menuSel >= menuTop + visible) menuTop = menuSel - visible + 1;
        float y = top;
        int lastGroup = -1;
        listTop = top; listLh = lh; listFirst = menuTop; listCount = 0;
        for (int i = menuTop; i < (int) rows.size() && i < menuTop + visible; i++) {
            auto [g, m] = rows[i];
            const TestMode& t = groups[g].modes[m];
            if (g != lastGroup && (i == menuTop || m == 0)) lastGroup = g;
            std::string label = groups[g].name + "  /  " + t.name;
            bool sel = i == menuSel;
            if (sel) hud.rect(pad - 8, y - 4, w * 0.5f, lh, Rgba{90, 70, 30, 170});
            hud.text(pad, y, label, t.needsMenus ? kGrey : sel ? kGold : kWhite, 0.9f);
            y += lh; listCount++;
        }
        // The chosen test's description on the right.
        const TestMode& t = groups[rows[menuSel].first].modes[rows[menuSel].second];
        float rx = w * 0.55f, ry = top;
        hud.text(rx, ry, t.name, kGold, 1.1f); ry += hud.lineH(1.1f) * 1.3f;
        for (auto& l : wrap(hud, t.about, w * 0.4f, 0.85f)) { hud.text(rx, ry, l, kWhite, 0.85f); ry += hud.lineH(0.85f); }
        if (!toast.empty() && now() < toastUntil) hud.text(pad, h - pad - lh, toast, kGold, 0.85f);
    }
    float listTop = 0, listLh = 1; int listFirst = 0, listCount = 0;

    void drawHelp(int w, int h) {
        static const char* kLines[] = {
            "KEYS", "WASD / arrows   move", "Right mouse drag   look (turn the camera)", "Mouse wheel   zoom",
            "Left click / F   attack (hold for heavy)", "1 2 3 4   skills", "R  T   ultimates", "Space   roll      Shift   dodge",
            "Tab   switch target", "E   talk / use / mine", "V   camera view (top, close, first person)", "P   pause",
            "Esc   test list", "F11   full screen      F12   screenshot", "",
            "CONTROLLER", "Left stick move, right stick look", "A attack (hold heavy), B roll, X Y LB RB skills",
            "Stick clicks: ultimates, D-pad up: use, left: dodge, right: target", "Back: camera view, Start: test list", "",
            "In a talk: 1-9 or Enter to answer.", "Not here yet (step 15): inventory, forge, skills, map, saving."};
        float k = 0.85f, lh = hud.lineH(k), pw = 720 * uiScale, ph = lh * (sizeof(kLines) / sizeof(kLines[0]) + 1);
        float px = (w - pw) * 0.5f, py = (h - ph) * 0.5f;
        hud.rect(px - 16, py - 16, pw + 32, ph + 32, Rgba{10, 8, 6, 225});
        float y = py;
        for (const char* l : kLines) { hud.text(px, y, l, (l[0] >= 'A' && l[0] <= 'Z' && l[1] >= 'A' && l[1] <= 'Z') ? kGold : kWhite, k); y += lh; }
    }

    void takeShot(int w, int h) {
        std::vector<uint8_t> px((size_t) w * h * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
        FILE* f = fopen(pendingShot.c_str(), "wb");
        if (!f) { say("Couldn't write " + pendingShot); pendingShot.clear(); return; }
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
};

App* gApp = nullptr;

void beforeSwap(Renderer&) {
    App& a = *gApp;
    int w, h; SDL_GetWindowSizeInPixels(a.window, &w, &h);
    a.drawHud(w, h);
    if (!a.pendingShot.empty()) a.takeShot(w, h);
}

std::string findAssets(const std::string& exeDir) {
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
    app.exePath = pcExePath();
    std::string exeDir = app.exePath.substr(0, app.exePath.find_last_of("\\/"));
    int winW = 1600, winH = 900; bool fullscreen = false, list = false;
    std::string scriptArg, menuShot;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--test") app.startTestName = next();
        else if (a == "--assets") app.assetsArg = next();
        else if (a == "--size") { auto s = next(); sscanf(s.c_str(), "%dx%d", &winW, &winH); }
        else if (a == "--fullscreen") fullscreen = true;
        else if (a == "--gender") app.gender = atoi(next().c_str());
        else if (a == "--script") scriptArg = next();
        else if (a == "--list") list = true;
        else if (a == "--menushot") menuShot = next();   // (checks) a picture of the test list, then quit
    }
    app.buildRows();
    if (list) {
        for (auto& g : app.groups) for (auto& m : g.modes) printf("%s / %s%s\n", g.name.c_str(), m.name.c_str(), m.needsMenus ? "  (needs step 15)" : "");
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

    // The biggest models start parsing on worker threads now, as the phone does at launch.
    SkeletalModel::prefetch(pc_assetManager(), SkeletalModel::startupModels(), 3);

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) { aout << "SDL_Init failed: " << SDL_GetError() << std::endl; return 1; }
    app.window = SDL_CreateWindow("Rifts (PC test)", winW, winH,
                                  SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | (fullscreen ? SDL_WINDOW_FULLSCREEN : 0));
    if (!app.window) { aout << "SDL_CreateWindow failed: " << SDL_GetError() << std::endl; return 1; }
    app.density = SDL_GetWindowPixelDensity(app.window);
    app.uiScale = std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
    void* hwnd = SDL_GetPointerProperty(SDL_GetWindowProperties(app.window), SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr);

    // The engine, on the window, with ANGLE's EGL (Renderer::initRenderer, unchanged).
    app.activity.assetManager = pc_assetManager();
    app.glue.window = (ANativeWindow*) hwnd;
    app.glue.activity = &app.activity;
    auto t0 = std::chrono::steady_clock::now();
    app.renderer = new Renderer(&app.glue);
    app.glue.userData = app.renderer;
    SkeletalModel::endPrefetch();
    aout << "PC: engine up in " << std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() << " s ("
         << (const char*) glGetString(GL_RENDERER) << ")" << std::endl;
    app.hud.init();
    Renderer::beforeSwap_ = beforeSwap;

    if (!app.startTestName.empty()) {
        if (const TestMode* m = app.findTest(app.startTestName)) {
            for (size_t i = 0; i < app.rows.size(); i++)
                if (&app.groups[app.rows[i].first].modes[app.rows[i].second] == m) app.menuSel = (int) i;
            app.startTest(*m);
        } else app.say("No test called \"" + app.startTestName + "\" (--list shows them).");
    }

    double last = app.now();
    bool running = true;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
                case SDL_EVENT_QUIT: running = false; break;
                case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP:
                    app.onKey(e.key.scancode, e.type == SDL_EVENT_KEY_DOWN, e.key.repeat); break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
                    bool down = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    float x = e.button.x * app.density, y = e.button.y * app.density;
                    if (app.menuOpen) {
                        if (down && e.button.button == SDL_BUTTON_LEFT && y >= app.listTop) {
                            int i = app.listFirst + (int) ((y - app.listTop) / app.listLh);
                            if (i >= 0 && i < app.listFirst + app.listCount) {
                                if (i == app.menuSel || e.button.clicks >= 2) app.startTest(app.groups[app.rows[i].first].modes[app.rows[i].second]);
                                else app.menuSel = i;
                            }
                        }
                        break;
                    }
                    if (e.button.button == SDL_BUTTON_RIGHT) {
                        app.renderer->queueLook(down ? 0 : 2, 1, x, y);
                        app.lookDragging = down;
                    } else if (e.button.button == SDL_BUTTON_LEFT && app.run == App::Run::IN && app.talkingTo < 0) {
                        if (down) app.attackDown(); else app.attackUp();
                    }
                    break;
                }
                case SDL_EVENT_MOUSE_MOTION:
                    if (app.lookDragging) app.renderer->queueLook(1, 1, e.motion.x * app.density, e.motion.y * app.density);
                    break;
                case SDL_EVENT_MOUSE_WHEEL:
                    if (app.menuOpen) app.menuSel = std::clamp(app.menuSel - (int) e.wheel.y, 0, (int) app.rows.size() - 1);
                    else Renderer::debugCamZoom_.store(std::clamp(Renderer::debugCamZoom_.load() - e.wheel.y * 0.08f, 0.1f, 1.0f));
                    break;
                case SDL_EVENT_GAMEPAD_ADDED:
                    if (!app.pad) { app.pad = SDL_OpenGamepad(e.gdevice.which); if (app.pad) app.say(std::string("Controller: ") + SDL_GetGamepadName(app.pad), 3); }
                    break;
                case SDL_EVENT_GAMEPAD_REMOVED:
                    if (app.pad && SDL_GetGamepadID(app.pad) == e.gdevice.which) { SDL_CloseGamepad(app.pad); app.pad = nullptr; }
                    break;
                case SDL_EVENT_GAMEPAD_BUTTON_DOWN: case SDL_EVENT_GAMEPAD_BUTTON_UP:
                    app.onPadButton((SDL_GamepadButton) e.gbutton.button, e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN); break;
                case SDL_EVENT_WINDOW_DISPLAY_SCALE_CHANGED:
                    app.density = SDL_GetWindowPixelDensity(app.window);
                    app.uiScale = std::max(1.0f, SDL_GetWindowDisplayScale(app.window));
                    break;
                default: break;
            }
        }
        double t = app.now();
        float dt = (float) std::min(0.1, t - last); last = t;
        static double menuShotAt = t + 2.0;
        if (!menuShot.empty() && t > menuShotAt) {
            if (app.pendingShot.empty() && menuShotAt > 0) { app.pendingShot = menuShot; menuShotAt = 0; app.menuSel = 20; }
            else if (app.pendingShot.empty()) running = false;
        }
        app.stepRun();
        app.pollDialogue();
        app.updateMove();
        app.padLookStep(dt);
        if (app.renderer->hasValidSurface()) {
            app.renderer->handleInput();
            app.renderer->render();
        }
    }
    Renderer::beforeSwap_ = nullptr;
    delete app.renderer;
    if (app.pad) SDL_CloseGamepad(app.pad);
    SDL_DestroyWindow(app.window);
    SDL_Quit();
    if (pc_logFile()) fclose(pc_logFile());
    return 0;
}
