#ifndef RIFTS_WEAPONTEMPERING_H
#define RIFTS_WEAPONTEMPERING_H

// Ranking a weapon up at the forge (docs/SETTLEMENT.md, section 7).
//
// A weapon can be kept and improved for the whole game instead of being
// replaced. It climbs rank 1 to 10 in one metal, earns a title, an
// attribute and an effect at rank 10, then starts again at rank 1 in the
// next, rarer metal: steel, orichalcum, titanium, adamantium, mithril.
//
// Every attempt costs materials and rolls against the smith's skill and
// luck. A rank-up has a fixed number of attempts and the last one always
// succeeds, so a poor smith pays for more attempts, never forever.
//
// A failed attempt can also be a critical fail: the steel cracks and the
// weapon drops one or two ranks. Ranks 1, 4 and 7 are safe: a weapon never
// falls below the last of those it reached, and a finished metal (its title)
// is never lost.
//
// Each of the six Blacksmith ranks has its metal: Novice iron, Apprentice
// steel, Journeyman orichalcum, Master titanium, Grand Master adamantium,
// Legendary mithril. Work in your rank's metal critically fails 5% of the
// time, less in the metals below it. The metal one rank above can be
// attempted at a risk (15%); anything past that can't be worked at all.
// Luck, a better stone and good blows make a critical fail rarer; the
// Blacksmith tree's perks (SmithPerks.h) soften it.
//
// Rules and numbers only (placeholders), no Character/Item/JNI, so it can
// be unit-tested headless and moved into the Simulation split.

#include <algorithm>
#include "GameEnums.h"

namespace Tempering {

constexpr int kTierCount = 5;
constexpr int kMaxRank = 10;
constexpr int kMaxSmithLevel = 10;      // ForgeCraft::Smith::level / 10 (smithTen below): Smithing runs 1 to 100
inline int smithTen(int forgeSmithLevel) { return std::clamp(forgeSmithLevel / 10, 0, kMaxSmithLevel); }

// How far a metal is past the smith: `smithRank` is the Blacksmith rank held,
// 0 Novice to 5 Legendary, and each rank's metal is the MetalType of the same
// number. 0 or less: the smith's own level of work. 1: reaching. 2 and up: beyond them.
inline int metalGap(MetalType metal, int smithRank) { return (int) metal - std::clamp(smithRank, 0, 5); }
inline bool canWorkMetal(MetalType metal, int smithRank) { return metalGap(metal, smithRank) <= 1; }
constexpr float kCritAtRank = 0.05f;      // critical fails in the smith's own metal
constexpr float kCritReaching = 0.15f;    // and in the metal one rank above
constexpr float kCritPerRankBelow = 0.015f;
inline float critBase(int gap) {
    return gap >= 1 ? kCritReaching : std::max(0.01f, kCritAtRank + kCritPerRankBelow * gap);
}
constexpr int kMaxLuckCounted = 20;

inline MetalType tierMetal(int tier) {
    static const MetalType kMetals[kTierCount] = {MetalType::STEEL, MetalType::ORICHALCUM, MetalType::TITANIUM,
                                                  MetalType::ADAMANTIUM, MetalType::MITHRIL};
    return kMetals[std::clamp(tier, 0, kTierCount - 1)];
}

// Title a weapon carries once it has finished (reached rank 10 in) `tier`.
inline const char* tierTitle(int tier) {
    static const char* kTitles[kTierCount] = {"Tempered", "Gleaming", "Unyielding", "Indomitable", "Mythic"};
    return kTitles[std::clamp(tier, 0, kTierCount - 1)];
}

// Name of the effect granted with that title. Free of the save format's
// separator characters (, # | ;).
inline const char* tierEffect(int tier) {
    static const char* kEffects[kTierCount] = {"Keen: +5% critical hits", "Mana-charged: +5 pierce", "True-balanced: +10% critical hits",
                                               "Unbreakable: +100 durability", "Mythic edge: +25% damage"};
    return kEffects[std::clamp(tier, 0, kTierCount - 1)];
}

// Attempts allowed to go from `rank` to `rank + 1`: 5, 7, 9 ... 21.
// The last one is guaranteed.
inline int maxAttempts(int rank) {
    return 5 + 2 * (std::clamp(rank, 1, kMaxRank - 1) - 1);
}

inline bool smithCanWork(int tier, int smithRank) { return canWorkMetal(tierMetal(tier), smithRank); }

// Chance one attempt succeeds. Skill matters most, then the mana stone
// used, then luck; higher ranks and rarer metals are harder. `forgeBonus`:
// what a better forge adds (Town::forgeChanceBonus).
inline float successChance(int smithLevel, int luck, int tier, int rank, int stoneRank, float forgeBonus = 0.0f) {
    float chance = 0.20f
                 + 0.06f * std::clamp(smithLevel, 0, kMaxSmithLevel)
                 + 0.01f * std::clamp(luck, 0, kMaxLuckCounted)
                 + 0.05f * std::clamp(stoneRank, 0, 3)
                 - 0.03f * (std::clamp(rank, 1, kMaxRank) - 1)
                 - 0.08f * std::clamp(tier, 0, kTierCount - 1)
                 + forgeBonus;
    return std::clamp(chance, 0.05f, 0.95f);
}

// Striking the steel yourself: how well the blows landed (`accuracy`, the
// average of the anvil's blows, 0..1) moves the chance. Good blows add up
// to 15%, poor ones take up to 10% off. Ranking up without the anvil
// (accuracy < 0) leaves the chance as it is.
constexpr float kStrikeBonusMax = 0.15f;
inline float strikeBonus(float accuracy) {
    if (accuracy < 0.0f) return 0.0f;
    return 0.25f * (std::clamp(accuracy, 0.0f, 1.0f) - 0.4f);
}
inline float struckChance(float chance, float accuracy) {
    return std::clamp(chance + strikeBonus(accuracy), 0.05f, accuracy < 0.0f ? 0.95f : 0.98f);
}

// --- Critical fails ---
// The rank a weapon at `rank` can't fall below: 1, 4 or 7.
inline int safeRank(int rank) { return rank >= 7 ? 7 : rank >= 4 ? 4 : 1; }

// Chance that a FAILED attempt is a critical fail. Nothing to lose on a safe
// rank. `smithRank`: the Blacksmith rank held (see critBase). Struck by hand,
// the blows scale it: none at 90% or better, as it stands at 40%, up to 1.6
// times for misses. `perkMult`: SmithPerks::Set::critMult.
constexpr float kCleanStrike = 0.90f;
inline float critFailChance(int smithRank, int luck, int tier, int rank, int stoneRank, float accuracy, float perkMult = 1.0f) {
    rank = std::clamp(rank, 1, kMaxRank);
    if (rank <= safeRank(rank)) return 0.0f;
    float chance = critBase(metalGap(tierMetal(tier), smithRank))
                 - 0.0015f * std::clamp(luck, 0, kMaxLuckCounted)
                 - 0.01f * std::clamp(stoneRank, 0, 3);
    chance = std::clamp(chance, 0.01f, 0.30f);
    if (accuracy >= 0.0f) {
        if (accuracy >= kCleanStrike) return 0.0f;
        chance *= 1.6f - 1.5f * std::clamp(accuracy, 0.0f, 1.0f);
    }
    return chance * perkMult;
}

// Ranks a critical fail costs: one, or two about 3 times in 10 (`roll` in
// [0,1)), never past the safe rank. `sureGrip`: never more than one.
constexpr float kTwoRankChance = 0.30f;
inline int ranksLost(float roll, int rank, bool sureGrip) {
    int lost = (!sureGrip && roll < kTwoRankChance) ? 2 : 1;
    return std::clamp(lost, 0, rank - safeRank(rank));
}

// `failsSoFar` failed attempts already spent on this rank-up; `roll` in [0,1).
inline bool attemptSucceeds(float roll, float chance, int failsSoFar, int rank) {
    return failsSoFar + 1 >= maxAttempts(rank) || roll < chance;
}

struct AttemptCost {
    MetalType metal;   // the tier's metal, as ingots
    int metalCount;
    int ironCount;     // iron ingots on top, for every tier above steel
    int coal;
    int manaStones;    // of whichever rank the smith chooses
    int gold;
};

inline AttemptCost attemptCost(int tier) {
    tier = std::clamp(tier, 0, kTierCount - 1);
    // No coal yet: nothing gives coal before the settlement's mine (docs/SETTLEMENT.md, open question 1).
    return {tierMetal(tier), 2, tier > 0 ? 2 : 0, 0, 1, 100 * (tier + 1)};
}

// What each successful rank-up adds to the weapon.
inline float damagePerRank(int tier) { return 6.0f * (std::clamp(tier, 0, kTierCount - 1) + 1); }
inline float defensePerRank(int tier) { return 2.0f * (std::clamp(tier, 0, kTierCount - 1) + 1); }
// The attribute granted when a tier is finished: flat attack.
inline float attackForTier(int tier) { return 5.0f * (std::clamp(tier, 0, kTierCount - 1) + 1); }

// Smithing XP: the smith learns from every attempt, more from a success.
// (Smithing costs 500 XP a level at first; a forging gives 15 to 100.)
constexpr float kXpPerFail = 10.0f;
constexpr float kXpPerSuccess = 30.0f;

inline bool fullyTempered(int tier, int rank) { return tier >= kTierCount - 1 && rank >= kMaxRank; }

} // namespace Tempering

#endif //RIFTS_WEAPONTEMPERING_H
