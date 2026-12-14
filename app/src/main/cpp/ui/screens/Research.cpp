// The Research Hall (ResearchScreen.kt; ResearchSystem.h; docs/TERRITORY_BRIEF.md section 8): the researchers at
// work (each paid a day at a time: one whose wage has run out pauses, keeps its progress, and resumes when paid),
// and the three trees to start studies from. Shows rows and sends requests; the rules are native.
// Native side: Renderer::getResearchRows() / researchAction().
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>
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
const char* MID = "  \xC2\xB7  ";

class Research : public Screen {
public:
    const char* name() const override { return "research"; }

    void draw(Ui& ui, Shell& sh) override {
        if (sh.time >= nextRefresh_ || sh.time - lastDraw_ > 0.25) refresh(sh);   // once a second, and on open
        lastDraw_ = sh.time;
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect top{ui.dp(24), ui.dp(4), W - ui.dp(48), ui.dp(44)};
        ui.panel(top, "ui_tab_gold");
        float x = top.x + ui.dp(18);
        float tw = ui.textShadow("RESEARCH HALL", x, top.cy() - ui.lineH(15) * 0.45f, 15, col::gold);
        ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 11;
        Rect back{top.right() - ui.dp(8) - ui.dp(86), top.cy() - ui.dp(18), ui.dp(86), ui.dp(36)};
        float right = back.x;
        if (sh.savesOff) {   // the phone's debug build has it; the PC shows it in test runs
            Rect dbg{back.x - ui.dp(6) - ui.dp(120), back.y, ui.dp(120), ui.dp(36)};
            right = dbg.x;
            if (ui.button(dbg, "SLOT 3 (DEBUG)", st)) { send(sh, "slot3", "", 0); return; }
        }
        Rect hr{x + tw + ui.dp(14), top.y, right - ui.dp(8) - (x + tw + ui.dp(14)), top.h};
        auto lines = ui.font.wrap(header_, ui.dp(11), hr.w);
        float hy = hr.cy() - std::min<size_t>(lines.size(), 2) * ui.lineH(11) * 0.5f;
        for (size_t i = 0; i < lines.size() && i < 2; i++) { ui.text(lines[i], hr.x, hy, 11, Color{236, 222, 190, 255}); hy += ui.lineH(11); }
        if (ui.button(back, "BACK", st)) { sh.pop(); return; }

        Rect body{ui.dp(24), ui.dp(52), W - ui.dp(48), H - ui.dp(52) - ui.dp(8)};
        if (drawSlots(ui, sh, {body.x, body.y, body.w, ui.dp(84)})) return;
        drawTrees(ui, sh, {body.x, body.y + ui.dp(90), body.w, body.h - ui.dp(90)});
    }

private:
    void refresh(Shell& sh) {
        nextRefresh_ = sh.time + 1.0;
        slots_.clear(); studies_.clear();
        std::vector<std::string> s;
        for (auto& r : sh.r.getResearchRows()) {
            if (r.rfind("S|", 0) == 0) s = split(r, '|');
            else if (r.rfind("R|", 0) == 0) slots_.push_back(split(r, '|'));
            else if (r.rfind("N|", 0) == 0) studies_.push_back(split(r, '|'));
        }
        if (s.size() < 8) return;
        open_ = atoi(s[1].c_str());
        int hall = atoi(s[3].c_str());
        wage_ = s[6];
        header_ = (hall < 1 ? std::string("Build the Research Hall in your town to begin.")
                            : "Hall level " + s[3] + MID + "researchers " + s[1] + " of " + s[2] + " (a second at hall level " + s[4] + ")") +
                  MID + "wage " + wage_ + " gold a day each" + MID + s[7] + " gold";
    }

    void send(Shell& sh, const std::string& action, const std::string& id, int slot) {
        std::string r = sh.r.researchAction(action, id, slot);
        size_t bar = r.find('|');
        std::string msg = bar == std::string::npos ? r : r.substr(bar + 1);
        if (!msg.empty()) sh.toast(msg);
        refresh(sh);
    }

    // The three researchers: idle, at work (a bar, the pay left, PAY A DAY), or not yet open.
    bool drawSlots(Ui& ui, Shell& sh, Rect r) {
        float gap = ui.dp(6), w = (r.w - gap * 2) / 3;
        for (int i = 0; i < 3; i++) {
            if (i >= (int) slots_.size()) continue;
            const auto& sl = slots_[i];
            Rect c{r.x + i * (w + gap), r.y, w, r.h};
            ui.panel(c, "ui_box");
            Rect in{c.x + ui.dp(10), c.y + ui.dp(6), c.w - ui.dp(20), c.h - ui.dp(12)};
            if (i >= open_) {
                ui.text("Researcher " + std::to_string(i + 1), in.x, in.y, 12, col::text);
                ui.textBox(i == 1 ? "Opens at hall level 3" : "A permanent unlock (later)", {in.x, in.y + ui.lineH(12), in.w, 0}, 10, col::text);
            } else if (at(sl, 2).empty()) {
                ui.text("Researcher " + std::to_string(i + 1) + ": idle", in.x, in.y, 12, col::goldLight);
                ui.textBox("Start a study below", {in.x, in.y + ui.lineH(12), in.w, 0}, 10, col::text);
            } else {
                float p = (float) atof(at(sl, 4).c_str());
                long long left = atoll(at(sl, 6).c_str());
                float y = in.y;
                ui.text(at(sl, 3), in.x, y, 12, col::goldLight);
                y += ui.lineH(12);
                // The kit's recessed steel trough with its glossy gold fill (slider_track).
                Rect bar{in.x, y + ui.dp(1), in.w, ui.dp(10)};
                ui.panel(bar, "ui_bar_trough");
                Rect fb = bar.inset(ui.dp(2));
                fb.w *= std::clamp(p, 0.0f, 1.0f);
                ui.c.gradient({fb.x, fb.y, fb.w, fb.h * 0.5f}, Color::hex(0xFFFFE29A), Color::hex(0xFFD9A845));
                ui.c.gradient({fb.x, fb.y + fb.h * 0.5f, fb.w, fb.h * 0.5f}, Color::hex(0xFFD9A845), Color::hex(0xFF7A5516));
                y += ui.dp(12);
                std::string line = std::to_string((int) (p * 100)) + "%" + MID +
                                   (at(sl, 5) == "1" ? std::string("PAUSED: the wage has run out")
                                                     : "paid for " + std::to_string(left / 3600) + " h " + std::to_string((left % 3600) / 60) + " min");
                ui.text(line, in.x, y, 10, col::text);
                ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 10;
                if (ui.button({in.x, in.bottom() - ui.dp(26), in.w, ui.dp(26)}, "PAY A DAY (" + wage_ + " g)", st)) { send(sh, "pay", "", i); return true; }
            }
        }
        return false;
    }

    // The three trees, side by side, their studies as cards.
    void drawTrees(Ui& ui, Shell& sh, Rect r) {
        static const char* kNames[3] = {"THE FORGE (THE COLLAR-SMITH)", "CASTING (ENNIS)", "THE NETWORK (TAMSIN)"};
        float gap = ui.dp(6), w = (r.w - gap * 2 - ui.dp(8)) / 3;
        auto cardH = [&](const std::vector<std::string>& n) {
            float h = ui.dp(10) + ui.lineH(12) + ui.font.wrap(at(n, 4), ui.dp(10), w - ui.dp(16)).size() * ui.lineH(10);
            return h + (at(n, 7) == "done" || at(n, 7) == "busy" || at(n, 7) == "locked" ? ui.lineH(10) : ui.dp(34));
        };
        float contentH = 0;
        for (int t = 0; t < 3; t++) {
            float h = ui.lineH(11);
            for (auto& n : studies_) if (at(n, 2) == std::to_string(t)) h += ui.dp(5) + cardH(n);
            contentH = std::max(contentH, h);
        }
        float off = ui.beginScroll("research_trees", r, contentH + ui.dp(4));
        std::string start;
        for (int t = 0; t < 3; t++) {
            float x = r.x + t * (w + gap), y = r.y - off;
            ui.textShadow(kNames[t], x, y, 11, col::gold);
            y += ui.lineH(11);
            for (auto& n : studies_) {
                if (at(n, 2) != std::to_string(t)) continue;
                y += ui.dp(5);
                float h = cardH(n);
                Rect c{x, y, w, h};
                ui.panel(c, "ui_box");
                Rect in{c.x + ui.dp(8), c.y + ui.dp(5), c.w - ui.dp(16), c.h - ui.dp(10)};
                const std::string& state = at(n, 7);
                ui.text(at(n, 3), in.x, in.y, 12, state == "done" ? col::gold : col::goldLight);
                float ty = in.y + ui.lineH(12);
                ty += ui.textBox(at(n, 4), {in.x, ty, in.w, 0}, 10, col::text);
                if (state == "done") ui.text("Known", in.x, ty, 10, col::gold);
                else if (state == "busy") ui.text("Under way", in.x, ty, 10, col::text);
                else if (state == "locked") ui.text("Needs " + at(n, 8), in.x, ty, 10, col::text);
                else {
                    ButtonStyle st = goldButton(); st.text = col::text; st.textSize = 10;
                    if (ui.button({in.x, ty + ui.dp(2), in.w, ui.dp(30)}, "START: " + at(n, 5) + " g, " + at(n, 6) + " h", st)) start = at(n, 1);
                }
                y += h;
            }
        }
        ui.endScroll();
        if (!start.empty()) send(sh, "start", start, 0);
    }

    std::vector<std::vector<std::string>> slots_, studies_;
    std::string header_, wage_ = "0";
    int open_ = 0;
    double lastDraw_ = -10, nextRefresh_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeResearch() { return std::make_unique<Research>(); }

}  // namespace ui
