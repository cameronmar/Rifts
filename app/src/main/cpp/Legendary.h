#ifndef RIFTS_LEGENDARY_H
#define RIFTS_LEGENDARY_H

// Legendaries that change moves (docs/BUILD_ORDER.md step 10, docs/LEGENDARIES.md). DIRECTION.md:
// "a legendary that makes your dodge leave fire is remembered". Cameron, 27 Nov 2026:
//  - Forge and drops. A forged Legendary I weapon carries its kind's effect; bosses and the
//    slaver camps' masters can drop a named legendary (gift-once, docs/DEV_BRIEF.md).
//  - Tied to the weapon kind: the effect works in every fighting style of that weapon.
//  - One for each of the thirteen weapons to start.
// The Simulation runs the effects (Simulation::legendBlow and friends); this is the table.

#include "GameEnums.h"

namespace Legend {

enum Id {
    NONE,
    ECHOING_EDGE,     // sword (and shield)
    FAULTLINE,        // greatsword
    EMBER_RIPOSTE,    // longsword
    STORMREACH,       // spear
    SECOND_MOON,      // katana
    GALE_STEP,        // twin blades
    HUNGRY_KNIVES,    // daggers
    QUAKEFIST,        // fist weapons
    ENDLESS_RING,     // chakram
    REAVERS_CLEAVE,   // axes
    BELLBREAKER,      // maces and hammers
    EMBERSTEP,        // staff
    SPLITWIND,        // bow
    COUNT
};

struct Def {
    Id id;
    WeaponKind kind;
    const char* name;
    const char* text;    // what it does, for the item's card
    Element glow;        // the blade's glow while it's held
};

inline const Def& def(int id) {
    static const Def k[COUNT] = {
        {NONE, WeaponKind::NONE, "", "", Element::NONE},
        {ECHOING_EDGE, WeaponKind::SWORD, "Echoing Edge",
         "Every third blow that lands sends a crescent of light on through the line ahead", Element::LIGHT},
        {FAULTLINE, WeaponKind::GREATSWORD, "Faultline",
         "Heavy cuts and finishing cuts split the ground ahead of you, throwing back everyone along the crack", Element::EARTH},
        {EMBER_RIPOSTE, WeaponKind::LONGSWORD, "Ember Riposte",
         "A parry sets the blade alight: your next three blows leave the foe burning", Element::FIRE},
        {STORMREACH, WeaponKind::SPEAR, "Stormreach",
         "Each thrust leaps as lightning to one more foe within five metres", Element::LIGHTNING},
        {SECOND_MOON, WeaponKind::KATANA, "Second Moon",
         "Every cut lands again a heartbeat later, at half strength", Element::LIGHT},
        {GALE_STEP, WeaponKind::TWIN_BLADES, "Gale Step",
         "Your dodge and roll spin a whirlwind of cuts round you", Element::WIND},
        {HUNGRY_KNIVES, WeaponKind::DAGGERS, "Hungry Knives",
         "Each kill throws a knife at the nearest foe, free", Element::METAL},
        {QUAKEFIST, WeaponKind::FIST, "Quakefist",
         "Every fourth blow sends a shockwave that throws down everyone close", Element::EARTH},
        {ENDLESS_RING, WeaponKind::CHAKRAM, "Endless Ring",
         "A thrown ring strikes twice as many foes before it comes back", Element::WIND},
        {REAVERS_CLEAVE, WeaponKind::AXE, "Reaver's Cleave",
         "Blows cleave on into every foe within two and a half metres of the one struck", Element::METAL},
        {BELLBREAKER, WeaponKind::MACE, "Bellbreaker",
         "Heavy and finishing blows ring out: foes close by stagger, and their shields are knocked aside", Element::METAL},
        {EMBERSTEP, WeaponKind::STAFF, "Emberstep",
         "Your dodge and roll leave burning ground behind you", Element::FIRE},
        {SPLITWIND, WeaponKind::BOW, "Splitwind",
         "Every third arrow splits into three", Element::WIND},
    };
    return k[(id >= 0 && id < COUNT) ? id : 0];
}

// The legendary effect for a weapon kind (NONE for a shield or none).
inline Id forKind(WeaponKind k) {
    for (int i = 1; i < COUNT; ++i) if (def(i).kind == k) return (Id) i;
    return NONE;
}

// The weapon itself, for a named drop's card: "Faultline, a greatsword".
inline const char* kindNoun(WeaponKind k) {
    switch (k) {
        case WeaponKind::SWORD: return "sword"; case WeaponKind::GREATSWORD: return "greatsword";
        case WeaponKind::LONGSWORD: return "longsword"; case WeaponKind::SPEAR: return "spear";
        case WeaponKind::KATANA: return "katana"; case WeaponKind::TWIN_BLADES: return "pair of twin blades";
        case WeaponKind::DAGGERS: return "set of daggers"; case WeaponKind::FIST: return "pair of fist weapons";
        case WeaponKind::CHAKRAM: return "chakram"; case WeaponKind::AXE: return "axe";
        case WeaponKind::MACE: return "mace"; case WeaponKind::STAFF: return "staff";
        case WeaponKind::BOW: return "bow"; default: return "weapon";
    }
}

}  // namespace Legend

#endif  // RIFTS_LEGENDARY_H
