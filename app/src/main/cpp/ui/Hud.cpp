// The HUD (hud_overlay.xml, MainActivity.updateHUD, DamagePopupView, UltMeterView, ActionButton): drawn by
// the Shell under the screens. The PC's controls are keys, so the phone's touch buttons become key-marked
// sockets: the four skills (1-4), the attack (mouse / F), the ultimates (R, T).
#include "Shell.h"
#include "Screens.h"

#include <algorithm>
#include <cmath>

#include "Renderer.h"
#include "Tutorial.h"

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

void Shell::drawHud() {
    auto& p = r.pcHud_;
    const float W = (float) ui.width(), H = (float) ui.height();
    const int unlocks = r.hudUnlocks();
    auto has = [&](int bit) { return (unlocks & bit) != 0; };

    // --- top left: the plate, level, bars
    Rect plate{ui.dp(6), ui.dp(6), ui.dp(270), ui.dp(108)};
    ui.panel(plate, "ui_hud_plate");
    Rect in = ui.content(plate, "ui_hud_plate");
    std::string lv = "LV. " + std::to_string(p.level) + (p.rank.empty() ? "" : " (" + p.rank + ")");
    ui.textShadow(lv, in.x, in.y + ui.dp(3), 12, col::gold);
    if (!p.className.empty()) ui.text(p.className, in.right(), in.y + ui.dp(2), 9, col::textDim, Align::RIGHT);
    float bh = std::min(ui.dp(13), (in.h - ui.lineH(12) - ui.dp(10)) / 3.0f), by = in.y + ui.lineH(12) + ui.dp(2);
    ui.bar({in.x, by, in.w, bh}, p.health / 100.0f, Color::hex(0xFFC8483A), std::to_string(p.health) + "%");
    ui.bar({in.x, by + bh + ui.dp(3), in.w, bh}, p.mana / 100.0f, Color::hex(0xFF4A78D8), std::to_string(p.mana) + "%");
    ui.bar({in.x, by + 2 * (bh + ui.dp(3)), in.w, bh}, p.stamina / 100.0f, Color::hex(0xFF5FB25A), std::to_string(p.stamina) + "%");

    // --- the quest line under it, (!) / (?) for a quest giver near
    float leftBelow = plate.bottom();   // where the column under the plate ends so far
    if (!p.objective.empty()) {
        std::string q = (p.questStatus == 1 ? "(!) " : p.questStatus == 2 ? "(?) " : "") + p.objective;
        Rect qr{plate.x, plate.bottom() + ui.dp(6), ui.dp(330), 0};
        auto lines = ui.font.wrap(q, ui.dp(12), qr.w - ui.dp(24));
        qr.h = lines.size() * ui.lineH(12) + ui.dp(14);
        ui.c.gradient(qr, Color{0, 0, 0, 150}, Color{0, 0, 0, 0}, true);
        float y = qr.y + ui.dp(7);
        for (auto& l : lines) { ui.textShadow(l, qr.x + ui.dp(12), y, 12, col::text); y += ui.lineH(12); }
        leftBelow = qr.bottom();
        if (time - savedMarkAt_ < 2.0) ui.textShadow("Saved", qr.x + ui.dp(12), y + ui.dp(2), 10, col::goldLight.alpha((float) std::clamp(2.0 - (time - savedMarkAt_), 0.0, 1.0)));
    }

    // --- top centre: the target (name, level, health; what you and it hit for)
    auto card = splitBar(r.targetCard());
    if (card.size() >= 7) {
        Rect tc = Rect::centered(W * 0.5f, ui.dp(40), ui.dp(300), ui.dp(58));
        ui.panel(tc, "ui_panel_small");
        ui.text(card[0] + "  Lv " + card[1], tc.cx(), tc.y + ui.dp(8), 12, col::goldLight, Align::CENTER);
        ui.bar({tc.x + ui.dp(16), tc.y + ui.dp(26), tc.w - ui.dp(32), ui.dp(11)}, atoi(card[2].c_str()) / 100.0f, Color::hex(0xFFC8483A));
        ui.text("You hit " + card[4] + ", heavy " + card[5] + "  \xC2\xB7  It hits " + card[6], tc.cx(), tc.y + ui.dp(40), 9, col::textDim, Align::CENTER);
    }

    // --- top right: the docked map (click or M for the full one), the compass to its left
    Rect mini{W - ui.dp(10) - ui.dp(112), ui.dp(8), ui.dp(112), ui.dp(112)};
    drawMiniMap(ui, *this, mini);
    if (ui.clicked(mini)) key(Key::MAP);
    ui.textShadow("M", mini.right() - ui.dp(10), mini.bottom() - ui.lineH(9) - ui.dp(6), 9, col::goldLight, Align::RIGHT);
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
        Rect box{mini.x - ui.dp(6) - ui.dp(64), ui.dp(12), ui.dp(64), ui.dp(82)};
        float rad = std::min(box.w, box.h - ui.dp(16)) / 2 - ui.dp(2);
        float cx = box.cx(), cy = box.y + rad + ui.dp(2);
        Color dim = hasT ? col::white : Color{255, 255, 255, 150};
        rotatedSprite(ui, ui.tex("hud_compass_dial"), cx, cy, 2 * rad, north, dim);
        float na = north * 3.14159265f / 180.0f, nr = rad - ui.dp(11);
        ui.textShadow("N", cx + std::sin(na) * nr, cy - std::cos(na) * nr - ui.lineH(9) * 0.45f, 9, col::goldLight, Align::CENTER);
        if (hasT) {
            rotatedSprite(ui, ui.tex("hud_compass_needle"), cx, cy, 2 * (rad - ui.dp(3)), shown, col::white);
            int m = (int) std::lround(cmp[2]);
            char d[32];
            if (m < 4) snprintf(d, sizeof d, "here");
            else if (m >= 1000) snprintf(d, sizeof d, "%.1f km", m / 1000.0f);
            else snprintf(d, sizeof d, "%d m", m);
            ui.textShadow(d, cx, cy + rad + ui.dp(2), 10, col::text, Align::CENTER);
        } else {
            ui.c.imageFit(ui.tex("ui_stud_steel"), Rect::centered(cx, cy, ui.dp(7), ui.dp(7)), dim);
        }
    }

    // --- under the quest line: the journal and the run-to-the-objective, once quests are given
    if (has(HudUnlock::QUESTS)) {
        Rect qst{plate.x + ui.dp(4), leftBelow + ui.dp(6), ui.dp(84), ui.dp(38)};
        Rect aut{qst.right() + ui.dp(6), qst.y, qst.w, qst.h};
        if (ui.button(qst, "QST  J", smallGold())) key(Key::JOURNAL);
        bool on = r.autoTracking();
        if (ui.button(aut, on ? "AUTO ON" : "AUTO", smallGold())) {
            if (on) r.setAutoTrack(false);
            else if (r.hasAutoTarget()) r.setAutoTrack(true);
            else toast("No waypoint to follow. Track a quest in the journal.");
        }
    }

    // --- damage numbers and the target's nameplate (engine screen positions)
    float k = plat.sceneToWindow();
    auto pops = r.getDamagePopups();
    for (size_t i = 0; i + 4 < pops.size(); i += 5) {
        float x = pops[i] * k, y = pops[i + 1] * k, dmg = pops[i + 2], age = pops[i + 3];
        bool onPlayer = pops[i + 4] > 0.5f;
        float alpha = std::clamp(1.0f - age * age, 0.0f, 1.0f);
        float pop = age < 0.15f ? 0.75f + age / 0.15f * 0.35f : 1.1f - (age - 0.15f) * 0.15f;
        std::string t = dmg < -3.5f ? "Guard broken" : dmg < -2.5f ? "Blocked" : dmg < -1.5f ? "Parried" : dmg < 0 ? "Dodged"
                                                                                                                : std::to_string(std::max(1, (int) dmg));
        Color c = dmg < 0 ? Color{170, 220, 255, 255} : onPlayer ? Color{255, 90, 70, 255} : Color{255, 214, 120, 255};
        float size = (dmg < 0 ? 15.0f : 20.0f) * pop;
        ui.textShadow(t, x, y - ui.lineH(size) * 0.8f, size, c.alpha(alpha), Align::CENTER);
    }
    auto np = splitBar(r.getNameplate());
    if (np.size() >= 3) {
        float x = (float) atof(np[0].c_str()) * k, y = (float) atof(np[1].c_str()) * k;
        ui.textShadow(np[2], x, y - ui.lineH(13), 13, col::text, Align::CENTER);
        if (np.size() > 3 && !np[3].empty()) ui.textShadow(np[3], x, y - ui.lineH(13) * 2.0f, 11, col::goldLight, Align::CENTER);
    }

    // --- bottom right: the skill sockets and the attack; the ultimates to their left
    auto spells = r.getEquippedSpells();
    float sock = ui.dp(54), gap = ui.dp(8);
    float atk = ui.dp(78);
    Rect attack{W - atk - ui.dp(18), H - atk - ui.dp(18), atk, atk};
    bool holding = ui.in.down && !ui.blocked_;
    ui.c.imageFit(ui.tex("ui_action_button"), attack);
    std::string quick = r.getQuickSpell();
    ui.c.imageFit(ui.tex(quick.empty() ? "act_attack" : "act_magic"), attack.inset(attack.w * 0.26f));
    ui.textShadow("LMB", attack.cx(), attack.bottom() - ui.dp(4), 9, col::goldLight, Align::CENTER);
    (void) holding;
    auto drawSocket = [&](Rect rr, int slot, const char* keyName) {
        std::string spell = slot < (int) spells.size() ? spells[slot] : "";
        ui.c.imageFit(ui.tex("ui_socket_ring"), rr);
        bool ready = !spell.empty() && r.slotReady(slot);
        std::string iconPath;
        if (!spell.empty()) {
            iconPath = "icons/skills/" + skillSlug(spell) + ".png";
            if (!ui.tex(iconPath).ok()) iconPath = "act_magic";
        } else iconPath = slot >= 4 ? "hud_ultimate" : "hud_slot_empty";
        ui.c.imageFit(ui.tex(iconPath), rr.inset(rr.w * 0.2f), spell.empty() || ready ? col::white : Color{110, 110, 110, 220});
        ui.textShadow(keyName, rr.right() - ui.dp(2), rr.bottom() - ui.lineH(11) + ui.dp(2), 11, col::goldLight, Align::RIGHT);
    };
    if (has(HudUnlock::MAGIC) || !spells.empty()) {
        // An arc round the attack button, as the phone's cluster: 1 left, 2 upper left, 3 up, 4 above.
        const float ang[4] = {180, 150, 120, 90};
        float rad = atk * 0.5f + sock * 0.5f + gap * 1.6f;
        for (int i = 0; i < 4; i++) {
            float a = ang[i] * 3.14159265f / 180.0f;
            Rect rr = Rect::centered(attack.cx() + std::cos(a) * rad, attack.cy() - std::sin(a) * rad, sock, sock);
            drawSocket(rr, i, std::to_string(i + 1).c_str());
        }
    }
    if (has(HudUnlock::ULTIMATE)) {
        // The ultimate ring: fills with kills; ready, it breathes (UltMeterView).
        int word = r.ultShown();
        float fill = (word & 1023) / 1000.0f;
        int streak = (word >> 10) & 63;
        bool ready = ((word >> 16) & 1) == 1;
        for (int u = 0; u < 2; u++) {
            Rect rr{attack.x - (sock + gap) * (u + 1) - ui.dp(150), H - sock - ui.dp(22), sock, sock};
            drawSocket(rr, 4 + u, u == 0 ? "R" : "T");
            if (u == 0 && fill > 0.003f) {
                float breathe = ready ? 0.5f + 0.5f * std::sin((float) time * 5.0f) : 0.0f;
                ui.bar({rr.x, rr.bottom() + ui.dp(2), rr.w, ui.dp(6)}, fill, col::gold.alpha(0.75f + 0.25f * breathe));
                if (streak >= 2 && !ready) ui.textShadow("x" + std::to_string(streak), rr.cx(), rr.y - ui.lineH(10), 10, col::goldLight, Align::CENTER);
            }
        }
    }
    // Dodge, roll, target: small key labels by the cluster once given.
    {
        std::string keys;
        keys += "F guard   ";
        if (has(HudUnlock::ROLL)) keys += "Q roll   ";
        if (has(HudUnlock::DODGE)) keys += "Shift dodge   ";
        if (has(HudUnlock::TARGET)) keys += "Tab target";
        if (!keys.empty()) ui.textShadow(keys, attack.right(), attack.y - atk * 0.5f - sock - ui.dp(36), 10, col::textDim, Align::RIGHT);
    }

    // --- bottom centre: what E does here
    std::string use = interactLabel();
    if (!use.empty() && !talking()) {
        float tw = ui.textWidth(use, 14) + ui.dp(70);
        Rect b = Rect::centered(W * 0.5f, H - ui.dp(110), tw, ui.dp(42));
        ui.panel(b, "ui_brass_plate");
        Rect keyR{b.x + ui.dp(10), b.cy() - ui.dp(13), ui.dp(26), ui.dp(26)};
        ui.panel(keyR, "ui_slot_small");
        ui.text("E", keyR.cx(), keyR.cy() - ui.lineH(13) * 0.42f, 13, col::gold, Align::CENTER);
        ui.text(use, keyR.right() + ui.dp(10), b.cy() - ui.lineH(14) * 0.42f, 14, Color::hex(0xFF2A1A08));
        if (ui.clicked(b)) interact();
    }

    // --- top right under the map: the menu keys once the menu is given; the forge, the portal and the HQ (the
    // phone's lion plate) when they're there to use
    {
        struct Item { const char* icon; const char* label; int what; };
        std::vector<Item> items;
        bool menus = has(HudUnlock::MENU) || savesOff;
        if (menus) {
            items = {{"lion_icon_character", "C", 0}, {"lion_icon_inventory", "I", 1}, {"lion_icon_skills", "K", 2}, {"lion_icon_quests", "J", 3}};
        }
        if (has(HudUnlock::FORGE)) items.push_back({"lion_icon_forge", "", 5});
        if (p.canPortal) items.push_back({"lion_icon_portal", "", 6});
        if (has(HudUnlock::MENU)) items.push_back({"lion_icon_hq", "", 7});
        if (menus) items.push_back({"lion_icon_menu", "Esc", 4});
        float mw = ui.dp(40), x = W - ui.dp(12) - mw * items.size() - ui.dp(4) * (items.size() - 1), y = mini.bottom() + ui.dp(8);
        for (size_t i = 0; i < items.size(); i++) {
            Rect rr{x + i * (mw + ui.dp(4)), y, mw, mw};
            if (ui.iconButton(rr, items[i].icon, nullptr)) {
                static const Key keys[5] = {Key::CHARACTER, Key::INVENTORY, Key::SKILLS, Key::JOURNAL, Key::MENU};
                int w = items[i].what;
                if (w < 5) key(keys[w]);
                else if (w == 5) { closeAll(); push(makeSmithy()); }
                else if (w == 6) { r.enterStage(1); closeAll(); }
                else push(makeHq());
                return;
            }
            if (*items[i].label) ui.textShadow(items[i].label, rr.cx(), rr.bottom() - ui.dp(2), 9, col::goldLight, Align::CENTER);
        }
    }
}

}  // namespace ui
