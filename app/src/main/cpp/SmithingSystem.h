#ifndef RIFTS_SMITHINGSYSTEM_H
#define RIFTS_SMITHINGSYSTEM_H

#include <memory>
#include "Item.h"
#include "Materials.h"
#include "LootSystem.h"

class Character;

class SmithingSystem {
public:
    static std::shared_ptr<Item> createGear(std::string name, Slot slot, MetalType metal, int stoneCount, ManaStoneRank stoneRank, WeaponType weaponType = WeaponType::NONE);
    static bool improveGear(std::shared_ptr<Item> item, int componentCount, ManaStoneRank stoneRank);
    static void rerollAttributes(Character& character, std::shared_ptr<Item> item, ManaStoneRank stoneRank);
    static bool socketStone(std::shared_ptr<Item> item, int socketIndex, ManaStoneRank stoneRank);
};

#endif //RIFTS_SMITHINGSYSTEM_H
