#ifndef RIFTS_CINEMATICSKILLS_H
#define RIFTS_CINEMATICSKILLS_H

#include <cstring>
#include <string>

// Cinematic skills (docs/CINEMATIC.md, Cameron 26 Nov 2026): each weapon tree (SkillTreeData) opens
// one showpiece move per rank, 5 levels into the rank - Recruit Swordsman 5 opens the first, Fighter
// Swordsman 5 the second, and so on to the Grandmaster's ultimate. The first of each tree strikes
// from the attack button when the moment is right (the dash, the leap); the rest go on the skill
// buttons (S1-S4, beside the spells) and fire when pressed. Every weapon of the tree does the same
// skill in its own clips. Simulation::startShowpiece / startCinematic play them.
namespace Cinematic {

    enum Id {
        DASH_STRIKE, RISING_SLASH, WHIRLWIND, BLADE_STORM, ONE_ULTIMATE,       // One-Handed (Swordsman)
        LEAP_SLAM, EARTHSPLITTER, CYCLONE, METEOR_DROP, TWO_ULTIMATE,          // Two-Handed (Berserker)
        PIERCING_SHOT, ARROW_RAIN, VAULT_SHOT, HAIL_OF_ARROWS, RANGED_ULTIMATE,  // Ranged (Marksman)
        SHIELD_CHARGE, BULWARK_SLAM, SHIELD_TOSS, AEGIS_BREAK, SHIELD_ULTIMATE,  // Shield (Defender)
        COUNT
    };

    struct Def {
        Id id;
        const char* name;
        const char* tree;      // the SkillTreeData tree it belongs to ("One-Handed", ...)
        int rank;              // the tree's rank (0 Recruit .. 4 Grandmaster) whose 5th level opens it
        bool onAttack;         // struck from the attack button (no slot)
        bool built;            // playable yet (the rest show as "to come" and never unlock)
        float cooldown;        // seconds
        float stamina;         // spent when it fires
        const char* text;      // what it does, for the skill card
    };

    constexpr int kUnlockLevel = 5;

    constexpr Def kSkills[COUNT] = {
        {DASH_STRIKE, "Dash-Strike", "One-Handed", 0, true, true, 1.5f, 0.0f,
         "Attack with a foe 3.5 to 9 m off: you close the gap in a blur and cut as you arrive."},
        {RISING_SLASH, "Rising Slash", "One-Handed", 1, false, true, 6.0f, 20.0f,
         "A rising cut throws the foe in front of you into the air; you spring up after it and cut again before you land."},
        {WHIRLWIND, "Whirlwind", "One-Handed", 2, false, true, 9.0f, 30.0f,
         "Your blade held out, you spin twice and cut everyone around you on each turn."},
        {BLADE_STORM, "Blade Storm", "One-Handed", 3, false, true, 14.0f, 40.0f,
         "You flash from foe to foe, up to five of them, cutting each as you pass."},
        {ONE_ULTIMATE, "Severing Moon", "One-Handed", 4, false, true, 45.0f, 50.0f,
         "Ultimate. The world stills; you flash through every foe within 14 m, up to fourteen, and back to where you stood. Then every cut lands at once, and the ground splits 8 m round you. Charged by kills."},

        {LEAP_SLAM, "Leaping Slam", "Two-Handed", 0, true, true, 4.0f, 0.0f,
         "Hold attack among foes, or with one a few strides off: you leap and come down on them, and the ground bursts."},
        {EARTHSPLITTER, "Earthsplitter", "Two-Handed", 1, false, true, 8.0f, 25.0f,
         "An overhead blow splits the ground ahead: a line of bursts runs 7 m out and throws everyone on it."},
        {CYCLONE, "Cyclone", "Two-Handed", 2, false, true, 10.0f, 35.0f,
         "The great blade at full stretch, you spin three times through everyone around you."},
        {METEOR_DROP, "Meteor Drop", "Two-Handed", 3, false, true, 16.0f, 45.0f,
         "A towering leap onto a foe up to 12 m away; you land like a falling star and everything near is thrown."},
        {TWO_ULTIMATE, "Worldbreaker", "Two-Handed", 4, false, true, 45.0f, 50.0f,
         "Ultimate. The world stills; you leap 5 m into the sky and come down on the foe, and the ground breaks in five rings out to 11.5 m, throwing everything. Charged by kills."},

        {PIERCING_SHOT, "Piercing Shot", "Ranged", 0, true, true, 2.5f, 0.0f,
         "A shot at a foe 5 m or more off flies on through everyone in its line, 16 m, and drives them back."},
        {ARROW_RAIN, "Arrow Rain", "Ranged", 1, false, true, 8.0f, 25.0f,
         "Fourteen arrows come down out of the sky on the foe and everyone within 2.5 m of it, staggering them."},
        {VAULT_SHOT, "Vault Shot", "Ranged", 2, false, true, 9.0f, 30.0f,
         "You spring 4 m back out of reach and, at the top of the leap, loose three piercing arrows in a fan."},
        {HAIL_OF_ARROWS, "Hail of Arrows", "Ranged", 3, false, true, 14.0f, 40.0f,
         "Ten piercing shots in a second, turning from foe to foe; the last drives them back."},
        {RANGED_ULTIMATE, "Starfall", "Ranged", 4, false, true, 45.0f, 50.0f,
         "Ultimate. The world stills; one burning arrow into the sky, then fifty-four come down across 9 m round the foe, throwing everything. Charged by kills."},

        {SHIELD_CHARGE, "Shield Charge", "Shield", 0, true, true, 3.0f, 0.0f,
         "Attack with a shield on your arm and a foe 3 to 9 m off: you charge behind the shield and bowl over everyone in the way (in place of the Dash-Strike)."},
        {BULWARK_SLAM, "Bulwark Slam", "Shield", 1, false, true, 8.0f, 25.0f,
         "The shield's rim driven into the ground ahead: everyone within 3 m in front is knocked back."},
        {SHIELD_TOSS, "Shield Toss", "Shield", 2, false, true, 10.0f, 30.0f,
         "The shield thrown spinning: it strikes up to four foes in turn, staggering each, and comes back to your arm."},
        {AEGIS_BREAK, "Aegis Break", "Shield", 3, false, true, 14.0f, 40.0f,
         "You brace behind the shield, untouchable for a moment, then break outward: everything within 4 m is thrown."},
        {SHIELD_ULTIMATE, "Unbroken Rampart", "Shield", 4, false, true, 45.0f, 50.0f,
         "Ultimate. The world stills; untouchable, you drive forward three times behind the shield, each a wave 6 m ahead and wider all round you, out to 9 m, the last throwing them. Charged by kills."},
    };

    inline const Def* byName(const std::string& name) {
        for (const auto& d : kSkills) if (name == d.name) return &d;
        return nullptr;
    }
    // The tree's cinematic skill for a rank, or null.
    inline const Def* forRank(const char* tree, int rank) {
        for (const auto& d : kSkills) if (!std::strcmp(d.tree, tree) && d.rank == rank) return &d;
        return nullptr;
    }
}

#endif
