#include "Shell.h"
#include "Screens.h"

#include <cstring>
#include <algorithm>
#include <cmath>
#include <ctime>

#include "Account.h"
#include "AndroidOut.h"
#include "Legendary.h"
#include "Renderer.h"
#include "TownSystem.h"
#include "Tutorial.h"

namespace ui {

namespace {
constexpr int kScene = 99;          // StoryDirector::kScene
constexpr int kInterrupt = 1000;    // StoryDirector::kInterrupt
constexpr char kSep = '\x1f';

std::vector<std::string> split(const std::string& s, char sep) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == sep) { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}
// "Haska\x1fband=G\x1fok=..." -> "Haska" and its fields.
std::pair<std::string, std::vector<std::pair<std::string, std::string>>> fields(const std::string& s) {
    auto parts = split(s, kSep);
    std::vector<std::pair<std::string, std::string>> f;
    for (size_t i = 1; i < parts.size(); i++) {
        auto eq = parts[i].find('=');
        if (eq == std::string::npos) f.emplace_back(parts[i], "");
        else f.emplace_back(parts[i].substr(0, eq), parts[i].substr(eq + 1));
    }
    return {parts[0], f};
}
std::string field(const std::vector<std::pair<std::string, std::string>>& f, const char* key) {
    for (auto& kv : f) if (kv.first == key) return kv.second;
    return "";
}
bool hasField(const std::vector<std::pair<std::string, std::string>>& f, const char* key) {
    for (auto& kv : f) if (kv.first == key) return true;
    return false;
}
Color bandColour(const std::string& b) {
    if (b == "G") return col::green;
    if (b == "A") return col::amber;
    if (b == "R") return col::red;
    return col::text;
}
std::string slug(const std::string& name) {
    std::string out; bool sep = false;
    for (char ch : name) {
        unsigned char c = (unsigned char) std::tolower((unsigned char) ch);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (sep && !out.empty()) out += '_'; out += (char) c; sep = false; }
        else sep = true;
    }
    return out;
}
std::string slotKey(int slot) { return "character_" + std::to_string(slot); }
}  // namespace

Shell::Shell(Renderer& rr, Platform& p, AAssetManager* am) : r(rr), plat(p) {
    ui.init(am);
    groups = testGroups();
    for (auto& line : split(plat.load("settings"), '\n')) {
        auto eq = line.find('=');
        if (eq != std::string::npos) settings_[line.substr(0, eq)] = atoi(line.c_str() + eq + 1);
    }
    // The account (Account.h): one per install, shared by every slot.
    std::string acc = plat.load("account");
    if (!acc.empty()) { std::lock_guard<std::mutex> g(accountMutex()); account().deserialize(acc); }
    applySettings();
    sound_ = std::make_unique<Sound>(*this, plat.audio());
    ui.onSound = [this](const char* name) { sfx(name); };
    push(makeTitle());
}

Shell::~Shell() = default;

bool Shell::engineReady() const { return true; }

// ------------------------------------------------------------------ the frame

void Shell::frame(int w, int h, float dtIn, const Input& in) {
    dt = dtIn; time += dt;
    if (++fpsFrames_, time - fpsT0_ >= 0.5) { fps = (float) (fpsFrames_ / (time - fpsT0_)); fpsFrames_ = 0; fpsT0_ = time; }
    // Px per dp: the phone's layouts are in dp for a screen about 400 dp tall; 720 px of window is 1.6.
    ui.s = std::clamp(h / 450.0f, 1.0f, 4.0f);

    pollEngine();
    stepTest();
    for (auto& s : stack_) s->tick(*this, dt);

    ui.begin(w, h, in);
    bool hud = inGame() && !hudHidden && (stack_.empty() || stack_.back()->showsHud());
    {   // the film bars ease in and out (the phone's 0.18 a 33 ms tick, at any frame rate)
        float cine[3]; r.cinematicState(cine);
        bool showing = inGame() && (stack_.empty() || stack_.back()->showsHud());
        float want = showing && cine[0] > 0.5f ? 1.0f : 0.0f;
        bars_ += (want - bars_) * (1.0f - std::pow(0.82f, std::min(dt, 0.1f) / 0.033f));
        if (std::fabs(want - bars_) < 0.01f) bars_ = want;
    }
    if (hud && bars_ < 0.99f) { ui.c.fade = 1.0f - bars_; drawHud(); ui.c.fade = 1.0f; }   // the HUD gives way to the shot
    if (inGame()) drawFilm((float) w, (float) h);
    if (talking() && (stack_.empty() || stack_.back()->showsHud())) drawDialogue();
    if (testRun_ == TestRun::WAIT_READY || testRun_ == TestRun::SETTLE) {
        // A test sets itself up behind this (the phone keeps its test menu up the same way).
        ui.backdrop();
        ui.plaque(Rect::centered(w * 0.5f, h * 0.4f, ui.dp(420), ui.dp(100)), "RIFTS", "Test mode", 34);
        std::string s = "Setting up " + test_->name + "...";
        ui.text(s, w * 0.5f, h * 0.4f + ui.dp(70), 15, col::goldLight, Align::CENTER);
    } else if (!stack_.empty()) {
        Screen* s = stack_.back().get();
        // Esc / B: the top screen's onBack says whether it closes.
        if (in.escape && !ui.modalOpen() && ui.focus.empty()) { if (s->onBack(*this)) pop(); }
        else {
            // A menu on a wide window keeps to 16:10 in the middle (its backdrop still fills the window): laid out
            // edge to edge, the phone's screens stretched across a PC monitor (Cameron, 15 Dec). Screens drawn over
            // the live scene (the creator, the forge, the HQ table, buildings) keep the whole window.
            static const char* kFramed[] = {"pause", "settings", "controls", "death", "notyet", "inventory", "character", "skills",
                                            "journal", "board", "cards", "dungeons", "stage_result", "research", "shop",
                                            "territory", "title", "slots", "tests"};
            bool framed = std::any_of(std::begin(kFramed), std::end(kFramed), [&](const char* n) { return std::strcmp(n, s->name()) == 0; });
            float fw = std::min((float) w, std::floor(h * 1.6f));
            framed = framed && fw < w - 2;
            if (framed) ui.setFrame(std::floor((w - fw) * 0.5f), (int) fw);
            ui.navGather = true; s->draw(ui, *this); ui.navGather = false;
            if (framed) ui.clearFrame();
        }
    }
    ui.navGather = true; ui.drawModal(); ui.navGather = false;
    ui.drawNav();
    if (inGame()) drawApprovals(dt);
    if (talking()) ui.toastArea = {w * 0.2f, ui.dp(6), w * 0.6f, ui.dp(44)};   // up in the bars, not over what's being said
    ui.drawToast(dt);
    if (inGame()) drawBanner((float) w, (float) h);
    if (inGame()) drawCutIn((float) w, (float) h);   // over the toasts: it's gone in under a second
    if (showFps) {
        std::string f = std::to_string((int) std::lround(fps)) + " fps";
        ui.textShadow(f, w - ui.dp(10), ui.dp(6), 12, fps >= 55 ? col::green : fps >= 30 ? col::gold : col::red, Align::RIGHT);
    }
    ui.end();
    dead_.clear();
    syncPause();
    // A menu opening over the game, or closing back to it (MainActivity.switchUI); then the frame's sound.
    bool menuUp = inGame() && !stack_.empty() && !stack_.back()->showsHud();
    if (menuUp != menuUp_) { sfx(menuUp ? "menu_open" : "menu_close"); menuUp_ = menuUp; }
    if (sound_) sound_->frame(dt);
}

void Shell::syncPause() {
    bool paused = phase == Phase::TITLE ? !(testRun_ == TestRun::WAIT_READY || testRun_ == TestRun::SETTLE)
                                        : (!stack_.empty() && stack_.back()->pausesWorld());
    if (paused != lastPaused_) { r.setWorldPaused(paused); lastPaused_ = paused; }
}

// What the engine says each frame (MainActivity's polling handlers).
void Shell::pollEngine() {
    if (!inGame()) return;
    auto& p = r.pcHud_;
    if (p.died) { p.died = false; closeTalk(); closeAll(); push(makeDeath()); }
    if (p.openShop) { p.openShop = false; closeTalk(); push(makeShop(1)); }
    if (p.openForge) { p.openForge = false; closeTalk(); push(makeSmithy()); }
    bool hudShowing = stack_.empty();
    // Walking away ends a conversation; a scene ends only when it's read.
    if (talkingTo_ >= 0 && talkingTo_ != kScene && (!hudShowing || !r.npcInRange(talkingTo_))) closeTalk();
    if (talkingTo_ == kScene && !r.storySceneWaiting() && reply_.empty()) closeTalk();
    if (talkingTo_ < 0 && hudShowing && r.storySceneWaiting()) openTalk(kScene);
    if (hudShowing && r.takeDemoEnded() && !savesOff)
        ui.confirm("The end of the demo", "That's the end of Act 1 for now. You can keep exploring the steppe.", nullptr, "Continue", "");
    if (r.takeAutoArrived()) toast("You've reached the waypoint");
    // A beaten boss awaiting your verdict (kill, trial, collar...): asked as the phone asks it (MainActivity.showFateDialog).
    // The Collar Room is full: make a place (free or kill a general of the same kind), then the collar goes on.
    if (!fateFull_.empty() && !ui.modalOpen()) {
        std::vector<std::string> names, labels;
        { std::string n; for (char ch : fateFull_ + ",") { if (ch == ',') { if (!n.empty()) names.push_back(n); n.clear(); } else n += ch; } }
        fateFull_.clear();
        std::vector<std::string> acts;
        for (const auto& n : names) {
            labels.push_back("Free " + n); acts.push_back("free:" + n);
            labels.push_back("Kill " + n); acts.push_back("kill:" + n);
        }
        labels.push_back("Back to the verdict"); acts.push_back("");
        r.setWorldPaused(true);
        ui.choice("Your Collar Room is full", "Make a place: free one of your generals (they stay with you if they trust you more than they fear you) "
                  "or kill one. Building up the Hall makes more room.", labels, [this, acts](int i) {
            if (!acts[i].empty()) {
                std::string a = r.chooseFate(acts[i]);
                std::string res = r.chooseFate("collar");
                toast(a.substr(a.find('|') + 1) + " " + res.substr(res.find('|') + 1), 5.0f);
            }
            fateNext_ = time + 0.5;   // "Back": the verdict is asked again
            r.setWorldPaused(false);
        });
    }
    if (hudShowing && talkingTo_ < 0 && !ui.modalOpen() && time >= fateNext_) {
        fateNext_ = time + 0.5;
        std::string f = r.pendingFate();
        if (!f.empty()) showFate(f);
    }
    { auto res = r.takeStageResult(); if (!res.empty()) if (auto sc = makeStageResult(res)) { closeTalk(); push(std::move(sc)); } }
    for (auto& c : r.takeBoardCelebrations()) addBanner(c);
    if (stack_.empty() && r.pollAutosave()) saveGame(true);
    // The HUD's controls appear as the story gives them; the moment one is given says what it does.
    int now = r.hudUnlocks();
    if (unlocked_ != -1 && (now & ~unlocked_)) {
        // Nor are the lessons' own buttons: they teach them (as on the phone).
        int news = now & ~unlocked_;
        if (r.tutorialShown() & 15) news &= ~(int) (HudUnlock::MAGIC | HudUnlock::DODGE | HudUnlock::ROLL);
        introduce(news);   // (what a save already had when it loaded isn't news)
    }
    unlocked_ = now;
    // The first boss: what's different about him.
    if (std::string fight = r.storyFight(); fight != fightWas_) {
        fightWas_ = fight;
        if (fight == "proctor") {
            tips_.push_back({"Deep red: get clear", "His heavy blows go through a guard. " + keys.label(Act::ROLL) + " rolls, " + keys.label(Act::DODGE) + " dodges.", "act_roll"});
            tips_.push_back({"Then heal", keys.label(Act::HEAL) + " drinks a potion, once you've got clear of him.", "icons/items/health_potion.png"});
        }
    }
    // The town view: off when it can't be, on once a trip asked for it has arrived, a clicked plot opens.
    bool canTown = r.townViewAvailable();
    if (townOn_ && !canTown) setTownView(false);
    if (townPending_ && canTown && hudShowing) { townPending_ = false; setTownView(true); }
    else if (townPending_ && time > townPendingUntil_) townPending_ = false;
    if (townOn_ && hudShowing) {
        int plot = r.takeTownPick();
        if (plot >= 0) { sfx("blip"); push(makeBuilding(plot)); }
    }
}

void Shell::setTownView(bool on) {
    bool was = townOn_;
    townOn_ = on;
    Renderer::townView_.store(on);
    if (on) r.handleMove(0.0f, 0.0f);
    if (on && !was) toast("Town view: click a plot to build or upgrade. Drag to look round, the wheel zooms, ROTATE shows another side. WALK to go back down.", 6);
}

void Shell::openTownView() {
    if (r.townViewAvailable()) { closeAll(); setTownView(true); return; }
    std::string why = r.travelToSettlement();
    if (!why.empty()) { toast(why); return; }
    closeAll();
    townPending_ = true;
    townPendingUntil_ = time + 15.0;
}

// ------------------------------------------------------------------ the stack

void Shell::push(std::unique_ptr<Screen> s) {
    if (!s) return;
    ui.focus.clear();
    stack_.push_back(std::move(s));
}

void Shell::pop() {
    if (stack_.empty()) return;
    ui.focus.clear();
    dead_.push_back(std::move(stack_.back()));
    stack_.pop_back();
    if (stack_.empty() && phase == Phase::TITLE) push(makeTitle());
}

void Shell::replace(std::unique_ptr<Screen> s) {
    if (!stack_.empty()) { dead_.push_back(std::move(stack_.back())); stack_.pop_back(); }
    push(std::move(s));
}

void Shell::closeAll() {
    ui.focus.clear();
    for (auto& s : stack_) dead_.push_back(std::move(s));
    stack_.clear();
}

// Cutscenes on screen (Cinematic.kt): the engine's fade (to or from black or white) over the world, the bars
// over that; the dialogue panel draws after, so the lines stay readable through a fade.
void Shell::drawFilm(float W, float H) {
    float cine[3]; r.cinematicState(cine);
    bool showing = stack_.empty() || stack_.back()->showsHud();
    float f = showing ? std::clamp(cine[1], 0.0f, 1.0f) : 0.0f;
    if (f > 0.003f) ui.c.fill({0, 0, W, H}, cine[2] > 0.5f ? Color{255, 255, 255, (uint8_t) (255 * f)} : Color{0, 0, 0, (uint8_t) (255 * f)});
    float h = std::round(H * 0.11f * bars_);
    if (h > 0) { ui.c.fill({0, 0, W, h}, Color{0, 0, 0, 255}); ui.c.fill({0, H - h, W, h}, Color{0, 0, 0, 255}); }
}

// The cinematic skills' cut-in (CutIn.kt, docs/CINEMATIC.md D): a name shows the banner and a flash, "!" a
// flash alone. Low on the screen, tilted 6 degrees: in fast from the right, a held beat drifting slowly at
// the middle, then away to the left. Takes no clicks; the fight goes on under it.
void Shell::drawCutIn(float W, float H) {
    for (auto& c : r.takeCineCues()) {
        bool bang = c == "!";
        flashAt_ = time; flashA_ = bang ? 0.55f : 0.85f; flashDur_ = bang ? 0.26f : 0.42f;
        if (!bang) { cutName_ = c; for (auto& ch : cutName_) ch = (char) toupper((unsigned char) ch); cutAt_ = time; }
    }
    float ft = (float) (time - flashAt_) / flashDur_;
    if (ft >= 0 && ft < 1) {   // DecelerateInterpolator: quick to fade, then slow
        float k = 1.0f - (1.0f - (1.0f - ft) * (1.0f - ft));
        ui.c.fill({0, 0, W, H}, Color{255, 255, 255, (uint8_t) (255 * flashA_ * k)});
    }
    float t = (float) (time - cutAt_);
    if (t < 0 || t > 0.85f || cutName_.empty()) return;
    float bandW = ui.dp(560), bandH = ui.dp(86);
    float mid = (W - bandW) / 2.0f, x, a = 1.0f;
    if (t < 0.17f) { float u = t / 0.17f; float e = 1.0f - std::pow(1.0f - u, 4.0f); x = W + (mid + ui.dp(20) - W) * e; }
    else if (t < 0.69f) { float u = (t - 0.17f) / 0.52f; x = mid + ui.dp(20) - ui.dp(40) * u; }
    else { float u = (t - 0.69f) / 0.16f; float e = u * u * u * u; x = mid - ui.dp(20) + (-bandW - ui.dp(40) - (mid - ui.dp(20))) * e; a = 1.0f - 0.4f * e; }
    Rect band{x, H - ui.dp(70) - bandH, bandW, bandH};
    ui.c.setTurn(band.cx(), band.cy(), -6.0f);
    ui.panel(band, "ui_title_plaque", col::white.alpha(a));
    float size = 30;
    while (size > 14 && ui.textWidth(cutName_, size) > bandW - ui.dp(60)) size -= 1;
    ui.textShadow(cutName_, band.cx(), band.cy() - ui.lineH(size) * 0.45f, size, Color{250, 226, 160, 255}.alpha(a), Align::CENTER);
    ui.c.setTurn(0, 0, 0);
}

bool Shell::screenOpen(const char* name) const {
    for (auto& s : stack_) if (std::string(s->name()) == name) return true;
    return false;
}

bool Shell::worldInput() const {
    // A small window over the game (the loot) leaves the world its input, as on the phone.
    bool clear = stack_.empty() || (stack_.back()->showsHud() && !stack_.back()->pausesWorld());
    return inGame() && clear && !talking() && !ui.modalOpen() && testRun_ != TestRun::WAIT_READY && testRun_ != TestRun::SETTLE;
}

bool Shell::key(Key k) {
    if (ui.modalOpen() || !ui.focus.empty()) return false;
    if (!inGame()) return false;
    bool menus = (r.hudUnlocks() & HudUnlock::MENU) != 0 || savesOff;
    auto toggle = [&](const char* name, auto make) {
        if (top() && std::string(top()->name()) == name) { if (top()->onBack(*this)) pop(); return true; }
        if (!stack_.empty() && std::string(top()->name()) != "pause") return false;
        closeAll(); closeTalk(); push(make()); return true;
    };
    switch (k) {
        case Key::MENU:
            if (!stack_.empty()) { if (top()->onBack(*this)) pop(); return true; }
            if (talking() && talkingTo_ != kScene) { closeTalk(); return true; }
            push(makePause()); return true;
        case Key::INVENTORY: return menus && toggle("inventory", [] { return makeInventory(); });
        case Key::CHARACTER: return menus && toggle("character", [] { return makeCharacter(); });
        case Key::SKILLS: return menus && toggle("skills", [] { return makeSkills(); });
        case Key::JOURNAL: return toggle("journal", [] { return makeJournal(); });
        case Key::MAP: return toggle("map", [] { return makeMap(); });
        case Key::USE: if (worldInput()) { interact(); return true; } return false;
        default: return false;
    }
}

// ------------------------------------------------------------------ dialogue (CampDialogue.kt)

void Shell::openTalk(int npc) {
    if (npc < 0) return;
    if (npc != kScene && npc < 200 && !r.npcInRange(npc)) return;
    talkingTo_ = npc;
    auto rep = r.campDialogue(npc, -1);
    reply_.clear();
    // The reply goes through choose's path so its commands (@close, @shop) are handled the same way.
    const std::string first = rep.empty() ? "@close" : rep[0];
    if (first == "@close" || first == "@shop" || first == "@forge") { closeTalk(); if (first == "@shop") push(makeShop(1)); if (first == "@forge") push(makeSmithy()); return; }
    reply_ = std::move(rep);
}

namespace { constexpr float kApprovalsFor = 5.5f; }

void Shell::answer(const std::string& with) {
    if (talkingTo_ < 0 || reply_.size() < 3) return;
    size_t pick = 2;
    for (size_t i = 2; !with.empty() && i < reply_.size(); i++) if (reply_[i].find(with) != std::string::npos) { pick = i; break; }
    aout << "TALK: " << fields(reply_[0]).first << ": " << reply_[1] << " -> " << fields(reply_[pick]).first << std::endl;
    choose((int) pick - 2);
}

void Shell::choose(int option) {
    if (talkingTo_ < 0) return;
    if (option != kInterrupt) {
        if (option < 0 || option + 2 >= (int) reply_.size()) return;
        auto [text, f] = fields(reply_[option + 2]);
        if (hasField(f, "lock")) return;   // a locked response shows what stronger Mercy or Iron would open
    }
    auto rep = r.campDialogue(talkingTo_, option);
    // Approval lines can ride on any reply, a closing one too.
    std::vector<std::pair<std::string, std::string>> oks;
    for (auto& line : rep) for (auto& kv : fields(line).second) if (kv.first == "ok") {
        auto colon = kv.second.rfind(':');
        oks.push_back(colon == std::string::npos ? std::make_pair(kv.second, std::string("W")) : std::make_pair(kv.second.substr(0, colon), kv.second.substr(colon + 1)));
    }
    if (!oks.empty()) { approvals_ = oks; approvalsT_ = kApprovalsFor; }
    const std::string first = rep.empty() ? "@close" : rep[0];
    if (first == "@close" || first == "@shop" || first == "@forge") {
        closeTalk();
        if (first == "@shop") push(makeShop(1));
        if (first == "@forge") push(makeSmithy());
        return;
    }
    reply_ = std::move(rep);
}

void Shell::closeTalk() {
    if (talkingTo_ < 0) return;
    talkingTo_ = -1;
    reply_.clear();
    r.storyPanelClosed();
}

// Who approves of your last answer, and what it did for your Mercy or Iron: at the left, clear of the words, each line in
// its colour (the phone's CampDialogue puts them under its box).
void Shell::drawApprovals(float dt) {
    if (approvalsT_ <= 0.0f || approvals_.empty()) return;
    approvalsT_ -= dt;
    float k = std::clamp(std::min(approvalsT_ / 0.6f, (kApprovalsFor - approvalsT_) / 0.25f), 0.0f, 1.0f);
    float lh = ui.lineH(15) + ui.dp(3), w = 0;
    for (auto& a : approvals_) w = std::max(w, ui.textWidth(a.first, 15));
    Rect box{ui.dp(24), ui.height() * 0.30f, w + ui.dp(36), approvals_.size() * lh + ui.dp(16)};
    ui.c.fill(box, Color{8, 9, 14, (uint8_t) (205 * k)});
    float y = box.y + ui.dp(8);
    for (auto& a : approvals_) {
        Color c = a.second == "M" ? col::mercy : a.second == "I" ? col::iron : bandColour(a.second);
        ui.c.fill({box.x, y, ui.dp(3), lh - ui.dp(3)}, c.alpha(k));
        ui.textShadow(a.first, box.x + ui.dp(16), y, 15, c.alpha(k), Align::LEFT);
        y += lh;
    }
}

void Shell::drawDialogue() {
    Ui::Prose plain(ui);
    if (reply_.size() < 2) return;
    float W = (float) ui.width(), H = (float) ui.height();
    auto [name, f] = fields(reply_[0]);
    std::string band = field(f, "band");
    std::vector<std::pair<std::string, std::vector<std::pair<std::string, std::string>>>> opts;
    for (size_t i = 2; i < reply_.size(); i++) opts.push_back(fields(reply_[i]));
    bool isList = opts.size() > 1 || std::any_of(opts.begin(), opts.end(), [](auto& o) { return !o.second.empty(); });

    // As wide as its words need, between a readable minimum and about half the screen: one short line
    // in a box across the whole screen stretched the frame (15 Dec).
    float pad = ui.dp(22), lineSize = 14, lh = ui.lineH(lineSize);
    float need = std::max(ui.textWidth(reply_[1], lineSize), ui.textWidth(name, 16));
    for (auto& [text, of] : opts) {
        std::string tag = field(of, "tag"), lock = field(of, "lock");
        need = std::max(need, ui.textWidth(text, 13) + (tag.empty() ? 0 : ui.textWidth("[" + tag + "] ", 13))
                               + (hasField(of, "lock") ? ui.textWidth("   " + lock, 11) + ui.dp(18) : 0) + ui.dp(44));
    }
    float maxW = std::min(W - ui.dp(40), std::max(ui.dp(420), std::min(ui.dp(560), W * 0.5f)));
    float pw = std::clamp(need + 2 * pad, std::min(ui.dp(380), maxW), maxW);
    auto lines = ui.font.wrap(reply_[1], ui.dp(lineSize), pw - 2 * pad);
    float optH = ui.dp(36), gap = ui.dp(4);
    float ph = pad + ui.lineH(16) + ui.dp(6) + lines.size() * lh + ui.dp(14) + (isList ? opts.size() * (optH + gap) : optH) + pad;
    Rect p{(W - pw) * 0.5f, H - ph - ui.dp(16), pw, ph};
    ui.panel(p);
    float y = p.y + pad;
    { float keep = ui.font.smallBelow; ui.font.smallBelow = 0; ui.text(name, p.x + pad, y, 16, band.empty() ? col::gold : bandColour(band)); ui.font.smallBelow = keep; }   // (the name in Cinzel)
    y += ui.lineH(16) + ui.dp(6);
    for (auto& l : lines) { ui.text(l, p.x + pad, y, lineSize, col::text); y += lh; }
    y += ui.dp(14);
    // Keys: 1-9 pick, Enter / Space the first.
    int picked = -1;
    if (!ui.in.typed.empty()) { char c = ui.in.typed[0]; if (c >= '1' && c <= '9') picked = c - '1'; }
    if (ui.in.enter) picked = 0;
    if (!isList) {
        if (!opts.empty()) {
            float bw = std::max(ui.dp(140), ui.textWidth(opts[0].first, 13) + ui.dp(40));
            if (ui.button({p.right() - pad - bw, y, bw, optH}, opts[0].first, goldButton()) || picked == 0) { choose(0); return; }
        }
    } else {
        for (size_t i = 0; i < opts.size(); i++) {
            auto& [text, of] = opts[i];
            std::string tone = field(of, "t"), lock = field(of, "lock"), tag = field(of, "tag");
            bool locked = hasField(of, "lock");
            Rect row{p.x + pad, y, p.w - 2 * pad, optH};
            bool held = !locked && ui.in.down && row.has(ui.in.mx, ui.in.my);
            ui.c.nine(ui.nine(i == 0 && !locked ? (held ? "ui_button_gold_pressed" : "ui_button_gold") : (held ? "ui_button_steel_pressed" : "ui_button_steel")),
                      row, ui.s * 0.5f, locked ? Color{200, 200, 200, 190} : ui.hovered(row) ? Color{255, 248, 235, 255} : col::white);
            Color c = locked ? col::locked : tone == "M" ? col::mercy : tone == "I" ? col::iron : (i == 0 ? col::goldLight : col::text);
            float x = row.x + ui.dp(30), ty = row.cy() - ui.lineH(13) * 0.42f;
            if (locked) { ui.c.imageFit(ui.tex("act_locked"), {row.x + ui.dp(8), row.cy() - ui.dp(10), ui.dp(20), ui.dp(20)}); }
            ui.text(std::to_string(i + 1), row.x + ui.dp(14) + (locked ? ui.dp(18) : 0), ty, 11, col::goldDim);
            if (!tag.empty()) x += ui.text("[" + tag + "] ", x, ty, 13, locked ? col::locked : col::tagGold);
            x += ui.text(text, x, ty, 13, c);
            if (locked) ui.text("   " + lock, x, ty + ui.dp(1), 11, c);
            if (!locked && (ui.clicked(row) || picked == (int) i)) { choose((int) i); return; }
            y += optH + gap;
        }
    }
    // The interrupt (irq=M:3.0:label): a quick choice that comes and goes.
    std::string irq = field(f, "irq");
    if (!irq.empty()) {
        auto parts = split(irq, ':');
        bool iron = parts[0] == "I";
        std::string label = parts.size() > 2 ? parts[2] : "";
        float bw = ui.textWidth(label, 14) + ui.dp(60);
        Rect b{iron ? W - bw - ui.dp(30) : ui.dp(30), H * 0.42f, bw, ui.dp(48)};
        ButtonStyle st{iron ? "ui_button_iron" : "ui_button_mercy", iron ? "ui_button_iron" : "ui_button_mercy", col::white, 14};
        if (ui.button(b, label, st) || ui.in.tab) choose(kInterrupt);
    }
}

// ------------------------------------------------------------------ the world's action button (ActionButton.kt)

std::string Shell::interactLabel() const {
    auto f = split(r.interactTarget(), '|');
    if (f.size() < 4 || atoi(f[0].c_str()) == 0) return "";
    return f[3].empty() ? "Use" : f[3];
}

void Shell::interact() {
    auto f = split(r.interactTarget(), '|');
    if (f.size() < 4 || atoi(f[0].c_str()) == 0) return;
    int source = atoi(f[1].c_str()), id = atoi(f[2].c_str());
    switch (source) {
        case 1: openTalk(id); break;
        case 2: r.requestMine(); break;
        case 3: { int plot = r.nearbyTownPlot(); if (plot >= 0) push(makeBuilding(plot)); break; }
        case 4: openTalk(200 + id); break;   // Renderer::kObjectBase: the panel runs it
        case 5: if (r.openLoot(id)) push(makeLoot()); break;
        case 6: r.requestGather(id); break;   // a herb patch
        case 7: push(makeBrew()); break;      // the Den's brewing pot
        case 8: push(makeCauldron()); break;  // Gran's cauldron (the prologue's secret)
        default: break;
    }
}

// ------------------------------------------------------------------ saves (SaveSlots.kt)

bool Shell::slotUsed(int slot) { return plat.has(slotKey(slot)); }

std::string Shell::slotDescribe(int slot) {
    std::string base = "Slot " + std::to_string(slot);
    if (!slotUsed(slot)) return base + "  \xC2\xB7  Empty";
    auto parts = split(plat.load("summary_" + std::to_string(slot)), '|');
    std::string name = parts.size() > 0 && !parts[0].empty() ? parts[0] : "Unnamed";
    std::string level = parts.size() > 1 ? parts[1] : "?";
    std::string out = base + "  \xC2\xB7  " + name + "  \xC2\xB7  Level " + level;
    if (parts.size() > 2 && !parts[2].empty()) out += "  \xC2\xB7  " + parts[2];
    if (long long t = plat.storedAt(slotKey(slot))) {
        time_t tt = (time_t) t; tm lt{}; localtime_r(&tt, &lt);
        char buf[64]; strftime(buf, sizeof buf, "%d %b %Y %H:%M", &lt);
        out += std::string("  \xC2\xB7  ") + buf;
    }
    return out;
}

void Shell::saveGame(bool quiet) {
    std::string data = r.getSerializedCharacterData();
    if (data.empty()) return;   // no character yet: never write an empty save
    if (savesOff) {
        aout << (quiet ? "AUTOSAVE: due (test run, not written)" : "SAVE: pressed (test run, not written)") << std::endl;
        if (!quiet) toast("Saving is off (test run)");
        return;
    }
    plat.store(slotKey(activeSlot), data);
    plat.store("summary_" + std::to_string(activeSlot), r.getSaveSummary());
    std::string acc;
    { std::lock_guard<std::mutex> g(accountMutex()); acc = account().serialize(); }
    if (!acc.empty()) plat.store("account", acc);
    aout << "SAVE: slot " << activeSlot << (quiet ? " (autosave)" : "") << std::endl;
    if (quiet) savedMarkAt_ = time; else toast("Game saved");
}

void Shell::continueGame(int slot) {
    r.initializeCharacter(1, 0);   // MainActivity.continueOrder (Warden), continueGender: the save carries its own
    activeSlot = slot;
    std::string data = plat.load(slotKey(slot));
    if (!data.empty()) { r.loadSerializedCharacterData(data); toast("Welcome back!"); }
    phase = Phase::GAME;
    closeAll();
}

void Shell::showFate(const std::string& pending) {
    std::vector<std::string> f;
    { std::string part; for (char ch : pending + "|") { if (ch == '|') { f.push_back(part); part.clear(); } else part += ch; } }
    if (f.size() < 2) return;
    std::vector<std::string> opts, labels;
    { std::string o; for (char ch : f[1] + ",") { if (ch == ',') { if (!o.empty()) opts.push_back(o); o.clear(); } else o += ch; } }
    const std::string gold = f.size() > 2 ? f[2] : "?", hours = f.size() > 3 ? f[3] : "?";
    for (const auto& o : opts)
        labels.push_back(o == "kill" ? "Kill (feared)" : o == "trial" ? "Put on trial: " + gold + " gold, " + hours + " h (just)"
                         : o == "collar" ? "Collar (they fight for you)" : o == "guard" ? "Stand guard (Templar)"
                         : o == "release" ? "Let them go (Warden)" : o == "expose" ? "Expose them (Sentinel)" : o);
    r.setWorldPaused(true);
    ui.choice("The fate of " + f[0], "", labels, [this, opts](int i) {
        if (opts[i] == "collar") {
            std::string room = r.chooseFate("room?");
            if (room.rfind("full|", 0) == 0) { fateFull_ = room.substr(5); r.setWorldPaused(false); return; }   // asked next frame
        }
        std::string res = r.chooseFate(opts[i]);
        toast(res.substr(res.find('|') + 1), 4.0f);
        r.setWorldPaused(false);
    });
}
void Shell::newGame(int slot) {
    activeSlot = slot;
    Renderer::beginCreator();
    phase = Phase::CREATOR;
    closeAll();
    push(makeCreator());
}

void Shell::creatorDone(const std::string& name) {
    phase = Phase::GAME;
    closeAll();
    toast("Welcome, " + name + "!");
}

void Shell::creatorCancelled() {
    Renderer::cancelCreator();
    phase = Phase::TITLE;
    closeAll();
    push(makeTitle());
}

void Shell::quitToTitle() {
    // The engine has no way back to an empty world: a fresh copy of the game, on its title screen.
    saveGame(true);
    plat.relaunch(relaunchArgs);
}

// ------------------------------------------------------------------ settings

int Shell::setting(const std::string& key, int def) const {
    auto it = settings_.find(key);
    return it == settings_.end() ? def : it->second;
}
void Shell::setSetting(const std::string& key, int v) { settings_[key] = v; }

void Shell::saveBindings() {
    for (int a = 0; a < (int) Act::COUNT; a++)
        for (int s = 0; s < Bindings::kSlots; s++) {
            std::string k = Bindings::key((Act) a, s);
            if (keys.get((Act) a, s) == Bindings::standard((Act) a, s)) settings_.erase(k); else settings_[k] = keys.get((Act) a, s);
        }
    saveSettings();
}

void Shell::saveSettings() {
    std::string s;
    for (auto& [k, v] : settings_) s += k + "=" + std::to_string(v) + "\n";
    plat.store("settings", s);
}

// SettingsScreen.kt's keys, and the PC's own (msaa, scale, vsync, fpscap, fullscreen).
void Shell::applySettings() {
    if (!keys.isWaiting()) keys.load([this](const std::string& k, int def) { return setting(k, def); });
    Renderer::settingShadows_.store(setting("shadows", 1) != 0);
    Renderer::settingSwapInterval_.store(setting("fps60", 1) ? 1 : 2);
    Renderer::settingRenderScale_.store(setting("lowres", 0) ? 0.75f : 1.0f);
    Renderer::settingAutoRes_.store(setting("autores", 1) != 0);
    Renderer::settingQuality_.store(std::clamp(setting("quality", 1), 0, 3));
    Renderer::cameraView_.store(std::clamp(setting("camview", 0), 0, 2));
    Renderer::cameraBob_.store(setting("cambob", 1) != 0);
    { static const float kShake[3] = {0.0f, 0.4f, 1.0f}; Renderer::settingShake_.store(kShake[std::clamp(setting("shake", 2), 0, 2)]); }
    Renderer::settingTurnBlur_.store(setting("turnblur", 1) != 0);
    Renderer::settingRim_.store(setting("rim", 1) != 0);
    const bool cb = setting("colours", 0) != 0;
    Renderer::settingColourBlind_.store(cb);
    col::setColourBlind(cb);
    { static const float kText[3] = {1.0f, 1.12f, 1.25f}; ui.font.textScale = kText[std::clamp(setting("textsize", 0), 0, 2)]; }
    showFps = setting("showfps", 0) != 0;
    plat.applyDisplay(setting("msaa", 1), setting("scale", 100) / 100.0f, setting("vsync", 0), setting("fpscap", -1));
}

// ------------------------------------------------------------------ test modes

const TestMode* Shell::findTest(const std::string& name) const {
    for (auto& g : groups) for (auto& m : g.modes) if (m.name == name) return &m;
    return nullptr;
}

void Shell::startTest(const TestMode& m) {
    // A test runs once per launch (the phone restarts the app between tests).
    if (phase != Phase::TITLE || testRun_ != TestRun::NONE) {
        plat.relaunch(relaunchArgs + " --test \"" + m.name + "\"");
        return;
    }
    test_ = &m;
    savesOff = true;
    aout << "TEST: start " << m.name << std::endl;
    Renderer::TestStart t{};
    t.skip = m.skip; t.quest = m.quest; t.place = m.place; t.x = m.x; t.z = m.z;
    Renderer::testStart(t);
    Renderer::beginCreator();
    Appearance a;
    a.gender = testGender == 1 ? Gender::FEMALE : Gender::MALE;
    a.skin = 0; a.hair = 0; a.eyes = 0; a.face = 0; a.hairStyle = 0;
    a.height = 1.0f; a.build = 1.0f; a.muscle = 0.0f;
    Renderer::updateCreator(1, 0, a, false, true);
    CreationChoices c; c.name = "Tester"; c.origin = (Origin) 0;
    Renderer::finishCreator(c);
    testRun_ = TestRun::WAIT_READY; testClock_ = time;
}

void Shell::stepTest() {
    if (testRun_ == TestRun::WAIT_READY) {
        if (Renderer::testReady()) {
            Renderer::debugForgeKit();
            Renderer::debugTownKit();
            for (int i = 0; i < 5; i++) r.debugLive("shards");
            if (test_->town != 0) {
                Town::gFreeBuilds = true;
                Town::gTimeScale = 600.0f;   // an hour's build in six seconds
                if (test_->town == 2) Renderer::debugTownStart(); else Renderer::debugTownFound();
            }
            aout << "TEST: ready after " << time - testClock_ << " s" << std::endl;
            testRun_ = TestRun::SETTLE; testClock_ = time;
        } else if (time - testClock_ > 60 && !slowSaid_) { toast("The test still isn't ready (see rifts_log.txt, TEST:)", 6); slowSaid_ = true; }
    } else if (testRun_ == TestRun::SETTLE && time - testClock_ > 0.4) {   // a few frames for the kits and the town to land
        if (talkingTo_ == kScene && !r.storySceneWaiting()) closeTalk();
        phase = Phase::GAME;
        closeAll();
        if (test_->then) test_->then(*this);
        toast((test_->hint.empty() ? test_->name + "." : test_->hint) + " Nothing is saved.", 6);
        testRun_ = TestRun::IN; testInAt_ = time;
    }
}

// A piece with no picture of its own shows what kind of thing it is: a legendary by its weapon, the rest by a word in
// the name ("Steel Flanged Mace" was a bar of steel, and every legendary the same bag).
static std::string gearPicture(const std::string& name) {
    static const char* kKinds[(int) WeaponKind::COUNT] = {"", "ui/icons/sword", "ui/icons/greatsword", "ui/icons/longsword", "ui/icons/spear",
        "ui/icons/katana", "ui/icons/twin_blades", "ui/icons/fighting_knife", "ui/icons/caestus", "ui/icons/chakram", "ui/icons/bearded_axe",
        "ui/icons/flanged_mace", "ui/icons/shod_staff", "ui/icons/longbow", "ui/icons/shield", "icons/items/mage_staff"};
    for (int i = 1; i < (int) Legend::COUNT; i++)
        if (name == Legend::def(i).name) { int k = (int) Legend::def(i).kind; if (*kKinds[k]) return std::string(kKinds[k]) + ".png"; }
    static const struct { const char* word; const char* pic; } kWords[] = {
        {"greatsword", "ui/icons/greatsword"}, {"longsword", "ui/icons/longsword"}, {"katana", "ui/icons/katana"}, {"spear", "ui/icons/spear"},
        {"pike", "ui/icons/spear"}, {"dagger", "icons/items/steel_dagger"}, {"knife", "ui/icons/fighting_knife"}, {"crossbow", "ui/icons/crossbow"},
        {"bow", "ui/icons/longbow"}, {"longbow", "ui/icons/longbow"}, {"cleaver", "icons/items/iron_cleaver"}, {"axe", "ui/icons/bearded_axe"},
        {"mace", "ui/icons/flanged_mace"}, {"hammer", "ui/icons/great_hammer"}, {"staff", "ui/icons/shod_staff"}, {"shield", "ui/icons/shield"},
        {"buckler", "ui/icons/buckler"}, {"scutum", "ui/icons/scutum"}, {"caestus", "ui/icons/caestus"}, {"chakram", "ui/icons/chakram"},
        {"pollaxe", "ui/icons/pollaxe"}, {"bastion", "ui/icons/shield"}, {"gauntlets", "ui/icons/caestus"}, {"blades", "ui/icons/twin_blades"},
        {"sword", "ui/icons/sword"}, {"blade", "ui/icons/sword"}, {"helm", "ui/icons/helm"}, {"hood", "ui/icons/helm"}, {"cuirass", "ui/icons/cuirass"},
        {"breastplate", "ui/icons/cuirass"}, {"boots", "ui/icons/boots"}, {"sabatons", "ui/icons/boots"}, {"greaves", "ui/icons/greaves"},
        {"leggings", "ui/icons/greaves"}, {"bracer", "ui/icons/bracers"}, {"bracers", "ui/icons/bracers"}, {"gauntlet", "ui/icons/bracers"},
        {"ring", "icons/items/ember_ring"}, {"cloak", "slot_cloak"}, {"pauldron", "slot_shoulder"}, {"amulet", "icons/items/sentinel_s_eye_amulet"}};
    std::string s = "_" + slug(name) + "_";
    for (auto& w : kWords)
        if (s.find("_" + std::string(w.word) + "_") != std::string::npos) return std::string(w.pic) + (strchr(w.pic, '/') ? ".png" : "");
    return "";
}

std::string Shell::itemIcon(const std::string& name) {
    auto it = iconCache_.find(name);
    if (it != iconCache_.end()) return it->second;
    // Shop gear carries its grade first ("Steel Templar Breastplate"): the piece without it, then by keyword.
    std::string ungraded = name;
    for (const char* g : {"Iron ", "Steel ", "Orichalcum ", "Titanium ", "Adamantium "})
        if (name.rfind(g, 0) == 0) { ungraded = name.substr(strlen(g)); break; }
    std::vector<std::string> c = {slug(name), slug(ungraded)};
    // The same thing under another name: a bar of metal, the zone's map, a warden's piece ("warden_s_..."), one picture
    // for both hands.
    if (name.size() > 6 && name.compare(name.size() - 6, 6, " Ingot") == 0) { std::string bar = "ui/icons/bar_" + slug(name.substr(0, name.size() - 6)) + ".png"; if (ui.tex(bar).ok()) return iconCache_[name] = bar; }
    if (name.rfind("Zone Map", 0) == 0) return iconCache_[name] = "lion_icon_quests";
    {
        std::string s = c[1];
        for (const char* tail : {"_left", "_right"})
            if (s.size() > strlen(tail) && s.compare(s.size() - strlen(tail), strlen(tail), tail) == 0) s.resize(s.size() - strlen(tail));
        std::vector<std::string> more = {s};
        if (s.rfind("warden_", 0) == 0 && s.rfind("warden_s_", 0) != 0) more.push_back("warden_s_" + s.substr(7));
        for (auto& m : more) if (m != c[0] && m != c[1] && ui.tex("icons/items/" + m + ".png").ok()) { if (!ui.tex("icons/items/" + c[0] + ".png").ok() && !ui.tex("icons/items/" + c[1] + ".png").ok()) return iconCache_[name] = "icons/items/" + m + ".png"; }
    }
    if (name.find("Stone") != std::string::npos) c.push_back("mana_stone");
    else if (name.find("Potion") != std::string::npos) c.push_back("health_potion");
    else if (name.find("Iron") != std::string::npos) c.push_back("iron_ingot");
    else if (name.find("Steel") != std::string::npos) c.push_back("steel_ingot");
    else if (name.find("Gold") != std::string::npos) c.push_back("gold");
    else c.push_back("monster_loot");
    std::string found;
    for (int pass = 0; pass < 2 && found.empty(); pass++)
        for (size_t i = 0; i < c.size(); i++) {
            if (pass == 1 && i >= 2) break;   // ui/icons by the item's own name only, not the keyword fallbacks
            std::string path = (pass == 0 && i < 2 ? "icons/items/" : "ui/icons/") + c[i] + ".png";
            if (pass == 0 && i >= 2) break;   // keyword fallbacks after ui/icons
            if (ui.tex(path).ok()) { found = path; break; }
        }
    if (found.empty()) found = gearPicture(name);
    for (size_t i = 2; i < c.size() && found.empty(); i++)
        if (ui.tex("icons/items/" + c[i] + ".png").ok()) found = "icons/items/" + c[i] + ".png";
    return iconCache_[name] = found;
}

}  // namespace ui
