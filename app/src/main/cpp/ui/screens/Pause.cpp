// The pause menu (pause_ui.xml, MainActivity.setupPause), the settings (SettingsScreen.kt), the death
// screen (death_ui.xml) and the placeholder for a screen not built yet.
#include "../Screens.h"

#include "Renderer.h"
#include "Tutorial.h"

#include <algorithm>

namespace ui {

namespace {

class Pause : public Screen {
public:
    const char* name() const override { return "pause"; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop(0.85f);
        float W = (float) ui.width(), H = (float) ui.height();
        int unlocks = sh.r.hudUnlocks();
        bool all = sh.savesOff;   // test runs have every menu
        auto has = [&](int bit) { return all || (unlocks & bit) != 0; };
        // Three groups, each a column under its name: you, the world, the game itself. A group with nothing
        // given yet isn't there. The key that opens a screen from the game is on its button.
        struct Item { const char* label; int bit; int id; const char* key; };
        struct Group { const char* title; std::vector<Item> items; };
        Group groups[] = {
            {"CHARACTER", {{"INVENTORY", HudUnlock::MENU, 1, "I"}, {"CHARACTER", HudUnlock::MENU, 2, "C"}, {"SKILLS", HudUnlock::MENU, 3, "K"},
                           {"FIGHTING STYLE", HudUnlock::MENU, 6, ""}}},
            {"WORLD", {{"MAP", 0, 5, "M"}, {"JOURNAL", HudUnlock::QUESTS, 4, "J"}, {"ENEMY CARDS", HudUnlock::TARGET, 7, ""},
                       {"DUNGEONS", HudUnlock::DUNGEONS, 8, ""}, {"THE BOARD", HudUnlock::COMMAND, 9, ""}, {"HEADQUARTERS", HudUnlock::COMMAND, 10, ""}}},
            {"GAME", {{"SAVE", 0, 12, ""}, {"SETTINGS", 0, 11, ""}, {"CONTROLS", 0, 15, "F1"}, {"QUIT TO TITLE", 0, 13, ""}, {"QUIT GAME", 0, 14, ""}}}};
        std::vector<Group*> shown;
        size_t rows = 0;
        for (auto& g : groups) {
            g.items.erase(std::remove_if(g.items.begin(), g.items.end(), [&](const Item& it) { return it.bit != 0 && !has(it.bit); }), g.items.end());
            if (!g.items.empty()) { shown.push_back(&g); rows = std::max(rows, g.items.size()); }
        }

        float colGap = ui.dp(20), bh = ui.dp(40), gap = ui.dp(6), headH = ui.dp(26);
        float cw = std::min(ui.dp(230), (W - ui.dp(40) - (shown.size() - 1) * colGap) / shown.size());
        float totalW = shown.size() * cw + (shown.size() - 1) * colGap;
        float totalH = ui.dp(70) + ui.dp(60) + headH + rows * (bh + gap);
        float x0 = W * 0.5f - totalW * 0.5f, y = std::max(ui.dp(8), H * 0.5f - totalH * 0.5f);
        ui.plaque({W * 0.5f - ui.dp(150), y, ui.dp(300), ui.dp(62)}, "PAUSED", "", 26);
        y += ui.dp(70);
        if (ui.button({W * 0.5f - ui.dp(150), y, ui.dp(300), ui.dp(46)}, "RESUME", goldButton())) { sh.pop(); return; }
        y += ui.dp(60);
        int hit = 0;
        for (size_t g = 0; g < shown.size(); g++) {
            float x = x0 + g * (cw + colGap);
            float tw = ui.textWidth(shown[g]->title, 13), mid = y + ui.lineH(13) * 0.5f, side = (cw - tw) * 0.5f - ui.dp(12);
            ui.textShadow(shown[g]->title, x + cw * 0.5f, y, 13, col::gold, Align::CENTER);
            if (side > 0) {   // a gold rule either side of the name, fading out to the column's edges
                ui.c.gradient({x, mid, side, ui.dp(1)}, col::gold.alpha(0), col::gold.alpha(0.7f), true);
                ui.c.gradient({x + cw - side, mid, side, ui.dp(1)}, col::gold.alpha(0.7f), col::gold.alpha(0), true);
            }
            float by = y + headH;
            for (auto& it : shown[g]->items) {
                Rect r{x, by, cw, bh};
                if (ui.button(r, it.label)) hit = it.id;
                if (it.key[0]) ui.keyChip(it.key, r.right() - ui.dp(34), r.cy(), 10);
                by += bh + gap;
            }
        }
        if (hit == 13) {
            Shell* shp = &sh;
            ui.confirm("Quit to the title?", sh.savesOff ? "Nothing from a test run is saved." : "The game saves first.",
                       [shp](bool yes) { if (yes) shp->quitToTitle(); }, "Quit", "Back");
        } else if (hit == 14) {
            Shell* shp = &sh;
            ui.confirm("Quit the game?", sh.savesOff ? "Nothing from a test run is saved." : "The game saves first.",
                       [shp](bool yes) { if (yes) { shp->saveGame(true); shp->plat.quit(); } }, "Quit", "Back");
        } else if (hit) open(hit, sh, ui);
    }
private:
    void open(int id, Shell& sh, Ui&) {
        switch (id) {
            case 1: sh.replace(makeInventory()); break;
            case 2: sh.replace(makeCharacter()); break;
            case 3: sh.replace(makeSkills()); break;
            case 4: sh.replace(makeJournal()); break;
            case 5: sh.replace(makeMap()); break;
            case 6: sh.push(makeFightingStyle()); break;
            case 7: sh.push(makeEnemyCards(1, 0)); break;
            case 8: sh.push(makeDungeons(false)); break;
            case 9: sh.push(makeBoard()); break;
            case 10: sh.push(makeHq()); break;
            case 11: sh.push(makeSettings()); break;
            case 12: sh.saveGame(false); break;
            case 15: sh.push(makeControls()); break;
        }
    }
};

// All the settings on one screen: the phone's (camera, detail, display, sound) and the PC's (anti-aliasing,
// resolution, frame rate, window). Kept in the settings file; applied as they change.
class Settings : public Screen {
public:
    const char* name() const override { return "settings"; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop(0.97f);
        float W = (float) ui.width(), H = (float) ui.height();
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, std::min(W - ui.dp(30), ui.dp(860)), std::min(H - ui.dp(20), ui.dp(470)));
        ui.panel(p);
        ui.text("Settings", p.x + ui.dp(26), p.y + ui.dp(18), 20, col::gold);
        if (ui.backButton({p.x, p.y + ui.dp(10), p.w - ui.dp(16), ui.dp(42)})) { close(sh); return; }
        Rect body{p.x + ui.dp(24), p.y + ui.dp(58), p.w - ui.dp(48), p.h - ui.dp(76)};
        float off = ui.beginScroll("settings", body, contentH_);
        float colW = (body.w - ui.dp(20)) * 0.5f;
        float yl = body.y - off, yr = body.y - off;
        float lx = body.x, rx = body.x + colW + ui.dp(20);

        changed_ = false;
        yl = choice(ui, sh, lx, yl, colW, "Camera", "camview", 0,
                    {{"Top-down", "See the whole fight from above."}, {"Third person", "Close behind. Hold the right mouse button to look round."},
                     {"First person", "Through your own eyes. Hold the right mouse button to look round."}});
        yl = choice(ui, sh, lx, yl, colW, "Camera shake", "shake", 2,
                    {{"Off", "The camera holds still when blows land."}, {"Low", "A little of it."}, {"Full", "Heavy blows and big moments shake the view."}});
        yl = choice(ui, sh, lx, yl, colW, "Detail", "quality", 1,
                    {{"Low", "Fastest. Less detail far off."}, {"Medium", "Balanced."}, {"High", "More detail far off, and glowing light."},
                     {"Ultra", "Everything. For a strong graphics card."}});
        yl = choice(ui, sh, lx, yl, colW, "Anti-aliasing", "msaa", 1,
                    {{"Off", "Fastest."}, {"Smooth", "FXAA: softens jagged edges in the finished picture. Costs very little."},
                     {"2x", "MSAA: smoother edges, at a cost."}, {"4x", "MSAA: the smoothest edges. Costs the most."}},
                    {0, 1, 2, 4});
        yl = choice(ui, sh, lx, yl, colW, "Text size", "textsize", 0,
                    {{"Normal", "As designed."}, {"Large", "Small text a little bigger."}, {"Largest", "Small text a quarter bigger. Long names may be cut short."}});
        yl = choice(ui, sh, lx, yl, colW, "Colours", "colours", 0,
                    {{"Standard", "Green for better, red for worse and for danger."},
                     {"Colour-blind", "Blue for better, orange for worse, and enemy swings marked in violet."}});
        {   // looking round, in the close views
            Rect card{rx, yr, colW, ui.dp(34) + 2 * ui.dp(34) + ui.dp(34) + ui.lineH(10) + ui.dp(10)};
            ui.panel(card, "ui_box");
            ui.text("Looking round", card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
            const char* keys[2] = {"lookspeed", "padspeed"}; const char* labels[2] = {"Mouse", "Controller"};
            float y = card.y + ui.dp(34), lw = std::max(ui.textWidth(labels[0], 12), ui.textWidth(labels[1], 12)) + ui.dp(12), pw = ui.textWidth("300%", 12) + ui.dp(10);
            for (int i = 0; i < 2; i++, y += ui.dp(34)) {
                int pct = sh.setting(keys[i], 100);
                ui.text(labels[i], card.x + ui.dp(14), y + ui.dp(4), 12, col::text);
                ui.text(std::to_string(pct) + "%", card.right() - ui.dp(14), y + ui.dp(4), 12, col::goldLight, Align::RIGHT);
                float v = (float) pct, sx = card.x + ui.dp(18) + lw;
                if (ui.slider(keys[i], {sx, y + ui.dp(2), card.right() - ui.dp(14) - pw - sx, ui.dp(24)}, v, 20, 300)) {
                    sh.setSetting(keys[i], ((int) (v + 2.5f) / 5) * 5); changed_ = true;
                }
            }
            bool inv = sh.setting("invertlook", 0) != 0;
            if (ui.checkbox({card.x + ui.dp(14), y, card.w - ui.dp(28), ui.dp(28)}, "Invert up and down", inv)) { sh.setSetting("invertlook", inv ? 1 : 0); changed_ = true; }
            ui.text(inv ? "Mouse or stick down looks up." : "Mouse or stick down looks down.", card.x + ui.dp(48), y + ui.dp(28), 10, col::textDim);
            yr += card.h + ui.dp(10);
        }
        yr = toggles(ui, sh, rx, yr, colW, "Display",
                     {{"Shadows", "", "shadows", 1}, {"Automatic resolution", "Draws the world a little smaller when the frame rate drops.", "autores", 1},
                      {"Lower resolution", "Softer, and faster.", "lowres", 0}, {"Light round fighters", "A bright edge that lifts you and your enemies off the ground.", "rim", 1},
                      {"Blur on fast turns", "First person. Also draws fewer pixels while you turn, if Automatic resolution is on.", "turnblur", 1},
                      {"Camera bob", "A slight sway as you move.", "cambob", 1},
                      {"Vertical sync", "Off is smoother on most PCs (frames are paced to the screen anyway).", "vsync", 0},
                      {"Show frame rate", "", "showfps", 0}});
        {   // the window
            Rect card{rx, yr, colW, ui.dp(70)};
            ui.panel(card, "ui_box");
            ui.text("Window", card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
            bool fs = sh.plat.fullscreen();
            if (ui.checkbox({card.x + ui.dp(14), card.y + ui.dp(32), card.w - ui.dp(28), ui.dp(30)}, "Full screen (F11)", fs)) sh.plat.setFullscreen(fs);
            yr += card.h + ui.dp(10);
        }
        {   // render scale
            Rect card{rx, yr, colW, ui.dp(78)};
            ui.panel(card, "ui_box");
            int pct = sh.setting("scale", 100);
            ui.text("Resolution: " + std::to_string(pct) + "%", card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
            float v = (float) pct;
            if (ui.slider("scale", {card.x + ui.dp(18), card.y + ui.dp(44), card.w - ui.dp(36), ui.dp(24)}, v, 50, 150)) {
                sh.setSetting("scale", ((int) (v + 2.5f) / 5) * 5); changed_ = true;
            }
            yr += card.h + ui.dp(10);
        }
        {   // sound (the PC plays none yet: kept for when it does)
            Rect card{rx, yr, colW, ui.dp(110)};
            ui.panel(card, "ui_box");
            ui.text("Sound", card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
            const char* keys[2] = {"music_vol", "sfx_vol"}; const char* labels[2] = {"Music", "Effects"}; int defs[2] = {60, 100};
            for (int i = 0; i < 2; i++) {
                float y = card.y + ui.dp(34) + i * ui.dp(36);
                ui.text(labels[i], card.x + ui.dp(14), y + ui.dp(4), 12, col::text);
                float v = (float) sh.setting(keys[i], defs[i]);
                if (ui.slider(keys[i], {card.x + ui.dp(90), y + ui.dp(2), card.w - ui.dp(110), ui.dp(24)}, v, 0, 100)) { sh.setSetting(keys[i], (int) v); changed_ = true; }
            }
            yr += card.h + ui.dp(10);
        }
        ui.endScroll();
        contentH_ = std::max(yl, yr) + off - body.y;
        if (changed_) { sh.applySettings(); dirty_ = true; }
    }
    bool onBack(Shell& sh) override { if (dirty_) sh.saveSettings(); return true; }
private:
    void close(Shell& sh) { if (dirty_) sh.saveSettings(); sh.pop(); }
    float choice(Ui& ui, Shell& sh, float x, float y, float w, const char* title, const char* key, int def,
                 std::vector<std::pair<const char*, const char*>> options, std::vector<int> values = {}) {
        int now = sh.setting(key, def);
        float rowH = ui.dp(30);
        int k = 0;
        for (size_t i = 0; i < options.size(); i++) if ((values.empty() ? (int) i : values[i]) == now) k = (int) i;
        float h = ui.dp(36) + rowH + ui.dp(8) + ui.lineH(11) * 2 + ui.dp(6);
        Rect card{x, y, w, h};
        ui.panel(card, "ui_box");
        ui.text(title, card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
        float bw = (card.w - ui.dp(28) - (options.size() - 1) * ui.dp(6)) / options.size();
        for (size_t i = 0; i < options.size(); i++) {
            Rect b{card.x + ui.dp(14) + i * (bw + ui.dp(6)), card.y + ui.dp(34), bw, rowH};
            if (ui.tab(b, options[i].first, (int) i == k)) { sh.setSetting(key, values.empty() ? (int) i : values[i]); changed_ = true; }
        }
        ui.textBox(options[k].second, {card.x + ui.dp(14), card.y + ui.dp(34) + rowH + ui.dp(8), card.w - ui.dp(28), 0}, 11, col::textDim);
        return y + h + ui.dp(10);
    }
    struct Toggle { const char* label; const char* about; const char* key; int def; };
    float toggles(Ui& ui, Shell& sh, float x, float y, float w, const char* title, std::vector<Toggle> list) {
        float h = ui.dp(34);
        for (auto& t : list) h += ui.dp(30) + (t.about[0] ? ui.font.wrap(t.about, ui.dp(10), w - ui.dp(62)).size() * ui.lineH(10) : 0) + ui.dp(4);
        Rect card{x, y, w, h + ui.dp(6)};
        ui.panel(card, "ui_box");
        ui.text(title, card.x + ui.dp(14), card.y + ui.dp(8), 13, col::gold);
        float ty = card.y + ui.dp(34);
        for (auto& t : list) {
            bool v = sh.setting(t.key, t.def) != 0;
            if (ui.checkbox({card.x + ui.dp(14), ty, card.w - ui.dp(28), ui.dp(28)}, t.label, v)) { sh.setSetting(t.key, v ? 1 : 0); changed_ = true; }
            ty += ui.dp(30);
            if (t.about[0]) ty += ui.textBox(t.about, {card.x + ui.dp(48), ty - ui.dp(2), card.w - ui.dp(62), 0}, 10, col::textDim);
            ty += ui.dp(4);
        }
        return y + card.h + ui.dp(10);
    }
    float contentH_ = 0;
    bool changed_ = false, dirty_ = false;
};

// Every key and button, to look up (pc_main.cpp's onKey, onPadButton and the mouse: keep the two in step).
class Controls : public Screen {
public:
    const char* name() const override { return "controls"; }
    bool onBack(Shell&) override { return true; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop(0.97f);
        float W = (float) ui.width(), H = (float) ui.height();
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, std::min(W - ui.dp(30), ui.dp(860)), std::min(H - ui.dp(20), ui.dp(470)));
        ui.panel(p);
        ui.text("Controls", p.x + ui.dp(26), p.y + ui.dp(18), 20, col::gold);
        if (ui.backButton({p.x, p.y + ui.dp(10), p.w - ui.dp(16), ui.dp(42)})) { sh.pop(); return; }
        struct Line { const char* what; const char* keys; const char* pad; };   // keys: '|' between the ones that do the same
        struct Group { const char* title; std::vector<Line> lines; };
        static const std::vector<Group> left = {
            {"MOVING", {{"Walk and run", "W A S D|Arrows", "Left stick"}, {"Look round", "Hold RMB", "Right stick"},
                        {"Change the view", "V", "Back"}, {"Zoom (top-down)", "Wheel", ""}, {"Talk, open, use", "E", "D-pad up"}}},
            {"MENUS", {{"Pause", "Esc", "Start"}, {"Inventory", "I", "D-pad down"}, {"Character", "C", ""}, {"Skills", "K", ""},
                       {"Journal", "J", ""}, {"Map", "M", ""}, {"This page", "F1", ""}}}};
        static const std::vector<Group> right = {
            {"FIGHTING", {{"Attack", "LMB", "A"}, {"Heavy attack", "Hold LMB", "Hold A"}, {"Guard", "Hold F", ""}, {"Roll", "Q|Space", "B"},
                          {"Dodge", "Shift", "D-pad left"}, {"Next target", "Tab", "D-pad right"}, {"Skills 1 to 4", "1 2 3 4", "X  Y  LB  RB"},
                          {"Ultimates", "R|T", "Press R / L stick"}}},
            {"SCREEN", {{"Full screen", "F11", ""}, {"Hide the HUD", "F2", ""}, {"Show the frame rate", "F3", ""}, {"Save a picture", "F12", ""}}}};
        Rect body{p.x + ui.dp(24), p.y + ui.dp(58), p.w - ui.dp(48), p.h - ui.dp(76)};
        float off = ui.beginScroll("controls", body, contentH_);
        float colW = (body.w - ui.dp(30)) * 0.5f;
        float yl = column(ui, body.x, body.y - off, colW, left), yr = column(ui, body.x + colW + ui.dp(20), body.y - off, colW, right);
        ui.text("LMB, RMB: the mouse buttons. The pad is named as an Xbox one. Looking round is for the close views.", body.x, std::max(yl, yr), 10, col::textDim);
        contentH_ = std::max(yl, yr) + ui.lineH(10) + off - body.y;
        ui.endScroll();
    }
private:
    template <class G> float column(Ui& ui, float x, float y, float w, const std::vector<G>& groups) {
        for (auto& g : groups) {
            float rowH = std::max(ui.dp(20), ui.lineH(11) + ui.dp(3));
            Rect card{x, y, w, ui.dp(32) + rowH * g.lines.size() + ui.dp(8)};
            ui.panel(card, "ui_box");
            ui.text(g.title, card.x + ui.dp(14), card.y + ui.dp(8), 12, col::gold);
            float padX = card.right() - ui.dp(14), ry = card.y + ui.dp(32);
            for (auto& l : g.lines) {
                float cy = ry + rowH * 0.5f, ty = cy - ui.lineH(11) * 0.46f;
                ui.text(l.what, card.x + ui.dp(14), ty, 11, col::text);
                if (l.pad[0]) ui.text(l.pad, padX, ty, 10, col::textDim, Align::RIGHT);
                float kx = card.x + w * 0.44f;
                std::string keys = l.keys;
                for (size_t a = 0; a <= keys.size();) {
                    size_t b = keys.find('|', a); if (b == std::string::npos) b = keys.size();
                    std::string k = keys.substr(a, b - a);
                    float kw = std::max(ui.lineH(10), ui.textWidth(k, 10) + ui.dp(8));
                    ui.keyChip(k, kx + kw * 0.5f, cy, 10);
                    kx += kw + ui.dp(4); a = b + 1;
                }
                ry += rowH;
            }
            y += card.h + ui.dp(8);
        }
        return y;
    }
    float contentH_ = 0;
};

// The engine has already brought the player back at the last safe place.
class Death : public Screen {
public:
    const char* name() const override { return "death"; }
    bool onBack(Shell&) override { return true; }
    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height();
        ui.dim(Color{20, 0, 0, 190});
        ui.textShadow("YOU HAVE FALLEN", W * 0.5f, H * 0.36f, 38, Color::hex(0xFFE5534B), Align::CENTER);
        ui.text("You wake at the last safe place.", W * 0.5f, H * 0.36f + ui.lineH(38) + ui.dp(4), 14, col::textDim, Align::CENTER);
        if (ui.button(Rect::centered(W * 0.5f, H * 0.62f, ui.dp(240), ui.dp(52)), "RISE AGAIN", goldButton()) || ui.in.enter) sh.pop();
    }
};

class NotYet : public Screen {
public:
    explicit NotYet(std::string what) : what_(std::move(what)) {}
    const char* name() const override { return "notyet"; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop(0.8f);
        float W = (float) ui.width(), H = (float) ui.height();
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, ui.dp(440), ui.dp(170));
        ui.panel(p);
        ui.text(what_, p.cx(), p.y + ui.dp(26), 18, col::gold, Align::CENTER);
        ui.textBox("This screen isn't built for the PC yet.", {p.x + ui.dp(30), p.y + ui.dp(66), p.w - ui.dp(60), 0}, 13, col::text, Align::CENTER);
        if (ui.button({p.cx() - ui.dp(70), p.bottom() - ui.dp(58), ui.dp(140), ui.dp(40)}, "Back") || ui.in.enter) sh.pop();
    }
private:
    std::string what_;
};

}  // namespace

std::unique_ptr<Screen> makePause() { return std::make_unique<Pause>(); }
std::unique_ptr<Screen> makeControls() { return std::make_unique<Controls>(); }
std::unique_ptr<Screen> makeSettings() { return std::make_unique<Settings>(); }
std::unique_ptr<Screen> makeDeath() { return std::make_unique<Death>(); }
std::unique_ptr<Screen> makeNotYet(const std::string& what) { return std::make_unique<NotYet>(what); }

}  // namespace ui
