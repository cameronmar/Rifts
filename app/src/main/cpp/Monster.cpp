#include "Monster.h"
#include "Character.h"

Monster::Monster(MonsterRace race, MonsterClass mClass, int level, Character& player)
    : race_(race), class_(mClass), level_(level)
{
    calculateScaling(player);
}

void Monster::calculateScaling(Character& player) {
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
            maxHealth_ = 1000.0f;
            defense_ = 500.0f;
            break;
        case MonsterClass::GENERAL:
            maxHealth_ = 2000.0f;
            defense_ = 500.0f;
            break;
    }

    if (race_ == MonsterRace::FALLEN) {
        maxHealth_ = 5000.0f;
        defense_ = 100.0f;
    }
    // A Frost Troll is a hulking brute: much more to chew through.
    if (race_ == MonsterRace::FROST_TROLL) {
        maxHealth_ *= 2.2f;
        defense_ *= 1.5f;
    }

    currentHealth_ = maxHealth_;
}

float Monster::getResistance(Element e) const {
    if (race_ == MonsterRace::BEAST_MEN && e == Element::WIND) return 0.10f;
    if (race_ == MonsterRace::CAEL_HARAN && e == Element::WATER) return 0.10f;
    if (race_ == MonsterRace::HREN_DAR && e == Element::FIRE) return 0.10f;

    if (race_ == MonsterRace::DEMON) return 0.05f;
    // Ice melts, the bog soaks up water.
    if (race_ == MonsterRace::FROST_TROLL) return e == Element::FIRE ? -0.3f : e == Element::WATER ? 0.25f : 0.0f;
    if (race_ == MonsterRace::BOG_LIZARD) return e == Element::WATER ? 0.25f : e == Element::WIND ? -0.15f : 0.0f;

    if (race_ == MonsterRace::FALLEN) {
        if (e == Element::LIGHT) return -0.75f;
        return 0.10f;
    }

    if (class_ == MonsterClass::GENERAL) return 0.10f;

    return 0.0f;
}

Element Monster::getAttackElement() const {
    switch (race_) {
        case MonsterRace::BEAST_MEN: return Element::WIND;
        case MonsterRace::CAEL_HARAN: return Element::WATER;
        case MonsterRace::HREN_DAR: return Element::FIRE;
        case MonsterRace::LIZARD_MEN: return Element::EARTH;
        case MonsterRace::FROST_TROLL: return Element::ICE;
        case MonsterRace::BOG_LIZARD: return Element::WATER;
        default: return Element::NONE; // DEMON/FALLEN/ANGELIC/HUMAN attack physically
    }
}

void Monster::takeDamage(float amount) {
    currentHealth_ -= amount;
    if (currentHealth_ < 0) currentHealth_ = 0;
}

float Monster::getXPReward() const {
    float base = 20.0f;
    switch (class_) {
        case MonsterClass::FOOT_SOLDIER: base = 20.0f; break;
        case MonsterClass::ELITE:        base = 60.0f; break;
        case MonsterClass::CAPTAIN:      base = 150.0f; break;
        case MonsterClass::COMMANDER:    base = 400.0f; break;
        case MonsterClass::GENERAL:      base = 1000.0f; break;
    }
    if (race_ == MonsterRace::FALLEN) base *= 2.0f;
    if (race_ == MonsterRace::FROST_TROLL) base *= 1.6f;
    // level_ tracks the wave the monster spawned on, so later waves pay out more.
    return base * (1.0f + level_ * 0.1f);
}
