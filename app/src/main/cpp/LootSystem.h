#ifndef RIFTS_LOOTSYSTEM_H
#define RIFTS_LOOTSYSTEM_H

#include <string>
#include <vector>
#include <random>
#include "GameEnums.h"
#include "Monster.h"
#include "Item.h"
#include "UtilityPerks.h"

struct DropResult {
    int gold;
    ManaStoneRank stoneRank;
    int stoneCount;
    std::vector<std::shared_ptr<Item>> gear;
    int componentCount;
};

// One thing out of a pile at a time (the loot window). Kinds: 0 gold, 1 mana stones (key: their rank),
// 2 components, 3 a piece of gear (key: which).
namespace Loot {
    enum Kind { GOLD, STONES, COMPONENTS, GEAR };
    inline bool empty(const DropResult& d) { return d.gold <= 0 && d.stoneCount <= 0 && d.componentCount <= 0 && d.gear.empty(); }
    inline DropResult take(DropResult& from, Kind kind, int key) {
        DropResult got{};
        got.stoneRank = from.stoneRank;
        switch (kind) {
            case GOLD: got.gold = from.gold; from.gold = 0; break;
            case STONES: if ((int) from.stoneRank == key) { got.stoneCount = from.stoneCount; from.stoneCount = 0; } break;
            case COMPONENTS: got.componentCount = from.componentCount; from.componentCount = 0; break;
            case GEAR:
                if (key >= 0 && key < (int) from.gear.size()) { got.gear.push_back(from.gear[key]); from.gear.erase(from.gear.begin() + key); }
                break;
        }
        return got;
    }
}

class LootSystem {
public:
    // perks: the killer's Appraisal perks (UtilityPerks.h), if any.
    static DropResult generateLoot(const Monster& monster, int luckLevel, int appraisalLevel, const UtilityPerks::Set* perks = nullptr) {
        DropResult result;

        // 1. Calculate Base Rates based on Monster Class
        float gearDropChance = 0.05f; // Very Low for Foot Soldier
        MonsterClass mc = monster.getMonsterClass();

        if (mc == MonsterClass::ELITE) gearDropChance = 0.15f;
        else if (mc == MonsterClass::CAPTAIN) gearDropChance = 1.0f; // Guaranteed
        else if (mc == MonsterClass::COMMANDER) gearDropChance = 1.0f;
        else if (mc == MonsterClass::GENERAL) gearDropChance = 1.0f;

        // 2. Luck Augmentation
        // Each 5 levels of Luck increases "Drop Level"
        // Fully upgraded Luck (level 10) increases rate by two levels
        if (luckLevel >= 5) gearDropChance += 0.20f;
        if (luckLevel >= 10) gearDropChance = 1.0f; // Max luck makes almost everything guaranteed

        // 3. Mana Stones (Based on Rank)
        result.stoneRank = ManaStoneRank::COMMON;
        if (mc == MonsterClass::ELITE) result.stoneRank = ManaStoneRank::UNCOMMON;
        else if (mc == MonsterClass::CAPTAIN) result.stoneRank = ManaStoneRank::RARE;
        else if (mc >= MonsterClass::COMMANDER) result.stoneRank = ManaStoneRank::LEGENDARY;

        // 4. Quantity Multipliers (Luck Level 10 triples drops)
        int quantityMult = (luckLevel >= 10) ? 3 : 1;

        result.gold = (10 + (int)mc * 50) * quantityMult;
        result.stoneCount = 1 * quantityMult;
        result.componentCount = (2 + (int)mc) * quantityMult;

        // Appraisal (UtilityPerks.h): Coin Sense, Keen Eye and Rare Finds, Stone Eye, Legend's Eye.
        if (perks) {
            result.gold = (int) (result.gold * perks->goldMult() + 0.5f);
            gearDropChance = (gearDropChance + perks->gearChanceAdd()) * perks->gearChanceMult();
            if (perks->has(UtilityPerks::APP_STONE_EYE) && mc >= MonsterClass::ELITE) result.stoneCount += 1;
            if (perks->has(UtilityPerks::APP_LEGEND_EYE) && result.stoneRank < ManaStoneRank::LEGENDARY && rand() % 10 == 0)
                result.stoneRank = (ManaStoneRank) ((int) result.stoneRank + 1);
        }

        // 5. Gear Generation (Simplified for now)
        if (gearDropChance >= 1.0f || (float)rand()/RAND_MAX < gearDropChance) {
            // Generate a random piece of gear
            auto item = std::make_shared<Item>("Monster Loot", Slot::TORSO);
            result.gear.push_back(item);
        }

        return result;
    }
};

#endif //RIFTS_LOOTSYSTEM_H
