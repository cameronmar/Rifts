// The pause menu (pause_ui.xml, MainActivity.setupPause), the settings (SettingsScreen.kt), the death
// screen (death_ui.xml) and the placeholder for a screen not built yet.
#include "../Screens.h"

#include "Renderer.h"
#include "Tutorial.h"

#include <algorithm>
#include <cmath>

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
        struct Item { const char* label; int bit; int id; std::string key; };
        auto k = [&](Act a) { return sh.keys.label(a); };
        struct Group { const char* title; std::vector<Item> items; };
        Group groups[] = {
            {"CHARACTER", {{"INVENTORY", HudUnlock::MENU, 1, k(Act::INVENTORY)}, {"CHARACTER", HudUnlock::MENU, 2, k(Act::CHARACTER)}, {"SKILLS", HudUnlock::MENU, 3, k(Act::SKILLS)},
                           {"FIGHTING STYLE", HudUnlock::MENU, 6, ""}}},
            {"WORLD", {{"MAP", 0, 5, k(Act::MAP)}, {"JOURNAL", HudUnlock::QUESTS, 4, k(Act::JOURNAL)}, {"ENEMY CARDS", HudUnlock::TARGET, 7, ""},
                       {"DUNGEONS", HudUnlock::DUNGEONS, 8, ""}, {"THE BOARD", HudUnlock::COMMAND, 9, ""}, {"HEADQUARTERS", HudUnlock::COMMAND, 10, ""}}},
            {"GAME", {{"SAVE", 0, 12, ""}, {"GEM SHOP", 0, 16, ""}, {"SETTINGS", 0, 11, ""}, {"CONTROLS", 0, 15, "F1"}, {"QUIT TO TITLE", 0, 13, ""}, {"QUIT GAME", 0, 14, ""}}}};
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
                if (!it.key.empty()) ui.keyChip(it.key, r.right() - ui.dp(34), r.cy(), 10);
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
            case 16: sh.push(makeGemShop()); break;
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

// Every key, mouse button and controller button, and what it does: click a box, press what you want there
// (Bindings.h; pc_main.cpp passes the button on while the page waits).
class Controls : public Screen {
public:
    const char* name() const override { return "controls"; }
    bool onBack(Shell& sh) override { sh.keys.cancel(); return true; }
    void draw(Ui& ui, Shell& sh) override {
        Bindings& b = sh.keys;
        if (b.isWaiting() && sh.time - b.waitAt > 10) b.cancel();   // nobody pressed anything
        ui.backdrop(0.97f);
        float W = (float) ui.width(), H = (float) ui.height();
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, std::min(W - ui.dp(30), ui.dp(860)), std::min(H - ui.dp(20), ui.dp(470)));
        ui.panel(p);
        float tw = ui.text("Controls", p.x + ui.dp(26), p.y + ui.dp(18), 20, col::gold);
        Rect bar{p.x, p.y + ui.dp(10), p.w - ui.dp(16), ui.dp(42)};
        if (ui.backButton(bar)) { b.cancel(); sh.pop(); return; }
        Rect back = ui.backRect(bar), reset{back.x - ui.dp(128), back.y, ui.dp(120), back.h};
        ButtonStyle st = steelButton(); st.textSize = 12;
        if (ui.button(reset, "DEFAULTS", st)) {
            Shell* shp = &sh;
            ui.confirm("Back to the defaults?", "Every key and button goes back to what it was when you first played.",
                       [shp](bool yes) { if (yes) { shp->keys.reset(); shp->keys.note = "All back to the defaults."; shp->saveBindings(); } }, "Reset", "Cancel");
        }
        {   // what to do, or what just happened
            std::string say = b.isWaiting() ? std::string("Press ") + (b.waitSlot == 2 ? "a controller button" : "a key or mouse button") + " for " + Bindings::what(b.waiting) + ". Esc cancels, Delete clears."
                                            : b.note.empty() ? "Click a box, then press what you want there." : b.note;
            if (b.isWaiting() && !b.note.empty()) say = b.note;
            Rect r{p.x + ui.dp(26) + tw + ui.dp(18), bar.y, 0, bar.h}; r.w = reset.x - ui.dp(10) - r.x;
            auto lines = ui.font.wrap(say, ui.dp(11), r.w);
            float y = r.cy() - std::min<size_t>(lines.size(), 2) * ui.lineH(11) * 0.5f;
            for (size_t i = 0; i < lines.size() && i < 2; i++, y += ui.lineH(11)) ui.text(lines[i], r.x, y, 11, b.isWaiting() ? col::goldLight : col::text);
        }
        Rect body{p.x + ui.dp(24), p.y + ui.dp(58), p.w - ui.dp(48), p.h - ui.dp(76)};
        float off = ui.beginScroll("controls", body, contentH_);
        float colW = (body.w - ui.dp(30)) * 0.5f, xr = body.x + colW + ui.dp(20);
        float yl = group(ui, sh, body.x, body.y - off, colW, "MOVING", Act::MOVE_UP, Act::ZOOM_OUT);
        yl = group(ui, sh, body.x, yl, colW, "MENUS", Act::USE, Act::MAP);
        float yr = group(ui, sh, xr, body.y - off, colW, "FIGHTING", Act::ATTACK, Act::ULT2);
        {   // what can't be changed
            float lh = ui.lineH(10) + ui.dp(2);
            Rect card{xr, yr, colW, ui.dp(32) + 4 * lh + ui.dp(8)};
            ui.panel(card, "ui_box");
            ui.text("ALWAYS THE SAME", card.x + ui.dp(14), card.y + ui.dp(8), 12, col::gold);
            const char* lines[4] = {"Esc, or Start on the controller: pause, go back", "F1: this page.  F2: hide the HUD.  F3: frame rate",
                                    "F11: full screen.  F12: save a picture", "Left stick walks, right stick looks round"};
            for (int i = 0; i < 4; i++) ui.text(lines[i], card.x + ui.dp(14), card.y + ui.dp(30) + i * lh, 10, col::textDim);
            yr += card.h + ui.dp(8);
        }
        contentH_ = std::max(yl, yr) + off - body.y;
        ui.endScroll();
    }
private:
    float group(Ui& ui, Shell& sh, float x, float y, float w, const char* title, Act from, Act to) {
        Bindings& b = sh.keys;
        int n = (int) to - (int) from + 1;
        float rowH = std::max(ui.dp(26), ui.lineH(11) + ui.dp(9)), gap = ui.dp(5);
        Rect card{x, y, w, ui.dp(32) + rowH * n + ui.dp(8)};
        ui.panel(card, "ui_box");
        ui.text(title, card.x + ui.dp(14), card.y + ui.dp(8), 12, col::gold);
        float cellW = (w * 0.62f - ui.dp(12) - 2 * gap) / 3, x0 = card.right() - ui.dp(12) - 3 * cellW - 2 * gap;
        static const char* heads[3] = {"Key", "Or", "Controller"};
        for (int s = 0; s < 3; s++) ui.text(heads[s], x0 + s * (cellW + gap) + cellW * 0.5f, card.y + ui.dp(10), 10, col::textDim, Align::CENTER);
        float ry = card.y + ui.dp(32);
        for (int i = 0; i < n; i++, ry += rowH) {
            Act a = (Act) ((int) from + i);
            float size = 11;
            while (size > 8 && ui.textWidth(Bindings::what(a), size) > x0 - card.x - ui.dp(18)) size -= 0.5f;
            ui.text(Bindings::what(a), card.x + ui.dp(14), ry + rowH * 0.5f - ui.lineH(size) * 0.46f, size, col::text);
            for (int s = 0; s < 3; s++) {
                Rect r{x0 + s * (cellW + gap), ry + ui.dp(2), cellW, rowH - ui.dp(4)};
                bool waits = b.waiting == a && b.waitSlot == s, over = ui.hovered(r);
                std::string t = waits ? "..." : b.name(b.get(a, s));
                ui.c.fill(r, waits ? Color{70, 48, 12, 235} : over ? Color{34, 36, 48, 235} : Color{8, 9, 14, 215});
                float beat = waits ? 0.6f + 0.4f * std::sin((float) sh.time * 7.0f) : t.empty() ? 0.25f : 0.6f;
                ui.c.fill({r.x, r.bottom() - ui.dp(1.5f), r.w, ui.dp(1.5f)}, col::gold.alpha(beat));
                float ts = 11;
                while (ts > 7.5f && ui.textWidth(t, ts) > r.w - ui.dp(6)) ts -= 0.5f;
                ui.text(t.empty() ? "-" : t, r.cx(), r.cy() - ui.lineH(ts) * 0.46f, ts, t.empty() ? col::textDim : col::goldLight, Align::CENTER);
                if (ui.pressSound(ui.clicked(r))) b.wait(a, s, sh.time);
            }
        }
        return y + card.h + ui.dp(8);
    }
    float contentH_ = 0;
};

// The engine has already brought the player back at the last safe place.
// What felled the player (Simulation::PlayerBlow), in words: who, how, and what would have helped.
std::string fellTo(const Simulation::PlayerBlow& b) {
    if (b.kind == Simulation::PlayerBlow::FALL) return "You fell off the edge of the land";
    if (b.by.empty()) return "";
    return "Felled by " + b.by + (b.level > 0 ? ", level " + std::to_string(b.level) : "");
}

std::string fellHow(const Simulation::PlayerBlow& b) {
    using B = Simulation::PlayerBlow;
    if (b.by.empty()) return "";
    const char* with = b.kind == B::SLAM ? "A slam" : b.kind == B::KICK ? "A kick" : b.kind == B::ARROW ? "An arrow" : b.kind == B::HEAVY ? "A heavy blow" : "A blow";
    auto n = [](float v) { return std::to_string(std::max(1, (int) std::lround(v))); };
    std::string out = std::string(with) + " for " + n(b.damage) + " (" + n(b.share * 100) + "% of your full health).";
    if (b.blows > 1)
        out += " " + std::to_string(b.blows) + " hits in " + n(b.over) + (n(b.over) == "1" ? " second" : " seconds") +
               (b.foes > 1 ? " from " + std::to_string(b.foes) + " enemies" : "") + ": " + n(b.total) + " in all.";
    return out;
}

std::string fellTip(const Simulation::PlayerBlow& b, const Bindings& keys, int level) {
    using B = Simulation::PlayerBlow;
    if (b.kind == B::FALL) return "";
    const std::string guard = "Hold " + keys.label(Act::GUARD) + " to guard", roll = keys.label(Act::ROLL) + " to roll";
    if (b.foes >= 3) return std::to_string(b.foes) + " of them were on you at once. Use " + roll + " clear, so they come at you one at a time.";
    if (b.kind == B::ARROW) return guard + " when the archer draws, which takes most of an arrow. Or go for the archers first.";
    if (b.kind == B::SLAM) return "A slam lands all around it, so stepping aside isn't enough. " + guard + ", or use " + roll + " away as it winds up.";
    if (b.level >= level + 3) return "It is " + std::to_string(b.level - level) + " levels above you. Better armour, or a level or two, will make its blows lighter.";
    if (b.spent) return "Your stamina was spent: you couldn't roll, and a guard breaks without it. Step back and let it fill.";
    if (b.kind == B::HEAVY) return "A boss's heavy blow, the deep red one, goes through a held guard. Use " + roll + " clear of it, then drink a potion (" + keys.label(Act::HEAL) + ") while it recovers.";
    if (b.kind == B::KICK) return "A kick gets past a held guard. Press " + keys.label(Act::GUARD) + " just as it lands to parry it, or use " + roll + " out of it.";
    return "Press " + keys.label(Act::GUARD) + " just as a blow lands: a perfect parry lays the enemy open, and your next blow ends it.";
}

class Death : public Screen {
public:
    const char* name() const override { return "death"; }
    bool onBack(Shell&) override { return true; }
    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height();
        ui.dim(Color{20, 0, 0, 190});
        const Simulation::PlayerBlow& b = sh.r.lastBlow();
        std::string head = fellTo(b), what = fellHow(b), tip = fellTip(b, sh.keys, sh.r.pcHud_.level);
        bool card = !head.empty();
        float cw = std::min(ui.dp(500), W - ui.dp(40)), pad = ui.dp(22), face = b.race.empty() ? 0 : ui.dp(76);
        float left = pad + (face > 0 ? face + ui.dp(14) : 0), tw = cw - left - pad;
        auto tall = [&](const std::string& s, float size, float w) { return s.empty() ? 0.0f : ui.font.wrap(s, ui.dp(size), w).size() * ui.lineH(size); };
        float headSize = 17;
        while (headSize > 13 && ui.textWidth(head, headSize) > tw) headSize -= 0.5f;   // a long name: a little smaller before it's broken
        float headH = 0, whatH = 0, tipH = 0, h = 0;
        if (card) {
            headH = tall(head, headSize, tw);
            { Ui::Prose p(ui); whatH = tall(what, 13, tw); tipH = tall(tip, 13, cw - 2 * pad); }
            h = ui.dp(20) + std::max(headH + ui.dp(4) + whatH, face) + (tipH > 0 ? ui.dp(12) + tipH : 0) + ui.dp(20);
        }
        float titleH = ui.lineH(38) + ui.dp(2) + ui.lineH(14), all = titleH + (card ? ui.dp(14) + h : 0) + ui.dp(18) + ui.dp(52);
        float y = std::max(ui.dp(8), (H - all) * 0.46f);
        ui.textShadow("YOU HAVE FALLEN", W * 0.5f, y, 38, Color::hex(0xFFE5534B), Align::CENTER);
        ui.text("You wake at the last safe place.", W * 0.5f, y + ui.lineH(38) + ui.dp(2), 14, col::textDim, Align::CENTER);
        y += titleH;
        if (card) {
            Rect c{(W - cw) * 0.5f, y + ui.dp(14), cw, h};
            ui.panel(c, "ui_panel_small");
            float top = c.y + ui.dp(20), row = std::max(headH + ui.dp(4) + whatH, face);
            if (face > 0) {
                Rect pr{c.x + pad, top + (row - face) * 0.5f, face, face};
                ui.panel(pr, "ui_slot_small");
                std::string slug;
                for (char ch : b.race) slug += ch == ' ' ? '_' : (char) tolower((unsigned char) ch);
                const Texture& art = ui.tex("icons/enemies/" + slug + ".png");
                if (art.ok()) ui.c.image(art, pr.inset(ui.dp(4)));
                else ui.c.imageFit(ui.tex("ui_skull"), pr.inset(ui.dp(14)));
            }
            float ty = top + (row - headH - ui.dp(4) - whatH) * 0.5f;
            ty += ui.textBox(head, {c.x + left, ty, tw, 0}, headSize, col::goldLight) + ui.dp(4);
            Ui::Prose p(ui);
            ui.textBox(what, {c.x + left, ty, tw, 0}, 13, col::text);
            if (!tip.empty()) {
                float ly = top + row + ui.dp(6);
                ui.c.fill({c.x + pad, ly, cw - 2 * pad, ui.dp(1)}, col::gold.alpha(0.35f));
                ui.textBox(tip, {c.x + pad, ly + ui.dp(6), cw - 2 * pad, 0}, 13, col::gold);
            }
            y = c.bottom();
        }
        if (ui.button(Rect::centered(W * 0.5f, y + ui.dp(18) + ui.dp(26), ui.dp(240), ui.dp(52)), "RISE AGAIN", goldButton()) || ui.in.enter) sh.pop();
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
