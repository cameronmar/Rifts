// The inventory (InventoryScreen.kt), laid out the Diablo way: the paper doll on the left with every one of
// the 25 equipment slots where it's worn, the pack as a grid of icon squares in the middle, and the picked
// item's card on the right, with what it would change against what's worn in its slot, and EQUIP / TAKE OFF.
// Rows: Renderer::gearRows ("E|slot|..." worn, "I|pack index|slot|..." carried, "T|label|value" totals,
// "F|effect" effects in play).
#include "../Screens.h"
#include "../GearRanks.h"

#include "Renderer.h"

#include <algorithm>
#include <cmath>
#include <set>

namespace ui {

namespace {

const char* kSlotNames[25] = {"Head", "Necklace", "Left earring", "Right earring", "Left shoulder", "Right shoulder", "Chest",
    "Left bracer", "Right bracer", "Off hand", "Main hand", "Left ring", "Left ring", "Left ring", "Right ring", "Right ring",
    "Right ring", "Belt", "Left leg", "Right leg", "Left shin", "Right shin", "Left foot", "Right foot", "Cloak"};
const char* kArmourNames[4] = {"", "Light", "Medium", "Heavy"};
const char* kWeaponNames[4] = {"", "One-handed", "Two-handed", "Ranged"};   // by WeaponType
// Where each slot sits on the doll (fractions of its box), and big (1) or small (0).
const float kDollAt[25][3] = {
    {0.50f, 0.07f, 1}, {0.50f, 0.215f, 0}, {0.335f, 0.075f, 0}, {0.665f, 0.075f, 0},
    {0.27f, 0.21f, 1}, {0.73f, 0.21f, 1}, {0.50f, 0.37f, 1}, {0.12f, 0.35f, 1}, {0.88f, 0.35f, 1},
    {0.12f, 0.53f, 1}, {0.88f, 0.53f, 1},
    {0.045f, 0.70f, 0}, {0.045f, 0.80f, 0}, {0.045f, 0.90f, 0}, {0.955f, 0.70f, 0}, {0.955f, 0.80f, 0}, {0.955f, 0.90f, 0},
    {0.50f, 0.525f, 0}, {0.38f, 0.66f, 1}, {0.62f, 0.66f, 1}, {0.35f, 0.80f, 0}, {0.65f, 0.80f, 0},
    {0.33f, 0.93f, 1}, {0.67f, 0.93f, 1}, {0.88f, 0.08f, 1},
};

std::vector<std::string> splitBar(const std::string& s, size_t limit = 0) {
    std::vector<std::string> out;
    size_t a = 0;
    while (true) {
        size_t b = (limit && out.size() + 1 >= limit) ? std::string::npos : s.find('|', a);
        out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
        if (b == std::string::npos) break;
        a = b + 1;
    }
    return out;
}

std::string slugOf(const std::string& name) {
    std::string out; bool sep = false;
    for (char ch : name) {
        unsigned char c = (unsigned char) std::tolower((unsigned char) ch);
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { if (sep && !out.empty()) out += '_'; out += (char) c; sep = false; }
        else sep = true;
    }
    return out;
}

struct Gear {
    bool worn = false; int index = -1, slot = 0; std::string name; int rank = -1, armour = 0, weapon = 0;
    float damage = 0, defence = 0, attack = 0, intel = 0, con = 0, block = 0, durability = 0, maxDurability = 0;
    int socketsUsed = 0, sockets = 0; std::vector<std::string> traits;
    const void* id = nullptr; bool fresh = false;   // a pack piece: which one, and whether it's new
    bool same(const Gear& o) const { return name == o.name && slot == o.slot && worn == o.worn && index == o.index; }
};

class Inventory : public Screen {
public:
    const char* name() const override { return "inventory"; }

    void draw(Ui& ui, Shell& sh) override {
        if (first_ || sh.time - lastRefresh_ > 1.0) { if (first_) sort_ = std::clamp(sh.setting("packsort", 0), 0, 3); refresh(sh); first_ = false; }
        ui.backdrop();
        hover_.clear();
        float W = (float) ui.width(), H = (float) ui.height();
        Rect page{ui.dp(18), ui.dp(6), W - ui.dp(36), H - ui.dp(12)};

        // The bar along the top.
        Rect top{page.x, page.y, page.w, ui.dp(40)};
        ui.panel(top, "ui_tab_gold");
        ui.text("INVENTORY", top.x + ui.dp(16), top.cy() - ui.lineH(14) * 0.42f, 14, col::gold);
        Rect closeB = ui.backRect(top);
        Rect saveB{closeB.x - ui.dp(4) - ui.dp(70), closeB.y, ui.dp(70), ui.dp(32)};
        float hx = top.x + ui.dp(16) + ui.textWidth("INVENTORY", 14) + ui.dp(14);
        {   // gold and metals, the stones under them: shrunk a little before anything is cut
            float room = saveB.x - hx - ui.dp(8), size = 11;
            while (size > 8 && std::max(ui.textWidth(header_, size), ui.textWidth(stones_, size)) > room) size -= 0.5f;
            float lh = ui.lineH(size) * 0.92f, y = top.cy() - (stones_.empty() ? lh : 2 * lh) * 0.5f;
            ui.text(header_, hx, y, size, col::goldLight);
            if (!stones_.empty()) ui.text(stones_, hx, y + lh, size, col::text);
        }
        ButtonStyle small = steelButton(); small.textSize = 11;
        if (ui.button(saveB, "SAVE", small)) sh.saveGame(false);
        if (ui.backButton(top)) { sh.pop(); return; }

        Rect body{page.x, top.bottom() + ui.dp(6), page.w, page.bottom() - top.bottom() - ui.dp(6)};
        float unit = (body.w - ui.dp(16)) / 3.3f;
        Rect dollP{body.x, body.y, unit * 1.15f, body.h};
        Rect packP{dollP.right() + ui.dp(8), body.y, unit * 1.15f, body.h};
        Rect cardP{packP.right() + ui.dp(8), body.y, body.right() - packP.right() - ui.dp(8), body.h};
        drawDoll(ui, sh, dollP);
        drawPack(ui, sh, packP);
        drawCard(ui, sh, cardP);
        if (!hover_.empty()) {   // the name under the pointer (the phone has no hover)
            float tw = ui.textWidth(hover_, 11) + ui.dp(20);
            Rect t{std::min(ui.in.mx + ui.dp(14), W - tw - ui.dp(4)), ui.in.my + ui.dp(16), tw, ui.lineH(11) + ui.dp(10)};
            ui.panel(t, "ui_panel_small");
            ui.text(hover_, t.x + ui.dp(10), t.y + ui.dp(5), 11, col::text);
        }
    }

private:
    void refresh(Shell& sh) {
        lastRefresh_ = sh.time;
        rows_ = sh.r.gearRows();
        auto marks = sh.r.packMarks();
        items_.clear();
        for (auto& r : rows_) {
            auto f = splitBar(r);
            if (f.empty() || (f[0] != "E" && f[0] != "I")) continue;
            bool worn = f[0] == "E";
            size_t o = worn ? 1 : 2;
            if (f.size() < o + 16) continue;
            auto fl = [&](size_t i) { return (float) std::atof(f[o + i].c_str()); };
            Gear g;
            g.worn = worn; g.index = worn ? -1 : std::atoi(f[1].c_str()); g.slot = std::atoi(f[o].c_str()); g.name = f[o + 1];
            g.rank = std::atoi(f[o + 2].c_str()); g.armour = std::atoi(f[o + 3].c_str()); g.weapon = std::atoi(f[o + 4].c_str());
            g.damage = fl(5); g.defence = fl(6); g.attack = fl(7); g.intel = fl(8); g.con = fl(9); g.block = fl(10);
            g.durability = fl(11); g.maxDurability = fl(12);
            g.socketsUsed = std::atoi(f[o + 13].c_str()); g.sockets = std::atoi(f[o + 14].c_str());
            if (f.size() > o + 15) {
                std::string t = f[o + 15]; size_t a = 0;
                while (a <= t.size()) {
                    size_t b = t.find(';', a);
                    std::string one = t.substr(a, b == std::string::npos ? std::string::npos : b - a);
                    if (!one.empty()) g.traits.push_back(one);
                    if (b == std::string::npos) break;
                    a = b + 1;
                }
            }
            if (g.slot < 0 || g.slot >= 25) continue;
            if (!worn && g.index >= 0 && g.index < (int) marks.size()) {
                g.id = marks[g.index].id;
                if (marks[g.index].fresh) newHere_.insert(g.id);
                g.fresh = newHere_.count(g.id) > 0;
            }
            items_.push_back(g);
        }
        // Keep the pick across a refresh (it may have moved between worn and carried).
        if (hasPick_ && !picked_.name.empty()) {
            bool found = false;
            for (auto& g : items_) if (g.id && g.id == picked_.id) { picked_ = g; found = true; break; }   // (two can share a name)
            if (!found) for (auto& g : items_) if (g.name == picked_.name && g.slot == picked_.slot && g.worn == picked_.worn) { picked_ = g; found = true; break; }
            if (!found) hasPick_ = false;
        }
        known_ = sh.r.getKnownSpellNames();
        onBar_ = sh.r.getEquippedSpells();
        header_ = headerLine(sh);
    }

    // InventoryScreen's header: gold, then the metals and stones held.
    std::string headerLine(Shell& sh) {
        std::string out = std::to_string(sh.r.getPlayerGold()) + " gold";
        const std::string dot = "  \xC2\xB7  ";
        for (auto& m : sh.r.getForgeMaterialsInfo()) {
            auto f = splitBar(m);
            if (f.size() > 1 && std::atoi(f[1].c_str()) > 0) out += dot + f[0] + " " + f[1];
        }
        stones_.clear();
        for (auto& m : sh.r.getForgeStonesInfo()) {
            auto f = splitBar(m);
            if (f.size() > 1 && std::atoi(f[1].c_str()) > 0) stones_ += (stones_.empty() ? "Mana stones:  " : dot) + f[0] + " " + f[1];
        }
        return out;
    }

    const Gear* worn(int slot) const {
        for (auto& g : items_) if (g.worn && g.slot == slot) return &g;
        return nullptr;
    }

    // An icon square framed in its rank's colour; true when clicked.
    bool tile(Ui& ui, Rect r, const std::string& icon, int rank, bool selected, bool dim = false, bool clickable = true) {
        bool hov = clickable && ui.hovered(r);
        ui.panel(r, selected ? "ui_box_lit" : "ui_slot_small", hov && !selected ? Color{255, 245, 225, 255} : col::white);
        if (!icon.empty()) ui.c.imageFit(ui.tex(icon), r.inset(ui.dp(4)), dim ? Color{255, 255, 255, 72} : col::white);
        if (rank >= 0) {   // the rank's colour along its foot
            Rect strip{r.x + ui.dp(5), r.bottom() - ui.dp(3) - ui.dp(6), r.w - ui.dp(10), ui.dp(6)};
            ui.c.fill(strip, Color{90, 70, 30, 220});
            ui.c.fill(strip.inset(ui.dp(1)), rankColour(rank));
            ui.c.fill({strip.x + ui.dp(1), strip.y + ui.dp(1), strip.w - ui.dp(2), ui.dp(1.5f)}, Color{255, 255, 255, 70});
        }
        return clickable && ui.clicked(r);
    }

    // Looked at: no longer new.
    void seen(Shell& sh, Gear& g) {
        if (!g.fresh) return;
        g.fresh = false; newHere_.erase(g.id); sh.r.seenInPack(g.id);
    }

    // The pack in the order picked: newest first, or by rank, slot or name (the newest first among equals).
    std::vector<Gear*> sorted() {
        std::vector<Gear*> out;
        for (auto& g : items_) if (!g.worn && inFilter(g)) out.push_back(&g);
        std::sort(out.begin(), out.end(), [&](const Gear* a, const Gear* b) {
            if (sort_ == 1 && a->rank != b->rank) return a->rank > b->rank;
            if (sort_ == 2 && a->slot != b->slot) return a->slot < b->slot;
            if (sort_ == 2 && a->rank != b->rank) return a->rank > b->rank;
            if (sort_ == 3 && a->name != b->name) return a->name < b->name;
            return a->index > b->index;
        });
        return out;
    }

    // An empty doll slot shows what goes there, dimmed.
    static std::string slotPicture(int slot) {
        switch (slot) {
            case 0: return "helm"; case 6: return "cuirass"; case 7: case 8: return "bracers"; case 9: return "shield"; case 10: return "sword";
            case 18: case 19: case 20: case 21: return "greaves"; case 22: case 23: return "boots";
            case 1: return "slot_neck"; case 2: case 3: return "slot_ear"; case 4: case 5: return "slot_shoulder";
            case 11: case 12: case 13: case 14: case 15: case 16: return "slot_ring";
            case 17: return "slot_belt"; case 24: return "slot_cloak";
        }
        return "";
    }

    void drawDoll(Ui& ui, Shell& sh, Rect p) {
        ui.panel(p);
        Rect d = p.inset(ui.dp(24), ui.dp(22));
        float big = std::min(ui.dp(42), d.h / 7.2f), small = big * 0.72f;
        for (int slot = 0; slot < 25; slot++) {
            float size = kDollAt[slot][2] > 0.5f ? big : small;
            const Gear* g = worn(slot);
            Rect r{std::clamp(kDollAt[slot][0] * d.w - size * 0.5f, 0.0f, d.w - size) + d.x,
                   std::clamp(kDollAt[slot][1] * d.h - size * 0.5f, 0.0f, d.h - size) + d.y, size, size};
            std::string icon = g ? sh.itemIcon(g->name) : slotPicture(slot);
            bool sel = hasPick_ && picked_.worn && picked_.slot == slot && (g ? picked_.name == g->name : picked_.name.empty());
            if (tile(ui, r, icon, g ? g->rank : -1, sel, g == nullptr)) {
                if (g) picked_ = *g;
                else { picked_ = Gear(); picked_.worn = true; picked_.slot = slot; }
                hasPick_ = true; pickedSpell_.clear(); note_.clear();
            }
            if (ui.hovered(r)) hover_ = g ? g->name : std::string("Empty: ") + kSlotNames[slot];
        }
    }

    bool inFilter(const Gear& g) const {
        static const int armour[] = {0, 4, 5, 6, 7, 8, 17, 18, 19, 20, 21, 22, 23, 24}, jewel[] = {1, 2, 3, 11, 12, 13, 14, 15, 16};
        switch (filter_) {
            case 1: return g.slot == 9 || g.slot == 10;
            case 2: if (g.armour > 0) return true; for (int s : armour) if (g.slot == s) return true; return false;
            case 3: for (int s : jewel) if (g.slot == s) return true; return false;
        }
        return true;
    }

    void drawPack(Ui& ui, Shell& sh, Rect p) {
        ui.panel(p);
        Rect in = p.inset(ui.dp(22), ui.dp(24));
        static const char* kFilters[5] = {"ALL", "ARMS", "ARMOUR", "RINGS", "SPELLS"};
        float tw = (in.w - 4 * ui.dp(2)) / 5;
        for (int i = 0; i < 5; i++) {
            Rect b{in.x + i * (tw + ui.dp(2)), in.y, tw, ui.dp(28)};
            ButtonStyle st{i == filter_ ? "ui_tab_gold" : "ui_tab_small", "ui_tab_small_pressed", i == filter_ ? col::goldLight : col::text, 10};
            if (ui.button(b, kFilters[i], st)) filter_ = i;
        }
        float headH = ui.dp(32);
        if (filter_ != 4) {   // the order, under the tabs: one press each
            static const char* kSorts[4] = {"Newest", "Rank", "Slot", "Name"};
            float size = 10, rowH = ui.lineH(size) + ui.dp(6), y = in.y + headH;
            auto wide = [&](float s) { float w = ui.textWidth("Sort", s) + ui.dp(8); for (auto* k : kSorts) w += ui.textWidth(k, s) + ui.dp(14); return w; };
            while (size > 8 && wide(size) > in.w) size -= 0.5f;
            float ty = y + (rowH - ui.lineH(size)) * 0.5f, x = in.x + ui.dp(4);
            x += ui.text("Sort", x, ty, size, col::textDim) + ui.dp(4);
            for (int i = 0; i < 4; i++) {
                float w = ui.textWidth(kSorts[i], size);
                Rect b{x, y, w + ui.dp(12), rowH};
                bool hov = ui.hovered(b);
                if (i == sort_) ui.c.fill({b.x + ui.dp(6), b.bottom() - ui.dp(3), w, ui.dp(1.5f)}, col::gold);
                ui.text(kSorts[i], b.x + ui.dp(6), ty, size, i == sort_ ? col::goldLight : hov ? col::white : col::text);
                if (ui.clicked(b) && i != sort_) { sort_ = i; sh.setSetting("packsort", i); sh.saveSettings(); ui.pressSound(true); }
                x += b.w + ui.dp(2);
            }
            headH += rowH + ui.dp(2);
        }
        Rect grid{in.x, in.y + headH, in.w, in.bottom() - in.y - headH};
        const int cols = 5;
        float gap = ui.dp(4);
        float cell = std::min(ui.dp(52), (grid.w - ui.dp(8) - gap * (cols - 1)) / cols);
        float x0 = grid.x + (grid.w - ui.dp(8) - (cell * cols + gap * (cols - 1))) * 0.5f;
        float off = ui.beginScroll("inventory_pack", grid, packH_);
        int n = 0;
        auto at = [&](int k) { return Rect{x0 + (k % cols) * (cell + gap), grid.y - off + (k / cols) * (cell + gap), cell, cell}; };
        if (filter_ == 4) {
            for (auto& s : known_) {
                bool on = std::find(onBar_.begin(), onBar_.end(), s) != onBar_.end();
                std::string icon = "icons/skills/" + slugOf(s) + ".png";
                if (!ui.tex(icon).ok() && s.rfind("Legendary ", 0) == 0) icon = "icons/skills/" + slugOf("Grand Master " + s.substr(10)) + ".png";
                if (!ui.tex(icon).ok()) icon = "act_magic";
                Rect r = at(n++);
                if (tile(ui, r, icon, on ? 4 : -1, pickedSpell_ == s)) { pickedSpell_ = s; hasPick_ = false; note_.clear(); }
                if (ui.hovered(r)) hover_ = s;
            }
        } else {
            const void* under = nullptr;
            for (Gear* gp : sorted()) {
                Gear& g = *gp;
                Rect r = at(n++);
                bool sel = hasPick_ && picked_.same(g);
                if (tile(ui, r, sh.itemIcon(g.name), g.rank, sel)) { seen(sh, g); picked_ = g; hasPick_ = true; pickedSpell_.clear(); note_.clear(); }
                if (r.y >= grid.y - r.h * 0.5f && r.bottom() <= grid.bottom() + r.h * 0.5f) sh.r.seenInPack(g.id);   // shown: new until the pack's closed, not after
                if (ui.hovered(r)) {
                    hover_ = g.name; under = g.id;
                    if (hoverId_ != g.id) { hoverId_ = g.id; hoverAt_ = sh.time; }
                    else if (sh.time - hoverAt_ > 0.35) seen(sh, g);   // rested on, not just crossed
                }
                if (g.fresh) {
                    // In the corner and no wider than half the square, whatever the text size: the picture stays in view.
                    float ns = 8;
                    while (ns > 5.5f && ui.textWidth("NEW", ns) + ui.dp(4) > r.w * 0.5f) ns -= 0.25f;
                    float nh = ui.lineH(ns), nw = ui.textWidth("NEW", ns) + ui.dp(4);
                    Rect b{r.x, r.y, nw, nh};
                    ui.c.fill(b, Color{30, 18, 4, 255});
                    ui.c.fill(b.inset(ui.dp(1)), Color::hex(0xFFF2C14E));
                    ui.text("NEW", b.cx(), b.cy() - ui.lineH(ns) * 0.46f, ns, Color::hex(0xFF2A1A08), Align::CENTER);
                }
            }
            if (!under) hoverId_ = nullptr;
        }
        // Empty squares fill out the pack, Diablo-style.
        int rows = std::max(5, (n + cols - 1) / cols);
        while (n < rows * cols) tile(ui, at(n++), "", -1, false, false, false);
        ui.endScroll();
        packH_ = rows * (cell + gap);
        (void) sh;
    }

    void drawCard(Ui& ui, Shell& sh, Rect p) {
        ui.panel(p);
        Rect in{p.x + ui.dp(26), p.y + ui.dp(22), p.w - ui.dp(52), p.h - ui.dp(42)};
        Rect actions{in.x, in.bottom() - ui.dp(38), in.w, ui.dp(38)};
        bool hasActions = !pickedSpell_.empty() || (hasPick_ && !picked_.name.empty());
        Rect body{in.x, in.y, in.w, (hasActions ? actions.y - ui.dp(6) : in.bottom()) - in.y};
        float off = ui.beginScroll("inventory_card", body, cardH_);
        float y = body.y - off;
        float w = body.w - ui.dp(8);
        auto line = [&](const std::string& s, float size, Color c, float padTop = 0) {
            y += padTop;
            y += ui.textBox(s, {body.x, y, w, 0}, size, c);
        };
        ButtonStyle goldSmall = smallGold(); goldSmall.textSize = 11;
        ButtonStyle steel = steelButton(); steel.textSize = 11;

        if (!pickedSpell_.empty()) {
            const std::string s = pickedSpell_;
            bool on = std::find(onBar_.begin(), onBar_.end(), s) != onBar_.end();
            line(s, 14, col::goldLight);
            line(on ? "On your spell bar" : "Known spell", 11, col::textDim);
            if (sh.r.isWardSpell(s) && sh.r.blockWardName() == s) line("On your block", 11, col::textDim);
            if (!note_.empty()) line(note_, 11, col::gold, ui.dp(4));
            ui.endScroll();
            cardH_ = y + off - body.y;
            // A ward can go on the block instead (or as well): it comes up whenever you guard.
            const bool ward = sh.r.isWardSpell(s), onBlock = ward && sh.r.blockWardName() == s;
            if (ward) {
                Rect half{actions.x + actions.w / 2 + ui.dp(3), actions.y, actions.w / 2 - ui.dp(3), actions.h};
                actions.w = actions.w / 2 - ui.dp(3);
                if (ui.button(half, onBlock ? "TAKE OFF BLOCK" : "PUT ON BLOCK", steel)) { sh.r.setBlockWard(onBlock ? "" : s); note_ = onBlock ? "" : "It comes up whenever you guard, and drains mana while held."; }
            }
            if (ui.button(actions, on ? "REMOVE FROM BAR" : "PUT ON SPELL BAR", goldSmall)) {
                if (on || !sh.r.areSpellSlotsFull(s)) { sh.r.toggleSpellEquip(s); refresh(sh); note_.clear(); }
                else note_ = "Its slots are full (four for skills, two for ultimates).";
            }
            return;
        }
        if (!hasPick_) {
            totals(ui, body, y, w);
            ui.endScroll();
            cardH_ = y + off - body.y;
            return;
        }
        const Gear g = picked_;
        if (g.name.empty()) {   // an empty slot
            line(kSlotNames[g.slot], 14, col::goldLight);
            line("Nothing worn here.", 11, col::textDim);
            std::string fits;
            for (auto& it : items_) if (!it.worn && it.slot == g.slot) fits += (fits.empty() ? "" : ", ") + it.name;
            line(fits.empty() ? "Nothing in your pack goes here." : "In your pack for this slot: " + fits, 11, col::text, ui.dp(6));
            ui.endScroll();
            cardH_ = y + off - body.y;
            return;
        }
        line(g.name, 14, rankColour(g.rank));
        std::string kind;
        auto add = [&](const std::string& s) { if (!s.empty()) kind += (kind.empty() ? "" : "  \xC2\xB7  ") + s; };
        if (g.rank >= 0 && g.rank < 7) add(rankName(g.rank));
        add(kSlotNames[g.slot]);
        if (g.armour > 0 && g.armour < 4) add(std::string(kArmourNames[g.armour]) + " armour");
        if (g.weapon > 0 && g.weapon < 4 && (g.slot == 9 || g.slot == 10)) add(kWeaponNames[g.weapon]);
        line(kind, 10, col::textDim);
        const Gear* other = g.worn ? nullptr : worn(g.slot);
        if (!g.worn) line(other ? "Compared with your " + other->name : "Nothing worn in this slot", 10, col::textDim, ui.dp(2));
        y += ui.dp(4);
        bool cmp = !g.worn;
        auto stat = [&](const char* label, float v, float was, bool pct) {
            if (std::fabs(v) < 0.001f && (!cmp || std::fabs(was) < 0.001f)) return;
            auto show = [&](float x) {
                char b[32];
                if (pct) snprintf(b, sizeof b, "%d%%", (int) std::lround(x * 100));
                else if (std::fabs(x) >= 10) snprintf(b, sizeof b, "%d", (int) std::lround(x));
                else snprintf(b, sizeof b, "%.1f", x);
                return std::string(b);
            };
            ui.text(label, body.x, y, 12, col::text);
            float rx = body.x + w;
            if (cmp) {
                float d = v - was;
                if (std::fabs(d) > 0.0005f) {
                    std::string ds = std::string("  ") + (d > 0 ? "+" : "-") + show(std::fabs(d));
                    rx -= ui.text(ds, rx, y + ui.dp(1), 11, d > 0 ? col::up : col::down, Align::RIGHT);
                }
            }
            ui.text(show(v), rx, y, 12, col::goldLight, Align::RIGHT);
            y += ui.lineH(12);
        };
        stat("Damage", g.damage, other ? other->damage : 0, false);
        stat("Defence", g.defence, other ? other->defence : 0, false);
        stat("Attack", g.attack, other ? other->attack : 0, false);
        stat("Intelligence", g.intel, other ? other->intel : 0, false);
        stat("Constitution", g.con, other ? other->con : 0, false);
        stat("Block", g.block, other ? other->block : 0, true);
        line("Durability " + std::to_string((int) std::lround(g.durability)) + " / " + std::to_string((int) std::lround(g.maxDurability)) +
             "   \xC2\xB7   Sockets " + std::to_string(g.socketsUsed) + " / " + std::to_string(g.sockets), 10, col::textDim, ui.dp(6));
        for (auto& t : g.traits) line(t, 11, col::gold);
        ui.endScroll();
        cardH_ = y + off - body.y;

        Rect main{actions.x, actions.y, actions.w - ui.dp(4) - ui.dp(70), actions.h};
        Rect tot{main.right() + ui.dp(4), actions.y, ui.dp(70), actions.h};
        if (g.worn) {
            if (ui.button(main, "TAKE OFF", steel) && sh.r.unequipSlot(g.slot)) { hasPick_ = false; refresh(sh); }
        } else if (ui.button(main, other ? "EQUIP (SWAP)" : "EQUIP", goldSmall)) {
            if (sh.r.quickSpellBars(g.index))
                sh.toast("Your quick attack is " + sh.r.getQuickChoice() + ": empty hands or a mage's staff only. Take it off in Skills first", 4.5f);
            if (sh.r.equipInventoryItem(g.index)) { hasPick_ = false; refresh(sh); }
        }
        if (ui.button(tot, "TOTALS", steel)) { hasPick_ = false; pickedSpell_.clear(); }
    }

    // Nothing picked: what everything worn adds up to, and the effects in play.
    void totals(Ui& ui, Rect body, float& y, float w) {
        ui.text("WHAT YOU WEAR", body.x, y, 12, col::gold);
        y += ui.lineH(12);
        std::vector<std::vector<std::string>> fx;
        for (auto& r : rows_) {
            auto f = splitBar(r);
            if (f[0] == "T" && f.size() >= 3) {
                y += ui.dp(1);
                float lw = ui.text(f[1], body.x, y, 11, col::text);
                if (lw + ui.dp(8) + ui.textWidth(f[2], 11) > w) y += ui.lineH(11);   // (large text: the figure under its name)
                ui.text(f[2], body.x + w, y, 11, col::goldLight, Align::RIGHT);
                y += ui.lineH(11) + ui.dp(1);
            } else if (f[0] == "F" && f.size() >= 2) fx.push_back(f);
        }
        y += ui.dp(10);
        ui.text("ACTIVE EFFECTS", body.x, y, 12, col::gold);
        y += ui.lineH(12) + ui.dp(2);
        if (fx.empty()) { y += ui.textBox("None yet.", {body.x, y, w, 0}, 10, col::textDim); }
        for (auto& e : fx) {
            std::string s;
            for (size_t i = 1; i < e.size(); i++) s += (i > 1 ? "|" : "") + e[i];
            bool warn = !s.empty() && s[0] == '!';
            if (warn) s = s.substr(1);
            y += ui.dp(2);
            y += ui.textBox("\xE2\x80\xA2  " + s, {body.x, y, w, 0}, 10, warn ? col::down : col::text);
            y += ui.dp(2);
        }
        std::string ranks;
        for (int i = 0; i < kRankCount; i++) ranks += (i ? ", " : "") + std::string(rankName(i));
        y += ui.dp(10);
        y += ui.textBox("Click an item or a slot to see it on its own. A rank's colour runs under each icon: " + ranks + ".",
                        {body.x, y, w, 0}, 9.5f, col::textDim);
    }

    std::vector<std::string> rows_, known_, onBar_;
    std::vector<Gear> items_;
    Gear picked_;
    bool hasPick_ = false;
    std::string pickedSpell_, note_, header_, stones_, hover_;
    int filter_ = 0, sort_ = 0;
    std::set<const void*> newHere_;      // the pieces still marked NEW on this visit
    const void* hoverId_ = nullptr; double hoverAt_ = 0;
    float packH_ = 0, cardH_ = 0;
    bool first_ = true;
    double lastRefresh_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeInventory() { return std::make_unique<Inventory>(); }

}  // namespace ui
