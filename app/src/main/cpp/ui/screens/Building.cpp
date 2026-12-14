// A building of the player's settlement (BuildingScreen.kt; docs/SETTLEMENT.md), opened by walking up to its
// plot (E) or tapping it in the town view. The building's picture behind everything (ui/buildings/<key>.jpg);
// a row of boxes for what the next level costs, lit when the player has enough; down the left the town's people
// and builders; in the middle what the building does now and at the next level, with a bar while a level goes
// up; below, BUILD / UPGRADE / CANCEL and what a finished building is for (the smithy, the market, the healer,
// selling food); at the Hall, - 1 / + 1 for each job. A level finished while open goes off in a burst of light.
//
// And the Collar Room (CollarRoomScreen.kt), a room of the Hall: a timber wall of pegs, the collar of each enemy
// who took yours on its peg with their name on a brass plate.
//
// Native side: Renderer::getBuildingCard, getSettlementRows (its first row, the build, is skipped here),
// settlementAction, getCollarRoom.
#include "../Screens.h"

#include "Renderer.h"
#include "TownSystem.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <random>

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
// A whole number, or false (Kotlin's toIntOrNull).
bool num(const std::string& s, long long& v) {
    if (s.empty()) return false;
    char* end = nullptr;
    v = strtoll(s.c_str(), &end, 10);
    return end && *end == 0;
}
int toInt(const std::string& s, int def = 0) { long long v; return num(s, v) ? (int) v : def; }
std::string upper(std::string s) { for (auto& c : s) c = (char) toupper((unsigned char) c); return s; }
std::string at(const std::vector<std::string>& f, size_t i) { return i < f.size() ? f[i] : std::string(); }
std::string replaceAll(std::string s, const std::string& a, const std::string& b) {
    for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size()) s.replace(p, a.size(), b);
    return s;
}
// Cut to fit a width, with "..." (one line, like maxLines = 1 + ellipsize).
std::string fit(Ui& ui, const std::string& s, float sizeDp, float w) {
    if (ui.textWidth(s, sizeDp) <= w) return s;
    std::string t = s;
    while (!t.empty() && ui.textWidth(t + "...", sizeDp) > w) {
        t.pop_back();
        while (!t.empty() && ((unsigned char) t.back() & 0xC0) == 0x80) t.pop_back();
    }
    return t + "...";
}
float wrapH(Ui& ui, const std::string& s, float sizeDp, float w) {
    if (s.empty()) return 0;
    return ui.font.wrap(s, ui.dp(sizeDp), w).size() * ui.lineH(sizeDp);
}

// A picture filling r, cropped to keep its shape (ImageView CENTER_CROP).
void imageCrop(Ui& ui, const Texture& t, Rect r, Color c = col::white) {
    if (!t.ok()) return;
    float k = std::max(r.w / t.w, r.h / t.h);
    float uw = r.w / (t.w * k), vh = r.h / (t.h * k);
    ui.c.quad(t, r, 0.5f - uw * 0.5f, 0.5f - vh * 0.5f, 0.5f + uw * 0.5f, 0.5f + vh * 0.5f, c);
}

// A burst of light off the work and a shower of sparks (ForgeBits.kt's BurstView), over the screen.
struct Burst {
    struct Spark { float x, y, vx, vy, life, max; bool gold; };
    std::vector<Spark> sparks;
    float flash = 0;
    std::minstd_rand rng{12345};
    float rnd(float a, float b) { return a + (b - a) * (float) (rng() % 10000) / 10000.0f; }
    void burst(float x, float y, float strength, float dp) {
        flash = 1;
        int n = (int) (150 * strength);
        for (int i = 0; i < n; i++) {
            float a = rnd(0, 6.2832f), sp = rnd(60, 420) * dp * (0.7f + 0.3f * strength);
            float life = rnd(0.5f, 1.3f);
            sparks.push_back({x, y, cosf(a) * sp, sinf(a) * sp - rnd(40, 160) * dp, life, life, rng() % 3 != 0});
        }
    }
    void draw(Ui& ui, float dt) {
        if (flash > 0) {
            ui.c.fill({0, 0, (float) ui.width(), (float) ui.height()}, Color{255, 210, 120, (uint8_t) (60 * flash)});
            flash = std::max(0.0f, flash - dt * 1.6f);
        }
        for (auto& s : sparks) {
            s.life -= dt;
            s.vy += 520 * ui.s * dt;
            s.vx *= (1 - dt * 1.2f);
            s.x += s.vx * dt; s.y += s.vy * dt;
            float k = std::clamp(s.life / s.max, 0.0f, 1.0f);
            float sz = ui.dp(1.2f + 2.0f * k);
            Color c = s.gold ? Color{255, 214, 120, (uint8_t) (255 * k)} : Color{255, 150, 70, (uint8_t) (230 * k)};
            ui.c.fill({s.x - s.vx * 0.012f - sz * 0.5f, s.y - s.vy * 0.012f - sz * 0.5f, sz, sz}, c.alpha(0.45f));   // its trail
            ui.c.fill({s.x - sz * 0.5f, s.y - sz * 0.5f, sz, sz}, c);
        }
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const Spark& s) { return s.life <= 0; }), sparks.end());
    }
};

// The page header (tab_active): a gold plate with a title, a line beside it and BACK on the right.
// True when BACK is clicked.
bool header(Ui& ui, Rect r, const std::string& title, const std::string& line, float titleDp = 16) {
    ui.panel(r, "ui_tab_gold");
    float x = r.x + ui.dp(20);
    float tw = ui.textShadow(title, x, r.cy() - ui.lineH(titleDp) * 0.45f, titleDp, col::gold);
    Rect back{r.right() - ui.dp(8) - ui.dp(92), r.cy() - ui.dp(19), ui.dp(92), ui.dp(38)};
    float lx = x + tw + ui.dp(16);
    if (!line.empty()) ui.text(fit(ui, line, 12, back.x - ui.dp(12) - lx), lx, r.cy() - ui.lineH(12) * 0.45f, 12, col::text);
    ButtonStyle st = goldButton(); st.textSize = 13;
    return ui.button(back, "BACK", st);
}

// ------------------------------------------------------------------ the Collar Room

class CollarRoom : public Screen {
public:
    const char* name() const override { return "collar_room"; }
    void draw(Ui& ui, Shell& sh) override {
        if (sh.time - lastDraw_ > 0.25) load(sh);   // on open, and back on top
        lastDraw_ = sh.time;
        float W = (float) ui.width(), H = (float) ui.height();
        ui.c.fill({0, 0, W, H}, col::black);
        Rect page{ui.dp(30), ui.dp(6), W - ui.dp(60), H - ui.dp(14)};
        std::string head = std::to_string(names_.size()) + (names_.size() == 1 ? " name" : " names") + " on the wall  \xC2\xB7  +" + pct_ + "% XP";
        if (header(ui, {page.x, page.y, page.w, ui.dp(46)}, "THE COLLAR ROOM", head)) { sh.pop(); return; }
        float footH = wrapH(ui, footer_, 12, page.w) + ui.dp(2);
        Rect wall{page.x, page.y + ui.dp(54), page.w, page.bottom() - footH - ui.dp(6) - (page.y + ui.dp(54))};
        ui.textBox(footer_, {page.x, page.bottom() - footH, page.w, footH}, 12, col::goldLight, Align::CENTER);

        // The wall: dark timber planks tiled about 260 dp a tile, a row of pegs, a collar and a plate on each one taken.
        float d = ui.s;
        int n = std::max(3, (int) (wall.w / (118 * d)));
        float cw = wall.w / n, cellH = 150 * d;
        int slots = std::max({(int) names_.size(), pegs_, 5});
        int rowsN = (slots + n - 1) / n;
        float contentH = std::max(rowsN * cellH + 20 * d, wall.h);
        float off = ui.beginScroll("collar_wall", wall, contentH);
        const Texture& planks = ui.tex("ui/kit/wall_timber.jpg");
        float tile = 260 * d;
        for (float ty = wall.y - std::fmod(off, tile); ty < wall.bottom(); ty += tile)
            for (float tx = wall.x; tx < wall.right(); tx += tile) {
                float w = std::min(tile, wall.right() - tx);
                ui.c.quad(planks, {tx, ty, w, tile}, 0, 0, w / tile, 1, col::white);
            }
        int shown = std::max(std::max((int) names_.size(), pegs_), 1);
        for (int k = 0; k < shown; k++) {
            float cx = wall.x + cw * (k % n + 0.5f);
            float top = wall.y - off + 14 * d + (k / n) * cellH;
            bool onPeg = k < pegs_;
            if (k >= (int) names_.size()) {
                // A bare peg (a nail past the pegs holds nothing, so isn't drawn).
                if (onPeg) ui.c.imageFit(ui.tex("collar_peg"), Rect::centered(cx, top + 12 * d, 26 * d, 26 * d));
                if (onPeg && k == (int) names_.size()) {
                    ui.text("an empty peg", cx + d, top + 62 * d - ui.lineH(11) * 0.7f + d, 11, Color{0, 0, 0, 160}, Align::CENTER);
                    ui.text("an empty peg", cx, top + 62 * d - ui.lineH(11) * 0.7f, 11, Color{200, 180, 140, 120}, Align::CENTER);
                }
                continue;
            }
            const std::string& nm = names_[k];
            Color fade = onPeg ? col::white : Color{255, 255, 255, 110};
            if (!onPeg) ui.c.imageFit(ui.tex("ui_stud_steel"), Rect::centered(cx, top + 6 * d, 7 * d, 7 * d));
            ui.c.imageFit(ui.tex("collar_on_peg"), Rect::centered(cx, top + 36 * d, 76 * d, 76 * d), fade);
            Rect plate{cx - cw * 0.44f, top + 82 * d, cw * 0.88f, 28 * d};
            ui.panel(plate, "ui_brass_plate", fade);
            float size = 12, room = cw * 0.88f - 22 * d;
            while (ui.textWidth(nm, size) > room && size > 7) size -= 0.5f;
            ui.text(nm, cx, plate.cy() - ui.lineH(size) * 0.45f, size, Color{48, 30, 10, (uint8_t) (onPeg ? 255 : 110)}, Align::CENTER);
        }
        ui.endScroll();
    }
private:
    void load(Shell& sh) {
        names_.clear();
        std::vector<std::string> s;
        for (auto& row : sh.r.getCollarRoom()) {
            auto f = split(row, '|');
            if (f[0] == "S") s = f;
            else if (f[0] == "N" && f.size() >= 2) names_.push_back(f[1]);
        }
        pegs_ = toInt(at(s, 2));
        pct_ = s.size() > 3 ? s[3] : "0";
        std::string hall = s.size() > 4 ? s[4] : "0", max = s.size() > 5 ? s[5] : "0";
        int n = (int) names_.size();
        if (n == 0) footer_ = "The pegs are bare. Collar the enemies who come for you, and their names go up here: +1% XP each.";
        else if (n > pegs_) footer_ = "Every peg is full: " + std::to_string(n - pegs_) + " more wait for room. Raise the Hall past level " + hall + " for more pegs.";
        else footer_ = "+1% XP for each name, up to " + max + "% while the Hall is level " + hall + ". Each Hall level adds 5 pegs.";
    }
    std::vector<std::string> names_;
    int pegs_ = 0;
    std::string pct_ = "0", footer_;
    double lastDraw_ = -10;
};

// ------------------------------------------------------------------ the building

using Row = std::vector<std::string>;

class Building : public Screen {
public:
    explicit Building(int plot) : plot_(plot) {}
    const char* name() const override { return "building"; }

    void draw(Ui& ui, Shell& sh) override {
        // Re-read on open, once a second (timers run, a finished level is noticed), and back on top.
        if (sh.time - lastDraw_ > 0.25 || sh.time >= nextRefresh_) refresh(sh);
        lastDraw_ = sh.time;
        float W = (float) ui.width(), H = (float) ui.height();
        ui.c.fill({0, 0, W, H}, col::black);
        if (!picture_.empty()) imageCrop(ui, ui.tex("ui/buildings/" + picture_ + ".jpg"), {0, 0, W, H});
        ui.c.fill({0, 0, W, H}, Color{0, 0, 0, 125});

        const Row* b = find("B");
        Rect page{ui.dp(30), ui.dp(6), W - ui.dp(60), H - ui.dp(14)};
        if (header(ui, {page.x, page.y, page.w, ui.dp(46)}, b ? at(*b, 2) : "", headerLine())) { sh.pop(); return; }
        if (!b) { fx_.draw(ui, sh.dt); return; }

        drawCosts(ui, {page.x, page.y + ui.dp(54), page.w, ui.dp(66)});
        float actY = page.bottom() - ui.dp(46);
        Rect across{page.x, page.y + ui.dp(128), page.w, actY - ui.dp(8) - (page.y + ui.dp(128))};
        drawTown(ui, {across.x, across.y, ui.dp(200), across.h});
        if (drawStage(ui, sh, {across.x + ui.dp(208), across.y, across.w - ui.dp(208), across.h})) return;
        drawActions(ui, sh, {page.x, actY, page.w, ui.dp(46)});
        fx_.draw(ui, sh.dt);
    }

private:
    const Row* find(const char* tag) const {
        for (auto& r : card_) if (!r.empty() && r[0] == tag) return &r;
        return nullptr;
    }

    void refresh(Shell& sh) {
        nextRefresh_ = sh.time + 1.0;
        card_.clear(); rows_.clear();
        for (auto& s : sh.r.getBuildingCard(plot_)) card_.push_back(split(s, '|'));
        for (auto& s : sh.r.getSettlementRows(plot_)) rows_.push_back(split(s, '|'));
        const Row* b = find("B");
        if (!b || b->size() < 7) return;
        founded_ = at(*b, 7) == "1";
        level_ = toInt((*b)[3]); max_ = toInt((*b)[4]);
        counted_ = (*b)[5] == "1";
        picture_ = (*b)[1];
        // A level went up while we were looking: light and sparks.
        if (lastLevel_ >= 0 && lastLevel_ < level_) {
            fx_.burst(sh.ui.width() * 0.5f, sh.ui.height() * 0.6f, 1.2f, sh.ui.s);
            note_ = counted_ ? "Another one stands." : "Level " + std::to_string(level_) + " is built!";
            popAt_ = sh.time;
        }
        lastLevel_ = level_;
    }

    std::string headerLine() const {
        const Row* b = find("B");
        if (!b || b->size() < 7) return "";
        if (!founded_) return "Nothing built yet";
        if (counted_) return std::to_string(level_) + " built, room for " + (*b)[6];
        if (level_ == 0) return "An empty plot";
        return "Level " + std::to_string(level_) + " of " + std::to_string(max_);
    }

    // What it costs: a box each, lit when there's enough. The crew is what the time is sized for, not a
    // price: fewer builders are slower, and only none stops it. Once the level is going up it's been paid for.
    void drawCosts(Ui& ui, Rect r) {
        std::vector<const Row*> costs;
        for (auto& c : card_) if (c[0] == "C" && c.size() >= 5) costs.push_back(&c);
        if (costs.empty()) return;
        const Row* t = find("T");
        bool underWay = t && at(*t, 1) == "1";
        float gap = ui.dp(6), w = (r.w - gap * (costs.size() - 1)) / costs.size();
        for (size_t i = 0; i < costs.size(); i++) {
            const Row& k = *costs[i];
            long long need = 0, have = 0;
            bool hasNeed = num(k[3], need), hasHave = num(k[4], have);
            bool crew = k[1] == "people";
            bool enough = underWay || (Town::gFreeBuilds && !crew) || !hasNeed || !hasHave || (crew ? have > 0 : have >= need);
            std::string sub;
            if (!hasHave) sub = k[4];
            else if (crew) sub = have >= need ? std::to_string(have) + " at work" : have > 0 ? std::to_string(have) + " at work: slower" : "none at work";
            else if (underWay) sub = "paid";
            else if (Town::gFreeBuilds) sub = "free: test run";
            else sub = "you have " + std::to_string(have);
            Rect box{r.x + i * (w + gap), r.y, w, r.h};
            ui.panel(box, enough ? "ui_box_lit" : "ui_box");
            Rect icon{box.x + ui.dp(9), box.cy() - ui.dp(19), ui.dp(38), ui.dp(38)};
            ui.c.imageFit(ui.tex(k[1]), icon);
            float x = icon.right() + ui.dp(6), tw = box.right() - ui.dp(8) - x;
            float y = box.cy() - (ui.lineH(9) + ui.lineH(14) + ui.lineH(10)) * 0.5f;
            ui.text(fit(ui, upper(k[2]), 9, tw), x, y, 9, col::gold);
            y += ui.lineH(9);
            ui.text(fit(ui, k[3], 14, tw), x, y, 14, enough ? col::goldLight : col::text);
            y += ui.lineH(14);
            ui.text(fit(ui, sub, 10, tw), x, y, 10, enough ? col::textDim : Color{230, 110, 90, 255});
        }
    }

    // Down the left: the town's people and its builders (SmithPanel's two blocks).
    void drawTown(Ui& ui, Rect r) {
        ui.panel(r, "ui_box");
        const Row* p = find("P");
        if (!p || p->size() < 9) return;
        const Row& f = *p;
        int people = toInt(f[1]), limit = toInt(f[2]);
        // The limit is the houses' room or what the farms feed, whichever is less: say which way it's heading.
        std::string drift = people > limit ? " Room or food for only " + std::to_string(limit) + ": " + std::to_string(people - limit) + " will leave. More farmers or houses keep them."
                          : people < limit ? " Room and food for " + std::to_string(limit) + ": more will come."
                                           : " The Hall puts them to work.";
        struct Block { const char* icon; std::string title, about; } blocks[2] = {
            {"people", "PEOPLE " + f[1] + " of " + f[2], "Farmers " + f[4] + ", miners " + f[5] + ", idle " + f[6] + ". Food " + f[7] + " of " + f[8] + "." + drift},
            {"technique", "BUILDERS " + f[3], "They raise every level. More than the crew it's sized for is faster, up to twice; none and it stops."}};
        Rect in = r.inset(ui.dp(10), ui.dp(8));
        float h = 0;
        for (auto& bl : blocks) h += ui.dp(30) + wrapH(ui, bl.about, 10, in.w) + ui.dp(8);
        float off = ui.beginScroll("bld_town", in, h);
        float y = in.y - off;
        for (auto& bl : blocks) {
            ui.c.imageFit(ui.tex(bl.icon), {in.x, y, ui.dp(28), ui.dp(28)});
            ui.text(fit(ui, bl.title, 12, in.w - ui.dp(34)), in.x + ui.dp(34), y + ui.dp(14) - ui.lineH(12) * 0.45f, 12, col::goldLight);
            y += ui.dp(30);
            y += ui.textBox(bl.about, {in.x, y, in.w, 0}, 10, col::text) + ui.dp(8);
        }
        ui.endScroll();
    }

    // The middle: what it does now and next, the bar while it goes up, the Hall's jobs, notes. True if the
    // screen closed or changed under it.
    bool drawStage(Ui& ui, Shell& sh, Rect r) {
        ui.panel(r, "ui_box");
        Rect in{r.x + ui.dp(16), r.y + ui.dp(9), r.w - ui.dp(32), r.h - ui.dp(18)};
        const Row* e = find("E");
        const Row* t = find("T");
        bool building = t && at(*t, 1) == "1";
        std::string title = !founded_ ? "Found your settlement"
                          : building ? (counted_ ? "Building another" : "Building level " + std::to_string(level_ + 1))
                          : level_ >= max_ ? (counted_ ? "All built" : "Fully built")
                          : counted_ ? "Build one more"
                          : level_ == 0 ? "Build it"
                          : "Level " + std::to_string(level_) + "  \xC2\xBB  " + std::to_string(level_ + 1);
        std::string now = e ? at(*e, 1) : "", next = e ? at(*e, 2) : "";
        if (!next.empty() && founded_) next = "Next: " + next;
        std::string why;
        if (const Row* a = find("A")) why = at(*a, 5);
        std::string noteLine = note_;
        if (!why.empty()) noteLine = noteLine.empty() ? why : noteLine + "  \xC2\xB7  " + why;

        // The rows of what the building is for (the first, the build itself, is the card's).
        steppers_.clear(); infos_.clear(); uses_.clear();
        if (founded_)
            for (size_t i = 1; i < rows_.size(); i++) {
                const Row& rw = rows_[i];
                if (rw.size() < 6) continue;
                long long a, g;
                if (!num(rw[0], a) || !num(rw[1], g)) continue;
                if (rw.size() >= 9) steppers_.push_back(&rw);
                else if (rw[4].empty()) infos_.push_back(&rw);
                else uses_.push_back(&rw);
            }

        // Measure, then draw in a scroll.
        float popK = popAt_ > 0 ? (float) std::clamp((sh.time - popAt_) / 0.6, 0.0, 1.0) : 1.0f;
        float titleDp = 18 * (1.0f + 0.4f * (1 - popK));
        float h = ui.lineH(18) + ui.dp(2) + wrapH(ui, now, 12, in.w) + (next.empty() ? 0 : ui.dp(2) + wrapH(ui, next, 12, in.w));
        if (building) h += ui.dp(6) + ui.dp(16) + ui.dp(2) + ui.lineH(12);
        h += ui.dp(4);
        for (auto* s : steppers_) h += stepperH(ui, *s, in.w) + ui.dp(4);
        for (auto* s : infos_) h += ui.dp(6) + ui.lineH(10) + wrapH(ui, (*s)[3], 11, in.w);
        h += wrapH(ui, noteLine, 12, in.w) + ui.dp(4);

        float off = ui.beginScroll("bld_stage", in, h);
        float y = in.y - off;
        ui.textShadow(title, in.x, y + (ui.lineH(18) - ui.lineH(titleDp)) * 0.5f, titleDp, col::goldLight);
        y += ui.lineH(18) + ui.dp(2);
        y += ui.textBox(now, {in.x, y, in.w, 0}, 12, col::text);
        if (!next.empty()) { y += ui.dp(2); y += ui.textBox(next, {in.x, y, in.w, 0}, 12, col::goldLight); }
        if (building) {
            y += ui.dp(6);
            long long left = 0; num(at(*t, 2), left);
            buildBar(ui, sh, {in.x, y, in.w, ui.dp(16)}, (float) atof(at(*t, 3).c_str()), left >= 0);
            y += ui.dp(16) + ui.dp(2);
            ui.text(at(*t, 5) + "  \xC2\xB7  " + (at(*t, 4).empty() ? std::string("0") : at(*t, 4)) + " builders at work", in.x, y, 12, col::text);
            y += ui.lineH(12);
        }
        y += ui.dp(4);
        bool acted = false;
        for (auto* s : steppers_) {
            float sh2 = stepperH(ui, *s, in.w);
            if (!acted && stepper(ui, sh, *s, {in.x, y, in.w - ui.dp(6), sh2})) acted = true;
            y += sh2 + ui.dp(4);
        }
        for (auto* s : infos_) {
            y += ui.dp(6);
            ui.text(upper((*s)[2]), in.x, y, 10, col::gold);
            y += ui.lineH(10);
            y += ui.textBox((*s)[3], {in.x, y, in.w, 0}, 11, col::text);
        }
        if (!noteLine.empty()) ui.textBox(noteLine, {in.x, y, in.w, 0}, 12, col::gold);
        ui.endScroll();
        if (acted) refresh(sh);   // (the row pointers are stale now: the caller draws no more this frame)
        return acted;
    }

    // The level going up: a bar that fills as the builders work, an ember at its head; grey and still when
    // there are no builders on it.
    void buildBar(Ui& ui, Shell& sh, Rect r, float done, bool working) {
        done = std::clamp(done, 0.0f, 1.0f);
        float frac = std::max(r.h, r.w * done) / r.w;
        ui.bar(r, frac, working ? Color{227, 160, 70, 255} : Color{110, 105, 100, 255});
        if (!working) return;
        float pulse = 0.5f + 0.5f * sinf((float) sh.time * 4.5f);
        float ex = r.x + r.w * frac - r.h * 0.5f, ey = r.cy(), er = r.h * 0.5f * (0.75f + 0.25f * pulse);
        ui.c.imageFit(ui.tex("ui_stud_gold"), Rect::centered(ex, ey, er * 3.2f, er * 3.2f), Color{255, 150, 60, (uint8_t) (90 + 60 * pulse)});
        ui.c.imageFit(ui.tex("ui_stud_gold"), Rect::centered(ex, ey, er * 2, er * 2), Color{255, 230, 170, 255});
        float k = (float) std::fmod(sh.time, 0.9) / 0.9f;   // a spark lifting off, every 0.9 s
        float sz = std::max(1.0f, ui.dp(2.4f) * (1 - k));
        ui.c.fill({ex + er * 0.6f * k - sz * 0.5f, ey - r.h * 0.9f * k - sz * 0.5f, sz, sz}, Color{255, 210, 120, (uint8_t) (220 * (1 - k))});
    }

    // "action|arg|title|body|+ 1|enabled|- 1|enabled|arg for - 1": the Hall's labour, - 1 / + 1.
    float stepperH(Ui& ui, const Row& rw, float w) {
        std::string body = replaceAll(rw[3], "\n", "  \xC2\xB7  ");
        return std::max(ui.dp(46), ui.dp(8) + ui.lineH(13) + wrapH(ui, body, 10, w - ui.dp(150)));
    }
    bool stepper(Ui& ui, Shell& sh, const Row& rw, Rect r) {
        ui.panel(r, "ui_box");
        int act = toInt(rw[0]), plus = toInt(rw[1]);
        std::string body = replaceAll(rw[3], "\n", "  \xC2\xB7  ");
        float tx = r.x + ui.dp(10), tw = r.w - ui.dp(150);
        float y = r.y + ui.dp(4);
        ui.text(rw[2], tx, y, 13, col::goldLight);
        ui.textBox(body, {tx, y + ui.lineH(13), tw, 0}, 10, col::textDim);
        Rect plusR{r.right() - ui.dp(8) - ui.dp(54), r.cy() - ui.dp(19), ui.dp(54), ui.dp(38)};
        Rect minusR{plusR.x - ui.dp(6) - ui.dp(54), plusR.y, ui.dp(54), ui.dp(38)};
        long long minus;
        bool acted = false;
        if (num(rw[8], minus) && signButton(ui, minusR, false, rw[7] == "1")) { sh.r.settlementAction(act, (int) minus); acted = true; }
        if (signButton(ui, plusR, true, rw[5] == "1")) { sh.r.settlementAction(act, plus); acted = true; }
        return acted;
    }
    // The gold plus or minus on a small box (UiKit.sign).
    bool signButton(Ui& ui, Rect r, bool plus, bool enabled) {
        bool held = enabled && ui.in.down && ui.hovered(r);
        ui.panel(r, held ? "ui_box_lit" : "ui_box", enabled ? (ui.hovered(r) ? Color{255, 245, 225, 255} : col::white) : Color{255, 255, 255, 90});
        ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy(), ui.dp(16), ui.dp(16)),
                      enabled ? col::white : Color{255, 255, 255, 90});
        return enabled && ui.clicked(r);
    }

    // The build button, then what the building is for (the smithy, the market, the healer, selling food).
    void drawActions(Ui& ui, Shell& sh, Rect r) {
        const Row* a = find("A");
        struct B { std::string label; bool ok; int act, arg; bool build; };
        std::vector<B> bs;
        if (a && a->size() >= 6) bs.push_back({(*a)[3], (*a)[4] == "1", toInt((*a)[1], -1), toInt((*a)[2]), true});
        for (auto* u : uses_) bs.push_back({(*u)[4] + "  \xC2\xB7  " + upper((*u)[2]), (*u)[5] == "1", toInt((*u)[0]), toInt((*u)[1]), false});
        if (bs.empty()) return;
        float gap = ui.dp(10), total = 0;
        for (auto& b : bs) total += ui.dp(b.build ? 240 : 210);
        total += gap * (bs.size() - 1);
        float k = std::min(1.0f, r.w / total);
        float x = r.cx() - total * k * 0.5f;
        for (auto& b : bs) {
            float w = ui.dp(b.build ? 240 : 210) * k;
            ButtonStyle st = b.build ? smallGold() : steelButton();
            st.textSize = b.build ? 14 : 12;
            if (ui.button({x, r.y, w, r.h}, b.label, st, b.ok)) {
                if (b.build) {
                    bool done = sh.r.settlementAction(b.act, b.arg);
                    if (done && b.act == 0) { sh.closeAll(); return; }   // founded: back out to watch the Hall go up
                    note_.clear();
                    refresh(sh);
                } else if (b.act == 6) {
                    use(sh, b.arg);
                } else {
                    bool done = sh.r.settlementAction(b.act, b.arg);
                    note_ = b.act == 3 ? (done ? "Food sold at the market." : "There's no food to sell.") : "";
                    refresh(sh);
                }
                return;
            }
            x += w + gap * k;
        }
    }

    // SettlementAction::TOWN_USE: a finished building's own screen (MainActivity.useTownBuilding).
    void use(Shell& sh, int building) {
        switch (building) {
            case 4: sh.push(makeSmithy()); break;                 // BuildingType::BLACKSMITH
            case 5: sh.push(makeCounter()); break;                // BuildingType::TRADER_HUT: the smithy's counter
            case 7:                                               // the healer
                sh.r.settlementAction(6, building);
                note_ = "The healer sees to you: health, mana and stamina are full.";
                refresh(sh);
                break;
            case 10: sh.push(std::make_unique<CollarRoom>()); break;   // BuildingType::COLLAR_WALL
            default: sh.r.settlementAction(6, building); refresh(sh); break;
        }
    }

    int plot_;
    std::vector<Row> card_, rows_;
    std::vector<const Row*> steppers_, infos_, uses_;
    std::string picture_, note_;
    bool founded_ = false, counted_ = false;
    int level_ = 0, max_ = 0, lastLevel_ = -1;
    double lastDraw_ = -10, nextRefresh_ = 0, popAt_ = 0;
    Burst fx_;
};

}  // namespace

std::unique_ptr<Screen> makeBuilding(int plot) { return std::make_unique<Building>(plot); }

}  // namespace ui
