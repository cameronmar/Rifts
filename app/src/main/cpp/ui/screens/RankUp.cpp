// Ranking a weapon up, at the anvil (RankUpScreen.kt; docs/SETTLEMENT.md, section 7).
//
// Three boxes sit over the anvil: the weapon, the mana stone and the metal. Clicking one opens the player's
// own weapons, stones or bars to choose from. With all three placed, the weapon's rank and its attempts
// show: one pip an attempt, filling as they're spent, the last one certain. Then STRIKE THE STEEL (the
// anvil; how well the blows land moves the chance) or AUTO RANK UP. A rank gained goes off in a burst of
// light and sparks. A failed attempt can be a critical fail: a red crack, and a rank or two lost (never
// below the safe ranks, 1, 4 and 7). It closes back to the forge.
//
// Engine (Renderer.h): getRankUpWeapons / getForgeStonesInfo / getRankUpBars fill the pickers, getRankUpInfo
// is the state, getRankUpSmith the smith, temperWeapon makes an attempt (accuracy -3: the anvil's row).
#include "ForgeBits.h"

#include <functional>

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

const char* const kStoneNames[4] = {"Common", "Uncommon", "Rare", "Legendary"};

struct Info {
    std::string name, damage, metal, why, icon;
    int rank = 0, maxRank = 0, fails = 0, attempts = 0, chance = 0, barsNeed = 0, barsHeld = 0, ironNeed = 0, ironHeld = 0;
    int goldNeed = 0, goldHeld = 0, stonesHeld = 0, metalIndex = 0, safe = 1, gap = 0;
    bool full = false;
    float crit = 0;   // percent of auto attempts that end in a critical fail
    static bool parse(const Row& f, Info& o) {
        if (f.size() < 20) return false;
        o.name = f[0]; o.damage = f[1]; o.metal = f[6]; o.full = f[17] == "1"; o.why = f[18];
        o.icon = at(f, 20, "sword");
        o.crit = toInt(at(f, 21)) / 10.0f;
        o.safe = toInt(at(f, 22), 1);
        o.gap = toInt(at(f, 23));
        return parseInt(f[4], o.rank) && parseInt(f[5], o.maxRank) && parseInt(f[7], o.fails) && parseInt(f[8], o.attempts) &&
               parseInt(f[9], o.chance) && parseInt(f[10], o.barsNeed) && parseInt(f[11], o.barsHeld) && parseInt(f[12], o.ironNeed) &&
               parseInt(f[13], o.ironHeld) && parseInt(f[14], o.goldNeed) && parseInt(f[15], o.goldHeld) && parseInt(f[16], o.stonesHeld) &&
               parseInt(f[19], o.metalIndex);
    }
};

class RankUp : public Screen {
public:
    const char* name() const override { return "rankup"; }

    bool onBack(Shell&) override {
        if (anvil_.active()) return false;          // mid-strike: the blows have to be finished
        if (picker_ != Pick::NONE) { picker_ = Pick::NONE; return false; }
        return true;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        now_ = sh.time;
        if (!started_) { started_ = true; refresh(sh); }
        if (anvil_.active()) {
            if (anvil_.frame(ui, sh.dt)) {
                float avg = 0;
                for (float b : anvil_.results()) avg += b;
                attempt(ui, sh, anvil_.results().empty() ? 0 : avg / anvil_.results().size());
            }
            return;
        }
        if (refreshAt_ > 0 && now_ >= refreshAt_) { refreshAt_ = 0; refresh(sh); }
        else if (refreshAt_ <= 0 && now_ - queriedAt_ > 0.5) refresh(sh);

        cover(ui, ui.tex("ui/forge/smithy.jpg"), Color{185, 185, 185, 255});   // the anvil, darkened
        bool savedBlock = ui.blocked_;
        if (picker_ != Pick::NONE) ui.blocked_ = true;
        std::function<void()> act;

        Rect page{30 * dp, 6 * dp, W - 60 * dp, H - 14 * dp};
        Rect top{page.x, page.y, page.w, 46 * dp};
        float tx = topBar(ui, top, "RANK UP");
        float bx = top.right() - 8 * dp - 92 * dp;
        textMid(ui, ellipsize(ui, topLine_, 12, bx - tx - 24 * dp), tx + 16 * dp, top.cy(), 12, col::text);
        if (ui.button({bx, top.cy() - 19 * dp, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { ui.blocked_ = savedBlock; sh.pop(); return; }

        // The three boxes.
        float bw = 196 * dp, bh = 84 * dp, gap = 12 * dp, by = top.bottom() + 8 * dp, x0 = W / 2 - (3 * bw + 2 * gap) / 2;
        for (int i = 0; i < 3; i++) {
            Rect r{x0 + i * (bw + gap), by, bw, bh};
            if (drawBox(ui, r, boxes_[i])) act = [this, &sh, i] { if (i == 0) pickWeapon(sh); else if (i == 1) openPicker(sh, Pick::STONE); else pickMaterial(sh); };
        }

        // Actions along the foot.
        Rect strikeR{W / 2 - (230 * dp + 12 * dp + 200 * dp) / 2, page.bottom() - 46 * dp, 230 * dp, 46 * dp};
        Rect autoR{strikeR.right() + 12 * dp, strikeR.y, 200 * dp, 46 * dp};
        bool go = go_ && refreshAt_ <= 0;
        if (ui.button(strikeR, "STRIKE THE STEEL", goldSmall(12), go)) act = [this, &ui, &sh] { startStrike(ui, sh); };
        if (ui.button(autoR, "AUTO RANK UP", steel(12), go)) act = [this, &ui, &sh] { attempt(ui, sh, -1); };

        // Down the left side: the smith's Smithing and Luck; in the middle, the rank and its attempts.
        float ay = by + bh + 8 * dp, ah = strikeR.y - 8 * dp - ay;
        smith_.draw(ui, {page.x, ay, 200 * dp, ah});
        Rect centre{page.x + 208 * dp, ay, page.w - 208 * dp - 88 * dp, ah};
        drawCentre(ui, centre);

        fx_.draw(ui, sh.dt);
        ui.blocked_ = savedBlock;
        if (picker_ != Pick::NONE) drawPicker(ui, sh);
        if (act) act();
    }

private:
    enum class Pick { NONE, WEAPON, STONE, MATERIAL };
    struct Box {
        const char* label; const char* plain; const char* fallback;
        std::string value, sub, icon;
        bool placed = false;
    };

    bool drawBox(Ui& ui, Rect r, const Box& b) {
        float dp = ui.s;
        box(ui, r, b.placed, true);
        std::string pic = !b.icon.empty() ? b.icon : b.fallback ? b.fallback : "";
        const Texture& t = icon(ui, pic);
        Rect ir{r.x + 8 * dp, r.cy() - 27 * dp, 54 * dp, 54 * dp};
        ui.c.imageFit(t.ok() ? t : ui.tex(b.plain), ir);
        float wx = ir.right() + 4 * dp, ww = r.right() - 8 * dp - wx;
        float th = ui.lineH(10) + 3 * dp + ui.lineH(12) + (b.sub.empty() ? 0 : ui.lineH(10)), ty = r.cy() - th / 2;
        ui.text(b.label, wx + ww / 2, ty, 10, col::gold, Align::CENTER);
        ty += ui.lineH(10) + 3 * dp;
        ui.text(ellipsize(ui, b.placed ? b.value : "Click to choose", 12, ww), wx + ww / 2, ty, 12, b.placed ? col::goldLight : col::textDim, Align::CENTER);
        ty += ui.lineH(12);
        if (!b.sub.empty()) ui.text(ellipsize(ui, b.sub, 10, ww), wx + ww / 2, ty, 10, col::textDim, Align::CENTER);
        return ui.clicked(r);
    }

    void drawCentre(Ui& ui, Rect c) {
        float dp = ui.s, y = c.y;
        ui.c.pushClip(c);
        if (!rankTitle_.empty()) {
            float scale = 1, shakeX = 0;
            Color tc = col::goldLight;
            if (now_ - popAt_ < 0.65) {   // a rank gained: the title swells and settles (overshoot)
                float t = (float) ((now_ - popAt_) / 0.65), s = 2.5f, u = t - 1;
                scale = 1.5f - 0.5f * (u * u * ((s + 1) * u + s) + 1);
            }
            if (now_ - crackAt_ < 0.6) {   // a critical fail: it shakes, red
                float t = (float) ((now_ - crackAt_) / 0.6);
                shakeX = 14 * dp * std::sin(t * 4 * 6.2832f) * (1 - t);
                tc = rgba(255, 90, 70);
            }
            float size = 22 * scale;
            ui.textShadow(rankTitle_, c.cx() + shakeX, y + (ui.lineH(22) - ui.lineH(size)) / 2, size, tc, Align::CENTER);
        }
        y += ui.lineH(22) + 4 * dp;
        pips_.draw(ui, {c.x, y, c.w, 24 * dp}, now_);
        y += 24 * dp + 2 * dp;
        y += drawLines(ui, attemptLine_, c.x, y, c.w, 13, col::text, 0, Align::CENTER, true);
        y += drawLines(ui, riskLine_, c.x, y, c.w, 11, riskCol_, 0, Align::CENTER, true);
        y += drawLines(ui, costLine_, c.x, y, c.w, 11, col::textDim, 0, Align::CENTER, true);
        y += 2 * dp;
        drawLines(ui, noteLine_, c.x, y, c.w, 14, noteCol_, 0, Align::CENTER, true);
        ui.c.popClip();
    }

    // --- the state
    bool read(Shell& sh, Info& i) {
        if (!hasWeapon_) return false;
        return Info::parse(split(sh.r.getRankUpInfo(weapon_, stone_)), i);
    }

    void refresh(Shell& sh) {
        queriedAt_ = sh.time;
        auto sm = split(sh.r.getRankUpSmith());
        int level = toInt(at(sm, 0)), lk = toInt(at(sm, 1));
        spot_ = toFloat(at(sm, 2), 1); cool_ = toFloat(at(sm, 3), 1);
        std::vector<std::string> perks;
        for (auto& p : split(at(sm, 5), ';')) if (!p.empty()) perks.push_back(p);
        // What the settlement's forge adds at its level, when it adds anything.
        topLine_ = at(sm, 6).empty() ? "Place a weapon, a mana stone and the metal on the anvil" : at(sm, 6);
        std::string rankName = at(sm, 7).empty() ? "Novice" : at(sm, 7), ownMetal = at(sm, 8);
        std::string perkText = "No perks yet: see the skill web.";
        if (!perks.empty()) { perkText = "Perks: "; for (size_t k = 0; k < perks.size(); k++) perkText += (k ? ", " : "") + perks[k]; perkText += "."; }
        smith_.set(upper(rankName) + " SMITH", "+" + std::to_string(6 * level) + "% to every attempt (Smithing " + std::to_string(level) + " of 10). Your metal is " +
                                                   ownMetal + ". " + perkText,
                   "LUCK " + std::to_string(lk), "+" + std::to_string(std::min(lk, 20)) + "% to every attempt, critical fails " + fmt("%.1f", 0.15f * std::min(lk, 20)) + "% rarer.");
        Info i;
        bool has = read(sh, i);
        if (!has) hasWeapon_ = false;
        // What was placed may no longer fit: the stones ran out, or the weapon moved on to a rarer metal.
        if (has && stone_ >= 0 && i.stonesHeld <= 0) { stone_ = -1; note_ = trim(note_ + " Out of that mana stone: place another."); has = read(sh, i); }
        if (has && material_ >= 0 && material_ != i.metalIndex) { material_ = -1; note_ = trim(note_ + " It takes " + i.metal + " now: place the new metal."); }

        boxes_[0].placed = has; boxes_[0].value = has ? i.name : ""; boxes_[0].sub = has ? "Damage " + i.damage : ""; boxes_[0].icon = has ? i.icon : "";
        boxes_[1].placed = stone_ >= 0; boxes_[1].value = stone_ >= 0 ? std::string(kStoneNames[stone_]) + " stone" : "";
        boxes_[1].sub = stone_ >= 0 && has ? std::to_string(i.stonesHeld) + " held" : ""; boxes_[1].icon = stone_ >= 0 ? stoneIcon(kStoneNames[stone_]) : "";
        boxes_[2].placed = material_ >= 0 && has; boxes_[2].value = boxes_[2].placed ? cap(i.metal) + " bars" : "";
        boxes_[2].sub = boxes_[2].placed ? std::to_string(i.barsHeld) + " held" : ""; boxes_[2].icon = boxes_[2].placed ? barIcon(i.metal) : "";

        bool ready = has && stone_ >= 0 && material_ >= 0;
        auto titleOf = [](const Info& x) { return x.full ? std::string("FULLY RANKED") : upper(x.metal) + dot() + "RANK " + std::to_string(x.rank) + " OF " + std::to_string(x.maxRank); };
        riskCol_ = rgba(240, 130, 96);
        if (!ready) {
            rankTitle_ = has ? titleOf(i) : "";
            pips_.set(0, 0, now_);
            attemptLine_ = !has ? "Click the weapon box to choose what to rank up." : i.full ? "This weapon has nothing left to gain."
                         : stone_ < 0 ? "Now a mana stone: a better one raises the chance." : "Now the metal: it takes " + i.metal + " bars at this rank.";
            costLine_.clear(); riskLine_.clear();
        } else {
            rankTitle_ = titleOf(i);
            pips_.set(i.attempts, i.fails, now_);
            bool sure = i.fails + 1 >= i.attempts;
            attemptLine_ = i.full ? "This weapon has nothing left to gain."
                                  : "Attempt " + std::to_string(i.fails + 1) + " of " + std::to_string(i.attempts) + dot() +
                                        (sure ? "this one can't fail" : "about " + std::to_string(i.chance) + "% to take, more if you strike it well");
            if (i.rank <= i.safe || i.crit <= 0) riskCol_ = col::textDim;
            if (i.full || sure) riskLine_.clear();
            else if (i.rank <= i.safe) riskLine_ = "Rank " + std::to_string(i.rank) + " is a safe rank: nothing to lose here.";
            else if (i.crit <= 0) riskLine_ = "No risk of a critical fail.";
            else riskLine_ = (i.gap >= 1 ? cap(i.metal) + " is above your rank. " : "") + "Critical fail: " + fmt("%.1f", i.crit) +
                             "% an attempt. The steel cracks and drops 1 or 2 ranks, never below rank " + std::to_string(i.safe) + ". Blows of 90% rule it out.";
            costLine_ = i.full ? "" : "Each attempt: " + std::to_string(i.barsNeed) + " " + i.metal + " bars" + (i.ironNeed > 0 ? ", " + std::to_string(i.ironNeed) + " iron bars" : "") +
                                          ", 1 " + kStoneNames[stone_] + " stone, " + std::to_string(i.goldNeed) + " gold" + dot() + "you have " + std::to_string(i.goldHeld) + " gold";
        }
        std::string shortOf;
        if (ready && !i.full) {
            if (!i.why.empty()) shortOf = i.why;
            else if (i.barsHeld < i.barsNeed) shortOf = "Not enough " + i.metal + " bars";
            else if (i.ironHeld < i.ironNeed) shortOf = "Not enough iron bars";
            else if (i.goldHeld < i.goldNeed) shortOf = "Not enough gold";
        }
        noteLine_ = shortOf.empty() ? note_ : shortOf;
        if (now_ - crackAt_ > 0.6) noteCol_ = col::gold;
        go_ = ready && !i.full && shortOf.empty();
    }

    // --- an attempt
    void startStrike(Ui&, Shell& sh) {
        Spec spec;
        if (hasWeapon_ && Spec::parse(sh.r.temperWeapon(weapon_, stone_, -3.0f), spec)) anvil_.start("Rank up", spec);
        else anvil_.start("Rank up", 3, spot_, 1.7f * cool_);
    }

    void attempt(Ui& ui, Shell& sh, float accuracy) {
        Info before, after;
        if (!hasWeapon_ || !read(sh, before)) return;
        std::string result = sh.r.temperWeapon(weapon_, stone_, accuracy);
        bool hasAfter = read(sh, after);
        auto bar = result.find('|');
        note_ = bar == std::string::npos ? "" : result.substr(bar + 1);
        float cx = ui.width() * 0.5f, cy = ui.height() * 0.66f, dp = ui.s;
        if (!result.empty() && result[0] == '1') {
            pips_.celebrate(now_);
            fx_.burst(cx, cy, dp);
            popAt_ = now_;
            refreshAt_ = now_ + 0.7;   // the pips blaze, then the next rank's row comes up
            if (hasAfter) rankTitle_ = after.full ? "FULLY RANKED" : upper(after.metal) + dot() + "RANK " + std::to_string(after.rank) + " OF " + std::to_string(after.maxRank);
            noteLine_ = note_;
            go_ = false;
        } else if (!result.empty() && result[0] == '2') {
            // A critical fail: the steel cracks, the rank falls and the attempts start again.
            fx_.crack(cx, cy, dp);
            refresh(sh);
            crackAt_ = now_;
            noteCol_ = rgba(255, 110, 90);
        } else {
            // A spent attempt fills a pip; a refusal (nothing spent) only says why.
            if (hasAfter && after.fails > before.fails) fx_.fizzle(cx, cy, dp);
            refresh(sh);
        }
    }

    // --- the pickers: the player's own things
    void pickWeapon(Shell& sh) { openPicker(sh, Pick::WEAPON); }
    void pickMaterial(Shell& sh) {
        Info i;
        if (!read(sh, i)) { note_ = "Choose the weapon first: its rank decides the metal."; refresh(sh); return; }
        openPicker(sh, Pick::MATERIAL);
    }
    void openPicker(Shell& sh, Pick p) {
        picker_ = p; pickGen_++;
        pickRows_.clear();
        if (p == Pick::WEAPON) { for (auto& r : rowsOf(sh.r.getRankUpWeapons())) if (r.size() >= 5) pickRows_.push_back(r); }
        else if (p == Pick::STONE) pickRows_ = rowsOf(sh.r.getForgeStonesInfo());
        else for (auto& r : rowsOf(sh.r.getRankUpBars())) if (r.size() >= 3) pickRows_.push_back(r);
    }
    void done(Shell& sh) { picker_ = Pick::NONE; refresh(sh); }

    void drawPicker(Ui& ui, Shell& sh) {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        Rect p{W / 2 - 260 * dp, 20 * dp, 520 * dp, H - 40 * dp};
        ui.c.fill({0, 0, W, H}, Color{0, 0, 0, 150});
        if (ui.clicked({0, 0, W, H}) && !p.has(ui.in.mx, ui.in.my)) { picker_ = Pick::NONE; return; }
        ui.panel(p, "ui_panel_frame");
        Rect in{p.x + 22 * dp, p.y + 14 * dp, p.w - 40 * dp, p.h - 28 * dp};
        const char* title = picker_ == Pick::WEAPON ? "YOUR WEAPONS" : picker_ == Pick::STONE ? "YOUR MANA STONES" : "YOUR BARS";
        textMid(ui, title, in.x, in.y + 19 * dp, 15, col::gold);
        if (ui.button({in.right() - 92 * dp, in.y, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { picker_ = Pick::NONE; return; }
        Rect view{in.x, in.y + 38 * dp + 6 * dp, in.w, in.h - 44 * dp};
        bool vis = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("rankpick" + std::to_string(pickGen_), view, contentH_);
        float y = view.y - off, w = view.w - 8 * dp;
        std::function<void()> chosen;
        auto row = [&](const std::string& t, const std::string& sub, bool selected, bool enabled, const std::string& ic, std::function<void()> click) {
            float rh = std::max(52 * dp, ui.lineH(13) + linesH(ui, sub, 11, w - 84 * dp)) + 10 * dp;
            Rect r{view.x, y, w, rh};
            float a = enabled ? 1.0f : 0.45f;
            box(ui, r, selected, enabled, a);
            ui.c.imageFit(icon(ui, ic), {r.x + 10 * dp, r.cy() - 26 * dp, 52 * dp, 52 * dp}, col::white.alpha(a));
            float tx = r.x + 72 * dp, th = ui.lineH(13) + linesH(ui, sub, 11, r.right() - 12 * dp - tx), ty = r.cy() - th / 2;
            ui.text(t, tx, ty, 13, col::goldLight.alpha(a));
            drawLines(ui, sub, tx, ty + ui.lineH(13), r.right() - 12 * dp - tx, 11, col::textDim.alpha(a));
            if (enabled && vis && ui.clicked(r)) chosen = click;
            y += rh + 6 * dp;
        };
        if (picker_ == Pick::WEAPON) {
            if (pickRows_.empty()) { ui.text("You have no weapon to work on.", view.x, y, 13, col::text); y += ui.lineH(13); }
            for (auto& r : pickRows_) {
                int index;
                if (!parseInt(r[0], index)) continue;
                row(r[1] + (r[4] == "1" ? "  (in hand)" : ""), "Damage " + r[2] + dot() + r[3], hasWeapon_ && weapon_ == index, true, at(r, 5),
                    [this, &sh, index] { weapon_ = index; hasWeapon_ = true; material_ = -1; note_.clear(); done(sh); });
            }
        } else if (picker_ == Pick::STONE) {
            for (size_t k = 0; k < pickRows_.size(); k++) {
                auto& r = pickRows_[k];
                int held = toInt(at(r, 1)), i = (int) k;
                row(at(r, 0) + " mana stone", std::to_string(held) + " held" + dot() + (k == 0 ? "no change to the chance" : "+" + std::to_string(5 * k) + "% chance"),
                    stone_ == i, held > 0, stoneIcon(at(r, 0)), [this, &sh, i] { stone_ = i; note_.clear(); done(sh); });
            }
        } else {
            Info i;
            bool has = read(sh, i);
            for (auto& r : pickRows_) {
                int index;
                if (!parseInt(r[0], index) || !has) continue;
                int held = toInt(r[2]);
                bool right = index == i.metalIndex && !i.full;
                row(r[1] + " bars", right ? std::to_string(held) + " held" + dot() + std::to_string(i.barsNeed) + " an attempt"
                                          : std::to_string(held) + " held" + dot() + "this weapon takes " + i.metal + " now",
                    material_ == index, right && held > 0, barIcon(r[1]), [this, &sh, index] { material_ = index; note_.clear(); done(sh); });
            }
        }
        ui.endScroll();
        contentH_ = y + off - view.y;
        if (chosen) chosen();
    }

    // What's on the anvil: weapon (its place in the inventory, -1 the one in hand), stone, metal (-1 none).
    bool hasWeapon_ = false;
    int weapon_ = 0, stone_ = -1, material_ = -1;
    std::string note_;
    float spot_ = 1, cool_ = 1;
    Box boxes_[3] = {{"WEAPON", "icon_sword", nullptr}, {"MANA STONE", "icon_stone", "stone_common"}, {"MATERIAL", "icon_ingot", "bar_iron"}};
    std::string topLine_, rankTitle_, attemptLine_, riskLine_, costLine_, noteLine_;
    Color riskCol_ = col::textDim, noteCol_ = col::gold;
    bool go_ = false, started_ = false;
    SmithPanel smith_;
    Pips pips_;
    Burst fx_;
    Anvil anvil_;
    Pick picker_ = Pick::NONE;
    std::vector<Row> pickRows_;
    int pickGen_ = 0;
    float contentH_ = 0;
    double now_ = 0, queriedAt_ = -10, refreshAt_ = 0, popAt_ = -10, crackAt_ = -10;
};

}  // namespace

std::unique_ptr<Screen> makeRankUp() { return std::make_unique<RankUp>(); }

}  // namespace ui
