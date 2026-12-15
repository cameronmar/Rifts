// The Enemy Cards screen (EnemyCardsScreen.kt): each listed enemy at a chosen class and level, with what the
// player's blows do to it and what its blows do to the player. The rows are Renderer::enemyCardRows's, made
// here (that one returns a Java array, and is Android only): name|blurb|health|damage|defense|xp|attacks
// with|hit|heavy|hits to kill|it hits|hits to fall|resists|boss|race (its portrait: icons/enemies, tools/ui/enemy_portraits.py).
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
        rows.push_back((race.boss ? race.name : race.name + " " + EnemyCards::className(mc)) + "|" + race.blurb + "|" + nums + "|" + resists + "|" + (race.boss ? "1" : "0") + "|" + race.name);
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
        Rect bar{page.x, ty, page.w + ui.dp(8), ui.dp(40)}, closeB = ui.backRect(bar);
        Rect plus{closeB.x - ui.dp(16) - ui.dp(44), ty, ui.dp(44), ui.dp(40)};
        Rect lvl{plus.x - ui.dp(4) - ui.dp(84), ty, ui.dp(84), ui.dp(40)};
        Rect minus{lvl.x - ui.dp(4) - ui.dp(44), ty, ui.dp(44), ui.dp(40)};
        if (signButton(ui, minus, false)) { level_ = std::max(1, level_ - 1); dirty_ = true; }
        ui.text("Level " + std::to_string(level_), lvl.cx(), lvl.cy() - ui.lineH(15) * 0.42f, 15, col::gold, Align::CENTER);
        if (signButton(ui, plus, true)) { level_++; dirty_ = true; }
        if (ui.backButton(bar)) { sh.pop(); return; }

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
            if (f.size() < 15) continue;
            // The name and what it's like; then its numbers in columns that line up from card to card:
            // what it is on the left, what your blows and its own come to on the right.
            struct Cell { std::string label, value, note; float share; Color c; };
            const Cell cells[6] = {{"Health", f[2], "", 0.13f, col::text}, {"Attack", f[3], f[6], 0.14f, col::text}, {"Defence", f[4], "", 0.13f, col::text},
                                   {"XP", f[5], "", 0.10f, col::text},
                                   {"You hit for", f[7], "heavy " + f[8] + "  \xC2\xB7  " + f[9] + (f[9] == "1" ? " hit" : " hits") + " to kill", 0.27f, col::goldLight},
                                   {"It hits you for", f[10], f[11] + (f[11] == "1" ? " hit" : " hits") + " to fall", 0.23f, Color::hex(0xFFFF9A86)}};
            float pad = ui.dp(14), face = ui.dp(64), left = pad + face + ui.dp(2), inner = w - left - pad;   // (its portrait down the left)
            float spellH = f[12].empty() ? 0 : ui.font.wrap("Spell damage: " + f[12], ui.dp(11), inner).size() * ui.lineH(11) + ui.dp(3);
            float h = ui.dp(8) + ui.lineH(14) + ui.dp(5) + ui.lineH(10) + ui.lineH(16) + spellH + ui.dp(8);
            h = std::max(h, face + ui.dp(14));
            Rect card{list.x, y, w, h};
            ui.panel(card, "ui_box");
            {
                Rect pr{card.x + ui.dp(8), card.cy() - face * 0.5f, face, face};
                std::string slug;
                for (char ch : f[14]) slug += ch == ' ' ? '_' : (char) tolower((unsigned char) ch);
                ui.panel(pr, "ui_slot_small");
                const Texture& art = ui.tex("icons/enemies/" + slug + ".png");
                if (art.ok()) ui.c.image(art, pr.inset(ui.dp(4)));
                else ui.c.imageFit(ui.tex("ui_skull"), pr.inset(ui.dp(14)));
            }
            float cy = card.y + ui.dp(8);
            float nw = ui.text(f[0], card.x + left, cy, 14, col::gold);
            if (f[13] == "1") {   // a boss is as strong whatever class is picked: say so, or its numbers look wrong beside the others
                float bw = ui.textWidth("BOSS", 10) + ui.dp(8);
                ui.keyChip("BOSS", card.x + left + nw + ui.dp(8) + bw * 0.5f, cy + ui.lineH(14) * 0.46f, 10, Color::hex(0xFFFF9A86));
                nw += bw + ui.dp(8);
            }
            if (!f[1].empty()) {
                std::string about = f[1];
                float room = card.right() - pad - (card.x + left + nw + ui.dp(12));
                while (about.size() > 4 && ui.textWidth(about, 11) > room) about = about.substr(0, about.size() - 4) + "...";
                ui.text(about, card.x + left + nw + ui.dp(12), cy + ui.dp(3), 11, col::textDim);
            }
            cy += ui.lineH(14) + ui.dp(5);
            float cx = card.x + left;
            for (auto& cell : cells) {
                ui.text(cell.label, cx, cy, 10, col::textDim);
                Ui::Prose plain(ui);
                float vw = ui.text(cell.value, cx, cy + ui.lineH(10), 15, cell.c);
                if (!cell.note.empty()) {
                    float room = inner * cell.share - vw - ui.dp(12), full = ui.textWidth(cell.note, 11);   // (large text: it shrinks to its column)
                    float nx = cx + vw + ui.dp(6), k = full > room ? std::max(0.7f, room / full) : 1.0f;
                    ui.c.text(ui.font, cell.note, nx, cy + ui.lineH(10) + ui.dp(4) + (1 - k) * ui.lineH(11) * 0.8f, ui.dp(11) * k, col::textDim);
                }
                cx += inner * cell.share;
            }
            cy += ui.lineH(10) + ui.lineH(16);
            if (spellH > 0) ui.textBox("Spell damage: " + f[12], {card.x + left, cy + ui.dp(3), inner, 0}, 11, col::textDim);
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
