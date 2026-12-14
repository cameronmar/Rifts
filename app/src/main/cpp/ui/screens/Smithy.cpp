// The smithy's shopfront (SmithyScreen.kt): the view from the door (ui/forge/shopfront.jpg). The smelter
// is in the left bay, the shop counter in the middle and the forge in the right bay; the player clicks the
// part they want.
//   Smelter: ore and coal into bars, on a panel over the picture (Renderer::getSmelterRows: "H|stock",
//            "R|bar|title|body|button|enabled", "N|why there's no smelter"; a row's button sends
//            settlementAction(TOWN_SMELT, bar)).
//   Counter: the shop counter (makeCounter): buy, sell and trade.
//   Forge:   the forge (makeForge), which closes back to here.
// Every way into a forge comes here first: the settlement's Blacksmith, the HUD's forge, the Collar-Smith
// and the test mode.
#include "ForgeBits.h"

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

constexpr int kTownSmelt = 5;   // SettlementAction::TOWN_SMELT

class Smithy : public Screen {
public:
    const char* name() const override { return "smithy"; }

    bool onBack(Shell&) override {
        if (!smelter_) return true;
        smelter_ = false;   // out of the smelter first
        return false;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        cover(ui, ui.tex("ui/forge/shopfront.jpg"));

        Rect top{30 * dp, 6 * dp, W - 60 * dp, 46 * dp};
        if (!smelter_) {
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
        if (ui.button({top.right() - 8 * dp - 92 * dp, top.cy() - 19 * dp, 92 * dp, 38 * dp}, "LEAVE", fantasy(11))) { sh.pop(); return; }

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

    bool smelter_ = false;
    std::vector<Row> rows_;
    double queriedAt_ = -10;
    float contentH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeSmithy() { return std::make_unique<Smithy>(); }

}  // namespace ui
