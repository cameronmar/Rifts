#include "Monster.h"
#include "EnemyCards.h"

Monster::Monster(MonsterRace race, MonsterClass mClass, int level)
    : race_(race), class_(mClass), level_(level)
{
    auto card = EnemyCards::stats(race, mClass, level);
    maxHealth_ = currentHealth_ = card.health;
    damage_ = card.damage;
    defense_ = card.defense;
    xpReward_ = card.xp;
    resistAll_ = card.resistAll;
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
