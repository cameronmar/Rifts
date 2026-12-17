// The loot window (LootWindow.kt, docs/LOOT.md): what lies round the pile you opened, a row for each thing.
// Click a row to take it, or TAKE ALL. It's small and to the right, so the world stays in view (the HUD
// stays, the world runs, as on the phone), and it closes by itself once it's empty, you walk off or a fight
// starts (the engine stops answering with rows). The shell opens it after Renderer::openLoot succeeded.
//
// Rows: Simulation::lootRows, "kind|key|count|name" (kind 0 gold, 1 mana stones by rank, 2 components,
// 3 gear); takeLoot(kind, key), kind -1 for all of it.
//
// For a picture with no pile to hand: RIFTS_LOOT_DEMO=1 in the environment fills it with sample rows.
#include "../Screens.h"
#include "../GearRanks.h"

#include "Renderer.h"

#include <cstdlib>

namespace ui {

namespace {

class Loot : public Screen {
public:
    const char* name() const override { return "loot"; }
    bool pausesWorld() const override { return false; }
    bool showsHud() const override { return true; }
    bool onBack(Shell& sh) override { sh.r.closeLoot(); return true; }

    void draw(Ui& ui, Shell& sh) override {
        // Poll the engine five times a second (the phone's 200 ms), and after every take.
        if (first_ || sh.time - polled_ > 0.2) { poll(sh); first_ = false; }
        if (rows_.empty()) { close(sh); return; }
        opened_ += sh.dt;

        float W = (float) ui.width(), H = (float) ui.height();
        float slide = std::max(0.0f, 1.0f - opened_ / 0.16f);   // it slides in from the right
        Rect p{W - ui.dp(28) - ui.dp(270) + slide * ui.dp(24), H * 0.5f - ui.dp(150), ui.dp(280), ui.dp(300)};
        Color fade = col::white.alpha(1.0f - slide);
        ui.panel(p, "ui_panel_frame", fade);
        if (ui.hovered(p)) ui.overWidget = true;   // a click between the rows isn't the world's

        Rect in{p.x + ui.dp(22), p.y + ui.dp(18), p.w - ui.dp(44), p.h - ui.dp(36)};
        ui.text("Loot", in.x, in.y + ui.dp(10), 17, col::goldLight);
        Rect x{in.right() - ui.dp(36), in.y, ui.dp(40), ui.dp(40)};
        bool xHeld = ui.in.down && ui.hovered(x);
        ui.c.imageFit(ui.tex(xHeld ? "ui_close_button_pressed" : "ui_close_button"), x.inset(ui.dp(4)),
                      ui.hovered(x) ? Color{255, 245, 225, 255} : col::white);
        if (ui.clicked(x)) { close(sh); return; }

        Rect takeAll{in.x, in.bottom() - ui.dp(40), in.w, ui.dp(40)};
        Rect list{in.x, in.y + ui.dp(44), in.w, takeAll.y - ui.dp(6) - in.y - ui.dp(44)};
        float off = ui.beginScroll("loot_rows", list, listH_);
        float y = list.y - off;
        for (auto& r : rows_) {
            Rect row{list.x, y, list.w - (listH_ > list.h ? ui.dp(8) : 0), ui.dp(46)};
            bool hov = ui.hovered(row);
            ui.panel(row, "ui_box", hov ? Color{255, 245, 225, 255} : col::white);
            if (hov) ui.c.fill(row.inset(ui.dp(3)), Color{227, 184, 92, 22});
            Rect slot{row.x + ui.dp(6), row.y + ui.dp(4), ui.dp(38), ui.dp(38)};
            ui.panel(slot, "ui_slot_small");
            Rect pic = slot.inset(ui.dp(4));
            switch (r.kind) {
                case 0: ui.c.imageFit(ui.tex("loot_gold"), pic); break;
                case 1: {   // a rarer stone burns its own colour
                    static const uint32_t tint[] = {0xFFFFFFFF, 0xFF7FE08A, 0xFFB48CFF, 0xFFFFC24D};
                    ui.c.imageFit(ui.tex("icon_stone"), pic, Color::hex(tint[std::clamp(r.key, 0, 3)]));
                    break;
                }
                case 2: ui.c.imageFit(ui.tex("icon_component"), pic); break;
                default: {
                    std::string icon = sh.itemIcon(r.name);
                    ui.c.imageFit(ui.tex(icon.empty() ? "act_search" : icon), pic);
                }
            }
            float countW = r.count > 1 ? ui.textWidth(std::to_string(r.count), 14) + ui.dp(8) : 0;
            float tx = slot.right() + ui.dp(10), tw = row.right() - ui.dp(12) - countW - tx;
            ui.c.pushClip({tx, row.y, tw, row.h});
            ui.text(r.name, tx, row.cy() - ui.lineH(13) * 0.42f, 13, r.rank >= 0 ? rankColour(r.rank) : col::text);
            ui.c.popClip();
            if (r.count > 1) ui.text(std::to_string(r.count), row.right() - ui.dp(12), row.cy() - ui.lineH(14) * 0.42f, 14, col::goldLight, Align::RIGHT);
            if (ui.clicked(row)) { take(sh, r.kind, r.key); return; }
            y += row.h + ui.dp(5);
        }
        ui.endScroll();
        listH_ = y + off - list.y;

        ButtonStyle st = goldButton(); st.textSize = 13;
        if (ui.button(takeAll, "TAKE ALL", st)) take(sh, -1, 0);
    }

private:
    struct Row { int kind = 0, key = 0, count = 1; std::string name; int rank = -1; };   // rank: a piece of gear's

    static bool demo() { static bool d = std::getenv("RIFTS_LOOT_DEMO") != nullptr; return d; }

    void poll(Shell& sh) {
        polled_ = sh.time;
        std::vector<std::string> raw;
        if (demo()) raw = demoRows_;
        else raw = sh.r.lootRows();
        auto ranks = demo() ? std::vector<int>{} : sh.r.lootGearRanks();
        rows_.clear();
        for (auto& s : raw) {
            // "kind|key|count|name" (the name may hold anything after the third bar)
            size_t a = s.find('|'), b = a == std::string::npos ? a : s.find('|', a + 1), c = b == std::string::npos ? b : s.find('|', b + 1);
            if (c == std::string::npos) continue;
            Row r;
            r.kind = std::atoi(s.substr(0, a).c_str());
            r.key = std::atoi(s.substr(a + 1, b - a - 1).c_str());
            r.count = std::atoi(s.substr(b + 1, c - b - 1).c_str());
            if (r.count <= 0) r.count = 1;
            r.name = s.substr(c + 1);
            if (r.kind == 3 && r.key >= 0 && r.key < (int) ranks.size()) r.rank = ranks[r.key];
            rows_.push_back(r);
        }
    }

    void take(Shell& sh, int kind, int key) {
        if (demo()) {
            if (kind < 0) demoRows_.clear();
            else for (size_t i = 0; i < demoRows_.size(); i++)
                if (std::atoi(demoRows_[i].c_str()) == kind && std::atoi(demoRows_[i].substr(demoRows_[i].find('|') + 1).c_str()) == key) { demoRows_.erase(demoRows_.begin() + i); break; }
        } else sh.r.takeLoot(kind, key);
        poll(sh);
    }

    void close(Shell& sh) {
        if (!demo()) sh.r.closeLoot();
        sh.pop();
    }

    std::vector<Row> rows_;
    std::vector<std::string> demoRows_ = {"0|0|86|Gold", "1|2|1|Rare mana stone", "1|0|3|Common mana stone", "2|0|4|Components",
                                          "3|0|1|Steel Longsword", "3|1|1|Iron Helm"};
    bool first_ = true;
    double polled_ = 0;
    float opened_ = 0, listH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeLoot() { return std::make_unique<Loot>(); }

}  // namespace ui
