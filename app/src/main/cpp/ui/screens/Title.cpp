// The title screen (start_screen.xml, MainActivity.setupStartFlow), the save slot lists (PLAY / CONTINUE)
// and the test modes (TestModesScreen.kt).
#include "../Screens.h"

#include "Renderer.h"

namespace ui {

namespace {

class Title : public Screen {
public:
    const char* name() const override { return "title"; }
    bool onBack(Shell&) override { return false; }   // the title stays; QUIT quits
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        float cw = ui.dp(340);
        bool any = false;
        for (int s = 1; s <= Shell::kSlots; s++) any |= sh.slotUsed(s);
        // The plaque and the buttons centred on their own height (from a fixed offset QUIT ran off the bottom of a
        // short window: 446 dp on a 450 dp screen, 15 Dec).
        int rows = any ? 5 : 4;   // after PLAY
        float total = ui.dp(110 + 16 + 52 + 8) + rows * ui.dp(44 + 8) - ui.dp(8);
        float y = std::max(ui.dp(8), (H - total) * 0.5f);
        ui.plaque({W * 0.5f - cw * 0.5f, y, cw, ui.dp(110)}, "RIFTS", "Children of Sanctum", 46);
        y += ui.dp(126);
        auto row = [&](const char* label, bool primary) {
            Rect r{W * 0.5f - cw * 0.5f, y, cw, ui.dp(primary ? 52 : 44)};
            y += r.h + ui.dp(8);
            return ui.button(r, label, primary ? goldButton() : steelButton());
        };
        if (row("PLAY", true)) sh.push(makeSlotPicker(true));
        if (any && row("CONTINUE", false)) {
            int used = 0, last = 0;
            for (int s = 1; s <= Shell::kSlots; s++) if (sh.slotUsed(s)) { used++; last = s; }
            if (used == 1) sh.continueGame(last); else sh.push(makeSlotPicker(false));
        }
        if (row("SETTINGS", false)) sh.push(makeSettings());
        if (row("TEST MODES", false)) sh.push(makeTestModes());
        if (row("CREDITS", false)) ui.confirm("Credits", "RIFTS: Children of Sanctum", nullptr, "Close", "");
        if (row("QUIT", false)) sh.plat.quit();
        ui.text(sh.plat.platformName() + " build", W - ui.dp(10), H - ui.lineH(10) - ui.dp(6), 10, col::textDim, Align::RIGHT);
    }
};

// PLAY picks a slot for the new character (an empty one, or a used one after asking, so a new character
// never quietly replaces a save); CONTINUE picks a save.
class SlotPicker : public Screen {
public:
    explicit SlotPicker(bool fresh) : fresh_(fresh) {}
    const char* name() const override { return "slots"; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, std::min(W - ui.dp(40), ui.dp(560)), ui.dp(330));
        ui.panel(p);
        ui.text(fresh_ ? "New character: pick a save slot" : "Continue: pick a save", p.cx(), p.y + ui.dp(22), 18, col::gold, Align::CENTER);
        float y = p.y + ui.dp(64);
        for (int s = 1; s <= Shell::kSlots; s++) {
            bool used = sh.slotUsed(s);
            Rect r{p.x + ui.dp(28), y, p.w - ui.dp(56), ui.dp(52)};
            y += r.h + ui.dp(10);
            bool enabled = fresh_ || used;
            if (ui.button(r, sh.slotDescribe(s), fresh_ && !used ? goldButton() : steelButton(), enabled)) {
                if (!fresh_) { sh.continueGame(s); return; }
                if (!used) { sh.newGame(s); return; }
                Shell* shp = &sh;
                ui.confirm("Replace slot " + std::to_string(s) + "?",
                           sh.slotDescribe(s) + "\n\nThis character is lost once the new one saves (the game saves by itself).",
                           [shp, s](bool yes) { if (yes) shp->newGame(s); }, "Replace", "Back");
            }
        }
        if (ui.button({p.cx() - ui.dp(70), p.bottom() - ui.dp(62), ui.dp(140), ui.dp(40)}, "Back")) sh.pop();
    }
private:
    bool fresh_;
};

// The groups down the left; the chosen group's features on the right, each with its own START.
class TestModes : public Screen {
public:
    const char* name() const override { return "tests"; }
    bool pausesWorld() const override { return !busy_; }   // the world sets the test up behind it
    bool onBack(Shell&) override { return !busy_; }
    void draw(Ui& ui, Shell& sh) override {
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect top{0, 0, W, ui.dp(48)};
        ui.panel(top, "ui_tab_gold");
        ui.text("TEST MODES", ui.dp(20), top.cy() - ui.lineH(16) * 0.42f, 16, Color::hex(0xFF2A1A08));
        ui.text("Nothing a test run does is saved.", W * 0.5f, top.cy() - ui.lineH(11) * 0.42f, 11, Color::hex(0xFF3A2A12), Align::CENTER);
        if (!busy_ && ui.closeButton({0, -ui.dp(4), W, ui.dp(48)})) { sh.pop(); return; }

        // Groups
        float lx = ui.dp(16), ly = top.bottom() + ui.dp(14), lw = ui.dp(170);
        for (int g = 0; g < (int) sh.groups.size(); g++) {
            if (ui.tab({lx, ly, lw, ui.dp(42)}, sh.groups[g].name, g == picked_) && !busy_) picked_ = g;
            ly += ui.dp(48);
        }
        // The group's features
        const TestGroup& grp = sh.groups[picked_];
        Rect area{lx + lw + ui.dp(16), top.bottom() + ui.dp(10), W - lw - ui.dp(48), H - top.bottom() - ui.dp(20)};
        ui.text(grp.name, area.x, area.y, 18, col::gold);
        float aboutH = ui.textBox(grp.about, {area.x, area.y + ui.lineH(18), area.w, 0}, 12, col::text);
        Rect list{area.x, area.y + ui.lineH(18) + aboutH + ui.dp(8), area.w, area.bottom() - (area.y + ui.lineH(18) + aboutH + ui.dp(8)) - ui.dp(30)};
        float rowH = ui.dp(74);
        float off = ui.beginScroll("tests" + std::to_string(picked_), list, grp.modes.size() * (rowH + ui.dp(6)));
        float y = list.y - off;
        for (const TestMode& m : grp.modes) {
            Rect r{list.x, y, list.w - ui.dp(10), rowH};
            ui.panel(r, "ui_box");
            ui.text(m.name, r.x + ui.dp(14), r.y + ui.dp(9), 14, col::goldLight);
            ui.textBox(m.about, {r.x + ui.dp(14), r.y + ui.dp(9) + ui.lineH(14), r.w - ui.dp(150), 0}, 10.5f, col::textDim);
            if (ui.button({r.right() - ui.dp(118), r.cy() - ui.dp(19), ui.dp(104), ui.dp(38)}, "START", goldButton(), !busy_)) {
                busy_ = true; status_ = "Setting up " + m.name + "...";
                sh.startTest(m);
            }
            y += rowH + ui.dp(6);
        }
        ui.endScroll();
        if (!status_.empty()) ui.text(status_, area.x, area.bottom() - ui.lineH(12), 12, col::goldLight);
    }
private:
    int picked_ = 0;
    bool busy_ = false;
    std::string status_;
};

}  // namespace

std::unique_ptr<Screen> makeTitle() { return std::make_unique<Title>(); }
std::unique_ptr<Screen> makeSlotPicker(bool fresh) { return std::make_unique<SlotPicker>(fresh); }
std::unique_ptr<Screen> makeTestModes() { return std::make_unique<TestModes>(); }

}  // namespace ui
