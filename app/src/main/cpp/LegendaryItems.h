#ifndef RIFTS_LEGENDARYITEMS_H
#define RIFTS_LEGENDARYITEMS_H

#include <memory>
#include "Item.h"

class LegendaryItems {
public:
    static std::shared_ptr<Item> createHeavenBastion() {
        auto item = std::make_shared<Item>("Heaven Bastion", Slot::HAND_L, EquipmentRank::LEGENDARY_2);
        auto& s = item->getStats();
        s.defense = 100.0f;
        s.blockChanceBonus = 0.20f;
        s.resistBonus = 0.10f;
        s.weight = 2.0f;
        s.uniqueness = 1.0f; // Max uniqueness for Legendary 2
        s.lookScore = 1.0f;
        return item;
    }

    static std::shared_ptr<Item> createCreatorsBlessing() {
        auto item = std::make_shared<Item>("Creators Blessing", Slot::HAND_R, EquipmentRank::LEGENDARY_2);
        auto& s = item->getStats();
        s.rawDamage = 300.0f;
        s.hitChanceBonus = 1.0f; // 100% chance to hit
        s.pierce = 0.30f; // 30% Pierce
        s.recoveryMultiplier = 0.5f; // Fast attack recovery
        s.uniqueness = 1.0f;
        s.lookScore = 1.0f;
        return item;
    }
};

#endif //RIFTS_LEGENDARYITEMS_H
