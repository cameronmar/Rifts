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

    // Classic four-element cycle, each stronger than the next: Water beats
    // Fire, Fire beats Wind, Wind beats Earth, Earth beats Water. Only
    // covers the 4 elements actually used for wards/starter spells -
    // anything else (Lightning/Ice/Metal/Plant/Light/None) never "beats"
    // another element by this chart.
    static bool isStrongerThan(Element a, Element b) {
        switch (a) {
            case Element::WATER: return b == Element::FIRE;
            case Element::FIRE:  return b == Element::WIND;
            case Element::WIND:  return b == Element::EARTH;
            case Element::EARTH: return b == Element::WATER;
            default: return false;
        }
    }

    // Fraction of incoming damage a raised Ward cancels, given the ward's
    // element and the attack's element:
    //  - Light attacks ignore wards entirely (canBeBlockedByMagic).
    //  - An Earth ward is flatly the tankiest regardless of matchup: 90%.
    //  - Otherwise: 100% if the attack's element is the same as or weaker
    //    than the ward's (favorable/neutral matchup), 75% if the attack's
    //    element beats the ward's (unfavorable matchup).
    //  - Element::NONE (physical attacks, or no ward) is never reduced.
    static float getWardNegation(Element wardElement, Element attackElement) {
        if (wardElement == Element::NONE || attackElement == Element::NONE) return 0.0f;
        if (!canBeBlockedByMagic(attackElement)) return 0.0f;
        if (wardElement == Element::EARTH) return 0.90f;
        if (isStrongerThan(attackElement, wardElement)) return 0.75f;
        return 1.0f;
    }
};

#endif //RIFTS_MAGICSYSTEM_H
