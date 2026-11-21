#include "Monster.h"
#include "EnemyCards.h"
#include <chrono>
#include <random>

namespace {
// Its own seeded generator: the C library's is never seeded, so every launch rolled the same modifiers.
int roll(int n) {
    static std::mt19937 rng((unsigned) std::chrono::steady_clock::now().time_since_epoch().count());
    return (int) (rng() % (unsigned) n);
}
}

Monster::Monster(MonsterRace race, MonsterClass mClass, int level)
    : race_(race), class_(mClass), level_(level)
{
    auto card = EnemyCards::stats(race, mClass, level);
    maxHealth_ = currentHealth_ = card.health;
    damage_ = card.damage;
    defense_ = card.defense;
    xpReward_ = card.xp;
    resistAll_ = card.resistAll;
    // Elites carry one modifier, commanders and generals two (docs/ENEMY_ROLES.md).
    if (mClass >= MonsterClass::ELITE) rollAffixes(mClass >= MonsterClass::COMMANDER ? 2 : 1);
    // A third of orc foot soldiers carry a round shield (docs/ENEMY_ROLES.md).
    if (race == MonsterRace::ORC && mClass == MonsterClass::FOOT_SOLDIER && roll(100) < 33) shielded_ = true;
    // A third of lizardman foot soldiers are archers.
    if ((race == MonsterRace::LIZARD_MEN || race == MonsterRace::BOG_LIZARD) && mClass == MonsterClass::FOOT_SOLDIER && roll(100) < 35)
        archer_ = true;
}

void Monster::rollAffixes(int count) {
    for (int tries = 0; count > 0 && tries < 20; ++tries) {
        uint8_t a = (uint8_t) (1u << roll(AFFIX_COUNT));
        if (affixes_ & a) continue;
        affixes_ |= a;
        --count;
    }
}

std::string Monster::affixTitle() const {
    static const char* kNames[AFFIX_COUNT] = {"Swift", "Ironhide", "Frenzied", "Vampiric", "Unstoppable"};
    std::string t;
    for (int i = 0; i < AFFIX_COUNT; ++i)
        if (affixes_ & (1u << i)) t += (t.empty() ? "" : " ") + std::string(kNames[i]);
    return t;
}

float Monster::getResistance(Element e) const {
    return EnemyCards::race(race_).resist[(int) e] + resistAll_;
}

Element Monster::getAttackElement() const {
    return EnemyCards::race(race_).attack;
}

float Monster::afterDefense(float raw) const {
    return EnemyCards::afterDefense(raw, defense_);
}

void Monster::takeDamage(float amount) {
    currentHealth_ -= amount;
    if (currentHealth_ < healthFloor_ * maxHealth_) currentHealth_ = healthFloor_ * maxHealth_;
    if (currentHealth_ < 0) currentHealth_ = 0;
}
