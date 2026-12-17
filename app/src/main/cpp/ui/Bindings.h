#ifndef RIFTS_UI_BINDINGS_H
#define RIFTS_UI_BINDINGS_H

#include <functional>
#include <string>

// What each key, mouse button and controller button does (Cameron, 16 Dec: "we need to be able to assign
// buttons, like gaming mice and game controllers"). One table: the PC's input (pc_main.cpp), the HUD's key
// chips, the lessons and the controls page all read it. Kept with the settings ("bind_<act>_<slot>").
namespace ui {

enum class Act {
    MOVE_UP, MOVE_DOWN, MOVE_LEFT, MOVE_RIGHT, LOOK, VIEW, ZOOM_IN, ZOOM_OUT,
    ATTACK, HEAVY, GUARD, ROLL, DODGE, TARGET, HEAL, SKILL1, SKILL2, SKILL3, SKILL4, ULT1, ULT2,
    USE, INVENTORY, CHARACTER, SKILLS, JOURNAL, MAP, COUNT
};

// A button, whatever it's on: a key is its scancode (USB's numbers, SDL's too).
namespace code {
constexpr int MOUSE = 1000;        // + 1 left, 2 middle, 3 right, 4 and 5 the side buttons, 6 on a gaming mouse's others
constexpr int LMB = MOUSE + 1, RMB = MOUSE + 3;
constexpr int WHEEL_UP = 1100, WHEEL_DOWN = 1101;
constexpr int PAD = 2000;          // + SDL_GamepadButton
constexpr int PAD_LT = 2100, PAD_RT = 2101;
constexpr int ESC = 41, SPACE = 44, DEL = 76;
inline bool mouse(int c) { return c >= MOUSE && c < PAD; }
inline bool pad(int c) { return c >= PAD; }
inline bool wheel(int c) { return c == WHEEL_UP || c == WHEEL_DOWN; }
}

class Bindings {
public:
    static constexpr int kSlots = 3;   // two for the keyboard and mouse, one for the controller
    Bindings() { reset(); }
    void reset();
    void load(const std::function<int(const std::string&, int)>& setting);
    int get(Act a, int slot) const { return b_[(int) a][slot]; }
    bool has(Act a, int c) const { for (int s = 0; s < kSlots; s++) if (c && b_[(int) a][s] == c) return true; return false; }
    static int standard(Act a, int slot);
    static const char* what(Act a);                      // "Roll"
    static std::string key(Act a, int slot);             // its name in the settings file
    std::string name(int c) const;                       // "Q", "Mouse 4", "LB"; "" for none
    // What to tell the player to press: on what they last used (onPad). "" if nothing's assigned.
    std::string label(Act a) const;
    std::string press(Act a) const;                      // "Click", "Press Q"

    // The controls page waits for a button: the next one pressed goes to this act and slot.
    Act waiting = Act::COUNT; int waitSlot = 0; double waitAt = 0;
    void wait(Act a, int slot, double now) { waiting = a; waitSlot = slot; waitAt = now; note.clear(); }
    void cancel() { waiting = Act::COUNT; }
    bool isWaiting() const { return waiting != Act::COUNT; }
    // A button while waiting. True: something changed (save it). Whatever it returns, the button is used up.
    bool take(int c);
    std::string note;                                    // what came of it, for the page to say

    bool onPad = false;                                  // the controller was used last
    bool playStation = false;                            // its buttons go by a PlayStation's names
    static std::function<std::string(int)> keyName;      // a key's name (the platform's)
private:
    int b_[(int) Act::COUNT][kSlots];
};

}  // namespace ui

#endif //RIFTS_UI_BINDINGS_H
