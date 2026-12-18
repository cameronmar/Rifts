// A shop (shop_ui.xml, MainActivity.setupShop / showShop / refreshShopUI): your order's quartermaster
// (kind 0) or the market (kind 1, ShopSystem.h's ShopKind), switched by the two tabs. The stock on the
// left, one row each ("name|price|locked|description"; a locked row is next rank's preview, with the
// padlock), what's picked and BUY ITEM on the right.
//
// Engine: getShopItems(kind), buyShopItem(kind, index) (0 bought, 1 not enough gold, 2 rank too low),
// getShopHeader(kind), getPlayerGold.
#include "ForgeBits.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>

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
            // Its picture in a slot (dimmed under a padlock when your rank doesn't reach it yet), its name, its price:
            // red when you can't pay it.
            Rect pic{r.x + 8 * dp, r.cy() - 19 * dp, 38 * dp, 38 * dp};
            picture(ui, sh, pic, at(f, 0), locked);
            if (locked) ui.c.imageFit(ui.tex("act_locked"), Rect::centered(pic.cx(), pic.cy(), 24 * dp, 24 * dp));
            float x = pic.right() + 10 * dp;
            std::string price = at(f, 1) + "g";
            bool dear = atoi(at(f, 1).c_str()) > gold_;
            float pw = ui.textWidth(price, 13);
            textMid(ui, ellipsize(ui, at(f, 0), 14, r.right() - 12 * dp - pw - 8 * dp - x), x, r.cy(), 14, locked ? col::textDim : on ? col::goldLight : col::text);
            textMid(ui, price, r.right() - 12 * dp, r.cy(), 13, dear ? col::down : col::goldLight, Align::RIGHT);
            if (ui.clicked(r) && vis) {
                selected_ = (int) i;
                compare_ = sh.r.shopCompare(kind_, selected_);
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
        bool picked = selected_ >= 0 && selected_ < (int) items_.size();
        bool barred = false, dear = false;
        if (!picked) {
            std::string d = "Select an item to see what it does";
            float th = linesH(ui, d, 12, text.w);
            drawLines(ui, d, text.x, text.cy() - th / 2, text.w, 12, col::textDim, 0, Align::CENTER);
        } else {
            auto& f = items_[selected_];
            barred = at(f, 2) == "1"; dear = atoi(at(f, 1).c_str()) > gold_;
            float off2 = ui.beginScroll("shop_detail", text, detailH_), y2 = text.y - off2;
            Rect pic{text.x, y2, 64 * dp, 64 * dp};
            picture(ui, sh, pic, at(f, 0), false);
            float tx = pic.right() + 12 * dp, tw2 = text.right() - tx, ty2 = y2;
            for (auto& l : ui.font.wrap(at(f, 0), 15 * dp, tw2)) { ui.text(l, tx, ty2, 15, col::goldLight); ty2 += ui.lineH(15); }
            ui.text(at(f, 1) + " gold", tx, ty2 + 2 * dp, 12, dear ? col::down : col::gold);
            y2 = std::max(pic.bottom(), ty2 + ui.lineH(12) + 2 * dp) + 10 * dp;
            y2 += ui.textBox(replaceAll(at(f, 3), "\n", " "), {text.x, y2, text.w, 0}, 12, col::text);
            int held = holding(sh, at(f, 0));
            if (held >= 0) y2 += ui.textBox("You have " + std::to_string(held) + ".", {text.x, y2 + 4 * dp, text.w, 0}, 12, col::textDim) + 4 * dp;
            if (!compare_.empty()) {   // against what you wear there: yours, this one, and the difference
                y2 += 12 * dp;
                const std::string& mine = compare_[0];
                ui.text(mine.empty() ? "NOTHING WORN THERE NOW" : "AGAINST WHAT YOU WEAR", text.x, y2, 11, col::gold);
                y2 += ui.lineH(11);
                if (!mine.empty()) { ui.text(ellipsize(ui, mine, 11, text.w), text.x, y2, 11, col::textDim); y2 += ui.lineH(11); }
                y2 += 4 * dp;
                for (size_t i = 1; i < compare_.size(); i++) {
                    Row c = splitRow(compare_[i]);
                    float now = (float) atof(at(c, 1).c_str()), was = (float) atof(at(c, 2).c_str());
                    bool pct = at(c, 3) == "1";
                    auto show = [&](float v) {
                        char b[32];
                        if (pct) snprintf(b, sizeof b, "%d%%", (int) std::lround(v * 100));
                        else if (std::fabs(v - std::round(v)) < 0.05f) snprintf(b, sizeof b, "%d", (int) std::lround(v));
                        else snprintf(b, sizeof b, "%.1f", v);
                        return std::string(b);
                    };
                    float diff = now - was, rx = text.right() - 8 * dp;
                    ui.text(at(c, 0), text.x, y2, 12, col::text);
                    if (std::fabs(diff) > 0.0005f) ui.text((diff > 0 ? "+" : "-") + show(std::fabs(diff)), rx, y2, 12, diff > 0 ? col::up : col::down, Align::RIGHT);
                    else ui.text("same", rx, y2, 12, col::textDim, Align::RIGHT);
                    ui.text(mine.empty() ? show(now) : show(was) + "  >  " + show(now), rx - 48 * dp, y2, 12, col::goldLight, Align::RIGHT);
                    y2 += ui.lineH(12) + 2 * dp;
                }
            }
            ui.endScroll();
            detailH_ = y2 + off2 - text.y;
        }
        // The button says why when it won't.
        const char* label = barred ? "RANK TOO LOW" : dear ? "NOT ENOUGH GOLD" : "BUY ITEM";
        if (ui.button(buyR, label, ButtonStyle{"ui_button_gold", "ui_button_gold_pressed", col::gold, 15}, picked && !barred && !dear) && picked) {
            switch (sh.r.buyShopItem(kind_, selected_)) {
                case 0: sh.toast("Item Purchased!"); refresh(sh); if (selected_ >= 0) compare_ = sh.r.shopCompare(kind_, selected_); break;
                case 1: sh.toast("Not enough gold!"); break;
                case 2: sh.toast("Your rank is too low for that yet"); break;
            }
        }
    }

private:
    static Row splitRow(const std::string& s) {
        Row out; size_t a = 0;
        for (;;) { size_t b = s.find('|', a); out.push_back(s.substr(a, b == std::string::npos ? b : b - a)); if (b == std::string::npos) return out; a = b + 1; }
    }
    // An item's picture in a slot of the kit's.
    static void picture(Ui& ui, Shell& sh, Rect r, const std::string& name, bool dim) {
        ui.panel(r, "ui_slot_small");
        std::string icon = sh.itemIcon(name);
        if (!icon.empty()) ui.c.imageFit(ui.tex(icon), r.inset(r.w * 0.1f), dim ? Color{255, 255, 255, 80} : col::white);
    }
    // How many of a metal or a mana stone you hold (-1: not something counted).
    static int holding(Shell& sh, const std::string& name) {
        std::vector<std::string> rows; std::string key;
        if (name.size() > 6 && name.compare(name.size() - 6, 6, " Ingot") == 0) { rows = sh.r.getForgeMaterialsInfo(); key = name.substr(0, name.size() - 6); }
        else if (name.rfind("Mana Stone (", 0) == 0) { rows = sh.r.getForgeStonesInfo(); key = name.substr(12, name.size() - 13); }
        for (auto& r : rows) { Row f = splitRow(r); if (at(f, 0) == key) return atoi(at(f, 1).c_str()); }
        return -1;
    }

    void refresh(Shell& sh) {
        queriedAt_ = sh.time;
        items_ = rowsOf(sh.r.getShopItems(kind_));
        header_ = sh.r.getShopHeader(kind_);
        gold_ = sh.r.getPlayerGold();
        if (selected_ >= (int) items_.size()) { selected_ = -1; compare_.clear(); }
    }

    int kind_ = 1, selected_ = -1, gold_ = 0;
    std::vector<Row> items_;
    std::string header_;
    std::vector<std::string> compare_;   // Renderer::shopCompare for what's picked
    float detailH_ = 0;
    double queriedAt_ = -10;
    float contentH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeShop(int kind) { return std::make_unique<Shop>(kind); }

// The gem shop (offline placeholder, claude/placeholder-designs.md section 9): dyes for the armour (looks only),
// gold at a deliberately poor rate, and the season pass and competitions greyed until they exist. A row's button
// buys it, or wears a dye already owned. Engine: Renderer::gemShopRows / gemShopBuy / gemCount.
namespace {
class GemShop : public Screen {
public:
    const char* name() const override { return "gemshop"; }
    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        if (sh.time - queriedAt_ > 0.5) { rows_ = sh.r.gemShopRows(); gems_ = sh.r.gemCount(); queriedAt_ = sh.time; }
        ui.backdrop();
        Rect page{W * 0.5f - 300 * dp, 16 * dp, 600 * dp, H - 32 * dp};
        Rect head{page.x, page.y, page.w, 52 * dp};
        ui.panel(head, "ui_title_plaque");
        ui.text("GEM SHOP", head.x + 28 * dp, head.cy() - ui.lineH(16) * 0.5f, 16, col::gold);
        Rect bar{head.x, head.y, head.w - 20 * dp, head.h};
        ui.text("Gems: " + std::to_string(gems_), ui.backRect(bar).x - 12 * dp, head.cy() - ui.lineH(14) * 0.5f, 14, col::gold, Align::RIGHT);
        if (ui.backButton(bar)) { sh.pop(); return; }
        ui.text("Gems are earned in play (5 for each boss's first clear) until there's a store. They never buy power.",
                page.cx(), head.bottom() + 8 * dp, 10, col::textDim, Align::CENTER);
        float y = head.bottom() + 30 * dp; float rh = std::min(46 * dp, (page.bottom() - y) / std::max<size_t>(1, rows_.size()));   // (all rows on the page)
        for (const auto& row : rows_) {
            std::vector<std::string> f; { std::string p; for (char c : row + "|") { if (c == '|') { f.push_back(p); p.clear(); } else p += c; } }
            if (f.size() < 5) continue;
            const int state = atoi(f[3].c_str());
            Rect r{page.x, y, page.w, rh - 6 * dp};
            ui.panel(r, "ui_panel_small");
            ui.text(f[1], r.x + 14 * dp, r.y + 6 * dp, 13, state == 3 ? col::textDim : col::goldLight);
            ui.text(f[4], r.x + 14 * dp, r.y + 24 * dp, 9, col::textDim);
            const std::string label = state == 3 ? "LATER" : state == 2 ? "WORN" : state == 1 ? "WEAR" : f[2] == "0" ? "WEAR" : f[2] + " GEMS";
            Rect b{r.right() - 120 * dp, r.y + 7 * dp, 108 * dp, r.h - 14 * dp};
            if (state != 3 && state != 2 && ui.button(b, label)) { sh.toast(sh.r.gemShopBuy(f[0])); queriedAt_ = -10; }
            else if (state == 3 || state == 2) ui.text(label, b.cx(), b.cy() - ui.lineH(11) * 0.5f, 11, col::textDim, Align::CENTER);
            y += rh;
        }
    }
private:
    std::vector<std::string> rows_;
    int gems_ = 0;
    double queriedAt_ = -10;
};
}  // namespace

std::unique_ptr<Screen> makeGemShop() { return std::make_unique<GemShop>(); }

}  // namespace ui
