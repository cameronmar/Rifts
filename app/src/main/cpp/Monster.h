#ifndef RIFTS_MONSTER_H
#define RIFTS_MONSTER_H

#include <string>
#include "GameEnums.h"

// HREN_DAR are Dwarves (fire-affinity, see enemies.json), a distinct race
// from Orcs - ORC is appended at the end rather than inserted so nothing
// that switches on this enum's ordinal (there isn't any today, but keep it
// that way) silently shifts.
// Appended, not inserted: names and tables are indexed by this order.
enum class MonsterRace { BEAST_MEN, CAEL_HARAN, HREN_DAR, DEMON, FALLEN, ANGELIC, HUMAN, LIZARD_MEN, ORC, FROST_TROLL, BOG_LIZARD, BOUDA, KOBOLD, WEREWOLF };

// Stats come from the enemy cards (EnemyCards.h): race, class and level.
class Monster {
public:
    Monster(MonsterRace race, MonsterClass mClass, int level);

    float getResistance(Element e) const;
    // What element this race's attacks carry, for the defender's Ward
    // matchup (see MagicSystem::getWardNegation). Races with no elemental
    // identity attack physically (Element::NONE), which no ward can reduce.
    Element getAttackElement() const;
    void takeDamage(float amount);
    // What's left of a physical blow after this enemy's defense.
    float afterDefense(float raw) const;

    bool isDead() const { return currentHealth_ <= 0; }
    float getHealth() const { return currentHealth_; }
    float getMaxHealth() const { return maxHealth_; }
    float getDamage() const { return damage_; }
    float getDefense() const { return defense_; }
    MonsterRace getRace() const { return race_; }
    MonsterClass getMonsterClass() const { return class_; }
    int getLevel() const { return level_; }
    float getXPReward() const { return xpReward_; }
    // A story name ("Skarn Grey-Hide"); empty for plain wave enemies.
    const std::string& getName() const { return name_; }
    void setName(const std::string& name) { name_ = name; }
    void debugToughen(float k) { maxHealth_ *= k; currentHealth_ *= k; }   // debug builds' test aid
    // A story boss that mustn't die here (STORYBOARD.md: Skarn escapes the Pens and can't be
    // beaten on the tribute road): no blow takes it below this share of its health.
    void setHealthFloor(float share) { healthFloor_ = share; }
    float healthFloor() const { return healthFloor_; }

private:
    std::string name_;
    MonsterRace race_;
    MonsterClass class_;
    int level_;
    float maxHealth_, currentHealth_, damage_, defense_, xpReward_, resistAll_;
    float healthFloor_ = 0.0f;
};

#endif //RIFTS_MONSTER_H
