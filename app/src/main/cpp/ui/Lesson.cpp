// The lessons' panel (TutorialView.kt, docs/TUTORIAL.md): what to do now, with a gem for each lesson; the control
// it's about beats (swells and settles) until it's used. Between lessons the same panel introduces a control the
// first time the story gives it. The PC's words: click, the keys. Drawn in the HUD's lesson box (Hud.cpp).
#include "Shell.h"

#include <algorithm>
#include <cmath>

#include "Renderer.h"
#include "Tutorial.h"

namespace ui {

namespace {

constexpr int ATTACK = 1, PARRY = 2, WAKE = 3, MAGIC = 4, DODGE = 5, ROLL = 6, FINISH = 7;
constexpr int kLessons = 5;
constexpr double kTipSecs = 6.0;

const char* iconFor(int step) {
    switch (step) {
        case PARRY: return "act_parry";
        case WAKE: case MAGIC: return "act_magic";
        case DODGE: return "act_dodge";
        case ROLL: return "act_roll";
        default: return "act_attack";
    }
}

float overshootT(float t, float tension) {
    t = std::clamp(t, 0.0f, 1.0f) - 1.0f;
    return t * t * ((tension + 1) * t + tension) + 1.0f;
}

}  // namespace

// Controls the story has just given: one tip each, in turn (TutorialView.introduce, in the PC's keys).
void Shell::introduce(int gained) {
    auto tip = [&](int bit, const char* t, const std::string& l, const char* icon) { if (gained & bit) tips_.push_back({t, l, icon}); };
    auto k = [&](Act a) { return keys.label(a); };
    tip(HudUnlock::MAGIC, "Magic", k(Act::SKILL1) + ", " + k(Act::SKILL2) + ", " + k(Act::SKILL3) + " and " + k(Act::SKILL4) + " cast your spells.", "act_magic");
    tip(HudUnlock::DODGE, "Dodge", k(Act::DODGE) + ": a quick sidestep as a blow comes.", "act_dodge");
    tip(HudUnlock::ROLL, "Roll", k(Act::ROLL) + " rolls you clear.", "act_roll");
    tip(HudUnlock::HEAL, "Healing potions", k(Act::HEAL) + " drinks one. You carry three, and they fill again after a fight.", "icons/items/health_potion.png");
    tip(HudUnlock::QUESTS, "Quests", k(Act::JOURNAL) + " opens your journal. AUTO runs you to the next objective.", "hud_quests");
    tip(HudUnlock::TARGET, "Lock on", k(Act::TARGET) + " locks you on to an enemy. Again for the next one. Hold it to let go.", "hud_target");
    tip(HudUnlock::MENU, "Your menu", "Click the lion for your character, pack and skills (" + k(Act::CHARACTER) + ", " + k(Act::INVENTORY) + ", " + k(Act::SKILLS) + "). You have points to spend.", "lion_icon_character");
    tip(HudUnlock::DUNGEONS, "Dungeons", "Replay a dungeon's stages from the lion's menu.", "hq_icon_dungeons");
    tip(HudUnlock::FORGE, "The forge", "Make and improve your gear. It's in the lion's menu.", "lion_icon_forge");
    tip(HudUnlock::ULTIMATE, "Ultimates", "Each kill fills the ring. When it's full, press " + k(Act::ULT1) + ".", "hud_ultimate");
    tip(HudUnlock::SETTLEMENT, "Your settlement", "There's ground above the den to build on. It's in the lion's menu.", "lion_icon_hq");
    tip(HudUnlock::COMMAND, "The war table", "Territories, research and daily contracts are on the lion menu's table.", "hq_icon_territories");
}

// The lesson now (Renderer::tutorialShown): step, blows landed, lessons done, praise showing, managed or moved on.
void Shell::drawLesson(Rect box, bool visible) {
    int word = lessonDebug >= 0 ? lessonDebug : r.tutorialShown();
    int step = word & 15;
    std::string title, line, icon;
    bool gems = false;
    int done = 0;
    pulseWhat_ = 0;
    const int boss = (word >> 16) & 3;   // the Proctor's lessons (Simulation::bossLessonNow_): the blow is coming in slowly
    if (boss && visible) {
        static const char* kTitle[4] = {"", "Perfect parry", "Perfect dodge", "Perfect roll"};
        title = kTitle[boss];
        line = boss == 1 ? keys.press(Act::GUARD) + " just as it lands. A perfect parry lays him open."
             : boss == 2 ? keys.press(Act::DODGE) + " just as it lands. A kick goes through a guard."
                         : keys.press(Act::ROLL) + " just as it lands. His heavy blow goes through a guard.";
        icon = iconFor(boss == 1 ? PARRY : boss == 2 ? DODGE : ROLL);
        pulseWhat_ = boss == 3 ? 4 : 3;
        if (word != lessonShown_) { lessonShown_ = word; tipUntil_ = 0; lessonPopAt_ = time; sfx("coin"); }
    } else if (step == 0 || step == WAKE || !visible) {
        lessonShown_ = -1;
        if (step != 0 || !visible) return;
        // Hurt, with a potion and never having drunk one: it says so till they do.
        const int potions = r.flasksShown();
        const bool hurt = (r.hudUnlocks() & HudUnlock::HEAL) && !(potions >> 12 & 1) && (potions & 15) > 0 && r.pcHud_.hp > 0 && r.pcHud_.hp < 0.65f * r.pcHud_.hpMax;
        if (hurt) {
            if (!potionAsked_) { potionAsked_ = true; lessonPopAt_ = time; sfx("coin"); }
            pulseWhat_ = 5;
            title = "You're hurt"; line = "Get clear of them. " + keys.press(Act::HEAL) + " to drink a potion."; icon = "icons/items/health_potion.png";
        } else {
        // Between lessons: the tips, one at a time.
        if (time >= tipUntil_) {
            if (tips_.empty()) return;
            tip_ = tips_.front(); tips_.erase(tips_.begin());
            tipUntil_ = time + kTipSecs;
            lessonPopAt_ = time;
            sfx("coin");
        }
        title = tip_.title; line = tip_.line; icon = tip_.icon;
        }
    } else {
        int hits = (word >> 4) & 15;
        done = (word >> 8) & 15;
        bool praise = ((word >> 12) & 1) == 1, managed = ((word >> 13) & 1) == 1;
        if (word != lessonShown_) {
            bool fresh = lessonShown_ < 0 || (lessonShown_ & 15) != step;
            lessonShown_ = word;
            tipUntil_ = 0;
            if (fresh || praise) { lessonPopAt_ = time; if (praise && managed) sfx("quest"); }
        }
        gems = true;
        if (praise) { title = managed ? "Well done" : "We'll move on"; line = managed ? "" : "Keep trying that one as you fight."; icon = iconFor(step - 1); }
        else switch (step) {
            case ATTACK: title = "Attack"; line = keys.press(Act::ATTACK) + " to strike him. " + std::to_string(hits) + " of 3"; break;
            case PARRY: title = "Parry"; line = "As he swings, the ring flashes. " + keys.press(Act::GUARD) + " right then, and strike while he's open."; break;
            case MAGIC: title = "Magic"; line = keys.press(Act::SKILL1) + " to cast your new spell at him."; break;
            case DODGE: title = "Dodge"; line = keys.press(Act::DODGE) + " as he swings, and the blow misses."; break;
            case ROLL: title = "Roll"; line = "Move, then: " + keys.press(Act::ROLL) + " to roll clear."; break;
            case FINISH: title = "Keep them safe"; line = "Use everything you've learned."; break;
            default: break;
        }
        if (!praise) icon = iconFor(step);
        // What to use beats until it's used: 1 the attack, 2 the first skill, 3 Shift, 4 Q.
        if (!praise && step != FINISH) pulseWhat_ = step == MAGIC ? 2 : step == DODGE || step == PARRY ? 3 : step == ROLL ? 4 : 1;
    }
    if (title.empty()) return;

    // The panel: the step's picture in a socket, the title and the gems, the line under them; it pops in.
    float pt = (float) (time - lessonPopAt_) / 0.22f;
    float k = 0.92f + 0.08f * overshootT(pt, 1.4f), a = std::clamp(pt, 0.0f, 1.0f);
    float w = std::min(ui.dp(360), box.w), h = std::min(box.h, ui.dp(64));
    Rect p = Rect::centered(box.cx(), box.bottom() - h / 2, w * k, h * k);
    ui.panel(p, "ui_panel_small", col::white.alpha(a));
    Rect sock{p.x + ui.dp(12), p.cy() - ui.dp(22), ui.dp(44), ui.dp(44)};
    ui.c.imageFit(ui.tex("ui_action_button"), sock, col::white.alpha(a));
    ui.c.imageFit(icon.find('/') != std::string::npos ? ui.texRound(icon) : ui.tex(icon), sock.inset(ui.dp(9)), col::white.alpha(a));
    float tx = sock.right() + ui.dp(10), right = p.right() - ui.dp(14);
    float ty = line.empty() ? p.cy() - ui.lineH(14) * 0.45f : p.y + ui.dp(9);
    ui.textShadow(title, tx, ty, 14, col::goldLight.alpha(a));
    if (gems) {
        float g = ui.dp(15);
        for (int i = 0; i < kLessons; i++) {
            Rect gr{right - (kLessons - i) * (g + ui.dp(2)), ty + ui.dp(1), g, g};
            ui.c.imageFit(ui.tex(i < done ? "hud_ultimate" : "ui_socket_ring"), gr, col::white.alpha(a * (i < done ? 1.0f : 0.55f)));
        }
    }
    if (!line.empty()) {
        auto lines = ui.font.wrap(line, ui.dp(11), right - tx);
        float ly = ty + ui.lineH(14);
        for (size_t i = 0; i < lines.size() && i < 2; i++) { ui.textShadow(lines[i], tx, ly, 11, col::text.alpha(a)); ly += ui.lineH(11); }
    }
}

// The beat on what a lesson is about: 1.0 -> 1.16 and back, 0.42 s each way (TutorialView.beat).
float Shell::pulseScale(int what) const {
    if (pulseWhat_ != what) return 1.0f;
    float ph = std::fmod((float) time, 0.84f) / 0.42f;
    float tri = ph < 1 ? ph : 2 - ph;
    float e = tri * tri * (3 - 2 * tri);
    return 1.0f + 0.16f * e;
}

}  // namespace ui
