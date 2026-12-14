// The daily and weekly board (BoardScreen.kt; QuestBoard.h): today's three tasks and this week's three, each with
// its bar, and the chest each set opens, with the time left until they turn over. Tasks pay the moment they're
// done (the HUD's banner, from takeBoardCelebrations); the board is where to see what's asked.
// Native side: Renderer::getBoardRows().
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <cstdlib>

namespace ui {

namespace {

std::vector<std::string> split(const std::string& s, char d) {
    std::vector<std::string> out;
    size_t a = 0;
    for (;;) {
        size_t b = s.find(d, a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}
std::string at(const std::vector<std::string>& f, size_t i) { return i < f.size() ? f[i] : std::string(); }

std::string clock(long long s) {
    long long d = s / 86400, h = (s % 86400) / 3600, m = (s % 3600) / 60;
    if (d > 0) return std::to_string(d) + "d " + std::to_string(h) + "h";
    if (h > 0) return std::to_string(h) + "h " + std::to_string(m) + "m";
    return std::to_string(m) + "m " + std::to_string(s % 60) + "s";
}

class Board : public Screen {
public:
    const char* name() const override { return "board"; }

    void draw(Ui& ui, Shell& sh) override {
        if (sh.time >= nextRefresh_ || sh.time - lastDraw_ > 0.25) refresh(sh);   // once a second, and on open
        lastDraw_ = sh.time;
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect top{ui.dp(30), ui.dp(6), W - ui.dp(60), ui.dp(46)};
        ui.panel(top, "ui_tab_gold");
        float x = top.x + ui.dp(20);
        float tw = ui.textShadow("DAILY & WEEKLY", x, top.cy() - ui.lineH(16) * 0.45f, 16, col::gold);
        ui.text(streak_, x + tw + ui.dp(16), top.cy() - ui.lineH(12) * 0.45f, 12, col::goldLight);
        ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 12;
        if (ui.button({top.right() - ui.dp(8) - ui.dp(92), top.cy() - ui.dp(19), ui.dp(92), ui.dp(38)}, "BACK", st)) { sh.pop(); return; }

        Rect cols{ui.dp(36), ui.dp(58), W - ui.dp(72), H - ui.dp(58) - ui.dp(10)};
        float cw = (cols.w - ui.dp(16)) / 2;
        column(ui, {cols.x, cols.y, cw, cols.h}, "TODAY", "Turns over in " + clock(leftDay_), 0, dayChest_, false);
        column(ui, {cols.x + cw + ui.dp(16), cols.y, cw, cols.h}, "THIS WEEK", "Turns over in " + clock(leftWeek_), 1, weekChest_, true);
    }

private:
    void refresh(Shell& sh) {
        nextRefresh_ = sh.time + 1.0;
        tasks_.clear();
        std::vector<std::string> head;
        for (auto& r : sh.r.getBoardRows()) {
            if (r.rfind("H|", 0) == 0) head = split(r, '|');
            else if (r.rfind("T|", 0) == 0) tasks_.push_back(split(r, '|'));
        }
        if (head.empty()) return;
        leftDay_ = atoll(at(head, 1).c_str());
        leftWeek_ = atoll(at(head, 2).c_str());
        int streak = atoi(at(head, 3).c_str());
        dayChest_ = at(head, 4) == "1";
        weekChest_ = at(head, 5) == "1";
        streak_ = streak > 1 ? "Daily chest streak: " + std::to_string(streak) + " days (+" + std::to_string(10 * std::min(5, streak - 1)) + "% gold)"
                             : "Open the daily chest on days in a row for a streak";
    }

    // A bar in the kit's steel trough: gold for the day, violet for the week, bright when full.
    void bar(Ui& ui, Rect r, float f, Color c) {
        ui.panel(r, "ui_bar_trough");
        Rect in = r.inset(ui.dp(1.6f));
        in.w *= std::clamp(f, 0.0f, 1.0f);
        ui.c.fill(in, c);
        ui.c.fill({in.x, in.y, in.w, in.h * 0.4f}, Color{255, 255, 255, 50});
    }

    void column(Ui& ui, Rect r, const char* title, const std::string& left, int kind, bool chest, bool weekly) {
        float y = r.y;
        ui.textShadow(title, r.x, y, 15, col::gold);
        ui.text(left, r.right(), y + ui.lineH(15) - ui.lineH(11) - ui.dp(1), 11, col::text, Align::RIGHT);
        y += ui.lineH(15);
        int done = 0;
        for (auto& t : tasks_) {
            if (at(t, 1) != std::to_string(kind)) continue;
            int prog = atoi(at(t, 3).c_str()), target = std::max(1, atoi(at(t, 4).c_str()));
            if (at(t, 4).empty()) target = 1;
            bool ok = at(t, 5) == "1";
            if (ok) done++;
            y += ui.dp(5);
            Rect c{r.x, y, r.w, ui.dp(50)};
            ui.panel(c, ok ? "ui_box_lit" : weekly ? "ui_box_violet" : "ui_box");
            Rect in{c.x + ui.dp(12), c.y + ui.dp(6), c.w - ui.dp(24), c.h - ui.dp(12)};
            float tx = in.x;
            if (ok) { ui.c.imageFit(ui.tex("ui_check"), {in.x, in.y + ui.lineH(13) * 0.5f - ui.dp(7), ui.dp(14), ui.dp(14)}); tx += ui.dp(19); }
            std::string count = std::to_string(std::min(prog, target)) + " / " + std::to_string(target);
            float cwid = ui.text(count, in.right(), in.y + ui.dp(1), 12, col::goldLight, Align::RIGHT);
            std::string what = at(t, 2);
            float room = in.right() - cwid - ui.dp(8) - tx;
            while (what.size() > 4 && ui.textWidth(what, 13) > room) what.erase(what.size() - 4), what += "...";
            ui.text(what, tx, in.y, 13, ok ? col::goldLight : col::text);
            bar(ui, {in.x, in.bottom() - ui.dp(8), in.w, ui.dp(8)}, (float) prog / target,
                ok ? Color{255, 214, 110, 255} : weekly ? Color{160, 120, 240, 255} : Color{214, 150, 54, 255});
            y += c.h;
        }
        y += ui.dp(8);
        Rect c{r.x, y, r.w, ui.dp(56)};
        float a = chest ? 0.6f : 1.0f;
        ui.panel(c, weekly ? "ui_box_violet" : "ui_box_lit", Color{255, 255, 255, (uint8_t) (255 * a)});
        Rect in{c.x + ui.dp(14), c.y + ui.dp(7), c.w - ui.dp(26), c.h - ui.dp(14)};
        ui.textShadow(weekly ? "THE WEEK'S CHEST" : "THE DAY'S CHEST", in.x, in.y, 14, col::goldLight.alpha(a));
        std::string state = chest ? "Opened" : std::to_string(done) + " of 3 done: opens when all are";
        ui.text(state, in.right(), in.y + ui.dp(2), 11, col::text.alpha(a), Align::RIGHT);
        ui.text(weekly ? "Rare mana stone, 5 bars, gold and XP" : "A mana stone, gold and XP; more on a streak", in.x, in.y + ui.lineH(14) + ui.dp(1), 11, col::text.alpha(a));
    }

    std::vector<std::vector<std::string>> tasks_;
    std::string streak_;
    long long leftDay_ = 0, leftWeek_ = 0;
    bool dayChest_ = false, weekChest_ = false;
    double lastDraw_ = -10, nextRefresh_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeBoard() { return std::make_unique<Board>(); }

}  // namespace ui
