// A shop (shop_ui.xml, MainActivity.setupShop / showShop / refreshShopUI): your order's quartermaster
// (kind 0) or the market (kind 1, ShopSystem.h's ShopKind), switched by the two tabs. The stock on the
// left, one row each ("name|price|locked|description"; a locked row is next rank's preview, with the
// padlock), what's picked and BUY ITEM on the right.
//
// Engine: getShopItems(kind), buyShopItem(kind, index) (0 bought, 1 not enough gold, 2 rank too low),
// getShopHeader(kind), getPlayerGold.
#include "ForgeBits.h"

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

class Shop : public Screen {
public:
    explicit Shop(int kind) : kind_(kind) {}
    const char* name() const override { return "shop"; }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        if (sh.time - queriedAt_ > 0.5) refresh(sh);
        ui.backdrop();
        Rect page{16 * dp, 16 * dp, W - 32 * dp, H - 32 * dp};

        // The header banner: who's selling, and your gold.
        Rect head{page.x, page.y, page.w, 52 * dp};
        ui.panel(head, "ui_title_plaque");
        textMid(ui, header_.empty() ? "MERCHANT STOCK" : header_, head.x + 28 * dp, head.cy(), 16, col::gold);
        Rect bar{head.x, head.y, head.w - 20 * dp, head.h};   // (clear of the plaque's scrollwork)
        textMid(ui, "Gold: " + std::to_string(gold_), ui.backRect(bar).x - 12 * dp, head.cy(), 14, col::gold, Align::RIGHT);
        if (ui.backButton(bar)) { sh.pop(); return; }

        // Quartermaster / market.
        float ty = head.bottom() + 8 * dp, tw = (page.w - 12 * dp) / 2;
        for (int k = 0; k < 2; k++) {
            ButtonStyle st = k == kind_ ? ButtonStyle{"ui_button_gold", "ui_button_gold_pressed", col::gold, 14} : ButtonStyle{"ui_button_steel", "ui_button_steel_pressed", col::text, 14};
            if (ui.button({page.x + k * (tw + 12 * dp), ty, tw, 44 * dp}, k == 0 ? "QUARTERMASTER" : "MARKET", st) && k != kind_) {
                kind_ = k; selected_ = -1; refresh(sh);
            }
        }

        float by = ty + 44 * dp + 12 * dp;
        float listW = (page.w - 16 * dp) / 1.7f, actW = page.w - 16 * dp - listW;
        Rect listP{page.x, by, listW, page.bottom() - by}, actP{listP.right() + 16 * dp, by, actW, page.bottom() - by};

        // The stock.
        ui.panel(listP, "ui_panel_frame");
        Rect view = ui.content(listP).inset(12 * dp, 12 * dp);
        bool vis = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("shop" + std::to_string(kind_), view, contentH_);
        float y = view.y - off, w = view.w - 8 * dp;
        for (size_t i = 0; i < items_.size(); i++) {
            auto& f = items_[i];
            bool on = (int) i == selected_, locked = at(f, 2) == "1";
            Rect r{view.x, y, w, 50 * dp};
            box(ui, r, on, true);
            float x = r.x + 16 * dp;
            if (locked) { ui.c.imageFit(ui.tex("act_locked"), {x, r.cy() - 13 * dp, 26 * dp, 26 * dp}); x += 36 * dp; }
            std::string price = at(f, 1) + "g";
            float pw = ui.textWidth(price, 13);
            textMid(ui, ellipsize(ui, at(f, 0), 14, r.right() - 12 * dp - pw - 8 * dp - x), x, r.cy(), 14, on ? col::goldLight : col::text);
            textMid(ui, price, r.right() - 12 * dp, r.cy(), 13, col::goldLight, Align::RIGHT);
            if (ui.clicked(r) && vis) {
                selected_ = (int) i;
                details_ = at(f, 0) + "\n" + at(f, 1) + " gold - " + replaceAll(at(f, 3), "\n", " ");
            }
            y += r.h + 6 * dp;
        }
        ui.endScroll();
        contentH_ = y + off - view.y;

        // What's picked, and the buttons.
        ui.panel(actP, "ui_panel_frame");
        Rect ac = ui.content(actP);
        float bh = 52 * dp;
        Rect buyR{ac.x, ac.bottom() - bh, ac.w, bh};
        Rect text{ac.x + 12 * dp, ac.y + 12 * dp, ac.w - 24 * dp, buyR.y - ac.y - 24 * dp};
        std::string d = details_.empty() ? "Select an item to see details" : details_;
        float th = linesH(ui, d, 12, text.w);
        ui.c.pushClip(text);
        drawLines(ui, d, text.x, text.cy() - th / 2, text.w, 12, col::text, 0, Align::CENTER);
        ui.c.popClip();
        if (ui.button(buyR, "BUY ITEM", ButtonStyle{"ui_button_gold", "ui_button_gold_pressed", col::gold, 15}) && selected_ >= 0) {
            switch (sh.r.buyShopItem(kind_, selected_)) {
                case 0: sh.toast("Item Purchased!"); selected_ = -1; details_.clear(); refresh(sh); break;
                case 1: sh.toast("Not enough gold!"); break;
                case 2: sh.toast("Your rank is too low for that yet"); break;
            }
        }
    }

private:
    void refresh(Shell& sh) {
        queriedAt_ = sh.time;
        items_ = rowsOf(sh.r.getShopItems(kind_));
        header_ = sh.r.getShopHeader(kind_);
        gold_ = sh.r.getPlayerGold();
        if (selected_ >= (int) items_.size()) { selected_ = -1; details_.clear(); }
    }

    int kind_ = 1, selected_ = -1, gold_ = 0;
    std::vector<Row> items_;
    std::string header_, details_;
    double queriedAt_ = -10;
    float contentH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeShop(int kind) { return std::make_unique<Shop>(kind); }

}  // namespace ui
