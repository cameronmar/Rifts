#ifndef RIFTS_LEGENDARYITEMS_H
#define RIFTS_LEGENDARYITEMS_H

#include <algorithm>
#include <cmath>
#include <string>
#include <memory>
#include "Item.h"
#include "Legendary.h"

class LegendaryItems {
public:
    // A named legendary dropped by a boss or a slaver camp's master (docs/LEGENDARIES.md): the
    // weapon kind's effect, a little more than `heldDamage` (the weapon in hand), given once.
    static std::shared_ptr<Item> named(WeaponKind kind, int level, float heldDamage, bool raidBoss = false) {
        Legend::Id lg = Legend::forKind(kind);
        if (lg == Legend::NONE) return nullptr;
        auto item = std::make_shared<Item>(Legend::def(lg).name, Slot::HAND_R, EquipmentRank::LEGENDARY);
        item->setWeaponType(categoryOf(kind));
        item->setWeaponKind(kind);
        item->setLegend(lg);
        item->setGiftsLeft(1);
        auto& s = item->getStats();
        s.rawDamage = std::max(heldDamage * 1.2f, 20.0f + 5.0f * (float) level) * (raidBoss ? 1.15f : 1.0f);   // a raid boss's hits a little harder
        s.attack = 2.0f + 0.5f * (float) level;
        s.uniqueness = 1.0f;
        s.lookScore = 1.0f;
        s.maxDurability = s.durability = 220.0f;
        item->addMagicAttribute(std::string("A named ") + Legend::kindNoun(kind));
        return item;
    }

    // The Wanderer's set (claude/gathering-brewing.md, the Wanderer's Road) [placeholder names, stats and bonus]: one piece
    // hidden in each map's secret, medium armour (the Warden's look for now). All six worn: the set bonus
    // (Character::recalculateStats, kWandererPieces). Pieces: boots (the prologue), cloak (the steppe); cuirass,
    // greaves, bracers and hood in later acts.
    static constexpr int kWandererPieces = 6;
    static bool isWanderer(const Item& it) { return it.getName().rfind("Wanderer's ", 0) == 0; }
    static std::shared_ptr<Item> wanderer(const std::string& piece, int level) {
        struct P { const char* name; Slot slot; float defence; };
        static const P kPieces[] = {{"Boots", Slot::FOOT_R, 0.6f}, {"Cloak", Slot::CLOAK, 0.5f}, {"Cuirass", Slot::TORSO, 1.6f},
                                    {"Greaves", Slot::LEG_L, 1.0f}, {"Bracers", Slot::FOREARM_R, 0.6f}, {"Hood", Slot::HEAD, 0.6f}};
        for (const auto& p : kPieces) {
            if (piece != p.name) continue;
            auto item = std::make_shared<Item>(std::string("Wanderer's ") + p.name, p.slot, EquipmentRank::LEGENDARY);
            item->setArmorClass(ArmorClass::MEDIUM);
            auto& s = item->getStats();
            s.defense = std::round((6.0f + 1.2f * (float) std::max(level, 3)) * p.defence * 2.0f);
            s.uniqueness = 1.0f;
            s.lookScore = 1.0f;
            s.maxDurability = s.durability = 260.0f;
            item->addMagicAttribute("Part of the Wanderer's set (6 pieces): all six worn, +10% damage and 10% less damage taken");
            return item;
        }
        return nullptr;
    }

    static std::shared_ptr<Item> createHeavenBastion() {
        auto item = std::make_shared<Item>("Heaven Bastion", Slot::HAND_L, EquipmentRank::LEGENDARY);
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
        auto item = std::make_shared<Item>("Creators Blessing", Slot::HAND_R, EquipmentRank::LEGENDARY);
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
