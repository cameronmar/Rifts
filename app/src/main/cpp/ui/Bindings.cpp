#include "Bindings.h"

namespace ui {

std::function<std::string(int)> Bindings::keyName;

namespace {
struct Row { const char* id; const char* what; int standard[Bindings::kSlots]; };
using namespace code;
// (keys by their USB numbers: A is 4 .. Z 29, 1 is 30 .. 4 33)
const Row kRows[(int) Act::COUNT] = {
    {"up", "Walk up", {26, 82, 0}}, {"down", "Walk down", {22, 81, 0}}, {"left", "Walk left", {4, 80, 0}}, {"right", "Walk right", {7, 79, 0}},
    {"look", "Look round (hold)", {RMB, 0, 0}}, {"view", "Change the view", {25, 0, PAD + 4}},
    {"zoomin", "Zoom in", {WHEEL_UP, 0, 0}}, {"zoomout", "Zoom out", {WHEEL_DOWN, 0, 0}},
    {"attack", "Attack", {LMB, 0, PAD + 0}}, {"heavy", "Heavy attack", {0, 0, PAD_RT}}, {"guard", "Guard / parry", {9, 0, PAD_LT}},
    {"roll", "Roll", {20, SPACE, PAD + 1}}, {"dodge", "Dodge", {225, 229, PAD + 13}}, {"target", "Next target", {43, 0, PAD + 14}},
    {"heal", "Drink a potion", {27, 0, PAD + 12}},
    {"skill1", "Skill 1", {30, 0, PAD + 2}}, {"skill2", "Skill 2", {31, 0, PAD + 3}}, {"skill3", "Skill 3", {32, 0, PAD + 9}}, {"skill4", "Skill 4", {33, 0, PAD + 10}},
    {"ult1", "Ultimate 1", {21, 0, PAD + 8}}, {"ult2", "Ultimate 2", {23, 0, PAD + 7}},
    {"use", "Talk, open, use", {8, 0, PAD + 11}}, {"inventory", "Inventory", {12, 0, 0}}, {"character", "Character", {6, 0, 0}},
    {"skills", "Skills", {14, 0, 0}}, {"journal", "Journal", {13, 0, 0}}, {"map", "Map", {16, 0, 0}}};
// Esc, F1 to F4, F11, F12, and the pad's Start and guide button always do the same thing.
bool kept(int c) { return c == ESC || (c >= 58 && c <= 61) || c == 68 || c == 69 || c == PAD + 5 || c == PAD + 6; }
}

void Bindings::reset() { for (int a = 0; a < (int) Act::COUNT; a++) for (int s = 0; s < kSlots; s++) b_[a][s] = kRows[a].standard[s]; }
int Bindings::standard(Act a, int slot) { return kRows[(int) a].standard[slot]; }
const char* Bindings::what(Act a) { return kRows[(int) a].what; }
std::string Bindings::key(Act a, int slot) { return std::string("bind_") + kRows[(int) a].id + "_" + std::to_string(slot); }
void Bindings::load(const std::function<int(const std::string&, int)>& setting) {
    for (int a = 0; a < (int) Act::COUNT; a++) for (int s = 0; s < kSlots; s++) b_[a][s] = setting(key((Act) a, s), kRows[a].standard[s]);
}

std::string Bindings::name(int c) const {
    if (c <= 0) return "";
    if (c == WHEEL_UP) return "Wheel up";
    if (c == WHEEL_DOWN) return "Wheel down";
    if (c == PAD_LT) return playStation ? "L2" : "LT";
    if (c == PAD_RT) return playStation ? "R2" : "RT";
    if (pad(c)) {
        static const char* xbox[] = {"A", "B", "X", "Y", "Back", "Guide", "Start", "LS", "RS", "LB", "RB", "D-Up", "D-Down", "D-Left", "D-Right",
                                     "Share", "P1", "P3", "P2", "P4", "Touchpad"};
        static const char* ps[] = {"Cross", "Circle", "Square", "Triangle", "Create", "PS", "Options", "L3", "R3", "L1", "R1", "D-Up", "D-Down", "D-Left", "D-Right",
                                   "Mic", "RB pad", "LB pad", "Fn R", "Fn L", "Touchpad"};
        int b = c - PAD;
        return b < 21 ? (playStation ? ps[b] : xbox[b]) : "Pad " + std::to_string(b);
    }
    if (mouse(c)) {
        int b = c - MOUSE;
        return b == 1 ? "LMB" : b == 2 ? "MMB" : b == 3 ? "RMB" : "Mouse " + std::to_string(b);
    }
    switch (c) {
        case 224: return "Ctrl"; case 225: return "Shift"; case 226: return "Alt";
        case 228: return "R Ctrl"; case 229: return "R Shift"; case 230: return "R Alt";
        default: break;
    }
    std::string n = keyName ? keyName(c) : "";
    if (n.rfind("Keypad ", 0) == 0) n = "Num " + n.substr(7);
    return n.empty() ? "Key " + std::to_string(c) : n;
}

std::string Bindings::label(Act a) const {
    const int* s = b_[(int) a];
    int c = onPad && s[2] ? s[2] : s[0] ? s[0] : s[1];
    return name(c);
}
std::string Bindings::press(Act a) const {
    std::string n = label(a);
    return n == "LMB" ? "Click" : n == "RMB" ? "Right-click" : n.empty() ? std::string("Use ") + what(a) : "Press " + n;
}

bool Bindings::take(int c) {
    const Act a = waiting; const int slot = waitSlot;
    const bool forPad = slot == 2;
    if (c == ESC) { cancel(); note.clear(); return false; }
    if (c == DEL) {
        cancel();
        note = std::string(what(a)) + ": cleared.";
        b_[(int) a][slot] = 0;
        return true;
    }
    if (kept(c)) { note = name(c) + " always does the same thing. Try another."; return false; }
    if (forPad != pad(c)) {
        if (forPad && mouse(c)) { cancel(); return false; }   // a click elsewhere: never mind
        note = forPad ? "That box is for the controller: press one of its buttons." : "That box is for a key or a mouse button.";
        return false;
    }
    if (wheel(c) && (a <= Act::LOOK || a == Act::GUARD)) { note = "The wheel can't be held: choose another for " + std::string(what(a)) + "."; return false; }
    if (c == LMB && a >= Act::INVENTORY) { note = "The left button works the menus: choose another for " + std::string(what(a)) + "."; return false; }
    cancel();
    int& mine = b_[(int) a][slot];
    if (mine == c) { note = std::string(what(a)) + " is already on " + name(c) + "."; return false; }
    note = std::string(what(a)) + ": " + name(c) + ".";
    // Whatever had it takes what this had, so nothing is lost without your knowing.
    for (int o = 0; o < (int) Act::COUNT; o++)
        for (int s = 0; s < kSlots; s++)
            if (b_[o][s] == c && !(o == (int) a && s == slot)) {
                b_[o][s] = mine;
                if (o != (int) a) note += std::string(" ") + what((Act) o) + (mine ? " is now " + name(mine) + "." : " has no button in that box now.");
            }
    mine = c;
    return true;
}

}  // namespace ui
