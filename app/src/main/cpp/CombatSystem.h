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

        // The counter cycle against the enemy's own element
        float counter = MagicSystem::counterMult(spell.element, defender.getAttackElement());
        multiplier *= counter;

        float finalDamage = baseDamage * multiplier * attacker.getMagicDamageMult();   // light armour
        // Hidden magic (HiddenMagic.h) hits a little harder than its parents.
        if (HiddenMagic::isHidden(spell.element)) finalDamage *= HiddenMagic::kComboPower;
        // A title's rank: the element's offence hits harder (TitleTree.h).
        finalDamage *= 1.0f + attacker.titleBoost(MagicSystem::getElementName(spell.element) + "/0");

        // 4. Special Ultimate Bonuses
        if (spell.tier == SpellTier::ULTIMATE) {
            if (spell.element == Element::FIRE) finalDamage += 100.0f; // Explosion
        }

        return { finalDamage, counter > 1.0f ? "Counter: strong" : counter < 1.0f ? "Counter: weak" : "" };
    }

    static DamageResult calculateMonsterAttack(Monster& attacker, Character& defender) {
        float baseDmg = attacker.getDamage();

        // Ward Check - resolved before the block roll, since a favorable
        // ward matchup can outright negate the hit.
        // (The ward is a shield now, worn down after the guard: Character::wardAbsorb, from Simulation.)

        // Auto-Block Check
        float blockChance = defender.getBlockChance();
        if (((float)rand() / RAND_MAX) < blockChance) {
            // Defensive Magic's XP instead comes from Ward usage - see
            // Character::setWard().
            defender.addSkillExperience("Shield", 8.0f);
            return { 0, "BLOCKED!" };
        }

        // Armor Negation
        float negation = defender.getArmorNegation();
        float finalDmg = baseDmg * (1.0f - negation) * (1.0f - defender.getDamageReduction())   // heavy armour
                         * defender.armourDamageMult();                                          // armour's Defence

        return { finalDmg, "" };
    }
};

#endif //RIFTS_COMBATSYSTEM_H
