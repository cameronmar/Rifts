#ifndef RIFTS_SMITHPERKS_H
#define RIFTS_SMITHPERKS_H

// What the Blacksmith skill tree gives at the anvil, beyond the Smithing
// number itself (docs/SETTLEMENT.md, section 7).
//
// A rank (Novice to Legendary, SkillTreeData::kSmithingTree) is held once the
// one before it is mastered. Reaching a rank opens its metal and a technique
// (WeaponTempering.h, ForgeCraft::techniques). Inside each rank are perks,
// earned at a level of that rank: a bigger and longer-lasting hot spot to
// hit, fewer critical fails, and less lost when one happens.
//
// Rules and numbers only (placeholders), no Character/Item/JNI.

#include <vector>

namespace SmithPerks {

enum Perk {
    STEADY_HANDS,                    // Novice
    BANK_THE_FIRE, SALVAGE,          // Apprentice
    CAREFUL_WORK, STONE_SENSE,       // Journeyman
    SURE_GRIP, MASTERS_EYE,          // Master
    HOLD_THE_LINE, PERFECT_STRIKE,   // Grand Master
    LIVING_STEEL, LEGENDS_HAND,      // Legendary
    kPerkCount
};

struct Def {
    int node;            // index into kSmithingTree: the rank
    int level;           // that rank's level
    const char* name;
    const char* about;
};

inline const Def& def(int perk) {
    static const Def k[kPerkCount] = {
        {0, 5,  "Steady Hands",   "The hot spot on the anvil is 12% bigger"},
        {1, 5,  "Bank the Fire",  "The steel stays hot 15% longer"},
        {1, 10, "Salvage",        "A failed rank-up gives one bar back; a flawed forging gives half its bars back"},
        {2, 8,  "Careful Work",   "Critical fails are a fifth rarer"},
        {2, 15, "Stone Sense",    "1 in 4 failed rank-ups leaves the mana stone whole"},
        {3, 10, "Sure Grip",      "A critical fail never costs more than one rank"},
        {3, 20, "Master's Eye",   "Critical fails are rarer again, by three tenths"},
        {4, 13, "Hold the Line",  "1 in 3 critical fails is caught: nothing is lost"},
        {4, 25, "Perfect Strike", "A rank-up struck at 90% or better has 1 chance in 5 of gaining two ranks"},
        {5, 15, "Living Steel",   "Steel and orichalcum rank-ups can't critically fail"},
        {5, 30, "Legend's Hand",  "Critical fails and flawed pieces are halved"},
    };
    return k[perk < 0 || perk >= kPerkCount ? 0 : perk];
}

constexpr float kStoneSenseChance = 0.25f;
constexpr float kHoldChance = 0.34f;
constexpr float kPerfectStrikeChance = 0.20f;
constexpr float kPerfectStrikeAccuracy = 0.90f;
constexpr int kLivingSteelTiers = 2;   // steel and orichalcum

struct Set {
    bool has[kPerkCount] = {};
    float spot() const { return has[STEADY_HANDS] ? 1.12f : 1.0f; }       // on the anvil's hot spot
    float cool() const { return has[BANK_THE_FIRE] ? 1.15f : 1.0f; }      // on how long it stays hot
    float critMult() const { return (has[CAREFUL_WORK] ? 0.8f : 1.0f) * (has[MASTERS_EYE] ? 0.7f : 1.0f) * (has[LEGENDS_HAND] ? 0.5f : 1.0f); }
    bool safeTier(int tier) const { return has[LIVING_STEEL] && tier < kLivingSteelTiers; }
};

// The rank held: the last one whose earlier ranks are all mastered. `caps`: each rank's top level.
inline int rankHeld(const std::vector<int>& nodeLevels, const int* caps) {
    int rank = 0;
    while (rank + 1 < (int) nodeLevels.size() && nodeLevels[rank] >= caps[rank]) ++rank;
    return rank;
}

// nodeLevels: the level of each kSmithingTree node, in order.
inline Set of(const std::vector<int>& nodeLevels) {
    Set s;
    for (int p = 0; p < kPerkCount; ++p) {
        const Def& d = def(p);
        s.has[p] = d.node < (int) nodeLevels.size() && nodeLevels[d.node] >= d.level;
    }
    return s;
}

} // namespace SmithPerks

#endif //RIFTS_SMITHPERKS_H
