// The fighting style (MainActivity.showFightingStyle): the weapon in hand decides it. For most weapon kinds
// a choice of styles (kept on the character, it saves with them); for the sword, the mace and hammer and the
// mage's staff a message saying what decides the style instead. Greatsword styles are the default list
// (docs/WEAPON_STYLES_GREATSWORD.md). WeaponKind: 1 sword, 2 greatsword, 3 longsword, 4 spear, 5 katana,
// 6 twin blades, 7 daggers, 8 fist weapons, 9 chakram, 10 axe, 11 mace and hammer, 12 staff, 13 bow,
// 15 mage's staff.
#include "../Screens.h"

#include "Renderer.h"

namespace ui {

namespace {

struct StyleSet {
    std::string title;
    std::string message;                 // a message only (no choice)
    std::vector<std::string> options;
};

StyleSet styleFor(int kind) {
    switch (kind) {
        case 1: return {"Fighting style: sword", "With a sword, the shield you carry is the style: a buckler (sword and buckler), a scutum (the shield wall) or a round shield. Put one on from the inventory.", {}};
        case 5: return {"Fighting style: katana", "", {
            "Iaijutsu: the fight decided in the draw. The sword stays in its scabbard; tap to draw and cut in one motion, then the finishing cut; hold to wait, still, charging the draw. Drawn, hold to flick the blade and sheathe.",
            "Kenjutsu: clean stances, committed cuts. Tap for kesa-giri, kiri-age and the thrust; hold to rise to jodan; parry to answer with all three."}};
        case 9: return {"Fighting style: chakram", "", {
            "Nihang throws: two rings that curve in, strike up to three foes in turn and come back to the hand. Tap to throw (the third throws both); hold to spin a ring up on the finger and charge it.",
            "Hand-held ring: close, spinning slashes. Tap to slash and throw at close range; hold to catch a blade in the ring."}};
        case 10: return {"Fighting style: axe", "", {
            "Bearded axe and shield: hook their shield away, then strike. Tap to chop, combo and hook-chop; hold to yank their shield aside. (A Dane Axe always fights as the Dane axe: huge arcs, hold to hook and pull.)",
            "Thrown axe: tap to throw (three on the belt, picked up after the fight); the third throws on the run."}};
        case 11: return {"Fighting style: mace and hammer", "The weapon is the style: a Flanged Mace fights with a shield (the third blow stuns), a Pollaxe with hammer, spike, hook and haft (hold to block on the haft), a Great Hammer with huge swings and a ground slam. Blunt blows crush through armour and stagger.", {}};
        case 8: return {"Fighting style: fist weapons", "", {
            "Caestus boxing: heavy straight blows. Tap to jab, cross and come over the top; hold to slam the ground.",
            "Pankration: anything goes. Tap to strike, clinch and throw them over your hip; hold for knees; parry to pound them on the ground.",
            "Focus gauntlets: the hands shape the magic (your first spell, or raw force from mana). Tap to cast, then a palm strike; hold to charge a cast; parry to raise a ward."}};
        case 15: return {"Mage's staff", "Made for casting, never for blows. Tap to cast your quick attack spell (or your best first-level spell), hold to charge it, and parry to strike the ground with it.", {}};
        case 12: return {"Fighting style: staff", "", {
            "Quarterstaff: strong and simple. Tap for the overhead, the back end and the thrust; hold to take a blow on the haft.",
            "Bojutsu: spinning, both ends. Tap for the combo, the sweep and the vault; hold to keep the staff spinning."}};
        case 6: return {"Fighting style: twin blades", "", {
            "Double weave: both blades always moving. Tap for the scissor cut and the lunge; hold to keep the weave going (let go to spin).",
            "Long and short: sword and dagger. Tap to thrust and stab; hold to trap their weapon; parry with the dagger and strike in the same beat."}};
        case 7: return {"Fighting style: daggers", "", {
            "Reverse grip: close and relentless. Tap for slashes, the hook and the downward stab; hold to get behind them and stab.",
            "Dagger locks: catch the arm. Tap to break, disarm and throw; parry to catch and take their weapon.",
            "Thrown knives: tap to throw, the third a fan of three; hold to draw more from the belt."}};
        case 3: return {"Fighting style: longsword", "", {
            "Liechtenauer: strike first and keep it. Tap for the master cuts (chaining them pays); hold for Zornhau, Zwerchhau and a thrust.",
            "Fiore: guards and counters. Tap to cut and thrust, the third a grapple and throw; parry for the cross and the disarm.",
            "Armoured half-sword: hold to take the blade in the off hand; then short thrusts that find the gaps in armour, and the murder-stroke."}};
        case 4: return {"Fighting style: spear", "", {
            "Qiang: low and fast, the tip circling. Tap to thrust, circle and sweep; hold to spin and clear the ground.",
            "Fiore: clean guards. Tap to thrust from the guard; hold to change between the high and low guard.",
            "Spear and shield: close, behind a shield (put one on). Tap to stab over it; hold to raise it."}};
        case 13: return {"Fighting style: bow", "", {
            "Horse-archer: quick and on the move. Tap to shoot (on the run, or behind you as you move away); hold for three fast arrows.",
            "Longbow: heavy. Tap for a volley that lands on a crowd; hold to draw, keep holding to charge, let go to loose.",
            "Kyudo: still and precise. Tap for the full eight-stage shot; hold to raise and draw, let go for a critical."}};
    }
    return {"Fighting style: greatsword", "", {
        "Montante: flowing, never stops. Tap to cut; hold to keep the blade circling (step with the stick), let go to spin.",
        "Zweih\xC3\xA4nder: brutal and committed. Tap to cut; hold to take the blade in half-sword (thrust, pommel, hook), hold again to go back.",
        "Spadone: measured, guard to guard. Tap to cut; hold to change guard. Parry to answer at once."}};
}

class FightingStyle : public Screen {
public:
    const char* name() const override { return "style"; }

    void draw(Ui& ui, Shell& sh) override {
        if (first_) { open(sh); first_ = false; }
        ui.dim(Color{0, 0, 0, 150});
        float W = (float) ui.width(), H = (float) ui.height();
        float pw = std::min(W - ui.dp(40), ui.dp(520));
        float tw = pw - ui.dp(60);
        // Measure first, so the panel fits what it holds (and scrolls if it can't).
        float bodyH = 0;
        if (set_.options.empty()) bodyH = ui.font.wrap(set_.message, ui.dp(13.5f), tw).size() * ui.lineH(13.5f);
        else for (auto& o : set_.options) bodyH += ui.font.wrap(o, ui.dp(12.5f), tw - ui.dp(54)).size() * ui.lineH(12.5f) + ui.dp(22) + ui.dp(6);
        float chrome = ui.dp(64) + ui.dp(72);
        float ph = std::min(H - ui.dp(20), chrome + bodyH);
        Rect p = Rect::centered(W * 0.5f, H * 0.5f, pw, ph);
        ui.panel(p);
        ui.text(set_.title, p.cx(), p.y + ui.dp(24), 18, col::gold, Align::CENTER);
        Rect body{p.x + ui.dp(30), p.y + ui.dp(64), tw, ph - chrome};

        float bw = ui.dp(140), bh = ui.dp(40), by = p.bottom() - bh - ui.dp(22);
        if (set_.options.empty()) {
            ui.textBox(set_.message, body, 13.5f, col::text, Align::CENTER);
            if (ui.button({p.cx() - bw * 0.5f, by, bw, bh}, "OK", goldButton()) || ui.in.enter) sh.pop();
            return;
        }
        float off = ui.beginScroll("style_options", body, bodyH);
        float y = body.y - off;
        for (size_t i = 0; i < set_.options.size(); i++) {
            float th = ui.font.wrap(set_.options[i], ui.dp(12.5f), tw - ui.dp(54)).size() * ui.lineH(12.5f);
            Rect row{body.x, y, body.w - (bodyH > body.h ? ui.dp(8) : 0), th + ui.dp(22)};
            bool on = (int) i == pick_;
            ui.panel(row, on ? "ui_box_lit" : "ui_box");
            if (!on && ui.hovered(row)) ui.c.fill(row.inset(ui.dp(3)), Color{227, 184, 92, 22});
            // The radio: a socket ring, lit when chosen.
            Rect ring{row.x + ui.dp(10), row.cy() - ui.dp(13), ui.dp(26), ui.dp(26)};
            ui.c.imageFit(ui.tex(on ? "ui_badge_lit" : "ui_socket_ring"), ring);
            ui.textBox(set_.options[i], {row.x + ui.dp(44), row.y + ui.dp(11), row.w - ui.dp(54), 0}, 12.5f, on ? col::goldLight : col::text);
            if (ui.clicked(row)) pick_ = (int) i;
            y += row.h + ui.dp(6);
        }
        ui.endScroll();
        if (ui.button({p.cx() + ui.dp(8), by, bw, bh}, "Done", goldButton()) || ui.in.enter) { apply(sh); sh.pop(); return; }
        if (ui.button({p.cx() - ui.dp(8) - bw, by, bw, bh}, "Back")) { sh.pop(); return; }
    }

private:
    void open(Shell& sh) {
        kind_ = sh.r.heldWeaponKind();
        set_ = styleFor(kind_);
        int n = (int) set_.options.size();
        if (kind_ == 10) pick_ = sh.r.fightingStyle(10) == 2 ? 1 : 0;          // axe: 1 bearded, 2 thrown (0 the Dane axe)
        else if (kind_ == 12) pick_ = sh.r.fightingStyle(12) == 1 ? 1 : 0;     // (casting is the mage's staff's alone)
        else if (isStyled(kind_)) pick_ = sh.r.fightingStyle(kind_);
        else pick_ = sh.r.greatswordStyle();
        if (n > 0) pick_ = std::clamp(pick_, 0, n - 1);
    }
    static bool isStyled(int k) { return k == 3 || k == 4 || k == 5 || k == 6 || k == 7 || k == 8 || k == 9 || k == 13; }
    void apply(Shell& sh) {
        if (kind_ == 10) sh.r.setFightingStyle(10, pick_ == 1 ? 2 : 1);
        else if (kind_ == 12) sh.r.setFightingStyle(12, pick_);
        else if (isStyled(kind_)) sh.r.setFightingStyle(kind_, pick_);
        else sh.r.setGreatswordStyle(pick_);
    }

    StyleSet set_;
    int kind_ = 0, pick_ = 0;
    bool first_ = true;
};

}  // namespace

std::unique_ptr<Screen> makeFightingStyle() { return std::make_unique<FightingStyle>(); }

}  // namespace ui
