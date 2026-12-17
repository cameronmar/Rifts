// The smithy's shopfront (SmithyScreen.kt): the view from the door (ui/forge/shopfront.jpg). The smelter
// is in the left bay, the shop counter in the middle and the forge in the right bay; the player clicks the
// part they want.
//   Smelter: ore and coal into bars, on a panel over the picture (Renderer::getSmelterRows: "H|stock",
//            "R|bar|title|body|button|enabled", "N|why there's no smelter"; a row's button sends
//            settlementAction(TOWN_SMELT, bar)).
//   Counter: the shop counter (makeCounter): buy, sell and trade.
//   Keen Edge: a button on the top bar (Renderer::critEdgeRows, critEdgeAdd): critical chance added to a piece you own.
//   Forge:   the forge (makeForge), which closes back to here.
// Every way into a forge comes here first: the settlement's Blacksmith, the HUD's forge, the Collar-Smith
// and the test mode.
#include "ForgeBits.h"
#include "../GearRanks.h"

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

constexpr int kTownSmelt = 5;   // SettlementAction::TOWN_SMELT

class Smithy : public Screen {
public:
    const char* name() const override { return "smithy"; }

    bool onBack(Shell&) override {
        if (!smelter_ && !edge_) return true;
        smelter_ = edge_ = false;   // out of the smelter or the edge first
        return false;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        cover(ui, ui.tex("ui/forge/shopfront.jpg"));

        Rect top{30 * dp, 6 * dp, W - 60 * dp, 46 * dp};
        if (!smelter_ && !edge_) {
            // The three bays, each a click zone with its name plate at its foot.
            static const char* kNames[3] = {"THE SMELTER", "THE COUNTER", "THE FORGE"};
            static const char* kAbout[3] = {"Ore and coal into bars", "Buy, sell and trade", "Make and rank up weapons"};
            for (int i = 0; i < 3; i++) {
                Rect bay{W * i / 3.0f, 0, W / 3.0f, H};
                float ph = 7 * dp + ui.lineH(15) + ui.lineH(11) + 8 * dp;
                Rect plate{bay.x + 18 * dp, bay.bottom() - 16 * dp - ph, bay.w - 36 * dp, ph};
                bool over = ui.hovered(bay) && !top.has(ui.in.mx, ui.in.my);
                if (over) ui.c.gradient({bay.x, H * 0.35f, bay.w, H * 0.65f}, Color{255, 220, 150, 0}, Color{255, 220, 150, 22});
                box(ui, plate, over);
                ui.text(kNames[i], plate.cx(), plate.y + 7 * dp, 15, col::goldLight, Align::CENTER);
                ui.text(kAbout[i], plate.cx(), plate.y + 7 * dp + ui.lineH(15), 11, col::text, Align::CENTER);
                if (ui.clicked(bay) && !top.has(ui.in.mx, ui.in.my)) {
                    if (i == 0) { smelter_ = true; query(sh); }
                    else if (i == 1) { sh.push(makeCounter()); return; }
                    else { sh.push(makeForge()); return; }
                }
            }
        }

        // The gold plate along the top.
        float tx = topBar(ui, top, "THE SMITHY");
        textMid(ui, "Choose where to go", tx + 16 * dp, top.cy(), 12, col::text);
        if (ui.button({top.right() - 8 * dp - 92 * dp, top.cy() - 19 * dp, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { sh.pop(); return; }

        if (!smelter_ && !edge_ && ui.button({top.right() - 8 * dp - 92 * dp - 8 * dp - 130 * dp, top.cy() - 19 * dp, 130 * dp, 38 * dp}, "KEEN EDGE", fantasy(11))) {
            edge_ = true; said_.clear(); readEdge(sh);
        }
        if (edge_) drawEdge(ui, sh, {W * 0.5f - 290 * dp, 58 * dp, 580 * dp, H - 72 * dp});
        if (smelter_) drawSmelter(ui, sh, {30 * dp, 58 * dp, 470 * dp, H - 72 * dp});
    }

private:
    void query(Shell& sh) {
        rows_ = rowsOf(sh.r.getSmelterRows());
        queriedAt_ = sh.time;
    }

    void drawSmelter(Ui& ui, Shell& sh, Rect p) {
        float dp = ui.s;
        if (sh.time - queriedAt_ > 0.5) query(sh);   // the stock moves as the engine runs
        ui.panel(p, "ui_panel_frame");
        Rect in{p.x + 22 * dp, p.y + 14 * dp, p.w - 40 * dp, p.h - 28 * dp};
        textMid(ui, "THE SMELTER", in.x, in.y + 19 * dp, 15, col::gold);
        if (ui.button({in.right() - 92 * dp, in.y, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { smelter_ = false; return; }
        float y = in.y + 38 * dp + 2 * dp;
        std::string stock;
        for (auto& r : rows_) if (at(r, 0) == "H") { stock = at(r, 1); break; }
        y += drawLines(ui, stock, in.x, y, in.w, 12, col::text) + 6 * dp;

        Rect view{in.x, y, in.w, in.bottom() - y};
        bool vis = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("smelter", view, contentH_);
        float yy = view.y - off, w = view.w - 8 * dp;
        for (auto& r : rows_) if (at(r, 0) == "N") { yy += drawLines(ui, at(r, 1), view.x, yy, w, 13, col::goldLight); break; }
        int smelt = -1;
        for (auto& r : rows_) {
            if (at(r, 0) != "R" || r.size() < 6) continue;
            int bar;
            if (!parseInt(r[1], bar)) continue;
            bool ok = r[5] == "1";
            float bw = 104 * dp, textW = w - 18 * dp - bw - 8 * dp;
            float th = ui.lineH(13) + linesH(ui, r[3], 11, textW);
            float rh = std::max(th, 40 * dp) + 12 * dp;
            Rect row{view.x, yy, w, rh};
            box(ui, row, false);
            ui.text(r[2], row.x + 10 * dp, row.cy() - th / 2, 13, col::goldLight);
            drawLines(ui, r[3], row.x + 10 * dp, row.cy() - th / 2 + ui.lineH(13), textW, 11, col::textDim);
            if (ui.button({row.right() - 8 * dp - bw, row.cy() - 20 * dp, bw, 40 * dp}, r[4], goldSmall(11), ok) && vis) smelt = bar;
            yy += rh + 6 * dp;
        }
        ui.endScroll();
        contentH_ = yy + off - view.y;
        if (smelt >= 0) { sh.r.settlementAction(kTownSmelt, smelt); query(sh); }
    }

    void readEdge(Shell& sh) { smith_ = rowsOf(sh.r.critEdgeSmith()); edges_ = rowsOf(sh.r.critEdgeRows(stone_)); }

    // Every piece you own, what a smith has worked into its critical chance, and what the stone picked could bring it to.
    void drawEdge(Ui& ui, Shell& sh, Rect p) {
        float dp = ui.s;
        ui.panel(p, "ui_panel_frame");
        Rect in{p.x + 22 * dp, p.y + 14 * dp, p.w - 40 * dp, p.h - 28 * dp};
        textMid(ui, "KEEN EDGE", in.x, in.y + 19 * dp, 15, col::gold);
        std::string gold = std::to_string(sh.r.getPlayerGold()) + " gold";
        textMid(ui, gold, in.right() - 92 * dp - 14 * dp - ui.textWidth(gold, 12), in.y + 19 * dp, 12, col::goldLight);
        if (ui.button({in.right() - 92 * dp, in.y, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { edge_ = false; return; }
        float y = in.y + 40 * dp;
        if (smith_.size() >= 5 && smith_[0].size() >= 4) {
            auto& me = smith_[0];
            y += drawLines(ui, "Critical chance, worked into a piece. Your skill (Smithing " + me[0] + ") reaches " + me[1] + "%; the stone has its own limit. Luck " + me[2] +
                               " adds up to " + me[3] + "% past either. At most 20% on a piece, 35% on a mythical.", in.x, y, in.w, 11, col::textDim) + 4 * dp;
            // The stones: pick one.
            float gap = 6 * dp, bw = (in.w - 3 * gap) / 4, bh = ui.lineH(12) + ui.lineH(10) + 12 * dp;
            for (int k = 0; k < 4; k++) {
                auto& r = smith_[k + 1];
                Rect b{in.x + k * (bw + gap), y, bw, bh};
                bool held = toInt(at(r, 2)) > 0;
                box(ui, b, k == stone_, held, held ? 1.0f : 0.5f);
                float a = held ? 1.0f : 0.5f;
                ui.c.imageFit(ui.tex("ui/icons/" + std::string("stone_") + (k == 0 ? "common" : k == 1 ? "uncommon" : k == 2 ? "rare" : "legendary") + ".png"),
                              {b.x + 6 * dp, b.cy() - 13 * dp, 26 * dp, 26 * dp}, col::white.alpha(a));
                float tx = b.x + 37 * dp, tw = b.right() - 6 * dp - tx, ts = 12, ss = 10;
                std::string t = at(r, 0) + ", " + at(r, 1) + "%", sub = at(r, 2) + " held" + dot() + at(r, 3) + " gold";
                while (ts > 8 && ui.textWidth(t, ts) > tw) ts -= 0.5f;
                while (ss > 7.5f && ui.textWidth(sub, ss) > tw) ss -= 0.5f;
                ui.text(t, tx, b.y + 6 * dp, ts, (k == stone_ ? col::goldLight : col::text).alpha(a));
                ui.text(sub, tx, b.y + 6 * dp + ui.lineH(12), ss, col::textDim.alpha(a));
                if (ui.clicked(b) && k != stone_) { stone_ = k; said_.clear(); readEdge(sh); }
            }
            y += bh + 6 * dp;
        }
        if (!said_.empty()) y += drawLines(ui, said_, in.x, y, in.w, 12, saidGrade_ >= 0 ? rankColour(saidGrade_) : col::gold) + 4 * dp;
        Rect view{in.x, y, in.w, in.bottom() - y};
        bool vis = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("keenedge", view, edgeH_);
        float yy = view.y - off, w = view.w - 8 * dp;
        int work = -1;
        for (auto& r : edges_) {
            if (r.size() < 11) continue;
            int rank = toInt(r[2]), grade = toInt(r[4]);
            bool ok = r[8] == "1";
            std::string now = std::string(rankName(rank)) + (r[10] == "1" ? dot() + "worn" : "") + dot() + (grade < 0 ? "no work on it yet" : "");
            std::string next = ok ? "This stone: +" + r[6] + "% to +" + r[7] + "%" : r[9];
            float bw = 84 * dp, tx = view.x + 62 * dp, textW = w - 62 * dp - bw - 16 * dp;
            float th = ui.lineH(13) + ui.lineH(11) + linesH(ui, next, 11, textW), rh = std::max(th, 46 * dp) + 12 * dp;
            Rect row{view.x, yy, w, rh};
            if (row.bottom() >= view.y && row.y <= view.bottom()) {
                box(ui, row, false);
                ui.c.imageFit(ui.tex(sh.itemIcon(r[1])), {row.x + 8 * dp, row.cy() - 23 * dp, 46 * dp, 46 * dp});
                float ty = row.cy() - th / 2, size = 13;
                while (size > 10 && ui.textWidth(r[1], size) > textW) size -= 0.5f;
                ui.text(r[1], tx, ty, size, rankColour(rank));
                float nw = ui.text(now, tx, ty + ui.lineH(13), 11, col::text);
                if (grade >= 0) ui.text("+" + r[3] + "% " + rankName(grade) + " work", tx + nw, ty + ui.lineH(13), 11, rankColour(grade));
                drawLines(ui, next, tx, ty + ui.lineH(13) + ui.lineH(11), textW, 11, ok ? col::goldLight : col::textDim);
                if (ui.button({row.right() - 8 * dp - bw, row.cy() - 20 * dp, bw, 40 * dp}, "WORK", goldSmall(11), ok) && vis) work = toInt(r[0]);
            }
            yy += rh + 6 * dp;
        }
        ui.endScroll();
        edgeH_ = yy + off - view.y;
        if (work >= 0) {
            std::string came = sh.r.critEdgeAdd(work, stone_);
            auto bar = came.find('|');
            saidGrade_ = toInt(came.substr(0, bar), -1);
            said_ = came.substr(bar + 1);
            readEdge(sh);
        }
    }

    int stone_ = 0, saidGrade_ = -1;
    std::vector<Row> smith_;
    bool edge_ = false;
    std::vector<Row> edges_;
    std::string said_;
    float edgeH_ = 0;
    bool smelter_ = false;
    std::vector<Row> rows_;
    double queriedAt_ = -10;
    float contentH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeSmithy() { return std::make_unique<Smithy>(); }

}  // namespace ui
