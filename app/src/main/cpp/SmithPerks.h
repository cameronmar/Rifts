#ifndef RIFTS_SMITHPERKS_H
#define RIFTS_SMITHPERKS_H

// What the Blacksmith skill tree gives at the anvil, beyond the Smithing
// number itself (docs/SETTLEMENT.md, section 7).
//
// Each of the five Smithing nodes (SkillTreeData::kSmithingTree) carries two
// perks, earned when that node reaches a level. The forging techniques are
// earned the same way (ForgeCraft::techniques); the perks here are about the
// risk: a bigger and longer-lasting hot spot to hit, fewer critical fails,
// and less lost when one happens.
//
// Rules and numbers only (placeholders), no Character/Item/JNI.

#include <vector>

namespace SmithPerks {

enum Perk {
    STEADY_HANDS, CAREFUL_WORK,      // Novice
    BANK_THE_FIRE, SALVAGE,          // Apprentice
    STONE_SENSE, SURE_GRIP,          // Journeyman
    MASTERS_EYE, HOLD_THE_LINE,      // Master
    PERFECT_STRIKE, LIVING_STEEL,    // Grand Master
    kPerkCount
};

struct Def {
    int node;            // index into kSmithingTree
    int level;           // that node's level
    const char* name;
    const char* about;
};

inline const Def& def(int perk) {
    static const Def k[kPerkCount] = {
        {0, 8,  "Steady Hands",   "The hot spot on the anvil is 12% bigger"},
        {0, 16, "Careful Work",   "Critical fails are a fifth rarer"},
        {1, 15, "Bank the Fire",  "The steel stays hot 15% longer"},
        {1, 30, "Salvage",        "A failed rank-up gives one bar back; a flawed forging gives half its bars back"},
        {2, 25, "Stone Sense",    "1 in 4 failed rank-ups leaves the mana stone whole"},
        {2, 45, "Sure Grip",      "A critical fail never costs more than one rank"},
        {3, 30, "Master's Eye",   "Critical fails are rarer again, by three tenths"},
        {3, 60, "Hold the Line",  "1 in 3 critical fails is caught: nothing is lost"},
        {4, 30, "Perfect Strike", "A rank-up struck at 90% or better has 1 chance in 5 of gaining two ranks"},
        {4, 70, "Living Steel",   "Steel and orichalcum rank-ups can't critically fail"},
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
    float critMult() const { return (has[CAREFUL_WORK] ? 0.8f : 1.0f) * (has[MASTERS_EYE] ? 0.7f : 1.0f); }
    bool safeTier(int tier) const { return has[LIVING_STEEL] && tier < kLivingSteelTiers; }
};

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
