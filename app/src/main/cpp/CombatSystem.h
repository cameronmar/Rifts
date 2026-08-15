#ifndef RIFTS_COMBATSYSTEM_H
#define RIFTS_COMBATSYSTEM_H

#include "Character.h"
#include "Monster.h"
#include "MagicSystem.h"
#include "SpellSystem.h"

class CombatSystem {
public:
    struct DamageResult {
        float damage;
        std::string specialEffect;
    };

    static DamageResult calculateDamageToMonster(Character& attacker, Monster& defender, const Spell& spell) {
        // 1. Check for Insta-kill: Phoenix (Fire Ultimate) vs Foot Soldier
        if (spell.tier == SpellTier::ULTIMATE && spell.element == Element::FIRE) {
            if (defender.getMonsterClass() == MonsterClass::FOOT_SOLDIER) {
                return { defender.getMaxHealth(), "Phoenix Instant Kill!" };
            }
        }

        // 2. Base Magic Damage
        float baseDamage = spell.getBaseDamage() + attacker.getTotalInt();

        // 3. Apply Multipliers
        float multiplier = attacker.getGearRatingMultiplier();

        // Racial Resistance Multiplier
        float resistance = defender.getResistance(spell.element);
        multiplier *= (1.0f - resistance);

        float finalDamage = baseDamage * multiplier;

        // 4. Special Ultimate Bonuses
        if (spell.tier == SpellTier::ULTIMATE) {
            if (spell.element == Element::FIRE) finalDamage += 100.0f; // Explosion
        }

        return { finalDamage, "" };
    }
};

#endif //RIFTS_COMBATSYSTEM_H
