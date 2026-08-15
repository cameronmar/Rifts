#ifndef RIFTS_MAGICSYSTEM_H
#define RIFTS_MAGICSYSTEM_H

#include <string>

enum class Element {
    FIRE, WATER, WIND, EARTH,
    LIGHTNING, ICE, METAL, PLANT,
    LIGHT, // The Final Element
    NONE
};

enum class EquipmentRank {
    STANDARD,
    SPECIAL_LOW,  // Rank 5-10
    SPECIAL_HIGH, // Rank 10-20
    UNIQUE,       // Rank 20-30
    LEGENDARY_1,  // Rank 30-40
    LEGENDARY_2,  // Rank 40-50
    GODLY         // Mastery 50
};

class MagicSystem {
public:
    static std::string getElementName(Element e) {
        switch (e) {
            case Element::FIRE: return "Fire";
            case Element::WATER: return "Water";
            case Element::WIND: return "Wind";
            case Element::EARTH: return "Earth";
            case Element::LIGHTNING: return "Lightning";
            case Element::ICE: return "Ice";
            case Element::METAL: return "Metal";
            case Element::PLANT: return "Plant";
            case Element::LIGHT: return "Light";
            default: return "None";
        }
    }

    static bool canBeBlockedByMagic(Element e) {
        // Light magic cannot be blocked by magical wards
        return e != Element::LIGHT;
    }
};

#endif //RIFTS_MAGICSYSTEM_H
