// The character creator (CharacterCreator.kt + character_creator.xml, MainActivity.setupStartFlow's creator
// callbacks). The engine draws the character behind this screen (Renderer::beginCreator), so the middle stays
// clear: the tabs and their panel on the left, the name and BEGIN on the right; dragging anywhere else turns
// the character. Every change goes straight to Renderer::updateCreator so the model follows the picks.
// Indices match the native enums: Order (0 Sentinel, 1 Warden, 2 Templar), Origin, StartingKit, Attribute.
#include "../Screens.h"

#include "Renderer.h"

#include <cstdlib>

namespace ui {

namespace {

struct Choice { const char* title; const char* desc; };

const Choice kOrders[] = {
    {"Sentinels", "The watch on the rifts. Sentinels hunt whatever crosses into the realm and end it before it can take root, and in their hands spell and blade are one weapon.\n\"Let us strike first, and strike true.\""},
    {"Wardens", "Keepers of the roads and the people on them. Wardens go wherever they are needed and learn whatever the work asks - scout, healer, soldier, smith.\n\"Let us be ready for anything.\""},
    {"Templars", "The shield of the realm. Templars hold the line so that others may live, warding the weak with steel and spell alike.\n\"Let our strength stand strong against the tides.\""},
};
// Order attribute leans, by Attribute (mirrors Character::applyCreation).
const int kOrderAttributes[3][6] = {{10, 0, 0, 10, 10, 0}, {3, 3, 3, 3, 3, 3}, {10, 0, 10, 10, 0, 0}};
constexpr int kOrderSkillPoints = 5;
const std::vector<std::string> kOrderSkillNames[3] = {
    {"Recruit Swordsman", "Recruit Berserker", "Recruit Marksman", "Ember Spark", "Water Jet", "Gust Slash", "Stone Fling"},
    {},
    {"Warmth Ward", "Aqueous Veil", "Zephyr Guard", "Rocky Hide"},
};
const char* kOrderSkillPoolName[3] = {"Sentinel attack points", "", "Templar ward points"};
const Choice kOrigins[] = {
    {"Soldier", "Drilled with sword and shield.\nSword skill +3, Strength +1, Constitution +1."},
    {"Hedge Mage", "Taught yourself the elements.\nEach element's first spell +1, Intelligence +2."},
    {"Smith's Apprentice", "Raised at the anvil.\nSmithing +3, Strength +1, Constitution +1, extra iron and steel."},
    {"Hunter", "Lived off the wilds with a bow.\nMarksman +3, Dexterity +2."},
    {"Wanderer", "Walked every road there is.\nAthletics +3, Luck +1, Dexterity +1, 150 gold."},
    {"Acolyte", "Served at a sanctuary.\nSupport magic +3, Defense +1, Intelligence +1."},
};
const Choice kKits[] = {
    {"Sword", "One hand; spells from the other."},
    {"Greatsword", "Two hands: slow, heavy, wide swings."},
    {"Longbow", "Shoot from range; spells from the off hand."},
    {"Unarmed", "Fists, kicks and spells. +2 attribute points."},
    {"Mage's staff", "Casting only: tap to cast, hold to charge. Fists until your magic wakes."},
};
const char* kAttributeNames[6] = {"Strength", "Defense", "Constitution", "Dexterity", "Intelligence", "Luck"};
const char* kAttributeHints[6] = {"Damage, reach, swing speed", "Damage taken", "Health; heavy armour needs it",
                                  "Swing speed, damage, reach, criticals", "Spell power and mana", "Drops and criticals"};
const int kOriginAttributes[6][6] = {{1, 0, 1, 0, 0, 0}, {0, 0, 0, 0, 2, 0}, {1, 0, 1, 0, 0, 0},
                                     {0, 0, 0, 2, 0, 0}, {0, 0, 0, 1, 0, 1}, {0, 1, 0, 0, 1, 0}};
// The first skill of every tree (SkillTreeData.h); later tiers open in game once these reach level 5.
struct SkillChoice { const char* name; const char* label; };
struct SkillGroup { const char* group; std::vector<SkillChoice> choices; };
const std::vector<SkillGroup> kSkillGroups = {
    {"Weapons", {{"Recruit Swordsman", "One-handed"}, {"Recruit Berserker", "Two-handed"}, {"Recruit Marksman", "Bow"}, {"Recruit Defender", "Shield"}}},
    {"Fire", {{"Ember Spark", "Attack"}, {"Warmth Ward", "Defence"}, {"Kindled Heart", "Passive"}}},
    {"Water", {{"Water Jet", "Attack"}, {"Aqueous Veil", "Defence"}, {"Flowing Vigor", "Passive"}}},
    {"Wind", {{"Gust Slash", "Attack"}, {"Zephyr Guard", "Defence"}, {"Light Step", "Passive"}}},
    {"Earth", {{"Stone Fling", "Attack"}, {"Rocky Hide", "Defence"}, {"Sturdy Stance", "Passive"}}},
    {"Crafts and arts", {{"Novice Blacksmith", "Smithing"}, {"Novice Enchanter", "Enchanting"}, {"Novice Warden", "Support magic"},
                         {"Novice Conjurer", "Summoning"}, {"Novice Alterist", "Alteration"}, {"Novice Shaper", "Transfiguration"},
                         {"Novice Athlete", "Athletics"}, {"Novice Shadow", "Sneak"}, {"Novice Locksmith", "Lockpicking"},
                         {"Novice Appraiser", "Appraisal"}, {"Novice Cartographer", "Cartography"}}},
};
// Origin skill leans (mirrors Character::applyCreation).
const std::vector<std::pair<const char*, int>> kOriginSkills[6] = {
    {{"Recruit Swordsman", 3}},
    {{"Ember Spark", 1}, {"Water Jet", 1}, {"Gust Slash", 1}, {"Stone Fling", 1}},
    {{"Novice Blacksmith", 3}},
    {{"Recruit Marksman", 3}},
    {{"Novice Athlete", 3}},
    {{"Novice Warden", 3}},
};
// Colours: 0 keeps the body texture's own.
const uint32_t kSkinTones[] = {0, 0xF6D5C3, 0xE3B08F, 0xC98B62, 0xA2683F, 0x7B4A2B, 0x55321D, 0x3A2215};
const uint32_t kHairColors[] = {0, 0x17110E, 0x3A2719, 0x7A4A22, 0x8E3B1C, 0xD8B56A, 0xA9A6A1, 0xEDEBE4};
const uint32_t kEyeColors[] = {0, 0x3B2414, 0x7A5A2A, 0x4E7A3A, 0x3D6FA8, 0x7C8A96, 0xB8862A, 0x5B4A8A};
// Body types (Cameron, 18 Dec 2026: four whole people per gender, recoloured for skin and hair, with tattoos;
// claude/body-types.md - the names are placeholders). Appearance::bodyType; a type not built yet shows the Warden.
const std::vector<std::string> kBodyNames[2] = {{"Lean", "Athletic", "Broad", "Heavy"}, {"Lean", "Athletic", "Strong", "Sturdy"}};
// Tattoos [placeholder designs]: Appearance::tattoo, inked on the arms and shoulders.
const std::vector<std::string> kTattooNames = {"None", "Banded arms", "Rune sleeve", "Shoulder mark"};
const char* kRandomNames[] = {"Aren", "Kaela", "Doran", "Mira", "Tamsin", "Corvin", "Ysolde", "Bran",
                              "Liora", "Edric", "Senna", "Halric", "Rowan", "Isra", "Caden", "Elowen"};
const char* kTabNames[6] = {"Order", "Origin", "Look", "Kit", "Stats", "Skills"};

constexpr int kCreationPoints = 30;        // Character::kCreationAttributePoints
constexpr int kCreationSkillPoints = 10;   // Character::kCreationSkillPoints

std::vector<SkillChoice> skillList() {
    std::vector<SkillChoice> out;
    for (auto& g : kSkillGroups) for (auto& c : g.choices) out.push_back(c);
    return out;
}

class Creator : public Screen {
public:
    Creator() : skills_(skillList()) { open(); }
    const char* name() const override { return "creator"; }
    bool pausesWorld() const override { return false; }   // the character keeps breathing
    bool onBack(Shell& sh) override {
        if (!sh.ui.focus.empty()) { sh.ui.focus.clear(); return false; }
        sh.creatorCancelled();
        return false;
    }

    void draw(Ui& ui, Shell& sh) override {
        float W = (float) ui.width(), H = (float) ui.height();
        float pad = ui.dp(10);
        Rect tabsR{pad, pad, ui.dp(112), H - 2 * pad};
        Rect panelR{tabsR.right() + ui.dp(6), pad, ui.dp(290), H - 2 * pad};
        Rect rightR{W - ui.dp(200) + pad, pad, ui.dp(200) - 2 * pad, H - 2 * pad};
        drag(ui, {tabsR.x, tabsR.y, panelR.right() - tabsR.x, tabsR.h}, rightR);

        // The tabs: a column of buttons, centred.
        float th = ui.dp(42), tg = ui.dp(4);
        float ty = tabsR.cy() - (6 * th + 5 * tg) * 0.5f;
        for (int i = 0; i < 6; i++) {
            Rect b{tabsR.x, ty + i * (th + tg), tabsR.w, th};
            ButtonStyle st = i == tab_ ? goldButton() : steelButton();
            st.text = i == tab_ ? col::goldLight : col::text;
            st.textSize = 13;
            if (ui.button(b, kTabNames[i], st)) showTab(i);
        }

        // The tab's panel.
        ui.panel(panelR);
        Rect in{panelR.x + ui.dp(22), panelR.y + ui.dp(14), panelR.w - ui.dp(44), panelR.h - ui.dp(34)};
        std::string title, hint;
        heading(title, hint);
        ui.text(title, in.cx(), in.y, 15, col::gold, Align::CENTER);
        float hy = in.y + ui.lineH(15) + ui.dp(2);
        hy += ui.textBox(hint, {in.x, hy, in.w, 0}, 10, col::textDim, Align::CENTER);
        Rect body{in.x, hy + ui.dp(6), in.w, in.bottom() - hy - ui.dp(6)};
        std::string sid = "creator_tab" + std::to_string(tab_);
        float off = ui.beginScroll(sid, body, contentH_[tab_]);
        float y = body.y - off;
        Rect cr{body.x, y, body.w - ui.dp(8), 0};   // room for the scroll thumb
        switch (tab_) {
            case 0: y = choiceList(ui, cr, kOrders, 3, order_, [&](int i) { if (order_ != i) std::fill(levels_.begin(), levels_.end(), 0); order_ = i; }); break;
            case 1: y = choiceList(ui, cr, kOrigins, 6, origin_, [&](int i) { origin_ = i; }); break;
            case 2: y = lookPanel(ui, cr); break;
            case 3: y = choiceList(ui, cr, kKits, 5, kit_, [&](int i) { kit_ = i; }); break;
            case 4: y = attributePanel(ui, cr); break;
            case 5: y = skillPanel(ui, cr); break;
        }
        ui.endScroll();
        contentH_[tab_] = y + off - body.y + ui.dp(4);

        // The right column: the name, then (at the foot) the summary, lessons, BEGIN and BACK.
        Rect nameBox{rightR.x, rightR.y, rightR.w, ui.dp(76)};
        ui.panel(nameBox, "ui_box");
        ui.text("NAME", nameBox.x + ui.dp(12), nameBox.y + ui.dp(8), 11, col::gold);
        Rect field{nameBox.x + ui.dp(12), nameBox.y + ui.dp(30), nameBox.w - ui.dp(24) - ui.dp(40), ui.dp(36)};
        if (ui.textField("creator_name", field, name_, 20)) filterName();
        if (ui.focus == "creator_name" && ui.in.enter) ui.focus.clear();
        if (ui.iconButton({field.right() + ui.dp(4), field.y, ui.dp(36), ui.dp(36)}, "ui_dice", "ui_slot_small"))
            name_ = kRandomNames[rand() % 16];

        float by = rightR.bottom();
        Rect back{rightR.x, by - ui.dp(40), rightR.w, ui.dp(40)};
        Rect begin{rightR.x, back.y - ui.dp(4) - ui.dp(46), rightR.w, ui.dp(46)};
        Rect lessons{rightR.x, begin.y - ui.dp(8) - ui.dp(34), rightR.w, ui.dp(34)};
        std::string sum = std::string(kOrders[order_].title) + "  \xC2\xB7  " + kOrigins[origin_].title + "\n" + kKits[kit_].title;
        float sumH = 0;
        for (auto& line : split(sum)) sumH += ui.font.wrap(line, ui.dp(11), rightR.w - ui.dp(20)).size() * ui.lineH(11);
        Rect sumR{rightR.x, lessons.y - ui.dp(6) - sumH - ui.dp(16), rightR.w, sumH + ui.dp(16)};
        ui.panel(sumR, "ui_box");
        float sy = sumR.y + ui.dp(8);
        for (auto& line : split(sum)) sy += ui.textBox(line, {sumR.x + ui.dp(10), sy, sumR.w - ui.dp(20), 0}, 11, col::text, Align::CENTER);
        ButtonStyle ls = steelButton(); ls.textSize = 11;
        if (ui.button(lessons, skipLessons_ ? "Lessons: skip (I know how to fight)" : "Lessons: on", ls)) skipLessons_ = !skipLessons_;
        if (ui.button(begin, "Begin", goldButton())) { onBegin(sh); return; }
        ButtonStyle bs = steelButton(); bs.textSize = 12;
        if (ui.button(back, "Back", bs)) { ui.focus.clear(); sh.creatorCancelled(); return; }

        float midX = (panelR.right() + rightR.x) * 0.5f;
        ui.textShadow("Drag to turn", midX, H - ui.dp(10) - ui.lineH(11), 11, col::textDim, Align::CENTER);

        if (dirty_) sendPreview();
    }

private:
    // --- state (fresh each time the creator opens)
    void open() {
        skipLessons_ = false; faceFocus_ = false;
        order_ = 1; origin_ = 0; kit_ = 0; gender_ = 0; skin_ = hair_ = eyes_ = 0; body_ = 1; tattoo_ = 0;
        height_ = 1.0f; build_ = 1.0f; muscle_ = 0.0f;
        std::fill(std::begin(attributes_), std::end(attributes_), 0);
        levels_.assign(skills_.size(), 0);
        name_ = kRandomNames[rand() % 16];
        tab_ = 0;
        dirty_ = true;
    }

    void showTab(int i) {
        if (i != tab_) faceFocus_ = false;
        tab_ = i;
        dirty_ = true;
    }

    void sendPreview() {
        dirty_ = false;
        // The Look tab shows the bare body so skin, hair and shape read clearly; the weapon comes out from the Kit tab on.
        Appearance a;
        a.gender = gender_ == 1 ? Gender::FEMALE : Gender::MALE;
        a.skin = skin_ & 0xFFFFFF; a.hair = hair_ & 0xFFFFFF; a.eyes = eyes_ & 0xFFFFFF;
        a.face = 0; a.hairStyle = 0;
        a.bodyType = body_; a.tattoo = tattoo_;
        a.height = std::clamp(height_, 0.85f, 1.15f);
        a.build = std::clamp(build_, 0.85f, 1.15f);
        a.muscle = std::clamp(muscle_, -0.5f, 1.0f);
        Renderer::updateCreator(order_, kit_, a, tab_ == 2, tab_ >= 3);
        Renderer::setCreatorCloseUp(tab_ == 2 && faceFocus_);
    }

    void onBegin(Shell& sh) {
        std::string name = trim(name_);
        if (name.empty()) { sh.toast("Give your character a name"); return; }
        if (order_ != 1 && orderSkillUsed() < kOrderSkillPoints) {
            sh.toast(std::string("Spend your ") + kOrderSkillPoolName[order_] + " on the Skills tab first");
            showTab(5);
            return;
        }
        sh.ui.focus.clear();
        sendPreview();   // the last pick is in
        Renderer::setSkipLessons(skipLessons_);
        CreationChoices c;
        c.name = name;
        c.origin = (Origin) std::clamp(origin_, 0, (int) Origin::COUNT - 1);
        for (int i = 0; i < 6; i++) c.attributes[i] = attributes_[i];
        for (size_t i = 0; i < skills_.size(); i++) if (levels_[i] > 0) c.skills.emplace_back(skills_[i].name, levels_[i]);
        Renderer::finishCreator(c);
        sh.creatorDone(name);
    }

    // Dragging anywhere off the panels turns the character.
    void drag(Ui& ui, Rect left, Rect right) {
        if (ui.in.pressed && !ui.blocked_ && !left.has(ui.in.mx, ui.in.my) && !right.has(ui.in.mx, ui.in.my)) {
            dragging_ = true; lastX_ = ui.in.mx;
            if (!ui.focus.empty()) ui.focus.clear();
        }
        if (dragging_ && ui.in.down) {
            float dx = ui.in.mx - lastX_;
            if (dx != 0) Renderer::rotateCreator(dx / ui.s * 0.9f);
            lastX_ = ui.in.mx;
        }
        if (!ui.in.down) dragging_ = false;
    }

    // --- the panels (each returns the y under what it drew)
    void heading(std::string& title, std::string& hint) {
        switch (tab_) {
            case 0: title = "CHOOSE YOUR ORDER"; hint = "Your order sets your quests, ranks and first armour. Your skills decide what you become."; break;
            case 1: title = "ORIGIN"; hint = "Where you came from before your order found you."; break;
            case 2: title = "APPEARANCE"; hint = "Armour is set aside while you choose."; break;
            case 3: title = "STARTING WEAPON"; hint = "Every weapon can be learned later; this is the one in your hand."; break;
            case 4: {
                int left = kCreationPoints - attrSum();
                title = "ATTRIBUTES";
                hint = std::to_string(left) + " of " + std::to_string(kCreationPoints) + " points left. Right-click + or - for 5. Unspent points keep.";
                break;
            }
            case 5: {
                int freeLeft = freeSkillCap() - freeSkillUsed();
                int orderLeft = order_ == 1 ? 0 : kOrderSkillPoints - orderSkillUsed();
                title = "SKILLS";
                hint = std::to_string(freeLeft) + " of " + std::to_string(freeSkillCap()) + " free points left";
                if (order_ != 1) hint += "  \xC2\xB7  " + std::to_string(orderLeft) + " of " + std::to_string(kOrderSkillPoints) + " " + kOrderSkillPoolName[order_] + " (marked)";
                hint += ". A skill at 5 opens the next in its tree.";
                break;
            }
        }
    }

    template <class F>
    float choiceList(Ui& ui, Rect c, const Choice* list, int n, int current, F pick) {
        float y = c.y;
        for (int i = 0; i < n; i++) {
            y += ui.dp(5);
            float descH = 0;
            for (auto& line : split(list[i].desc)) descH += ui.font.wrap(line, ui.dp(10.5f), c.w - ui.dp(20)).size() * ui.lineH(10.5f);
            Rect card{c.x, y, c.w, ui.dp(6) + ui.lineH(13) + descH + ui.dp(7)};
            ui.panel(card, i == current ? "ui_box_lit" : "ui_box");
            if (ui.hovered(card) && i != current) ui.c.fill(card.inset(ui.dp(3)), Color{227, 184, 92, 18});
            ui.text(list[i].title, card.x + ui.dp(10), card.y + ui.dp(6), 13, col::gold);
            float ly = card.y + ui.dp(6) + ui.lineH(13);
            for (auto& line : split(list[i].desc)) ly += ui.textBox(line, {card.x + ui.dp(10), ly, card.w - ui.dp(20), 0}, 10.5f, col::text);
            if (ui.clicked(card)) { pick(i); dirty_ = true; }
            y += card.h;
        }
        return y;
    }

    float sectionLabel(Ui& ui, Rect c, float y, const std::string& s) {
        y += ui.dp(6);
        ui.text(s, c.x, y, 11, col::gold);
        return y + ui.lineH(11) + ui.dp(3);
    }

    // Toggle cards, two per row.
    template <class F>
    float optionRows(Ui& ui, Rect c, float y, const std::vector<std::string>& labels, int current, F pick) {
        float w = (c.w - ui.dp(6)) * 0.5f;
        for (size_t i = 0; i < labels.size(); i++) {
            int r = (int) i / 2, k = (int) i % 2;
            Rect b{c.x + k * (w + ui.dp(6)), y + r * ui.dp(37), w, ui.dp(32)};
            bool on = (int) i == current;
            ui.panel(b, on ? "ui_box_lit" : "ui_box");
            if (ui.hovered(b) && !on) ui.c.fill(b.inset(ui.dp(3)), Color{227, 184, 92, 18});
            ui.text(labels[i], b.cx(), b.cy() - ui.lineH(12) * 0.42f, 12, on ? col::goldLight : col::text, Align::CENTER);
            if (ui.clicked(b)) { pick((int) i); dirty_ = true; }
        }
        return y + ((labels.size() + 1) / 2) * ui.dp(37) - ui.dp(5);
    }

    // A disc of colour, drawn in thin bands (the canvas has no circles).
    void disc(Ui& ui, Rect r, uint32_t rgb) {
        int bands = std::max(6, (int) r.h);
        float rad = r.w * 0.5f;
        for (int k = 0; k < bands; k++) {
            float y0 = r.y + r.h * k / bands, y1 = r.y + r.h * (k + 1) / bands;
            float dy = (y0 + y1) * 0.5f - r.cy();
            float half = std::sqrt(std::max(0.0f, rad * rad - dy * dy));
            Rect band{r.cx() - half, y0, half * 2, y1 - y0};
            if (rgb == 0) {   // "as made": the texture's own colour
                float t0 = (band.x - r.x) / r.w, t1 = (band.right() - r.x) / r.w;
                auto mix = [](float t) {
                    return Color{(uint8_t) (0xE6 + (0x6B - 0xE6) * t), (uint8_t) (0xBB + (0x52 - 0xBB) * t), (uint8_t) (0xA6 + (0x36 - 0xA6) * t), 255};
                };
                ui.c.gradient(band, mix(t0), mix(t1), true);
            } else ui.c.fill(band, Color{(uint8_t) (rgb >> 16), (uint8_t) (rgb >> 8), (uint8_t) rgb, 255});
        }
    }

    // Colours in the steel-and-gold socket ring, lit when it's the chosen one.
    template <class F>
    float swatchRow(Ui& ui, Rect c, float y, const uint32_t* palette, int n, uint32_t current, F pick) {
        float size = ui.dp(26), gap = ui.dp(4);
        for (int i = 0; i < n; i++) {
            Rect r{c.x + i * (size + gap), y, size, size};
            bool sel = palette[i] == current;
            ui.c.imageFit(ui.tex(sel ? "ui_badge_lit" : "ui_socket_ring"), r, ui.hovered(r) ? Color{255, 245, 225, 255} : col::white);
            disc(ui, r.inset(ui.dp(5)), palette[i]);
            if (ui.clicked(r)) { pick(palette[i]); dirty_ = true; }
        }
        return y + size;
    }

    template <class F>
    float slider(Ui& ui, Rect c, float y, const char* label, float value, float lo, float hi, F set) {
        y = sectionLabel(ui, c, y, label);
        float v = value;
        if (ui.slider(std::string("creator_") + label, {c.x + ui.dp(12), y, c.w - ui.dp(24), ui.dp(24)}, v, lo, hi)) { set(v); dirty_ = true; }
        return y + ui.dp(26);
    }

    float lookPanel(Ui& ui, Rect c) {
        float y = c.y;
        y = sectionLabel(ui, c, y, "Body");
        y = optionRows(ui, c, y, {"Male", "Female"}, gender_, [&](int i) { gender_ = i; faceFocus_ = false; });
        y = sectionLabel(ui, c, y, "Body type");
        y = optionRows(ui, c, y, kBodyNames[gender_], body_, [&](int i) { body_ = i; faceFocus_ = false; });
        y = sectionLabel(ui, c, y, "Skin");
        y = swatchRow(ui, c, y, kSkinTones, 8, skin_, [&](uint32_t v) { skin_ = v; faceFocus_ = true; });
        y = sectionLabel(ui, c, y, "Hair colour");
        y = swatchRow(ui, c, y, kHairColors, 8, hair_, [&](uint32_t v) { hair_ = v; faceFocus_ = true; });
        y = sectionLabel(ui, c, y, "Tattoos");
        y = optionRows(ui, c, y, kTattooNames, tattoo_, [&](int i) { tattoo_ = i; faceFocus_ = false; });
        return y;
    }

    // The gold sign on the kit's small box: a click steps by one, a right-click by five.
    int stepButton(Ui& ui, Rect r, bool plus, bool enabled) {
        ui.panel(r, "ui_box", enabled ? (ui.hovered(r) ? Color{255, 245, 225, 255} : col::white) : Color{255, 255, 255, 90});
        ui.c.imageFit(ui.tex(plus ? "ui_plus" : "ui_minus"), Rect::centered(r.cx(), r.cy(), ui.dp(14), ui.dp(14)),
                      enabled ? col::white : Color{255, 255, 255, 90});
        if (!enabled) return 0;
        if (ui.clicked(r)) return 1;
        if (ui.in.rightPressed && ui.hovered(r)) return 5;
        return 0;
    }

    float attributePanel(Ui& ui, Rect c) {
        int left = kCreationPoints - attrSum();
        float y = c.y;
        for (int i = 0; i < 6; i++) {
            y += ui.dp(4);
            int fromOrigin = kOriginAttributes[origin_][i], fromOrder = kOrderAttributes[order_][i];
            std::string sub = kAttributeHints[i];
            std::string sources;
            if (fromOrder > 0) sources += "+" + std::to_string(fromOrder) + " order";
            if (fromOrigin > 0) sources += (sources.empty() ? "" : ", ") + std::string("+") + std::to_string(fromOrigin) + " origin";
            if (!sources.empty()) sub += "  \xC2\xB7  " + sources;
            float labelW = c.w - ui.dp(8) - ui.dp(30) - 2 * ui.dp(38);
            float subH = ui.font.wrap(sub, ui.dp(9.5f), labelW).size() * ui.lineH(9.5f);
            Rect row{c.x, y, c.w, std::max(ui.dp(38), ui.dp(6) + ui.lineH(12) + subH + ui.dp(4))};
            ui.panel(row, attributes_[i] > 0 ? "ui_box_lit" : "ui_box");
            ui.text(kAttributeNames[i], row.x + ui.dp(8), row.y + ui.dp(4), 12, col::gold);
            ui.textBox(sub, {row.x + ui.dp(8), row.y + ui.dp(4) + ui.lineH(12), labelW, 0}, 9.5f, col::textDim);
            float bx = row.right() - ui.dp(4) - 2 * ui.dp(34) - ui.dp(4);
            ui.text(std::to_string(attributes_[i] + fromOrigin + fromOrder), bx - ui.dp(8), row.cy() - ui.lineH(13) * 0.42f, 13, col::text, Align::RIGHT);
            int dn = stepButton(ui, {bx, row.cy() - ui.dp(16), ui.dp(34), ui.dp(32)}, false, attributes_[i] > 0);
            int up = stepButton(ui, {bx + ui.dp(38), row.cy() - ui.dp(16), ui.dp(34), ui.dp(32)}, true, left > 0);
            if (dn) attributes_[i] -= std::min(dn, attributes_[i]);
            if (up) attributes_[i] += std::min(up, left);
            y += row.h;
        }
        return y;
    }

    // How the skill points split: the order's own pool fills first from the skills it allows (as
    // Character::applyCreation spends them).
    int freeSkillCap() const { return kCreationSkillPoints + (order_ == 1 ? kOrderSkillPoints : 0); }
    bool isOrderSkill(const std::string& n) const {
        for (auto& s : kOrderSkillNames[order_]) if (s == n) return true;
        return false;
    }
    int orderSkillUsed() const {
        if (order_ == 1) return 0;
        int sum = 0;
        for (size_t i = 0; i < skills_.size(); i++) if (isOrderSkill(skills_[i].name)) sum += levels_[i];
        return std::min(kOrderSkillPoints, sum);
    }
    int freeSkillUsed() const {
        int sum = 0;
        for (int v : levels_) sum += v;
        return sum - orderSkillUsed();
    }
    int attrSum() const { int s = 0; for (int v : attributes_) s += v; return s; }

    float skillPanel(Ui& ui, Rect c) {
        int freeLeft = freeSkillCap() - freeSkillUsed();
        int orderLeft = order_ == 1 ? 0 : kOrderSkillPoints - orderSkillUsed();
        float y = c.y;
        size_t index = 0;
        for (auto& g : kSkillGroups) {
            y = sectionLabel(ui, c, y, g.group);
            for (auto& choice : g.choices) {
                size_t i = index++;
                bool orderSkill = isOrderSkill(choice.name);
                int bonus = 0;
                for (auto& [n, v] : kOriginSkills[origin_]) if (choice.name == std::string(n)) bonus = v;
                Rect row{c.x, y, c.w, ui.dp(6) + ui.lineH(12) + ui.lineH(9.5f)};
                ui.panel(row, levels_[i] > 0 ? "ui_box_lit" : "ui_box");
                ui.text(orderSkill ? std::string(choice.label) + "  \xE2\x9C\xA6" : std::string(choice.label), row.x + ui.dp(8), row.y + ui.dp(3), 12, col::gold);
                ui.text(choice.name, row.x + ui.dp(8), row.y + ui.dp(3) + ui.lineH(12), 9.5f, col::textDim);
                float bx = row.right() - ui.dp(4) - 2 * ui.dp(34) - ui.dp(4);
                std::string val = std::to_string(levels_[i] + bonus) + (bonus > 0 ? "  (+" + std::to_string(bonus) + " origin)" : "");
                ui.text(val, bx - ui.dp(8), row.cy() - ui.lineH(11) * 0.42f, 11, col::text, Align::RIGHT);
                int canAdd = freeLeft + (orderSkill ? orderLeft : 0);
                int dn = stepButton(ui, {bx, row.cy() - ui.dp(16), ui.dp(34), ui.dp(32)}, false, levels_[i] > 0);
                int up = stepButton(ui, {bx + ui.dp(38), row.cy() - ui.dp(16), ui.dp(34), ui.dp(32)}, true, canAdd > 0);
                if (dn) levels_[i] -= std::min(dn, levels_[i]);
                if (up) levels_[i] += std::min(up, canAdd);
                y += row.h + ui.dp(3);
            }
        }
        return y;
    }

    // --- small things
    static std::vector<std::string> split(const std::string& s) {
        std::vector<std::string> out;
        size_t a = 0;
        while (true) {
            size_t b = s.find('\n', a);
            out.push_back(s.substr(a, b == std::string::npos ? std::string::npos : b - a));
            if (b == std::string::npos) break;
            a = b + 1;
        }
        return out;
    }
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(' '), b = s.find_last_not_of(' ');
        return a == std::string::npos ? "" : s.substr(a, b - a + 1);
    }
    // Letters, digits, spaces, apostrophes and hyphens (CharacterCreator's input filter).
    void filterName() {
        std::string out;
        for (char ch : name_) {
            unsigned char u = (unsigned char) ch;
            if (u >= 128 || std::isalnum(u) || ch == ' ' || ch == '\'' || ch == '-') out += ch;
        }
        name_ = out;
    }

    std::vector<SkillChoice> skills_;
    std::vector<int> levels_;
    int order_ = 1, origin_ = 0, kit_ = 0, gender_ = 0, body_ = 1, tattoo_ = 0;
    uint32_t skin_ = 0, hair_ = 0, eyes_ = 0;
    float height_ = 1, build_ = 1, muscle_ = 0;
    int attributes_[6] = {};
    int tab_ = 0;
    bool faceFocus_ = false, skipLessons_ = false, dirty_ = true;
    std::string name_;
    float contentH_[6] = {};
    bool dragging_ = false;
    float lastX_ = 0;
};

}  // namespace

std::unique_ptr<Screen> makeCreator() { return std::make_unique<Creator>(); }

}  // namespace ui
