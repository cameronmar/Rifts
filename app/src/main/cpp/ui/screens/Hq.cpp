// The HQ's command table (HoloTable.kt + fortress_hq_ui.xml + MainActivity.setupHQ / selectHqStation): Sanctum
// Prime's holo projector in the middle of the art (hq_table.jpg, 1376x768) with its stations floating round the
// rim, nearer ones bigger, each joined to the core by a line of light with pulses running out along it. Picking
// a station lights it, projects its icon large in the beam, and shows its panel on the right with the station's
// action. Along the bottom, the dock: the player's own screens as a row of holo plates.
#include "../Screens.h"

#include "Renderer.h"
#include "Tutorial.h"

#include <algorithm>
#include <cmath>

namespace ui {

namespace {

constexpr float ART_W = 1376, ART_H = 768;
// The projector's core and the ring the stations stand on, in art pixels (with the dock: higher and flatter).
constexpr float CORE_X = 686, CORE_Y = 378, RING_X = 470, DOCK_RING_Y = 172, DOCK_RING_CY = 392;
constexpr float DOCK_H_DP = 58;

float decelerate(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t); }
float overshoot(float t, float k) { t = std::clamp(t, 0.0f, 1.0f) - 1; return t * t * ((k + 1) * t + k) + 1; }

// A line of light: square dots along it (the canvas draws only upright quads).
void lightLine(Ui& ui, float x0, float y0, float x1, float y1, float width, Color c) {
    float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
    float step = std::max(1.0f, width * 0.9f);
    int n = (int) (len / step);
    for (int i = 0; i <= n; i++) {
        float t = n ? (float) i / n : 0;
        ui.c.fill({x0 + dx * t - width * 0.5f, y0 + dy * t - width * 0.5f, width, width}, c);
    }
}

std::string hqText(const std::string& raw) {
    // The station texts predate the panel: drop their "--- TITLE ---" lines and "[TAP TO ...]" prompts.
    std::string out, line;
    auto keep = [&](const std::string& l) {
        size_t a = l.find_first_not_of(" \t");
        std::string t = a == std::string::npos ? "" : l.substr(a);
        if (t.rfind("---", 0) == 0 || t.rfind("[TAP", 0) == 0) return;
        out += l + "\n";
    };
    for (char ch : raw) { if (ch == '\n') { keep(line); line.clear(); } else line += ch; }
    keep(line);
    size_t b = out.find_first_not_of(" \n\t"), e = out.find_last_not_of(" \n\t");
    return b == std::string::npos ? "" : out.substr(b, e - b + 1);
}

struct Station { const char* id; const char* title; const char* icon; };
const Station kStations[] = {
    {"territories", "Territories", "hq_icon_territories"}, {"research", "Research", "hq_icon_research"},
    {"dungeons", "Dungeons", "hq_icon_dungeons"}, {"board", "Daily Board", "hq_icon_board"},
    {"rank", "Rank", "hq_icon_rank"}, {"missions", "Missions", "hq_icon_missions"}, {"guild", "Guild", "hq_icon_guild"}};

class Hq : public Screen {
public:
    const char* name() const override { return "hq"; }

    void draw(Ui& ui, Shell& sh) override {
        if (sh.time - lastDraw_ > 0.25) open(sh);   // on open, and back on top
        lastDraw_ = sh.time;
        if (sh.time >= nextQuery_) query(sh);
        float t = (float) (sh.time - openedAt_);
        float W = (float) ui.width(), H = (float) ui.height(), d = ui.s;

        // The art fills the height, centred in the space left of the station panel (the room's sides may crop).
        ui.c.fill({0, 0, W, H}, Color::hex(0xFF07080C));
        float area = W - 316 * d;
        float k = std::max(H / ART_H, area / ART_W * 0.92f);
        float ox = (area - ART_W * k) / 2, oy = (H - ART_H * k) / 2 + 18 * d;
        ui.c.image(ui.tex("ui/kit/hq_table.jpg"), {ox, oy, ART_W * k, ART_H * k});
        auto ax = [&](float x) { return ox + x * k; };
        auto ay = [&](float y) { return oy + y * k; };

        // Stations round the ring, the first nearest (front and centre); nearer (lower) ones bigger.
        size_t n = shown_.size();
        struct Spot { Rect card; float depth, lx, ly; size_t i; };
        std::vector<Spot> spots;
        float cardHalf = 176 * 1.12f / 2;
        float rx = std::min(RING_X, std::max((std::min(ax(CORE_X), area - ax(CORE_X)) / k - cardHalf - 6), RING_X * 0.6f));
        for (size_t i = 0; i < n; i++) {
            float a = (float) (M_PI / 2 + i * 2 * M_PI / n);
            float depth = 0.82f + 0.3f * (sinf(a) + 1) / 2;
            float x = ax(CORE_X + rx * cosf(a)), y = ay(DOCK_RING_CY + DOCK_RING_Y * sinf(a));
            float w = 176 * k * depth, h = 150 * k * depth;
            spots.push_back({{x - w / 2, y - h, w, h}, depth, x, y - h * 0.45f, i});
        }

        // The lines of light from the core, two pulses running out along each.
        float cx = ax(CORE_X), cy = ay(CORE_Y);
        for (auto& s : spots) {
            bool on = shown_[s.i]->id == selected_;
            lightLine(ui, cx, cy, s.lx, s.ly, 6 * d, Color{60, 170, 255, 34});
            lightLine(ui, cx, cy, s.lx, s.ly, 1.6f * d, Color{90, 200, 255, (uint8_t) (on ? 255 : 150)});
            for (int p = 0; p < 2; p++) {
                float u = std::fmod(t * (on ? 0.9f : 0.45f) + s.i * 0.13f + p * 0.5f, 1.0f);
                float r = (on ? 3.2f : 2.2f) * d * 2.6f;
                ui.c.imageFit(ui.tex("ui_gem_blue"), Rect::centered(cx + (s.lx - cx) * u, cy + (s.ly - cy) * u, r, r),
                              Color{220, 245, 255, (uint8_t) (255 * (1 - u))});
            }
        }

        // The projected icon in the beam above the core.
        if (const Station* st = station(selected_)) {
            float bt = (float) (sh.time - selectedAt_) / 0.32f;
            float sx = 0.3f + 0.7f * overshoot(bt, 1.4f), sy = 0.05f + 0.95f * overshoot(bt, 1.4f);
            float a = 0.92f * std::clamp(bt, 0.0f, 1.0f);
            float bw = 210 * k, foot = cy - bw * 0.05f + sinf(t * 2.2f) * 4 * d;
            ui.c.imageFit(ui.tex(st->icon), {cx - bw * sx / 2, foot - bw * sy, bw * sx, bw * sy}, Color{255, 255, 255, (uint8_t) (255 * a)});
        }

        // The station cards, back to front; the front-most under the pointer takes a click.
        std::vector<Spot> order = spots;
        std::stable_sort(order.begin(), order.end(), [](const Spot& a, const Spot& b) { return a.depth < b.depth; });
        int hit = -1;
        for (auto it = order.rbegin(); it != order.rend(); ++it) if (it->card.has(ui.in.mx, ui.in.my)) { hit = (int) it->i; break; }
        if (hit >= 0) ui.hovered(spots[hit].card);   // (marks the pointer as over a widget)
        for (auto& s : order) {
            const Station* st = shown_[s.i];
            bool on = st->id == selected_;
            float& sc = scale_[st->id];
            sc += ((on ? 1.12f : 1.0f) - sc) * std::min(1.0f, sh.dt * 12);
            float rise = decelerate((t - 0.05f * s.i) / 0.3f);   // rising out of the table on open
            float bob = sinf(t * 1.6f + s.i * 0.9f) * 3 * d;
            bool flick = (((int) (t * 30) + (int) s.i * 37) % 97) == 0;
            float alpha = (on ? 1.0f : 0.86f) * (flick ? 0.55f : 1.0f) * (hit == (int) s.i && !on ? 1.0f / 0.86f : 1.0f);
            Rect c = s.card;
            float w = c.w * sc, h = c.h * sc * std::max(0.05f, rise);
            Rect r{c.cx() - w / 2, c.bottom() - h + bob, w, h};
            float labelDp = 9 * sc;
            std::string label = st->title; for (auto& ch : label) ch = (char) toupper((unsigned char) ch);
            float pw = ui.textWidth(label, labelDp) + 12 * d, ph = ui.lineH(labelDp) + 4 * d;
            Rect plate{r.cx() - pw / 2, r.bottom() - ph, pw, ph};
            Rect icon{r.x, r.y, r.w, r.h - ph + 4 * d};
            Color a{255, 255, 255, (uint8_t) (255 * std::min(1.0f, alpha))};
            ui.c.imageFit(ui.tex(st->icon), icon, a);
            ui.panel(plate, on ? "ui_box_holo_lit" : "ui_box_holo", a);
            ui.text(label, plate.cx(), plate.cy() - ui.lineH(labelDp) * 0.45f, labelDp, Color{226, 236, 244, a.a}, Align::CENTER);
            if (hit == (int) s.i && ui.clicked(c)) select(sh, st->id);
        }

        drawDock(ui, sh, t);
        if (drawPanel(ui, sh)) return;
        drawHeader(ui, sh);
    }

private:
    const Station* station(const std::string& id) const {
        for (auto& s : kStations) if (id == s.id) return &s;
        return nullptr;
    }
    bool has(Shell& sh, int bit) const { return sh.savesOff || (sh.r.hudUnlocks() & bit) != 0; }
    // A station is on the table once the story has brought it in (Tutorial.h's HudUnlock).
    bool stationOpen(Shell& sh, const std::string& id) const {
        if (id == "rank") return true;
        if (id == "dungeons") return has(sh, HudUnlock::DUNGEONS);
        return has(sh, HudUnlock::COMMAND);
    }

    void open(Shell& sh) {
        openedAt_ = sh.time;
        shown_.clear();
        for (auto& s : kStations) if (stationOpen(sh, s.id)) shown_.push_back(&s);
        bool still = false;
        for (auto* s : shown_) if (selected_ == s->id) still = true;
        // The table opens on a station, its panel up and its icon in the beam.
        if (!still) { selected_.clear(); if (!shown_.empty()) select(sh, shown_[0]->id); }
        query(sh);
    }

    void select(Shell& sh, const std::string& id) {
        if (selected_ != id) { selectedAt_ = sh.time; if (selected_.empty()) panelAt_ = sh.time; }
        selected_ = id;
        query(sh);
    }

    // The header's gold and the panel's words, re-read a few times a second.
    void query(Shell& sh) {
        nextQuery_ = sh.time + 0.25;
        gold_ = sh.r.getPlayerGold();
        const std::string& id = selected_;
        action_.clear();
        if (id == "territories") {
            content_ = "The campaign map: every territory of the season, who holds it, and what is known of it.\n\nScout, pledge, hire troops and take ground from the Broker, then hold it against his counterattacks. The two strength counters show where the war stands.";
            action_ = "OPEN THE MAP";
        } else if (id == "research") {
            content_ = "The Research Hall's studies: the Forge, Casting and the network.\n\nEach study takes gold and real time, and its researchers draw a daily wage. Unpaid, they stop and keep their progress.";
            action_ = "OPEN THE HALL";
        } else if (id == "dungeons") {
            content_ = "Each act's dungeon, ten stages deep. Clear a stage to open the next; stage 5 ends with its captain, stage 10 with its boss. Clear all ten for Hard.\n\nStars for clearing, for never dropping below half health, and for beating par.";
            if (sh.r.isRankTrialUnlocked()) content_ += "\n\nYour order has called you to trial: stages back to back until you reach the score your rank demands.";
            action_ = "OPEN DUNGEONS";
        } else if (id == "board") {
            content_ = "The daily and weekly tasks, and the chests they fill.\n\nCome back day after day for a streak and better chests.";
            action_ = "OPEN THE BOARD";
        } else if (id == "guild") {
            std::string guild = sh.r.getGuildName();
            if (guild.empty()) {
                content_ = "You stand with no guild.\n\nGuilds share research, raid together and lend their members standing in the Order.";
                action_ = "JOIN A GUILD";
            } else {
                content_ = "Guild: " + guild + "\nYour title: " + sh.r.getGuildTitleName() +
                           "\n\nLeader: +5% all stats\nWarrior: +3% attack and defence\nAdmin: +20% passive income\n\nResearch, raids and the battle royale open as the guild grows.";
            }
        } else if (id == "missions") {
            content_ = hqText(sh.r.getMissionsInfoText());
            action_ = "DISPATCH MISSION";
        } else if (id == "rank") {
            content_ = hqText(sh.r.getRankInfoText());
            action_ = "QUARTERMASTER";
        } else content_.clear();
    }

    void act(Shell& sh) {
        const std::string& id = selected_;
        if (id == "territories") sh.push(makeTerritory());
        else if (id == "research") sh.push(makeResearch());
        else if (id == "dungeons") sh.push(makeDungeons(false));
        else if (id == "board") sh.push(makeBoard());
        else if (id == "guild") sh.r.joinTestGuild();
        else if (id == "missions") sh.r.dispatchFirstMission();
        else if (id == "rank") sh.push(makeShop(0));
        query(sh);
    }

    // SANCTUM PRIME along the top (header_banner), the gold, CLOSE.
    void drawHeader(Ui& ui, Shell& sh) {
        float W = (float) ui.width();
        Rect r{ui.dp(10), ui.dp(10), W - ui.dp(20), ui.dp(54)};
        ui.panel(r, "ui_title_plaque");
        Rect pc = ui.content(r, "ui_title_plaque");
        float x = std::max(pc.x, r.x + ui.dp(18)) + ui.dp(6);
        float tw = ui.textShadow("SANCTUM PRIME", x, r.cy() - ui.lineH(20) * 0.45f, 20, col::gold);
        Rect close{std::min(pc.right(), r.right() - ui.dp(12)) - ui.dp(110), r.cy() - ui.dp(20), ui.dp(110), ui.dp(40)};
        std::string gold = "Gold: " + std::to_string(gold_);
        float gw = ui.text(gold, close.x - ui.dp(14), r.cy() - ui.lineH(13) * 0.45f, 13, col::goldLight, Align::RIGHT);
        float sx = x + tw + ui.dp(14);
        if (close.x - ui.dp(28) - gw - sx > ui.dp(40))
            ui.text("Warden Command", sx, r.cy() - ui.lineH(12) * 0.45f, 12, col::textDim);
        ButtonStyle st = steelButton(); st.textSize = 14;
        if (ui.button(close, "CLOSE", st)) sh.closeAll();
    }

    // The station's panel on the right: its title, what it is, and its action. True if the screen changed.
    bool drawPanel(Ui& ui, Shell& sh) {
        const Station* st = station(selected_);
        if (!st) return false;
        float W = (float) ui.width(), H = (float) ui.height();
        float a = std::clamp((float) (sh.time - panelAt_) / 0.22f, 0.0f, 1.0f);
        float slide = (1 - a) * ui.dp(60);
        Rect p{W - ui.dp(10) - ui.dp(300) + slide, ui.dp(76), ui.dp(300), H - ui.dp(76) - ui.dp(70)};
        Color tint{255, 255, 255, (uint8_t) (255 * a)};
        ui.panel(p, "ui_panel_small", tint);
        Rect in = p.inset(ui.dp(14));
        std::string title = st->title; for (auto& ch : title) ch = (char) toupper((unsigned char) ch);
        ui.textShadow(title, in.x, in.y, 17, col::goldLight.alpha(a));
        float bh = action_.empty() ? 0 : ui.dp(46) + ui.dp(8);
        Rect body{in.x, in.y + ui.lineH(17) + ui.dp(8), in.w, in.h - ui.lineH(17) - ui.dp(8) - bh};
        float size = 13, lh = ui.lineH(size) + ui.dp(3);   // lineSpacingExtra 3dp
        auto lines = ui.font.wrap(content_, ui.dp(size), body.w - ui.dp(8));
        float off = ui.beginScroll("hq_panel_" + selected_, body, lines.size() * lh);
        float y = body.y - off;
        for (auto& l : lines) { ui.text(l, body.x, y, size, col::text.alpha(a)); y += lh; }
        ui.endScroll();
        if (!action_.empty()) {
            ButtonStyle bs = smallGold(); bs.text = col::text; bs.textSize = 14;
            if (ui.button({in.x, in.bottom() - ui.dp(46), in.w, ui.dp(46)}, action_, bs)) { act(sh); return true; }
        }
        return false;
    }

    // The dock: the player's own screens, opened at a click (the lion's menu, on the table).
    void drawDock(Ui& ui, Shell& sh, float t) {
        struct Dock { const char* id; const char* title; const char* icon; bool shown; };
        Dock items[] = {
            {"character", "Character", "lion_icon_character", true}, {"inventory", "Inventory", "lion_icon_inventory", true},
            {"skills", "Skills", "lion_icon_skills", true}, {"forge", "Forge", "lion_icon_forge", has(sh, HudUnlock::FORGE)},
            {"quests", "Quests", "lion_icon_quests", true}, {"settlement", "Settlement", "lion_icon_hq", has(sh, HudUnlock::SETTLEMENT)},
            {"portal", "Portal", "lion_icon_portal", sh.r.pcHud_.canPortal}, {"pause", "Game Menu", "lion_icon_menu", true}};
        std::vector<Dock*> shown;
        for (auto& d : items) if (d.shown) shown.push_back(&d);
        float W = (float) ui.width(), H = (float) ui.height();
        float k = decelerate(t / 0.26f);
        Rect row{ui.dp(10), H - ui.dp(6) - ui.dp(DOCK_H_DP) + (1 - k) * ui.dp(30), W - ui.dp(20), ui.dp(DOCK_H_DP)};
        // (the station panel stands above the dock's right end)
        float cw = row.w / shown.size();
        Color a{255, 255, 255, (uint8_t) (255 * k)};
        for (size_t i = 0; i < shown.size(); i++) {
            Rect c{row.x + i * cw + ui.dp(3), row.y, cw - ui.dp(6), row.h};
            bool held = ui.in.down && ui.hovered(c);
            Rect cc = held ? Rect::centered(c.cx(), c.cy(), c.w * 0.94f, c.h * 0.94f) : c;
            ui.panel(cc, held ? "ui_box_holo_lit" : "ui_box_holo", ui.hovered(c) ? a : Color{235, 245, 255, a.a});
            std::string label = shown[i]->title; for (auto& ch : label) ch = (char) toupper((unsigned char) ch);
            float lh = ui.lineH(8);
            ui.c.imageFit(ui.tex(shown[i]->icon), {cc.x, cc.y + ui.dp(3), cc.w, cc.h - ui.dp(5) - lh}, a);
            ui.text(label, cc.cx(), cc.bottom() - ui.dp(2) - lh, 8, Color{226, 236, 244, a.a}, Align::CENTER);
            if (ui.clicked(c)) { dock(sh, shown[i]->id); return; }
        }
    }

    void dock(Shell& sh, const std::string& id) {
        if (id == "character") { sh.closeAll(); sh.push(makeCharacter()); }
        else if (id == "inventory") { sh.closeAll(); sh.push(makeInventory()); }
        else if (id == "skills") { sh.closeAll(); sh.push(makeSkills()); }
        else if (id == "forge") { sh.closeAll(); sh.push(makeSmithy()); }
        else if (id == "quests") sh.push(makeJournal());   // back comes to the table
        else if (id == "pause") { sh.closeAll(); sh.push(makePause()); }
        else if (id == "portal") { sh.r.enterStage(1); sh.closeAll(); }
        else if (id == "settlement") {
            // The phone goes up into the town view; the PC has no town view yet: the trip there.
            std::string why = sh.r.townViewAvailable() ? "" : sh.r.travelToSettlement();
            if (!why.empty()) { sh.toast(why); return; }
            sh.closeAll();
            sh.toast("Your settlement. Walk up to a plot and press E to build.");
        }
    }

    std::vector<const Station*> shown_;
    std::string selected_, content_, action_;
    std::map<std::string, float> scale_;
    int gold_ = 0;
    double lastDraw_ = -10, nextQuery_ = 0, openedAt_ = 0, selectedAt_ = 0, panelAt_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeHq() { return std::make_unique<Hq>(); }

}  // namespace ui
