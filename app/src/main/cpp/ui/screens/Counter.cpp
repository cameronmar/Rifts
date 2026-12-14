// The smithy's shop counter (CounterScreen.kt): the view across it to the open door (ui/forge/counter.jpg).
// Three choices stand on the counter:
//   BUY    the market's stock, for gold.
//   SELL   the player's spare gear, bars, coal and mana stones, for gold.
//   TRADE  no gold: materials offered for other materials or for a piece off the shelves. The smith turns
//          both sides into gold, adds the exchange fee and says whether the offer is fair.
// Each opens a list over the picture. It closes back to the shopfront.
//
// Engine (Renderer.h, Counter.h): getShopItems/buyShopItem (the market), getCounterSellRows/counterSell,
// getCounterGoods/counterTrade.
#include "ForgeBits.h"

#include <functional>
#include <map>

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

class Counter : public Screen {
public:
    const char* name() const override { return "counter"; }

    bool onBack(Shell& sh) override {
        if (back(sh)) return false;   // out of a list first
        return true;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        if (!started_) { started_ = true; refresh(sh); }
        if (sh.time - queriedAt_ > 0.5) refresh(sh);   // gold and stock move as the engine runs
        cover(ui, ui.tex("ui/forge/counter.jpg"));
        pending_ = nullptr;

        Rect top{30 * dp, 6 * dp, W - 60 * dp, 46 * dp};
        if (mode_ == Mode::NONE) {
            // The three choices, along the counter.
            static const char* kName[3] = {"BUY", "SELL", "TRADE"};
            static const char* kAbout[3] = {"What the smith has for sale", "Your gear, bars and stones, for gold", "Materials for materials or weapons, no gold"};
            float pw = 210 * dp, ph = 92 * dp, gap = 14 * dp, x = W / 2 - (3 * pw + 2 * gap) / 2, y = H - 16 * dp - ph;
            for (int i = 0; i < 3; i++) {
                Rect r{x + i * (pw + gap), y, pw, ph};
                box(ui, r, false, true);
                float ah = linesH(ui, kAbout[i], 11, pw - 20 * dp);
                float th = ui.lineH(18) + ah, ty = r.cy() - th / 2;
                ui.text(kName[i], r.cx(), ty, 18, col::goldLight, Align::CENTER);
                drawLines(ui, kAbout[i], r.x + 10 * dp, ty + ui.lineH(18), pw - 20 * dp, 11, col::text, 0, Align::CENTER);
                if (ui.clicked(r)) open((Mode) (i + 1), sh);
            }
        }

        float tx = topBar(ui, top, "THE COUNTER");
        textMid(ui, std::to_string(gold_) + " gold", tx + 16 * dp, top.cy(), 12, col::text);
        if (ui.button({top.right() - 8 * dp - 92 * dp, top.cy() - 19 * dp, 92 * dp, 38 * dp}, "BACK", fantasy(11))) {
            if (!back(sh)) { sh.pop(); return; }
        }

        if (mode_ != Mode::NONE) drawPanel(ui, sh, Rect::centered(W / 2, (56 * dp + H - 12 * dp) / 2, 560 * dp, H - 68 * dp));
        if (pending_) { auto p = pending_; pending_ = nullptr; p(); }
    }

private:
    enum class Mode { NONE, BUY, SELL, TRADE };

    void clearTrade() { offer_.clear(); wantKind_ = -1; wantCount_ = 1; wantName_.clear(); choosingWant_ = false; }

    // Out of a list first (and in TRADE, back to what to give). True if it was used.
    bool back(Shell& sh) {
        if (mode_ == Mode::NONE) return false;
        if (mode_ == Mode::TRADE && choosingWant_) choosingWant_ = false; else { mode_ = Mode::NONE; note_.clear(); }
        refresh(sh);
        return true;
    }

    void open(Mode m, Shell& sh) { mode_ = m; clearTrade(); note_.clear(); refresh(sh); scrollGen_++; }

    std::string offerText() const {
        std::string s;
        for (auto& [id, n] : offer_) if (n > 0) s += (s.empty() ? "" : ",") + std::to_string(id) + ":" + std::to_string(n);
        return s;
    }

    void refresh(Shell& sh) {
        queriedAt_ = sh.time;
        gold_ = sh.r.getPlayerGold();
        buy_ = rowsOf(sh.r.getShopItems(1));
        sell_.clear();
        for (auto& r : rowsOf(sh.r.getCounterSellRows())) if (r.size() >= 6) sell_.push_back(r);
        goods_.clear();
        for (auto& r : rowsOf(sh.r.getCounterGoods())) if (r.size() >= 5) goods_.push_back(r);
        // What was put down may be gone, or more than is held now.
        for (auto& g : goods_) {
            int id, held = toInt(g[2]);
            if (!parseInt(g[0], id)) continue;
            auto it = offer_.find(id);
            if (it != offer_.end() && it->second > held) it->second = held;
        }
        if (mode_ == Mode::TRADE && !choosingWant_) verdict_ = split(sh.r.counterTrade(offerText(), wantKind_, wantId_, wantCount_, false));
    }

    // The smith's sum, over the list: "fair 1/0|offered worth|asked worth|fee|verdict|done 1/0".
    void verdictNote(std::string& text, Color& c) const {
        bool fair = at(verdict_, 0) == "1";
        std::string offered = at(verdict_, 1, "0");
        int asked = toInt(at(verdict_, 2)), fee = toInt(at(verdict_, 3));
        std::string sum = asked > 0 ? "Your offer is worth " + offered + " gold. The smith asks " + std::to_string(asked) + " + " + std::to_string(fee) +
                                          " fee = " + std::to_string(asked + fee) + ".  " : "";
        text = (note_.empty() ? "" : note_ + ". ") + sum + at(verdict_, 4) + ".";
        bool anyOffer = false;
        for (auto& kv : offer_) if (kv.second > 0) anyOffer = true;
        c = fair ? rgba(150, 220, 130) : (asked > 0 && anyOffer) ? rgba(240, 130, 96) : col::goldLight;
    }

    void drawPanel(Ui& ui, Shell& sh, Rect p) {
        float dp = ui.s;
        ui.panel(p, "ui_panel_frame");
        Rect in{p.x + 22 * dp, p.y + 14 * dp, p.w - 40 * dp, p.h - 28 * dp};
        std::string title = mode_ == Mode::BUY ? "BUY" : mode_ == Mode::SELL ? "SELL" : choosingWant_ ? "TRADE" + dot() + "WHAT DO YOU WANT?" : "TRADE" + dot() + "NO GOLD CHANGES HANDS";
        textMid(ui, title, in.x, in.y + 19 * dp, 15, col::gold);
        if (ui.button({in.right() - 92 * dp, in.y, 92 * dp, 38 * dp}, "DONE", fantasy(11))) { pending_ = [this, &sh] { back(sh); }; }
        float y = in.y + 38 * dp + 2 * dp;
        // The note: the last thing done, or (TRADE) the smith's sum.
        std::string nt = note_;
        Color nc = col::goldLight;
        bool trading = mode_ == Mode::TRADE && !choosingWant_;
        if (trading) verdictNote(nt, nc);
        if (!nt.empty() || trading) {
            float h = std::max(linesH(ui, nt, 12, in.w), trading ? ui.lineH(12) * 2 : 0.0f);
            drawLines(ui, nt, in.x, y, in.w, 12, nc);
            y += h + 4 * dp;
        }

        Rect view{in.x, y, in.w, in.bottom() - y};
        vis_ = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("counter" + std::to_string(scrollGen_), view, contentH_);
        float yy = view.y - off, w = view.w - 8 * dp;
        if (mode_ == Mode::BUY) yy = fillBuy(ui, sh, view.x, yy, w);
        else if (mode_ == Mode::SELL) yy = fillSell(ui, sh, view.x, yy, w);
        else if (choosingWant_) yy = fillWants(ui, sh, view.x, yy, w);
        else yy = fillTrade(ui, sh, view.x, yy, w);
        ui.endScroll();
        contentH_ = yy + off - view.y;
    }

    // A row: an optional picture, a title and a line under it, an optional second button, the action.
    float row(Ui& ui, float x, float y, float w, const std::string* iconName, const std::string& title, const std::string& sub,
              const std::string& action, bool enabled, const std::string& more, std::function<void()> moreClick, std::function<void()> click) {
        float dp = ui.s;
        float aw = (action.size() > 6 ? 104 : 86) * dp, mw = more.empty() ? 0 : 78 * dp + 6 * dp;
        float ix = iconName ? 46 * dp : 0;
        float tx = x + 10 * dp + ix + (iconName ? 10 * dp : 2 * dp);
        float tw = x + w - 8 * dp - aw - 6 * dp - mw - tx;
        auto subL = lines(ui, sub, 11, tw, 2);
        float th = ui.lineH(13) + subL.size() * ui.lineH(11);
        float rh = std::max({th, ix, 38 * dp}) + 10 * dp;
        Rect r{x, y, w, rh};
        box(ui, r, false);
        if (iconName && !iconName->empty()) ui.c.imageFit(icon(ui, *iconName), {x + 10 * dp, r.cy() - 23 * dp, 46 * dp, 46 * dp});
        float ty = r.cy() - th / 2;
        ui.text(ellipsize(ui, title, 13, tw), tx, ty, 13, col::goldLight);
        ty += ui.lineH(13);
        for (auto& l : subL) { ui.text(l, tx, ty, 11, col::textDim); ty += ui.lineH(11); }
        float bx = r.right() - 8 * dp - aw;
        if (ui.button({bx, r.cy() - 19 * dp, aw, 38 * dp}, action, goldSmall(11), enabled) && vis_) pending_ = click;
        if (!more.empty() && ui.button({bx - 6 * dp - 78 * dp, r.cy() - 19 * dp, 78 * dp, 38 * dp}, more, steel(11)) && vis_) pending_ = moreClick;
        return y + rh + 6 * dp;
    }

    // "name|price|locked|description"
    float fillBuy(Ui& ui, Shell& sh, float x, float y, float w) {
        int have = gold_;
        bool any = false;
        for (size_t i = 0; i < buy_.size(); i++) {
            auto& r = buy_[i];
            if (r.size() < 3) continue;
            any = true;
            int price = toInt(r[1]);
            bool locked = r[2] == "1";
            std::string about = replaceAll(at(r, 3), "\n", " ");
            std::string name = r[0];
            int idx = (int) i;
            y = row(ui, x, y, w, nullptr, name, locked ? "Your rank is too low for this yet" : about, std::to_string(price) + " gold", !locked && have >= price,
                    "", nullptr, [this, &sh, idx, name] {
                        switch (sh.r.buyShopItem(1, idx)) {
                            case 0: note_ = "Bought " + name + "."; break;
                            case 1: note_ = "Not enough gold."; break;
                            default: note_ = "Your rank is too low for that yet."; break;
                        }
                        refresh(sh);
                    });
        }
        if (!any) { ui.text("Nothing on the shelves today.", x, y, 13, col::text); y += ui.lineH(13); }
        return y;
    }

    // "kind|id|name|held|price each|icon|detail"
    float fillSell(Ui& ui, Shell& sh, float x, float y, float w) {
        if (sell_.empty()) y += drawLines(ui, "You've nothing spare to sell. What you're wearing stays on you.", x, y, w, 13, col::text);
        for (auto& r : sell_) {
            int kind, id;
            if (!parseInt(r[0], kind) || !parseInt(r[1], id)) continue;
            int held = toInt(r[3], 1), price = toInt(r[4]);
            std::string detail = at(r, 6), name = r[2];
            std::string sub;
            if (kind == 0) { sub = detail; if (!sub.empty()) sub += dot(); sub += std::to_string(price) + " gold"; }
            else sub = std::to_string(held) + " held" + dot() + std::to_string(price) + " gold each";
            // Goods also sell five at a time once there are five.
            bool five = kind == 1 && held >= 5;
            y = row(ui, x, y, w, &r[5], name, sub, "SELL", true, five ? "SELL 5" : "",
                    [this, &sh, kind, id, name] { sold(sh, name, sh.r.counterSell(kind, id, 5), 5); },
                    [this, &sh, kind, id, name] { sold(sh, name, sh.r.counterSell(kind, id, 1), 1); });
        }
        return y;
    }

    void sold(Shell& sh, const std::string& name, int got, int count) {
        if (got > 0) note_ = "Sold " + (count > 1 ? std::to_string(count) + " " : std::string()) + name + " for " + std::to_string(got) + " gold.";
        else note_ = "The smith won't take that now.";
        refresh(sh);
    }

    // What's asked for at the top, then the player's materials to put on the counter.
    float fillTrade(Ui& ui, Shell& sh, float x, float y, float w) {
        float dp = ui.s;
        y += heading(ui, "YOU WANT", x, y);
        {
            float rh = 38 * dp + 10 * dp;
            Rect r{x, y, w, rh};
            box(ui, r, wantKind_ >= 0);
            float bx = r.right() - 8 * dp - 90 * dp;
            if (ui.button({bx, r.cy() - 19 * dp, 90 * dp, 38 * dp}, wantKind_ < 0 ? "CHOOSE" : "CHANGE", steel(11)) && vis_)
                pending_ = [this, &sh] { choosingWant_ = true; refresh(sh); scrollGen_++; };
            if (wantKind_ == 0) {
                if (signButton(ui, {bx - 6 * dp - 46 * dp, r.cy() - 19 * dp, 46 * dp, 38 * dp}, true) && vis_) pending_ = [this, &sh] { wantCount_++; refresh(sh); };
                if (signButton(ui, {bx - 6 * dp - 46 * dp - 4 * dp - 46 * dp, r.cy() - 19 * dp, 46 * dp, 38 * dp}, false) && vis_)
                    pending_ = [this, &sh] { if (wantCount_ > 1) wantCount_--; refresh(sh); };
                bx -= 6 * dp + 96 * dp;
            }
            std::string s = wantKind_ < 0 ? "Nothing chosen yet" : wantKind_ == 0 ? std::to_string(wantCount_) + " " + wantName_ : wantName_;
            textMid(ui, ellipsize(ui, s, 13, bx - r.x - 18 * dp), r.x + 10 * dp, r.cy(), 13, col::goldLight);
            y += rh + 6 * dp;
        }
        bool fair = at(verdict_, 0) == "1";
        if (ui.button({x + w / 2 - 110 * dp, y, 220 * dp, 42 * dp}, "MAKE THE TRADE", goldSmall(11), fair) && vis_)
            pending_ = [this, &sh] {
                auto out = split(sh.r.counterTrade(offerText(), wantKind_, wantId_, wantCount_, true));
                if (at(out, 5) == "1") { note_ = at(out, 4); offer_.clear(); } else note_.clear();
                refresh(sh);
            };
        y += 42 * dp + 8 * dp;

        y += heading(ui, "YOUR OFFER" + dot() + "WHAT YOU PUT ON THE COUNTER", x, y);
        bool any = false;
        for (auto& g : goods_) {
            int id, held = toInt(g[2]);
            if (!parseInt(g[0], id)) continue;
            if (held <= 0 || (wantKind_ == 0 && id == wantId_)) continue;
            any = true;
            int put = offer_.count(id) ? offer_[id] : 0;
            float rh = std::max(40 * dp, ui.lineH(13) + ui.lineH(11)) + 8 * dp;
            Rect r{x, y, w, rh};
            box(ui, r, put > 0);
            ui.c.imageFit(icon(ui, g[3]), {r.x + 10 * dp, r.cy() - 20 * dp, 40 * dp, 40 * dp});
            // From the right: +5, +, -, the count.
            float bx = r.right() - 8 * dp;
            auto step = [&](const char* label, int by, float bw) {
                bx -= bw;
                Rect b{bx, r.cy() - 19 * dp, bw, 38 * dp};
                bool hit = by == 1 || by == -1 ? signButton(ui, b, by > 0) : ui.button(b, label, ButtonStyle{"ui_box", "ui_box_lit", col::text, 11});
                if (hit && vis_) pending_ = [this, id, by, held] { offer_[id] = std::clamp((offer_.count(id) ? offer_[id] : 0) + by, 0, held); note_.clear(); };
                bx -= 4 * dp;
            };
            step("+5", 5, 46 * dp); step("+", 1, 42 * dp); step("-", -1, 42 * dp);
            float cx = bx - 20 * dp;
            textMid(ui, std::to_string(put), cx, r.cy(), 16, put > 0 ? col::goldLight : col::textDim, Align::CENTER);
            float tx = r.x + 10 * dp + 40 * dp + 10 * dp, tw = cx - 22 * dp - tx;
            float th = ui.lineH(13) + ui.lineH(11), ty = r.cy() - th / 2;
            ui.text(ellipsize(ui, g[1], 13, tw), tx, ty, 13, col::goldLight);
            ui.text(ellipsize(ui, std::to_string(held) + " held" + dot() + "worth " + g[4] + " gold each", 11, tw), tx, ty + ui.lineH(13), 11, col::textDim);
            y += rh + 5 * dp;
        }
        if (!any) { ui.text("You've no bars, coal or mana stones to offer.", x, y, 13, col::text); y += ui.lineH(13); }
        if (pending_) {   // the offer moved: weigh it again after the change
            auto p = pending_;
            pending_ = [this, &sh, p] { p(); refresh(sh); };
        }
        return y;
    }

    // What can be asked for: the weapons and armour on the shelves, and the materials.
    float fillWants(Ui& ui, Shell& sh, float x, float y, float w) {
        note_.clear();
        y += heading(ui, "OFF THE SHELVES", x, y);
        for (size_t i = 0; i < buy_.size(); i++) {
            auto& r = buy_[i];
            if (r.size() < 3 || r[2] == "1") continue;
            int idx = (int) i;
            std::string name = r[0];
            y = row(ui, x, y, w, nullptr, name, "worth " + r[1] + " gold" + dot() + replaceAll(at(r, 3), "\n", " "), "THIS", true, "", nullptr,
                    [this, &sh, idx, name] { wantKind_ = 1; wantId_ = idx; wantCount_ = 1; wantName_ = name; choosingWant_ = false; refresh(sh); scrollGen_++; });
        }
        y += heading(ui, "MATERIALS", x, y);
        for (auto& g : goods_) {
            int id;
            if (!parseInt(g[0], id)) continue;
            std::string name = g[1];
            y = row(ui, x, y, w, &g[3], name, "worth " + g[4] + " gold each" + dot() + "you hold " + g[2], "THIS", true, "", nullptr,
                    [this, &sh, id, name] { wantKind_ = 0; wantId_ = id; wantCount_ = 1; wantName_ = name; offer_.erase(id); choosingWant_ = false; refresh(sh); scrollGen_++; });
        }
        return y;
    }

    Mode mode_ = Mode::NONE;
    std::map<int, int> offer_;   // TRADE: what's on the counter (good -> how many)
    int wantKind_ = -1, wantId_ = 0, wantCount_ = 1;   // -1 nothing yet, 0 a material, 1 a piece off the shelves
    std::string wantName_, note_;
    bool choosingWant_ = false, started_ = false, vis_ = false;
    int gold_ = 0, scrollGen_ = 0;
    std::vector<Row> buy_, sell_, goods_;
    Row verdict_;
    double queriedAt_ = -10;
    float contentH_ = 0;
    std::function<void()> pending_;   // a click, acted on once the frame's list is drawn
};

}  // namespace

std::unique_ptr<Screen> makeCounter() { return std::make_unique<Counter>(); }

}  // namespace ui
