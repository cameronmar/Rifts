#ifndef RIFTS_ARMORSYSTEM_H
#define RIFTS_ARMORSYSTEM_H

#include <string>
#include "Item.h"

// Armour types: anyone may wear any, but each pushes stats a different way,
// so what you wear shapes how you play. Sentinels favour light, Wardens
// medium, Templars heavy (their starting gear and order shops).
//   Light   mana and magic damage, little protection
//   Medium  a bit of everything, at a reduced rate
//   Heavy   the best protection and damage reduction - but each piece needs
//           Constitution; short of it, stamina suffers (less of it, and
//           dodges and rolls cost more)
// Numbers are per worn piece (a full set is 6) - placeholders for balance.
namespace ArmorSystem {

    struct Profile {
        float attack, intelligence, constitution, defense;
        float maxMana, maxStamina;
        float magicDamage;        // fraction added to spell damage
        float damageReduction;    // fraction taken off incoming damage
    };

    inline Profile profile(ArmorClass c) {
        switch (c) {
            case ArmorClass::LIGHT:  return {0, 0, 0, 2, 30, 0, 0.04f, 0};
            case ArmorClass::MEDIUM: return {2, 2, 2, 4, 0, 4, 0, 0};
            case ArmorClass::HEAVY:  return {1, 0, 3, 10, 0, 0, 0, 0.03f};
            default:                 return {0, 0, 0, 0, 0, 0, 0, 0};
        }
    }

    constexpr int kHeavyConPerPiece = 4;      // Constitution points needed per heavy piece
    constexpr float kMaxStaminaPenalty = 0.5f; // max stamina lost at a total shortfall
    constexpr float kMaxCostPenalty = 1.0f;    // extra dodge/roll stamina cost at a total shortfall

    inline const char* name(ArmorClass c) {
        switch (c) {
            case ArmorClass::LIGHT: return "Light";
            case ArmorClass::MEDIUM: return "Medium";
            case ArmorClass::HEAVY: return "Heavy";
            default: return "";
        }
    }

    // Saves from before armour classes: infer from the gear set.
    inline ArmorClass infer(const std::string& itemName, Slot slot) {
        bool armour = slot == Slot::HEAD || slot == Slot::TORSO || slot == Slot::FOREARM_L || slot == Slot::FOREARM_R ||
                      slot == Slot::LEG_L || slot == Slot::FOOT_R || slot == Slot::CLOAK;
        if (!armour) return ArmorClass::NONE;
        if (itemName.find("Vanguard") != std::string::npos || itemName.find("Templar") != std::string::npos) return ArmorClass::HEAVY;
        if (itemName.find("Sentinel") != std::string::npos) return ArmorClass::LIGHT;
        return ArmorClass::MEDIUM;
    }
}

#endif //RIFTS_ARMORSYSTEM_H
