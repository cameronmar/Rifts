#ifndef RIFTS_ENEMYCARDS_H
#define RIFTS_ENEMYCARDS_H

#include <string>
#include "GameEnums.h"
#include "Monster.h"

// Enemy cards (assets/enemies.json): every enemy's stats, from a race's
// baseline, its class and its level, so the player can see what they'll deal
// and take. Monster reads them; the HUD's target card and the Enemy Cards
// screen show them.
namespace EnemyCards {
    constexpr int kRaceCount = (int) MonsterRace::WOLF + 1;
    constexpr int kClassCount = (int) MonsterClass::GENERAL + 1;

    struct Race {
        std::string name = "Enemy", blurb;
        float health = 100.0f, damage = 20.0f, defense = 0.0f, xp = 20.0f;
        bool boss = false;      // health, damage and defense ignore the class
        bool show = false;      // listed on the Enemy Cards screen
        Element attack = Element::NONE;
        float resist[(int) Element::NONE + 1] = {};
    };
    // Every enemy's blow, over what enemies.json gives it (Cameron, 17 Dec 2026: the fights were too easy).
    constexpr float kHitHarder = 2.0f;
    // Bosses: captains and up, and the one-off bosses (Cameron, 17 Dec 2026: "more life and hard hits").
    constexpr float kBossHealth = 1.6f, kBossDamage = 1.25f;
    struct Stats { float health, damage, defense, xp, resistAll; };

    void load(const std::string& json);
    const Race& race(MonsterRace r);
    const char* className(MonsterClass c);
    const char* elementName(Element e);
    Stats stats(MonsterRace r, MonsterClass c, int level);
    // What's left of a physical blow after the target's defense.
    inline float afterDefense(float raw, float defense) { return raw * 100.0f / (100.0f + defense); }
}

#endif //RIFTS_ENEMYCARDS_H
