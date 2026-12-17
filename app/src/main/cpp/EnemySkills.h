// What an enemy can do to you besides hurt (Cameron, 17 Dec 2026: "a few basic skills that may cause status effects that
// you have to dodge or block if your rating is high enough"), and how clever it is (its IQ: "a little more of a challenge
// when the difficulty increases"). Rules only: the Simulation plays them. docs/ENEMY_SKILLS.md.
#pragma once

#include <algorithm>

#include "GameEnums.h"
#include "Monster.h"
#include "StatusEffects.h"

namespace EnemySkills {

enum Id { NONE, REND, VENOM, FROSTBITE, FIREBRAND, HAMSTRING, COUNT };

struct Skill {
    const char* name;         // over its head as it winds up
    const char* does;         // "Bleeding"
    EffectType effect;
    float seconds;
    float share;              // of your full health, over all of it
    float r, g, b;            // the mark on the ground
};
inline const Skill& def(int id) {
    static const Skill k[COUNT] = {
        {"", "", EffectType::NONE, 0, 0, 1, 1, 1},
        {"Rend", "Bleeding", EffectType::BLEED, 6.0f, 0.07f, 1.0f, 0.20f, 0.45f},
        {"Venom", "Poisoned", EffectType::POISON, 10.0f, 0.09f, 0.35f, 0.95f, 0.25f},
        {"Frostbite", "Slowed", EffectType::SLOW, 4.0f, 0.0f, 0.40f, 0.75f, 1.0f},
        {"Firebrand", "Burning", EffectType::BURN, 4.0f, 0.08f, 1.0f, 0.62f, 0.10f},
        {"Hamstring", "Slowed", EffectType::SLOW, 4.0f, 0.0f, 0.80f, 0.60f, 1.0f}};
    return k[std::clamp(id, 0, (int) COUNT - 1)];
}

// Each race's own.
inline int forRace(MonsterRace r) {
    switch (r) {
        case MonsterRace::ORC: case MonsterRace::WEREWOLF: case MonsterRace::WOLF: case MonsterRace::BEAST_MEN: case MonsterRace::CAEL_HARAN: return REND;
        case MonsterRace::LIZARD_MEN: case MonsterRace::BOG_LIZARD: return VENOM;
        case MonsterRace::FROST_TROLL: return FROSTBITE;
        case MonsterRace::FALLEN: case MonsterRace::DEMON: case MonsterRace::ANGELIC: return FIREBRAND;
        case MonsterRace::KOBOLD: case MonsterRace::BOUDA: case MonsterRace::HUMAN: case MonsterRace::HREN_DAR: return HAMSTRING;
        default: return NONE;
    }
}

constexpr int kFromLevel = 3;             // none below this: the opening teaches the plain blows first
// How likely one is to know its race's skill: every elite or better does, a foot soldier more often the higher its level.
inline float knows(int level, int cls, int rare) {
    if (level < kFromLevel) return 0.0f;
    if (cls >= (int) MonsterClass::ELITE || rare > 0) return 1.0f;
    return std::min(0.75f, 0.20f + 0.025f * (float) (level - kFromLevel));
}

// How clever it fights, 0 to 1: its level, its class, how rare it is, and how hard the place is (`harder`, 0 to 0.3: a horde's
// later waves, a dungeon's tier, a rift's depth).
inline float iq(int level, int cls, int rare, float harder) {
    static const float kClass[5] = {0.0f, 0.15f, 0.25f, 0.35f, 0.45f};
    float grown = 0.5f * std::clamp((float) (level - 1) / 30.0f, 0.0f, 1.0f);
    return std::clamp(grown + kClass[std::clamp(cls, 0, 4)] + 0.07f * (float) rare + harder, 0.0f, 1.0f);
}

// A skill against a raised guard: the guard must be rated this high to keep it off (Character::guardRating).
inline int rating(int level, int cls, int rare) { return 14 + 2 * level + 8 * cls + 4 * rare; }

inline float knows(const Monster& m) { return knows(m.getLevel(), (int) m.getMonsterClass(), m.rareBy()); }
inline float iq(const Monster& m, float harder) { return iq(m.getLevel(), (int) m.getMonsterClass(), m.rareBy(), harder); }
inline int rating(const Monster& m) { return rating(m.getLevel(), (int) m.getMonsterClass(), m.rareBy()); }

}  // namespace EnemySkills
