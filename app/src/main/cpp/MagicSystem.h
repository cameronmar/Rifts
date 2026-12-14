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
            case Element::BLAST: return "Blast";
            case Element::LAVA: return "Lava";
            case Element::SAND: return "Sand";
            default: return "None";
        }
    }

    static bool canBeBlockedByMagic(Element e) {
        // Light magic cannot be blocked by magical wards
        return e != Element::LIGHT;
    }

    // The counter cycle (docs/DEV_BRIEF.md, Task 4; the canon): Earth beats
    // Wind, Wind beats Water, Water beats Fire, Fire beats Earth. Only the
    // four elements are in it - Lightning/Ice/Metal/Plant/Light/None never
    // "beat" another element by this chart.
    static bool isStrongerThan(Element a, Element b) {
        switch (a) {
            case Element::EARTH: return b == Element::WIND;
            case Element::WIND:  return b == Element::WATER;
            case Element::WATER: return b == Element::FIRE;
            case Element::FIRE:  return b == Element::EARTH;
            default: return false;
        }
    }

    // A spell against an enemy of an element (its race's Judge: Beast Men
    // wind, Cael'haran earth, Hren'dar fire; EnemyCards' "attack"): the
    // counter hits harder, the countered one softer. Stacks with the race's
    // own resistances in enemies.json. Placeholders for balance.
    static constexpr float kCounterBonus = 1.25f;
    static constexpr float kCounteredMult = 0.80f;
    static float counterMult(Element spell, Element target) {
        if (isStrongerThan(spell, target)) return kCounterBonus;
        if (isStrongerThan(target, spell)) return kCounteredMult;
        return 1.0f;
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
