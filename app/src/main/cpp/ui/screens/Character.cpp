// The character sheet (CharacterScreen.kt): who you are and your attributes (compact rows, + to spend each
// point, - to take back one not yet committed) on the left, what they add up to (strike power, Armour
// Defence, block, health, mana...) in the middle, and a slim rail to the skills, inventory and quests on the
// right. Spent points wait in a draft (Renderer::draft_) until COMMIT; leaving for the game with points still
// in the draft asks to keep them (MainActivity.askPoints).
#include "../Screens.h"

#include "Renderer.h"

namespace ui {

namespace {

std::vector<std::string> splitOn(const std::string& s, char sep) {
    std::vector<std::string> out;
    size_t a = 0;
    while (true) {
        size_t b = s.find(sep, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

class CharacterSheet : public Screen {
public:
    const char* name() const override { return "character"; }
    bool onBack(Shell& sh) override { close(sh); return false; }

    void draw(Ui& ui, Shell& sh) override {
        if (first_ || sh.time - lastRefresh_ > 0.5) { refresh(sh); first_ = false; }
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect page{ui.dp(18), ui.dp(6), W - ui.dp(36), H - ui.dp(12)};

        Rect top{page.x, page.y, page.w, ui.dp(36)};
        ui.panel(top, "ui_tab_gold");
        ui.text("CHARACTER", top.x + ui.dp(16), top.cy() - ui.lineH(14) * 0.42f, 14, col::gold);
        float wx = top.x + ui.dp(16) + ui.textWidth("CHARACTER", 14) + ui.dp(14);
        ui.c.pushClip({wx, top.y, ui.backRect(top).x - ui.dp(8) - wx, top.h});
        ui.text(who_, wx, top.cy() - ui.lineH(11) * 0.42f, 11, col::text);
        ui.c.popClip();
        if (ui.backButton(top)) { close(sh); return; }

        Rect body{page.x, top.bottom() + ui.dp(6), page.w, page.bottom() - top.bottom() - ui.dp(6)};
        float railW = ui.dp(104);
        float rest = body.w - railW - ui.dp(16);
        Rect leftP{body.x, body.y, rest / 2.1f, body.h};
        Rect midP{leftP.right() + ui.dp(8), body.y, rest - leftP.w, body.h};
        Rect rail{midP.right() + ui.dp(8), body.y, railW, body.h};

        drawLeft(ui, sh, leftP);
        drawMiddle(ui, midP);

        // The rail: SKILLS glows gold while points wait to be committed.
        float ry = rail.y;
        struct Go { const char* label; int id; };
        for (Go g : {Go{"SKILLS", 0}, Go{"INVENTORY", 1}, Go{"QUESTS", 2}, Go{"TITLE", 3}}) {
            bool glow = g.id == 0 && pending_ > 0;
            ButtonStyle st{glow ? "ui_tab_gold" : "ui_tab_small", "ui_tab_small_pressed", glow ? col::goldLight : col::text, 11};
            if (ui.button({rail.x, ry, rail.w, ui.dp(34)}, g.label, st)) {
                if (g.id == 3) {   // the next earned title (Character::cycleTitle)
                    std::string t = sh.r.cycleTitleName();
                    sh.toast(t.empty() ? "No title worn" : "Wearing: " + t);
                    refresh(sh);
                    return;
                }
                if (g.id == 0) sh.replace(makeSkills());
                else if (g.id == 1) sh.replace(makeInventory());
                else sh.replace(makeJournal());
                return;
            }
            ry += ui.dp(38);
        }
    }

private:
    void refresh(Shell& sh) {
        lastRefresh_ = sh.time;
        auto lines = splitOn(sh.r.getClassSummaryText(), '\n');
        who_ = lines.empty() ? "" : lines[0];
        detail_.assign(lines.size() > 1 ? lines.begin() + 1 : lines.end(), lines.end());
        points_ = sh.r.getAttributePoints();
        pending_ = sh.r.draftPoints();
        attrs_.clear();
        for (auto& row : sh.r.getAttributesInfo()) {
            auto f = splitOn(row, '|');
            Attr a;
            a.name = f[0];
            a.value = f.size() > 1 ? f[1] : "0";
            a.added = sh.r.draftCount(a.name);
            attrs_.push_back(a);
        }
        derived_.clear();
        for (auto& row : sh.r.derivedStats()) {
            auto f = splitOn(row, '|');
            if (f.size() >= 3) derived_.push_back(f);
        }
    }

    // Back to the game: points still in the draft are kept or undone first.
    void close(Shell& sh) {
        int n = sh.r.draftPoints();
        if (n <= 0) { sh.pop(); return; }
        Shell* shp = &sh;
        sh.ui.confirm("Keep your points?", "You spent " + std::to_string(n) + " point" + (n == 1 ? "" : "s") + " without committing.",
                      [shp](bool keep) {
                          if (keep) shp->r.commitPoints(); else shp->r.revertPoints();
                          shp->pop();
                      }, "COMMIT", "UNDO");
    }

    float heading(Ui& ui, Rect c, float y, const std::string& s) {
        y += ui.dp(8);
        ui.text(s, c.x, y, 10.5f, col::gold);
        return y + ui.lineH(10.5f) + ui.dp(3);
    }

    // The steel box with a gold + or - on it.
    bool signButton(Ui& ui, Rect r, bool plus, bool enabled) {
        bool held = enabled && !ui.blocked_ && ui.in.down && ui.hovered(r);
        Color tint = !enabled ? Color{255, 255, 255, 90} : ui.hovered(r) ? Color{255, 245, 225, 255} : col::white;
        ui.panel(r, held ? "ui_box_lit" : "ui_box", tint);
        ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy(), ui.dp(14), ui.dp(14)), tint);
        return enabled && ui.clicked(r);
    }

    void drawLeft(Ui& ui, Shell& sh, Rect p) {
        ui.panel(p);
        Rect body{p.x + ui.dp(26), p.y + ui.dp(22), p.w - ui.dp(52), p.h - ui.dp(42)};
        float off = ui.beginScroll("character_left", body, leftH_);
        float w = body.w - ui.dp(8);
        Rect c{body.x, body.y, w, 0};
        float y = body.y - off;
        for (auto& l : detail_) y += ui.textBox(l, {c.x, y, w, 0}, 10, col::textDim);
        y = heading(ui, c, y, points_ > 0 ? "ATTRIBUTES  \xC2\xB7  " + std::to_string(points_) + " TO SPEND" : "ATTRIBUTES");
        bool changed = false;
        if (pending_ > 0) {
            y += ui.dp(4);
            y += ui.textBox(std::to_string(pending_) + " point" + (pending_ == 1 ? "" : "s") + " not yet committed. COMMIT locks them in.",
                            {c.x, y, w, 0}, 10, col::textDim);
            y += ui.dp(4);
            float bw = (w - ui.dp(6)) * 0.5f;
            ButtonStyle gs = smallGold(); gs.textSize = 11;
            ButtonStyle ss = steelButton(); ss.textSize = 11;
            if (ui.button({c.x, y, bw, ui.dp(34)}, "COMMIT", gs)) { sh.r.commitPoints(); changed = true; }
            if (ui.button({c.x + bw + ui.dp(6), y, bw, ui.dp(34)}, "UNDO ALL", ss)) { sh.r.revertPoints(); changed = true; }
            y += ui.dp(38);
        }
        for (auto& a : attrs_) {
            float rh = ui.dp(34);
            Rect plus{c.x + w - ui.dp(34), y + ui.dp(2), ui.dp(34), ui.dp(30)};
            Rect minus{plus.x - ui.dp(4) - ui.dp(34), plus.y, ui.dp(34), ui.dp(30)};
            float ty = y + rh * 0.5f - ui.lineH(13) * 0.42f;
            ui.text(a.name, c.x, ty, 13, col::text);
            float vx = minus.x - ui.dp(8);
            ui.text(a.value, vx, ty, 13, col::goldLight, Align::RIGHT);
            if (a.added > 0) ui.text("+" + std::to_string(a.added), vx - ui.dp(40), ty + ui.dp(1), 11, col::up, Align::RIGHT);
            if (signButton(ui, minus, false, a.added > 0)) { sh.r.refundAttributePoint(a.name); changed = true; }
            if (signButton(ui, plus, true, points_ > 0)) { sh.r.investAttributePoint(a.name); changed = true; }
            y += rh;
            // A divider: a fine gold wire, faint.
            ui.c.gradient({c.x + ui.dp(2), y + ui.dp(2), w - ui.dp(4), ui.dp(1.2f)}, Color{227, 184, 92, 20}, Color{227, 184, 92, 70}, true);
            y += ui.dp(5);
        }
        ui.endScroll();
        leftH_ = y + off - body.y;
        if (changed) refresh(sh);
    }

    void drawMiddle(Ui& ui, Rect p) {
        ui.panel(p);
        Rect body{p.x + ui.dp(26), p.y + ui.dp(22), p.w - ui.dp(52), p.h - ui.dp(42)};
        float off = ui.beginScroll("character_mid", body, midH_);
        float w = body.w - ui.dp(8);
        Rect c{body.x, body.y, w, 0};
        float y = body.y - off;
        std::string group;
        for (auto& f : derived_) {
            if (f[0] != group) {
                group = f[0];
                std::string up = group;
                for (auto& ch : up) ch = (char) std::toupper((unsigned char) ch);
                y = heading(ui, c, y, up);
            }
            float vw = ui.textWidth(f[2], 12);
            ui.text(f[2], c.x + w, y + ui.dp(1), 12, col::goldLight, Align::RIGHT);
            y += ui.dp(1) + std::max(ui.lineH(12), ui.textBox(f[1], {c.x, y + ui.dp(1), w - vw - ui.dp(10), 0}, 12, col::text)) + ui.dp(1);
        }
        ui.endScroll();
        midH_ = y + off - body.y;
    }

    struct Attr { std::string name, value; int added = 0; };
    std::string who_;
    std::vector<std::string> detail_;
    std::vector<Attr> attrs_;
    std::vector<std::vector<std::string>> derived_;
    int points_ = 0, pending_ = 0;
    float leftH_ = 0, midH_ = 0;
    bool first_ = true;
    double lastRefresh_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeCharacter() { return std::make_unique<CharacterSheet>(); }

}  // namespace ui
