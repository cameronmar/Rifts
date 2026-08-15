#ifndef RIFTS_MONSTER_H
#define RIFTS_MONSTER_H

#include <string>
#include <map>
#include <vector>
#include "MagicSystem.h"
#include "Character.h"

enum class MonsterRace {
    BEAST_MEN,   // Lizard men, Orcs, Kobolds
    CAEL_HARAN,  // Elf-like
    HREN_DAR,    // Dwarf-like
    DEMON,       // Darkness corrupted
    FALLEN,      // Corrupted Angels (Boss)
    ANGELIC,     // Angel, Ark Angel, etc.
    HUMAN
};

enum class MonsterClass {
    FOOT_SOLDIER,
    ELITE,
    CAPTAIN,
    COMMANDER,
    GENERAL
};

class Monster {
public:
    Monster(MonsterRace race, MonsterClass mClass, int level, Character& player)
        : race_(race), class_(mClass), level_(level)
    {
        calculateScaling(player);
    }

    void calculateScaling(Character& player) {
        float playerMaxHP = player.getMaxHealth();

        switch (class_) {
            case MonsterClass::FOOT_SOLDIER:
                maxHealth_ = std::max(100.0f, playerMaxHP * 0.10f);
                defense_ = 0;
                break;
            case MonsterClass::ELITE:
                maxHealth_ = std::max(250.0f, playerMaxHP * 0.25f);
                defense_ = 100.0f;
                break;
            case MonsterClass::CAPTAIN:
                maxHealth_ = std::max(500.0f, playerMaxHP * 0.90f);
                defense_ = 300.0f;
                break;
            case MonsterClass::COMMANDER:
                maxHealth_ = 1000.0f; // Plus scaling logic if needed
                defense_ = 500.0f;
                break;
            case MonsterClass::GENERAL:
                maxHealth_ = 2000.0f;
                defense_ = 500.0f;
                break;
        }

        // Special handling for the Fallen Bosses
        if (race_ == MonsterRace::FALLEN) {
            maxHealth_ = 5000.0f;
            defense_ = 100.0f;
        }

        currentHealth_ = maxHealth_;
    }

    float getResistance(Element e) const {
        // --- Racial Resistances ---
        if (race_ == MonsterRace::BEAST_MEN && e == Element::WIND) return 0.10f;
        if (race_ == MonsterRace::CAEL_HARAN && e == Element::WATER) return 0.10f;
        if (race_ == MonsterRace::HREN_DAR && e == Element::FIRE) return 0.10f;

        if (race_ == MonsterRace::DEMON) return 0.05f; // Resist all 5%

        if (race_ == MonsterRace::FALLEN) {
            if (e == Element::LIGHT) return -0.75f; // Weak to light -75%
            return 0.10f; // Resist all other 10%
        }

        if (class_ == MonsterClass::GENERAL) return 0.10f; // Resist all 10%

        return 0.0f;
    }

    void takeDamage(float amount) {
        currentHealth_ -= amount;
        if (currentHealth_ < 0) currentHealth_ = 0;
    }

    bool isDead() const { return currentHealth_ <= 0; }
    float getHealth() const { return currentHealth_; }
    float getMaxHealth() const { return maxHealth_; }
    MonsterClass getMonsterClass() const { return class_; }

private:
    MonsterRace race_;
    MonsterClass class_;
    int level_;
    float maxHealth_, currentHealth_, defense_;
};

#endif //RIFTS_MONSTER_H
