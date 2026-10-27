#ifndef RIFTS_ORDERSYSTEM_H
#define RIFTS_ORDERSYSTEM_H

#include <string>
#include <vector>
#include "GameEnums.h"

// The three orders (Wardens, Sentinels, Templars) promote for different
// things. A rank-up needs, for the next rank: a completion percentage in
// each mastery the order values, a number of order contracts completed and a
// number of enemies defeated. Meeting all three unlocks the rank trial in
// Quell the Horde, where the player must reach a score to earn the rank.
//
// PLACEHOLDERS (to be replaced with the user's design): the rank titles (the
// generic MilitaryRank ladder), every number in kRankSteps, and the contract
// pools - stand-ins for each order's real quest lines.
namespace OrderSystem {

    // What an order can value. Each is measured as the share of the skill
    // levels available in its trees that the player has reached (see
    // Character::masteryPercent()).
    enum class Mastery {
        MAGIC,             // element offensive + passive branches, Summoning, Enchanting, Alteration, Transfiguration
        COMBAT,            // One-Handed, Two-Handed, Ranged
        PHYSICAL,          // Athleticism, Sneak
        CONDITIONING,      // Athleticism
        DEFENCE,           // Shield
        PROTECTION,        // Support
        DEFENSIVE_SPELLS,  // element defensive branches
    };

    inline const char* masteryName(Mastery m) {
        switch (m) {
            case Mastery::MAGIC: return "Magic mastery";
            case Mastery::COMBAT: return "Combat mastery";
            case Mastery::PHYSICAL: return "Physical skills";
            case Mastery::CONDITIONING: return "Physical conditioning";
            case Mastery::DEFENCE: return "Defence";
            case Mastery::PROTECTION: return "Protection";
            case Mastery::DEFENSIVE_SPELLS: return "Defensive spells";
        }
        return "";
    }

    inline std::vector<Mastery> valuedMasteries(Order order) {
        switch (order) {
            case Order::SENTINEL: return {Mastery::MAGIC, Mastery::COMBAT};
            case Order::TEMPLAR: return {Mastery::DEFENCE, Mastery::PROTECTION, Mastery::PHYSICAL,
                                         Mastery::CONDITIONING, Mastery::DEFENSIVE_SPELLS};
            case Order::WARDEN:
            default: return {Mastery::MAGIC, Mastery::PHYSICAL, Mastery::COMBAT};
        }
    }

    // Requirements to reach rank index r+1 (MilitaryRank order): mastery %
    // in every valued mastery, contracts completed, enemies defeated, and
    // the trial score.
    struct RankStep { float masteryPercent; int contracts; int kills; int trialScore; };
    constexpr RankStep kRankSteps[] = {
            {1.0f, 1, 30, 1500},       // -> Sergeant
            {3.0f, 3, 100, 3000},      // -> Lieutenant
            {7.0f, 6, 250, 5000},      // -> Captain
            {13.0f, 10, 600, 8000},    // -> Major
            {22.0f, 15, 1200, 12000},  // -> Colonel
            {35.0f, 22, 2500, 18000},  // -> General
    };
    constexpr int kRankStepCount = sizeof(kRankSteps) / sizeof(kRankSteps[0]);

    // Rank-trial scoring.
    constexpr int kScorePerKillRank = 100;   // x (enemy class + 1): foot soldier 100 ... general 500
    constexpr int kScorePerWave = 50;        // x the wave number cleared
    constexpr int kScoreParry = 75;
    constexpr int kScoreDodge = 25;

    // Order contracts: one active at a time, repeatable; each completion
    // counts toward the next rank.
    enum class ContractKind { SLAY, CLEAR_WAVES, SPELL_HITS, PARRIES, SLAY_LEADERS, WARDS, DODGES };
    struct ContractType { ContractKind kind; const char* title; const char* verb; int baseTarget; };

    inline std::vector<ContractType> contractPool(Order order) {
        switch (order) {
            case Order::SENTINEL: return {
                    {ContractKind::SPELL_HITS, "Spellwork", "Land spells on enemies", 12},
                    {ContractKind::SLAY_LEADERS, "Duel of Rank", "Defeat a captain or stronger", 1},
                    {ContractKind::PARRIES, "Vigil", "Parry enemy swings", 3}};
            case Order::TEMPLAR: return {
                    {ContractKind::PARRIES, "Bulwark", "Parry enemy swings", 4},
                    {ContractKind::WARDS, "Shield the Line", "Raise a ward in battle", 3},
                    {ContractKind::CLEAR_WAVES, "Endure", "Clear waves of the horde", 4}};
            case Order::WARDEN:
            default: return {
                    {ContractKind::SLAY, "Patrol", "Defeat enemies", 20},
                    {ContractKind::CLEAR_WAVES, "Hold the Rift", "Clear waves of the horde", 3},
                    {ContractKind::SPELL_HITS, "Arcane Drill", "Land spells on enemies", 10}};
        }
    }
}

#endif //RIFTS_ORDERSYSTEM_H
