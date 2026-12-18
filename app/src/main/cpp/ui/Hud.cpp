// The HUD (hud_overlay.xml, MainActivity.updateHUD, DamagePopupView, UltMeterView, ActionButton): drawn by
// the Shell under the screens. The PC's controls are keys, so the phone's touch buttons become key-marked
// sockets: the four skills (1-4), the attack (mouse / F), the ultimates (R, T).
#include "../EnemySkills.h"
#include "GearRanks.h"
#include "Shell.h"
#include "Screens.h"

#include <algorithm>
#include <cmath>

#include "Renderer.h"
#include "Tutorial.h"
#include "AndroidOut.h"

namespace ui {

namespace {
std::vector<std::string> splitBar(const std::string& s) {
    std::vector<std::string> out; std::string cur;
    for (char c : s) { if (c == '|') { out.push_back(cur); cur.clear(); } else cur += c; }
    out.push_back(cur);
    return out;
}
std::string skillSlug(const std::string& name) {
    std::string out; bool sep = false;
    for (char ch : name) {
        unsigned char c = (unsigned char) std::tolower((unsigned char) ch);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (sep && !out.empty()) out += '_'; out += (char) c; sep = false; }
        else sep = true;
    }
    return out;
}
}  // namespace

// The HUD's containers: each group of the HUD has its own box, laid out from the window's size, and draws only
// inside it, so no two groups can cover each other. checkHudBoxes logs any pair that overlaps (once a size);
// F4 outlines them.
struct HudBoxes {
    Rect status, quest, target, nav, menu, keys, combat, ults, interact, toast, lesson, conditions;
};

namespace {
void checkHudBoxes(const HudBoxes& b, int w, int h) {
    static int lastW = -1, lastH = -1;
    if (w == lastW && h == lastH) return;
    lastW = w; lastH = h;
    const std::pair<const char*, const Rect*> all[] = {{"status", &b.status}, {"quest", &b.quest}, {"target", &b.target},
        {"nav", &b.nav}, {"menu", &b.menu}, {"keys", &b.keys}, {"combat", &b.combat}, {"ults", &b.ults}, {"interact", &b.interact}, {"toast", &b.toast}, {"lesson", &b.lesson}, {"conditions", &b.conditions}};
    int n = 0;
    for (size_t i = 0; i < std::size(all); i++)
        for (size_t j = i + 1; j < std::size(all); j++) {
            const Rect &p = *all[i].second, &q = *all[j].second;
            if (p.w <= 0 || q.w <= 0) continue;
            if (p.x < q.right() && q.x < p.right() && p.y < q.bottom() && q.y < p.bottom()) {
                aout << "HUD: " << all[i].first << " and " << all[j].first << " overlap at " << w << "x" << h << std::endl;
                n++;
            }
        }
    if (!n) aout << "HUD: boxes clear at " << w << "x" << h << std::endl;
}
}  // namespace

void Shell::drawHud() {
    auto& p = r.pcHud_;
    const float W = (float) ui.width(), H = (float) ui.height();
    const int unlocks = r.hudUnlocks();
    auto has = [&](int bit) { return (unlocks & bit) != 0; };
    const float m = ui.dp(8), gap = ui.dp(6);
    HudBoxes bx;

    // ---------------------------------------------------------------- the boxes
    // Top left: the plate, at its art's own shape (no band stretched up and down, so the lion keeps its shape).
    const NinePatch& plateArt = ui.nine("ui_hud_plate");
    float plateH = ui.dp(96);
    float plateK = plateArt.ok() ? plateH / plateArt.tex.h : 1.0f;   // screen px per source px
    const float chipH = ui.lineH(11) + ui.dp(4);   // who you are, on its own strip under the plate (the scrollwork hid it)
    bx.status = {m, m, ui.dp(270), plateH + chipH};
    // Top right: the compass and the docked map; the menu keys under them, wrapping in the same width.
    float mapS = ui.dp(112), dialW = ui.dp(64);
    bx.nav = {W - m - mapS - gap - dialW, m, mapS + gap + dialW, mapS};
    struct Item { const char* icon; std::string label; int what; };
    std::vector<Item> items;
    bool menus = has(HudUnlock::MENU) || savesOff;
    // The quick keys only: the rest (forge, portal, settlement, the game menu) is in the lion's menu (the HQ dock).
    if (menus) items = {{"lion_icon_character", keys.label(Act::CHARACTER), 0}, {"lion_icon_inventory", keys.label(Act::INVENTORY), 1},
                        {"lion_icon_skills", keys.label(Act::SKILLS), 2}, {"lion_icon_quests", keys.label(Act::JOURNAL), 3}};
    float mw = ui.dp(40), mgap = ui.dp(4), mrowH = mw + ui.lineH(9);
    int perRow = std::max(1, (int) ((bx.nav.w + mgap) / (mw + mgap)));
    int rows = items.empty() ? 0 : ((int) items.size() + perRow - 1) / perRow;
    bx.menu = {bx.nav.x, bx.nav.bottom() + gap, bx.nav.w, rows * mrowH};
    // Bottom right: the attack and the skill arc round it.
    float sock = ui.dp(48), atk = ui.dp(78);
    Rect attack{W - m - ui.dp(10) - atk, H - m - ui.dp(10) - atk, atk, atk};
    // The arc's radius: clear of the attack button, and wide enough that sockets 30 degrees apart don't touch.
    float arc = std::max(atk * 0.5f + sock * 0.5f + ui.dp(10), (sock + ui.dp(6)) / (2.0f * std::sin(15.0f * 3.14159265f / 180.0f)));
    bx.combat = {attack.cx() - arc - sock * 0.5f, attack.cy() - arc - sock * 0.5f, 0, 0};
    bx.combat.w = W - m - bx.combat.x; bx.combat.h = H - m - bx.combat.y;
    // The flask to its left, on the bottom edge; the ultimates left of that.
    const float flaskW = has(HudUnlock::HEAL) ? sock + ui.dp(8) : 0.0f;
    Rect flask{bx.combat.x - gap - sock, H - m - ui.dp(10) - sock, sock, sock};
    bx.combat.x -= flaskW; bx.combat.w += flaskW;
    bx.ults = has(HudUnlock::ULTIMATE) ? Rect{bx.combat.x - gap - (2 * sock + ui.dp(8)), H - m - sock - ui.dp(10) - ui.lineH(10), 2 * sock + ui.dp(8), sock + ui.dp(10) + ui.lineH(10)}
                                       : Rect{bx.combat.x, H - m, 0, 0};
    // The key hints: one line over the combat box, as wide as the right column allows.
    bx.keys = {bx.menu.x, bx.combat.y - gap - ui.lineH(11) - ui.dp(4), W - m - bx.menu.x, ui.lineH(11) + ui.dp(4)};
    // Top centre: the target card, in what's left between the plate and the map.
    bx.target = {bx.status.right() + gap, m, bx.nav.x - gap - (bx.status.right() + gap), ui.dp(58)};
    // Under the target card, from the plate's edge: what's on you (drawn only while something is).
    bx.conditions = {bx.status.right() + gap, bx.target.bottom() + gap, bx.target.w, ui.lineH(11) + ui.dp(8)};
    // Left, under the plate: the quest line and its buttons, down to the E plate's row.
    // The bottom row, left of the ults: the lesson panel on the edge, what E does over it.
    float interactH = ui.dp(42), rowW = std::min(bx.ults.w > 0 ? bx.ults.x : bx.combat.x, bx.combat.x) - gap - m;
    bx.lesson = {m, H - m - ui.dp(64), rowW, ui.dp(64)};
    bx.interact = {m, bx.lesson.y - gap - interactH, rowW, interactH};
    bx.quest = {m, bx.status.bottom() + gap, std::min(ui.dp(330), bx.menu.x - gap - m), 0};
    // The toasts' row, over the E plate's (Ui::drawToast keeps them in it).
    bx.toast = {m, bx.interact.y - gap - ui.dp(70), bx.interact.w, ui.dp(70)};
    ui.toastArea = bx.toast;
    bx.quest.h = bx.toast.y - gap - bx.quest.y;
    checkHudBoxes(bx, (int) W, (int) H);
    // The lesson first: it says what beats this frame.
    drawLesson(bx.lesson, !talking() && !townOn_);

    // ---------------------------------------------------------------- status: the plate, level, bars
    // Danger first, under everything: the screen's edges redden below 30% health, beating faster as it falls,
    // and flash once for each blow taken.
    {
        static int hpWas = -1; static double hurtAt = -10;
        if (hpWas >= 0 && p.hp < hpWas) hurtAt = time;
        hpWas = p.hp;
        float f = p.hpMax > 0 ? (float) p.hp / p.hpMax : 1.0f;
        float low = f < 0.3f ? 0.45f + 0.55f * (0.3f - f) / 0.3f : 0.0f;
        static float beat = 0;
        beat += dt * (4.0f + 5.0f * low);
        if (beat > 6.2831853f) beat -= 6.2831853f;
        float a = low * (0.62f + 0.38f * std::sin(beat)) + 0.35f * std::clamp(1.0f - (float) (time - hurtAt) / 0.35f, 0.0f, 1.0f);
        if (a > 0.01f && !townOn_) {
            Color in = col::danger.alpha(0.63f * std::min(1.0f, a)), out = col::danger.alpha(0);
            float ex = W * 0.13f, ey = H * 0.17f;
            ui.c.gradient({0, 0, ex, H}, in, out, true); ui.c.gradient({W - ex, 0, ex, H}, out, in, true);
            ui.c.gradient({0, 0, W, ey}, in, out); ui.c.gradient({0, H - ey, W, ey}, out, in);
        }
    }
    {
        Rect plate = bx.status.top(plateH);
        ui.c.nine(plateArt, plate, plateK);
        Rect in{plate.x + plateArt.px0 * plateK, plate.y + plateArt.py0 * plateK,
                plate.w - (plateArt.px0 + plateArt.px1) * plateK, plate.h - (plateArt.py0 + plateArt.py1) * plateK};
        {
            std::string who = p.rank;
            if (!p.className.empty()) who += (who.empty() ? "" : "  \xC2\xB7  ") + p.className;
            std::string lv = "Level " + std::to_string(p.level);
            float lw = ui.textWidth(lv, 11), gw = who.empty() ? 0 : ui.dp(8);
            Rect chip{in.x - ui.dp(6), plate.bottom(), lw + gw + ui.textWidth(who, 11) + ui.dp(16), chipH};
            ui.c.fill(chip, Color{8, 9, 14, 190});
            float cy = chip.y + ui.dp(2);
            ui.text(lv, chip.x + ui.dp(8), cy, 11, col::gold);
            if (!who.empty()) ui.text(who, chip.x + ui.dp(8) + lw + gw, cy, 11, col::text);
        }
        float top = in.y + ui.lineH(11) + ui.dp(1);
        float bh = std::min(ui.dp(13), (in.bottom() - top - ui.dp(4)) / 3.0f);
        ui.bar({in.x, top, in.w, bh}, p.health / 100.0f, col::hp, std::to_string(p.hp) + " / " + std::to_string(p.hpMax));
        if (int w = r.wardShown(); w & 255) {   // the ward: a band in its colour over the health bar, as long as its share of full health
            static const Color kWard[5] = {{205, 205, 255, 170}, {255, 150, 60, 170}, {95, 175, 255, 170}, {200, 245, 225, 170}, {205, 165, 95, 170}};
            int el = (w >> 8) - 1;
            ui.c.fill({in.x + ui.dp(1), top + ui.dp(1), (in.w - ui.dp(2)) * std::min(1.0f, (w & 255) / 100.0f), bh * 0.45f}, kWard[el >= 0 && el < 4 ? el + 1 : 0]);
        }
        ui.bar({in.x, top + bh + ui.dp(2), in.w, bh}, p.mana / 100.0f, col::mp, std::to_string(p.mp) + " / " + std::to_string(p.mpMax));
        ui.bar({in.x, top + 2 * (bh + ui.dp(2)), in.w, bh}, p.stamina / 100.0f, col::sp, std::to_string(p.sp) + " / " + std::to_string(p.spMax));
        // The lion is the HQ button (the phone's btn_open_hq): the holo table once the menu is given, else the pause menu.
        Rect lion{plate.x, plate.y, plateArt.px0 * plateK, plate.h};
        if (ui.clicked(lion)) { if (has(HudUnlock::MENU)) push(makeHq()); else key(Key::MENU); return; }
    }

    // ---------------------------------------------------------------- what's on you: burning, a ward, an Aegis
    if (!townOn_ && !p.conditions.empty()) {
        Rect row = bx.conditions;
        float x = row.x, ic = row.h;
        for (auto& c : p.conditions) {
            char num[48] = "";
            if (c.bad && c.value < 0.5f) snprintf(num, sizeof num, "%ds", (int) std::ceil(c.left));
            else if (c.bad) snprintf(num, sizeof num, "-%d/s  %ds", std::max(1, (int) std::lround(c.value)), (int) std::ceil(c.left));
            else if (c.value > 0) snprintf(num, sizeof num, "%d", (int) std::lround(c.value));
            float w = ic + ui.dp(4) + ui.textWidth(c.name, 11) + (num[0] ? ui.dp(6) + ui.textWidth(num, 11) : 0) + ui.dp(8);
            if (x + w > row.right()) break;
            Rect chip{x, row.y, w, row.h};
            // Under three seconds left, it beats: nearly over.
            float k = c.bad && c.left < 3.0f ? 0.72f + 0.28f * std::sin((float) time * 9.0f) : 1.0f;
            ui.c.fill(chip, Color{8, 9, 14, 200});
            ui.c.fill({chip.x, chip.bottom() - ui.dp(2), chip.w, ui.dp(2)}, (c.bad ? col::hurt : col::up).alpha(k));
            ui.c.imageFit(ui.tex(c.icon), Rect{chip.x, chip.y, ic, ic}.inset(ui.dp(2)), col::white.alpha(k));
            float ty = chip.cy() - ui.lineH(11) * 0.46f, tx = chip.x + ic + ui.dp(4);
            tx += ui.text(c.name, tx, ty, 11, col::text) + ui.dp(6);
            if (num[0]) ui.text(num, tx, ty, 11, c.bad ? col::hurt : col::up);
            x += w + ui.dp(6);
        }
    }

    // ---------------------------------------------------------------- quest: the line, (!) / (?), QST and AUTO
    if (!townOn_) {   // (the town view is for building: the quest row steps aside, as on the phone)
        Rect box = bx.quest;
        float y = box.y;
        if (!p.objective.empty()) {
            std::string q = (p.questStatus == 1 ? "(!) " : p.questStatus == 2 ? "(?) " : "") + p.objective;
            auto lines = ui.font.wrap(q, ui.dp(12), box.w - ui.dp(24));
            int maxLines = std::max(1, (int) ((box.h - ui.dp(14) - ui.dp(44)) / ui.lineH(12)));
            if ((int) lines.size() > maxLines) lines.resize(maxLines);
            Rect qr{box.x, y, box.w, lines.size() * ui.lineH(12) + ui.dp(14)};
            ui.c.gradient(qr, Color{0, 0, 0, 150}, Color{0, 0, 0, 0}, true);
            float ty = qr.y + ui.dp(7);
            for (auto& l : lines) { ui.textShadow(l, qr.x + ui.dp(12), ty, 12, col::text); ty += ui.lineH(12); }
            y = qr.bottom();
        }
        if (time - savedMarkAt_ < 2.0) {
            ui.textShadow("Saved", box.x + ui.dp(12), y + ui.dp(2), 10, col::goldLight.alpha((float) std::clamp(2.0 - (time - savedMarkAt_), 0.0, 1.0)));
            y += ui.lineH(10) + ui.dp(2);
        }
        if (has(HudUnlock::QUESTS) && y + gap + ui.dp(38) <= box.bottom()) {
            Rect qst{box.x + ui.dp(4), y + gap, ui.dp(84), ui.dp(38)};
            Rect aut{qst.right() + ui.dp(6), qst.y, qst.w, qst.h};
            if (ui.button(qst, "QST  " + keys.label(Act::JOURNAL), smallGold())) key(Key::JOURNAL);
            bool on = r.autoTracking();
            if (ui.button(aut, on ? "AUTO ON" : "AUTO", smallGold())) {
                if (on) r.setAutoTrack(false);
                else if (r.hasAutoTarget()) r.setAutoTrack(true);
                else toast("No waypoint to follow. Track a quest in the journal.");
            }
        }
    }

    // ---------------------------------------------------------------- target: name, level, health; what you and it hit for
    auto card = splitBar(r.targetCard());
    if (card.size() >= 7 && bx.target.w > ui.dp(120)) {
        Rect tc = Rect::centered(bx.target.cx(), bx.target.cy(), std::min(ui.dp(300), bx.target.w), bx.target.h);
        ui.panel(tc, "ui_panel_small");
        ui.text(card[0] + "  Lv " + card[1], tc.cx(), tc.y + ui.dp(8), 12, card.size() > 7 && atoi(card[7].c_str()) > 0 ? rankColour(atoi(card[7].c_str())) : col::goldLight, Align::CENTER);
        ui.bar({tc.x + ui.dp(16), tc.y + ui.dp(26), tc.w - ui.dp(32), ui.dp(11)}, atoi(card[2].c_str()) / 100.0f, col::hp);
        if (card.size() > 8 && card[8] == "1") ui.c.imageFit(ui.tex("hud_target"), {tc.x + ui.dp(12), tc.y + ui.dp(5), ui.dp(18), ui.dp(18)});   // locked on
        ui.text((card.size() > 8 && card[8] == "1" ? "Locked on  \xC2\xB7  You hit " : "You hit ") + card[4] + ", heavy " + card[5] + "  \xC2\xB7  It hits " + card[6], tc.cx(), tc.y + ui.dp(40), 9, col::textDim, Align::CENTER);
        if (card.size() > 9 && !card[9].empty())   // a boss's line, under the card
            ui.textShadow(card[9], tc.cx(), tc.bottom() + ui.dp(4), 10, col::goldLight, Align::CENTER);
        if (r.canCallGuild()) {   // a guild call (Simulation::callGuild), once a boss fight
            Rect gb = Rect::centered(tc.cx(), tc.bottom() + ui.dp(34), ui.dp(150), ui.dp(30));
            if (ui.button(gb, "CALL THE GUILD", steelButton())) { sfx("blip"); toast(r.callGuildNow()); }
        }
    }
    // In the target's place on the town's ground: TOWN VIEW (WALK while up), and ROTATE beside it while up.
    else if (bx.target.w > ui.dp(120) && (townOn_ || (stack_.empty() && r.townViewAvailable()))) {
        float bw = std::min(ui.dp(120), (bx.target.w - gap) / 2), bh = ui.dp(38);
        float total = townOn_ ? bw * 2 + gap : bw;
        Rect tv{bx.target.cx() - total / 2, bx.target.y, bw, bh};
        if (ui.button(tv, townOn_ ? "WALK" : "TOWN VIEW", smallGold())) { setTownView(!townOn_); return; }
        if (townOn_ && ui.button({tv.right() + gap, tv.y, bw, bh}, "ROTATE", smallGold())) Renderer::townTurns_.fetch_add(1);
    }

    // ---------------------------------------------------------------- nav: the compass, the docked map (click or M: the full map)
    Rect mini{bx.nav.right() - mapS, bx.nav.y, mapS, mapS};
    drawMiniMap(ui, *this, mini);
    if (ui.clicked(mini)) key(Key::MAP);
    if (std::string k = keys.label(Act::MAP); !k.empty()) ui.keyChip(k, mini.right() - ui.dp(14), mini.bottom() - ui.dp(13), 10);
    {
        // QuestCompassView: the dial turned so its N is north, the needle eased to the bearing, how far under it;
        // with nothing to point at the dial dims and a steel stud sits on the hub.
        static float shown = 0.0f;
        auto cmp = r.compass();
        bool hasT = cmp.size() >= 3 && cmp[0] > 0.5f;
        float north = cmp.size() >= 5 ? cmp[4] : 0.0f;
        if (hasT) {
            float d = cmp[1] - shown;
            while (d > 180) d -= 360;
            while (d < -180) d += 360;
            // the phone's 0.5 a tick (10 a second), at any frame rate
            shown += std::fabs(d) > 90 ? d : d * (1.0f - std::pow(0.5f, std::min(dt, 0.1f) * 10.0f));
        }
        Rect box{bx.nav.x, bx.nav.y + ui.dp(4), dialW, bx.nav.h - ui.dp(4)};
        float rad = std::min(box.w, box.h - ui.dp(16)) / 2 - ui.dp(2);
        float cx = box.cx(), cy = box.y + rad + ui.dp(2);
        Color dim = hasT ? col::white : Color{255, 255, 255, 150};
        rotatedSprite(ui, ui.tex("hud_compass_dial"), cx, cy, 2 * rad, north, dim);
        float na = north * 3.14159265f / 180.0f, nr = rad - ui.dp(11);
        ui.textShadow("N", cx + std::sin(na) * nr, cy - std::cos(na) * nr - ui.lineH(9) * 0.45f, 9, col::goldLight, Align::CENTER);
        if (hasT) {
            rotatedSprite(ui, ui.tex("hud_compass_needle"), cx, cy, 2 * (rad - ui.dp(3)), shown, col::white);
            int mm = (int) std::lround(cmp[2]);
            char d[32];
            if (mm < 4) snprintf(d, sizeof d, "here");
            else if (mm >= 1000) snprintf(d, sizeof d, "%.1f km", mm / 1000.0f);
            else snprintf(d, sizeof d, "%d m", mm);
            ui.textShadow(d, cx, cy + rad + ui.dp(2), 10, col::text, Align::CENTER);
        } else {
            ui.c.imageFit(ui.tex("ui_stud_steel"), Rect::centered(cx, cy, ui.dp(7), ui.dp(7)), dim);
        }
    }

    // ---------------------------------------------------------------- damage numbers and the target's nameplate (in the world)
    float k = plat.sceneToWindow();
    auto pops = r.getDamagePopups();
    std::vector<Rect> said;   // where words already are: the next one steps up clear of them
    for (size_t i = 0; i + 4 < pops.size(); i += 5) {
        float x = pops[i] * k, y = pops[i + 1] * k, dmg = pops[i + 2], age = pops[i + 3];
        bool onPlayer = pops[i + 4] > 0.5f, crit = !onPlayer && pops[i + 4] > 0.1f && dmg >= 0;
        float alpha = std::clamp(1.0f - age * age, 0.0f, 1.0f);
        float pop = age < 0.15f ? 0.75f + age / 0.15f * 0.35f : 1.1f - (age - 0.15f) * 0.15f;
        const bool bang = dmg < -8.5f && dmg > -9.5f;   // a blow that can't be parried, coming (Renderer: -9)
        std::string t = bang ? "!" : dmg < -9.5f ? "+" + std::to_string((int) (-dmg - 10.0f)) : dmg < -4.5f ? "Perfect parry" : dmg < -3.5f ? "Guard broken" : dmg < -2.5f ? "Blocked" : dmg < -1.5f ? "Parried" : dmg < 0 ? "Dodged"
                                                                                                                : std::to_string(std::max(1, (int) dmg)) + (crit ? "!" : "");
        Color c = bang ? Color{255, 45, 35, 255} : dmg < -9.5f ? Color{120, 235, 130, 255} : dmg < 0 ? Color{170, 220, 255, 255} : onPlayer ? col::hurt : crit ? Color{255, 138, 42, 255} : Color{255, 214, 120, 255};
        // An enemy's skill (EnemySkills.h): its name as it winds up (-6.n), what it left on you (-7.n), or kept off (-8).
        bool skill = dmg < -5.5f && dmg > -8.5f;
        if (skill) {
            const auto& s = EnemySkills::def((int) std::lround((-dmg - std::floor(-dmg + 0.01f)) * 10.0f));
            t = dmg < -7.9f ? "Held off" : dmg < -6.9f ? std::string(s.does) + "!" : s.name;
            y = std::max(y, bx.conditions.bottom() + ui.lineH(18) * 0.8f);   // clear of the target's card and what's on you
            if (dmg >= -7.9f) c = {(uint8_t) (90 + 165 * s.r), (uint8_t) (90 + 165 * s.g), (uint8_t) (90 + 165 * s.b), 255};
        }
        float size = (bang ? 58.0f : skill ? 18.0f : dmg < 0 ? 15.0f : crit ? 28.0f : 20.0f) * pop;
        Rect at = Rect::centered(x, y - ui.lineH(size) * 0.3f, ui.textWidth(t, size) + ui.dp(4), ui.lineH(size) * 0.8f);
        for (int tries = 0; tries < 6; tries++) {
            const Rect* hit = nullptr;
            for (auto& o : said) if (at.x < o.right() && o.x < at.right() && at.y < o.bottom() && o.y < at.bottom()) { hit = &o; break; }
            if (!hit) break;
            at.y = hit->y - at.h - 1;
        }
        said.push_back(at);
        if (bang) for (float o : {-1.0f, 1.0f}) ui.c.text(ui.font, t, x + o * ui.dp(2), at.cy() - ui.lineH(size) * 0.5f, ui.dp(size), c.alpha(alpha), Align::CENTER);   // (thickened)
        ui.textShadow(t, x, at.cy() - ui.lineH(size) * 0.5f, size, c.alpha(alpha), Align::CENTER);
    }
    auto np = splitBar(r.getNameplate());
    // Your own name gives way in a fight, when the numbers over your head matter more.
    static float nameShown = 1.0f;
    nameShown = std::clamp(nameShown + (card.size() >= 7 || !pops.empty() ? -dt / 0.2f : dt / 0.8f), 0.0f, 1.0f);
    if (np.size() >= 3 && nameShown > 0.01f) {
        float x = (float) atof(np[0].c_str()) * k, y = (float) atof(np[1].c_str()) * k;
        ui.textShadow(np[2], x, y - ui.lineH(13), 13, col::text.alpha(nameShown), Align::CENTER);
        if (np.size() > 3 && !np[3].empty()) ui.textShadow(np[3], x, y - ui.lineH(13) * 2.0f, 11, col::goldLight.alpha(nameShown), Align::CENTER);
    }

    // ---------------------------------------------------------------- combat, ults, keys: the fight's (not in the town view)
    if (!townOn_) {
    // ---------------------------------------------------------------- combat: the attack and the skill sockets round it
    auto spells = r.getEquippedSpells();
    {
        float ps = pulseScale(1);   // a lesson about the attack: it beats
        Rect ar = Rect::centered(attack.cx(), attack.cy(), attack.w * ps, attack.h * ps);
        ui.c.imageFit(ui.tex("ui_action_button"), ar);
        std::string quick = r.getQuickSpell();
        ui.c.imageFit(ui.tex(quick.empty() ? "act_attack" : "act_magic"), ar.inset(ar.w * 0.26f));
    }
    if (std::string k = keys.label(Act::ATTACK); !k.empty()) ui.keyChip(k, attack.cx(), attack.bottom() - ui.dp(1), 10);
    auto drawSocket = [&](Rect rr, int slot, const std::string& keyName) {
        std::string spell = slot < (int) spells.size() ? spells[slot] : "";
        ui.c.imageFit(ui.tex("ui_socket_ring"), rr);
        bool ready = !spell.empty() && r.slotReady(slot);
        Renderer::SlotWait wait = r.slotWait(slot);
        bool cooling = wait.left > 0.05f && wait.total > 0;
        // Cooling: the sweep says so, over the icon only a little dimmed. Short of mana: blue and dim.
        Color tint = spell.empty() ? Color{255, 255, 255, 120} : ready ? col::white : cooling ? Color{190, 190, 190, 255}
                   : wait.noMana ? Color{70, 90, 170, 235} : Color{110, 110, 110, 220};
        if (!spell.empty()) {
            // The spell's picture cut round to fill the ring's dark face (texRound), every one the same size.
            const Texture& icon = ui.texRound("icons/skills/" + skillSlug(spell) + ".png");
            if (icon.ok()) ui.c.image(icon, Rect::centered(rr.cx(), rr.cy(), rr.w * 0.6f, rr.w * 0.6f), tint);
            else ui.c.imageFit(ui.tex("act_magic"), rr.inset(rr.w * 0.24f), tint);
        } else ui.c.imageFit(ui.tex("hud_slot_empty"), rr.inset(rr.w * 0.2f), tint);   // (an empty ultimate's sunburst looked ready)
        static bool wasCooling[6] = {}; static double backAt[6] = {-10, -10, -10, -10, -10, -10};
        if (slot >= 0 && slot < 6) {
            if (wasCooling[slot] && !cooling) backAt[slot] = time;
            wasCooling[slot] = cooling;
            float back = 1.0f - (float) (time - backAt[slot]) / 0.45f;
            if (back > 0 && back <= 1) ui.c.image(ui.glow(), Rect::centered(rr.cx(), rr.cy(), rr.w * 1.7f, rr.w * 1.7f), Color{255, 215, 130, 255}.alpha(back));
        }
        if (cooling) {
            ui.c.pie(rr.cx(), rr.cy(), rr.w * 0.31f, 1.0f - std::clamp(wait.left / wait.total, 0.0f, 1.0f), 1.0f, Color{4, 5, 10, 190});
            char left[16];
            if (wait.left < 1.0f) snprintf(left, sizeof left, "%.1f", wait.left); else snprintf(left, sizeof left, "%d", (int) std::ceil(wait.left));
            Ui::Prose plain(ui);
            ui.textShadow(left, rr.cx(), rr.cy() - ui.lineH(17) * 0.46f, 17, col::white, Align::CENTER);
        } else if (wait.noMana) ui.textShadow("mana", rr.cx(), rr.cy() - ui.lineH(11) * 0.46f, 11, Color::hex(0xFFBFD4FF), Align::CENTER);
        if (!keyName.empty()) ui.keyChip(keyName, rr.right() - ui.dp(5), rr.bottom() - ui.dp(5), 11);
    };
    if (has(HudUnlock::MAGIC) || !spells.empty()) {
        // An arc round the attack button, as the phone's cluster: 1 left, 2 upper left, 3 up, 4 above.
        const float ang[4] = {180, 150, 120, 90};
        for (int i = 0; i < 4; i++) {
            float a = ang[i] * 3.14159265f / 180.0f;
            float ps = i == 0 ? pulseScale(2) : 1.0f;   // the magic lesson: the first skill beats
            Rect rr = Rect::centered(attack.cx() + std::cos(a) * arc, attack.cy() - std::sin(a) * arc, sock * ps, sock * ps);
            drawSocket(rr, i, keys.label((Act) ((int) Act::SKILL1 + i)));
        }
    }

    // ---------------------------------------------------------------- the flask: how many are left; it drains as you drink
    if (has(HudUnlock::HEAL) && !talking()) {   // (the talk box lies over it)
        int word = r.flasksShown(), left = word & 15, most = (word >> 4) & 15, drunk = (word >> 8) & 15;
        bool low = p.hpMax > 0 && p.hp < 0.4f * p.hpMax && left > 0;   // hurt, with some left: it beats
        float ps = low ? 1.0f + 0.08f * (0.5f + 0.5f * std::sin((float) time * 6.0f)) : 1.0f;
        ps *= pulseScale(5);   // the prompt about it
        Rect rr = Rect::centered(flask.cx(), flask.cy(), flask.w * ps, flask.h * ps);
        ui.c.imageFit(ui.tex("ui_socket_ring"), rr);
        ui.c.imageFit(ui.texRound("icons/items/health_potion.png"), rr.inset(rr.w * 0.2f), left > 0 ? col::white : Color{110, 110, 110, 160});
        if (drunk > 0) ui.c.pie(rr.cx(), rr.cy(), rr.w * 0.31f, 1.0f - drunk / 15.0f, 1.0f, Color{4, 5, 10, 190});
        ui.textShadow(std::to_string(left) + "/" + std::to_string(most), rr.cx(), rr.y - ui.lineH(11) + ui.dp(2), 11, left > 0 ? col::goldLight : col::hurt, Align::CENTER);
        if (std::string k = keys.label(Act::HEAL); !k.empty()) ui.keyChip(k, rr.right() - ui.dp(5), rr.bottom() - ui.dp(5), 11);
    }

    // ---------------------------------------------------------------- ults: the ring fills with kills; ready, it breathes (UltMeterView)
    if (bx.ults.w > 0) {
        int word = r.ultShown();
        float fill = (word & 1023) / 1000.0f;
        int streak = (word >> 10) & 63;
        bool ready = ((word >> 16) & 1) == 1;
        for (int u = 0; u < 2; u++) {
            Rect rr{bx.ults.right() - (sock + ui.dp(8)) * u - sock, bx.ults.bottom() - ui.dp(10) - sock, sock, sock};
            drawSocket(rr, 4 + u, keys.label(u == 0 ? Act::ULT1 : Act::ULT2));
            if (u == 0 && fill > 0.003f) {
                float breathe = ready ? 0.5f + 0.5f * std::sin((float) time * 5.0f) : 0.0f;
                ui.bar({rr.x, rr.bottom() + ui.dp(2), rr.w, ui.dp(6)}, fill, col::gold.alpha(0.75f + 0.25f * breathe));
                if (streak >= 2 && !ready) ui.textShadow("x" + std::to_string(streak), rr.cx(), rr.y - ui.lineH(10), 10, col::goldLight, Align::CENTER);
            }
        }
    }

    // ---------------------------------------------------------------- keys: guard, roll, dodge, target, once given
    {
        std::vector<std::pair<std::string, std::string>> hints;
        auto hint = [&](Act a, const char* what) { if (std::string k = keys.label(a); !k.empty()) hints.push_back({k, what}); };
        hint(Act::GUARD, "Guard");
        if (has(HudUnlock::ROLL)) hint(Act::ROLL, "Roll");
        if (has(HudUnlock::DODGE)) hint(Act::DODGE, "Dodge");
        if (has(HudUnlock::TARGET)) hint(Act::TARGET, r.targetLocked() ? "Next (hold: let go)" : "Lock on");
        auto wide = [&](float sz) {
            float w = ui.dp(10) + std::max(0, (int) hints.size() - 1) * ui.dp(8);
            for (auto& [k, what] : hints) w += ui.textWidth(k, sz) + ui.dp(3) + ui.textWidth(what, sz);
            return w;
        };
        float size = 11;
        while (size > 8 && wide(size) > bx.keys.w) size -= 0.5f;
        // The dodge and roll lessons: the line lights gold and beats (the PC's controls there are keys).
        bool lit = pulseWhat_ == 3 || pulseWhat_ == 4;
        float ps = lit ? pulseScale(pulseWhat_) : 1.0f;
        float w = wide(size * ps), h = bx.keys.h * ps;
        Rect strip{bx.keys.right() - w, bx.keys.cy() - h * 0.5f, w, h};
        ui.c.fill(strip, lit ? Color{70, 48, 12, 225} : Color{8, 9, 14, 190});
        float kx = strip.x + ui.dp(5), ky = strip.cy() - ui.lineH(size * ps) * 0.46f;
        for (auto& [k, what] : hints) {
            kx += ui.text(k, kx, ky, size * ps, col::gold) + ui.dp(3);
            kx += ui.text(what, kx, ky, size * ps, lit ? col::goldLight : col::text) + ui.dp(8);
        }
    }

    }   // (the fight's groups)

    // ---------------------------------------------------------------- interact: what E does here
    std::string use = townOn_ ? "" : interactLabel();   // (from above, plots are clicked instead)
    if (!use.empty() && !talking()) {
        std::string useKey = keys.label(Act::USE);
        float kw = std::max(ui.dp(26), ui.textWidth(useKey, 13) + ui.dp(12));
        float tw = std::min(ui.textWidth(use, 14) + ui.dp(44) + kw, bx.interact.w);
        Rect b = Rect::centered(std::min(W * 0.5f, bx.interact.right() - tw * 0.5f), bx.interact.cy(), tw, bx.interact.h);
        ui.panel(b, "ui_brass_plate");
        Rect keyR{b.x + ui.dp(10), b.cy() - ui.dp(13), kw, ui.dp(26)};
        ui.panel(keyR, "ui_slot_small");
        ui.text(useKey, keyR.cx(), keyR.cy() - ui.lineH(13) * 0.42f, 13, col::gold, Align::CENTER);
        ui.text(use, keyR.right() + ui.dp(10), b.cy() - ui.lineH(14) * 0.42f, 14, Color::hex(0xFF2A1A08));
        if (ui.clicked(b)) interact();
    }

    // ---------------------------------------------------------------- menu: the quick keys (rows, right-aligned)
    // K glows gold while points are spent but not committed (the phone's PendingGlow on SKL).
    if (!items.empty() && time - freshAt_ > 0.5) { freshShown_ = r.freshInPack(); freshAt_ = time; }
    if (!items.empty() && time - draftAt_ > 0.5) { draftShown_ = r.draftPoints(); draftAt_ = time; }
    for (size_t i = 0; i < items.size(); i++) {
        int row = (int) i / perRow, colI = (int) i % perRow;
        int inRow = std::min(perRow, (int) items.size() - row * perRow);
        float x0 = bx.menu.right() - inRow * mw - (inRow - 1) * mgap;
        Rect rr{x0 + colI * (mw + mgap), bx.menu.y + row * mrowH, mw, mw};
        bool glow = items[i].what == 2 && draftShown_ > 0;
        if (glow) {   // a warm light behind it, breathing
            float k = 0.75f + 0.25f * std::sin((float) time * 3.2f);
            ui.c.image(glowTexture(), Rect::centered(rr.cx(), rr.cy(), mw * 2.6f, mw * 2.6f), Color::hex(0xFFFFC860).alpha(k));
        }
        bool hit = ui.iconButton(rr, items[i].icon, nullptr);
        if (glow)   // and a little of it over the face, as the phone layers it over the button's art
            ui.c.image(glowTexture(), Rect::centered(rr.cx(), rr.cy(), mw * 1.3f, mw * 1.3f), Color::hex(0xFFFFD890).alpha(0.45f * (0.75f + 0.25f * std::sin((float) time * 3.2f))));
        if (items[i].what == 1 && freshShown_ > 0) {   // how many pieces in the pack haven't been looked at
            std::string n = freshShown_ > 99 ? "99+" : std::to_string(freshShown_);
            float bh = ui.lineH(9) + ui.dp(1), bw = std::max(bh, ui.textWidth(n, 9) + ui.dp(7));
            Rect b{rr.right() - bw, rr.y + ui.dp(1), bw, bh};
            ui.c.fill(b, Color{30, 18, 4, 255});
            ui.c.fill(b.inset(ui.dp(1)), Color::hex(0xFFF2C14E));
            ui.text(n, b.cx(), b.cy() - ui.lineH(9) * 0.46f, 9, Color::hex(0xFF2A1A08), Align::CENTER);
        }
        if (hit) {
            static const Key opens[4] = {Key::CHARACTER, Key::INVENTORY, Key::SKILLS, Key::JOURNAL};
            key(opens[items[i].what]);
            return;
        }
        if (!items[i].label.empty()) ui.keyChip(items[i].label, rr.cx(), rr.bottom() + ui.dp(2), 10, glow ? Color::hex(0xFFFFE8A0) : col::goldLight);
    }

    // F4: the containers' outlines, to check the layout.
    if (hudBoxes) {
        const Rect* all[] = {&bx.status, &bx.quest, &bx.target, &bx.nav, &bx.menu, &bx.keys, &bx.combat, &bx.ults, &bx.interact, &bx.toast, &bx.lesson};
        for (auto* b : all) {
            if (b->w <= 0) continue;
            Color c{80, 220, 255, 200};
            ui.c.fill({b->x, b->y, b->w, 2}, c); ui.c.fill({b->x, b->bottom() - 2, b->w, 2}, c);
            ui.c.fill({b->x, b->y, 2, b->h}, c); ui.c.fill({b->right() - 2, b->y, 2, b->h}, c);
        }
    }
}

}  // namespace ui
