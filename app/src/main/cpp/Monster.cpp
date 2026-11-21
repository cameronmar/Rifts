#include "Monster.h"
#include "EnemyCards.h"
#include <cstdlib>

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
}

void Monster::rollAffixes(int count) {
    for (int tries = 0; count > 0 && tries < 20; ++tries) {
        uint8_t a = (uint8_t) (1u << (rand() % AFFIX_COUNT));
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
