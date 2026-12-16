// Dungeon stages and rift runs (DungeonScreen.kt; DungeonStages.h, RiftRuns.h, docs/DUNGEONS_AND_RAIDS.md): the
// dungeons down the left, the rift runs' card at the top; the chosen dungeon's ten stages on the right, each with
// the stars won on it, Normal or Hard, solo or with a band; START sends you in. The rift panel picks a level, shows
// its currents and its Tear-Lord, and fuses salvage into mana stones.
//
// After a stage: the result card over the HUD (stars, pay, what next), from Renderer::takeStageResult(). The shell
// polls for it and shows makeStageResult(line) (declared here, as the shell has no screen open then).
//
// The leaderboard (Scores in the Kotlin): the ten best scores of each stage, kept apart from the save
// (Platform files "scores_d<d>_t<tier>_s<stage>"); test runs record nothing.
#include "../Screens.h"

#include "Renderer.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <random>

namespace ui {

std::unique_ptr<Screen> makeStageResult(const std::string& line);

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
int toInt(const std::string& s, int def = 0) {
    if (s.empty()) return def;
    char* e = nullptr; long v = strtol(s.c_str(), &e, 10);
    return e && *e == 0 ? (int) v : def;
}
std::string commas(long long v) {
    std::string s = std::to_string(v < 0 ? -v : v), out;
    for (size_t i = 0; i < s.size(); i++) { if (i && (s.size() - i) % 3 == 0) out += ','; out += s[i]; }
    return v < 0 ? "-" + out : out;
}
std::string mmss(int s) { char b[16]; snprintf(b, sizeof b, "%d:%02d", s / 60, s % 60); return b; }
const char* MID = "  \xC2\xB7  ";

// ------------------------------------------------------------------ the leaderboard, on this machine

struct Entry { int score = 0, secs = 0, damage = 0, maxHp = 1; long long at = 0; };
std::string scoreKey(int d, int tier, int stage) { return "scores_d" + std::to_string(d) + "_t" + std::to_string(tier) + "_s" + std::to_string(stage); }
std::vector<Entry> topScores(Shell& sh, int d, int tier, int stage) {
    std::vector<Entry> out;
    for (auto& e : split(sh.plat.load(scoreKey(d, tier, stage)), ';')) {
        auto f = split(e, ',');
        if (f.size() < 5 || toInt(f[0], INT_MIN) == INT_MIN) continue;
        out.push_back({toInt(f[0]), toInt(f[1]), toInt(f[2]), std::max(1, toInt(f[3], 1)), atoll(f[4].c_str())});
    }
    std::stable_sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) { return a.score > b.score; });
    return out;
}
// Adds a run; returns its place (1 = the best), or 0 if it didn't make the ten.
int recordScore(Shell& sh, int d, int tier, int stage, Entry e) {
    auto all = topScores(sh, d, tier, stage);
    all.push_back(e);
    std::stable_sort(all.begin(), all.end(), [](const Entry& a, const Entry& b) { return a.score > b.score; });
    if (all.size() > 10) all.resize(10);
    int place = 0;
    for (size_t i = 0; i < all.size(); i++) if (all[i].score == e.score && all[i].at == e.at && all[i].secs == e.secs) { place = (int) i + 1; break; }
    if (!sh.savesOff) {
        std::string s;
        for (auto& x : all) {
            if (!s.empty()) s += ";";
            s += std::to_string(x.score) + "," + std::to_string(x.secs) + "," + std::to_string(x.damage) + "," + std::to_string(x.maxHp) + "," + std::to_string(x.at);
        }
        sh.plat.store(scoreKey(d, tier, stage), s);
    }
    return place;
}
std::string bestLine(const std::vector<Entry>& top) {
    std::string s;
    for (size_t i = 0; i < top.size() && i < 3; i++) {
        if (i) s += "    ";
        s += std::to_string(i + 1) + ". " + commas(top[i].score) + " (" + mmss(top[i].secs) + ")";
    }
    return s;
}

// A burst of light and a shower of sparks (ForgeBits.kt's BurstView).
struct Burst {
    struct Spark { float x, y, vx, vy, life, max; bool gold; };
    std::vector<Spark> sparks;
    float flash = 0;
    std::minstd_rand rng{777};
    float rnd(float a, float b) { return a + (b - a) * (float) (rng() % 10000) / 10000.0f; }
    void burst(float x, float y, float strength, float dp) {
        flash = 1;
        for (int i = 0, n = (int) (150 * strength); i < n; i++) {
            float a = rnd(0, 6.2832f), sp = rnd(60, 420) * dp * (0.7f + 0.3f * strength), life = rnd(0.5f, 1.3f);
            sparks.push_back({x, y, cosf(a) * sp, sinf(a) * sp - rnd(40, 160) * dp, life, life, rng() % 3 != 0});
        }
    }
    void draw(Ui& ui, float dt) {
        if (flash > 0) {
            ui.c.fill({0, 0, (float) ui.width(), (float) ui.height()}, Color{255, 210, 120, (uint8_t) (50 * flash)});
            flash = std::max(0.0f, flash - dt * 1.6f);
        }
        for (auto& s : sparks) {
            s.life -= dt; s.vy += 520 * ui.s * dt; s.vx *= (1 - dt * 1.2f);
            s.x += s.vx * dt; s.y += s.vy * dt;
            float k = std::clamp(s.life / s.max, 0.0f, 1.0f), sz = ui.dp(1.2f + 2.0f * k);
            Color c = s.gold ? Color{255, 214, 120, (uint8_t) (255 * k)} : Color{255, 150, 70, (uint8_t) (230 * k)};
            ui.c.fill({s.x - s.vx * 0.012f - sz * 0.5f, s.y - s.vy * 0.012f - sz * 0.5f, sz, sz}, c.alpha(0.45f));
            ui.c.fill({s.x - sz * 0.5f, s.y - sz * 0.5f, sz, sz}, c);
        }
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const Spark& s) { return s.life <= 0; }), sparks.end());
    }
};

float overshoot(float t, float k) { t = std::clamp(t, 0.0f, 1.0f) - 1; return t * t * ((k + 1) * t + k) + 1; }

ButtonStyle fantasy(float size = 12) { ButtonStyle st = goldButton(); st.text = col::text; st.textSize = size; return st; }

// A tab of the strip (tab_active / tab_inactive), as wide as its words.
bool stripTab(Ui& ui, float& x, float y, const std::string& label, bool on, bool enabled) {
    ButtonStyle st{on ? "ui_tab_gold" : "ui_tab", "ui_tab_pressed", on ? Color{255, 236, 180, 255} : Color{190, 170, 140, 255}, 11};
    float w = ui.textWidth(label, 11) + ui.dp(40);
    Rect r{x, y - ui.dp(2), w, ui.dp(34)};
    x += w + ui.dp(6);
    return ui.button(r, label, st, enabled);
}
// A level stepper on the strip: the gold minus or plus on a tab.
bool signTab(Ui& ui, float& x, float y, bool plus, bool enabled) {
    Rect r{x, y - ui.dp(2), ui.dp(44), ui.dp(34)};
    x += r.w + ui.dp(6);
    bool held = enabled && ui.in.down && ui.hovered(r);
    Color a = enabled ? col::white : Color{255, 255, 255, 100};
    ui.panel(r, held ? "ui_tab_pressed" : "ui_tab", a);
    ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy(), ui.dp(14), ui.dp(14)), a);
    return enabled && ui.clicked(r);
}

struct Dungeon { int index; std::string name, where, about; int unlock; bool open; int best[2]; std::string stars[2]; int lo, hi; };
struct Rift { bool open; int level, best, salvage, runs, limit; std::string why; int fuseU, fuseR; };
struct RiftLevel { int level, enemy; std::string names; std::vector<std::string> texts; std::string lord, hall; };

struct Rows {
    std::vector<Dungeon> dungeons;
    bool hasRift = false; Rift rift{};
    std::vector<RiftLevel> levels;
    bool trialOpen = false;
};
Rows readRows(Shell& sh) {
    Rows o;
    for (auto& r : sh.r.getDungeonRows()) {
        auto f = split(r, '|');
        if (f[0] == "P") o.trialOpen = at(f, 2) == "1";
        else if (f[0] == "D" && f.size() >= 13)
            o.dungeons.push_back({toInt(f[1]), f[2], f[3], f[4], toInt(f[5]), f[6] == "1", {toInt(f[7]), toInt(f[8])}, {f[9], f[10]}, toInt(f[11]), toInt(f[12])});
        else if (f[0] == "R" && f.size() >= 7) {
            o.hasRift = true;
            o.rift = {f[1] == "1", toInt(f[2]), toInt(f[3]), toInt(f[4]), toInt(f[5]), toInt(f[6]), at(f, 7), toInt(at(f, 8), 10), toInt(at(f, 9), 25)};
        } else if (f[0] == "L" && f.size() >= 7) {
            RiftLevel l{toInt(f[1]), toInt(f[2]), f[3], {}, f[5], f[6]};
            for (auto& t : split(f[4], ';')) if (!t.empty()) l.texts.push_back(t);
            o.levels.push_back(l);
        }
    }
    return o;
}

// ------------------------------------------------------------------ the dungeon list and its stages

class Dungeons : public Screen {
public:
    explicit Dungeons(bool rift) : riftMode_(rift) { if (rift) riftLevel_ = INT_MAX; }
    const char* name() const override { return "dungeons"; }

    void draw(Ui& ui, Shell& sh) override {
        if (sh.time >= nextRefresh_ || sh.time - lastDraw_ > 0.25) refresh(sh);
        lastDraw_ = sh.time;
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect top{ui.dp(30), ui.dp(6), W - ui.dp(60), ui.dp(46)};
        ui.panel(top, "ui_tab_gold");
        ui.textShadow("DUNGEON STAGES", top.x + ui.dp(20), top.cy() - ui.lineH(16) * 0.45f, 16, col::gold);
        float bx = top.right() - ui.dp(8) - ui.dp(92);
        if (ui.button({bx, top.cy() - ui.dp(19), ui.dp(92), ui.dp(38)}, "BACK", fantasy())) { sh.pop(); return; }
        if (rows_.trialOpen && !inside_) {
            bx -= ui.dp(8) + ui.dp(120);
            if (ui.button({bx, top.cy() - ui.dp(19), ui.dp(120), ui.dp(38)}, "RANK TRIAL", fantasy())) { sh.r.startRankTrial(); sh.closeAll(); return; }
        }
        if (inside_) {
            bx -= ui.dp(8) + ui.dp(120);
            if (ui.button({bx, top.cy() - ui.dp(19), ui.dp(120), ui.dp(38)}, "LEAVE STAGE", fantasy())) { sh.r.requestLeaveDungeon(); sh.pop(); return; }
        }
        if (rows_.dungeons.empty()) return;

        Rect body{ui.dp(30), ui.dp(56), W - ui.dp(60), H - ui.dp(56) - ui.dp(8)};
        if (drawList(ui, sh, {body.x, body.y, ui.dp(230), body.h})) return;
        Rect right{body.x + ui.dp(242), body.y, body.w - ui.dp(242), body.h};
        ui.panel(right);
        // panel_card's padding (18, 10, 16, 10), or the frame's own where that is more
        Rect c = ui.content(right);
        float l = std::max(c.x - right.x, ui.dp(18)), t = std::max(c.y - right.y, ui.dp(10));
        float rr = std::max(right.right() - c.right(), ui.dp(16)), b = std::max(right.bottom() - c.bottom(), ui.dp(10));
        Rect in{right.x + l, right.y + t, right.w - l - rr, right.h - t - b};
        if (riftMode_ && rows_.hasRift) drawRift(ui, sh, in);
        else drawDungeon(ui, sh, in);
    }

private:
    void refresh(Shell& sh) {
        nextRefresh_ = sh.time + 0.5;
        rows_ = readRows(sh);
        inside_ = sh.r.inDungeon();
        if (rows_.dungeons.empty()) return;
        picked_ = std::clamp(picked_, 0, (int) rows_.dungeons.size() - 1);
    }

    // Down the left: the rift runs' card, then each dungeon's.
    bool drawList(Ui& ui, Shell& sh, Rect r) {
        float cardH = ui.dp(84), gap = ui.dp(8);
        int n = (int) rows_.dungeons.size() + (rows_.hasRift ? 1 : 0);
        float off = ui.beginScroll("dungeon_list", r, n * (cardH + gap));
        float y = r.y - off;
        int click = -2;
        if (rows_.hasRift) {
            const Rift& rf = rows_.rift;
            Rect c{r.x, y, r.w - ui.dp(6), cardH};
            float a = rf.open ? 1.0f : 0.55f;
            ui.panel(c, riftMode_ ? "ui_box_lit" : "ui_box", col::white.alpha(a));
            if (!riftMode_ && ui.hovered(c)) ui.c.fill(c.inset(ui.dp(3)), Color{227, 184, 92, 16});
            float ty = c.y + ui.dp(8), tx = c.x + ui.dp(12);
            ui.textShadow("Rift Runs", tx, ty, 14, col::goldLight.alpha(a)); ty += ui.lineH(14);
            ui.text("Endless \xC2\xB7 tears under the ground", tx, ty, 10, col::text.alpha(a)); ty += ui.lineH(10);
            ui.text(rf.open ? "Level " + std::to_string(rf.level) + " open   \xC2\xB7   salvage " + std::to_string(rf.salvage) : std::string("Shut for now"),
                    tx, ty + ui.dp(2), 11, col::goldLight.alpha(a));
            if (ui.clicked(c)) click = -1;
            y += cardH + gap;
        }
        for (size_t i = 0; i < rows_.dungeons.size(); i++) {
            const Dungeon& d = rows_.dungeons[i];
            Rect c{r.x, y, r.w - ui.dp(6), cardH};
            float a = d.open ? 1.0f : 0.55f;
            bool on = !riftMode_ && (int) i == picked_;
            ui.panel(c, on ? "ui_box_lit" : "ui_box", col::white.alpha(a));
            if (!on && ui.hovered(c)) ui.c.fill(c.inset(ui.dp(3)), Color{227, 184, 92, 16});
            float ty = c.y + ui.dp(8), tx = c.x + ui.dp(12);
            ui.textShadow(d.name, tx, ty, 14, col::goldLight.alpha(a)); ty += ui.lineH(14);
            ui.text(d.where, tx, ty, 10, col::text.alpha(a)); ty += ui.lineH(10);
            if (d.open) {
                int total = 0;
                for (auto& s : d.stars) for (char ch : s) if (ch >= '0' && ch <= '9') total += ch - '0';
                std::string line = std::to_string(total) + " / 60   \xC2\xB7   Normal " + std::to_string(d.best[0]) + "/10" +
                                   (d.best[0] >= 10 ? "   \xC2\xB7   Hard " + std::to_string(d.best[1]) + "/10" : "");
                ui.c.imageFit(ui.tex("ui_star"), {tx, ty + ui.dp(2), ui.dp(13), ui.dp(13)});
                ui.text(line, tx + ui.dp(17), ty + ui.dp(2), 11, col::goldLight);
            } else ui.text("Opens at level " + std::to_string(d.unlock), tx, ty + ui.dp(2), 11, col::goldLight.alpha(a));
            if (ui.clicked(c)) click = (int) i;
            y += cardH + gap;
        }
        ui.endScroll();
        if (click == -1) { riftMode_ = true; riftLevel_ = INT_MAX; riftNote_.clear(); refresh(sh); return true; }   // the highest open
        if (click >= 0) {
            riftMode_ = false; picked_ = click; tier_ = 0;
            stage_ = std::min(10, rows_.dungeons[click].best[0] + 1);
            return true;
        }
        return false;
    }

    void drawDungeon(Ui& ui, Shell& sh, Rect in) {
        const Dungeon& d = rows_.dungeons[picked_];
        if (tier_ == 1 && d.best[0] < 10) tier_ = 0;
        stage_ = std::clamp(stage_, 1, std::min(10, d.best[tier_] + 1));
        float y = in.y;
        ui.textShadow(d.name, in.x, y, 18, col::gold);
        y += ui.lineH(18) + ui.dp(2);
        y += ui.textBox(d.about, {in.x, y, in.w, 0}, 12, col::text);
        y += ui.dp(6);
        float x = in.x, ty = y + ui.dp(3);
        if (stripTab(ui, x, ty, "NORMAL", tier_ == 0, true)) { tier_ = 0; stage_ = std::min(10, d.best[0] + 1); }
        if (stripTab(ui, x, ty, "HARD", tier_ == 1, d.best[0] >= 10)) { tier_ = 1; stage_ = std::min(10, d.best[1] + 1); }
        x += ui.dp(18);
        if (stripTab(ui, x, ty, "SOLO", !band_, true)) band_ = false;
        if (stripTab(ui, x, ty, "BAND OF 4", band_, true)) band_ = true;
        y += ui.dp(36) + ui.dp(4);

        // The hall (docs/DUNGEON_HALLS.md): a room per pull, at most four, then a boss in the arena.
        int pulls = std::min(4, 2 + (stage_ - 1) / 3);
        int level = d.lo + (d.hi - d.lo) * (stage_ - 1) / 9 + (tier_ == 1 ? 6 : 0);
        int par = 35 * pulls + 45;
        std::string boss = stage_ == 10 ? "the dungeon's boss" : stage_ >= 5 ? "a captain" : "an elite";
        auto top = topScores(sh, d.index, tier_, stage_);
        std::string board = top.empty() ? "Best scores: none yet. Score = speed against par, less the damage you take." : "Best scores:  " + bestLine(top);
        std::string info = !d.open ? "Opens at level " + std::to_string(d.unlock)
                                   : "Stage " + std::to_string(stage_) + " \xC2\xB7 " + std::to_string(pulls) + " rooms, then " + boss + " \xC2\xB7 enemies level " +
                                         std::to_string(level) + " \xC2\xB7 par " + mmss(par) +
                                         (band_ ? "\nBand: a bigger warband and half again the gold. Bandmates join when companions arrive; for now you hold all four places." : "");
        // The foot: the info, START; above it the board line.
        float footH = std::max(ui.dp(40), ui.font.wrap(info, ui.dp(12), in.w - ui.dp(130)).size() * ui.lineH(12));
        float boardH = ui.font.wrap(board, ui.dp(11), in.w).size() * ui.lineH(11);
        Rect ladder{in.x, y, in.w, in.bottom() - footH - boardH - ui.dp(6) - y};
        for (int row = 0; row < 2; row++)
            for (int k = 1; k <= 5; k++) {
                int n = row * 5 + k;
                const std::string& st = d.stars[tier_];
                int stars = n - 1 < (int) st.size() && isdigit((unsigned char) st[n - 1]) ? st[n - 1] - '0' : 0;
                bool open = d.open && n <= d.best[tier_] + 1;
                Rect cell{ladder.x + (k - 1) * ladder.w / 5, ladder.y + row * ladder.h / 2, ladder.w / 5, ladder.h / 2};
                medal(ui, cell, n, stars, open, n == stage_, n % 5 == 0, tier_ == 1);
                if (open && ui.clicked(cell)) stage_ = n;
            }
        float by = in.bottom() - footH - boardH - ui.dp(2);
        ui.textBox(board, {in.x, by, in.w, 0}, 11, col::text);
        Rect start{in.right() - ui.dp(120), in.bottom() - footH * 0.5f - ui.dp(20), ui.dp(120), ui.dp(40)};
        ui.textBox(info, {in.x, in.bottom() - footH + (footH - ui.font.wrap(info, ui.dp(12), in.w - ui.dp(130)).size() * ui.lineH(12)) * 0.5f, in.w - ui.dp(130), 0}, 12, col::goldLight);
        if (ui.button(start, "START", fantasy(13), d.open)) {
            sh.r.requestDungeonStage(d.index, stage_, tier_, band_);
            sh.closeAll();
        }
    }

    // A stage on the ladder: a disc with its number and three stars under it; captain and boss stages get a
    // crown. Dim and locked until reached.
    void medal(Ui& ui, Rect cell, int n, int stars, bool open, bool chosen, bool big, bool hard) {
        float cx = cell.cx();
        float r = std::min(cell.w / 2, cell.h * 0.32f) - ui.dp(4);
        float cy = cell.y + r + ui.dp(6) + r * 0.5f;
        float rr = r * 1.18f;
        Color ring = !open ? Color{255, 255, 255, 150} : hard ? Color{255, 170, 150, 255} : col::white;
        if (open && !chosen && ui.hovered(cell)) ring = hard ? Color{255, 190, 170, 255} : Color{255, 248, 230, 255};
        ui.c.imageFit(ui.tex(chosen ? "ui_badge_lit" : "ui_socket_ring"), Rect::centered(cx, cy, rr * 2, rr * 2), ring);
        if (open) {
            float size = r * 0.95f / ui.s;
            std::string s = std::to_string(n);
            ui.textShadow(s, cx, cy - ui.lineH(size) * 0.42f, size, Color{246, 206, 120, 255}, Align::CENTER);
        } else ui.c.imageFit(ui.tex("act_locked"), Rect::centered(cx, cy, r * 1.25f, r * 1.25f));
        if (big) ui.c.imageFit(ui.tex("ui_crown"), Rect::centered(cx, cy - r - r * 0.22f, r * 1.05f, r * 1.05f), open ? col::white : Color{140, 134, 124, 170});
        float sr = std::min(ui.dp(7.5f), cell.w / 9);
        for (int i = 0; i < 3; i++)
            ui.c.imageFit(ui.tex(i < stars ? "ui_star" : "ui_star_empty"), Rect::centered(cx + (i - 1) * sr * 2.3f, cy + r + sr + ui.dp(3), sr * 2.3f, sr * 2.3f));
    }

    // The rift panel: pick a level up to the highest open, see its currents and its lord, fuse salvage.
    void drawRift(Ui& ui, Shell& sh, Rect in) {
        const Rift& r = rows_.rift;
        riftLevel_ = std::clamp(riftLevel_, 1, std::max(1, r.level));
        const RiftLevel* lv = nullptr;
        for (auto& l : rows_.levels) if (l.level == riftLevel_) lv = &l;
        float y = in.y;
        ui.textShadow("Rift Runs", in.x, y, 18, col::gold);
        y += ui.lineH(18) + ui.dp(2);
        y += ui.textBox("Its rooms, then its Tear-Lord, against the clock. Close it in time to open the next level (two under half the time).", {in.x, y, in.w, 0}, 12, col::text);
        y += ui.dp(6);
        float x = in.x, ty = y + ui.dp(3);
        if (signTab(ui, x, ty, false, r.open && riftLevel_ > 1)) { riftLevel_--; riftNote_.clear(); }
        stripTab(ui, x, ty, "LEVEL " + std::to_string(riftLevel_), true, r.open);
        if (signTab(ui, x, ty, true, r.open && riftLevel_ < r.level)) { riftLevel_++; riftNote_.clear(); }
        if (stripTab(ui, x, ty, "HIGHEST " + std::to_string(r.level), false, r.open && riftLevel_ < r.level)) { riftLevel_ = r.level; riftNote_.clear(); }
        y += ui.dp(36) + ui.dp(4);

        auto top = topScores(sh, 99, 0, riftLevel_);
        std::string info = !riftNote_.empty() ? riftNote_ : (!r.open || !lv) ? "" :
                           "Rift " + std::to_string(riftLevel_) + " \xC2\xB7 enemies level " + std::to_string(lv->enemy) + " \xC2\xB7 " + mmss(r.limit) + " to push";
        float infoH = ui.font.wrap(info, ui.dp(12), in.w - ui.dp(130)).size() * ui.lineH(12);
        float footH = std::max(ui.dp(40), infoH);
        float salvH = r.open ? std::max(ui.dp(32), 2 * ui.lineH(11)) + ui.dp(4) : 0;
        std::string board = top.empty() ? "Best on this level: none yet." : "Best on this level:  " + bestLine(top);
        float boardH = r.open ? 0 : ui.font.wrap(board, ui.dp(11), in.w).size() * ui.lineH(11) + ui.dp(2);
        Rect mid{in.x, y, in.w, in.bottom() - footH - salvH - boardH - ui.dp(4) - y};

        // The currents (new after every run) and the lord at the end.
        if (!r.open) ui.textBox(r.why, mid, 13, col::goldLight);
        else if (lv) {
            float h = ui.lineH(12) + ui.dp(4) + ui.lineH(12) * 1.3f;
            for (auto& t : lv->texts) h += ui.font.wrap("\xE2\x80\xA2  " + t, ui.dp(12), mid.w - ui.dp(8)).size() * ui.lineH(12) + ui.dp(1);
            float off = ui.beginScroll("rift_currents", mid, h);
            float cy = mid.y - off;
            ui.textShadow("CURRENTS  \xC2\xB7  NEW AFTER EVERY RUN", mid.x, cy, 12, col::gold);
            cy += ui.lineH(12);
            for (auto& t : lv->texts) cy += ui.textBox("\xE2\x80\xA2  " + t, {mid.x, cy + ui.dp(1), mid.w - ui.dp(8), 0}, 12, col::text) + ui.dp(1);
            ui.textBox("At the end: the " + lv->lord + ", in " + lv->hall + ".", {mid.x, cy + ui.dp(4), mid.w - ui.dp(8), 0}, 12, col::goldLight);
            ui.endScroll();
        }
        float sy = mid.bottom() + ui.dp(2);
        if (r.open) {   // salvage, and fusing it into mana stones: its own line under the currents
            std::string here = top.empty() ? "none yet" : commas(top[0].score) + " (" + mmss(top[0].secs) + ")";
            ui.text("Salvage " + std::to_string(r.salvage), in.x, sy + salvH * 0.5f - ui.lineH(11) - ui.dp(2), 11, col::text);
            ui.text("Best here: " + here, in.x, sy + salvH * 0.5f - ui.dp(2), 11, col::text);
            std::string l2 = "FUSE " + std::to_string(r.fuseR) + ": RARE", l1 = "FUSE " + std::to_string(r.fuseU) + ": UNCOMMON";
            float w2 = ui.textWidth(l2, 11) + ui.dp(40), w1 = ui.textWidth(l1, 11) + ui.dp(40);
            float fx = in.right() - w2 - ui.dp(6) - w1, fy = sy + salvH * 0.5f - ui.dp(17);
            if (stripTab(ui, fx, fy, l1, false, r.salvage >= r.fuseU)) { riftNote_ = sh.r.fuseRiftSalvage(1); refresh(sh); }
            if (stripTab(ui, fx, fy, l2, false, r.salvage >= r.fuseR)) { riftNote_ = sh.r.fuseRiftSalvage(2); refresh(sh); }
        } else ui.textBox(board, {in.x, sy, in.w, 0}, 11, col::text);
        ui.textBox(info, {in.x, in.bottom() - footH + (footH - infoH) * 0.5f, in.w - ui.dp(130), 0}, 12, col::goldLight);
        Rect start{in.right() - ui.dp(120), in.bottom() - footH * 0.5f - ui.dp(20), ui.dp(120), ui.dp(40)};
        if (ui.button(start, "START", fantasy(13), r.open)) {
            sh.r.requestRift(riftLevel_);
            sh.closeAll();
        }
    }

    Rows rows_;
    bool inside_ = false, riftMode_ = false, band_ = false;
    int picked_ = 0, stage_ = 1, tier_ = 0, riftLevel_ = 1;
    std::string riftNote_;
    double lastDraw_ = -10, nextRefresh_ = 0;
};

// ------------------------------------------------------------------ after a stage: the result card over the HUD

class StageResult : public Screen {
public:
    explicit StageResult(std::string line) : line_(std::move(line)) {}
    const char* name() const override { return "stage_result"; }
    bool pausesWorld() const override { return false; }
    bool showsHud() const override { return true; }

    void draw(Ui& ui, Shell& sh) override {
        if (!built_) { build(sh); built_ = true; shownAt_ = sh.time; }
        if (!ok_) { sh.pop(); return; }
        float W = (float) ui.width(), H = (float) ui.height();
        float t = (float) (sh.time - shownAt_);
        ui.dim(Color{0, 0, 0, 120});
        ui.overWidget = true;   // (the card takes the pointer: the world doesn't)

        float cw = ui.dp(480), padX = ui.dp(26);
        float tw = cw - padX * 2;
        float lineH = ui.font.wrap(text_, ui.dp(13), tw).size() * ui.lineH(13);
        float payH = pay_.empty() ? 0 : ui.font.wrap(pay_, ui.dp(14), tw).size() * ui.lineH(14);
        float h = ui.dp(14) + ui.lineH(22) + (showStars_ ? ui.dp(4) + ui.dp(58) : 0) + ui.dp(4) + lineH + (payH > 0 ? ui.dp(4) + payH : 0) + ui.dp(12) + ui.dp(44) + ui.dp(14) + ui.dp(20);
        float k = 0.85f + 0.15f * overshoot(t / 0.26f, 1.4f), a = std::clamp(t / 0.26f, 0.0f, 1.0f);
        Rect card = Rect::centered(W * 0.5f, H * 0.5f, cw * k, h * k);
        ui.panel(card, "ui_panel_frame", col::white.alpha(a));
        float x = card.cx(), y = card.y + ui.dp(24) * k;
        ui.textShadow(title_, x, y, 22 * k, col::gold.alpha(a), Align::CENTER);
        y += ui.lineH(22) * k + ui.dp(4);
        if (showStars_) {
            float s = ui.dp(58) * k, gap = ui.dp(10) * k;
            for (int i = 0; i < 3; i++) {
                float st = overshoot((t - 0.25f - 0.26f * i) / 0.32f, 3.0f);
                if (t < 0.25f + 0.26f * i) continue;
                float sz = s * std::max(0.0f, st);
                ui.c.imageFit(ui.tex(i < stars_ ? "ui_star" : "ui_star_empty"), Rect::centered(x + (i - 1) * (s + gap), y + s * 0.5f, sz, sz));
            }
            y += s + ui.dp(4);
        }
        y += ui.textBox(text_, {card.x + padX * k, y, tw * k, 0}, 13 * k, col::text.alpha(a), Align::CENTER);
        if (!pay_.empty()) { y += ui.dp(4); y += ui.textBox(pay_, {card.x + padX * k, y, tw * k, 0}, 14 * k, col::goldLight.alpha(a), Align::CENTER); }
        y += ui.dp(12);
        float total = 0;
        for (auto& b : buttons_) total += ui.dp(b.w);
        total += ui.dp(10) * (buttons_.size() - 1);
        float bx = x - total * 0.5f;
        for (auto& b : buttons_) {
            Rect r{bx, y, ui.dp(b.w), ui.dp(42)};
            if (a >= 1 && ui.button(r, b.label, fantasy(12))) { b.run(sh); return; }
            if (a < 1) ui.button(r, b.label, fantasy(12));
            bx += r.w + ui.dp(10);
        }
        fx_.draw(ui, sh.dt);
        if (!burstDone_ && t > 0.05f) {
            burstDone_ = true;
            if (burst_ > 0) fx_.burst(W * 0.5f, H * 0.5f - ui.dp(60), burst_, ui.s);
        }
    }
    bool onBack(Shell&) override { return true; }

private:
    struct Btn { std::string label; float w; std::function<void(Shell&)> run; };

    // Who did it, and with what (the death screen's words, shorter: this card has the fight's own).
    static std::string felled(Shell& sh) {
        using B = Simulation::PlayerBlow;
        const B& b = sh.r.lastBlow();
        if (b.by.empty()) return "";
        const char* with = b.kind == B::SLAM ? "a slam" : b.kind == B::KICK ? "a kick" : b.kind == B::ARROW ? "an arrow" : b.kind == B::HEAVY ? "a heavy blow" : "a blow";
        return "\nFelled by " + b.by + (b.level > 0 ? ", level " + std::to_string(b.level) : "") + ": " + with + " for " + std::to_string(std::max(1, (int) std::lround(b.damage))) + ".";
    }

    void build(Shell& sh) {
        auto f = split(line_, '|');
        Rows rows = readRows(sh);
        auto nameOf = [&](int d) { for (auto& x : rows.dungeons) if (x.index == d) return x.name; return std::string(); };
        static const char* kStone[] = {"Common", "Uncommon", "Rare", "Legendary"};
        auto stoneName = [](int r) { return r >= 0 && r < 4 ? kStone[r] : ""; };
        auto startStage = [](int d, int n, int t, bool band) { return [=](Shell& s) { s.r.requestDungeonStage(d, n, t, band); s.closeAll(); }; };
        auto startRift = [](int lv) { return [=](Shell& s) { s.r.requestRift(lv); s.closeAll(); }; };
        auto leave = [](Shell& s) { s.r.requestLeaveDungeon(); s.pop(); };
        auto back = [](Shell& s) { s.pop(); };
        long long now = (long long) ::time(nullptr) * 1000;
        ok_ = true;
        const std::string& kind = f[0];
        if (kind == "won" && f.size() >= 12) {
            int d = toInt(f[1]), n = toInt(f[2]), t = toInt(f[3]);
            stars_ = toInt(f[4]);
            bool first = f[5] == "1"; int stoneRank = toInt(f[8]), stones = toInt(f[9]), secs = toInt(f[10]);
            bool nextOpen = f[11] == "1", bandRun = at(f, 12) == "1";
            int score = toInt(at(f, 13), INT_MIN), dmg = toInt(at(f, 14)), maxHp = std::max(1, toInt(at(f, 15), 1));
            int rank = score != INT_MIN ? recordScore(sh, d, t, n, {score, secs, dmg, maxHp, now}) : 0;
            title_ = n == 10 ? "BOSS DEFEATED" : "STAGE " + std::to_string(n) + " CLEARED";
            text_ = nameOf(d) + (t == 1 ? " (Hard)" : "") + MID + mmss(secs) + (first ? std::string(MID) + "first clear" : "") +
                    "\nStars: cleared \xC2\xB7 never below half health \xC2\xB7 beat par";
            pay_ = "+" + f[6] + " gold   +" + f[7] + " XP" + (stones > 0 && *stoneName(stoneRank) ? "   +" + std::to_string(stones) + " " + stoneName(stoneRank) + " mana stone" : "");
            if (score != INT_MIN)
                pay_ += "\nSCORE " + commas(score) + (rank == 1 ? std::string(MID) + "NEW BEST" : rank > 0 ? std::string(MID) + "#" + std::to_string(rank) + " on this machine" : "") +
                        "\nDamage taken " + std::to_string(dmg) + " (" + std::to_string(dmg * 100 / maxHp) + "% of your health)";
            int nextStage = n < 10 ? n + 1 : 1, nextTier = n < 10 ? t : 1;
            if (nextOpen) buttons_.push_back({n < 10 ? "STAGE " + std::to_string(n + 1) : "HARD 1", 120, startStage(d, nextStage, nextTier, bandRun)});
            buttons_.push_back({"AGAIN", 100, startStage(d, n, t, bandRun)});
            buttons_.push_back({"LEAVE", 100, leave});
            burst_ = 0.8f + 0.4f * stars_;
        } else if (kind == "rwon" && f.size() >= 14) {   // a rift closed (Simulation::finishRift has the format)
            int lv = toInt(f[1]); bool timed = f[2] == "1"; int secs = toInt(f[3]), limit = toInt(f[4]);
            int salvage = toInt(f[7]), stoneRank = toInt(f[8]), stones = toInt(f[9]), open = toInt(f[10]), score = toInt(f[11]), dmg = toInt(f[12]);
            int maxHp = std::max(1, toInt(f[13], 1));
            std::string currents = at(f, 14), lord = f.size() > 15 ? f[15] : "Tear-Lord";
            int opens = toInt(at(f, 16));
            int rank = recordScore(sh, 99, 0, lv, {score, secs, dmg, maxHp, now});
            stars_ = !timed ? 1 : secs * 2 <= limit ? 3 : 2;
            title_ = timed ? "RIFT " + std::to_string(lv) + " CLOSED" : "RIFT " + std::to_string(lv) + " CLOSED, TOO LATE";
            text_ = "The " + lord + " is dead" + MID + mmss(secs) + " of " + mmss(limit) + (currents.empty() ? "" : "\n" + currents) + "\n" +
                    (!timed ? "Out of time: half pay, nothing opened"
                            : opens >= 2 ? "Under half the time: two levels on (level " + std::to_string(open) + " open)" : "In time: level " + std::to_string(open) + " open");
            pay_ = "+" + f[5] + " gold   +" + f[6] + " XP   +" + std::to_string(salvage) + " salvage" +
                   (stones > 0 && *stoneName(stoneRank) ? "   +" + std::to_string(stones) + " " + stoneName(stoneRank) + " mana stone" : "") +
                   "\nSCORE " + commas(score) + (rank == 1 ? std::string(MID) + "NEW BEST" : rank > 0 ? std::string(MID) + "#" + std::to_string(rank) + " on this machine" : "") +
                   "\nDamage taken " + std::to_string(dmg) + " (" + std::to_string(dmg * 100 / maxHp) + "% of your health)";
            if (timed && open > lv) buttons_.push_back({"RIFT " + std::to_string(open), 110, startRift(open)});
            buttons_.push_back({"NEW TEAR", 110, startRift(lv)});
            buttons_.push_back({"LEAVE", 100, leave});
            burst_ = 0.8f + 0.4f * stars_;
        } else if (kind == "rlost" && f.size() >= 4) {
            int lv = toInt(f[1]);
            showStars_ = false;
            title_ = "FALLEN IN RIFT " + std::to_string(lv);
            text_ = "Room " + f[2] + " of " + f[3] + "\nYou came round outside. The tear closed behind you; a new one waits." + felled(sh);
            buttons_.push_back({"NEW TEAR", 120, startRift(lv)});
            buttons_.push_back({"BACK", 100, back});
        } else if (kind == "lost" && f.size() >= 6) {
            int d = toInt(f[1]), n = toInt(f[2]), t = toInt(f[3]);
            showStars_ = false;
            title_ = "FALLEN ON STAGE " + std::to_string(n);
            text_ = nameOf(d) + (t == 1 ? " (Hard)" : "") + MID + "pull " + f[4] + " of " + f[5] + "\nYou came round outside. Nothing is lost but the stage." + felled(sh);
            buttons_.push_back({"TRY AGAIN", 120, startStage(d, n, t, false)});
            buttons_.push_back({"BACK", 100, back});
        } else if (kind == "terr") {   // a territory battle (TerritorySystem.h): "terr|won|TITLE|line"
            bool won = at(f, 1) == "1";
            showStars_ = false;
            title_ = f.size() > 2 ? f[2] : "BATTLE OVER";
            text_ = at(f, 3);
            buttons_.push_back({won ? "LEAVE" : "BACK", 100, won ? std::function<void(Shell&)>(leave) : std::function<void(Shell&)>(back)});
            if (won) burst_ = 1.6f;
        } else if (kind == "trial") {
            bool earned = at(f, 1) == "1";
            showStars_ = false;
            title_ = earned ? "RANK EARNED" : "TRIAL OVER";
            text_ = at(f, 2);
            buttons_.push_back({"LEAVE", 100, leave});
            if (earned) burst_ = 2.0f;
        } else ok_ = false;
    }

    std::string line_, title_, text_, pay_;
    std::vector<Btn> buttons_;
    int stars_ = 0;
    bool showStars_ = true, built_ = false, ok_ = false, burstDone_ = false;
    float burst_ = 0;
    double shownAt_ = 0;
    Burst fx_;
};

}  // namespace

std::unique_ptr<Screen> makeDungeons(bool rift) { return std::make_unique<Dungeons>(rift); }
std::unique_ptr<Screen> makeStageResult(const std::string& line) {
    if (line.empty()) return nullptr;
    return std::make_unique<StageResult>(line);
}

}  // namespace ui
