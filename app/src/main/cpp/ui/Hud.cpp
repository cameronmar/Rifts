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
    if (!p.objective.empty()) {
        std::string q = (p.questStatus == 1 ? "(!) " : p.questStatus == 2 ? "(?) " : "") + p.objective;
        Rect qr{plate.x, plate.bottom() + ui.dp(6), ui.dp(330), 0};
        auto lines = ui.font.wrap(q, ui.dp(12), qr.w - ui.dp(24));
        qr.h = lines.size() * ui.lineH(12) + ui.dp(14);
        ui.c.gradient(qr, Color{0, 0, 0, 150}, Color{0, 0, 0, 0}, true);
        float y = qr.y + ui.dp(7);
        for (auto& l : lines) { ui.textShadow(l, qr.x + ui.dp(12), y, 12, col::text); y += ui.lineH(12); }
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

    // --- top right: the compass (bearing to the tracked goal and how far)
    auto cmp = r.compass();
    if (cmp.size() >= 5 && cmp[0] > 0.5f && has(HudUnlock::QUESTS)) {
        Rect dial{W - ui.dp(84), ui.dp(12), ui.dp(72), ui.dp(72)};
        ui.c.imageFit(ui.tex("hud_compass_dial"), dial);
        // The needle: a small gold stud on the ring, at the bearing.
        float a = cmp[1] * 3.14159265f / 180.0f, rr = dial.w * 0.36f;
        ui.c.imageFit(ui.tex("ui_stud_gold"), Rect::centered(dial.cx() + std::sin(a) * rr, dial.cy() - std::cos(a) * rr, ui.dp(14), ui.dp(14)));
        char d[32];
        if (cmp[2] >= 1000) snprintf(d, sizeof d, "%.1f km", cmp[2] / 1000.0f); else snprintf(d, sizeof d, "%d m", (int) cmp[2]);
        ui.textShadow(d, dial.cx(), dial.bottom() + ui.dp(2), 10, col::goldLight, Align::CENTER);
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

    // --- top right under the compass: the menu keys, once the menu is given
    if (has(HudUnlock::MENU) || savesOff) {
        static const std::pair<const char*, const char*> kMenu[] = {
            {"lion_icon_character", "C"}, {"lion_icon_inventory", "I"}, {"lion_icon_skills", "K"}, {"lion_icon_quests", "J"}, {"lion_icon_menu", "Esc"}};
        float mw = ui.dp(40), x = W - ui.dp(12) - mw * 5 - ui.dp(4) * 4, y = ui.dp(112);
        for (int i = 0; i < 5; i++) {
            Rect rr{x + i * (mw + ui.dp(4)), y, mw, mw};
            if (ui.iconButton(rr, kMenu[i].first, nullptr)) {
                static const Key keys[5] = {Key::CHARACTER, Key::INVENTORY, Key::SKILLS, Key::JOURNAL, Key::MENU};
                key(keys[i]);
            }
            ui.textShadow(kMenu[i].second, rr.cx(), rr.bottom() - ui.dp(2), 9, col::goldLight, Align::CENTER);
        }
    }
}

}  // namespace ui
