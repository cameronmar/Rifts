#ifndef RIFTS_MONSTER_H
#define RIFTS_MONSTER_H

#include <string>
#include <cstdint>
#include <algorithm>
#include "GameEnums.h"

// HREN_DAR are Dwarves (fire-affinity, see enemies.json), a distinct race
// from Orcs - ORC is appended at the end rather than inserted so nothing
// that switches on this enum's ordinal (there isn't any today, but keep it
// that way) silently shifts.
// Appended, not inserted: names and tables are indexed by this order.
enum class MonsterRace { BEAST_MEN, CAEL_HARAN, HREN_DAR, DEMON, FALLEN, ANGELIC, HUMAN, LIZARD_MEN, ORC, FROST_TROLL, BOG_LIZARD, BOUDA, KOBOLD, WEREWOLF, WOLF };

// The soul rule (docs/story/DIALOGUE_AND_STANDING.md §11): beings with a soul leave a body; the
// soulless crumble into ash and black fragments, with whatever they carried in the pile. Souled:
// humans, Earth's wolves, the Ironblood (once Hren'dar). Fallen and angelic hosts are left with
// bodies until the story says otherwise [OPEN]. Cael'haran are born soulless (RacesOfEden.md).
inline bool hasSoul(MonsterRace r) {
    return r == MonsterRace::HUMAN || r == MonsterRace::WOLF || r == MonsterRace::HREN_DAR ||
           r == MonsterRace::FALLEN || r == MonsterRace::ANGELIC;
}

// Elite modifiers (docs/ENEMY_ROLES.md): rolled for elites and above, and now and then a
// foot soldier late in a run. Bits, so a commander can carry two.
enum MonsterAffix : uint8_t {
    AFFIX_SWIFT = 1,        // quicker on its feet and between swings
    AFFIX_IRONHIDE = 2,     // plate: edges glance off, blunt weapons don't
    AFFIX_FRENZIED = 4,     // goes berserk when hurt, like a werewolf
    AFFIX_VAMPIRIC = 8,     // heals from the blows it lands
    AFFIX_UNSTOPPABLE = 16, // never flinches
    AFFIX_COUNT = 5
};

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
    // Berserk (raging()) hits harder.
    float getDamage() const { return damage_ * (raging() ? 1.25f : 1.0f); }
    float getDefense() const { return defense_; }
    MonsterRace getRace() const { return race_; }
    MonsterClass getMonsterClass() const { return class_; }
    int getLevel() const { return level_; }
    float getXPReward() const { return xpReward_; }
    // Its rank, on gear's ladder: its class's, and more for a rare one (LootSystem: what it's sure to drop).
    static EquipmentRank classRank(MonsterClass c) {
        static const EquipmentRank k[5] = {EquipmentRank::STANDARD, EquipmentRank::FINE, EquipmentRank::EPIC, EquipmentRank::UNIQUE, EquipmentRank::LEGENDARY};
        return k[std::clamp((int) c, 0, 4)];
    }
    EquipmentRank rank() const { return (EquipmentRank) std::min((int) classRank(class_) + rareBy_, (int) EquipmentRank::LEGENDARY); }
    int rareBy() const { return rareBy_; }
    // A rare one, `steps` ranks above its class: tougher, hits harder, worth more, and from two steps up with a modifier.
    void makeRare(int steps) {
        steps = std::min(steps, (int) EquipmentRank::LEGENDARY - (int) classRank(class_));
        if (steps <= 0 || rareBy_ > 0) return;
        rareBy_ = steps;
        maxHealth_ *= 1.0f + 0.4f * (float) steps; currentHealth_ = maxHealth_;
        damage_ *= 1.0f + 0.12f * (float) steps;
        xpReward_ *= 1.0f + 0.6f * (float) steps;
        if (steps >= 2 && !affixes_) rollAffixes(1);
    }
    // A story name ("Skarn Grey-Hide"); empty for plain wave enemies.
    const std::string& getName() const { return name_; }
    void setName(const std::string& name) { name_ = name; affixes_ = 0; }   // story enemies are as written
    // --- Roles and elite modifiers (docs/ENEMY_ROLES.md) ---
    uint8_t affixes() const { return affixes_; }
    bool has(MonsterAffix a) const { return (affixes_ & a) != 0; }
    void setAffixes(uint8_t a) { affixes_ = a; }
    void rollAffixes(int count);
    // "Swift Ironhide": the modifiers' names, to go before the enemy's own.
    std::string affixTitle() const;
    // Berserk: werewolves (their nature) and the Frenzied, once at 35% health or less.
    bool raging() const {
        return (race_ == MonsterRace::WEREWOLF || has(AFFIX_FRENZIED)) && currentHealth_ > 0 &&
               currentHealth_ <= 0.35f * maxHealth_ && healthFloor_ < 0.35f;
    }
    // Shield bearer (docs/ENEMY_ROLES.md): blows from its front land on the shield.
    bool shielded() const { return shielded_; }
    // Archer (docs/ENEMY_ROLES.md): keeps its distance and shoots.
    bool archer() const { return archer_; }
    void setArcher(bool on) { archer_ = on; }
    void setShielded(bool on) { shielded_ = on; }
    void heal(float amount) { if (currentHealth_ > 0) currentHealth_ = std::min(maxHealth_, currentHealth_ + amount); }
    // Up again on a smaller pool, full (the Proctor's second stage).
    void revive(float maxShare) { maxHealth_ *= maxShare; currentHealth_ = maxHealth_; }
    void debugToughen(float k) { maxHealth_ *= k; currentHealth_ *= k; }   // debug builds' test aid (and a rift's Thick Hides)
    void scaleDamage(float k) { damage_ *= k; }                             // a rift's Sharp Teeth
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
    uint8_t affixes_ = 0;
    int rareBy_ = 0;
    bool shielded_ = false;
    bool archer_ = false;
};

#endif //RIFTS_MONSTER_H
