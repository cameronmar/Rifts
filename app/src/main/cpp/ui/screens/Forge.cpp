// The forge, at the anvil (ForgeScreen.kt). Five boxes sit over it: what to make, the technique (what your
// Smithing has taught you), the metal, the mana stones and the properties to work in. Clicking one opens
// what the player has to choose from. With the piece and the metal placed, the range each stat can land in
// shows over the anvil. Then FORGE BY HAND (the anvil, ForgeBits.h: your blows decide where in each range
// the stats land, and Luck may carry them past the top) or AUTO FORGE (steady, middling work, and no chance
// for Luck). The finished piece comes off the anvil in a burst of light and sparks, with where every stat
// landed. RANK UP opens the rank-up screen, which comes back here.
//
// Engine: Renderer::forgeOptions / forgePreview / forgeMake (rows split by '|'), debugForgeKit (test runs).
#include "ForgeBits.h"

#include <functional>

#include "Renderer.h"

namespace ui {

namespace {

using namespace forge;

const char* const kWeights[3] = {"Light", "Medium", "Heavy"};

int bitCount(int v) { int n = 0; while (v) { n += v & 1; v >>= 1; } return n; }
int highestBit(int v) { int b = 0; while (v >> 1) { v >>= 1; b++; } return 1 << b; }

class Forge : public Screen {
public:
    const char* name() const override { return "forge"; }

    void tick(Shell& sh, float) override { if (sh.top() != this) away_ = true; }

    bool onBack(Shell& sh) override {
        if (anvil_.active()) return false;          // mid-forging: the blows have to be finished
        if (picker_ != Pick::NONE) { closePicker(sh); return false; }
        return true;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        now_ = sh.time;
        if (!started_ || away_) { started_ = true; away_ = false; show(sh); }   // opened, or back from the rank-up
        if (anvil_.active()) {
            if (anvil_.frame(ui, sh.dt)) finish(ui, sh, anvil_.results());
            return;
        }
        if (kitAt_ > 0 && now_ >= kitAt_) { kitAt_ = 0; refresh(sh); }   // the engine hands the kit out on its next frame

        cover(ui, ui.tex("ui/forge/smithy.jpg"), Color{185, 185, 185, 255});   // the anvil, darkened
        bool savedBlock = ui.blocked_;
        if (picker_ != Pick::NONE) ui.blocked_ = true;
        std::function<void()> act;

        Rect page{30 * dp, 6 * dp, W - 60 * dp, H - 14 * dp};
        Rect top{page.x, page.y, page.w, 46 * dp};
        float tx = topBar(ui, top, "THE FORGE");
        float bx = top.right() - 8 * dp - 92 * dp;
        if (ui.button({bx, top.cy() - 19 * dp, 92 * dp, 38 * dp}, "BACK", fantasy(11))) { ui.blocked_ = savedBlock; sh.pop(); return; }
        bx -= 6 * dp + 104 * dp;
        if (ui.button({bx, top.cy() - 19 * dp, 104 * dp, 38 * dp}, "RANK UP", fantasy(11))) { ui.blocked_ = savedBlock; sh.push(makeRankUp()); return; }
        if (sh.savesOff) {   // test runs only (the phone's debug builds)
            bx -= 6 * dp + 110 * dp;
            if (ui.button({bx, top.cy() - 19 * dp, 110 * dp, 38 * dp}, "TEST KIT", fantasy(11))) { Renderer::debugForgeKit(); kitAt_ = now_ + 0.3; }
        }
        {
            float hx = tx + 16 * dp, hw = bx - 8 * dp - hx;
            auto ls = split(header_, '\n');
            float hh = ls.size() * ui.lineH(12), hy = top.cy() - hh / 2;
            for (auto& l : ls) { ui.text(ellipsize(ui, l, 12, hw), hx, hy, 12, col::text); hy += ui.lineH(12); }
        }

        // The five boxes.
        float by = top.bottom() + 8 * dp, bw = (page.w - 4 * 6 * dp) / 5;
        for (int i = 0; i < 5; i++) {
            Rect r{page.x + i * (bw + 6 * dp), by, bw, 66 * dp};
            if (drawBox(ui, r, boxes_[i])) act = [this, &sh, i] {
                switch (i) { case 0: openPicker(Pick::ITEM); break; case 1: openPicker(Pick::TECHNIQUE); break; case 2: openPicker(Pick::METAL); break;
                             case 3: openPicker(Pick::STONES); break; default: openPicker(Pick::PROPS); break; }
            };
        }

        // The actions along the foot.
        float ay = page.bottom() - 46 * dp;
        if (showingResult_) {
            if (ui.button({W / 2 - 130 * dp, ay, 260 * dp, 46 * dp}, "FORGE ANOTHER", goldSmall(12))) act = [this, &sh] { showingResult_ = false; note_.clear(); refresh(sh); };
        } else {
            Rect playR{W / 2 - (230 * dp + 12 * dp + 200 * dp) / 2, ay, 230 * dp, 46 * dp}, autoR{playR.right() + 12 * dp, ay, 200 * dp, 46 * dp};
            if (ui.button(playR, "FORGE BY HAND", goldSmall(12), ok_)) act = [this, &sh] { startStrike(sh); };
            if (ui.button(autoR, "AUTO FORGE", steel(12), ok_)) act = [this, &ui, &sh] { finish(ui, sh, {}); };
        }

        // Down the left side the smith; over the anvil what it can come out as (or where it landed).
        float my = by + 66 * dp + 8 * dp, mh = ay - 8 * dp - my;
        smith_.draw(ui, {page.x, my, 200 * dp, mh});
        Rect middle{page.x + 208 * dp, my, page.w - 208 * dp, mh};
        if (stageShown_) drawStage(ui, middle);
        else drawLines(ui, hint_, middle.x, middle.y + 40 * dp, middle.w, 13, col::text, 0, Align::CENTER, true);

        fx_.draw(ui, sh.dt);
        ui.blocked_ = savedBlock;
        if (picker_ != Pick::NONE) drawPicker(ui, sh);
        if (act) act();
    }

private:
    enum class Pick { NONE, ITEM, WEIGHT, TECHNIQUE, METAL, STONES, PROPS };
    struct Box {
        const char* label; const char* plain; const char* fallback;
        std::string value, sub, icon;
        bool placed = false;
    };
    struct Range { std::string name; float lo, hi, value; bool hasValue, over; };

    void show(Shell& sh) {
        showingResult_ = false;
        note_.clear();
        picker_ = Pick::NONE;
        refresh(sh);
    }

    Row* row(const char* kind, int index) {
        std::string i = std::to_string(index);
        for (auto& r : rows_) if (at(r, 0) == kind && at(r, 1) == i) return &r;
        return nullptr;
    }
    static bool armour(const Row* b) { return b && at(*b, 4) == "1"; }
    std::vector<Row> previewRows(Shell& sh) {
        return rowsOf(sh.r.forgePreview(technique_, std::max(0, blueprint_), std::max(0, metal_), stone_, stones_, mask_, weight_));
    }
    static const Row* first(const std::vector<Row>& rs, const char* kind) {
        for (auto& r : rs) if (at(r, 0) == kind) return &r;
        return nullptr;
    }
    // Two lines at most: with a forge above level 1, what it adds takes the second and the smith's title makes room.
    static std::string headerText(const Row& s) {
        std::string forge = at(s, 6);
        if (forge.empty()) return s[2] + " smith" + dot() + "Smithing " + s[1] + dot() + "Luck " + s[3] + dot() + s[4] + " gold";
        return "Smithing " + s[1] + dot() + "Luck " + s[3] + dot() + s[4] + " gold\n" + forge;
    }

    void refresh(Shell& sh) {
        rows_ = rowsOf(sh.r.forgeOptions());
        const Row* s = first(rows_, "S");
        if (s && s->size() >= 6) { header_ = headerText(*s); maxStones_ = toInt((*s)[5], 1); }
        // A technique you haven't learned can't stay picked.
        bool known = false;
        for (auto& r : rows_) if (at(r, 0) == "T" && at(r, 1) == std::to_string(technique_) && at(r, 4) == "1") known = true;
        if (!known) technique_ = 0;
        stones_ = std::clamp(stones_, 0, maxStones_);
        auto pv = previewRows(sh);
        const Row* c = first(pv, "C");
        maxProps_ = c ? toInt(at(*c, 3), 1) : 1;
        // Drop picks past what this smith and technique allow.
        while (bitCount(mask_) > maxProps_) mask_ &= ~highestBit(mask_);
        const Row* aRow = first(pv, "A");
        Spec a;
        bool hasA = aRow && Spec::parse(*aRow, a);
        if (s && s->size() >= 6)
            smith_.set("SMITHING " + (*s)[1], "Stat ceilings, techniques; hot spot +" + std::to_string(iround((hasA ? a.smithReach : 1.0f) * 100 - 100)) + "%. Auto: " +
                                                  (c ? at(*c, 8, "0") : "0") + "% flawed.",
                       "LUCK " + (*s)[3], "By hand: " + (c ? at(*c, 5, "0") : "0") + "% a stat beats its range. Auto: none.");
        // The body and the forge at the anvil by hand (ForgeCraft::anvil, for the piece on it).
        if (hasA)
            smith_.setBody("STR " + std::to_string(a.strength) + dot() + "DEX " + std::to_string(a.dexterity),
                           (blueprint_ >= 0 && metal_ >= 0 ? "~" + std::to_string(a.typicalBlows) + " blow" + (a.typicalBlows == 1 ? "" : "s") + ". " : std::string("Fewer blows. ")) +
                               "Misses +" + std::to_string(iround((a.soften - 1) * 100)) + "% edge, " + std::to_string(iround(a.floor * 100)) + "% floor. Forge Lv " +
                               std::to_string(a.forgeLevel) + ": reheat " + fmt("%.1f", 0.3f / a.heatRate) + " s.");
        fillBoxes();
        if (!showingResult_) buildStage(sh);
    }

    void fillBoxes() {
        Row *b = row("I", blueprint_), *t = row("T", technique_), *m = row("M", metal_), *g = row("G", stone_);
        auto set = [](Box& x, bool placed, const std::string& v, const std::string& sub, const std::string& ic) { x.placed = placed; x.value = v; x.sub = sub; x.icon = ic; };
        set(boxes_[0], b, b ? (armour(b) ? std::string(kWeights[weight_]) + " " : "") + at(*b, 2) : "", b ? (armour(b) ? "armour" : at(*b, 3) + " bars") : "", b ? slug(at(*b, 2)) : "");
        set(boxes_[1], t, t ? at(*t, 2) : "", t ? at(*t, 6) + " strikes" : "", "");
        set(boxes_[2], m, m ? at(*m, 2) : "", m ? at(*m, 3) + " bars held" : "", m ? barIcon(at(*m, 2)) : "");
        bool st = stones_ > 0 && g;
        set(boxes_[3], st, st ? std::to_string(stones_) + " " + at(*g, 2) : "", st ? at(*g, 3) + " held" : "optional, up to " + std::to_string(maxStones_), st ? stoneIcon(at(*g, 2)) : "");
        std::string chosen; int n = 0;
        for (auto& r : rows_) if (at(r, 0) == "P" && (mask_ & (1 << toInt(at(r, 1)))) != 0) { chosen += (n++ ? ", " : "") + at(r, 2); }
        set(boxes_[4], n > 0, chosen, n > 0 ? std::to_string(n) + " of " + std::to_string(maxProps_) : "optional, up to " + std::to_string(maxProps_), "");
    }

    // Over the anvil: what it can come out as.
    void buildStage(Shell& sh) {
        stageIcon_.clear();
        ranges_.clear();
        bool placed = blueprint_ >= 0 && metal_ >= 0;
        stageShown_ = placed;
        hint_ = std::string(blueprint_ < 0 ? "Click WHAT TO MAKE to choose the piece." : "Now the metal to make it from.") + (note_.empty() ? "" : "\n" + note_);
        ok_ = false;
        if (!placed) return;
        auto pv = previewRows(sh);
        Row *t = row("T", technique_), *b = row("I", blueprint_), *m = row("M", metal_);
        stageTitle_ = (armour(b) ? std::string(kWeights[weight_]) + " " : "") + (m ? at(*m, 2) : "") + " " + (b ? at(*b, 2) : "");
        stageSub_ = t ? at(*t, 2) + ": " + at(*t, 3) : "";
        stageHeading_ = "WHAT IT CAN COME OUT AS";
        for (auto& r : pv) if (at(r, 0) == "R") ranges_.push_back({at(r, 1), toFloat(at(r, 2)), toFloat(at(r, 3)), 0, false, false});
        costLine_.clear(); noteLine_.clear();
        if (const Row* c = first(pv, "C")) {
            Row* g = row("G", stone_);
            std::string stoneName = g ? at(*g, 2) : "";
            costLine_ = "Cost: " + at(*c, 2) + " " + (m ? at(*m, 2) : "") + " bars" + dot() +
                        (stones_ > 0 ? std::to_string(stones_) + " " + stoneName + " stone" + (stones_ > 1 ? "s" : "") + dot() : "") + at(*c, 1) + " gold" +
                        "   (by hand, Luck has up to a " + at(*c, 5) + "% chance a stat of breaking past its range)";
            ok_ = at(*c, 6) == "1";
            noteLine_ = !ok_ ? at(*c, 7) : note_;
        }
        lucky_ = 0; flawedResult_ = false;
    }

    // --- the forging
    void startStrike(Shell& sh) {
        Row* t = row("T", technique_);
        Spec spec;
        auto pv = previewRows(sh);
        const Row* a = first(pv, "A");
        std::string title = t ? at(*t, 2) : "";
        if (a && Spec::parse(*a, spec)) anvil_.start(title, spec);
        else anvil_.start(title, t ? toInt(at(*t, 6), 3) : 3, t ? toFloat(at(*t, 7), 1) : 1, t ? toFloat(at(*t, 8), 1.7f) : 1.7f);
    }

    void finish(Ui& ui, Shell& sh, const std::vector<float>& blows) {
        Row* made = row("I", blueprint_);
        std::string madeName = made ? at(*made, 2) : "";
        auto out = rowsOf(sh.r.forgeMake(technique_, blueprint_, metal_, stone_, stones_, mask_, weight_, blows));
        if (const Row* err = first(out, "E")) {
            note_ = at(*err, 1, "The forge wouldn't take it.");
            refresh(sh);
            return;
        }
        showingResult_ = true;
        stageShown_ = true;
        ranges_.clear();
        const Row* n = first(out, "N");
        stageTitle_ = n ? at(*n, 1) : "";
        bool flawed = n && at(*n, 3) == "1";
        int barsBack = n ? toInt(at(*n, 4)) : 0;
        const Row* x = first(out, "X");
        float acc = x ? toFloat(at(*x, 2), -1) : -1;
        if (flawed) stageSub_ = acc < 0 ? "A critical fail: the steel cracked in the quench. Every stat came out under its range."
                                        : "A critical fail: blows that poor (average " + std::to_string(iround(acc * 100)) + "% of perfect) cracked the steel. Every stat came out under its range.";
        else if (acc < 0) stageSub_ = "Auto forged: steady work, in the middle of each range. No chance for Luck.";
        else {
            std::string bl;
            for (size_t i = 0; i < blows.size(); i++) bl += (i ? dot() : "") + std::to_string(iround(blows[i] * 100)) + "%";
            stageSub_ = "Your blows: " + bl + "  (average " + std::to_string(iround(acc * 100)) + "% of perfect)";
        }
        stageHeading_ = "WHERE IT LANDED";
        int lucky = 0;
        for (auto& r : out) if (at(r, 0) == "R") {
            bool over = at(r, 5) == "1";
            if (over) lucky++;
            ranges_.push_back({at(r, 1), toFloat(at(r, 2)), toFloat(at(r, 3)), toFloat(at(r, 4)), true, over});
        }
        costLine_ = "+" + std::to_string(x ? iround(toFloat(at(*x, 1))) : 0) + " Smithing XP" + dot() + "it's in your inventory";
        if (flawed) noteLine_ = "Flawed." + (barsBack > 0 ? " Salvage gave back " + std::to_string(barsBack) + " bar" + (barsBack > 1 ? "s" : "") + "." : std::string(" It will still sell."));
        else noteLine_ = lucky > 0 ? "Luck! " + std::to_string(lucky) + " stat" + (lucky > 1 ? "s" : "") + " broke past the limit." : "";
        // The finished piece comes off the anvil in a burst of light and sparks.
        stageIcon_ = slug(madeName);
        madeAt_ = now_;
        float cx = ui.width() * 0.5f, cy = ui.height() * 0.66f;
        if (flawed) fx_.crack(cx, cy, ui.s);
        else fx_.burst(cx, cy, ui.s, 1 + 0.5f * lucky);
        lucky_ = lucky; flawedResult_ = flawed;
        // The header (gold) and the boxes (bars and stones held) moved.
        rows_ = rowsOf(sh.r.forgeOptions());
        if (const Row* s = first(rows_, "S")) if (s->size() >= 6) header_ = headerText(*s);
        fillBoxes();
    }

    // --- drawing
    bool drawBox(Ui& ui, Rect r, const Box& b) {
        float dp = ui.s;
        box(ui, r, b.placed, true);
        std::string pic = !b.icon.empty() ? b.icon : b.fallback ? b.fallback : "";
        const Texture& t = icon(ui, pic);
        Rect ir{r.x + 7 * dp, r.cy() - 19 * dp, 38 * dp, 38 * dp};
        ui.c.imageFit(t.ok() ? t : ui.tex(b.plain), ir);
        float wx = ir.right() + 5 * dp, ww = r.right() - 6 * dp - wx;
        float th = ui.lineH(8) + 1 * dp + ui.lineH(11) + ui.lineH(9), ty = r.cy() - th / 2;
        ui.text(ellipsize(ui, b.label, 8, ww), wx, ty, 8, col::gold);
        ty += ui.lineH(8) + 1 * dp;
        ui.text(ellipsize(ui, b.placed ? b.value : "Click to choose", 11, ww), wx, ty, 11, b.placed ? col::goldLight : col::textDim);
        ty += ui.lineH(11);
        ui.text(ellipsize(ui, b.sub, 9, ww), wx, ty, 9, col::textDim);
        return ui.clicked(r);
    }

    void drawStage(Ui& ui, Rect s) {
        float dp = ui.s;
        box(ui, s, false);
        Rect in{s.x + 16 * dp, s.y + 8 * dp, s.w - 32 * dp, s.h - 16 * dp};
        float x = in.x;
        // The piece's picture (once made), swelling in.
        float t = (float) std::min(1.0, (now_ - madeAt_) / 0.6);
        float headH = std::max(showingResult_ && !stageIcon_.empty() ? 58 * dp : 0.0f, ui.lineH(18) + ui.lineH(11) * lines(ui, stageSub_, 11, in.w - 68 * dp, 2).size());
        if (showingResult_ && !stageIcon_.empty()) {
            const Texture& ic = icon(ui, stageIcon_);
            if (ic.ok()) {
                float u = t - 1, k = 3, sc = 0.2f + 0.8f * (u * u * ((k + 1) * u + k) + 1);
                float sz = 58 * dp * sc;
                ui.c.imageFit(ic, Rect::centered(x + 29 * dp, in.y + headH / 2, sz, sz));
                x += 68 * dp;
            }
        }
        float titleSize = showingResult_ ? 18 * (1.3f - 0.3f * t) : 18;
        float ty = in.y + (headH - ui.lineH(18) - ui.lineH(11) * lines(ui, stageSub_, 11, in.right() - x, 2).size()) / 2;
        ui.text(ellipsize(ui, stageTitle_, titleSize, in.right() - x), x, ty + ui.lineH(18) - ui.lineH(titleSize), titleSize, col::goldLight);
        ty += ui.lineH(18);
        drawLines(ui, stageSub_, x, ty, in.right() - x, 11, col::textDim, 2);
        float y = in.y + headH + 2 * dp;
        // The foot: the cost (or the XP), and the note.
        float noteH = linesH(ui, noteLine_, 12, in.w), costH = linesH(ui, costLine_, 11, in.w);
        float foot = in.bottom() - noteH - costH;
        drawLines(ui, costLine_, in.x, foot, in.w, 11, col::text);
        drawLines(ui, noteLine_, in.x, foot + costH, in.w, 12, col::gold);
        // The ranges, scrolling between.
        Rect view{in.x, y, in.w, foot - 2 * dp - y};
        float off = ui.beginScroll("forgestage", view, stageH_);
        float yy = view.y - off, w = view.w - 8 * dp;
        yy += heading(ui, stageHeading_, view.x, yy - 2 * dp) - 2 * dp;
        for (auto& r : ranges_) {
            bool pct = r.name == "Block" || r.name == "Critical";
            auto show = [&](float v) { return pct ? std::to_string(iround(v * 100)) + "%" : v >= 10 ? std::to_string(iround(v)) : fmt("%.1f", v); };
            std::string label = !r.hasValue ? r.name + "   " + show(r.lo) + " \xE2\x80\x93 " + show(r.hi)
                                            : r.name + "   " + show(r.value) + "   (" + show(r.lo) + " \xE2\x80\x93 " + show(r.hi) + ")";
            float rh = ui.lineH(12) + 4 * dp, half = (w - 10 * dp) / 2;
            ui.text(ellipsize(ui, label, 12, half), view.x, yy + 2 * dp, 12, r.over ? col::gold : col::text);
            rangeBar(ui, {view.x + half + 10 * dp, yy + rh / 2 - 5 * dp, half, 10 * dp},
                     !r.hasValue ? -1.0f : (r.value - r.lo) / std::max(0.0001f, r.hi - r.lo), r.over);
            yy += rh;
        }
        ui.endScroll();
        stageH_ = yy + off - view.y;
    }

    // A stat's range as a bar (its last seventh Luck's overflow), with where it landed marked.
    void rangeBar(Ui& ui, Rect r, float atV, bool over) {
        float h = r.h, inner = r.w * 0.86f;
        ui.panel(r, "ui_bar_trough");
        Rect band{r.x + inner, r.y + h * 0.2f, r.w - inner - h * 0.2f, h * 0.6f};
        ui.c.gradient({band.x, band.y, band.w, band.h * 0.5f}, rgba(120, 90, 30, 40), rgba(227, 184, 92, 110));
        ui.c.gradient({band.x, band.y + band.h * 0.5f, band.w, band.h * 0.5f}, rgba(227, 184, 92, 110), rgba(90, 60, 20, 60));
        if (atV >= 0) {
            float x = over ? inner + (r.w - inner) * 0.6f : inner * std::clamp(atV, 0.0f, 1.0f);
            x = std::max(x, h);
            Rect f{r.x + 2 * ui.s, r.y + 2 * ui.s, x - 4 * ui.s, h - 4 * ui.s};
            ui.c.fill(f, over ? rgba(255, 236, 150) : rgba(227, 184, 92));
            ui.c.fill({f.x, f.y, f.w, f.h * 0.4f}, Color{255, 255, 255, 50});
        }
        Mesh& m = mesh();
        m.begin(ui);
        m.metal(r.x + inner, r.y + h * 0.12f, r.x + inner, r.y + h * 0.88f, std::max(1.5f, h * 0.16f), true, 220 / 255.0f);
        m.end();
    }

    // --- the pickers: what the player has to choose from
    void openPicker(Pick p) { picker_ = p; pickGen_++; }
    void closePicker(Shell& sh) { picker_ = Pick::NONE; if (showingResult_) fillBoxes(); else refresh(sh); }
    // A choice made: back to the anvil, and a new piece is a new job.
    void placed(Shell& sh) { showingResult_ = false; note_.clear(); closePicker(sh); }

    void drawPicker(Ui& ui, Shell& sh) {
        float W = (float) ui.width(), H = (float) ui.height(), dp = ui.s;
        Rect p{W / 2 - 280 * dp, 16 * dp, 560 * dp, H - 32 * dp};
        ui.c.fill({0, 0, W, H}, Color{0, 0, 0, 150});
        if (ui.clicked({0, 0, W, H}) && !p.has(ui.in.mx, ui.in.my)) { closePicker(sh); return; }
        ui.panel(p, "ui_panel_frame");
        Rect in{p.x + 22 * dp, p.y + 14 * dp, p.w - 40 * dp, p.h - 28 * dp};
        std::string title;
        switch (picker_) {
            case Pick::ITEM: title = "WHAT TO MAKE"; break;
            case Pick::WEIGHT: title = "HOW HEAVY"; break;
            case Pick::TECHNIQUE: title = "TECHNIQUE"; break;
            case Pick::METAL: title = "YOUR BARS"; break;
            case Pick::STONES: title = "YOUR MANA STONES  (up to " + std::to_string(maxStones_) + ")"; break;
            default: title = "PROPERTIES  (up to " + std::to_string(maxProps_) + ")"; break;
        }
        textMid(ui, title, in.x, in.y + 19 * dp, 15, col::gold);
        if (ui.button({in.right() - 92 * dp, in.y, 92 * dp, 38 * dp}, "DONE", fantasy(11))) { closePicker(sh); return; }
        float footH = picker_ == Pick::STONES ? 38 * dp + 4 * dp : 0;
        Rect view{in.x, in.y + 44 * dp, in.w, in.h - 44 * dp - footH};
        bool vis = view.has(ui.in.mx, ui.in.my);
        float off = ui.beginScroll("forgepick" + std::to_string(pickGen_), view, pickH_);
        float y = view.y - off, w = view.w - 8 * dp;
        std::function<void()> chosen;
        auto pickRow = [&](const std::string& t, const std::string& sub, bool selected, bool enabled, const std::string& ic, std::function<void()> click) {
            const Texture* pic = ic.empty() ? nullptr : &icon(ui, ic);
            if (pic && !pic->ok()) pic = nullptr;
            float tx = view.x + 10 * dp + (pic ? 62 * dp : 0), tw = view.x + w - 12 * dp - tx;
            float th = ui.lineH(13) + (sub.empty() ? 0 : linesH(ui, sub, 11, tw));
            float rh = std::max({th, 34 * dp, pic ? 52 * dp : 0.0f}) + 10 * dp;
            Rect r{view.x, y, w, rh};
            float a = enabled ? 1.0f : 0.45f;
            box(ui, r, selected, enabled, a);
            if (pic) ui.c.imageFit(*pic, {r.x + 10 * dp, r.cy() - 26 * dp, 52 * dp, 52 * dp}, col::white.alpha(a));
            float ty = r.cy() - th / 2;
            ui.text(t, tx, ty, 13, col::goldLight.alpha(a));
            if (!sub.empty()) drawLines(ui, sub, tx, ty + ui.lineH(13), tw, 11, col::textDim.alpha(a));
            if (enabled && vis && ui.clicked(r)) chosen = click;
            y += rh + 6 * dp;
        };
        switch (picker_) {
            case Pick::ITEM: {
                std::vector<std::string> groups;
                for (auto& r : rows_) if (at(r, 0) == "I" && std::find(groups.begin(), groups.end(), at(r, 5)) == groups.end()) groups.push_back(at(r, 5));
                for (auto& g : groups) {
                    if (!g.empty()) { ui.text(upper(g), view.x, y + 6 * dp, 10, col::gold); y += ui.lineH(10) + 9 * dp; }
                    for (auto& b : rows_) {
                        if (at(b, 0) != "I" || at(b, 5) != g) continue;
                        int i = toInt(at(b, 1));
                        bool arm = at(b, 4) == "1";
                        pickRow(at(b, 2), arm ? "armour: light, medium or heavy" : at(b, 3) + " bars", i == blueprint_, true, slug(at(b, 2)),
                                [this, &sh, i, arm] { blueprint_ = i; if (arm) openPicker(Pick::WEIGHT); else placed(sh); });
                    }
                }
                break;
            }
            case Pick::WEIGHT: {
                static const char* about[3] = {"Less Defence, more mana", "A bit of everything", "Most Defence, needs Constitution"};
                Row* b = row("I", blueprint_);
                std::string ic = b ? slug(at(*b, 2)) : "";
                for (int i = 0; i < 3; i++) pickRow(kWeights[i], about[i], i == weight_, true, ic, [this, &sh, i] { weight_ = i; placed(sh); });
                break;
            }
            case Pick::TECHNIQUE:
                for (auto& t : rows_) {
                    if (at(t, 0) != "T") continue;
                    int i = toInt(at(t, 1));
                    bool okT = at(t, 4) == "1";
                    pickRow(at(t, 2), okT ? at(t, 6) + " strikes" + dot() + at(t, 3) : "Needs " + replaceAll(at(t, 5), " Blacksmith level ", " Lv "),
                            i == technique_, okT, "", [this, &sh, i] { technique_ = i; placed(sh); });
                }
                break;
            case Pick::METAL:
                for (auto& m : rows_) {
                    if (at(m, 0) != "M") continue;
                    int i = toInt(at(m, 1));
                    bool okM = at(m, 4) == "1";
                    // m[5]: what the smith's Blacksmith rank says of this metal (beyond them, or a risk).
                    std::string sm = at(m, 5), sub;
                    if (!okM && !sm.empty() && sm.rfind("above", 0) != 0) sub = at(m, 3) + " held" + dot() + sm;
                    else if (!okM) sub = at(m, 3) + " held" + dot() + "your rank is too low to work it";
                    else if (!sm.empty()) sub = at(m, 3) + " held" + dot() + sm;
                    else sub = at(m, 3) + " held";
                    pickRow(at(m, 2) + " bars", sub, i == metal_, okM, barIcon(at(m, 2)), [this, &sh, i] { metal_ = i; placed(sh); });
                }
                break;
            case Pick::STONES:
                pickRow("No stones", "Plain metal", stones_ == 0, true, "", [this] { stones_ = 0; });
                for (auto& g : rows_) {
                    if (at(g, 0) != "G") continue;
                    int i = toInt(at(g, 1)), held = toInt(at(g, 3));
                    pickRow(at(g, 2) + " mana stone", std::to_string(held) + " held", stones_ > 0 && stone_ == i, held > 0, stoneIcon(at(g, 2)),
                            [this, i] { stone_ = i; if (stones_ == 0) stones_ = 1; });
                }
                break;
            case Pick::PROPS:
                for (auto& pr : rows_) {
                    if (at(pr, 0) != "P") continue;
                    int i = toInt(at(pr, 1));
                    bool on = (mask_ & (1 << i)) != 0;
                    pickRow(at(pr, 2), on ? "chosen" : "", on, on || bitCount(mask_) < maxProps_, "",
                            [this, i, on] { mask_ = on ? (mask_ & ~(1 << i)) : (mask_ | (1 << i)); });
                }
                break;
            default: break;
        }
        ui.endScroll();
        pickH_ = y + off - view.y;
        if (picker_ == Pick::STONES) {   // how many
            float fy = view.bottom() + 4 * dp, fx = in.x;
            fx += textMid(ui, "How many:", fx, fy + 19 * dp, 12, col::text) + 10 * dp;
            if (signButton(ui, {fx, fy, 46 * dp, 38 * dp}, false, "ui_button_steel")) stones_ = std::max(0, stones_ - 1);
            textMid(ui, std::to_string(stones_), fx + 46 * dp + 25 * dp, fy + 19 * dp, 15, col::goldLight, Align::CENTER);
            if (signButton(ui, {fx + 96 * dp, fy, 46 * dp, 38 * dp}, true, "ui_button_steel")) stones_ = std::min(maxStones_, stones_ + 1);
        }
        if (chosen) chosen();
    }

    // What's on the anvil. blueprint and metal: -1 until placed.
    int technique_ = 0, blueprint_ = -1, metal_ = -1, stone_ = 0, stones_ = 0, mask_ = 0, weight_ = 1;   // weight: armour 0 light .. 2 heavy
    std::vector<Row> rows_;
    int maxProps_ = 1, maxStones_ = 1;
    bool showingResult_ = false, started_ = false, away_ = false;
    std::string note_, header_;
    Box boxes_[5] = {{"WHAT TO MAKE", "icon_sword", nullptr}, {"TECHNIQUE", "icon_component", "technique"}, {"METAL", "icon_ingot", "bar_iron"},
                     {"MANA STONES", "icon_stone", "stone_common"}, {"PROPERTIES", "icon_component", "properties"}};
    // Over the anvil.
    bool stageShown_ = false, ok_ = false, flawedResult_ = false;
    int lucky_ = 0;
    std::string stageTitle_, stageSub_, stageHeading_, stageIcon_, costLine_, noteLine_, hint_;
    std::vector<Range> ranges_;
    double now_ = 0, madeAt_ = -10, kitAt_ = 0;
    SmithPanel smith_;
    Burst fx_;
    Anvil anvil_;
    Pick picker_ = Pick::NONE;
    int pickGen_ = 0;
    float pickH_ = 0, stageH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeForge() { return std::make_unique<Forge>(); }

}  // namespace ui
