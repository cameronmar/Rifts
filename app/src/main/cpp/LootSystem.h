#ifndef RIFTS_LOOTSYSTEM_H
#define RIFTS_LOOTSYSTEM_H

#include <string>
#include <vector>
#include <random>
#include "Monster.h"
#include "Item.h"

enum class ManaStoneRank { COMMON, UNCOMMON, RARE, LEGENDARY };

struct DropResult {
    int gold;
    ManaStoneRank stoneRank;
    int stoneCount;
    std::vector<std::shared_ptr<Item>> gear;
    int componentCount;
};

class LootSystem {
public:
    static DropResult generateLoot(const Monster& monster, int luckLevel, int appraisalLevel) {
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
