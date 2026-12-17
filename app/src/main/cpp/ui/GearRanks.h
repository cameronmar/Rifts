// Gear's ranks as the player sees them (EquipmentRank), in one place: the name and the colour (Cameron, 17 Dec 2026).
#pragma once

#include "UiKit.h"

namespace ui {

constexpr int kRankCount = 7;
inline const char* rankName(int rank) {
    static const char* k[kRankCount] = {"Standard", "Good", "Fine", "Epic", "Unique", "Legendary", "Mythical"};
    return k[std::clamp(rank, 0, kRankCount - 1)];
}
inline Color rankColour(int rank) {   // grey, green, blue, purple, yellow, orange, red
    static const Color k[kRankCount] = {Color::hex(0xFF92959B), Color::hex(0xFF62D26F), Color::hex(0xFF5AA2FF), Color::hex(0xFFBE7BFF),
                                        Color::hex(0xFFFFE24A), Color::hex(0xFFFF8F2A), Color::hex(0xFFFF4B40)};
    return k[std::clamp(rank, 0, kRankCount - 1)];
}

}  // namespace ui
