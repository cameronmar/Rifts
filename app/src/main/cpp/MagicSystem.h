#ifndef RIFTS_MAGICSYSTEM_H
#define RIFTS_MAGICSYSTEM_H

#include <string>
#include "GameEnums.h"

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
