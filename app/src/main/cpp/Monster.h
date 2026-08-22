#ifndef RIFTS_MONSTER_H
#define RIFTS_MONSTER_H

#include "GameEnums.h"

enum class MonsterRace { BEAST_MEN, CAEL_HARAN, HREN_DAR, DEMON, FALLEN, ANGELIC, HUMAN, LIZARD_MEN };

class Character;

class Monster {
public:
    Monster(MonsterRace race, MonsterClass mClass, int level, Character& player);

    void calculateScaling(Character& player);
    float getResistance(Element e) const;
    // What element this race's attacks carry, for the defender's Ward
    // matchup (see MagicSystem::getWardNegation) - reuses the same
    // race<->element identity getResistance() already assigns defensively.
    // Races with no elemental identity attack physically (Element::NONE),
    // which no ward can reduce.
    Element getAttackElement() const;
    void takeDamage(float amount);

    bool isDead() const { return currentHealth_ <= 0; }
    float getHealth() const { return currentHealth_; }
    float getMaxHealth() const { return maxHealth_; }
    MonsterClass getMonsterClass() const { return class_; }
    float getXPReward() const;

private:
    MonsterRace race_;
    MonsterClass class_;
    int level_;
    float maxHealth_, currentHealth_, defense_;
};

#endif //RIFTS_MONSTER_H
