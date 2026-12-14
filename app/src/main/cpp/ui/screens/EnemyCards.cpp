// The Enemy Cards screen (EnemyCardsScreen.kt): each listed enemy at a chosen class and level, with what the
// player's blows do to it and what its blows do to the player. The rows are Renderer::enemyCardRows's, made
// here (that one returns a Java array, and is Android only): name|blurb|health|damage|defense|xp|attacks
// with|hit|heavy|hits to kill|it hits|hits to fall|resists.
#include "../Screens.h"

#include "EnemyCards.h"
#include "Renderer.h"

#include <cmath>
#include <cstdio>

namespace ui {

namespace {

// Simulation's blow sums are protected: reached through a member pointer taken in a class derived from it
// (never made), as Renderer::enemyCardRows calls them.
struct BlowMath : Renderer {
    static float hit(Renderer& r, float defense, int move) { return (r.*(&BlowMath::playerBlowOn))(defense, move); }
    static float taken(Renderer& r, float damage) { return (r.*(&BlowMath::blowOnPlayer))(damage); }
};
constexpr int kHeavy = 3;   // SimShared.h kHeavyMove

std::vector<std::string> cardRows(Renderer& r, int level, int enemyClass) {
    std::vector<std::string> rows;
    Character* player = r.playerForDebug();
    if (!player) return rows;
    MonsterClass mc = (MonsterClass) std::clamp(enemyClass, 0, EnemyCards::kClassCount - 1);
    for (int k = 0; k < EnemyCards::kRaceCount; k++) {
        const auto& race = EnemyCards::race((MonsterRace) k);
        if (!race.show) continue;
        auto card = EnemyCards::stats((MonsterRace) k, mc, level);
        float hit = BlowMath::hit(r, card.defense, 0), heavy = BlowMath::hit(r, card.defense, kHeavy), taken = BlowMath::taken(r, card.damage);
        std::string resists;
        for (int e = 0; e < (int) Element::NONE; e++) {
            float v = race.resist[e] + card.resistAll;
            if (std::fabs(v) < 0.001f) continue;
            char one[40];
            snprintf(one, sizeof one, "%s%s %+d%%", resists.empty() ? "" : ", ", EnemyCards::elementName((Element) e), (int) std::round(-v * 100.0f));
            resists += one;
        }
        char nums[160];
        snprintf(nums, sizeof nums, "%d|%d|%d|%d|%s|%d|%d|%d|%d|%d", (int) card.health, (int) std::round(card.damage), (int) std::round(card.defense), (int) card.xp,
                 EnemyCards::elementName(race.attack), (int) std::round(hit), (int) std::round(heavy), (int) std::ceil(card.health / std::max(hit, 1.0f)),
                 (int) std::round(taken), (int) std::ceil(player->getMaxHealth() / std::max(taken, 1.0f)));
        rows.push_back((race.boss ? race.name : race.name + " " + EnemyCards::className(mc)) + "|" + race.blurb + "|" + nums + "|" + resists);
    }
    return rows;
}

std::vector<std::string> splitBar(const std::string& s) {
    std::vector<std::string> out;
    size_t a = 0;
    while (true) {
        size_t b = s.find('|', a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

class EnemyCardsScreen : public Screen {
public:
    EnemyCardsScreen(int level, int enemyClass) : level_(std::max(1, level)), class_(std::clamp(enemyClass, 0, 4)) {}
    const char* name() const override { return "cards"; }

    void draw(Ui& ui, Shell& sh) override {
        if (dirty_) { rows_ = cardRows(sh.r, level_, class_); dirty_ = false; }
        ui.backdrop();
        float W = (float) ui.width(), H = (float) ui.height();
        float side = std::max(ui.dp(20), std::min(ui.dp(70), (W - ui.dp(720)) * 0.5f));
        Rect page{side, ui.dp(12), W - 2 * side, H - ui.dp(22)};

        // The top: the title, the level with - and +, CLOSE.
        float ty = page.y;
        ui.textShadow("ENEMY CARDS", page.x, ty + ui.dp(20) - ui.lineH(18) * 0.5f, 18, col::gold);
        Rect closeB{page.right() - ui.dp(90), ty, ui.dp(90), ui.dp(40)};
        Rect plus{closeB.x - ui.dp(16) - ui.dp(44), ty, ui.dp(44), ui.dp(40)};
        Rect lvl{plus.x - ui.dp(4) - ui.dp(84), ty, ui.dp(84), ui.dp(40)};
        Rect minus{lvl.x - ui.dp(4) - ui.dp(44), ty, ui.dp(44), ui.dp(40)};
        if (signButton(ui, minus, false)) { level_ = std::max(1, level_ - 1); dirty_ = true; }
        ui.text("Level " + std::to_string(level_), lvl.cx(), lvl.cy() - ui.lineH(15) * 0.42f, 15, col::gold, Align::CENTER);
        if (signButton(ui, plus, true)) { level_++; dirty_ = true; }
        ButtonStyle st = steelButton(); st.text = col::goldLight;
        if (ui.button(closeB, "CLOSE", st)) { sh.pop(); return; }

        // The classes.
        static const char* kClasses[5] = {"FOOT SOLDIER", "ELITE", "CAPTAIN", "COMMANDER", "GENERAL"};
        float tabsY = ty + ui.dp(46);
        float tw = page.w / 5;
        for (int i = 0; i < 5; i++) {
            ButtonStyle ts{i == class_ ? "ui_tab_gold" : "ui_tab_small", "ui_tab_small_pressed", col::goldLight, 11};
            if (ui.button({page.x + i * tw + ui.dp(2), tabsY, tw - ui.dp(4), ui.dp(36)}, kClasses[i], ts)) { class_ = i; dirty_ = true; }
        }

        // The cards.
        Rect list{page.x, tabsY + ui.dp(42), page.w, page.bottom() - tabsY - ui.dp(42)};
        float off = ui.beginScroll("enemy_cards", list, listH_);
        float y = list.y - off;
        float w = list.w - ui.dp(10);
        for (auto& row : rows_) {
            auto f = splitBar(row);
            if (f.size() < 13) continue;
            std::vector<std::pair<std::string, std::pair<float, Color>>> lines;
            if (!f[1].empty()) lines.push_back({f[1], {11, col::textDim}});
            lines.push_back({"Health " + f[2] + "   Attack " + f[3] + " (" + f[6] + ")   Defence " + f[4] + "   XP " + f[5], {12, col::text}});
            lines.push_back({"You hit for " + f[7] + ", heavy " + f[8] + "  -  about " + f[9] + " hits to kill", {12, col::goldLight}});
            lines.push_back({"It hits you for " + f[10] + "  -  about " + f[11] + " hits to fall", {12, col::goldLight}});
            if (!f[12].empty()) lines.push_back({"Spell damage: " + f[12], {11, col::textDim}});
            float tw2 = w - ui.dp(28);
            float h = ui.dp(8) + ui.lineH(14);
            for (auto& l : lines) h += ui.font.wrap(l.first, ui.dp(l.second.first), tw2).size() * ui.lineH(l.second.first);
            h += ui.dp(8);
            Rect card{list.x, y, w, h};
            ui.panel(card, "ui_box");
            float cy = card.y + ui.dp(8);
            ui.text(f[0], card.x + ui.dp(14), cy, 14, col::gold);
            cy += ui.lineH(14);
            for (auto& l : lines) cy += ui.textBox(l.first, {card.x + ui.dp(14), cy, tw2, 0}, l.second.first, l.second.second);
            y += h + ui.dp(6);
        }
        if (rows_.empty()) ui.text("No character yet.", list.cx(), list.y + ui.dp(20), 13, col::textDim, Align::CENTER);
        ui.endScroll();
        listH_ = y + off - list.y;
    }

private:
    bool signButton(Ui& ui, Rect r, bool plus) {
        bool held = !ui.blocked_ && ui.in.down && ui.hovered(r);
        ui.panel(r, held ? "ui_box_lit" : "ui_box", ui.hovered(r) ? Color{255, 245, 225, 255} : col::white);
        ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy(), ui.dp(16), ui.dp(16)));
        return ui.clicked(r);
    }

    int level_ = 1, class_ = 0;
    bool dirty_ = true;
    std::vector<std::string> rows_;
    float listH_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeEnemyCards(int level, int enemyClass) { return std::make_unique<EnemyCardsScreen>(level, enemyClass); }

}  // namespace ui
